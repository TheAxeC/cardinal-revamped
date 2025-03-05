#include "base.h"

#include "validation.h"

namespace Cardinal {
// Transfer execution to [fiber] coming from the current fiber whose stack has
// [args].
//
// [isCall] is true if [fiber] is being called and not transferred.
//
// [hasValue] is true if a value in [args] is being passed to the new fiber.
// Otherwise, `null` is implicitly being passed.
static Value runFiber(PrimitiveInterface* vm, ObjFiber* fiber, Value* args, bool isCall,
                    bool hasValue, const char* verb) {
    if (fiber->hasError()) {
        return vm->setErrorFormat("Cannot $ an aborted fiber.", verb);
    }
    if (isCall) {
        // You can't call a called fiber, but you can transfer directly to it,
        // which is why this check is gated on `isCall`. This way, after resuming a
        // suspended fiber, it will run and then return to the fiber that called it
        // and so on.
        if (fiber->caller != NULL) return vm->setError("Fiber has already been called.");
        if (fiber->state == FiberState::FIBER_ROOT) return vm->setError("Cannot call root fiber.");
        // Remember who ran it.
        fiber->caller = vm->vm->fiber;
    }
    if (fiber->numFrames == 0) {
        return vm->setErrorFormat("Cannot $ a finished fiber.", verb);
    }
    // When the calling fiber resumes, we'll store the result of the call in its
    // stack. If the call has two arguments (the fiber and the value), we only
    // need one slot for the result, so discard the other slot now.
    if (hasValue) vm->vm->fiber->stackTop--;
    if (fiber->numFrames == 1 &&
        fiber->frames[0].ip == fiber->frames[0].closure->fn->code.data) {
        // The fiber is being started for the first time. If its function takes a
        // parameter, bind an argument to it.
        if (fiber->frames[0].closure->fn->arity == 1) {
            fiber->stackTop[0] = hasValue ? args[1] : NULL_VAL;
            fiber->stackTop++;
        }
    } else {
        // The fiber is being resumed, make yield() or transfer() return the result.
        fiber->stackTop[-1] = hasValue ? args[1] : NULL_VAL;
    }
    vm->vm->fiber = fiber;
    vm->status = false;
    return hasValue ? args[1] : NULL_VAL;
}

static Value continueFiber(PrimitiveInterface* meth, ObjFiber* fiber, Value* args, bool isCall, 
                        bool hasValue, const char* verb) {
    // Make copy of the caller's stack.
    Value* stackStart = fiber->stack;
    // copy the new stack pointer
    Value* stackTop = fiber->stackTop;
    // copy the frames
    CallFrame* frame = fiber->frames;
    // copy the upvalues address within the stack
    ObjUpvalue* openUpvalues = fiber->openUpvalues;

    // Call the fiber 
    Value result = runFiber(meth, fiber, args, isCall, hasValue, verb);

    // If the fiber is done, clean it up.

    return result;
}

CRD_CODE primitiveMap fiberMetaMethods[] = {
    {"new(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return NULL_VAL;
        ObjClosure* closure = AS_CLOSURE(args[1]);
        if (closure->fn->arity > 1) {
            return meth->setError("Function cannot take more than one parameter.");
        }
        return OBJ_VAL(ObjFiber::create(meth->vm, closure));
    }},
    {"abort(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        meth->vm->fiber->error = args[1];
        meth->status = IS_NULL(args[1]);
        // If the error is explicitly null, it's not really an abort.
        return args[1];
    }},
    {"suspend()", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Switching to a null fiber tells the interpreter to stop and exit.
        meth->vm->fiber = nullptr;
        meth->status = false;
        return NULL_VAL;
    }},
    {"current", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(meth->vm->fiber);
    }},
    {"yield()", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* current = meth->vm->fiber;
        meth->vm->fiber = current->caller;
        // Unhook this fiber from the one that called it.
        current->caller = NULL;
        current->state = FiberState::FIBER_OTHER;
        if (meth->vm->fiber != NULL) {
            // Make the caller's run method return null.
            meth->vm->fiber->stackTop[-1] = NULL_VAL;
        }
        meth->status = false;
        return NULL_VAL;
    }},
    {"yield(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* current = meth->vm->fiber;
        meth->vm->fiber = current->caller;
        // Unhook this fiber from the one that called it.
        current->caller = NULL;
        current->state = FiberState::FIBER_OTHER;
        if (meth->vm->fiber != NULL) {
            // Make the caller's run method return the argument passed to yield.
            meth->vm->fiber->stackTop[-1] = args[1];
            // When the yielding fiber resumes, we'll store the result of the yield
            // call in its stack. Since Fiber.yield(value) has two arguments (the Fiber
            // class and the value) and we only need one slot for the result, discard
            // the other slot now.
            current->stackTop--;
        }
        meth->status = false;
        return NULL_VAL;
    }}};

CRD_CODE primitiveMap fiberMethods[] = {
    {"call()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, true, false, "call");
    }},
    {"call(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, true, true, "call");
    }},
    {"error", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (AS_FIBER(args[0])->error);
    }},
    {"isDone", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* runFiber = AS_FIBER(args[0]);
        return BOOL_VAL(runFiber->numFrames == 0 || runFiber->hasError());
    }},
    {"transfer()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, false, false, "transfer to");
    }},
    {"transfer(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, false, true, "transfer to");
    }},
    {"transferError(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, AS_FIBER(args[0]), args, false, true, "transfer to");
        meth->vm->fiber->error = args[1];
        meth->status = false;
        return NULL_VAL;
    }},
    {"try()", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, AS_FIBER(args[0]), args, true, false, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->vm->fiber->hasError()) meth->vm->fiber->state = FiberState::FIBER_TRY;
        meth->status = false;
        return NULL_VAL;
    }},
    {"try(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, AS_FIBER(args[0]), args, true, true, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->vm->fiber->hasError()) meth->vm->fiber->state = FiberState::FIBER_TRY;
        meth->status = false;
        return NULL_VAL;
    }}};

CRD_CODE primitiveFuncList fiberFuncs = {
    sizeof(fiberMethods) / sizeof(fiberMethods[0]),
    fiberMethods};

CRD_CODE primitiveFuncList fiberMetaFuncs = {
    sizeof(fiberMetaMethods) / sizeof(fiberMetaMethods[0]),
    fiberMetaMethods};

CRD_CODE extern void initialize_core_fiber(CoreInterface* core) {
    core->vm->fiberClass = core->setupBaseClass("Fiber", fiberFuncs, fiberMetaFuncs, core->empty);
}
} // namespace Cardinal