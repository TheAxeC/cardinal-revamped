#include "base.h"

#include "vm/vm.h"

namespace Cardinal {
CRD_CODE CoreInterface::CoreInterface(CardinalInterpreter* vm): vm(vm) {}

CRD_CODE void CoreInterface::registerPrimitiveFunc(ObjClass* cls, const char* name, Primitive func, MethodType type) {
    int symbol = this->vm->methodNames.ensure(this->vm, name, strlen(name));
    Method method;
    method.type = type;
    method.as.primitive = func;
    cls->bindMethod(this->vm, symbol, method);
}

CRD_CODE ObjClass* CoreInterface::setupBaseClass(const char* name, primitiveFuncList funcs, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs) {
    ObjClass* newcls = AS_CLASS(this->coreModule->findVariable(vm, name)); 
    for (int i=0;i<metaFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls->obj.classObj, metaFuncs.list[i].name, metaFuncs.list[i].prim);
    for (int i=0;i<funcs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcs.list[i].name, funcs.list[i].prim);
    for (int i=0;i<funcFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcFuncs.list[i].name, funcFuncs.list[i].prim, MethodType::METHOD_FUNCTION_CALL);
    return newcls;
}

CRD_CODE ObjClass* CoreInterface::defineClass(const char* name) {
    ObjString* nameString = AS_STRING(ObjString::create(vm, name));
    vm->pushRoot((Obj*)nameString);
    ObjClass* classObj = ObjClass::createSingleClass(vm, 0, nameString);
    this->coreModule->defineVariable(vm, name, nameString->length, OBJ_VAL(classObj), nullptr);
    vm->popRoot();
    return classObj;
}

CRD_CODE ObjClass* CoreInterface::defineFullClass(ObjClass* cls, const char* name) {
    ObjString* nameString = AS_STRING(ObjString::create(vm, name));
    vm->pushRoot((Obj*)nameString);
    ObjClass* classObj = ObjClass::create(vm, cls, 0, nameString);
    this->coreModule->defineVariable(vm, name, nameString->length, OBJ_VAL(classObj), nullptr);
    vm->popRoot();
    return classObj;
}
}  // namespace Cardinal