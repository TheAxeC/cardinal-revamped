#include "core.h"

#include "validation.h"

#include "core_source.inc"

namespace Cardinal {
CRD_CODE primitiveMap classMethods[] = {
    {"name", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(AS_CLASS(args[0])->name);
     }},
    {"supertype", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjClass* classObj = AS_CLASS(args[0]);

         // Object has no superclass.
         if (classObj->superclass == NULL) return NULL_VAL;

         return OBJ_VAL(classObj->superclass);
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(AS_CLASS(args[0])->name);
     }},
    {"attributes", [](PrimitiveInterface* meth, Value* args) -> Value {
         return (AS_CLASS(args[0])->attributes);
     }}};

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

             classObj = classObj->superclass;
         } while (classObj != nullptr);

         return BOOL_VAL(false);
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         Obj* obj = AS_OBJ(args[0]);
         Value name = OBJ_VAL(obj->classObj->name);
         return (ObjString::format(meth->vm, "instance of @", name));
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
    this->vm->objectClass = this->defineClass("Object");
    for (int i=0;i<objectMethodList.length;i++) 
        this->registerPrimitiveFunc(this->vm->objectClass, objectMethodList.list[i].name, objectMethodList.list[i].prim);
    
    // Now we can define Class, which is a subclass of Object.
    this->vm->classClass = this->defineClass("Class");
    this->vm->classClass->bindSuperclass(this->vm, this->vm->objectClass);
    for (int i=0;i<classMethodList.length;i++) 
        this->registerPrimitiveFunc(this->vm->classClass, classMethodList.list[i].name, classMethodList.list[i].prim);

    // Finally, we can define Object's metaclass which is a subclass of Class.
    ObjClass* objectMetaclass = this->defineClass("Object metaclass");
    // Wire up the metaclass relationships now that all three classes are built.
    this->vm->objectClass->obj.classObj = objectMetaclass;
    objectMetaclass->obj.classObj = this->vm->classClass;
    this->vm->classClass->obj.classObj =  this->vm->classClass;
    // Do this after wiring up the metaclasses so objectMetaclass doesn't get collected.
    objectMetaclass->bindSuperclass(this->vm, this->vm->classClass);
    for (int i=0;i<classMetaMethodList.length;i++) 
        this->registerPrimitiveFunc(objectMetaclass, classMetaMethodList.list[i].name, classMetaMethodList.list[i].prim);
}

CRD_CODE CoreFunctionality::CoreFunctionality(CardinalInterpreter* vm): CoreInterface(vm) {
    this->coreModule = ObjModule::create(vm, nullptr);
    vm->pushRoot((Obj*)this->coreModule);
    this->vm->modules->set(this->vm, NULL_VAL, OBJ_VAL(this->coreModule));
    vm->popRoot();
    this->setupClassDiagram(this->coreModule);
    // The rest of the classes can now be defined normally.
    this->vm->interpret(NULL, coreModuleSource);
    initialize_core_bool(this);
    initialize_core_fiber(this);
    initialize_core_fn(this);
    initialize_core_null(this);
    initialize_core_num(this);
    initialize_core_string(this);
    initialize_core_list(this);
    initialize_core_map(this);
    initialize_core_range(this);
    initialize_core_system(this);
    initialize_core_meta(this);
    // While bootstrapping the core types and running the core module, a number
    // of string objects have been created, many of which were instantiated
    // before stringClass was stored in the VM. Some of them *must* be created
    // first -- the ObjClass for string itself has a reference to the ObjString
    // for its name.
    // These all currently have a NULL classObj pointer, so go back and assign
    // them now that the string class is known.
    for (Obj* obj = this->vm->gc.first; obj != NULL; obj = obj->next) {
        if (obj->type == ObjType::OBJ_STRING) obj->classObj = this->vm->stringClass;
    }
}
} // namespace Cardinal