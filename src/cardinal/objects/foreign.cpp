#include "cardinal.h"

#include "common.h"
#include "value.h"
#include <cstring>

namespace Cardinal {
/**********************************************************
 * FOREIGN INTERFACE 
 *      [CALLING C FROM CARDINAL]
 *      [STORING C DATA]
 **********************************************************
*/

CRD_CODE static ObjModule* getCheckedModule(Environment* env, std::string module) {
    if (module == "") return env->getModule(Value::Nil());
    Value moduleName = Value(env->create<ObjString>(MemoryTag::OBJ_STRING, *env, module));
    ObjModule* moduleObj = env->getModule(moduleName);
    ASSERT(moduleObj != nullptr, "Could not find module.");
    return moduleObj;
}

CRD_CODE void ForeignInterface::foreignClass(std::string module, std::string className, ForeignClassMethods methods) {
    ObjModule* mod = getCheckedModule(this->env, module.c_str());
    mod->defineForeignClass(*this->env, className, methods);
}

CRD_CODE void ForeignInterface::foreignMethod(std::string module, std::string className, bool isStatic, std::string signature, ForeignMethodFn func) {
    int symbol = this->env->ensureMethodName(signature);
    ObjModule* mod = getCheckedModule(this->env, module.c_str());
    mod->defineForeignMethod(*this->env, className, symbol, isStatic, func);
}

/**********************************************************
 * FOREIGN INTERFACE 
 *      [CALLING CARDINAL FROM C]
 **********************************************************
*/

CRD_CODE Function MethodHandler::createCallHandle(const char* signature) {
    ASSERT(signature != nullptr, "Signature cannot be nullptr.");
    Handle* handle = this->env->makeHandle(Value(this->env->createFunctionCall(signature)));
    return Function(this->env, handle);
}

CRD_CODE bool MethodHandler::hasModule(const char* module) {
    return getCheckedModule(this->env, module) != nullptr;
}

CRD_CODE bool MethodHandler::hasVariable(const char* module, const char* name) {
    ObjModule* moduleObj = getCheckedModule(this->env, module);
    int variableSlot = moduleObj->getVariableSymbol(name, strlen(name));
    return variableSlot != -1;
}

CRD_CODE ExternalValue MethodHandler::getVariable(const char* module, const char* name) {
    ObjModule* moduleObj = getCheckedModule(this->env, module);
    int variableSlot = moduleObj->getVariableSymbol(name, strlen(name));
    ASSERT(variableSlot != -1, "Could not find variable.");
    return {this->env->makeHandle(moduleObj->getVariable(variableSlot)), this->env};
}

CRD_CODE double MethodHandler::getSlotNum(int slot) {
    return this->args->args[slot].asNum();
}

CRD_CODE bool MethodHandler::getSlotBool(int slot) {
    return this->args->args[slot].asBool();
}

CRD_CODE ExternalValue MethodHandler::getSlotValue(int slot) {
    return {this->env->makeHandle(this->args->args[slot]), this->env};
}

CRD_CODE void MethodHandler::setReturn(double val) {
    this->args->args[0] = Value(val);
}

CRD_CODE void MethodHandler::setReturn(bool val) {
    this->args->args[0] = Value(val);
}

CRD_CODE void MethodHandler::setReturn() {
    this->args->args[0] = Value::Nil();
}

CRD_CODE void MethodHandler::setReturn(const char* param, int length) {
    this->args->args[0] = Value(this->env->create<ObjString>(MemoryTag::OBJ_STRING, *this->env, param, length));
}

CRD_CODE void MethodHandler::setReturn(ExternalValue* param) {
    this->args->args[0] = param->obj->value;
}

CRD_CODE ExternalValue MethodHandler::initForeign(int size) {
    ObjClass* classObj = this->args->args[0].as<ObjClass>();
    ASSERT(classObj->getNumFields() == -1, "Class must be a foreign class.");
    ObjForeign* foreign = this->env->create<ObjForeign>(MemoryTag::OBJ_FOREIGN, *this->env, classObj, size);
    return {this->env->makeHandle(Value(foreign)), this->env};
}

CRD_CODE void MethodHandler::interpret(std::string sourcePath, std::string& source) {
    this->env->runSource(sourcePath, source);
}

/**********************************************************
 * CARDINAL VALUE
 **********************************************************
*/

CRD_CODE void ExternalValue::release() {
    if (this->obj == nullptr) return;
    this->env->freeHandle(this->obj);
    this->obj = nullptr;
}

CRD_CODE bool ExternalValue::getBool() {
    return this->obj->value.asBool();
}

CRD_CODE const char* ExternalValue::getBytes(int* length) {
    *length = this->obj->value.as<ObjString>()->length();
    return this->obj->value.as<ObjString>()->value().c_str();
}

CRD_CODE double ExternalValue::getNum() {
    return this->obj->value.asNum();
}

CRD_CODE void* ExternalValue::getForeign() {
    return this->obj->value.as<ObjForeign>()->getData();
}

CRD_CODE void ExternalValue::makeList(int size) {
    this->obj->value = Value(this->env->create<ObjList>(MemoryTag::OBJ_LIST, *this->env, size));
}

CRD_CODE void ExternalValue::makeMap() {
    this->obj->value = Value(this->env->create<ObjMap>(MemoryTag::OBJ_MAP, *this->env));
}

/**********************************************************
 * CARDINAL FUNCTION
 **********************************************************
*/

CRD_CODE Function::Function(Environment* env, Handle* val) {
    this->obj = val;
    this->env = env;
}

CRD_CODE LangResult Function::call() {
    ObjFiber* handle = this->obj->value.as<ObjFiber>();
    LangResult result = this->env->runFiber(handle);
    if (handle->hasError()) {
        handle->returnArgument(Value(this->env->create<ObjString>(MemoryTag::OBJ_STRING, *this->env, handle->getError())));
        handle->emptyUpvalues();
        handle->resetCaller();
        handle->clearError();
        handle->setState(FiberState::OTHER);
    }
    // handle->numFrames = 1;
    // CallFrame& frame = handle->frames.emplace_back();
    handle->getFrame(0).setIP(handle->getStack()[0].as<ObjClosure>()->getCode().data());
    // The first slot always holds the closure.
    handle->setStackTop(handle->getStack()+1);
    return result;
}

CRD_CODE void Function::pushSlot(double param) {
    this->obj->value.as<ObjFiber>()->pushStack(Value(param));
}

CRD_CODE void Function::pushSlot(bool param) {
    this->obj->value.as<ObjFiber>()->pushStack(Value(param));
}

CRD_CODE void Function::pushSlot() {
    this->obj->value.as<ObjFiber>()->pushStack(Value::Nil());
}

CRD_CODE void Function::pushSlot(const char* bytes, int length) {
    this->obj->value.as<ObjFiber>()->pushStack(Value(this->env->create<ObjString>(MemoryTag::OBJ_STRING, *this->env, bytes, length)));
}

CRD_CODE void Function::pushSlot(ExternalValue* param) {
    this->obj->value.as<ObjFiber>()->pushStack(param->obj->value);
}

CRD_CODE ExternalValue Function::getResult() {
    Handle* handle = this->env->makeHandle(this->obj->value.as<ObjFiber>()->getStackTop()[0]);
    return {handle, this->env};
}

CRD_CODE double Function::getResultNum() {
    return this->obj->value.as<ObjFiber>()->getStackTop()[0].asNum();
}

CRD_CODE bool Function::getResultBool() {
    return this->obj->value.as<ObjFiber>()->getStackTop()[0].asBool();
}
} // namespace Cardinal