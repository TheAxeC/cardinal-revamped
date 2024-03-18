#include "cardinal.h"

#include "vm/vm.h"

namespace Cardinal {
/**********************************************************
 * FOREIGN INTERFACE 
 *      [CALLING C FROM CARDINAL]
 *      [STORING C DATA]
 **********************************************************
*/

CRD_CODE static ObjModule* getCheckedModule(CardinalInterpreter* vm, const char* module) {
    ASSERT(name != nullptr, "Variable name cannot be nullptr.");
    if (module == nullptr) return vm->getModule(NULL_VAL);
    Value moduleName = ObjString::format(vm, "$", module);
    vm->pushRoot(AS_OBJ(moduleName));
    ObjModule* moduleObj = vm->getModule(moduleName);
    ASSERT(moduleObj != nullptr, "Could not find module.");
    vm->popRoot();  // moduleName.
    return moduleObj;
}

CRD_CODE void CardinalForeignInterface::foreignClass(const char* module, 
            const char* className, CardinalForeignClassMethods methods) {
    ObjModule* mod = getCheckedModule(this->vm, module);
    mod->defineForeignClass(this->vm, className, methods);
}

CRD_CODE void CardinalForeignInterface::foreignMethod(const char* module, const char* className, 
            bool isStatic, const char* signature, CardinalForeignMethodFn func) {
    int symbol = this->vm->methodNames.ensure(this->vm, signature, strlen(signature));
    ObjModule* mod = getCheckedModule(this->vm, module);
    mod->defineForeignMethod(this->vm, className, symbol, isStatic, func);
}

/**********************************************************
 * FOREIGN INTERFACE 
 *      [CALLING CARDINAL FROM C]
 **********************************************************
*/

CRD_CODE CardinalFunction CardinalMethodHandler::createCallHandle(const char* signature) {
    ASSERT(signature != nullptr, "Signature cannot be nullptr.");
    CardinalHandle* handle = this->vm->makeHandle(OBJ_VAL(this->vm->createFunctionCall(signature)));
    return CardinalFunction(this->vm, handle);
}

CRD_CODE bool CardinalMethodHandler::hasModule(const char* module) {
    return getCheckedModule(this->vm, module) != nullptr;
}

CRD_CODE bool CardinalMethodHandler::hasVariable(const char* module, const char* name) {
    ObjModule* moduleObj = getCheckedModule(this->vm, module);
    int variableSlot = moduleObj->variableNames.find(name, strlen(name));
    return variableSlot != -1;
}

CRD_CODE CardinalValue CardinalMethodHandler::getVariable(const char* module, const char* name) {
    ObjModule* moduleObj = getCheckedModule(this->vm, module);
    int variableSlot = moduleObj->variableNames.find(name, strlen(name));
    ASSERT(variableSlot != -1, "Could not find variable.");
    return {this->vm->makeHandle(moduleObj->variables.data[variableSlot]), this->vm};
}

CRD_CODE double CardinalMethodHandler::getSlotNum(int slot) {
    return AS_NUM(this->args->args[slot]);
}

CRD_CODE bool CardinalMethodHandler::getSlotBool(int slot) {
    return AS_BOOL(this->args->args[slot]);
}

CRD_CODE CardinalValue CardinalMethodHandler::getSlotValue(int slot) {
    return {this->vm->makeHandle(this->args->args[slot]), this->vm};
}

CRD_CODE void CardinalMethodHandler::setReturn(double val) {
    this->args->args[0] = NUM_VAL(val);
}

CRD_CODE void CardinalMethodHandler::setReturn(bool val) {
    this->args->args[0] = BOOL_VAL(val);
}

CRD_CODE void CardinalMethodHandler::setReturn() {
    this->args->args[0] = NULL_VAL;
}

CRD_CODE void CardinalMethodHandler::setReturn(const char* param, int length) {
    this->args->args[0] = ObjString::create(vm, param, length);
}

CRD_CODE void CardinalMethodHandler::setReturn(CardinalValue* param) {
    this->args->args[0] = param->obj->value;
}

CRD_CODE CardinalValue CardinalMethodHandler::initForeign(int size) {
    ObjClass* classObj = AS_CLASS(this->args->args[0]);
    ASSERT(classObj->numFields == -1, "Class must be a foreign class.");
    ObjForeign* foreign = ObjForeign::create(vm, classObj, size);
    return {this->vm->makeHandle(OBJ_VAL(foreign)), this->vm};
}

CRD_CODE void CardinalMethodHandler::interpret(const char* sourcePath, const char* source) {
    ObjFiber* current = this->vm->fiber;
    this->vm->interpret(sourcePath, source);
    this->vm->fiber = current;
}

/**********************************************************
 * CARDINAL VALUE
 **********************************************************
*/

CRD_CODE void CardinalValue::release() {
    if (this->obj == nullptr) return;
    CardinalHandle* handle = this->obj;
    // Update the VM's head pointer if we're releasing the first handle.
    if (this->vm->handles == handle) this->vm->handles = handle->next;
    // Unlink it from the list.
    if (handle->prev != nullptr) handle->prev->next = handle->next;
    if (handle->next != nullptr) handle->next->prev = handle->prev;
    // Clear it out. This isn't strictly necessary since we're going to free it,
    // but it makes for easier debugging.
    handle->prev = nullptr;
    handle->next = nullptr;
    handle->value = NULL_VAL;
    this->vm->deallocate<CardinalHandle>(handle);
    this->obj = nullptr;
}

CRD_CODE bool CardinalValue::getBool() {
    return AS_BOOL(this->obj->value);
}

CRD_CODE const char* CardinalValue::getBytes(int* length) {
    *length = AS_STRING(this->obj->value)->length;
    return AS_CSTRING(this->obj->value);
}

CRD_CODE double CardinalValue::getNum() {
    return AS_NUM(this->obj->value);
}

CRD_CODE void* CardinalValue::getForeign() {
    return AS_FOREIGN(this->obj->value)->data;
}

CRD_CODE void CardinalValue::makeList(int size) {
    this->obj->value = OBJ_VAL(ObjList::create(this->vm, size));
}

CRD_CODE void CardinalValue::makeMap() {
    this->obj->value = OBJ_VAL(ObjMap::create(this->vm));
}

/**********************************************************
 * CARDINAL FUNCTION
 **********************************************************
*/

CRD_CODE CardinalFunction::CardinalFunction(CardinalInterpreter* vm, CardinalHandle* val) {
    this->obj = val;
    this->vm = vm;
}

CRD_CODE LangResult CardinalFunction::call() {
    ObjFiber* handle = AS_FIBER(this->obj->value);
    ObjFiber* current = this->vm->fiber;
    LangResult result = this->vm->runInterpreter(handle);
    this->vm->fiber = current;
    if (handle->hasError()) {
        handle->stackTop[-1] = handle->error;

        handle->openUpvalues = NULL;
        handle->caller = NULL;
        handle->error = NULL_VAL;
        handle->state = FiberState::FIBER_OTHER;
    }
    handle->numFrames = 1;
    handle->frames[0].ip = AS_CLOSURE(handle->stack[0])->fn->code.data;
    // The first slot always holds the closure.
    handle->stackTop = handle->stack+1;
    return result;
}

CRD_CODE void CardinalFunction::pushSlot(double param) {
    AS_FIBER(this->obj->value)->pushStack(NUM_VAL(param));
}

CRD_CODE void CardinalFunction::pushSlot(bool param) {
    AS_FIBER(this->obj->value)->pushStack(BOOL_VAL(param));
}

CRD_CODE void CardinalFunction::pushSlot() {
    AS_FIBER(this->obj->value)->pushStack(NULL_VAL);
}

CRD_CODE void CardinalFunction::pushSlot(const char* bytes, int length) {
    AS_FIBER(this->obj->value)->pushStack(ObjString::create(vm, bytes, length));
}

CRD_CODE void CardinalFunction::pushSlot(CardinalValue* param) {
    AS_FIBER(this->obj->value)->pushStack(param->obj->value);
}

CRD_CODE CardinalValue CardinalFunction::getResult() {
    CardinalHandle* handle = this->vm->makeHandle(AS_FIBER(this->obj->value)->stackTop[0]);
    return {handle, this->vm};
}

CRD_CODE double CardinalFunction::getResultNum() {
    return AS_NUM(AS_FIBER(this->obj->value)->stackTop[0]);
}

CRD_CODE bool CardinalFunction::getResultBool() {
    return AS_NUM(AS_FIBER(this->obj->value)->stackTop[0]);
}
} // namespace Cardinal