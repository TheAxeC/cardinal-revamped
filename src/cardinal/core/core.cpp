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
 * CORE FUNCTIONALITY
 **********************************************************
*/
CRD_CODE CoreFunctionality::CoreFunctionality(Interpreter* vm): m_vm(vm) {
    this->m_coreModule = vm->mem.create<ObjModule>(MemoryTag::OBJ_MODULE, vm, "");
    this->m_vm->modules->set(NULL_VAL, OBJ_VAL(this->m_coreModule));
    this->setupClassDiagram(this->m_coreModule);
    // The rest of the classes can now be defined normally.
    this->m_vm->interpret(NULL, coreModuleSource);
    this->initialize_core_bool();
    this->initialize_core_fiber();
    this->initialize_core_fn();
    this->initialize_core_null();
    this->initialize_core_num();
    this->initialize_core_string();
    this->initialize_core_list();
    this->initialize_core_map();
    this->initialize_core_range();
    this->initialize_core_system();
    this->initialize_core_meta();
    // While bootstrapping the core types and running the core module, a number
    // of string objects have been created, many of which were instantiated
    // before stringClass was stored in the VM. Some of them *must* be created
    // first -- the ObjClass for string itself has a reference to the ObjString
    // for its name.
    // These all currently have a NULL classObj pointer, so go back and assign
    // them now that the string class is known.
    for (Obj* obj = this->m_vm->gc.getFirst(); obj != NULL; obj = obj->next) {
        if (obj->type == ObjType::OBJ_STRING) obj->classObj = this->m_vm->stringClass;
    }
}

CRD_CODE void CoreFunctionality::registerPrimitiveFunc(ObjClass* cls, const char* name, Primitive func, MethodType type) {
    int symbol = this->m_vm->ensureMethodName(name);
    Method method;
    method.type = type;
    method.as.primitive = func;
    cls->bindMethod(this->m_vm, symbol, method);
}

CRD_CODE ObjClass* CoreFunctionality::setupBaseClass(const char* name, primitiveFuncList funcs, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs) {
    ObjClass* newcls = AS_CLASS(this->m_coreModule->findVariable(m_vm, name)); 
    for (int i=0;i<metaFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls->classObj, metaFuncs.list[i].name, metaFuncs.list[i].prim);
    for (int i=0;i<funcs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcs.list[i].name, funcs.list[i].prim);
    for (int i=0;i<funcFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcFuncs.list[i].name, funcFuncs.list[i].prim, MethodType::METHOD_FUNCTION_CALL);
    return newcls;
}

CRD_CODE ObjClass* CoreFunctionality::defineClass(const char* name) {
    std::string nameStr(name);
    ObjClass* classObj = ObjClass::createSingleClass(m_vm, 0, nameStr);
    this->m_coreModule->defineVariable(m_vm, name, nameStr.length(), OBJ_VAL(classObj), nullptr);
    return classObj;
}

CRD_CODE ObjClass* CoreFunctionality::defineFullClass(ObjClass* cls, const char* name) {
    std::string nameStr(name);
    ObjClass* classObj = ObjClass::create(m_vm, cls, 0, nameStr);
    this->m_coreModule->defineVariable(m_vm, name, nameStr.length(), OBJ_VAL(classObj), nullptr);
    return classObj;
}

/**********************************************************
 * SETUP CLASS DIAGRAM
 **********************************************************
*/

CRD_CODE primitiveMap classMethods[] = {
    {"name", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, AS_CLASS(args[0])->getName()));
     }},
    {"supertype", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjClass* classObj = AS_CLASS(args[0]);

         // Object has no superclass.
         if (classObj->getSuperclass() == NULL) return NULL_VAL;

         return OBJ_VAL(classObj->getSuperclass());
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, AS_CLASS(args[0])->getName()));
     }}
};

CRD_CODE primitiveFuncList classMethodList = {
    sizeof(classMethods) / sizeof(classMethods[0]),
    classMethods};

CRD_CODE primitiveMap classMetaMethods[] = {
    {"same(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return BOOL_VAL(ValueUtils::valuesEqual(args[1], args[2]));
     }}};

CRD_CODE primitiveFuncList classMetaMethodList = {
    sizeof(classMetaMethods) / sizeof(classMetaMethods[0]),
    classMetaMethods};

CRD_CODE primitiveMap objectMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
         return FALSE_VAL;
     }},
    {"==(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return BOOL_VAL(ValueUtils::valuesEqual(args[0], args[1]));
     }},
    {"!=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return BOOL_VAL(!ValueUtils::valuesEqual(args[0], args[1]));
     }},
    {"is(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         if (!IS_CLASS(args[1])) {
             return meth->setError("Right operand must be a class.");
         }
         ObjClass* classObj = meth->vm->getClass(args[0]);
         ObjClass* baseClassObj = AS_CLASS(args[1]);
         // Walk the superclass chain looking for the class.
         do {
             if (baseClassObj == classObj) return BOOL_VAL(true);

             classObj = classObj->getSuperclass();
         } while (classObj != nullptr);

         return BOOL_VAL(false);
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         Obj* obj = AS_OBJ(args[0]);
         return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, std::string("instance of ") + obj->classObj->getName()));
     }},
    {"type", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(meth->vm->getClass(args[0]));
     }}};

CRD_CODE primitiveFuncList objectMethodList = {
    sizeof(objectMethods) / sizeof(objectMethods[0]),
    objectMethods};

CRD_CODE void CoreFunctionality::setupClassDiagram(ObjModule* coreModule) {
    // Define the root Object class. This has to be done a little specially
    // because it has no superclass.
    this->m_vm->objectClass = this->defineClass("Object");
    for (int i=0;i<objectMethodList.length;i++) 
        this->registerPrimitiveFunc(this->m_vm->objectClass, objectMethodList.list[i].name, objectMethodList.list[i].prim);
    
    // Now we can define Class, which is a subclass of Object.
    this->m_vm->classClass = this->defineClass("Class");
    this->m_vm->classClass->bindSuperclass(this->m_vm, this->m_vm->objectClass);
    for (int i=0;i<classMethodList.length;i++) 
        this->registerPrimitiveFunc(this->m_vm->classClass, classMethodList.list[i].name, classMethodList.list[i].prim);

    // Finally, we can define Object's metaclass which is a subclass of Class.
    ObjClass* objectMetaclass = this->defineClass("Object metaclass");
    // Wire up the metaclass relationships now that all three classes are built.
    this->m_vm->objectClass->classObj = objectMetaclass;
    objectMetaclass->classObj = this->m_vm->classClass;
    this->m_vm->classClass->classObj =  this->m_vm->classClass;
    // Do this after wiring up the metaclasses so objectMetaclass doesn't get collected.
    objectMetaclass->bindSuperclass(this->m_vm, this->m_vm->classClass);
    for (int i=0;i<classMetaMethodList.length;i++) 
        this->registerPrimitiveFunc(objectMetaclass, classMetaMethodList.list[i].name, classMetaMethodList.list[i].prim);
}

/**********************************************************
 * BOOL
 **********************************************************
*/

CRD_CODE primitiveMap boolMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(!AS_BOOL(args[0]));
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (AS_BOOL(args[0])) {
            return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, "true"));
        } else {
            return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, "false"));
        }
    }}};

CRD_CODE primitiveFuncList boolMethodList = {
    sizeof(boolMethods) / sizeof(boolMethods[0]),
    boolMethods};

CRD_CODE void CoreFunctionality::initialize_core_bool() {
    this->m_vm->boolClass = this->setupBaseClass("Bool", boolMethodList, this->m_empty, this->m_empty);
}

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
        if (fiber->getCaller() != NULL) return vm->setError("Fiber has already been called.");
        if (fiber->getState() == FiberState::FIBER_ROOT) return vm->setError("Cannot call root fiber.");
        // Remember who ran it.
        fiber->setCaller(vm->vm->fiber);
    }
    if (fiber->getFrameCount() == 0) {
        return vm->setError(std::string("Cannot ") + verb + " a finished fiber.");
    }
    // When the calling fiber resumes, we'll store the result of the call in its
    // stack. If the call has two arguments (the fiber and the value), we only
    // need one slot for the result, so discard the other slot now.
    if (hasValue) vm->vm->fiber->dropStack();
    if (fiber->getFrameCount() == 1 &&
        fiber->getFrame(0).ip == fiber->getFrame(0).closure->getCode().data()) {
        // The fiber is being started for the first time. If its function takes a
        // parameter, bind an argument to it.
        if (fiber->getFrame(0).closure->getArity() == 1) {
            // fiber->stackTop[0] = hasValue ? args[1] : NULL_VAL;
            // fiber->stackTop++;
            fiber->pushStack(hasValue ? args[1] : NULL_VAL);
        }
    } else {
        // The fiber is being resumed, make yield() or transfer() return the result.
        fiber->returnValue(hasValue ? args[1] : NULL_VAL);
    }
    vm->vm->fiber = fiber;
    vm->status = false;
    return hasValue ? args[1] : NULL_VAL;
}

CRD_CODE primitiveMap fiberMetaMethods[] = {
    {"new(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return NULL_VAL;
        ObjClosure* closure = AS_CLOSURE(args[1]);
        if (closure->getArity() > 1) {
            return meth->setError("Function cannot take more than one parameter.");
        }
        return OBJ_VAL(meth->vm->mem.create<ObjFiber>(MemoryTag::OBJ_FIBER, meth->vm, closure));
    }},
    {"abort(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if IS_NULL(args[1]) {
            return args[1];
        }
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        meth->vm->fiber->setError(AS_CSTRING(args[1]));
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
        meth->vm->fiber = current->getCaller();
        // Unhook this fiber from the one that called it.
        current->resetCaller();
        current->setState(FiberState::FIBER_OTHER);
        if (meth->vm->fiber != NULL) {
            // Make the caller's run method return null.
            meth->vm->fiber->returnValue(NULL_VAL);
        }
        meth->status = false;
        return NULL_VAL;
    }},
    {"yield(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* current = meth->vm->fiber;
        meth->vm->fiber = current->getCaller();
        // Unhook this fiber from the one that called it.
        current->resetCaller();
        current->setState(FiberState::FIBER_OTHER);
        if (meth->vm->fiber != NULL) {
            // Make the caller's run method return the argument passed to yield.
            meth->vm->fiber->returnValue(args[1]);
            // When the yielding fiber resumes, we'll store the result of the yield
            // call in its stack. Since Fiber.yield(value) has two arguments (the Fiber
            // class and the value) and we only need one slot for the result, discard
            // the other slot now.
            current->dropStack();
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
        if (AS_FIBER(args[0])->hasError()) {
            return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, AS_FIBER(args[0])->getError()));
        }
        return NULL_VAL;
    }},
    {"isDone", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* runFiber = AS_FIBER(args[0]);
        return BOOL_VAL(runFiber->getFrameCount() == 0 || runFiber->hasError());
    }},
    {"transfer()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, false, false, "transfer to");
    }},
    {"transfer(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, false, true, "transfer to");
    }},
    {"transferError(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        runFiber(meth, AS_FIBER(args[0]), args, false, true, "transfer to");
        meth->vm->fiber->setError(AS_CSTRING(args[1]));
        meth->status = false;
        return NULL_VAL;
    }},
    {"try()", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, AS_FIBER(args[0]), args, true, false, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->vm->fiber->hasError()) meth->vm->fiber->setState(FiberState::FIBER_TRY);
        meth->status = false;
        return NULL_VAL;
    }},
    {"try(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, AS_FIBER(args[0]), args, true, true, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->vm->fiber->hasError()) meth->vm->fiber->setState(FiberState::FIBER_TRY);
        meth->status = false;
        return NULL_VAL;
    }}};

CRD_CODE primitiveFuncList fiberFuncs = {
    sizeof(fiberMethods) / sizeof(fiberMethods[0]),
    fiberMethods};

CRD_CODE primitiveFuncList fiberMetaFuncs = {
    sizeof(fiberMetaMethods) / sizeof(fiberMetaMethods[0]),
    fiberMetaMethods};

CRD_CODE void CoreFunctionality::initialize_core_fiber() {
    this->m_vm->fiberClass = this->setupBaseClass("Fiber", fiberFuncs, fiberMetaFuncs, this->m_empty);
}

/**********************************************************
 * FN
 **********************************************************
*/

static Value call_fn(PrimitiveInterface* meth, Value* args, int numArgs) {
    // +1 to include the function itself.
    meth->vm->callFunction(meth->vm->fiber, AS_CLOSURE(args[0]), numArgs + 1);
    meth->status = false;
    return NULL_VAL;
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

CRD_CODE primitiveMap fnMetaMethods[] = {
    {"new(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return NULL_VAL;
        // The block argument is already a function, so just return it.
        return (args[1]);
    }}};

CRD_CODE primitiveMap fnMethods[] = {
    {"arity", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_CLOSURE(args[0])->getArity());
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, "<fn>"));
    }}};

CRD_CODE primitiveFuncList fnFuncs = {
    sizeof(fnMethods) / sizeof(fnMethods[0]),
    fnMethods};

CRD_CODE primitiveFuncList fnMetaFuncs = {
    sizeof(fnMetaMethods) / sizeof(fnMetaMethods[0]),
    fnMetaMethods};

CRD_CODE primitiveFuncList fnFuncFuncs = {
    sizeof(fnFuncMethods) / sizeof(fnFuncMethods[0]),
    fnFuncMethods};

CRD_CODE void CoreFunctionality::initialize_core_fn() {
    this->m_vm->fnClass = this->setupBaseClass("Fn", fnFuncs, fnMetaFuncs, fnFuncFuncs);
}

/**********************************************************
 * LIST
 **********************************************************
*/

CRD_CODE primitiveMap listMetaMethods[] = {
    // Creates a new list of size args[1], with all elements initialized to args[2].
    {"filled(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Size")) return NULL_VAL;
        if (AS_NUM(args[1]) < 0) return meth->setError("Size cannot be negative.");
        u32 size = (u32)AS_NUM(args[1]);
        ObjList* list = meth->vm->mem.create<ObjList>(MemoryTag::OBJ_LIST, meth->vm, size);
        for (u32 i = 0; i < size; i++) {
            list->append(args[2]);
        }
        return OBJ_VAL(list);
    }},
    {"new()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(meth->vm->mem.create<ObjList>(MemoryTag::OBJ_LIST, meth->vm, 0));
    }}};

CRD_CODE primitiveMap listMethods[] = {
    {"add(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        AS_LIST(args[0])->append(args[1]);
        return (args[1]);
    }},
    // Adds an element to the list and then returns the list itself. This is called
    // by the compiler when compiling list literals instead of using add() to
    // minimize stack churn.
    {"addCore_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        // AS_LIST(args[0])->elements.write(meth->vm, args[1]);
        AS_LIST(args[0])->append(args[1]);
        // Return the list.
        return (args[0]);
    }},
    {"clear()", [](PrimitiveInterface* meth, Value* args) -> Value {
        AS_LIST(args[0])->clear();
        return NULL_VAL;
    }},
    {"count", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_LIST(args[0])->count());
    }},
    {"insert(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        // count + 1 here so you can "insert" at the very end.
        u32 index = Validation::validateIndex(meth, args[1], list->count() + 1,
                                            "Index");
        if (index == u32_max) return NULL_VAL;
        list->insert(args[2], index);
        return (args[2]);
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        // If we're starting the iteration, return the first index.
        if (IS_NULL(args[1])) {
            if (list->count() == 0) return FALSE_VAL;
            return NUM_VAL(0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
        // Stop if we're out of bounds.
        double index = AS_NUM(args[1]);
        if (index < 0 || index >= list->count() - 1) return FALSE_VAL;
        // Otherwise, move to the next index.
        return NUM_VAL(index + 1);
    }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Iterator");
        if (index == u32_max) return NULL_VAL;
        return (list->get(index));
    }},
    {"removeAt(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], list->count(), "Index");
        if (index == u32_max) return NULL_VAL;
        return (list->removeAt(index));
    }},
    {"remove(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        int index = list->indexOf(args[1]);
        if (index == -1) return NULL_VAL;
        return (list->removeAt(index));
    }},
    {"indexOf(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        return NUM_VAL(list->indexOf(args[1]));
    }},
    {"swap(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        u32 indexA = Validation::validateIndex(meth, args[1], list->count(), "Index 0");
        if (indexA == u32_max) return NULL_VAL;
        u32 indexB = Validation::validateIndex(meth, args[2], list->count(), "Index 1");
        if (indexB == u32_max) return NULL_VAL;
        Value a = list->get(indexA);
        list->set(indexA, list->get(indexB));
        list->set(indexB, a);
        return NULL_VAL;
    }},
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        if (IS_NUM(args[1])) {
            u32 index = Validation::validateIndex(meth, args[1], list->count(),
                                                "Subscript");
            if (index == u32_max) return NULL_VAL;
            return (list->get(index));
        }
        if (!IS_RANGE(args[1])) {
            return meth->setError("Subscript must be a number or a range.");
        }
        int step;
        u32 count = list->count();
        u32 start = Validation::calculateRange(meth, AS_RANGE(args[1]), &count, &step);
        if (start == u32_max) return NULL_VAL;
        ObjList* result = meth->vm->mem.create<ObjList>(MemoryTag::OBJ_LIST, meth->vm, count);
        for (u32 i = 0; i < count; i++) {
            result->append(list->get(start + i * step));
        }
        return OBJ_VAL(result);
    }},
    {"[_]=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], list->count(),
                                            "Subscript");
        if (index == u32_max) return NULL_VAL;
        list->set(index, args[2]);
        return (args[2]);
    }}};

CRD_CODE primitiveFuncList listFuncs = {
    sizeof(listMethods) / sizeof(listMethods[0]),
    listMethods};

CRD_CODE primitiveFuncList listMetaFuncs = {
    sizeof(listMetaMethods) / sizeof(listMetaMethods[0]),
    listMetaMethods};

CRD_CODE void CoreFunctionality::initialize_core_list() {
    this->m_vm->listClass =  this->setupBaseClass("List", listFuncs, listMetaFuncs, this->m_empty);
}

/**********************************************************
 * MAP
 **********************************************************
*/

CRD_CODE primitiveMap mapMetaMethods[] = {
    {"new()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(meth->vm->mem.create<ObjMap>(MemoryTag::OBJ_MAP, meth->vm));
    }}};

CRD_CODE primitiveMap mapMethods[] = {
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        ObjMap* map = AS_MAP(args[0]);
        Value value = map->get(args[1]);
        if (IS_UNDEFINED(value)) return NULL_VAL;
        return (value);
    }},
    {"[_]=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        AS_MAP(args[0])->set(args[1], args[2]);
        return (args[2]);
    }},
    // Adds an entry to the map and then returns the map itself. This is called by
    // the compiler when compiling map literals instead of using [_]=(_) to
    // minimize stack churn.
    {"addCore_(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        AS_MAP(args[0])->set(args[1], args[2]);
        // Return the map itself.
        return (args[0]);
    }},
    {"clear()", [](PrimitiveInterface* meth, Value* args) -> Value {
        AS_MAP(args[0])->clear();
        return NULL_VAL;
    }},
    {"containsKey(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        return BOOL_VAL(!IS_UNDEFINED(AS_MAP(args[0])->get(args[1])));
    }},
    {"count", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_MAP(args[0])->count());
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        if (map->count() == 0) return FALSE_VAL;
        // If we're starting the iteration, start at the first used entry.
        u32 index = 0;
        // Otherwise, start one past the last entry we stopped at.
        if (!IS_NULL(args[1])) {
            if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
            if (AS_NUM(args[1]) < 0) return FALSE_VAL;
            index = (u32)AS_NUM(args[1]);
            if (index >= map->count()-1) return FALSE_VAL;
            // Advance the iterator.
            index++;
        }
        return NUM_VAL(index);
    }},
    {"remove(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        return (AS_MAP(args[0])->removeKey(args[1]));
    }},
    {"keyIteratorValue_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], map->count(), "Iterator");
        if (index == u32_max) return NULL_VAL;
        Value res = map->getElementKey(index);
        if (IS_UNDEFINED(res)) return meth->setError("Invalid map iterator.");
        return res;
    }},
    {"valueIteratorValue_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], map->count(), "Iterator");
        if (index == u32_max) return NULL_VAL;
        Value res = map->getElementValue(index);
        if (IS_UNDEFINED(res)) return meth->setError("Invalid map iterator.");
        return res;
    }}};

CRD_CODE primitiveFuncList mapFuncs = {
    sizeof(mapMethods) / sizeof(mapMethods[0]),
    mapMethods};

CRD_CODE primitiveFuncList mapMetaFuncs = {
    sizeof(mapMetaMethods) / sizeof(mapMetaMethods[0]),
    mapMetaMethods};

CRD_CODE void CoreFunctionality::initialize_core_map() {
    this->m_vm->mapClass = this->setupBaseClass("Map", mapFuncs, mapMetaFuncs, this->m_empty);
}

/**********************************************************
 * NULL
 **********************************************************
*/

CRD_CODE primitiveMap nullMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (TRUE_VAL);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, "null"));
    }}};

CRD_CODE primitiveFuncList nullFuncs = {
    sizeof(nullMethods) / sizeof(nullMethods[0]),
    nullMethods};

CRD_CODE void CoreFunctionality::initialize_core_null() {
    this->m_vm->nullClass = this->setupBaseClass("Null", nullFuncs, this->m_empty, this->m_empty);
}

/**********************************************************
 * NUM
 **********************************************************
*/

CRD_CODE primitiveMap numMetaMethods[] = {
    {"fromString(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[1]);
        // Corner case: Can't parse an empty string.
        if (string->length() == 0) return NULL_VAL;
        errno = 0;
        char* end;
        double number = strtod(string->value().c_str(), &end);
        // Skip past any trailing whitespace.
        while (*end != '\0' && isspace((unsigned char)*end)) end++;
        if (errno == ERANGE) return meth->setError("Number literal is too large.");
        // We must have consumed the entire string. Otherwise, it contains non-number
        // characters and we can't parse it.
        if (end < string->value().c_str() + string->length()) return NULL_VAL;
        return NUM_VAL(number);
    }},
    {"infinity", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(INFINITY); }},
    {"nan", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(ValueUtils::doubleFromBits((u64)0x7FF8000000000000)); }}, // Max bits: 0x7FFFFFFFFFFFFFFF
    {"pi", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(3.14159265358979323846264338327950288); }},
    {"tau", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(6.28318530717958647692528676655900577); }},
    {"largest", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(DBL_MAX); }},
    {"smallest", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(DBL_MIN); }},
    {"maxSafeInteger", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(9007199254740991.0); }},
    {"minSafeInteger", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(-9007199254740991.0); }}
};

#define DEF_NUM_INFIX(name, op, type)                                 \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {                                       \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL; \
        return type(AS_NUM(args[0]) op AS_NUM(args[1]));            \
    }},

// Defines a primitive on Num that call infix bitwise [op].
#define DEF_NUM_BITWISE(name, op)                                     \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {                                \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL; \
        u32 left = (u32)AS_NUM(args[0]);                              \
        u32 right = (u32)AS_NUM(args[1]);                             \
        return NUM_VAL(left op right);                                    \
    }},

// Defines a primitive method on Num that returns the result of [fn].
#define DEF_NUM_FN(name, fn)             \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {          \
        return NUM_VAL(fn(AS_NUM(args[0]))); \
    }},

CRD_CODE primitiveMap numMethods[] = {
    // Defines a primitive on Num that calls infix [op] and returns [type].
    DEF_NUM_INFIX("-(_)", -, NUM_VAL)
    DEF_NUM_INFIX("+(_)", +, NUM_VAL)
    DEF_NUM_INFIX("*(_)", *, NUM_VAL)
    DEF_NUM_INFIX("/(_)", /, NUM_VAL)
    DEF_NUM_INFIX("<(_)", <, BOOL_VAL)
    DEF_NUM_INFIX(">(_)", >, BOOL_VAL)
    DEF_NUM_INFIX("<=(_)", <=, BOOL_VAL)
    DEF_NUM_INFIX(">=(_)", >=, BOOL_VAL)

    DEF_NUM_BITWISE("&(_)", &)
    DEF_NUM_BITWISE("|(_)", |)
    DEF_NUM_BITWISE("^(_)", ^)
    DEF_NUM_BITWISE("<<(_)", <<)
    DEF_NUM_BITWISE(">>(_)", >>)

    DEF_NUM_FN("abs", fabs)
    DEF_NUM_FN("acos", acos)
    DEF_NUM_FN("asin", asin)
    DEF_NUM_FN("atan", atan)
    DEF_NUM_FN("cbrt", cbrt)
    DEF_NUM_FN("ceil", ceil)
    DEF_NUM_FN("cos", cos)
    DEF_NUM_FN("floor", floor)
    DEF_NUM_FN("-", -)
    DEF_NUM_FN("round", round)
    DEF_NUM_FN("sin", sin)
    DEF_NUM_FN("sqrt", sqrt)
    DEF_NUM_FN("tan", tan)
    DEF_NUM_FN("log", log)
    DEF_NUM_FN("log2", log2)
    DEF_NUM_FN("exp", exp)

    {"%(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL;
        return NUM_VAL(fmod(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"atan(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "x value")) return NULL_VAL;
        return NUM_VAL(atan2(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"==(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!IS_NUM(args[1])) return FALSE_VAL;
        return BOOL_VAL(AS_NUM(args[0]) == AS_NUM(args[1]));
    }},
    {"!=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!IS_NUM(args[1])) return TRUE_VAL;
        return BOOL_VAL(AS_NUM(args[0]) != AS_NUM(args[1]));
    }},
    {"~", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Bitwise operators always work on 32-bit unsigned ints.
        return NUM_VAL(~(u32)AS_NUM(args[0]));
    }},
    {"..(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return NULL_VAL;
        double from = AS_NUM(args[0]);
        double to = AS_NUM(args[1]);
        return (OBJ_VAL(meth->vm->mem.create<ObjRange>(MemoryTag::OBJ_RANGE, meth->vm, from, to, true)));
    }},
    {"...(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return NULL_VAL;
        double from = AS_NUM(args[0]);
        double to = AS_NUM(args[1]);
        return (OBJ_VAL(meth->vm->mem.create<ObjRange>(MemoryTag::OBJ_RANGE, meth->vm, from, to, false)));
    }},
    {"min(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double other = AS_NUM(args[1]);
        return NUM_VAL(value <= other ? value : other);
    }},
    {"max(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double other = AS_NUM(args[1]);
        return NUM_VAL(value > other ? value : other);
    }},
    {"clamp(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Min value")) return NULL_VAL;
        if (!Validation::validateNum(meth, args[2], "Max value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double min = AS_NUM(args[1]);
        double max = AS_NUM(args[2]);
        double result = (value < min) ? min : ((value > max) ? max : value);
        return NUM_VAL(result);
    }},
    {"pow(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Power value")) return NULL_VAL;
        return NUM_VAL(pow(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"fraction", [](PrimitiveInterface* meth, Value* args) -> Value {
        double unused;
        return NUM_VAL(modf(AS_NUM(args[0]), &unused));
    }},
    {"isInfinity", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(std::isinf(AS_NUM(args[0])));
    }},
    {"isInteger", [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = AS_NUM(args[0]);
        if (std::isnan(value) || std::isinf(value)) return FALSE_VAL;
        return BOOL_VAL(trunc(value) == value);
    }},
    {"isNan", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(std::isnan(AS_NUM(args[0])));
    }},
    {"sign", [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = AS_NUM(args[0]);
        if (value > 0) {
            return NUM_VAL(1);
        } else if (value < 0) {
            return NUM_VAL(-1);
        } else {
            return NUM_VAL(0);
        }
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Edge case: If the value is NaN or infinity, different versions of libc
        // produce different outputs (some will format it signed and some won't). To
        // get reliable output, handle it ourselves.
        if (std::isnan(AS_NUM(args[0]))) return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, "nan"));
        if (std::isinf(AS_NUM(args[0]))) {
            if (AS_NUM(args[0]) > 0.0) return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, "infinity"));
            else return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, "-infinity"));
        }
        return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, std::format("{:.14g}", AS_NUM(args[0]))));
    }},
    {"truncate", [](PrimitiveInterface* meth, Value* args) -> Value {
        double integer;
        modf(AS_NUM(args[0]), &integer);
        return NUM_VAL(integer);
    }}
};

CRD_CODE primitiveFuncList numFuncs = {
    sizeof(numMethods) / sizeof(numMethods[0]),
    numMethods};

CRD_CODE primitiveFuncList numMetaFuncs = {
    sizeof(numMetaMethods) / sizeof(numMetaMethods[0]),
    numMetaMethods};

CRD_CODE void CoreFunctionality::initialize_core_num() {
    this->m_vm->numClass = this->setupBaseClass("Num", numFuncs, numMetaFuncs, this->m_empty);
}

/**********************************************************
 * RANGE
 **********************************************************
*/

CRD_CODE primitiveMap rangeMethods[] = {
    {"from", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_RANGE(args[0])->getFrom());
    }},
    {"to", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_RANGE(args[0])->getTo());
    }},
    {"min", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        return NUM_VAL(fmin(range->getFrom(), range->getTo()));
    }},
    {"max", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        return NUM_VAL(fmax(range->getFrom(), range->getTo()));
    }},
    {"isInclusive", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(AS_RANGE(args[0])->isInclusive());
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        // Special case: empty range.
        if (range->getFrom() == range->getTo() && !range->isInclusive()) return FALSE_VAL;
        // Start the iteration.
        if (IS_NULL(args[1])) return NUM_VAL(range->getFrom());
        if (!Validation::validateNum(meth, args[1], "Iterator")) return NULL_VAL;
        double iterator = AS_NUM(args[1]);
        // Iterate towards [to] from [from].
        if (range->getFrom() < range->getTo()) {
            iterator++;
            if (iterator > range->getTo()) return FALSE_VAL;
        } else {
            iterator--;
            if (iterator < range->getTo()) return FALSE_VAL;
        }
        if (!range->isInclusive() && iterator == range->getTo()) return FALSE_VAL;
        return NUM_VAL(iterator);
    }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Assume the iterator is a number so that is the value of the range.
        return (args[1]);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        std::string res = std::format("{}{}{}", range->getFrom(), range->isInclusive() ? ".." : "...", range->getTo());
        return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, res));
    }}};

CRD_CODE primitiveFuncList rangeFuncs = {
    sizeof(rangeMethods) / sizeof(rangeMethods[0]),
    rangeMethods};

CRD_CODE void CoreFunctionality::initialize_core_range() {
    this->m_vm->rangeClass = this->setupBaseClass("Range", rangeFuncs, this->m_empty, this->m_empty);
}

/**********************************************************
 * STRING
 **********************************************************
*/

CRD_CODE primitiveMap stringMetaMethods[] = {
    {"fromCodePoint(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Code point")) return NULL_VAL;
        int codePoint = (int)AS_NUM(args[1]);
        if (codePoint < 0) {
            return meth->setError("Code point cannot be negative.");
        } else if (codePoint > 0x10ffff) {
            return meth->setError("Code point cannot be greater than 0x10ffff.");
        }
        int length = UTF8Coder::encodeNumBytes(codePoint);
        ObjString* string = meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, length);
        UTF8Coder::encode(codePoint, (u8*)string->value().c_str());
        return OBJ_VAL(string);
    }},
    {"fromByte(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Byte")) return NULL_VAL;
        int byte = (int)AS_NUM(args[1]);
        if (byte < 0) {
            return meth->setError("Byte cannot be negative.");
        } else if (byte > 0xff) {
            return meth->setError("Byte cannot be greater than 0xff.");
        }
        ObjString* string = meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, std::string(1, (char)byte));
        return OBJ_VAL(string);
    }}};

CRD_CODE primitiveFuncList stringMetaFuncs = {
    sizeof(stringMetaMethods) / sizeof(stringMetaMethods[0]),
    stringMetaMethods};

CRD_CODE primitiveMap stringMethods[] = {
    {"byteAt_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return NULL_VAL;
        return NUM_VAL((u8)string->value()[index]);
    }},
    {"byteCount_", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_STRING(args[0])->length());
    }},
    {"codePointAt_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Index");
        if (index == u32_max) return NULL_VAL;
        // If we are in the middle of a UTF-8 sequence, indicate that.
        const u8* bytes = (u8*)string->value().c_str();
        if ((bytes[index] & 0xc0) == 0x80) return NUM_VAL(-1);
        // Decode the UTF-8 sequence.
        return NUM_VAL(UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index));
    }},
    {"contains(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        return BOOL_VAL(string->value().find(search->value()) != std::string::npos);
    }},
    {"endsWith(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        // Edge case: If the search string is longer then return false right away.
        if (search->length() > string->length()) return FALSE_VAL;
        return BOOL_VAL(string->value().ends_with(search->value()));
    }},
    {"indexOf(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        size_t index = string->value().find(search->value());
        return NUM_VAL(index == std::string::npos ? -1 : (int)index);
    }},
    {"indexOf(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        u32 start = Validation::validateIndex(meth, args[2], string->length(), "Start");
        if (start == u32_max) return NULL_VAL;
        size_t index = string->value().find(search->value(), start);
        return NUM_VAL(index == std::string::npos ? -1 : (int)index);
    }},
    {"hash", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        return NUM_VAL(ObjString::hashString(string->value()));

    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        // If we're starting the iteration, return the first index.
        if (IS_NULL(args[1])) {
            if (string->length() == 0) return FALSE_VAL;
            return NUM_VAL(0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
        if (AS_NUM(args[1]) < 0) return FALSE_VAL;
        u32 index = (u32)AS_NUM(args[1]);
        // Advance to the beginning of the next UTF-8 sequence.
        do {
            index++;
            if (index >= string->length()) return FALSE_VAL;
        } while ((string->value()[index] & 0xc0) == 0x80);
        return NUM_VAL(index);
    }},
    {"iterateByte_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        // If we're starting the iteration, return the first index.
        if (IS_NULL(args[1])) {
            if (string->length() == 0) return FALSE_VAL;
            return NUM_VAL(0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
        if (AS_NUM(args[1]) < 0) return FALSE_VAL;
        u32 index = (u32)AS_NUM(args[1]);
        // Advance to the next byte.
        index++;
        if (index >= string->length()) return FALSE_VAL;
        return NUM_VAL(index);
    }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length(), "Iterator");
        if (index == u32_max) return NULL_VAL;
        int codePoint = UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index);
        if (codePoint == -1) {
            // If it isn't a valid UTF-8 sequence, treat it as a single raw byte.
            char bytes[2];
            bytes[0] = string->value()[index];
            bytes[1] = '\0';
            return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, bytes, 1));
        }
        int length = UTF8Coder::encodeNumBytes(codePoint);
        ObjString* res = meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, length);
        UTF8Coder::encode(codePoint, (u8*)res->value().c_str());
        return OBJ_VAL(res);
    }},
    {"startsWith(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        // Edge case: If the search string is longer then return false right away.
        if (search->length() > string->length()) return FALSE_VAL;
        return BOOL_VAL(string->value().starts_with(search->value()));
    }},
    {"+(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Right operand")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* other = AS_STRING(args[1]);
        return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, string->value() + other->value()));
    }},
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        if (IS_NUM(args[1])) {
            int index = Validation::validateIndex(meth, args[1], string->length(), "Subscript");
            if (index == -1) return NULL_VAL;
            int codePoint = UTF8Coder::decode((u8*)string->value().c_str() + index, string->length() - index);
            if (codePoint == -1) {
                // If it isn't a valid UTF-8 sequence, treat it as a single raw byte.
                char bytes[2];
                bytes[0] = string->value()[index];
                bytes[1] = '\0';
                return OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, bytes, 1));
            }
            int length = UTF8Coder::encodeNumBytes(codePoint);
            ObjString* string = meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, length);
            UTF8Coder::encode(codePoint, (u8*)string->value().c_str());
            return OBJ_VAL(string);
        }
        if (!IS_RANGE(args[1])) {
            return meth->setError("Subscript must be a number or a range.");
        }
        int step;
        u32 count = string->length();
        int start = Validation::calculateRange(meth, AS_RANGE(args[1]), &count, &step);
        if (start == -1) return NULL_VAL;
        u8* from = (u8*)string->value().c_str();
        int length = 0;
        for (u32 i = 0; i < count; i++) {
            length += UTF8Coder::decodeNumBytes(from[start + i * step]);
        }
        ObjString* result = meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, length);
        result->value()[length] = '\0';
        u8* to = (u8*)result->value().c_str();
        for (u32 i = 0; i < count; i++) {
            int index = start + i * step;
            int codePoint = UTF8Coder::decode(from + index, string->length() - index);
            if (codePoint != -1) {
                to += UTF8Coder::encode(codePoint, to);
            }
        }
        return OBJ_VAL(result);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (args[0]);
    }}};

CRD_CODE primitiveFuncList stringFuncs = {
    sizeof(stringMethods) / sizeof(stringMethods[0]),
    stringMethods};

CRD_CODE void CoreFunctionality::initialize_core_string() {
    this->m_vm->stringClass = this->setupBaseClass("String", stringFuncs, stringMetaFuncs, this->m_empty);
}

/**********************************************************
 * SYSTEM
 **********************************************************
*/

CRD_CODE primitiveMap systemMeta[] = {
    {"clock", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL((double)clock() / CLOCKS_PER_SEC);
    }},
    {"gc()", [](PrimitiveInterface* meth, Value* args) -> Value {
        meth->vm->gc.collectGarbage(meth->vm);
        return NULL_VAL;
    }},
    {"writeString_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (meth->writeFn != NULL) meth->writeFn(AS_CSTRING(args[1]));
        return (args[1]);
    }}};

CRD_CODE primitiveFuncList systemMetaFuncs = {
    sizeof(systemMeta) / sizeof(systemMeta[0]),
    systemMeta};

CRD_CODE void CoreFunctionality::initialize_core_system() {
    this->setupBaseClass("System", this->m_empty, systemMetaFuncs, this->m_empty);
}

CRD_CODE primitiveMap metamMeta[] = {
    {"compile_(_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return NULL_VAL;
        if (!Validation::validateBool(meth, args[2], "isExpression")) return NULL_VAL;
        if (!Validation::validateBool(meth, args[3], "PrintErrors")) return NULL_VAL;
        // Look up the module surrounding the callsite. This is brittle. The -2 walks
        // up the callstack assuming that the meta module has one level of
        // indirection before hitting the user's code. Any change to meta may require
        // this constant to be tweaked.
        ObjFiber* currentFiber = meth->vm->fiber;
        ObjFn* fn = currentFiber->getFrame(currentFiber->getFrameCount() - 2).closure->getFunction();
        std::string& module = fn->getModuleName();
        ObjClosure* closure = meth->vm->compileSource(module.c_str(), AS_CSTRING(args[1]).c_str(), AS_BOOL(args[2]), AS_BOOL(args[3]));
        return (closure == nullptr) ? NULL_VAL : OBJ_VAL(closure);
    }},
    {"getModuleVariables_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        Value moduleValue = meth->vm->modules->get(args[1]);
        if (IS_UNDEFINED(moduleValue)) return NULL_VAL;
        ObjModule* module = AS_MODULE(moduleValue);
        ObjList* names = meth->vm->mem.create<ObjList>(MemoryTag::OBJ_LIST, meth->vm, module->getVariableCount());
        // Initialize the elements to null in case a collection happens when we
        // allocate the strings below.
        for (int i = 0; i < module->getVariableCount(); i++) {
            // TODO These need to be pinned, otherwise they can be collected
            Value symbol = OBJ_VAL(meth->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, meth->vm, module->getVariableName(i)));
            names->append(symbol);
        }
        return OBJ_VAL(names);
    }}};

CRD_CODE primitiveFuncList metaMetaFuncs = {
    sizeof(metamMeta) / sizeof(metamMeta[0]),
    metamMeta};

CRD_CODE void CoreFunctionality::initialize_core_meta() {
    this->setupBaseClass("Meta", this->m_empty, metaMetaFuncs, this->m_empty);
}

} // namespace Cardinal