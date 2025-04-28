#include "core.h"

#include "validation.h"

#include <cctype>
#include <cerrno>
#include <cfloat>
#include <cmath>
#include <ctime>
#include <format>

namespace Cardinal {

/**********************************************************
 * SETUP CLASS DIAGRAM
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> classMethods = {
    {"name", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, args[0].as<ObjClass>()->getName()));
     }},
    {"supertype", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjClass* classObj = args[0].as<ObjClass>();

         // Object has no superclass.
         if (classObj->getSuperclass() == nullptr) return Value::Nil();

         return Value(classObj->getSuperclass());
     }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, args[0].as<ObjClass>()->getName()));
     }}
};

CRD_CODE static std::vector<PrimitiveMap> classMetaMethods = {
    {"same(_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(args[1] == args[2]);
     }}
};

CRD_CODE static std::vector<PrimitiveMap> objectMethods = {
    {"!", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value::False();
     }},
    {"==(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(args[0] == args[1]);
     }},
    {"!=(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(args[0] != args[1]);
     }},
    {"is(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         if (!args[1].is<ObjType::CLASS>()) {
             return meth->setError("Right operand must be a class.");
         }
         ObjClass* classObj = meth->env->getClass(args[0]);
         ObjClass* baseClassObj = args[1].as<ObjClass>();
         // Walk the superclass chain looking for the class.
         do {
             if (baseClassObj == classObj) return Value(true);

             classObj = classObj->getSuperclass();
         } while (classObj != nullptr);

         return Value(false);
     }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         Obj* obj = args[0].asObj();
         return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, std::string("instance of ") + obj->classObj->getName()));
     }},
    {"type", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(meth->env->getClass(args[0]));
     }}};

CRD_CODE ObjClass* CoreFunctionality::setupClassDiagram(ObjModule* coreModule) {
    // Define the root Object class. This has to be done a little specially
    // because it has no superclass.
    ObjClass* cls = this->defineClass("Object");
    #if DEBUG_TRACE_CORE_LIBRARY
        this->m_env->getWriteFn()(std::format("Defining class: Object (superclass: None, metaClass: Object metaclass) with 0 fields\n"));
    #endif
    this->m_env->setClass(cls, ObjType::VAL_OBJ);
    for(PrimitiveMap& method : objectMethods) this->registerPrimitiveFunc(cls, method.name, method.prim, "");

    // Now we can define Class, which is a subclass of Object.
    ObjClass* clscls = this->defineClass("Class");
    this->m_env->setClass(clscls, ObjType::CLASS);
    clscls->bindSuperclass(*this->m_env, cls);
    #if DEBUG_TRACE_CORE_LIBRARY
        this->m_env->getWriteFn()(std::format("Defining class: Class (superclass: Object, metaClass: Class) with 0 fields\n"));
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
        this->m_env->getWriteFn()(std::format("Defining class: Object metaclass (superclass: Class, metaClass: Class) with 0 fields\n"));
    #endif
    for(PrimitiveMap& method : classMetaMethods) this->registerPrimitiveFunc(objectMetaclass, method.name, method.prim, "static ");
    return cls;
}

/**********************************************************
 * SEQUENCE
 **********************************************************
*/

CRD_CODE static Value join(PrimitiveInterface* meth, Value* args, std::string sep) {
    bool first = true;
    std::string result = "";
    Value caller = args[0];
    Value iter = Value::Nil();
    while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
        if (!meth->status) break;
        Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
        if (!first) result += sep;
        first = false;
        Value string = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, element, {});
        if (!string.is<ObjType::STRING>()) result += "[invalid toString]";
        else result += string.as<ObjString>()->value();
    }
    return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, result));
}

CRD_CODE static std::vector<PrimitiveMap> sequenceMethods = {
    {"all(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value iter = Value::Nil();
        Value caller = args[0];
        Value predicate = args[1];
        Value result = Value::True();
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            result = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, predicate, {element});
            if (result.isFalsy()) return result;
        }
        return result;
    }},
    {"any(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value iter = Value::Nil();
        Value caller = args[0];
        Value predicate = args[1];
        Value result = Value::False();
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            result = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, predicate, {element});
            if (!result.isFalsy()) return result;
        }
        return result;
    }},
    {"contains(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value iter = Value::Nil();
        Value caller = args[0];
        Value argument = args[1];
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (element == argument) return Value::True();
        }
        return Value::False();
    }},
    {"count", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value iter = Value::Nil();
        Value caller = args[0];
        int count = 0;
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            count++;
        }
        return Value((double)count);
    }},
    {"count(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value iter = Value::Nil();
        Value caller = args[0];
        Value predicate = args[1];
        int count = 0;
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            Value result = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, predicate, {element});
            if (!result.isFalsy()) count++;
        }
        return Value((double)count);
    }},
    {"each(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value iter = Value::Nil();
        Value caller = args[0];
        Value predicate = args[1];
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, predicate, {element});
        }
        return Value::Nil();
    }},
    {"isEmpty", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0], {Value::Nil()});
        return Value(iter.isFalsy());
    }},
    {"map(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Transformation")) return Value::Nil();
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "MapSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        instance->setField(1, args[1]);
        return Value(instance);
    }},
    {"skip(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Count")) return Value::Nil();
        if (args[1].asNum() < 0) return meth->setError("Count must be a non-negative integer.");
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "SkipSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        instance->setField(1, args[1]);
        return Value(instance);
    }},
    {"take(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Count")) return Value::Nil();
        if (args[1].asNum() < 0) return meth->setError("Count must be a non-negative integer.");
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "TakeSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        instance->setField(1, args[1]);
        return Value(instance);
    }},
    {"where(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "WhereSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        instance->setField(1, args[1]);
        return Value(instance);
    }},
    {"reduce(_,_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[2], "Reducer")) return Value::Nil();
        Value reducer = args[2];
        Value caller = args[0];
        Value iter =  Value::Nil();
        Value accumulator = args[1];
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            accumulator = meth->env->runMethodArgs(meth->fiber, meth->env->call2Symbol, meth->status, reducer, {accumulator, element});
        }
        return accumulator;
    }},
    {"reduce(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Reducer")) return Value::Nil();
        Value reducer = args[1];
        Value caller = args[0];
        Value iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {Value::Nil()});
        if (iter.isFalsy()) return meth->setError("Can't reduce an empty sequence.");
        Value accumulator = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            if (!meth->status) break;
            accumulator = meth->env->runMethodArgs(meth->fiber, meth->env->call2Symbol, meth->status, reducer, {accumulator, element});
        }
        return accumulator;
    }},
    {"join()", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return join(meth, args, "");
    }},
    {"join(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Separator")) return Value::Nil();
        ObjString* sep = args[1].as<ObjString>();
        return join(meth, args, sep->value());
    }},
    {"toList", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value iter = Value::Nil();
        Value caller = args[0];
        ObjList* result = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, 0);
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            result->append(element);
        }
        return Value(result);
    }}
};

/**********************************************************
 * BOOL
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> boolMethods = {
    {"!", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(!args[0].asBool());
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (args[0].asBool()) {
            return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "true"));
        } else {
            return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "false"));
        }
    }}
};

/**********************************************************
 * FIBER
 **********************************************************
*/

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
        return vm->setError(std::string("Cannot ") + verb + " an aborted fiber.");
    }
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
    if (fiber->getFrameCount() == 0) {
        return vm->setError(std::string("Cannot ") + verb + " a finished fiber.");
    }
    // When the calling fiber resumes, we'll store the result of the call in its
    // stack. If the call has two arguments (the fiber and the value), we only
    // need one slot for the result, so discard the other slot now.
    if (hasValue) vm->fiber->dropStack();
    if (fiber->getFrameCount() == 1 &&
        fiber->getFrame(0).onStartup()) {
        // The fiber is being started for the first time. If its function takes a
        // parameter, bind an argument to it.
        if (fiber->getFrame(0).getArity() == 1) {
            fiber->pushStack(hasValue ? args[1] : Value::Nil());
        }
    } else {
        // The fiber is being resumed, make yield() or transfer() return the result.
        fiber->returnValue(hasValue ? args[1] : Value::Nil());
    }
    vm->fiber = fiber;
    vm->status = false;
    return hasValue ? args[1] : Value::Nil();
}

static std::vector<PrimitiveMap> fiberMethods = {
    {"new(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return Value::Nil();
        ObjClosure* closure = args[1].as<ObjClosure>();
        if (closure->getArity() > 1) {
            return meth->setError("Function cannot take more than one parameter.");
        }
        return Value(meth->env->create<ObjFiber>(MemoryTag::OBJ_FIBER, *meth->env, closure));
    }},
    {"abort(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (args[1].isNil()) return args[1];
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        meth->fiber->setError(args[1].as<ObjString>()->value());
        meth->status = args[1].isNil();
        // If the error is explicitly null, it's not really an abort.
        return args[1];
    }},
    {"suspend()", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        // Switching to a null fiber tells the interpreter to stop and exit.
        meth->fiber = nullptr;
        meth->status = false;
        return Value::Nil();
    }},
    {"current", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->fiber);
    }},
    {"yield()", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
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
    }},
    {"yield(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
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
    }},
    {"call()", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, args[0].as<ObjFiber>(), args, true, false, "call");
    }},
    {"call(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, args[0].as<ObjFiber>(), args, true, true, "call");
    }},
    {"error", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (args[0].as<ObjFiber>()->hasError()) {
            return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, args[0].as<ObjFiber>()->getError()));
        }
        return Value::Nil();
    }},
    {"isDone", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* runFiber = args[0].as<ObjFiber>();
        return Value(runFiber->getFrameCount() == 0 || runFiber->hasError());
    }},
    {"transfer()", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, args[0].as<ObjFiber>(), args, false, false, "transfer to");
    }},
    {"transfer(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, args[0].as<ObjFiber>(), args, false, true, "transfer to");
    }},
    {"transferError(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        runFiber(meth, args[0].as<ObjFiber>(), args, false, true, "transfer to");
        meth->fiber->setError(args[1].as<ObjString>()->value());
        meth->status = false;
        return Value::Nil();
    }},
    {"try()", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, args[0].as<ObjFiber>(), args, true, false, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->fiber->hasError()) meth->fiber->setState(FiberState::TRY);
        meth->status = false;
        return Value::Nil();
    }},
    {"try(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, args[0].as<ObjFiber>(), args, true, true, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->fiber->hasError()) meth->fiber->setState(FiberState::TRY);
        meth->status = false;
        return Value::Nil();
    }}
};

/**********************************************************
 * FN
 **********************************************************
*/

static Value call_fn(PrimitiveInterface* meth, Value* args, int numArgs) {
    // +1 to include the function itself.
    meth->fiber->callFunction(args[0].as<ObjClosure>(), numArgs + 1);
    meth->status = false;
    return Value::Nil();
}

static Value call_recursive(PrimitiveInterface* meth, Value* args, int numArgs) {
    // +1 to include the function itself.
    if (numArgs != meth->fiber->getTopFrame().getArity()) {
        return meth->setError(std::format("Function expects {} argument(s).", meth->fiber->getTopFrame().getArity()));
    }
    meth->fiber->callFunction(meth->fiber->getTopFrame().getClosure(), numArgs + 1);
    meth->status = false;
    return Value::Nil();
}

static std::vector<PrimitiveMap> fnMethods = {
    {"call()", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 0); }},
    {"call(_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 1); }},
    {"call(_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 2); }},
    {"call(_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 3); }},
    {"call(_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 4); }},
    {"call(_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 5); }},
    {"call(_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 6); }},
    {"call(_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 7); }},
    {"call(_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 8); }},
    {"call(_,_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 9); }},
    {"call(_,_,_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 10); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 11); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 12); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 13); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 14); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 15); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::FUNCTION_CALL, [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 16); }},

    {"new(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return Value::Nil();
        // The block argument is already a function, so just return it.
        return (args[1]);
    }},
    {"call()", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 0); }},
    {"call(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 1); }},
    {"call(_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 2); }},
    {"call(_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 3); }},
    {"call(_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 4); }},
    {"call(_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 5); }},
    {"call(_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 6); }},
    {"call(_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 7); }},
    {"call(_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 8); }},
    {"call(_,_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 9); }},
    {"call(_,_,_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 10); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 11); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 12); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 13); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 14); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 15); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 16); }},

    {"arity", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjClosure>()->getArity());
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "<fn>"));
    }}
};

/**********************************************************
 * LIST
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> listMethods = {
    // Creates a new list of size args[1], with all elements initialized to args[2].
    {"filled(_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Size")) return Value::Nil();
        if (args[1].asNum() < 0) return meth->setError("Size cannot be negative.");
        u32 size = (u32)args[1].asNum();
        ObjList* list = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, size);
        for (u32 i = 0; i < size; i++) {
            list->append(args[2]);
        }
        return Value(list);
    }},
    {"new()", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, 0));
    }},
    {"add(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        args[0].as<ObjList>()->append(args[1]);
        return (args[1]);
    }},
    // Adds an element to the list and then returns the list itself. This is called
    // by the compiler when compiling list literals instead of using add() to
    // minimize stack churn.
    {"addCore_(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        args[0].as<ObjList>()->append(args[1]);
        return (args[0]);
    }},
    {"clear()", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        args[0].as<ObjList>()->clear();
        return Value::Nil();
    }},
    {"count", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjList>()->count());
    }},
    {"insert(_,_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        // count + 1 here so you can "insert" at the very end.
        u32 index = Validation::validateIndex(meth, args[1], list->count() + 1, "Index");
        if (index == u32_max) return Value::Nil();
        list->insert(args[2], index);
        return (args[2]);
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        // If we're starting the iteration, return the first index.
        if (args[1].isNil()) {
            if (list->count() == 0) return Value::False();
            return Value((double)0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
        // Stop if we're out of bounds.
        double index = args[1].asNum();
        if (index < 0 || index >= list->count() - 1) return Value::False();
        // Otherwise, move to the next index.
        return Value((double)index + 1);
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Iterator");
        if (index == u32_max) return Value::Nil();
        return (list->get(index));
    }},
    {"removeAt(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Index");
        if (index == u32_max) return Value::Nil();
        return (list->removeAt(index));
    }},
    {"remove(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        int index = list->indexOf(args[1]);
        if (index == -1) return Value::Nil();
        return (list->removeAt(index));
    }},
    {"indexOf(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        return Value((double)list->indexOf(args[1]));
    }},
    {"swap(_,_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        u32 indexA = Validation::validateIndex(meth, args[1], list->count(), "Index 0");
        if (indexA == u32_max) return Value::Nil();
        u32 indexB = Validation::validateIndex(meth, args[2], list->count(), "Index 1");
        if (indexB == u32_max) return Value::Nil();
        Value a = list->get(indexA);
        list->set(indexA, list->get(indexB));
        list->set(indexB, a);
        return Value::Nil();
    }},
    {"[_]", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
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
    }},
    {"[_]=(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Subscript");
        if (index == u32_max) return Value::Nil();
        list->set(index, args[2]);
        return (args[2]);
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        std::string result = "[";
        for (u32 i = 0; i < list->count(); i++) {
            if (i > 0) result += ", ";
            Value string = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, list->get(i));
            if (!string.is<ObjType::STRING>()) result += "[invalid toString]";
            else result += string.as<ObjString>()->value();
        }
        result += "]";
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, result));
    }},
    {"+(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        ObjList* result = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, list->count());
        for (u32 i = 0; i < list->count(); i++) result->append(list->get(i));
        Value iter = Value::Nil();
        Value caller = args[1];
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller, {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller, {iter});
            result->append(element);   
        }
        return Value(result);
    }}
};

/**********************************************************
 * MAP
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> mapMethods = {
    {"new()", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->env->create<ObjMap>(MemoryTag::OBJ_MAP, *meth->env));
    }},
    {"[_]", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        ObjMap* map = args[0].as<ObjMap>();
        Value value = map->get(args[1]);
        if (value.isUndefined()) return Value::Nil();
        return (value);
    }},
    {"[_]=(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        args[0].as<ObjMap>()->set(args[1], args[2]);
        return (args[2]);
    }},
    // Adds an entry to the map and then returns the map itself. This is called by
    // the compiler when compiling map literals instead of using [_]=(_) to
    // minimize stack churn.
    {"addCore_(_,_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        args[0].as<ObjMap>()->set(args[1], args[2]);
        // Return the map itself.
        return (args[0]);
    }},
    {"clear()", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        args[0].as<ObjMap>()->clear();
        return Value::Nil();
    }},
    {"containsKey(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        return Value(!args[0].as<ObjMap>()->get(args[1]).isUndefined());
    }},
    {"count", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjMap>()->count());
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = args[0].as<ObjMap>();
        if (map->count() == 0) return Value::False();
        // If we're starting the iteration, start at the first used entry.
        u32 index = 0;
        // Otherwise, start one past the last entry we stopped at.
        if (!args[1].isNil()) {
            if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
            if (args[1].asNum() < 0) return Value::False();
            index = (u32)args[1].asNum();
            if (index >= map->capacity()) return Value::False();
            // Advance the iterator.
            index++;
        }
        return map->getIterIndex(index);
    }},
    {"remove(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        return (args[0].as<ObjMap>()->removeKey(args[1]));
    }},
    {"keyIteratorValue_(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = args[0].as<ObjMap>();
        u32 index = Validation::validateIndex(meth, args[1], map->maxIterIndex(), "Iterator");
        if (index == u32_max) return Value::Nil();
        Value res = map->getElementKey(index);
        if (res.isUndefined()) return meth->setError("Invalid map iterator.");
        return res;
    }},
    {"valueIteratorValue_(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = args[0].as<ObjMap>();
        u32 index = Validation::validateIndex(meth, args[1], map->maxIterIndex(), "Iterator");
        if (index == u32_max) return Value::Nil();
        Value res = map->getElementValue(index);
        if (res.isUndefined()) return meth->setError("Invalid map iterator.");
        return res;
    }},
    {"keys", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value mapKeySequence = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "MapKeySequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, mapKeySequence.as<ObjClass>());
        instance->setField(0, args[0]);
        return Value(instance);
    }},
    {"values", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value mapValueSequence = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "MapValueSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, mapValueSequence.as<ObjClass>());
        instance->setField(0, args[0]);
        return Value(instance);
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value mapEntry = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "MapEntry");
        ObjMap* map = args[0].as<ObjMap>();
        u32 index = Validation::validateIndex(meth, args[1], map->maxIterIndex(), "Iterator");
        if (index == u32_max) return Value::Nil();
        Value resKey = map->getElementKey(index);
        Value resVal = map->getElementValue(index);
        if (resKey.isUndefined()) return meth->setError("Invalid map iterator.");
        if (resVal.isUndefined()) return meth->setError("Invalid map iterator.");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, mapEntry.as<ObjClass>());
        instance->setField(0, resKey);
        instance->setField(1, resVal);
        return Value(instance);
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = args[0].as<ObjMap>();
        std::string result = "{";
        bool first = true;
        for (u32 i = 0; i < map->capacity(); i++) {
            if (map->getElementKey(i).isUndefined()) continue;
            if (!first) result += ", ";
            first = false;
            Value string1 = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, map->getElementKey(i));
            Value string2 = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, map->getElementValue(i));
            if (!string1.is<ObjType::STRING>()) result += "[invalid toString]";
            else result += string1.as<ObjString>()->value();
            result += ": ";
            if (!string2.is<ObjType::STRING>()) result += "[invalid toString]";
            else result += string2.as<ObjString>()->value();
        }
        result += "}";
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, result));
    }}
};

/**********************************************************
 * Nil
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> nilMethods = {
    {"!", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return (Value::True());
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "nil"));
    }}
};

/**********************************************************
 * NUM
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> numMethods = {
    {"fromString(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[1].as<ObjString>();
        // Corner case: Can't parse an empty string.
        if (string->length() == 0) return Value::Nil();
        errno = 0;
        char* end;
        double number = strtod(string->value().c_str(), &end);
        // Skip past any trailing whitespace.
        while (*end != '\0' && isspace((unsigned char)*end)) end++;
        if (errno == ERANGE) return meth->setError("Number literal is too large.");
        // We must have consumed the entire string. Otherwise, it contains non-number
        // characters and we can't parse it.
        if (end < string->value().c_str() + string->length()) return Value::Nil();
        return Value((double)number);
    }},
    {"infinity", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)INFINITY); }},
    {"nan", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return Value::NaN(); }}, // Max bits: 0x7FFFFFFFFFFFFFFF
    {"pi", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)3.14159265358979323846264338327950288); }},
    {"tau", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)6.28318530717958647692528676655900577); }},
    {"largest", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)DBL_MAX); }},
    {"smallest", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)DBL_MIN); }},
    {"maxSafeInteger", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)9007199254740991.0); }},
    {"minSafeInteger", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)-9007199254740991.0); }},
    {"-(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() - args[1].asNum());
    }},
    {"+(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() + args[1].asNum());
    }},
    {"*(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() * args[1].asNum());
    }},
    {"/(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() / args[1].asNum());
    }},
    {"<(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() < args[1].asNum());
    }},
    {">(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() > args[1].asNum());
    }},
    {"<=(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() <= args[1].asNum());
    }},
    {">=(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() >= args[1].asNum());
    }},
    {"&(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left & right));
    }},
    {"|(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left | right));
    }},
    {"^(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left ^ right));
    }},
    {"<<(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left << right));
    }},
    {">>(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left >> right));
    }},
    {"abs", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)fabs(args[0].asNum()));
    }},
    {"acos", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)acos(args[0].asNum()));
    }},
    {"asin", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)asin(args[0].asNum()));
    }},
    {"atan", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)atan(args[0].asNum()));
    }},
    {"cbrt", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)cbrt(args[0].asNum()));
    }},
    {"ceil", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)ceil(args[0].asNum()));
    }},
    {"cos", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)cos(args[0].asNum()));
    }},
    {"floor", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)floor(args[0].asNum()));
    }},
    {"-", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)-args[0].asNum());
    }},
    {"round", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)round(args[0].asNum()));
    }},
    {"sin", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)sin(args[0].asNum()));
    }},
    {"sqrt", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)sqrt(args[0].asNum()));
    }},
    {"tan", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)tan(args[0].asNum()));
    }},
    {"log", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)log(args[0].asNum()));
    }},
    {"log2", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)log2(args[0].asNum()));
    }},
    {"exp", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)exp(args[0].asNum()));
    }},
    {"%(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value((double)fmod(args[0].asNum(), args[1].asNum()));
    }},
    {"atan(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "x value")) return Value::Nil();
        return Value((double)atan2(args[0].asNum(), args[1].asNum()));
    }},
    {"==(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!args[1].isNum()) return Value::False();
        return Value(args[0].asNum() == args[1].asNum());
    }},
    {"!=(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!args[1].isNum()) return Value::True();
        return Value(args[0].asNum() != args[1].asNum());
    }},
    {"~", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        // Bitwise operators always work on 32-bit unsigned ints.
        return Value((double)~(u32)args[0].asNum());
    }},
    {"..(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return Value::Nil();
        double from = args[0].asNum();
        double to = args[1].asNum();
        return (Value(meth->env->create<ObjRange>(MemoryTag::OBJ_RANGE, *meth->env, from, to, true)));
    }},
    {"...(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return Value::Nil();
        double from = args[0].asNum();
        double to = args[1].asNum();
        return (Value(meth->env->create<ObjRange>(MemoryTag::OBJ_RANGE, *meth->env, from, to, false)));
    }},
    {"min(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return Value::Nil();
        double value = args[0].asNum();
        double other = args[1].asNum();
        return Value((double)value <= other ? value : other);
    }},
    {"max(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return Value::Nil();
        double value = args[0].asNum();
        double other = args[1].asNum();
        return Value((double)value > other ? value : other);
    }},
    {"clamp(_,_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Min value")) return Value::Nil();
        if (!Validation::validateNum(meth, args[2], "Max value")) return Value::Nil();
        double value = args[0].asNum();
        double min = args[1].asNum();
        double max = args[2].asNum();
        double result = (value < min) ? min : ((value > max) ? max : value);
        return Value((double)result);
    }},
    {"pow(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Power value")) return Value::Nil();
        return Value((double)pow(args[0].asNum(), args[1].asNum()));
    }},
    {"fraction", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        double unused;
        return Value((double)modf(args[0].asNum(), &unused));
    }},
    {"isInfinity", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(std::isinf(args[0].asNum()));
    }},
    {"isInteger", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = args[0].asNum();
        if (std::isnan(value) || std::isinf(value)) return Value::False();
        return Value(trunc(value) == value);
    }},
    {"isNan", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(std::isnan(args[0].asNum()));
    }},
    {"sign", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = args[0].asNum();
        if (value > 0) {
            return Value((double)1);
        } else if (value < 0) {
            return Value((double)-1);
        } else {
            return Value((double)0);
        }
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        // Edge case: If the value is NaN or infinity, different versions of libc
        // produce different outputs (some will format it signed and some won't). To
        // get reliable output, handle it ourselves.
        if (std::isnan(args[0].asNum())) return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "nan"));
        if (std::isinf(args[0].asNum())) {
            if (args[0].asNum() > 0.0) return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "infinity"));
            else return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "-infinity"));
        }
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, std::format("{:.14g}", args[0].asNum())));
    }},
    {"truncate", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        double integer;
        modf(args[0].asNum(), &integer);
        return Value((double)integer);
    }}
};

/**********************************************************
 * RANGE
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> rangeMethods = {
    {"from", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjRange>()->getFrom());
    }},
    {"to", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjRange>()->getTo());
    }},
    {"min", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = args[0].as<ObjRange>();
        return Value((double)fmin(range->getFrom(), range->getTo()));
    }},
    {"max", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = args[0].as<ObjRange>();
        return Value((double)fmax(range->getFrom(), range->getTo()));
    }},
    {"isInclusive", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(args[0].as<ObjRange>()->isInclusive());
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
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
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        // Assume the iterator is a number so that is the value of the range.
        return (args[1]);
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = args[0].as<ObjRange>();
        std::string res = std::format("{}{}{}", range->getFrom(), range->isInclusive() ? ".." : "...", range->getTo());
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, res));
    }}
};

/**********************************************************
 * STRING
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> stringMethods = {
    {"fromCodePoint(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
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
    }},
    {"fromByte(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Byte")) return Value::Nil();
        int byte = (int)args[1].asNum();
        if (byte < 0) {
            return meth->setError("Byte cannot be negative.");
        } else if (byte > 0xff) {
            return meth->setError("Byte cannot be greater than 0xff.");
        }
        ObjString* string = meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, std::string(1, (char)byte));
        return Value(string);
    }},
    {"byteAt_(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        return Value((double)(u8)string->value()[index]);
    }},
    {"byteCount_", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjString>()->length());
    }},
    {"codePointAt_(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        // If we are in the middle of a UTF-8 sequence, indicate that.
        const u8* bytes = (u8*)string->value().c_str();
        if ((bytes[index] & 0xc0) == 0x80) return Value((double)-1);
        // Decode the UTF-8 sequence.
        return Value((double)UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index));
    }},
    {"contains(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        return Value(string->value().find(search->value()) != std::string::npos);
    }},
    {"endsWith(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        // Edge case: If the search string is longer then return false right away.
        if (search->length() > string->length()) return Value::False();
        return Value(string->value().ends_with(search->value()));
    }},
    {"indexOf(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        size_t index = string->value().find(search->value());
        return Value((double) (index == std::string::npos ? -1 : (int)index));
    }},
    {"indexOf(_,_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        u32 start = Validation::validateIndex(meth, args[2], string->length(), "Start");
        if (start == u32_max) return Value::Nil();
        size_t index = string->value().find(search->value(), start);
        return Value((double)(index == std::string::npos ? -1 : (int)index));
    }},
    {"hash", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        return Value((double)ObjString::hashString(string->value()));

    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        // If we're starting the iteration, return the first index.
        if (args[1].isNil()) {
            if (string->length() == 0) return Value::False();
            return Value((double)0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
        if (args[1].asNum() < 0) return Value::False();
        u32 index = (u32)args[1].asNum();
        // Advance to the beginning of the next UTF-8 sequence.
        do {
            index++;
            if (index >= string->length()) return Value::False();
        } while ((string->value()[index] & 0xc0) == 0x80);
        return Value((double)index);
    }},
    {"iterateByte_(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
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
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Iterator");
        if (index == u32_max) return Value::Nil();
        int codePoint = UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index);
        if (codePoint == -1) {
            // If it isn't a valid UTF-8 sequence, treat it as a single raw byte.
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
    }},
    {"startsWith(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        // Edge case: If the search string is longer then return false right away.
        if (search->length() > string->length()) return Value::False();
        return Value(string->value().starts_with(search->value()));
    }},
    {"+(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Right operand")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* other = args[1].as<ObjString>();
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, string->value() + other->value()));
    }},
    {"[_]", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        if (args[1].isNum()) {
            int index = Validation::validateIndex(meth, args[1], string->length(), "Subscript");
            if (index == -1) return Value::Nil();
            int codePoint = UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index);
            if (codePoint == -1) {
                // If it isn't a valid UTF-8 sequence, treat it as a single raw byte.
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
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return (args[0]);
    }},
    {"bytes", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "StringByteSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        return Value(instance);
    }},
    {"codePoints", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value cls = meth->env->getModule(Value::Nil())->findVariable(*meth->env, "StringCodePointSequence");
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, cls.as<ObjClass>());
        instance->setField(0, args[0]);
        return Value(instance);
    }}
};

/**********************************************************
 * MAPENTRY
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> mapEntryMethods = {
    {"new(_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        instance->setField(0, args[1]);
        instance->setField(1, args[2]);
        return Value(instance);
    }},
    {"key", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return args[0].as<ObjInstance>()->getField(0);
    }},
    {"value", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return args[0].as<ObjInstance>()->getField(1);
    }},
    {"toString", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value string1 = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, args[0].as<ObjInstance>()->getField(0));
        Value string2 = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, args[0].as<ObjInstance>()->getField(1));
        std::string res = "";
        if (!string1.is<ObjType::STRING>()) res += "[invalid toString]";
        else res += string1.as<ObjString>()->value();
        res += ":";
        if (!string2.is<ObjType::STRING>()) res += "[invalid toString]";
        else res += string2.as<ObjString>()->value();
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, res));
    }}
};

/**********************************************************
 * HELPER CLASSES
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> mapValueSequenceMethods = {
    {"new(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        instance->setField(0, args[1]);
        return Value(instance);
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return meth->env->runMethodArgs(meth->fiber, meth->env->valueIteratorValue_Symbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }}
};

CRD_CODE static std::vector<PrimitiveMap> mapKeySequenceMethods = {
    {"new(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        instance->setField(0, args[1]);
        return Value(instance);
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return meth->env->runMethodArgs(meth->fiber, meth->env->keyIteratorValue_Symbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }}
};

CRD_CODE static std::vector<PrimitiveMap> stringByteSequenceMethods = {
    {"new(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        if (!args[1].is<ObjType::STRING>()) return meth->setError("StringByteSequence.new() requires a string.");
        instance->setField(0, args[1]);
        return Value(instance);
    }},
    {"[_]", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        return Value((double)(u8)string->value()[index]);
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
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
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        return Value((double)(u8)string->value()[index]);
    }},
    {"count", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjInstance>()->getField(0).as<ObjString>()->length());
    }}
};

CRD_CODE static std::vector<PrimitiveMap> stringCodePointSequence = {
    {"new(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        if (!args[1].is<ObjType::STRING>()) return meth->setError("StringCodePointSequence.new() requires a string.");
        instance->setField(0, args[1]);
        return Value(instance);
    }},
    {"[_]", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        // If we are in the middle of a UTF-8 sequence, indicate that.
        const u8* bytes = (u8*)string->value().c_str();
        if ((bytes[index] & 0xc0) == 0x80) return Value((double)-1);
        // Decode the UTF-8 sequence.
        return Value((double)UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index));
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        // If we're starting the iteration, return the first index.
        if (args[1].isNil()) {
            if (string->length() == 0) return Value::False();
            return Value((double)0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return Value::Nil();
        if (args[1].asNum() < 0) return Value::False();
        u32 index = (u32)args[1].asNum();
        // Advance to the beginning of the next UTF-8 sequence.
        do {
            index++;
            if (index >= string->length()) return Value::False();
        } while ((string->value()[index] & 0xc0) == 0x80);
        return Value((double)index);
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        // If we are in the middle of a UTF-8 sequence, indicate that.
        const u8* bytes = (u8*)string->value().c_str();
        if ((bytes[index] & 0xc0) == 0x80) return Value((double)-1);
        // Decode the UTF-8 sequence.
        return Value((double)UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index));
    }},
    {"count", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjInstance>()->getField(0).as<ObjString>();
        u32 index = 0;
        u32 count = 0;
        // If the string is empty, return 0.
        if (string->length() == 0) return Value((double)0);
        // Advance to the beginning of the next UTF-8 sequence.
        while (true) {
            do {
                index++;
                if (index >= string->length()) return Value((double)count+1);
            } while ((string->value()[index] & 0xc0) == 0x80);
            count++;
        };
        return Value((double)count);
    }}
};

CRD_CODE static std::vector<PrimitiveMap> mapSequenceMethods = {
    {"new(_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        instance->setField(0, args[1]);
        instance->setField(1, args[2]);
        return Value(instance);
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value caller = args[0];
        Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
        if (!meth->status) return Value::Nil();
        return meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, caller.as<ObjInstance>()->getField(1), {element});
    }}
};

CRD_CODE static std::vector<PrimitiveMap> skipSequenceMethods = {
    {"new(_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        instance->setField(0, args[1]);
        instance->setField(1, args[2]);
        return Value(instance);
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!args[1].isFalsy()) {
            return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
        }
        Value caller = args[0];
        Value iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {args[1]});
        if (!meth->status) return Value::Nil();
        Value count = caller.as<ObjInstance>()->getField(1);
        while (count.asNum() > 0 && !iter.isFalsy()) {
            iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {iter});
            if (!meth->status) return Value::Nil();
            count = Value(count.asNum() - 1);
        }
        return iter;
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }}
};

CRD_CODE static std::vector<PrimitiveMap> takeSequenceMethods = {
    {"new(_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        instance->setField(0, args[1]);
        instance->setField(1, args[2]);
        return Value(instance);
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value caller = args[0];
        if (args[1].isFalsy()) caller.as<ObjInstance>()->setField(2, Value((double) 1));
        else caller.as<ObjInstance>()->setField(2, Value((double) caller.as<ObjInstance>()->getField(2).asNum() + 1));
        if (caller.as<ObjInstance>()->getField(2).asNum() > caller.as<ObjInstance>()->getField(1).asNum()) return Value::Nil();
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {args[1]});
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }}
};

CRD_CODE static std::vector<PrimitiveMap> whereSequenceMethods = {
    {"new(_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjInstance* instance = meth->env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *meth->env, args[0].as<ObjClass>());
        instance->setField(0, args[1]);
        instance->setField(1, args[2]);
        return Value(instance);
    }},
    {"iterate(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        Value iter = args[1];
        Value caller = args[0];
        while (meth->status && !(iter = meth->env->runMethodArgs(meth->fiber, meth->env->iterSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {iter})).isFalsy()) {
            if (!meth->status) break;
            Value element = meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, caller.as<ObjInstance>()->getField(0), {iter});
            if (!meth->status) break;
            Value result = meth->env->runMethodArgs(meth->fiber, meth->env->call1Symbol, meth->status, caller.as<ObjInstance>()->getField(1), {element});
            if (!result.isFalsy()) break;
        }
        return iter;
    }},
    {"iteratorValue(_)", PrimitiveType::DEFAULT, [](PrimitiveInterface* meth, Value* args) -> Value {
        return meth->env->runMethodArgs(meth->fiber, meth->env->iterValueSymbol, meth->status, args[0].as<ObjInstance>()->getField(0), {args[1]});
    }}
};

/**********************************************************
 * SYSTEM
 **********************************************************
*/

CRD_CODE static std::vector<PrimitiveMap> systemMethods = {
    {"clock", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)(double)clock() / CLOCKS_PER_SEC);
    }},
    {"gc()", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        meth->env->collectGarbage();
        return Value::Nil();
    }},
    {"print()", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (meth->writeFn != nullptr) meth->writeFn("\n");
        return Value::Nil();
    }},
    {"print(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (meth->writeFn != nullptr) {
            Value string = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, args[1]);
            if (!string.is<ObjType::STRING>()) meth->writeFn("[invalid toString]\n");
            else meth->writeFn(string.as<ObjString>()->value() + "\n");
        }
        return args[1];
    }},
    {"write(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (meth->writeFn != nullptr) {
            Value string = meth->env->runMethodArgs(meth->fiber, meth->env->toStringSymbol, meth->status, args[1]);
            if (!string.is<ObjType::STRING>()) meth->writeFn("[invalid toString]");
            else meth->writeFn(string.as<ObjString>()->value());
        }
        return args[1];
    }}
};

/**********************************************************
 * META
 **********************************************************
*/

static ObjClosure* compile(PrimitiveInterface* meth, std::string& source, bool isExpression, bool printErrors) {
    // Look up the module surrounding the callsite. This is brittle. The -2 walks
    // up the callstack assuming that the meta module has one level of
    // indirection before hitting the user's code. Any change to meta may require
    // this constant to be tweaked.
    ObjFiber* currentFiber = meth->fiber;
    ObjFn* fn = currentFiber->getTopFrame().getFn();
    std::string& module = fn->getModuleName();
    ObjClosure* closure = meth->env->compileSource(module, source, isExpression, printErrors);
    return closure;
}

CRD_CODE static std::vector<PrimitiveMap> metaMethods = {
    {"compile(_,_,_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        if (!Validation::validateBool(meth, args[2], "isExpression")) return Value::Nil();
        if (!Validation::validateBool(meth, args[3], "PrintErrors")) return Value::Nil();
        ObjClosure* closure = compile(meth, args[1].as<ObjString>()->value(), args[2].asBool(), args[3].asBool());
        return (closure == nullptr) ? Value::Nil() : Value(closure);
    }},
    {"eval(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        ObjClosure* closure = compile(meth, args[1].as<ObjString>()->value(), false, true);
        if (closure == nullptr) return meth->setError("Could not compile the source code.");
        meth->fiber->callFunction(closure, 1);
        meth->status = false;
        return Value::Nil();
    }},
    {"compileExpression(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        ObjClosure* closure = compile(meth, args[1].as<ObjString>()->value(), true, true);
        return (closure == nullptr) ? Value::Nil() : Value(closure);
    }},
    {"compile(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        ObjClosure* closure = compile(meth, args[1].as<ObjString>()->value(), false, true);
        return (closure == nullptr) ? Value::Nil() : Value(closure);
    }},
    {"getModuleVariables(_)", PrimitiveType::STATIC, [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        if (!Validation::validateString(meth, args[1], "Module name")) return Value::Nil();
        ObjModule* module = meth->env->getModule(args[1]);
        if (module == nullptr) return meth->setError(std::format("Could not find a module named '{}'.", args[1].as<ObjString>()->value()));
        ObjList* names = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, module->getVariableCount());
        // Initialize the elements to null in case a collection happens when we
        // allocate the strings below.
        for (int i = 0; i < module->getVariableCount(); i++) {
            // TODO These need to be pinned, otherwise they can be collected
            Value symbol = Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, module->getVariableName(i)));
            names->append(symbol);
        }
        return Value(names);
    }}
};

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

    ObjClass* sequenceCls = this->createCoreType("Sequence", sequenceMethods, objectClass, 0, ObjType::VAL_OBJ);
    this->createCoreType("MapSequence", mapSequenceMethods, sequenceCls, 2);
    this->createCoreType("SkipSequence", skipSequenceMethods, sequenceCls, 2);
    this->createCoreType("TakeSequence", takeSequenceMethods, sequenceCls, 3);
    this->createCoreType("WhereSequence", whereSequenceMethods, sequenceCls, 2);
    ObjClass* stringCls = this->createCoreType("String", stringMethods, sequenceCls, 0, ObjType::STRING);
    this->createCoreType("StringByteSequence", stringByteSequenceMethods, sequenceCls, 1);
    this->createCoreType("StringCodePointSequence", stringCodePointSequence, sequenceCls, 1);
    this->createCoreType("List", listMethods, sequenceCls, 0, ObjType::LIST);
    this->createCoreType("Map", mapMethods, sequenceCls, 0, ObjType::MAP);
    this->createCoreType("MapKeySequence", mapKeySequenceMethods, sequenceCls, 1);
    this->createCoreType("MapValueSequence", mapValueSequenceMethods, sequenceCls, 1);
    this->createCoreType("Range", rangeMethods, sequenceCls, 0, ObjType::RANGE);
    
    // While bootstrapping the core types and running the core module, a number
    // of string objects have been created, many of which were instantiated
    // before stringClass was stored in the VM. Some of them *must* be created
    // first -- the ObjClass for string itself has a reference to the ObjString
    // for its name.
    // These all currently have a nullptr classObj pointer, so go back and assign
    // them now that the string class is known.
    for (Obj* obj = this->m_env->getFirstObject(); obj != nullptr; obj = obj->next) {
        if (obj->type == ObjType::STRING) obj->classObj = stringCls;
    }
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
        this->m_env->getWriteFn()(std::format("    Registering {}primitive function: {}\n", debugName, name));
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
        this->m_env->getWriteFn()(std::format("Defining class: {} (superclass {}, metaClass: {} ({} / {})) with {} fields\n", name, cls->getName(), classObj->classObj->getName(), classObj->classObj->getSuperclass()->getName(), classObj->classObj->classObj->getName(), numFields));
    #endif
    return classObj;
}

} // namespace Cardinal