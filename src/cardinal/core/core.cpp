#include "core.h"

#include "validation.h"

#include <cfloat>
#include <format>
#include <cmath>

namespace Cardinal {

static std::string toStringHelper(PrimitiveInterface* meth, Value arg) {
    Value string = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, arg);
    if (!string.is<ObjType::STRING>()) return "[invalid toString]";
    else return string.as<ObjString>()->value();
}

#define DEF_METHOD(name, body) {name, PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value body }
#define DEF_PREDEFINED_METHOD(name, body) {name, PrimitiveType::DEFAULT, body}
#define DEF_STATIC_METHOD(name, body) {name, PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value body }
#define DEF_STATIC_PREDEFINED_METHOD(name, body) {name, PrimitiveType::STATIC, body}

#define MAKE_STRING(name) meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, name)
#define MAKE_STRING_BYTE(name, bytecount) meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, name, bytecount)

/**********************************************************
 * SETUP CLASS DIAGRAM
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> classMethods = {
    DEF_METHOD("name", { return MAKE_STRING(args[0].as<ObjClass>()->getName()); }),
    DEF_METHOD("supertype", { return args[0].as<ObjClass>()->getSuperclass() ? Value(args[0].as<ObjClass>()->getSuperclass()) : Value::Nil(); }),
    DEF_METHOD("toString", { return MAKE_STRING(args[0].as<ObjClass>()->getName()); })
};

CRD_CODE static std::vector<PrimitiveMap> classMetaMethods = {
    DEF_STATIC_METHOD("same(_,_)", { return Value(args[1] == args[2]); })
};

CRD_CODE static std::vector<PrimitiveMap> objectMethods = {
    DEF_METHOD("!", { return Value::False(); }),
    DEF_METHOD("==(_)", { return Value(args[0] == args[1]); }),
    DEF_METHOD("!=(_)", { return Value(args[0] != args[1]); }),
    DEF_METHOD("is(_)", {
         if (!args[1].is<ObjType::CLASS>()) return meth->setError("Right operand must be a class.");
         for (ObjClass* classObj = meth->env->getClass(args[0]); classObj; classObj = classObj->getSuperclass()) {
             if (args[1].as<ObjClass>() == classObj) return Value(true);
         }
         return Value(false);
     }),
    DEF_METHOD("toString", { return MAKE_STRING(std::string("instance of ") + args[0].asObj()->classObj->getName()); }),
    DEF_METHOD("type", { return Value(meth->env->getClass(args[0])); })
};

CRD_CODE ObjClass* CoreFunctionality::setupClassDiagram(ObjModule* coreModule) {
    // Define the root Object class. This has to be done a little specially because it has no superclass.
    ObjClass* cls = this->defineClass("Object");
    #if DEBUG_TRACE_CORE_LIBRARY
        this->m_env->write(std::format("Defining class: Object (superclass: None, metaClass: Object metaclass) with 0 fields\n"));
    #endif
    this->m_env->setClass(cls, ObjType::VAL_OBJ);
    for(PrimitiveMap& method : objectMethods) this->registerPrimitiveFunc(cls, method.name, method.prim, "");
    // Now we can define Class, which is a subclass of Object.
    ObjClass* clscls = this->defineClass("Class");
    this->m_env->setClass(clscls, ObjType::CLASS);
    clscls->bindSuperclass(*this->m_env, cls);
    #if DEBUG_TRACE_CORE_LIBRARY
        this->m_env->write(std::format("Defining class: Class (superclass: Object, metaClass: Class) with 0 fields\n"));
    #endif
    for(PrimitiveMap& method : classMethods) this->registerPrimitiveFunc(clscls, method.name, method.prim, "");
    // Finally, we can define Object's metaclass which is a subclass of Class.
    ObjClass* objectMetaclass = this->defineClass("Object metaclass");
    // Wire up the metaclass relationships now that all three classes are built.
    cls->classObj = objectMetaclass;
    objectMetaclass->classObj = clscls;
    clscls->classObj =  clscls;
    // Do this after wiring up the metaclasses so objectMetaclass doesn't get collected.
    objectMetaclass->bindSuperclass(*this->m_env, clscls);
    #if DEBUG_TRACE_CORE_LIBRARY
        this->m_env->write(std::format("Defining class: Object metaclass (superclass: Class, metaClass: Class) with 0 fields\n"));
    #endif
    for(PrimitiveMap& method : classMetaMethods) this->registerPrimitiveFunc(objectMetaclass, method.name, method.prim, "static ");
    return cls;
}

/**********************************************************
 * SEQUENCE
 **********************************************************
*/

#define FOR_LOOP(body, popNumber) \
    Value caller = meth->env->createRoot(args[0]); \
    Value iter = Value::Nil(); \
    while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) { \
        if (!meth->status) break; \
        Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter}); \
        body \
    } \
    meth->env->popRoot(popNumber); 

CRD_CODE static Value join(PrimitiveInterface* meth, Value* args, std::string sep) {
    bool first = true;
    std::string result = "";
    FOR_LOOP({
            if (!first) result += sep;
            first = false;
            result += toStringHelper(meth, element);
        }, 1)
    return MAKE_STRING(result);
}

CRD_CODE static std::vector<PrimitiveMap> sequenceMethods = {
    DEF_METHOD("all(_)", {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value predicate = meth->env->createRoot(args[1]);
        Value result = Value::True();
        Value iter = Value::Nil();
        Value caller = meth->env->createRoot(args[0]);
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            result = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, predicate, {element});
            if (result.isFalsy()) {
                meth->env->popRoot(2);
                return result;
            }
        }
        meth->env->popRoot(2);
        return result;
    }),
    DEF_METHOD("any(_)", {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value iter = Value::Nil();
        Value caller = meth->env->createRoot(args[0]);
        Value predicate = meth->env->createRoot(args[1]);
        Value result = Value::False();
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            result = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, predicate, {element});
            if (!result.isFalsy()) {
                meth->env->popRoot(2);
                return result;
            }
        }
        meth->env->popRoot(2);
        return result;
    }),
    DEF_METHOD("contains(_)", {
        Value iter = Value::Nil();
        Value caller = meth->env->createRoot(args[0]);
        Value argument = meth->env->createRoot(args[1]);
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (element == argument) {
                meth->env->popRoot(2);
                return Value::True();
            }
        }
        meth->env->popRoot(2);
        return Value::False();
    }),
    DEF_METHOD("count", {
        Value iter = Value::Nil();
        Value caller = meth->env->createRoot(args[0]);
        int count = 0;
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            count++;
        }
        meth->env->popRoot(1);
        return Value((double)count);
    }),
    DEF_METHOD("count(_)", {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value iter = Value::Nil();
        Value caller = meth->env->createRoot(args[0]);
        Value predicate = meth->env->createRoot(args[1]);
        int count = 0;
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            Value result = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, predicate, {element});
            if (!result.isFalsy()) count++;
        }
        meth->env->popRoot(2);
        return Value((double)count);
    }),
    DEF_METHOD("each(_)", {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value iter = Value::Nil();
        Value caller = meth->env->createRoot(args[0]);
        Value predicate = meth->env->createRoot(args[1]);
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, predicate, {element});
        }
        meth->env->popRoot(2);
        return Value::Nil();
    }),
    DEF_METHOD("isEmpty", {
        Value iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0], {Value::Nil()});
        return Value(iter.isFalsy());
    }),
    DEF_METHOD("map(_)", {
        if (!Validation::validateFn(meth, args[1], "Transformation")) return Value::Nil();
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "MapSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        instance->setField(1, args[1]);
        return Value(instance);
    }),
    DEF_METHOD("skip(_)", {
        if (!Validation::validateInt(meth, args[1], "Count")) return Value::Nil();
        if (args[1].asNum() < 0) return meth->setError("Count must be a non-negative integer.");
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "SkipSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        instance->setField(1, args[1]);
        return Value(instance);
    }),
    DEF_METHOD("take(_)", {
        if (!Validation::validateInt(meth, args[1], "Count")) return Value::Nil();
        if (args[1].asNum() < 0) return meth->setError("Count must be a non-negative integer.");
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "TakeSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        instance->setField(1, args[1]);
        return Value(instance);
    }),
    DEF_METHOD("where(_)", {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "WhereSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        instance->setField(1, args[1]);
        return Value(instance);
    }),
    DEF_METHOD("reduce(_,_)", {
        if (!Validation::validateFn(meth, args[2], "Reducer")) return Value::Nil();
        Value reducer = meth->env->createRoot(args[2]);
        Value caller = meth->env->createRoot(args[0]);
        Value iter = Value::Nil();
        Value accumulator = meth->env->createRoot(args[1]);
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            meth->env->popRoot(1);
            accumulator = meth->env->createRoot(meth->env->runMethodArgs(meth->fiber, meth->env->call2Symbol, meth->status, reducer, {accumulator, element}));
        }
        meth->env->popRoot(3);
        return accumulator;
    }),
    DEF_METHOD("reduce(_)", {
        if (!Validation::validateFn(meth, args[1], "Reducer")) return Value::Nil();
        Value reducer = meth->env->createRoot(args[1]);
        Value caller = meth->env->createRoot(args[0]);
        Value iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {Value::Nil()});
        if (iter.isFalsy()) return meth->setError("Can't reduce an empty sequence.");
        Value accumulator = meth->env->createRoot(meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter}));
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            meth->env->popRoot(1);
            accumulator = meth->env->createRoot(meth->env->runMethodArgs(meth->fiber, meth->env->call2Symbol, meth->status, reducer, {accumulator, element}));
        }
        meth->env->popRoot(3);
        return accumulator;
    }),
    DEF_METHOD("join()", { return join(meth, args, ""); }),
    DEF_METHOD("join(_)", {
        if (!Validation::validateString(meth, args[1], "Separator")) return Value::Nil();
        return join(meth, args, args[1].as<ObjString>()->value());
    }),
    DEF_METHOD("toList", {
        Value iter = Value::Nil();
        Value caller = meth->env->createRoot(args[0]);
        Value element = meth->env->createRoot(Value::Nil());
        ObjList* result = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, 0);
        meth->env->pushRoot(result);
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            result->append(element);
        }
        meth->env->popRoot(3);
        return Value(result);
    })
};

/**********************************************************
 * BOOL
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> boolMethods = {
    DEF_METHOD("!", { return Value(!args[0].asBool()); }),
    DEF_METHOD("toString", { return MAKE_STRING(args[0].asBool() ? "true" : "false"); })
};

/**********************************************************
 * FIBER
 **********************************************************
*/

// Transfer execution to [fiber] coming from the current fiber whose stack has [args].
// [isCall] is true if [fiber] is being called and not transferred.
// [hasValue] is true if a value in [args] is being passed to the new fiber.
// Otherwise, `null` is implicitly being passed.
static Value runFiber(PrimitiveInterface* vm, ObjFiber* fiber, Value* args, bool isCall, bool hasValue, const char* verb) {
    if (fiber->hasError()) return vm->setError(std::string("Cannot ") + verb + " an aborted fiber.");
    if (isCall) {
        // You can't call a called fiber, but you can transfer directly to it,
        // which is why this check is gated on `isCall`. This way, after resuming a
        // suspended fiber, it will run and then return to the fiber that called it
        // and so on.
        if (fiber->getCaller() != nullptr) return vm->setError("Fiber has already been called.");
        if (fiber->getState() == FiberState::ROOT) return vm->setError("Cannot call root fiber.");
        // Remember who ran it.
        fiber->setCaller(vm->fiber);
    }
    if (fiber->getFrameCount() == 0) return vm->setError(std::string("Cannot ") + verb + " a finished fiber.");
    // When the calling fiber resumes, we'll store the result of the call in its
    // stack. If the call has two arguments (the fiber and the value), we only
    // need one slot for the result, so discard the other slot now.
    if (hasValue) vm->fiber->dropStack();
    if (fiber->getFrameCount() == 1 &&
        fiber->getFrame(0).onStartup()) {
        // The fiber is being started for the first time. If its function takes a
        // parameter, bind an argument to it.
        if (fiber->getFrame(0).getArity() == 1) fiber->pushStack(hasValue ? args[1] : Value::Nil());
    } else {
        // The fiber is being resumed, make yield() or transfer() return the result.
        fiber->returnValue(hasValue ? args[1] : Value::Nil());
    }
    vm->fiber = fiber;
    vm->status = false;
    return hasValue ? args[1] : Value::Nil();
}

static std::vector<PrimitiveMap> fiberMethods = {
    DEF_STATIC_METHOD("new(_)", {
        if (!Validation::validateFn(meth, args[1], "Argument")) return Value::Nil();
        ObjClosure* closure = args[1].as<ObjClosure>();
        if (closure->getArity() > 1) {
            return meth->setError("Function cannot take more than one parameter.");
        }
        return Value(meth->env->create<ObjFiber>(MemoryTag::OBJ_FIBER, *meth->env, closure));
    }),
    DEF_STATIC_METHOD("abort(_)", {
        if (args[1].isNil()) return args[1];
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        meth->fiber->setError(args[1].as<ObjString>()->value());
        meth->status = args[1].isNil();
        return args[1];
    }),
    DEF_STATIC_METHOD("suspend()", {
        meth->fiber = nullptr;
        meth->status = false;
        return Value::Nil();
    }),
    DEF_STATIC_METHOD("current", { return Value(meth->fiber); }),
    DEF_STATIC_METHOD("yield()", {
        ObjFiber* current = meth->fiber;
        meth->fiber = current->getCaller();
        // Unhook this fiber from the one that called it.
        current->resetCaller();
        current->setState(FiberState::OTHER);
        if (meth->fiber != nullptr) {
            // Make the caller's run method return null.
            meth->fiber->returnValue(Value::Nil());
        }
        meth->status = false;
        return Value::Nil();
    }),
    DEF_STATIC_METHOD("yield(_)", {
        ObjFiber* current = meth->fiber;
        meth->fiber = current->getCaller();
        // Unhook this fiber from the one that called it.
        current->resetCaller();
        current->setState(FiberState::OTHER);
        if (meth->fiber != nullptr) {
            // Make the caller's run method return the argument passed to yield.
            meth->fiber->returnValue(args[1]);
            // When the yielding fiber resumes, we'll store the result of the yield
            // call in its stack. Since Fiber.yield(value) has two arguments (the Fiber
            // class and the value) and we only need one slot for the result, discard
            // the other slot now.
            current->dropStack();
        }
        meth->status = false;
        return Value::Nil();
    }),
    DEF_METHOD("call()", { return runFiber(meth, args[0].as<ObjFiber>(), args, true, false, "call"); }),
    DEF_METHOD("call(_)", { return runFiber(meth, args[0].as<ObjFiber>(), args, true, true, "call"); }),
    DEF_METHOD("error", {
        if (args[0].as<ObjFiber>()->hasError()) return MAKE_STRING(args[0].as<ObjFiber>()->getError());
        return Value::Nil();
    }),
    DEF_METHOD("isDone", { return Value(args[0].as<ObjFiber>()->getFrameCount() == 0 || args[0].as<ObjFiber>()->hasError()); }),
    DEF_METHOD("transfer()", { return runFiber(meth, args[0].as<ObjFiber>(), args, false, false, "transfer to"); }),
    DEF_METHOD("transfer(_)", { return runFiber(meth, args[0].as<ObjFiber>(), args, false, true, "transfer to"); }),
    DEF_METHOD("transferError(_)", {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        runFiber(meth, args[0].as<ObjFiber>(), args, false, true, "transfer to");
        meth->fiber->setError(args[1].as<ObjString>()->value());
        meth->status = false;
        return Value::Nil();
    }),
    DEF_METHOD("try()", {
        runFiber(meth, args[0].as<ObjFiber>(), args, true, false, "try");
        if (!meth->fiber->hasError()) meth->fiber->setState(FiberState::TRY);
        meth->status = false;
        return Value::Nil();
    }),
    DEF_METHOD("try(_)", {
        runFiber(meth, args[0].as<ObjFiber>(), args, true, true, "try");
        if (!meth->fiber->hasError()) meth->fiber->setState(FiberState::TRY);
        meth->status = false;
        return Value::Nil();
    })
};

/**********************************************************
 * FN
 **********************************************************
*/

static Value call_fn(PrimitiveInterface* meth, Value* args, int numArgs) {
    meth->fiber->callFunction(args[0].as<ObjClosure>(), numArgs + 1);
    meth->status = false;
    return Value::Nil();
}

static Value call_recursive(PrimitiveInterface* meth, Value* args, int numArgs) {
    if (numArgs != meth->fiber->getTopFrame().getArity()) {
        return meth->setError(std::format("Function expects {} argument(s).", meth->fiber->getTopFrame().getArity()));
    }
    meth->fiber->callFunction(meth->fiber->getTopFrame().getClosure(), numArgs + 1);
    meth->status = false;
    return Value::Nil();
}

#define DEF_FN_CALL(name, nargs, call_fn) {name, PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, nargs); }}
#define DEF_STATIC_FN_CALL(name, nargs, call_fn) {name, PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, nargs); }}

static std::vector<PrimitiveMap> fnMethods = {
    DEF_FN_CALL("call()", 0, call_fn),
    DEF_FN_CALL("call(_)", 1, call_fn),
    DEF_FN_CALL("call(_,_)", 2, call_fn),
    DEF_FN_CALL("call(_,_,_)", 3, call_fn),
    DEF_FN_CALL("call(_,_,_,_)", 4, call_fn),
    DEF_FN_CALL("call(_,_,_,_,_)", 5, call_fn),
    DEF_FN_CALL("call(_,_,_,_,_,_)", 6, call_fn),
    DEF_STATIC_METHOD("new(_)", { return Validation::validateFn(meth, args[1], "Argument") ? args[1] : Value::Nil(); }),
    DEF_STATIC_FN_CALL("call()", 0, call_recursive),
    DEF_STATIC_FN_CALL("call(_)", 1, call_recursive),
    DEF_STATIC_FN_CALL("call(_,_)", 2, call_recursive),
    DEF_STATIC_FN_CALL("call(_,_,_)", 3, call_recursive),
    DEF_STATIC_FN_CALL("call(_,_,_,_)", 4, call_recursive),
    DEF_STATIC_FN_CALL("call(_,_,_,_,_)", 5, call_recursive),
    DEF_STATIC_FN_CALL("call(_,_,_,_,_,_)", 6, call_recursive),
    DEF_METHOD("arity", { return Value((double)args[0].as<ObjClosure>()->getArity()); }),
    DEF_METHOD("toString", { return MAKE_STRING("<fn>"); })
};

#undef DEF_FN_CALL
#undef DEF_STATIC_FN_CALL

/**********************************************************
 * LIST
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> listMethods = {
    DEF_STATIC_METHOD("filled(_,_)", {
        if (!Validation::validateInt(meth, args[1], "Size")) return Value::Nil();
        if (args[1].asNum() < 0) return meth->setError("Size cannot be negative.");
        u32 size = (u32)args[1].asNum();
        ObjList* list = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, size);
        for (u32 i = 0; i < size; i++) {
            list->append(args[2]);
        }
        return Value(list);
    }),
    DEF_STATIC_METHOD("new()", { return Value(meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, 0)); }),
    DEF_METHOD("add(_)", {
        args[0].as<ObjList>()->append(args[1]);
        return (args[1]);
    }),
    DEF_METHOD("addCore_(_)", {
        args[0].as<ObjList>()->append(args[1]);
        return (args[0]);
    }),
    DEF_METHOD("clear()", {
        args[0].as<ObjList>()->clear();
        return Value::Nil();
    }),
    DEF_METHOD("count", { return Value((double)args[0].as<ObjList>()->count()); }),
    DEF_METHOD("insert(_,_)", {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count() + 1, "Index");
        if (index == u32_max) return Value::Nil();
        list->insert(args[2], index);
        return (args[2]);
    }),
    DEF_METHOD("iterate(_)", {
        ObjList* list = args[0].as<ObjList>();
        if (args[1].isNil()) {
            if (list->count() == 0) return Value::False();
            return Value((double)0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
        double index = args[1].asNum();
        if (index < 0 || index >= list->count() - 1) return Value::False();
        return Value((double)index + 1);
    }),
    DEF_METHOD("iteratorValue(_)", {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Iterator");
        if (index == u32_max) return Value::Nil();
        return (list->get(index));
    }),
    DEF_METHOD("removeAt(_)", {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Index");
        if (index == u32_max) return Value::Nil();
        return (list->removeAt(index));
    }),
    DEF_METHOD("remove(_)", {
        ObjList* list = args[0].as<ObjList>();
        int index = list->indexOf(args[1]);
        if (index == -1) return Value::Nil();
        return (list->removeAt(index));
    }),
    DEF_METHOD("indexOf(_)", { return Value((double)args[0].as<ObjList>()->indexOf(args[1])); }),
    DEF_METHOD("swap(_,_)", {
        ObjList* list = args[0].as<ObjList>();
        u32 indexA = Validation::validateIndex(meth, args[1], list->count(), "Index 0");
        if (indexA == u32_max) return Value::Nil();
        u32 indexB = Validation::validateIndex(meth, args[2], list->count(), "Index 1");
        if (indexB == u32_max) return Value::Nil();
        Value a = list->get(indexA);
        list->set(indexA, list->get(indexB));
        list->set(indexB, a);
        return Value::Nil();
    }),
    DEF_METHOD("[_]", {
        ObjList* list = args[0].as<ObjList>();
        if (args[1].isNum()) {
            u32 index = Validation::validateIndex(meth, args[1], list->count(), "Subscript");
            if (index == u32_max) return Value::Nil();
            return (list->get(index));
        }
        if (!args[1].is<ObjType::RANGE>()) {
            return meth->setError("Subscript must be a number or a range.");
        }
        int step;
        u32 count = list->count();
        u32 start = Validation::calculateRange(meth, args[1].as<ObjRange>(), &count, &step);
        if (start == u32_max) return Value::Nil();
        ObjList* result = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, count);
        for (u32 i = 0; i < count; i++) {
            result->append(list->get(start + i * step));
        }
        return Value(result);
    }),
    DEF_METHOD("[_]=(_)", {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Subscript");
        if (index == u32_max) return Value::Nil();
        list->set(index, args[2]);
        return (args[2]);
    }),
    DEF_METHOD("toString", {
        ObjList* list = args[0].as<ObjList>();
        meth->env->pushRoot(list);
        std::string result = "[";
        for (u32 i = 0; i < list->count(); i++) {
            if (i > 0) result += ", ";
            result += toStringHelper(meth, list->get(i));
        }
        result += "]";
        meth->env->popRoot(1);
        return MAKE_STRING(result);
    }),
    DEF_METHOD("+(_)", {
        ObjList* list = args[0].as<ObjList>();
        ObjList* result = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, list->count());
        meth->env->pushRoot(result);
        for (u32 i = 0; i < list->count(); i++) result->append(list->get(i));
        Value iter = Value::Nil();
        Value caller = meth->env->createRoot(args[1]);
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            result->append(element);   
        }
        meth->env->popRoot(2);
        return Value(result);
    })
};

/**********************************************************
 * MAP
 **********************************************************
*/
CRD_CODE static std::vector<PrimitiveMap> mapMethods = {
    DEF_STATIC_METHOD("new()", {
        return Value(meth->env->create<ObjMap>(MemoryTag::OBJ_MAP, *meth->env));
    }),
    DEF_METHOD("[_]", {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        ObjMap* map = args[0].as<ObjMap>();
        Value value = map->get(args[1]);
        if (value.isUndefined()) return Value::Nil();
        return (value);
    }),
    DEF_METHOD("[_]=(_)", {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        args[0].as<ObjMap>()->set(args[1], args[2]);
        return (args[2]);
    }),
    DEF_METHOD("addCore_(_,_)", {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        args[0].as<ObjMap>()->set(args[1], args[2]);
        return (args[0]);
    }),
    DEF_METHOD("clear()", {
        args[0].as<ObjMap>()->clear();
        return Value::Nil();
    }),
    DEF_METHOD("containsKey(_)", {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        return Value(!args[0].as<ObjMap>()->get(args[1]).isUndefined());
    }),
    DEF_METHOD("count", {
        return Value((double)args[0].as<ObjMap>()->count());
    }),
    DEF_METHOD("iterate(_)", {
        ObjMap* map = args[0].as<ObjMap>();
        if (map->count() == 0) return Value::False();
        u32 index = 0;
        if (!args[1].isNil()) {
            if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
            if (args[1].asNum() < 0) return Value::False();
            index = (u32)args[1].asNum();
            if (index >= map->capacity()) return Value::False();
            index++;
        }
        return map->getIterIndex(index);
    }),
    DEF_METHOD("remove(_)", {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        return (args[0].as<ObjMap>()->removeKey(args[1]));
    }),
    DEF_METHOD("keyIteratorValue_(_)", {
        ObjMap* map = args[0].as<ObjMap>();
        u32 index = Validation::validateIndex(meth, args[1], map->maxIterIndex(), "Iterator");
        if (index == u32_max) return Value::Nil();
        Value res = map->getElementKey(index);
        if (res.isUndefined()) return meth->setError("Invalid map iterator.");
        return res;
    }),
    DEF_METHOD("valueIteratorValue_(_)", {
        ObjMap* map = args[0].as<ObjMap>();
        u32 index = Validation::validateIndex(meth, args[1], map->maxIterIndex(), "Iterator");
        if (index == u32_max) return Value::Nil();
        Value res = map->getElementValue(index);
        if (res.isUndefined()) return meth->setError("Invalid map iterator.");
        return res;
    }),
    DEF_METHOD("keys", {
        Value mapKeySequence = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "MapKeySequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, mapKeySequence.as<ObjClass>());
        instance->setField(0, args[0]);
        return Value(instance);
    }),
    DEF_METHOD("values", {
        Value mapValueSequence = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "MapValueSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, mapValueSequence.as<ObjClass>());
        instance->setField(0, args[0]);
        return Value(instance);
    }),
    DEF_METHOD("iteratorValue(_)", {
        Value mapEntry = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "MapEntry");
        ObjMap* map = args[0].as<ObjMap>();
        u32 index = Validation::validateIndex(meth, args[1], map->maxIterIndex(), "Iterator");
        if (index == u32_max) return Value::Nil();
        Value resKey = map->getElementKey(index);
        Value resVal = map->getElementValue(index);
        if (resKey.isUndefined() || resVal.isUndefined()) return meth->setError("Invalid map iterator.");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, mapEntry.as<ObjClass>());
        instance->setField(0, resKey);
        instance->setField(1, resVal);
        return Value(instance);
    }),
    DEF_METHOD("toString", {
        ObjMap* map = args[0].as<ObjMap>();
        meth->env->pushRoot(map);
        std::string result = "{";
        bool first = true;
        for (u32 i = 0; i < map->capacity(); i++) {
            if (map->getElementKey(i).isUndefined()) continue;
            if (!first) result += ", ";
            first = false;
            result += toStringHelper(meth, map->getElementKey(i)) + ": " + toStringHelper(meth, map->getElementValue(i));
        }
        result += "}";
        meth->env->popRoot();
        return MAKE_STRING(result);
    })
};

/**********************************************************
 * Nil
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> nilMethods = {
    DEF_METHOD("!", { return Value::True(); }),
    DEF_METHOD("toString", { return MAKE_STRING("nil"); })
};

/**********************************************************
 * NUM
 **********************************************************
*/

#define NUM_BINARY_OP(symbol, op) \
    DEF_METHOD(symbol, { \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil(); \
        return Value(args[0].asNum() op args[1].asNum()); \
    })

#define NUM_COMPARE_OP(symbol, op) \
    DEF_METHOD(symbol, { \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil(); \
        return Value(args[0].asNum() op args[1].asNum()); \
    })

#define NUM_BITWISE_OP(symbol, op) \
    DEF_METHOD(symbol, { \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil(); \
        u32 left = (u32)args[0].asNum(); \
        u32 right = (u32)args[1].asNum(); \
        return Value((double)(left op right)); \
    })

CRD_CODE static std::vector<PrimitiveMap> numMethods = {
    DEF_STATIC_METHOD("fromString(_)", {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[1].as<ObjString>();
        if (string->length() == 0) return Value::Nil();
        errno = 0;
        char* end;
        double number = strtod(string->value().c_str(), &end);
        while (*end != '\0' && isspace((unsigned char)*end)) end++;
        if (errno == ERANGE) return meth->setError("Number literal is too large.");
        if (end < string->value().c_str() + string->length()) return Value::Nil();
        return Value((double)number);
    }),
    DEF_STATIC_METHOD("infinity", { return Value((double)INFINITY); }),
    DEF_STATIC_METHOD("nan", { return Value::NaN(); }),
    DEF_STATIC_METHOD("pi", { return Value((double)3.14159265358979323846264338327950288); }),
    DEF_STATIC_METHOD("tau", { return Value((double)6.28318530717958647692528676655900577); }),
    DEF_STATIC_METHOD("largest", { return Value((double)DBL_MAX); }),
    DEF_STATIC_METHOD("smallest", { return Value((double)DBL_MIN); }),
    DEF_STATIC_METHOD("maxSafeInteger", { return Value((double)9007199254740991.0); }),
    DEF_STATIC_METHOD("minSafeInteger", { return Value((double)-9007199254740991.0); }),
    NUM_BINARY_OP("-(_)", -),
    NUM_BINARY_OP("+(_)", +),
    NUM_BINARY_OP("*(_)", *),
    NUM_BINARY_OP("/(_)", /),
    NUM_COMPARE_OP("<(_)", <),
    NUM_COMPARE_OP("<=(_)", <=),
    NUM_COMPARE_OP(">(_)", >),
    NUM_COMPARE_OP(">=(_)", >=),
    NUM_BITWISE_OP("&(_)", &),
    NUM_BITWISE_OP("|(_)", |),
    NUM_BITWISE_OP("^(_)", ^),
    NUM_BITWISE_OP("<<(_)", <<),
    NUM_BITWISE_OP(">>(_)", >>),
    DEF_METHOD("abs", { return Value((double)fabs(args[0].asNum())); }),
    DEF_METHOD("ceil", { return Value((double)ceil(args[0].asNum())); }),
    DEF_METHOD("floor", { return Value((double)floor(args[0].asNum())); }),
    DEF_METHOD("-", { return Value((double)-args[0].asNum()); }),
    DEF_METHOD("round", { return Value((double)round(args[0].asNum())); }),
    DEF_METHOD("sqrt", { return Value((double)sqrt(args[0].asNum())); }),
    DEF_METHOD("log", { return Value((double)log(args[0].asNum())); }),
    DEF_METHOD("log2", { return Value((double)log2(args[0].asNum())); }),
    DEF_METHOD("exp", { return Value((double)exp(args[0].asNum())); }),
    DEF_METHOD("%(_)", {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value((double)fmod(args[0].asNum(), args[1].asNum()));
    }),
    DEF_METHOD("==(_)", {
        if (!args[1].isNum()) return Value::False();
        return Value(args[0].asNum() == args[1].asNum());
    }),
    DEF_METHOD("!=(_)", {
        if (!args[1].isNum()) return Value::True();
        return Value(args[0].asNum() != args[1].asNum());
    }),
    DEF_METHOD("~", { return Value((double)~(u32)args[0].asNum()); }),
    DEF_METHOD("..(_)", {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return Value::Nil();
        double from = args[0].asNum();
        double to = args[1].asNum();
        return Value(meth->env->create<ObjRange>(MemoryTag::OBJ_RANGE, *meth->env, from, to, true));
    }),
    DEF_METHOD("...(_)", {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return Value::Nil();
        double from = args[0].asNum();
        double to = args[1].asNum();
        return Value(meth->env->create<ObjRange>(MemoryTag::OBJ_RANGE, *meth->env, from, to, false));
    }),
    DEF_METHOD("min(_)", {
        if (!Validation::validateNum(meth, args[1], "Other value")) return Value::Nil();
        double value = args[0].asNum();
        double other = args[1].asNum();
        return Value((double)value <= other ? value : other);
    }),
    DEF_METHOD("max(_)", {
        if (!Validation::validateNum(meth, args[1], "Other value")) return Value::Nil();
        double value = args[0].asNum();
        double other = args[1].asNum();
        return Value((double)value > other ? value : other);
    }),
    DEF_METHOD("clamp(_,_)", {
        if (!Validation::validateNum(meth, args[1], "Min value")) return Value::Nil();
        if (!Validation::validateNum(meth, args[2], "Max value")) return Value::Nil();
        double value = args[0].asNum();
        double min = args[1].asNum();
        double max = args[2].asNum();
        double result = (value < min) ? min : ((value > max) ? max : value);
        return Value((double)result);
    }),
    DEF_METHOD("pow(_)", {
        if (!Validation::validateNum(meth, args[1], "Power value")) return Value::Nil();
        return Value((double)pow(args[0].asNum(), args[1].asNum()));
    }),
    DEF_METHOD("fraction", {
        double unused;
        return Value((double)modf(args[0].asNum(), &unused));
    }),
    DEF_METHOD("isInfinity", { return Value(std::isinf(args[0].asNum())); }),
    DEF_METHOD("isInteger", {
        double value = args[0].asNum();
        if (std::isnan(value) || std::isinf(value)) return Value::False();
        return Value(trunc(value) == value);
    }),
    DEF_METHOD("isNan", { return Value(std::isnan(args[0].asNum())); }),
    DEF_METHOD("sign", {
        double value = args[0].asNum();
        if (value > 0) return Value((double)1);
        else if (value < 0) return Value((double)-1);
        else return Value((double)0);
    }),
    DEF_METHOD("toString", {
        if (std::isnan(args[0].asNum())) return MAKE_STRING("nan");
        if (std::isinf(args[0].asNum())) {
            if (args[0].asNum() > 0.0) return MAKE_STRING("infinity");
            else return MAKE_STRING("-infinity");
        }
        return MAKE_STRING(std::format("{:.14g}", args[0].asNum()));
    }),
    DEF_METHOD("truncate", {
        double integer;
        modf(args[0].asNum(), &integer);
        return Value((double)integer);
    })
};

#undef NUM_BINARY_OP
#undef NUM_COMPARE_OP
#undef NUM_BITWISE_OP

/**********************************************************
 * RANGE
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> rangeMethods = {
    DEF_METHOD("from", { return Value((double)args[0].as<ObjRange>()->getFrom()); }),
    DEF_METHOD("to", { return Value((double)args[0].as<ObjRange>()->getTo()); }),
    DEF_METHOD("min", {
        ObjRange* range = args[0].as<ObjRange>();
        return Value((double)fmin(range->getFrom(), range->getTo()));
    }),
    DEF_METHOD("max", {
        ObjRange* range = args[0].as<ObjRange>();
        return Value((double)fmax(range->getFrom(), range->getTo()));
    }),
    DEF_METHOD("isInclusive", { return Value(args[0].as<ObjRange>()->isInclusive()); }),
    DEF_METHOD("iterate(_)", {
        ObjRange* range = args[0].as<ObjRange>();
        // Special case: empty range.
        if (range->getFrom() == range->getTo() && !range->isInclusive()) return Value::False();
        // Start the iteration.
        if (args[1].isNil()) return Value((double)range->getFrom());
        if (!Validation::validateNum(meth, args[1], "Iterator")) return Value::Nil();
        double iterator = args[1].asNum();
        // Iterate towards [to] from [from].
        if (range->getFrom() < range->getTo()) {
            iterator++;
            if (iterator > range->getTo()) return Value::False();
        } else {
            iterator--;
            if (iterator < range->getTo()) return Value::False();
        }
        if (!range->isInclusive() && iterator == range->getTo()) return Value::False();
        return Value((double)iterator);
    }),
    DEF_METHOD("iteratorValue(_)", {
        // Assume the iterator is a number so that is the value of the range.
        return (args[1]);
    }),
    DEF_METHOD("toString", {
        ObjRange* range = args[0].as<ObjRange>();
        std::string res = std::format("{}{}{}", range->getFrom(), range->isInclusive() ? ".." : "...", range->getTo());
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, res));
    })
};

/**********************************************************
 * STRING
 **********************************************************
*/
CRD_CODE static std::vector<PrimitiveMap> stringMethods = {
    DEF_STATIC_METHOD("fromCodePoint(_)", {
        if (!Validation::validateInt(meth, args[1], "Code point")) return Value::Nil();
        int codePoint = (int)args[1].asNum();
        if (codePoint < 0) {
            return meth->setError("Code point cannot be negative.");
        } else if (codePoint > 0x10ffff) {
            return meth->setError("Code point cannot be greater than 0x10ffff.");
        }
        int length = UTF8Coder::encodeNumBytes(codePoint);
        ObjString* string = meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, length);
        UTF8Coder::encode(codePoint, (u8*)string->value().c_str());
        return Value(string);
    }),
    DEF_STATIC_METHOD("fromByte(_)", {
        if (!Validation::validateInt(meth, args[1], "Byte")) return Value::Nil();
        int byte = (int)args[1].asNum();
        if (byte < 0) {
            return meth->setError("Byte cannot be negative.");
        } else if (byte > 0xff) {
            return meth->setError("Byte cannot be greater than 0xff.");
        }
        ObjString* string = meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, std::string(1, (char)byte));
        return Value(string);
    }),
    DEF_METHOD("byteAt_(_)", {
        ObjString* string = args[0].as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        return Value((double)(u8)string->value()[index]);
    }),
    DEF_METHOD("byteCount_", {
        return Value((double)args[0].as<ObjString>()->length());
    }),
    DEF_METHOD("codePointAt_(_)", {
        ObjString* string = args[0].as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        const u8* bytes = (u8*)string->value().c_str();
        if ((bytes[index] & 0xc0) == 0x80) return Value((double)-1);
        return Value((double)UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index));
    }),
    DEF_METHOD("contains(_)", {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        return Value(string->value().find(search->value()) != std::string::npos);
    }),
    DEF_METHOD("endsWith(_)", {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        if (search->length() > string->length()) return Value::False();
        return Value(string->value().ends_with(search->value()));
    }),
    DEF_METHOD("indexOf(_)", {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        size_t index = string->value().find(search->value());
        return Value((double)(index == std::string::npos ? -1 : (int)index));
    }),
    DEF_METHOD("indexOf(_,_)", {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        u32 start = Validation::validateIndex(meth, args[2], string->length(), "Start");
        if (start == u32_max) return Value::Nil();
        size_t index = string->value().find(search->value(), start);
        return Value((double)(index == std::string::npos ? -1 : (int)index));
    }),
    DEF_METHOD("hash", {
        ObjString* string = args[0].as<ObjString>();
        return Value((double)ObjString::hashString(string->value()));
    }),
    DEF_METHOD("iterate(_)", {
        ObjString* string = args[0].as<ObjString>();
        if (args[1].isNil()) {
            if (string->length() == 0) return Value::False();
            return Value((double)0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
        if (args[1].asNum() < 0) return Value::False();
        u32 index = (u32)args[1].asNum();
        do {
            index++;
            if (index >= string->length()) return Value::False();
        } while ((string->value()[index] & 0xc0) == 0x80);
        return Value((double)index);
    }),
    DEF_METHOD("iterateByte_(_)", {
        ObjString* string = args[0].as<ObjString>();
        if (args[1].isNil()) {
            if (string->length() == 0) return Value::False();
            return Value((double)0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
        if (args[1].asNum() < 0) return Value::False();
        u32 index = (u32)args[1].asNum();
        index++;
        if (index >= string->length()) return Value::False();
        return Value((double)index);
    }),
    DEF_METHOD("iteratorValue(_)", {
        ObjString* string = args[0].as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Iterator");
        if (index == u32_max) return Value::Nil();
        int codePoint = UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index);
        if (codePoint == -1) {
            char bytes[2];
            bytes[0] = string->value()[index];
            bytes[1] = '\0';
            return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, bytes, 1));
        }
        int length = UTF8Coder::encodeNumBytes(codePoint);
        ObjString* res = meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, length);
        UTF8Coder::encode(codePoint, (u8*)res->value().c_str());
        res->makeHash();
        return Value(res);
    }),
    DEF_METHOD("startsWith(_)", {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        if (search->length() > string->length()) return Value::False();
        return Value(string->value().starts_with(search->value()));
    }),
    DEF_METHOD("+(_)", {
        if (!Validation::validateString(meth, args[1], "Right operand")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* other = args[1].as<ObjString>();
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, string->value() + other->value()));
    }),
    DEF_METHOD("[_]", {
        ObjString* string = args[0].as<ObjString>();
        if (args[1].isNum()) {
            int index = Validation::validateIndex(meth, args[1], string->length(), "Subscript");
            if (index == -1) return Value::Nil();
            int codePoint = UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index);
            if (codePoint == -1) {
                char bytes[2];
                bytes[0] = string->value()[index];
                bytes[1] = '\0';
                return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, bytes, 1));
            }
            int length = UTF8Coder::encodeNumBytes(codePoint);
            ObjString* string = meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, length);
            UTF8Coder::encode(codePoint, (u8*)string->value().c_str());
            string->makeHash();
            return Value(string);
        }
        if (!args[1].is<ObjType::RANGE>()) {
            return meth->setError("Subscript must be a number or a range.");
        }
        int step;
        u32 count = string->length();
        int start = Validation::calculateRange(meth, args[1].as<ObjRange>(), &count, &step);
        if (start == -1) return Value::Nil();
        u8* from = (u8*)string->value().c_str();
        int length = 0;
        for (u32 i = 0; i < count; i++) {
            length += UTF8Coder::decodeNumBytes(from[start + i * step]);
        }
        ObjString* result = meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, length);
        result->value()[length] = '\0';
        u8* to = (u8*)result->value().c_str();
        for (u32 i = 0; i < count; i++) {
            int index = start + i * step;
            int codePoint = UTF8Coder::decode(from + index, string->length() - index);
            if (codePoint != -1) {
                to += UTF8Coder::encode(codePoint, to);
            }
        }
        result->makeHash();
        return Value(result);
    }),
    DEF_METHOD("toString", { return (args[0]); }),
    DEF_METHOD("bytes", {
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "StringByteSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        return Value(instance);
    }),
    DEF_METHOD("codePoints", {
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "StringCodePointSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        return Value(instance);
    })
};

/**********************************************************
 * HELPER CLASSES
 **********************************************************
*/

#define DEFINE_MAP_SEQUENCE_METHODS(NAME, SYMBOL) \
CRD_CODE static std::vector<PrimitiveMap> NAME##Methods = { \
    DEF_STATIC_METHOD("new(_)", { \
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>()); \
        instance->setField(0, args[1]); \
        return Value(instance); \
    }), \
    DEF_METHOD("iterate(_)", { \
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]}); \
    }), \
    DEF_METHOD("iteratorValue(_)", { \
        return meth->env->runMethodArgs(meth->fiber, meth->env->SYMBOL, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]}); \
    }) \
};

DEFINE_MAP_SEQUENCE_METHODS(mapValueSequence, valueIteratorValue_Symbol)
DEFINE_MAP_SEQUENCE_METHODS(mapKeySequence, keyIteratorValue_Symbol)

#undef DEFINE_MAP_SEQUENCE_METHODS

CRD_CODE static std::vector<PrimitiveMap> stringByteSequenceMethods = {
    DEF_STATIC_METHOD("new(_)", {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        if (!args[1].is<ObjType::STRING>()) return meth->setError("StringByteSequence.new() requires a string.");
        instance->setField(0, args[1]);
        return Value(instance);
    }),
    DEF_METHOD("[_]", {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        return Value((double)(u8)string->value()[index]);
    }),
    DEF_METHOD("iterate(_)", {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        // If we're starting the iteration, return the first index.
        if (args[1].isNil()) {
            if (string->length() == 0) return Value::False();
            return Value((double)0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
        if (args[1].asNum() < 0) return Value::False();
        u32 index = (u32)args[1].asNum();
        // Advance to the next byte.
        index++;
        if (index >= string->length()) return Value::False();
        return Value((double)index);
    }),
    DEF_METHOD("iteratorValue(_)", {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        return Value((double)(u8)string->value()[index]);
    }),
    DEF_METHOD("count", {
        return Value((double)args[0].as<ObjInstance>()->getField(0).as<ObjString>()->length());
    })
};

static Value extractCodePoint(PrimitiveInterface* meth, Value* args) {
    ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
    u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
    if (index == u32_max) return Value::Nil();
    // If we are in the middle of a UTF-8 sequence, indicate that.
    const u8* bytes = (u8*)string->value().c_str();
    if ((bytes[index] & 0xc0) == 0x80) return Value((double)-1);
    // Decode the UTF-8 sequence.
    return Value((double)UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index));
}

CRD_CODE static std::vector<PrimitiveMap> stringCodePointSequence = {
    DEF_STATIC_METHOD("new(_)", {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        if (!args[1].is<ObjType::STRING>()) return meth->setError("StringCodePointSequence.new() requires a string.");
        instance->setField(0, args[1]);
        return Value(instance);
    }),
    DEF_METHOD("[_]", { return extractCodePoint(meth, args); }),
    DEF_METHOD("iterate(_)", {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        // If we're starting the iteration, return the first index.
        if (args[1].isNil()) {
            if (string->length() == 0) return Value::False();
            return Value((double)0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
        if (args[1].asNum() < 0) return Value::False();
        u32 index = (u32)args[1].asNum();
        do {
            index++;
            if (index >= string->length()) return Value::False();
        } while ((string->value()[index] & 0xc0) == 0x80);
        return Value((double)index);
    }),
    DEF_METHOD("iteratorValue(_)", { return extractCodePoint(meth, args); }),
    DEF_METHOD("count", {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        u32 index = 0;
        u32 count = 0;
        if (string->length() == 0) return Value((double)0);
        while (true) {
            do {
                index++;
                if (index >= string->length()) return Value((double)count+1);
            } while ((string->value()[index] & 0xc0) == 0x80);
            count++;
        };
    })
};

static auto newMethod = [](PrimitiveInterface* meth, Value* args) -> Value {
    ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
    instance->setField(0, args[1]);
    instance->setField(1, args[2]);
    return Value(instance);
};

CRD_CODE static std::vector<PrimitiveMap> mapEntryMethods = {
    DEF_STATIC_PREDEFINED_METHOD("new(_,_)", newMethod),
    DEF_METHOD("key", { return args[0].as<ObjInstance>()->getField(0); }),
    DEF_METHOD("value", { return args[0].as<ObjInstance>()->getField(1); }),
    DEF_METHOD("toString", {
        return MAKE_STRING(toStringHelper(meth, args[0].as<ObjInstance>()->getField(0)) + ":" + toStringHelper(meth, args[0].as<ObjInstance>()->getField(1)));
    })
};

CRD_CODE static std::vector<PrimitiveMap> mapSequenceMethods = {
    DEF_STATIC_PREDEFINED_METHOD("new(_,_)", newMethod),
    DEF_METHOD("iterate(_)", {
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }),
    DEF_METHOD("iteratorValue(_)", {
        Value caller = meth->env->createRoot(args[0]);
        Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
        if (!meth->status) {
            meth->env->popRoot();
            return Value::Nil();
        }
        Value res = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, caller.as<ObjInstance>()->getField(1), {element});
        meth->env->popRoot();
        return res;
    })
};

static auto iteratorValueMethod = [](PrimitiveInterface* meth, Value* args) -> Value {
    return meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
};

CRD_CODE static std::vector<PrimitiveMap> skipSequenceMethods = {
    DEF_STATIC_PREDEFINED_METHOD("new(_,_)", newMethod),
    DEF_METHOD("iterate(_)", {
        if (!args[1].isFalsy()) {
            return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
        }
        Value caller = meth->env->createRoot(args[0]);
        Value iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {args[1]});
        if (!meth->status) return Value::Nil();
        Value count = caller.as<ObjInstance>()->getField(1);
        while (count.asNum() > 0 && !iter.isFalsy()) {
            iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {iter});
            if (!meth->status) return Value::Nil();
            count = Value(count.asNum() - 1);
        }
        meth->env->popRoot(1);
        return iter;
    }),
    DEF_PREDEFINED_METHOD("iteratorValue(_)", iteratorValueMethod)
};

CRD_CODE static std::vector<PrimitiveMap> takeSequenceMethods = {
    DEF_STATIC_PREDEFINED_METHOD("new(_,_)", newMethod),
    DEF_METHOD("iterate(_)", {
        Value caller = args[0];
        if (args[1].isFalsy()) caller.as<ObjInstance>()->setField(2, Value(1.0));
        else caller.as<ObjInstance>()->setField(2, Value(caller.as<ObjInstance>()->getField(2).asNum() + 1));
        if (caller.as<ObjInstance>()->getField(2).asNum() > caller.as<ObjInstance>()->getField(1).asNum()) return Value::Nil();
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {args[1]});
    }),
    DEF_PREDEFINED_METHOD("iteratorValue(_)", iteratorValueMethod)
};

CRD_CODE static std::vector<PrimitiveMap> whereSequenceMethods = {
    DEF_STATIC_PREDEFINED_METHOD("new(_,_)", newMethod),
    DEF_METHOD("iterate(_)", {
        Value iter = args[1];
        Value caller = meth->env->createRoot(args[0]);
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {iter});
            if (!meth->status) break;
            Value result = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, caller.as<ObjInstance>()->getField(1), {element});
            if (!result.isFalsy()) break;
        }
        meth->env->popRoot(1);
        return iter;
    }),
    DEF_PREDEFINED_METHOD("iteratorValue(_)", iteratorValueMethod)
};

/**********************************************************
 * SYSTEM
 **********************************************************
*/

static Value printMessage(PrimitiveInterface* meth, Value arg, std::string postfix = "") {
    if (meth->writeFn != nullptr) {
        Value string = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, arg);
        if (!string.is<ObjType::STRING>()) meth->writeFn("[invalid toString]" + postfix);
        else meth->writeFn(string.as<ObjString>()->value() + postfix);
    }
    return arg;
}

CRD_CODE static std::vector<PrimitiveMap> systemMethods = {
    DEF_STATIC_METHOD("clock", { return Value((double)(double)clock() / CLOCKS_PER_SEC); }),
    DEF_STATIC_METHOD("gc()", { return Value(meth->env->collectGarbage()); }),
    DEF_STATIC_METHOD("memInfo()", { meth->env->checkMemoryUsage(); return Value::Nil(); }),
    DEF_STATIC_METHOD("print()", {
        if (meth->writeFn != nullptr) meth->writeFn("\n");
        return Value::Nil();
    }),
    DEF_STATIC_METHOD("print(_)", { return printMessage(meth, args[1], "\n"); }),
    DEF_STATIC_METHOD("write(_)", { return printMessage(meth, args[1]); })
};

/**********************************************************
 * META
 **********************************************************
*/

static Value compile(PrimitiveInterface* meth, Value* args, bool isExpression, bool printErrors) {
    if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
    ObjFn* fn = meth->fiber->getTopFrame().getFn();
    ObjClosure* closure = meth->env->compileSource(fn->getModuleName(), args[1].as<ObjString>()->value(), isExpression, printErrors);
    return (closure == nullptr) ? Value::Nil() : Value(closure);
}

CRD_CODE static std::vector<PrimitiveMap> metaMethods = {
    DEF_STATIC_METHOD("eval(_)", {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        ObjFn* fn = meth->fiber->getTopFrame().getFn();
        ObjClosure* closure = meth->env->compileSource(fn->getModuleName(), args[1].as<ObjString>()->value(), false, true);
        if (closure == nullptr) return meth->setError("Could not compile the source code.");
        meth->fiber->callFunction(closure, 1);
        meth->status = false;
        return Value::Nil();
    }),
    DEF_STATIC_METHOD("compileExpression(_)", { return compile(meth, args, true, true); }),
    DEF_STATIC_METHOD("compile(_)", { return compile(meth, args, false, true); }),
    DEF_STATIC_METHOD("getModuleVariables(_)", {
        if (!Validation::validateString(meth, args[1], "Module name")) return Value::Nil();
        ObjModule* module = meth->env->getModule(args[1]);
        if (module == nullptr) return meth->setError(std::format("Could not find a module named '{}'.", args[1].as<ObjString>()->value()));
        ObjList* names = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, module->getVariableCount());
        meth->env->pushRoot(names);
        for (int i = 0; i < module->getVariableCount(); i++) {
            names->append(meth->env->createRoot(MAKE_STRING(module->getVariableName(i))));
        }
        meth->env->popRoot(module->getVariableCount() + 1);
        return Value(names);
    })
};

#undef DEF_METHOD
#undef DEF_STATIC_METHOD
#undef MAKE_STRING
#undef MAKE_STRING_BYTE
#undef FOR_LOOP

/**********************************************************
 * CORE FUNCTIONALITY
 **********************************************************
*/
CRD_CODE CoreFunctionality::CoreFunctionality(Environment* env): m_env(env) {
    this->m_coreModule = this->m_env->create<ObjModule>(MemoryTag::OBJ_MODULE, *this->m_env, "");
    this->m_env->addModule(Value::Nil(), this->m_coreModule);
    ObjClass* objectClass = this->setupClassDiagram(this->m_coreModule);

    this->m_env->toStringSymbol = this->m_env->ensureMethodName("toString");
    this->m_env->iterSymbol = this->m_env->ensureMethodName("iterate(_)");
    this->m_env->iterValueSymbol = this->m_env->ensureMethodName("iteratorValue(_)");
    this->m_env->call1Symbol = this->m_env->ensureMethodName("call(_)");
    this->m_env->call2Symbol = this->m_env->ensureMethodName("call(_,_)");
    this->m_env->valueIteratorValue_Symbol = this->m_env->ensureMethodName("valueIteratorValue_");
    this->m_env->keyIteratorValue_Symbol = this->m_env->ensureMethodName("keyIteratorValue_");

    this->createCoreType("Bool", boolMethods, objectClass, 0, ObjType::VAL_BOOL);
    this->createCoreType("Fiber", fiberMethods, objectClass, 0, ObjType::FIBER);
    this->createCoreType("Fn", fnMethods, objectClass, 0, ObjType::FN);
    this->createCoreType("Nil", nilMethods, objectClass, 0, ObjType::VAL_NIL);
    this->createCoreType("Num", numMethods, objectClass, 0, ObjType::VAL_NUM);

    this->createCoreType("MapEntry", mapEntryMethods, objectClass, 2);
    this->createCoreType("System", systemMethods, objectClass);
    this->createCoreType("Meta", metaMethods, objectClass);

    ObjClass* sequenceCls = this->createCoreType("Sequence", sequenceMethods, objectClass);
    this->createCoreType("MapSequence", mapSequenceMethods, sequenceCls, 2);
    this->createCoreType("SkipSequence", skipSequenceMethods, sequenceCls, 2);
    this->createCoreType("TakeSequence", takeSequenceMethods, sequenceCls, 3);
    this->createCoreType("WhereSequence", whereSequenceMethods, sequenceCls, 2);
    this->createCoreType("String", stringMethods, sequenceCls, 0, ObjType::STRING);
    this->createCoreType("StringByteSequence", stringByteSequenceMethods, sequenceCls, 1);
    this->createCoreType("StringCodePointSequence", stringCodePointSequence, sequenceCls, 1);
    this->createCoreType("List", listMethods, sequenceCls, 0, ObjType::LIST);
    this->createCoreType("Map", mapMethods, sequenceCls, 0, ObjType::MAP);
    this->createCoreType("MapKeySequence", mapKeySequenceMethods, sequenceCls, 1);
    this->createCoreType("MapValueSequence", mapValueSequenceMethods, sequenceCls, 1);
    this->createCoreType("Range", rangeMethods, sequenceCls, 0, ObjType::RANGE);
}

CRD_CODE ObjClass* CoreFunctionality::createCoreType(std::string name, std::vector<PrimitiveMap>& funcs, ObjClass* superclass, int numFields, ObjType type) {
    ObjClass* newcls = this->defineFullClass(superclass, name, numFields);
    for(PrimitiveMap& func : funcs) {
        switch (func.type) {
            case PrimitiveType::DEFAULT: this->registerPrimitiveFunc(newcls, func.name, func.prim, ""); break;
            case PrimitiveType::STATIC: this->registerPrimitiveFunc(newcls->classObj, func.name, func.prim, "static "); break;
            case PrimitiveType::FUNCTION_CALL: this->registerPrimitiveFunc(newcls, func.name, func.prim, "fncall ", MethodType::FUNCTION_CALL); break;
        }
    }
    if (type != ObjType::VAL_OBJ) this->m_env->setClass(newcls, type);
    return newcls;
}

CRD_CODE void CoreFunctionality::registerPrimitiveFunc(ObjClass* cls, std::string name, Primitive func, std::string debugName, MethodType type) {
    int symbol = this->m_env->ensureMethodName(name);
    Method method = {type, {.primitive = func}};
    cls->bindMethod(*this->m_env, symbol, method);
    #if DEBUG_TRACE_CORE_LIBRARY
        this->m_env->write(std::format("    Registering {}primitive function: {}\n", debugName, name));
    #endif
}

CRD_CODE ObjClass* CoreFunctionality::defineClass(std::string name) {
    ObjClass* classObj = ObjClass::createSingleClass(*m_env, 0, name);
    this->m_coreModule->defineVariable(*m_env, name.c_str(), name.length(), Value(classObj), nullptr);
    return classObj;
}

CRD_CODE ObjClass* CoreFunctionality::defineFullClass(ObjClass* cls, std::string name, int numFields) {
    ObjClass* classObj = ObjClass::create(*m_env, cls, numFields, name);
    this->m_coreModule->defineVariable(*m_env, name.c_str(), name.length(), Value(classObj), nullptr);
    #if DEBUG_TRACE_CORE_LIBRARY
        this->m_env->write(std::format("Defining class: {} (superclass {}, metaClass: {} ({} / {})) with {} fields\n", name, cls->getName(), classObj->classObj->getName(), classObj->classObj->getSuperclass()->getName(), classObj->classObj->classObj->getName(), numFields));
    #endif
    return classObj;
}

} // namespace Cardinal