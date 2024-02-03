#include "cardinal.h"

#include "vm/vm.h"

/**********************************************************
 * FOREIGN INTERFACE 
 *      [CALLING C FROM CARDINAL]
 *      [STORING C DATA]
 **********************************************************
 */

static ObjModule* getCheckedModule(CardinalInterpreter* vm, const char* module) {
    ASSERT(name != nullptr, "Variable name cannot be nullptr.");
    if (module == nullptr) return vm->getModule(NULL_VAL);
    Value moduleName = ObjString::format(vm, "$", module);
    vm->pushRoot(AS_OBJ(moduleName));
    ObjModule* moduleObj = vm->getModule(moduleName);
    ASSERT(moduleObj != nullptr, "Could not find module.");
    vm->popRoot();  // moduleName.
    return moduleObj;
}

void CardinalForeignInterface::foreignClass(const char* module, 
            const char* className, CardinalForeignClassMethods methods) {
    ObjModule* mod = getCheckedModule(this->vm, module);
    mod->defineForeignClass(this->vm, className, methods);
}

void CardinalForeignInterface::foreignMethod(const char* module, const char* className, 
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

CardinalFunction CardinalMethodHandler::createCallHandle(const char* signature) {
    ASSERT(signature != nullptr, "Signature cannot be nullptr.");
    CardinalHandle* handle = this->vm->makeHandle(OBJ_VAL(this->vm->createFunctionCall(signature)));
    return CardinalFunction(this->vm, handle);
}

bool CardinalMethodHandler::hasModule(const char* module) {
    return getCheckedModule(this->vm, module) != nullptr;
}

bool CardinalMethodHandler::hasVariable(const char* module, const char* name) {
    ObjModule* moduleObj = getCheckedModule(this->vm, module);
    int variableSlot = moduleObj->variableNames.find(name, strlen(name));
    return variableSlot != -1;
}

CardinalValue CardinalMethodHandler::getVariable(const char* module, const char* name) {
    ObjModule* moduleObj = getCheckedModule(this->vm, module);
    int variableSlot = moduleObj->variableNames.find(name, strlen(name));
    ASSERT(variableSlot != -1, "Could not find variable.");
    return {this->vm->makeHandle(moduleObj->variables.data[variableSlot]), this->vm};
}

double CardinalMethodHandler::getSlotNum(int slot) {
    return AS_NUM(this->args->args[slot]);
}

bool CardinalMethodHandler::getSlotBool(int slot) {
    return AS_BOOL(this->args->args[slot]);
}

CardinalValue CardinalMethodHandler::getSlotValue(int slot) {
    return {this->vm->makeHandle(this->args->args[slot]), this->vm};
}

void CardinalMethodHandler::setReturn(double val) {
    this->args->args[0] = NUM_VAL(val);
}

void CardinalMethodHandler::setReturn(bool val) {
    this->args->args[0] = BOOL_VAL(val);
}

void CardinalMethodHandler::setReturn() {
    this->args->args[0] = NULL_VAL;
}

void CardinalMethodHandler::setReturn(const char* param, int length) {
    this->args->args[0] = ObjString::create(vm, param, length);
}

void CardinalMethodHandler::setReturn(CardinalValue* param) {
    this->args->args[0] = param->obj->value;
}

CardinalValue CardinalMethodHandler::initForeign(int size) {
    ObjClass* classObj = AS_CLASS(this->args->args[0]);
    ASSERT(classObj->numFields == -1, "Class must be a foreign class.");
    ObjForeign* foreign = ObjForeign::create(vm, classObj, size);
    return {this->vm->makeHandle(OBJ_VAL(foreign)), this->vm};
}

void CardinalMethodHandler::interpret(const char* sourcePath, const char* source) {
    ObjFiber* current = this->vm->fiber;
    this->vm->interpret(sourcePath, source);
    this->vm->fiber = current;
}

/**********************************************************
 * CARDINAL VALUE
 **********************************************************
 */

void CardinalValue::release() {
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

bool CardinalValue::getBool() {
    return AS_BOOL(this->obj->value);
}

const char* CardinalValue::getBytes(int* length) {
    *length = AS_STRING(this->obj->value)->length;
    return AS_CSTRING(this->obj->value);
}

double CardinalValue::getNum() {
    return AS_NUM(this->obj->value);
}

void* CardinalValue::getForeign() {
    return AS_FOREIGN(this->obj->value)->data;
}

void CardinalValue::makeList(int size) {
    this->obj->value = OBJ_VAL(ObjList::create(this->vm, size));
}

void CardinalValue::makeMap() {
    this->obj->value = OBJ_VAL(ObjMap::create(this->vm));
}

/**********************************************************
 * CARDINAL FUNCTION
 **********************************************************
 */

CardinalFunction::CardinalFunction(CardinalInterpreter* vm, CardinalHandle* val) {
    this->obj = val;
    this->vm = vm;
}

LangResult CardinalFunction::call() {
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

void CardinalFunction::pushSlot(double param) {
    AS_FIBER(this->obj->value)->pushStack(NUM_VAL(param));
}

void CardinalFunction::pushSlot(bool param) {
    AS_FIBER(this->obj->value)->pushStack(BOOL_VAL(param));
}

void CardinalFunction::pushSlot() {
    AS_FIBER(this->obj->value)->pushStack(NULL_VAL);
}

void CardinalFunction::pushSlot(const char* bytes, int length) {
    AS_FIBER(this->obj->value)->pushStack(ObjString::create(vm, bytes, length));
}

void CardinalFunction::pushSlot(CardinalValue* param) {
    AS_FIBER(this->obj->value)->pushStack(param->obj->value);
}

CardinalValue CardinalFunction::getResult() {
    CardinalHandle* handle = this->vm->makeHandle(AS_FIBER(this->obj->value)->stackTop[0]);
    return {handle, this->vm};
}

double CardinalFunction::getResultNum() {
    return AS_NUM(AS_FIBER(this->obj->value)->stackTop[0]);
}

bool CardinalFunction::getResultBool() {
    return AS_NUM(AS_FIBER(this->obj->value)->stackTop[0]);
}