#include "core.h"

#include "validation.h"

#include "core_source.inc"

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

CRD_CODE primitiveMap classMethods[] = {
    {"name", [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, args[0].as<ObjClass>()->getName()));
     }},
    {"supertype", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjClass* classObj = args[0].as<ObjClass>();

         // Object has no superclass.
         if (classObj->getSuperclass() == nullptr) return Value::Nil();

         return Value(classObj->getSuperclass());
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, args[0].as<ObjClass>()->getName()));
     }}
};

CRD_CODE primitiveFuncList classMethodList = {
    sizeof(classMethods) / sizeof(classMethods[0]),
    classMethods};

CRD_CODE primitiveMap classMetaMethods[] = {
    {"same(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(args[1] == args[2]);
     }}};

CRD_CODE primitiveFuncList classMetaMethodList = {
    sizeof(classMetaMethods) / sizeof(classMetaMethods[0]),
    classMetaMethods};

CRD_CODE primitiveMap objectMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value::False();
     }},
    {"==(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(args[0] == args[1]);
     }},
    {"!=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(args[0] != args[1]);
     }},
    {"is(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         Obj* obj = args[0].asObj();
         return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, std::string("instance of ") + obj->classObj->getName()));
     }},
    {"type", [](PrimitiveInterface* meth, Value* args) -> Value {
         return Value(meth->env->getClass(args[0]));
     }}};

CRD_CODE primitiveFuncList objectMethodList = {
    sizeof(objectMethods) / sizeof(objectMethods[0]),
    objectMethods};

CRD_CODE ObjClass* CoreFunctionality::setupClassDiagram(ObjModule* coreModule) {
    // Define the root Object class. This has to be done a little specially
    // because it has no superclass.
    ObjClass* cls = this->defineClass("Object");
    this->m_env->setClass(cls, ObjType::VAL_OBJ);
    for (int i=0;i<objectMethodList.length;i++) 
        this->registerPrimitiveFunc(cls, objectMethodList.list[i].name, objectMethodList.list[i].prim);
    
    // Now we can define Class, which is a subclass of Object.
    ObjClass* clscls = this->defineClass("Class");
    this->m_env->setClass(clscls, ObjType::CLASS);
    clscls->bindSuperclass(*this->m_env, cls);
    for (int i=0;i<classMethodList.length;i++) 
        this->registerPrimitiveFunc(clscls, classMethodList.list[i].name, classMethodList.list[i].prim);

    // Finally, we can define Object's metaclass which is a subclass of Class.
    ObjClass* objectMetaclass = this->defineClass("Object metaclass");
    // Wire up the metaclass relationships now that all three classes are built.
    cls->classObj = objectMetaclass;
    objectMetaclass->classObj = clscls;
    clscls->classObj =  clscls;
    // Do this after wiring up the metaclasses so objectMetaclass doesn't get collected.
    objectMetaclass->bindSuperclass(*this->m_env, clscls);
    for (int i=0;i<classMetaMethodList.length;i++) 
        this->registerPrimitiveFunc(objectMetaclass, classMetaMethodList.list[i].name, classMetaMethodList.list[i].prim);
    return cls;
}

/**********************************************************
 * SEQUENCE
 **********************************************************
*/



CRD_CODE primitiveMap sequenceMethods[] = {
    {"all(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        int iterateMethod = meth->env->findMethodName("iterate(_)");
        int iteratorValueMethod = meth->env->findMethodName("iteratorValue(_)");
        int callMethod = meth->env->findMethodName("call(_)");
        Value iter = Value::Nil();
        while (!(iter = meth->env->runMethodArgs(meth->fiber, iterateMethod, meth->status, args[0], iter)).isFalse()) {
            Value element = meth->env->runMethodArgs(meth->fiber, iteratorValueMethod, meth->status, args[0], iter);
            Value result = meth->env->runMethodArgs(meth->fiber, callMethod, meth->status, args[1], element);
            if (result.isFalse()) return Value(false);
        }
        return Value(true);
    }}
};

/**********************************************************
 * BOOL
 **********************************************************
*/

CRD_CODE primitiveMap boolMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(!args[0].asBool());
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (args[0].asBool()) {
            return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "true"));
        } else {
            return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "false"));
        }
    }}};

CRD_CODE primitiveFuncList boolMethodList = {
    sizeof(boolMethods) / sizeof(boolMethods[0]),
    boolMethods};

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

CRD_CODE primitiveMap fiberMetaMethods[] = {
    {"new(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return Value::Nil();
        ObjClosure* closure = args[1].as<ObjClosure>();
        if (closure->getArity() > 1) {
            return meth->setError("Function cannot take more than one parameter.");
        }
        return Value(meth->env->create<ObjFiber>(MemoryTag::OBJ_FIBER, *meth->env, closure));
    }},
    {"abort(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (args[1].isNil()) return args[1];
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        meth->fiber->setError(args[1].as<ObjString>()->value());
        meth->status = args[1].isNil();
        // If the error is explicitly null, it's not really an abort.
        return args[1];
    }},
    {"suspend()", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Switching to a null fiber tells the interpreter to stop and exit.
        meth->fiber = nullptr;
        meth->status = false;
        return Value::Nil();
    }},
    {"current", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->fiber);
    }},
    {"yield()", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"yield(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    }}};

CRD_CODE primitiveMap fiberMethods[] = {
    {"call()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, args[0].as<ObjFiber>(), args, true, false, "call");
    }},
    {"call(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, args[0].as<ObjFiber>(), args, true, true, "call");
    }},
    {"error", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (args[0].as<ObjFiber>()->hasError()) {
            return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, args[0].as<ObjFiber>()->getError()));
        }
        return Value::Nil();
    }},
    {"isDone", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* runFiber = args[0].as<ObjFiber>();
        return Value(runFiber->getFrameCount() == 0 || runFiber->hasError());
    }},
    {"transfer()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, args[0].as<ObjFiber>(), args, false, false, "transfer to");
    }},
    {"transfer(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, args[0].as<ObjFiber>(), args, false, true, "transfer to");
    }},
    {"transferError(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        runFiber(meth, args[0].as<ObjFiber>(), args, false, true, "transfer to");
        meth->fiber->setError(args[1].as<ObjString>()->value());
        meth->status = false;
        return Value::Nil();
    }},
    {"try()", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, args[0].as<ObjFiber>(), args, true, false, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->fiber->hasError()) meth->fiber->setState(FiberState::TRY);
        meth->status = false;
        return Value::Nil();
    }},
    {"try(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, args[0].as<ObjFiber>(), args, true, true, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->fiber->hasError()) meth->fiber->setState(FiberState::TRY);
        meth->status = false;
        return Value::Nil();
    }}};

CRD_CODE primitiveFuncList fiberFuncs = {
    sizeof(fiberMethods) / sizeof(fiberMethods[0]),
    fiberMethods};

CRD_CODE primitiveFuncList fiberMetaFuncs = {
    sizeof(fiberMetaMethods) / sizeof(fiberMetaMethods[0]),
    fiberMetaMethods};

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

CRD_CODE primitiveMap fnFuncMethods[] = {
    {"call()", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 0); }},
    {"call(_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 1); }},
    {"call(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 2); }},
    {"call(_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 3); }},
    {"call(_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 4); }},
    {"call(_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 5); }},
    {"call(_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 6); }},
    {"call(_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 7); }},
    {"call(_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 8); }},
    {"call(_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 9); }},
    {"call(_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 10); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 11); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 12); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 13); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 14); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 15); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 16); }}};

static Value call_recursive(PrimitiveInterface* meth, Value* args, int numArgs) {
    // +1 to include the function itself.
    if (numArgs != meth->fiber->getTopFrame().getArity()) {
        return meth->setError(std::format("Function expects {} argument(s).", meth->fiber->getTopFrame().getArity()));
    }
    meth->fiber->callFunction(meth->fiber->getTopFrame().getClosure(), numArgs + 1);
    meth->status = false;
    return Value::Nil();
}

CRD_CODE primitiveMap fnMetaMethods[] = {
    {"new(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return Value::Nil();
        // The block argument is already a function, so just return it.
        return (args[1]);
    }},
    {"call()", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 0); }},
    {"call(_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 1); }},
    {"call(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 2); }},
    {"call(_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 3); }},
    {"call(_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 4); }},
    {"call(_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 5); }},
    {"call(_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 6); }},
    {"call(_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 7); }},
    {"call(_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 8); }},
    {"call(_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 9); }},
    {"call(_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 10); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 11); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 12); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 13); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 14); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 15); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_recursive(meth, args, 16); }}
};

CRD_CODE primitiveMap fnMethods[] = {
    {"arity", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjClosure>()->getArity());
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "<fn>"));
    }}
};

CRD_CODE primitiveFuncList fnFuncs = {
    sizeof(fnMethods) / sizeof(fnMethods[0]),
    fnMethods};

CRD_CODE primitiveFuncList fnMetaFuncs = {
    sizeof(fnMetaMethods) / sizeof(fnMetaMethods[0]),
    fnMetaMethods};

CRD_CODE primitiveFuncList fnFuncFuncs = {
    sizeof(fnFuncMethods) / sizeof(fnFuncMethods[0]),
    fnFuncMethods};

/**********************************************************
 * LIST
 **********************************************************
*/

CRD_CODE primitiveMap listMetaMethods[] = {
    // Creates a new list of size args[1], with all elements initialized to args[2].
    {"filled(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Size")) return Value::Nil();
        if (args[1].asNum() < 0) return meth->setError("Size cannot be negative.");
        u32 size = (u32)args[1].asNum();
        ObjList* list = meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, size);
        for (u32 i = 0; i < size; i++) {
            list->append(args[2]);
        }
        return Value(list);
    }},
    {"new()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->env->create<ObjList>(MemoryTag::OBJ_LIST, *meth->env, 0));
    }}};

CRD_CODE primitiveMap listMethods[] = {
    {"test(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Predicate")) return Value::Nil();
        // int iterateMethod = meth->env->findMethodName("iterate(_)");
        // int iteratorValueMethod = meth->env->findMethodName("iteratorValue(_)");
        int callMethod = meth->env->findMethodName("call(_)");
        return meth->env->runMethodArgs(meth->fiber, callMethod, meth->status, args[1], args[0]);
        // Value iter = Value::Nil();
        // while (!(iter = meth->env->runMethodArgs(meth->fiber, iterateMethod, args[0], iter)).isFalse()) {
        //     Value element = meth->env->runMethodArgs(meth->fiber, iteratorValueMethod, args[0], iter);
        //     Value result = meth->env->runMethodArgs(meth->fiber, callMethod, args[1], element);
        //     if (result.isFalse()) return Value(false);
        // }
        // return Value(true);
    }},
    {"add(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        args[0].as<ObjList>()->append(args[1]);
        return (args[1]);
    }},
    // Adds an element to the list and then returns the list itself. This is called
    // by the compiler when compiling list literals instead of using add() to
    // minimize stack churn.
    {"addCore_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        args[0].as<ObjList>()->append(args[1]);
        return (args[0]);
    }},
    {"clear()", [](PrimitiveInterface* meth, Value* args) -> Value {
        args[0].as<ObjList>()->clear();
        return Value::Nil();
    }},
    {"count", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjList>()->count());
    }},
    {"insert(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        // count + 1 here so you can "insert" at the very end.
        u32 index = Validation::validateIndex(meth, args[1], list->count() + 1, "Index");
        if (index == u32_max) return Value::Nil();
        list->insert(args[2], index);
        return (args[2]);
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Iterator");
        if (index == u32_max) return Value::Nil();
        return (list->get(index));
    }},
    {"removeAt(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Index");
        if (index == u32_max) return Value::Nil();
        return (list->removeAt(index));
    }},
    {"remove(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        int index = list->indexOf(args[1]);
        if (index == -1) return Value::Nil();
        return (list->removeAt(index));
    }},
    {"indexOf(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        return Value((double)list->indexOf(args[1]));
    }},
    {"swap(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"[_]=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = args[0].as<ObjList>();
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Subscript");
        if (index == u32_max) return Value::Nil();
        list->set(index, args[2]);
        return (args[2]);
    }}};

CRD_CODE primitiveFuncList listFuncs = {
    sizeof(listMethods) / sizeof(listMethods[0]),
    listMethods};

CRD_CODE primitiveFuncList listMetaFuncs = {
    sizeof(listMetaMethods) / sizeof(listMetaMethods[0]),
    listMetaMethods};

/**********************************************************
 * MAP
 **********************************************************
*/

CRD_CODE primitiveMap mapMetaMethods[] = {
    {"new()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->env->create<ObjMap>(MemoryTag::OBJ_MAP, *meth->env));
    }}};

CRD_CODE primitiveMap mapMethods[] = {
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        ObjMap* map = args[0].as<ObjMap>();
        Value value = map->get(args[1]);
        if (value.isUndefined()) return Value::Nil();
        return (value);
    }},
    {"[_]=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        args[0].as<ObjMap>()->set(args[1], args[2]);
        return (args[2]);
    }},
    // Adds an entry to the map and then returns the map itself. This is called by
    // the compiler when compiling map literals instead of using [_]=(_) to
    // minimize stack churn.
    {"addCore_(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        args[0].as<ObjMap>()->set(args[1], args[2]);
        // Return the map itself.
        return (args[0]);
    }},
    {"clear()", [](PrimitiveInterface* meth, Value* args) -> Value {
        args[0].as<ObjMap>()->clear();
        return Value::Nil();
    }},
    {"containsKey(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        return Value(!args[0].as<ObjMap>()->get(args[1]).isUndefined());
    }},
    {"count", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjMap>()->count());
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"remove(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return Value::Nil();
        return (args[0].as<ObjMap>()->removeKey(args[1]));
    }},
    {"keyIteratorValue_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = args[0].as<ObjMap>();
        u32 index = Validation::validateIndex(meth, args[1], map->maxIterIndex(), "Iterator");
        if (index == u32_max) return Value::Nil();
        Value res = map->getElementKey(index);
        if (res.isUndefined()) return meth->setError("Invalid map iterator.");
        return res;
    }},
    {"valueIteratorValue_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = args[0].as<ObjMap>();
        u32 index = Validation::validateIndex(meth, args[1], map->maxIterIndex(), "Iterator");
        if (index == u32_max) return Value::Nil();
        Value res = map->getElementValue(index);
        if (res.isUndefined()) return meth->setError("Invalid map iterator.");
        return res;
    }}};

CRD_CODE primitiveFuncList mapFuncs = {
    sizeof(mapMethods) / sizeof(mapMethods[0]),
    mapMethods};

CRD_CODE primitiveFuncList mapMetaFuncs = {
    sizeof(mapMetaMethods) / sizeof(mapMetaMethods[0]),
    mapMetaMethods};

/**********************************************************
 * Nil
 **********************************************************
*/

CRD_CODE primitiveMap nullMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (Value::True());
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, "nil"));
    }}};

CRD_CODE primitiveFuncList nullFuncs = {
    sizeof(nullMethods) / sizeof(nullMethods[0]),
    nullMethods};

/**********************************************************
 * NUM
 **********************************************************
*/

CRD_CODE primitiveMap numMetaMethods[] = {
    {"fromString(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"infinity", [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)INFINITY); }},
    {"nan", [](PrimitiveInterface* meth, Value* args) -> Value { return Value::NaN(); }}, // Max bits: 0x7FFFFFFFFFFFFFFF
    {"pi", [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)3.14159265358979323846264338327950288); }},
    {"tau", [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)6.28318530717958647692528676655900577); }},
    {"largest", [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)DBL_MAX); }},
    {"smallest", [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)DBL_MIN); }},
    {"maxSafeInteger", [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)9007199254740991.0); }},
    {"minSafeInteger", [](PrimitiveInterface* meth, Value* args) -> Value { return Value((double)-9007199254740991.0); }}
};

CRD_CODE primitiveMap numMethods[] = {
    {"-(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() - args[1].asNum());
    }},
    {"+(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() + args[1].asNum());
    }},
    {"*(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() * args[1].asNum());
    }},
    {"/(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() / args[1].asNum());
    }},
    {"<(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() < args[1].asNum());
    }},
    {">(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() > args[1].asNum());
    }},
    {"<=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() <= args[1].asNum());
    }},
    {">=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value(args[0].asNum() >= args[1].asNum());
    }},
    {"&(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left & right));
    }},
    {"|(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left | right));
    }},
    {"^(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left ^ right));
    }},
    {"<<(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left << right));
    }},
    {">>(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        u32 left = (u32)args[0].asNum();
        u32 right = (u32)args[1].asNum();
        return Value((double)(left >> right));
    }},
    {"abs", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)fabs(args[0].asNum()));
    }},
    {"acos", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)acos(args[0].asNum()));
    }},
    {"asin", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)asin(args[0].asNum()));
    }},
    {"atan", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)atan(args[0].asNum()));
    }},
    {"cbrt", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)cbrt(args[0].asNum()));
    }},
    {"ceil", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)ceil(args[0].asNum()));
    }},
    {"cos", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)cos(args[0].asNum()));
    }},
    {"floor", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)floor(args[0].asNum()));
    }},
    {"-", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)-args[0].asNum());
    }},
    {"round", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)round(args[0].asNum()));
    }},
    {"sin", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)sin(args[0].asNum()));
    }},
    {"sqrt", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)sqrt(args[0].asNum()));
    }},
    {"tan", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)tan(args[0].asNum()));
    }},
    {"log", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)log(args[0].asNum()));
    }},
    {"log2", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)log2(args[0].asNum()));
    }},
    {"exp", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)exp(args[0].asNum()));
    }},
    {"%(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return Value::Nil();
        return Value((double)fmod(args[0].asNum(), args[1].asNum()));
    }},
    {"atan(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "x value")) return Value::Nil();
        return Value((double)atan2(args[0].asNum(), args[1].asNum()));
    }},
    {"==(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!args[1].isNum()) return Value::False();
        return Value(args[0].asNum() == args[1].asNum());
    }},
    {"!=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!args[1].isNum()) return Value::True();
        return Value(args[0].asNum() != args[1].asNum());
    }},
    {"~", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Bitwise operators always work on 32-bit unsigned ints.
        return Value((double)~(u32)args[0].asNum());
    }},
    {"..(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return Value::Nil();
        double from = args[0].asNum();
        double to = args[1].asNum();
        return (Value(meth->env->create<ObjRange>(MemoryTag::OBJ_RANGE, *meth->env, from, to, true)));
    }},
    {"...(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return Value::Nil();
        double from = args[0].asNum();
        double to = args[1].asNum();
        return (Value(meth->env->create<ObjRange>(MemoryTag::OBJ_RANGE, *meth->env, from, to, false)));
    }},
    {"min(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return Value::Nil();
        double value = args[0].asNum();
        double other = args[1].asNum();
        return Value((double)value <= other ? value : other);
    }},
    {"max(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return Value::Nil();
        double value = args[0].asNum();
        double other = args[1].asNum();
        return Value((double)value > other ? value : other);
    }},
    {"clamp(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Min value")) return Value::Nil();
        if (!Validation::validateNum(meth, args[2], "Max value")) return Value::Nil();
        double value = args[0].asNum();
        double min = args[1].asNum();
        double max = args[2].asNum();
        double result = (value < min) ? min : ((value > max) ? max : value);
        return Value((double)result);
    }},
    {"pow(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Power value")) return Value::Nil();
        return Value((double)pow(args[0].asNum(), args[1].asNum()));
    }},
    {"fraction", [](PrimitiveInterface* meth, Value* args) -> Value {
        double unused;
        return Value((double)modf(args[0].asNum(), &unused));
    }},
    {"isInfinity", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(std::isinf(args[0].asNum()));
    }},
    {"isInteger", [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = args[0].asNum();
        if (std::isnan(value) || std::isinf(value)) return Value::False();
        return Value(trunc(value) == value);
    }},
    {"isNan", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(std::isnan(args[0].asNum()));
    }},
    {"sign", [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = args[0].asNum();
        if (value > 0) {
            return Value((double)1);
        } else if (value < 0) {
            return Value((double)-1);
        } else {
            return Value((double)0);
        }
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"truncate", [](PrimitiveInterface* meth, Value* args) -> Value {
        double integer;
        modf(args[0].asNum(), &integer);
        return Value((double)integer);
    }}
};

CRD_CODE primitiveFuncList numFuncs = {
    sizeof(numMethods) / sizeof(numMethods[0]),
    numMethods};

CRD_CODE primitiveFuncList numMetaFuncs = {
    sizeof(numMetaMethods) / sizeof(numMetaMethods[0]),
    numMetaMethods};

/**********************************************************
 * RANGE
 **********************************************************
*/

CRD_CODE primitiveMap rangeMethods[] = {
    {"from", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjRange>()->getFrom());
    }},
    {"to", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjRange>()->getTo());
    }},
    {"min", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = args[0].as<ObjRange>();
        return Value((double)fmin(range->getFrom(), range->getTo()));
    }},
    {"max", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = args[0].as<ObjRange>();
        return Value((double)fmax(range->getFrom(), range->getTo()));
    }},
    {"isInclusive", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value(args[0].as<ObjRange>()->isInclusive());
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Assume the iterator is a number so that is the value of the range.
        return (args[1]);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = args[0].as<ObjRange>();
        std::string res = std::format("{}{}{}", range->getFrom(), range->isInclusive() ? ".." : "...", range->getTo());
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, res));
    }}};

CRD_CODE primitiveFuncList rangeFuncs = {
    sizeof(rangeMethods) / sizeof(rangeMethods[0]),
    rangeMethods};

/**********************************************************
 * STRING
 **********************************************************
*/

CRD_CODE primitiveMap stringMetaMethods[] = {
    {"fromCodePoint(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"fromByte(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Byte")) return Value::Nil();
        int byte = (int)args[1].asNum();
        if (byte < 0) {
            return meth->setError("Byte cannot be negative.");
        } else if (byte > 0xff) {
            return meth->setError("Byte cannot be greater than 0xff.");
        }
        ObjString* string = meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, std::string(1, (char)byte));
        return Value(string);
    }}};

CRD_CODE primitiveFuncList stringMetaFuncs = {
    sizeof(stringMetaMethods) / sizeof(stringMetaMethods[0]),
    stringMetaMethods};

CRD_CODE primitiveMap stringMethods[] = {
    {"byteAt_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        return Value((double)(u8)string->value()[index]);
    }},
    {"byteCount_", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)args[0].as<ObjString>()->length());
    }},
    {"codePointAt_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return Value::Nil();
        // If we are in the middle of a UTF-8 sequence, indicate that.
        const u8* bytes = (u8*)string->value().c_str();
        if ((bytes[index] & 0xc0) == 0x80) return Value((double)-1);
        // Decode the UTF-8 sequence.
        return Value((double)UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index));
    }},
    {"contains(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        return Value(string->value().find(search->value()) != std::string::npos);
    }},
    {"endsWith(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        // Edge case: If the search string is longer then return false right away.
        if (search->length() > string->length()) return Value::False();
        return Value(string->value().ends_with(search->value()));
    }},
    {"indexOf(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        size_t index = string->value().find(search->value());
        return Value((double) (index == std::string::npos ? -1 : (int)index));
    }},
    {"indexOf(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        u32 start = Validation::validateIndex(meth, args[2], string->length(), "Start");
        if (start == u32_max) return Value::Nil();
        size_t index = string->value().find(search->value(), start);
        return Value((double)(index == std::string::npos ? -1 : (int)index));
    }},
    {"hash", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = args[0].as<ObjString>();
        return Value((double)ObjString::hashString(string->value()));

    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"iterateByte_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"startsWith(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* search = args[1].as<ObjString>();
        // Edge case: If the search string is longer then return false right away.
        if (search->length() > string->length()) return Value::False();
        return Value(string->value().starts_with(search->value()));
    }},
    {"+(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Right operand")) return Value::Nil();
        ObjString* string = args[0].as<ObjString>();
        ObjString* other = args[1].as<ObjString>();
        return Value(meth->env->create<ObjString>(MemoryTag::OBJ_STRING, *meth->env, string->value() + other->value()));
    }},
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (args[0]);
    }}};

CRD_CODE primitiveFuncList stringFuncs = {
    sizeof(stringMethods) / sizeof(stringMethods[0]),
    stringMethods};

/**********************************************************
 * SYSTEM
 **********************************************************
*/

CRD_CODE primitiveMap systemMeta[] = {
    {"clock", [](PrimitiveInterface* meth, Value* args) -> Value {
        return Value((double)(double)clock() / CLOCKS_PER_SEC);
    }},
    {"gc()", [](PrimitiveInterface* meth, Value* args) -> Value {
        meth->env->collectGarbage();
        return Value::Nil();
    }},
    {"print()", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (meth->writeFn != nullptr) meth->writeFn("\n");
        return Value::Nil();
    }},
    // {"print(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
    //     if (meth->writeFn != nullptr) {
    //         int callMethod = meth->env->findMethodName("toString");
    //         Value string = meth->env->runMethodArgs(meth->fiber, callMethod, meth->status, args[1], args[0]);
    //         if (!string.is<ObjType::STRING>()) meth->writeFn("[invalid toString]");
    //         else meth->writeFn(string.as<ObjString>()->value());
    //     }
    //     return Value::Nil();
    // }},
    // {"writeObject_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
    //     if (meth->writeFn != nullptr) {
    //         int callMethod = meth->env->findMethodName("toString");
    //         Value string = meth->env->runMethodArgs(meth->fiber, callMethod, meth->status, args[1], args[0]);
    //         if (!string.is<ObjType::STRING>()) meth->writeFn("[invalid toString]");
    //         else meth->writeFn(string.as<ObjString>()->value());
    //     }
    //     return Value::Nil();
    // }},
    {"writeString_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (meth->writeFn != nullptr) meth->writeFn(args[1].as<ObjString>()->value());
        return (args[1]);
    }}};

CRD_CODE primitiveFuncList systemMetaFuncs = {
    sizeof(systemMeta) / sizeof(systemMeta[0]),
    systemMeta};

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

CRD_CODE primitiveMap metamMeta[] = {
    {"compile(_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        if (!Validation::validateBool(meth, args[2], "isExpression")) return Value::Nil();
        if (!Validation::validateBool(meth, args[3], "PrintErrors")) return Value::Nil();
        ObjClosure* closure = compile(meth, args[1].as<ObjString>()->value(), args[2].asBool(), args[3].asBool());
        return (closure == nullptr) ? Value::Nil() : Value(closure);
    }},
    {"eval(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        ObjClosure* closure = compile(meth, args[1].as<ObjString>()->value(), false, true);
        if (closure == nullptr) return meth->setError("Could not compile the source code.");
        meth->fiber->callFunction(closure, 1);
        meth->status = false;
        return Value::Nil();
    }},
    {"compileExpression(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        ObjClosure* closure = compile(meth, args[1].as<ObjString>()->value(), true, true);
        return (closure == nullptr) ? Value::Nil() : Value(closure);
    }},
    {"compile(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return Value::Nil();
        ObjClosure* closure = compile(meth, args[1].as<ObjString>()->value(), false, true);
        return (closure == nullptr) ? Value::Nil() : Value(closure);
    }},
    {"getModuleVariables(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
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
    }}};

CRD_CODE primitiveFuncList metaMetaFuncs = {
    sizeof(metamMeta) / sizeof(metamMeta[0]),
    metamMeta};

/**********************************************************
 * CORE FUNCTIONALITY
 **********************************************************
*/
CRD_CODE CoreFunctionality::CoreFunctionality(Environment* env): m_env(env) {
    this->m_coreModule = this->m_env->create<ObjModule>(MemoryTag::OBJ_MODULE, *this->m_env, "");
    this->m_env->addModule(Value::Nil(), this->m_coreModule);
    ObjClass* objectClass = this->setupClassDiagram(this->m_coreModule);
    this->createCoreType("Bool", objectClass, boolMethodList, ObjType::VAL_BOOL, this->m_empty, this->m_empty);
    this->createCoreType("Fiber", objectClass, fiberFuncs, ObjType::FIBER, fiberMetaFuncs, this->m_empty);
    this->createCoreType("Fn", objectClass, fnFuncs, ObjType::FN, fnMetaFuncs, fnFuncFuncs);
    this->createCoreType("Nil", objectClass, nullFuncs, ObjType::VAL_NIL, this->m_empty, this->m_empty);
    this->createCoreType("Num", objectClass, numFuncs, ObjType::VAL_NUM, numMetaFuncs, this->m_empty);
    this->createCoreType("Meta", objectClass, this->m_empty, ObjType::VAL_OBJ, metaMetaFuncs, this->m_empty);

    std::string coreModuleSourceStr(coreModuleSource);
    this->m_env->runSource("", coreModuleSourceStr);
    
    
    // MapSequence / SkipSequence / TakeSequence / WhereSequence
    //Sequence 
    ObjClass* stringCls = this->initializeCoreType("String", stringFuncs, ObjType::STRING, stringMetaFuncs, this->m_empty);
    // StringByteSequence / StringCodePointSequence
    this->initializeCoreType("List", listFuncs, ObjType::LIST, listMetaFuncs, this->m_empty);
    this->initializeCoreType("Map", mapFuncs, ObjType::MAP, mapMetaFuncs, this->m_empty);
    // MapEntry / MapKeySequence / MapValueSequence
    this->initializeCoreType("Range", rangeFuncs, ObjType::RANGE, this->m_empty, this->m_empty);
    this->initializeCoreType("System", this->m_empty, ObjType::VAL_OBJ, systemMetaFuncs, this->m_empty);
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

CRD_CODE ObjClass* CoreFunctionality::createCoreType(std::string name, ObjClass* superclass, primitiveFuncList funcs, ObjType type, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs) {
    ObjClass* newcls = this->defineFullClass(superclass, name);
    for (int i=0;i<metaFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls->classObj, metaFuncs.list[i].name, metaFuncs.list[i].prim);
    for (int i=0;i<funcs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcs.list[i].name, funcs.list[i].prim);
    for (int i=0;i<funcFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcFuncs.list[i].name, funcFuncs.list[i].prim, MethodType::FUNCTION_CALL);
    if (type != ObjType::VAL_OBJ) this->m_env->setClass(newcls, type);
    return newcls;
} 

CRD_CODE ObjClass* CoreFunctionality::initializeCoreType(std::string name, primitiveFuncList funcs, ObjType type, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs) {
    if (type == ObjType::VAL_OBJ) return this->setupBaseClass(name, funcs, metaFuncs, funcFuncs);
    return this->m_env->setClass(this->setupBaseClass(name, funcs, metaFuncs, funcFuncs), type);
}

CRD_CODE void CoreFunctionality::registerPrimitiveFunc(ObjClass* cls, std::string name, Primitive func, MethodType type) {
    int symbol = this->m_env->ensureMethodName(name);
    Method method = {type, {.primitive = func}};
    cls->bindMethod(*this->m_env, symbol, method);
}

CRD_CODE ObjClass* CoreFunctionality::setupBaseClass(std::string name, primitiveFuncList funcs, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs) {
    ObjClass* newcls = this->m_coreModule->findVariable(*m_env, name.c_str()).as<ObjClass>(); 
    for (int i=0;i<metaFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls->classObj, metaFuncs.list[i].name, metaFuncs.list[i].prim);
    for (int i=0;i<funcs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcs.list[i].name, funcs.list[i].prim);
    for (int i=0;i<funcFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcFuncs.list[i].name, funcFuncs.list[i].prim, MethodType::FUNCTION_CALL);
    return newcls;
}

CRD_CODE ObjClass* CoreFunctionality::defineClass(std::string name) {
    ObjClass* classObj = ObjClass::createSingleClass(*m_env, 0, name);
    this->m_coreModule->defineVariable(*m_env, name.c_str(), name.length(), Value(classObj), nullptr);
    return classObj;
}

CRD_CODE ObjClass* CoreFunctionality::defineFullClass(ObjClass* cls, std::string name) {
    ObjClass* classObj = ObjClass::create(*m_env, cls, 0, name);
    this->m_coreModule->defineVariable(*m_env, name.c_str(), name.length(), Value(classObj), nullptr);
    return classObj;
}

} // namespace Cardinal