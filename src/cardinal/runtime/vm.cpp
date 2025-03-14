#include <new>

#include "vm.h"

#include "cardinal.h"
#include "common.h"
#include "opcodes.h"

#include "core/core.h"
#include "compiler/compiler.h"

#include "default.h"

#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC || DEBUG_RUNTIME_ERROR_STACK_TRACE
    #include <ctime>
    #include <cstdio>
    #include "utils/debug.h"
#endif

namespace Cardinal {

CRD_CODE extern void* cardinalRealloc(Interpreter* vm, void* memory, u32 oldSize, u32 newSize) {
    return vm->reallocate(memory, oldSize, newSize);
}

/**********************************************************
 * VIRTUALMACHINE
 **********************************************************
*/

CRD_CODE VirtualMachine::VirtualMachine(): VirtualMachine(Configuration()) {}

CRD_CODE VirtualMachine::VirtualMachine(Configuration config) {
    void* userData = config.userData;
    ReallocateFn reallocate = config.reallocateFn ? config.reallocateFn : defaultReallocate;
    this->vm = new (reallocate(NULL, sizeof(*vm), userData)) Interpreter();
    // Copy the configuration if given one.
    this->vm->config = config;
    // We choose to set this after copying,
    // rather than modifying the user config pointer
    this->vm->config.reallocateFn = reallocate;
    this->vm->gc.configure(reallocate, config.minHeapSize, config.heapGrowthPercent, config.initialHeapSize, userData);
    this->vm->config.writeFn = config.writeFn ? config.writeFn : defaultWriter;
    this->vm->config.errorFn = config.errorFn ? config.errorFn : defaultErrorFn;
    if (config.moduleLoader == nullptr) {
        this->vm->config.moduleLoader = new (reallocate(NULL, sizeof(DefaultModuleLoader), userData)) DefaultModuleLoader(); ;
        this->vm->allocModuleLoader = true;
    }
    this->vm->methodNames.init();
    this->vm->modules = ObjMap::create(vm);
    CoreFunctionality core(this->vm);
}

CRD_CODE VirtualMachine::~VirtualMachine() {
    ASSERT(this->vm->methodNames.count > 0, "VM appears to have already been freed.");
    // Free all of the GC objects.
    this->vm->gc.freeAll(this->vm);
    // Tell the user if they didn't free any handles. We don't want to just free
    // them here because the host app may still have pointers to them that they
    // may try to use. Better to tell them about the bug early.
    ASSERT(this->vm->handles == NULL, "All handles have not been released.");
    if (this->vm->allocModuleLoader) 
        this->vm->deallocate<DefaultModuleLoader>((DefaultModuleLoader*) this->vm->config.moduleLoader);
    this->vm->methodNames.clear(this->vm);
    this->vm->config.reallocateFn(this->vm, 0, this->vm->config.userData);
}

CRD_CODE LangResult VirtualMachine::interpret(const char* module, const char* source) {
    return vm->interpret(module, source);
}

CRD_CODE void VirtualMachine::collectGarbage() {
    this->vm->gc.collectGarbage(this->vm);
}

CRD_CODE int VirtualMachine::getVersion() {
    return Interpreter::VERSION;
}

CRD_CODE ForeignInterface VirtualMachine::getForeignInterface() {
    return {this->vm};
}

/**********************************************************
 * OBJECT MANAGEMENT
 **********************************************************
*/

CRD_CODE Handle* Interpreter::makeHandle(Value value) {
    if (IS_OBJ(value)) this->pushRoot(AS_OBJ(value));
    // Make a handle for it.
    Handle* handle = this->allocate<Handle>();
    handle->value = value;
    if (IS_OBJ(value)) this->popRoot();
    // Add it to the front of the linked list of handles.
    if (this->handles != nullptr) this->handles->prev = handle;
    handle->prev = nullptr;
    handle->next = this->handles;
    this->handles = handle;
    return handle;
}

CRD_CODE ObjModule* Interpreter::makeModule(Value name) {
    ObjModule* module = this->getModule(name);
    if (module == NULL) {
        module = ObjModule::create(this, AS_STRING(name));
        // It's possible for the set below to resize the modules map,
        // and trigger a GC while doing so. When this happens it will collect
        // the module we've just created. Once in the map it is safe.
        this->pushRoot((Obj*)module);
        // Store it in the VM's module registry so we don't load the same module
        // multiple times.
        this->modules->set(this, name, OBJ_VAL(module));
        this->popRoot();
        // Implicitly import the core module.
        ObjModule* coreModule = this->getModule(NULL_VAL);
        for (int i = 0; i < coreModule->variables.count; i++) {
            module->defineVariable(this,
                            coreModule->variableNames.data[i]->value,
                            coreModule->variableNames.data[i]->length,
                            coreModule->variables.data[i], NULL);
        }
        // Implicitly copy the foreign methods defined in the code module
        if (coreModule->foreignCls) {
            module->foreignCls = ObjMap::create(this);
            for(auto it = coreModule->foreignCls->map.begin(); it != coreModule->foreignCls->map.end(); it++) {
                module->foreignCls->set(this, it->first, it->second);
            }
            // for (u32 attrIdx = 0; attrIdx < coreModule->foreignCls->capacity; attrIdx++) {
            //     const MapEntry* attrEntry = &coreModule->foreignCls->entries[attrIdx];
            //     if (IS_UNDEFINED(attrEntry->key)) continue;
            //     module->foreignCls->set(this, attrEntry->key, attrEntry->value);
            // }
        }
    }
    return module;
}

CRD_CODE ObjModule* Interpreter::getModule(Value name) {
    Value moduleValue = this->modules->get(name);
    return !IS_UNDEFINED(moduleValue) ? AS_MODULE(moduleValue) : NULL;
}

CRD_CODE void Interpreter::pushRoot(Obj* obj) {
    ASSERT(obj != NULL, "Can't root NULL.");
    ASSERT(this->numTempRoots < Interpreter::MAX_TEMP_ROOTS, "Too many temporary roots.");
    this->tempRoots[this->numTempRoots++] = obj;
}

CRD_CODE void Interpreter::popRoot() {
    ASSERT(this->numTempRoots > 0, "No temporary roots to release.");
    this->numTempRoots--;
}

CRD_CODE void* Interpreter::reallocate(void* memory, size_t oldSize, size_t newSize) {
#if DEBUG_TRACE_MEMORY
    // Explicit cast because size_t has different sizes on 32-bit and 64-bit and
    // we need a consistent type for the format string.
    printf("reallocate %p %lu -> %lu\n", memory, (unsigned long)oldSize, (unsigned long)newSize);
#endif
    // If new bytes are being allocated, add them to the total count. If objects
    // are being completely deallocated, we don't track that (since we don't
    // track the original size). Instead, that will be handled while marking
    // during the next GC.
    this->gc.addBytes(newSize - oldSize);
#if DEBUG_GC_STRESS
    // Since collecting calls this function to free things, make sure we don't
    // recurse.
    if (newSize > 0) this->collectGarbage();
#else
    if (newSize > 0) this->gc.checkCollect(this);
#endif
    return this->config.reallocateFn(memory, newSize, this->config.userData);
}

CRD_CODE Value Interpreter::validateSuperclass(Value name, Value superclassValue, int numFields) {
    // Make sure the superclass is a class.
    if (!IS_CLASS(superclassValue)) {
        return ObjString::format(this,
                                "Class '@' cannot inherit from a non-class object.",
                                name);
    }
    // Make sure it doesn't inherit from a sealed built-in type. Primitive methods
    // on these classes assume the instance is one of the other Obj___ types and
    // will fail horribly if it's actually an ObjInstance.
    ObjClass* superclass = AS_CLASS(superclassValue);
    if (superclass == this->classClass ||
        superclass == this->fiberClass ||
        superclass == this->fnClass ||  // Includes OBJ_CLOSURE.
        superclass == this->listClass ||
        superclass == this->mapClass ||
        superclass == this->rangeClass ||
        superclass == this->stringClass ||
        superclass == this->boolClass ||
        superclass == this->nullClass ||
        superclass == this->numClass) {
        return ObjString::format(this,
                                "Class '@' cannot inherit from built-in class '@'.",
                                name, OBJ_VAL(superclass->name));
    }
    if (superclass->numFields == -1) {
        return ObjString::format(this,
                                "Class '@' cannot inherit from foreign class '@'.",
                                name, OBJ_VAL(superclass->name));
    }
    if (numFields == -1 && superclass->numFields > 0) {
        return ObjString::format(this,
                                "Foreign class '@' may not inherit from a class with fields.",
                                name);
    }
    if (superclass->numFields + numFields > ObjClass::MAX_FIELDS) {
        return ObjString::format(this,
                                "Class '@' may not have more than 255 fields, including inherited "
                                "ones.",
                                name);
    }
    return NULL_VAL;
}

CRD_CODE void Interpreter::runtimeError() {
    ASSERT(this->fiber->hasError(), "Should only call this after an error.");
    ObjFiber* current = this->fiber;
    Value error = current->error;
    while (current != nullptr) {
        // Every fiber along the call chain gets aborted with the same error.
        current->error = error;
        // If the caller ran this fiber using "try", give it the error and stop.
        if (current->state == FiberState::FIBER_TRY) {
            // Make the caller's try method return the error message.
            current->caller->stackTop[-1] = this->fiber->error;
            this->fiber = current->caller;
            return;
        }
        // Otherwise, unhook the caller since we will never resume and return to it.
        ObjFiber* caller = current->caller;
        current->caller = nullptr;
        current = caller;
    }
    // If we got here, nothing caught the error, so show the stack trace.
    #if DEBUG_RUNTIME_ERROR_STACK_TRACE
        Debug::debugPrintStackTrace(this);
    #endif
    this->fiber = nullptr;
}

CRD_CODE ObjFiber* Interpreter::createFunctionCall(const char* signature) {
    int signatureLength = (int)strlen(signature);
    int numParams = 0;
    if (signature[signatureLength - 1] == ')') {
        for (int i = signatureLength - 1; i > 0 && signature[i] != '('; i--) {
            if (signature[i] == '_') numParams++;
        }
    }
    // Count subscript arguments.
    if (signature[0] == '[') {
        for (int i = 0; i < signatureLength && signature[i] != ']'; i++) {
            if (signature[i] == '_') numParams++;
        }
    }
    // Add the signatue to the method table.
    int method = this->methodNames.ensure(this, signature, signatureLength);
    // Create a little stub function that assumes the arguments are on the stack
    // and calls the method.
    ObjFn* fn = ObjFn::create(this, nullptr, numParams + 1);
    // Wrap the function in a closure and then in a handle. Do this here so it
    // doesn't get collected as we fill it in.
    this->pushRoot((Obj*) fn);
    ObjClosure* closure = ObjClosure::create(this, fn);
    this->pushRoot((Obj*) closure);
    fn->code.write(this, (u8)((u8)Opcode::CALL_0 + numParams));
    fn->code.write(this, (method >> 8) & 0xff);
    fn->code.write(this, method & 0xff);
    fn->code.write(this, (u8)Opcode::RETURN);
    fn->code.write(this, (u8)Opcode::END);
    fn->debug->sourceLines.fill(this, 0, 5);
    fn->bindName(this, signature, signatureLength);
    ObjFiber* fiber = ObjFiber::create(this, closure);
    this->popRoot();
    this->popRoot();
    return fiber;
}

/**********************************************************
 * INTERPRETER
 **********************************************************
*/

CRD_CODE LangResult Interpreter::interpret(const char* module, const char* source) {
    ObjClosure* closure = this->compileSource(module, source, false, true);
    if (closure == NULL) return LangResult::COMPILE_ERROR;
    this->pushRoot((Obj*)closure);
    ObjFiber* fiber = ObjFiber::create(this, closure);
    this->popRoot();  // closure.
    return this->runInterpreter(fiber);
}

CRD_CODE ObjClosure* Interpreter::compileSource(const char* module, const char* source, bool isExpression, bool printErrors) {
    Value nameValue = NULL_VAL;
    if (module != NULL) {
        nameValue = ObjString::create(this, module);
        this->pushRoot(AS_OBJ(nameValue));
    }
    ObjClosure* closure = this->compileInModule(nameValue, source, isExpression, printErrors);
    if (module != NULL) this->popRoot();  // nameValue.
    return closure;
}

CRD_CODE ObjClosure* Interpreter::compileInModule(Value name, const char* source,
                                bool isExpression, bool printErrors) {
    // See if the module has already been loaded.
    ObjModule* module = this->makeModule(name);
    std::string_view str_name = module->name ? std::string_view((const char*) &module->name->value) : "<unknown>";
    Parser p(source, printErrors, str_name, this->config.errorFn);
    Compiler comp(*this, p);
    ObjFn* fn = comp.compile(module, source, isExpression, printErrors);
    if (fn == NULL) return NULL;
    // Functions are always wrapped in closures.
    this->pushRoot((Obj*)fn);
    ObjClosure* closure = ObjClosure::create(this, fn);
    this->popRoot();  // fn.
    return closure;
}

CRD_CODE void Interpreter::bindMethod(int methodType, int symbol, ObjModule* module, ObjClass* classObj, Value methodValue) {
    ObjString* className = classObj->name;
    if (methodType == (u8)Opcode::METHOD_STATIC) classObj = classObj->obj.classObj;
    Method method;
    if (IS_STRING(methodValue)) {
        method.type = MethodType::METHOD_FOREIGN;
        method.as.foreign = nullptr;
        ObjForeignClass* cls = module->getForeignClass(this, className);
        if (cls != nullptr) {
            method.as.foreign = cls->getMethod(methodType == (u8)Opcode::METHOD_STATIC, symbol);
        }
        if (method.type != MethodType::METHOD_FOREIGN || method.as.foreign == nullptr) {
            this->fiber->error = ObjString::format(this,
                                                "Could not find foreign method '@' for class $ in module '$'.",
                                                methodValue, classObj->name->value, module->name->value);
            return;
        }
    } else {
        method.as.closure = AS_CLOSURE(methodValue);
        method.type = MethodType::METHOD_BLOCK;
        // Patch up the bytecode now that we know the superclass.
        Compiler::bindMethodCode(classObj, method.as.closure->fn);
        
    }
    classObj->bindMethod(this, symbol, method);
}

CRD_CODE void Interpreter::bindForeignClass(ObjClass* classObj, ObjModule* module) {
    // Retrieve the clsmethods alloc and finalize from the 
    //  foreign grouping and bind them to the cls 
    ObjForeignClass* cls = module->getForeignClass(this, classObj->name);
    if (cls == nullptr) return;
    Method method;
    method.type = MethodType::METHOD_FOREIGN;
    // Add the symbol even if there is no allocator so we can ensure that the
    // symbol itself is always in the symbol table.
    int symbol = this->methodNames.ensure(this, "<allocate>", 10);
    if (cls->classMethod.allocate != nullptr) {
        method.as.foreign = cls->classMethod.allocate;
        classObj->bindMethod(this, symbol, method);
    } 
    // Add the symbol even if there is no finalizer so we can ensure that the
    // symbol itself is always in the symbol table.
    symbol = this->methodNames.ensure(this, "<finalize>", 10);
    if (cls->classMethod.finalize != nullptr) {
        method.as.foreign = (ForeignMethodFn) cls->classMethod.finalize;
        classObj->bindMethod(this, symbol, method);
    }
}

CRD_CODE void Interpreter::createClass(int numFields, ObjModule* module) {
    // Pull the name and superclass off the stack.
    Value name = this->fiber->stackTop[-2];
    Value superclass = this->fiber->stackTop[-1];
    // We have two values on the stack and we are going to leave one, so discard
    // the other slot.
    this->fiber->stackTop--;
    this->fiber->error = this->validateSuperclass(name, superclass, numFields);
    if (this->fiber->hasError()) return;
    ObjClass* classObj = ObjClass::create(this, AS_CLASS(superclass), numFields,
                                        AS_STRING(name));
    this->fiber->stackTop[-1] = OBJ_VAL(classObj);
    if (numFields == -1) this->bindForeignClass(classObj, module);
}

CRD_CODE void Interpreter::createForeign(Value* stack) {
    ObjClass* classObj = AS_CLASS(stack[0]);
    ASSERT(classObj->numFields == -1, "Class must be a foreign class.");
    int symbol = this->methodNames.find("<allocate>", 10);
    ASSERT(symbol != -1, "Should have defined <allocate> symbol.");
    ASSERT(classObj->methods.count > symbol, "Class should have allocator.");
    Method* method = &classObj->methods.data[symbol];
    ASSERT(method->type == MethodType::METHOD_FOREIGN, "Allocator should be foreign.");
    // Wrap arguments into a foreign-friendly buffer
    int numArgs = fiber->stackTop - stack;
    Arguments args = {stack, numArgs};
    MethodHandler handle = {this, &args};
    method->as.foreign(&handle);
}

CRD_CODE Value Interpreter::resolveModule(Value name) {
    ObjFiber* fiber = this->fiber;
    ObjFn* fn = fiber->frames[fiber->numFrames - 1].closure->fn;
    ObjString* importer = fn->module->name;
    std::string resolved = this->config.moduleLoader->resolveModule(importer->value,
                                                    AS_CSTRING(name));
    // if (resolved == nullptr) {
    //     this->fiber->error = ObjString::format(this,
    //                                         "Could not resolve module '@' imported from '@'.",
    //                                         name, OBJ_VAL(importer));
    //     return NULL_VAL;
    // }
    // If they resolved to the exact same string, we don't need to copy it.
    if (resolved == AS_CSTRING(name)) return name;
    // Copy the string into a String object.
    name = ObjString::create(this, resolved.c_str());
    // this->deallocate<char>((char*)resolved);
    return name;
}

CRD_CODE Value Interpreter::importModule(Value name) {
    name = this->resolveModule(name);
    // If the module is already loaded, we don't need to do anything.
    Value existing = this->modules->get(name);
    if (!IS_UNDEFINED(existing)) return existing;
    this->pushRoot(AS_OBJ(name));
    bool error = false;
    std::string source = this->config.moduleLoader->loadModule(AS_CSTRING(name), error);
    // const char* source = this->config.moduleLoader->source;
    if (error) {
        this->fiber->error = ObjString::format(this, "Could not load module '@'.", name);
        this->popRoot();  // name.
        return NULL_VAL;
    }
    ObjClosure* moduleClosure = this->compileInModule(name, source.c_str(), false, true);
    // this->config.moduleLoader->onComplete(AS_CSTRING(name));
    if (moduleClosure == nullptr) {
        this->fiber->error = ObjString::format(this,
                                            "Could not compile module '@'.", name);
        this->popRoot();  // name.
        return NULL_VAL;
    }
    this->popRoot();  // name.
    // Return the closure that executes the module.
    return OBJ_VAL(moduleClosure);
}

// The main bytecode interpreter loop. This is where the magic happens. It is
// also, as you can imagine, highly performance critical.
CRD_CODE LangResult Interpreter::runInterpreter(ObjFiber* fiber) {
    // Remember the current fiber so we can find it if a GC happens.
    this->fiber = fiber;
    fiber->state = FiberState::FIBER_ROOT;
    // Hoist these into local variables. They are accessed frequently in the loop
    // but assigned less frequently. Keeping them in locals and updating them when
    // a call frame has been pushed or popped gives a large speed boost.
    Arguments args = {nullptr, 0};
    MethodHandler handle = {this, &args};
    CallFrame* frame;
    Value* stackStart;
    u8* ip;
    ObjFn* fn;
    // These macros are designed to only be invoked within this function.
    #define PUSH(value) (*fiber->stackTop++ = value)
    #define POP() (*(--fiber->stackTop))
    #define DROP() (fiber->stackTop--)
    #define PEEK() (*(fiber->stackTop - 1))
    #define PEEK2() (*(fiber->stackTop - 2))
    #define READ_BYTE() (*ip++)
    #define READ_SHORT() (ip += 2, (u16)((ip[-2] << 8) | ip[-1]))
    // Use this before a CallFrame is pushed to store the local variables back
    // into the current one.
    #define STORE_FRAME() frame->ip = ip
    // Use this after a CallFrame has been pushed or popped to refresh the local
    // variables.
    #define LOAD_FRAME()                                  \
        do {                                              \
            frame = &fiber->frames[fiber->numFrames - 1]; \
            stackStart = frame->stackStart;               \
            ip = frame->ip;                               \
            fn = frame->closure->fn;                      \
        } while (false)
    // Terminates the current fiber with error string [error]. If another calling
    // fiber is willing to catch the error, transfers control to it, otherwise
    // exits the interpreter.
    #define RUNTIME_ERROR()                                          \
        do {                                                         \
            STORE_FRAME();                                           \
            this->runtimeError();                                        \
            if (this->fiber == NULL) return LangResult::RUNTIME_ERROR; \
            fiber = this->fiber;                                       \
            LOAD_FRAME();                                            \
            DISPATCH();                                              \
        } while (false)
    #if DEBUG_TRACE_INSTRUCTIONS
        // Prints the stack and instruction before each instruction is executed.
        #define DEBUG_TRACE_INSTRUCTIONS_CODE()                            \
            do {                                                           \
                Debug::dumpStack(fiber);                                   \
                Debug::dumpInstruction(this, fn, (int)(ip - fn->code.data)); \
            } while (false)
    #else
        #define DEBUG_TRACE_INSTRUCTIONS_CODE() \
            do {                                \
            } while (false)
    #endif
    #if COMPUTED_GOTO
        static void* dispatchTable[] = {
            &&GOTO_CONSTANT,
            &&GOTO_NIL,
            &&GOTO_FALSE,
            &&GOTO_TRUE,
            &&GOTO_LOAD_LOCAL_0,
            &&GOTO_LOAD_LOCAL_1,
            &&GOTO_LOAD_LOCAL_2,
            &&GOTO_LOAD_LOCAL_3,
            &&GOTO_LOAD_LOCAL_4,
            &&GOTO_LOAD_LOCAL_5,
            &&GOTO_LOAD_LOCAL_6,
            &&GOTO_LOAD_LOCAL_7,
            &&GOTO_LOAD_LOCAL_8,
            &&GOTO_LOAD_LOCAL,
            &&GOTO_STORE_LOCAL,
            &&GOTO_LOAD_UPVALUE,
            &&GOTO_STORE_UPVALUE,
            &&GOTO_LOAD_MODULE_VAR,
            &&GOTO_STORE_MODULE_VAR,
            &&GOTO_LOAD_FIELD_THIS,
            &&GOTO_STORE_FIELD_THIS,
            &&GOTO_LOAD_FIELD,
            &&GOTO_STORE_FIELD,
            &&GOTO_POP,
            &&GOTO_CALL_0,
            &&GOTO_CALL_1,
            &&GOTO_CALL_2,
            &&GOTO_CALL_3,
            &&GOTO_CALL_4,
            &&GOTO_CALL_5,
            &&GOTO_CALL_6,
            &&GOTO_CALL_7,
            &&GOTO_CALL_8,
            &&GOTO_CALL_9,
            &&GOTO_CALL_10,
            &&GOTO_CALL_11,
            &&GOTO_CALL_12,
            &&GOTO_CALL_13,
            &&GOTO_CALL_14,
            &&GOTO_CALL_15,
            &&GOTO_CALL_16,
            &&GOTO_SUPER_0,
            &&GOTO_SUPER_1,
            &&GOTO_SUPER_2,
            &&GOTO_SUPER_3,
            &&GOTO_SUPER_4,
            &&GOTO_SUPER_5,
            &&GOTO_SUPER_6,
            &&GOTO_SUPER_7,
            &&GOTO_SUPER_8,
            &&GOTO_SUPER_9,
            &&GOTO_SUPER_10,
            &&GOTO_SUPER_11,
            &&GOTO_SUPER_12,
            &&GOTO_SUPER_13,
            &&GOTO_SUPER_14,
            &&GOTO_SUPER_15,
            &&GOTO_SUPER_16,
            &&GOTO_JUMP,
            &&GOTO_LOOP,
            &&GOTO_JUMP_IF,
            &&GOTO_AND,
            &&GOTO_OR,
            &&GOTO_CLOSE_UPVALUE,
            &&GOTO_RETURN,
            &&GOTO_CLOSURE,
            &&GOTO_CONSTRUCT,
            &&GOTO_FOREIGN_CONSTRUCT,
            &&GOTO_CLASS,
            &&GOTO_END_CLASS,
            &&GOTO_FOREIGN_CLASS,
            &&GOTO_METHOD_INSTANCE,
            &&GOTO_METHOD_STATIC,
            &&GOTO_END_MODULE,
            &&GOTO_IMPORT_MODULE,
            &&GOTO_IMPORT_VARIABLE,
            &&GOTO_END
        };
        #define INTERPRET_LOOP DISPATCH();
        #define CASE_CODE(name) GOTO_##name
        #define DISPATCH()                                            \
            do {                                                      \
                DEBUG_TRACE_INSTRUCTIONS_CODE();                      \
                goto* dispatchTable[(u8)(instruction = (Opcode)READ_BYTE())]; \
            } while (false)
    #else
        #define INTERPRET_LOOP               \
            loop:                            \
            DEBUG_TRACE_INSTRUCTIONS_CODE(); \
            switch (instruction = (Code)READ_BYTE())

        #define CASE_CODE(name) case Opcode::##name
        #define DISPATCH() goto loop
    #endif
    LOAD_FRAME();
    Opcode instruction;
    INTERPRET_LOOP {
        CASE_CODE(LOAD_LOCAL_0) : 
        CASE_CODE(LOAD_LOCAL_1) : 
        CASE_CODE(LOAD_LOCAL_2) : 
        CASE_CODE(LOAD_LOCAL_3) : 
        CASE_CODE(LOAD_LOCAL_4) : 
        CASE_CODE(LOAD_LOCAL_5) :
        CASE_CODE(LOAD_LOCAL_6) : 
        CASE_CODE(LOAD_LOCAL_7) : 
        CASE_CODE(LOAD_LOCAL_8) : 
            PUSH(stackStart[(u8)instruction - (u8)Opcode::LOAD_LOCAL_0]);
            DISPATCH();
        CASE_CODE(LOAD_LOCAL) : 
            PUSH(stackStart[READ_BYTE()]);
            DISPATCH();
        CASE_CODE(LOAD_FIELD_THIS) : {
            u8 field = READ_BYTE();
            Value receiver = stackStart[0];
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = AS_INSTANCE(receiver);
            ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            PUSH(instance->fields[field]);
            DISPATCH();
        }
        CASE_CODE(POP) :  DROP(); DISPATCH();
        CASE_CODE(NIL) : PUSH(NULL_VAL); DISPATCH();
        CASE_CODE(FALSE) : PUSH(FALSE_VAL); DISPATCH();
        CASE_CODE(TRUE) : PUSH(TRUE_VAL); DISPATCH();
        CASE_CODE(STORE_LOCAL) : 
            stackStart[READ_BYTE()] = PEEK();
            DISPATCH();
        CASE_CODE(CONSTANT) : 
            PUSH(fn->constants.data[READ_SHORT()]);
            DISPATCH();
        {
            // The opcodes for doing method and superclass calls share a lot of code.
            // However, doing an if() test in the middle of the instruction sequence
            // to handle the bit that is special to super calls makes the non-super
            // call path noticeably slower.
            // Instead, we do this old school using an explicit goto to share code for
            // everything at the tail end of the call-handling code that is the same
            // between normal and superclass calls.
            int numArgs;
            int symbol;
            Value* args;
            ObjClass* classObj;
            Method* method;
            CASE_CODE(CALL_0) : 
            CASE_CODE(CALL_1) : 
            CASE_CODE(CALL_2) : 
            CASE_CODE(CALL_3) : 
            CASE_CODE(CALL_4) : 
            CASE_CODE(CALL_5) : 
            CASE_CODE(CALL_6) : 
            CASE_CODE(CALL_7) : 
            CASE_CODE(CALL_8) : 
            CASE_CODE(CALL_9) : 
            CASE_CODE(CALL_10) : 
            CASE_CODE(CALL_11) : 
            CASE_CODE(CALL_12) : 
            CASE_CODE(CALL_13) : 
            CASE_CODE(CALL_14) : 
            CASE_CODE(CALL_15) : 
            CASE_CODE(CALL_16) :  // Add one for the implicit receiver argument.
                numArgs = (u8)instruction - (u8)Opcode::CALL_0 + 1;
                symbol = READ_SHORT();
                // The receiver is the first argument.
                args = fiber->stackTop - numArgs;
                classObj = this->getClass(args[0]);
                goto completeCall;
            CASE_CODE(SUPER_0) : 
            CASE_CODE(SUPER_1) : 
            CASE_CODE(SUPER_2) : 
            CASE_CODE(SUPER_3) : 
            CASE_CODE(SUPER_4) : 
            CASE_CODE(SUPER_5) : 
            CASE_CODE(SUPER_6) : 
            CASE_CODE(SUPER_7) : 
            CASE_CODE(SUPER_8) : 
            CASE_CODE(SUPER_9) : 
            CASE_CODE(SUPER_10) : 
            CASE_CODE(SUPER_11) : 
            CASE_CODE(SUPER_12) : 
            CASE_CODE(SUPER_13) : 
            CASE_CODE(SUPER_14) : 
            CASE_CODE(SUPER_15) : 
            CASE_CODE(SUPER_16) :  // Add one for the implicit receiver argument.
                numArgs = (u8) instruction - (u8)Opcode::SUPER_0 + 1;
                symbol = READ_SHORT();
                // The receiver is the first argument.
                args = fiber->stackTop - numArgs;
                // The superclass is stored in a constant.
                classObj = AS_CLASS(fn->constants.data[READ_SHORT()]);
                goto completeCall;
            completeCall:
                // If the class's method table doesn't include the symbol, bail.
                if (symbol >= classObj->methods.count ||
                    (method = &classObj->methods.data[symbol])->type == MethodType::METHOD_NONE) {
                    this->fiber->error = ObjString::format(this, "@ does not implement '$'.",
                                            OBJ_VAL(classObj->name), this->methodNames.data[symbol]->value);
                    RUNTIME_ERROR();
                }
                switch (method->type) {
                    case MethodType::METHOD_PRIMITIVE: {
                        PrimitiveInterface res(this);
                        res.writeFn = this->config.writeFn;
                        args[0] = method->as.primitive(&res, args);
                        if (res.status) {
                            // The result is now in the first arg slot. Discard the other
                            // stack slots.
                            fiber->stackTop -= numArgs - 1;
                        } else {
                            // An error, fiber switch, or call frame change occurred.
                            STORE_FRAME();
                            // If we don't have a fiber to switch to, stop interpreting.
                            fiber = this->fiber;
                            if (fiber == NULL) return LangResult::SUCCESS;
                            if (fiber->hasError()) RUNTIME_ERROR();
                            LOAD_FRAME();
                        }
                        break;
                    }
                    case MethodType::METHOD_FUNCTION_CALL: {
                        ASSERT(IS_CLOSURE(args[0]), "Receiver must be a closure.");
                        // We only care about missing arguments, not extras. The "- 1" is because
                        // numArgs includes the receiver, the function itself, which we don't want to
                        // count.
                        if (numArgs - 1 < AS_CLOSURE(args[0])->fn->arity) {
                            this->fiber->error = CONST_STRING(this, "Function expects more arguments.");
                            RUNTIME_ERROR();
                            break;
                        }
                        STORE_FRAME();
                        PrimitiveInterface res(this);
                        res.writeFn = this->config.writeFn;
                        method->as.primitive(&res, args);
                        LOAD_FRAME();
                        break;
                    }
                    case MethodType::METHOD_FOREIGN: {
                        handle.args->args = fiber->stackTop - numArgs;
                        method->as.foreign(&handle);
                        // Discard the stack slots for the arguments and temporaries but leave one
                        // for the result.
                        fiber->stackTop = fiber->stackTop - numArgs + 1;
                        if (fiber->hasError()) RUNTIME_ERROR();
                        break;
                    }
                    case MethodType::METHOD_BLOCK:
                        STORE_FRAME();
                        this->callFunction(fiber, (ObjClosure*)method->as.closure, numArgs);
                        LOAD_FRAME();
                        break;
                    case MethodType::METHOD_NONE:
                        UNREACHABLE();
                        break;
            }
            DISPATCH();
        }
        CASE_CODE(LOAD_UPVALUE) : {
            ObjUpvalue** upvalues = frame->closure->upvalues;
            PUSH(*upvalues[READ_BYTE()]->value);
            DISPATCH();
        }
        CASE_CODE(STORE_UPVALUE) : {
            ObjUpvalue** upvalues = frame->closure->upvalues;
            *upvalues[READ_BYTE()]->value = PEEK();
            DISPATCH();
        }
        CASE_CODE(LOAD_MODULE_VAR) : 
            PUSH(fn->module->variables.data[READ_SHORT()]);
            DISPATCH();
        CASE_CODE(STORE_MODULE_VAR) : 
            fn->module->variables.data[READ_SHORT()] = PEEK();
            DISPATCH();
        CASE_CODE(STORE_FIELD_THIS) : {
            u8 field = READ_BYTE();
            Value receiver = stackStart[0];
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = AS_INSTANCE(receiver);
            ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            instance->fields[field] = PEEK();
            DISPATCH();
        }
        CASE_CODE(LOAD_FIELD) : {
            u8 field = READ_BYTE();
            Value receiver = POP();
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = AS_INSTANCE(receiver);
            ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            PUSH(instance->fields[field]);
            DISPATCH();
        }
        CASE_CODE(STORE_FIELD) : {
            u8 field = READ_BYTE();
            Value receiver = POP();
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = AS_INSTANCE(receiver);
            ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            instance->fields[field] = PEEK();
            DISPATCH();
        }
        CASE_CODE(JUMP) : {
            u16 offset = READ_SHORT();
            ip += offset;
            DISPATCH();
        }
        CASE_CODE(LOOP) : {
            // Jump back to the top of the loop.
            u16 offset = READ_SHORT();
            ip -= offset;
            DISPATCH();
        }
        CASE_CODE(JUMP_IF) : {
            u16 offset = READ_SHORT();
            Value condition = POP();
            if (this->isFalsyValue(condition)) ip += offset;
            DISPATCH();
        }
        CASE_CODE(AND) : {
            u16 offset = READ_SHORT();
            Value condition = PEEK();
            if (this->isFalsyValue(condition)) {
                // Short-circuit the right hand side.
                ip += offset;
            } else {
                // Discard the condition and evaluate the right hand side.
                DROP();
            }
            DISPATCH();
        }
        CASE_CODE(OR) : {
            u16 offset = READ_SHORT();
            Value condition = PEEK();
            if (this->isFalsyValue(condition)) {
                // Discard the condition and evaluate the right hand side.
                DROP();
            } else {
                // Short-circuit the right hand side.
                ip += offset;
            }
            DISPATCH();
        }
        CASE_CODE(CLOSE_UPVALUE) :  // Close the upvalue for the local if we have one.
            fiber->closeUpvalues(fiber->stackTop - 1);
            DROP();
            DISPATCH();
        CASE_CODE(RETURN) : {
            Value result = POP();
            fiber->numFrames--;
            // Close any upvalues still in scope.
            fiber->closeUpvalues(stackStart);
            // If the fiber is complete, end it.
            if (fiber->numFrames == 0) {
                // See if there's another fiber to return to. If not, we're done.
                if (fiber->caller == NULL) {
                    // Store the final result value at the beginning of the stack so the
                    // C API can get it.
                    fiber->stack[1] = result;
                    fiber->stackTop = fiber->stack + 1;
                    return LangResult::SUCCESS;
                }
                ObjFiber* resumingFiber = fiber->caller;
                fiber->caller = NULL;
                fiber = resumingFiber;
                this->fiber = resumingFiber;
                // Store the result in the resuming fiber.
                fiber->stackTop[-1] = result;
            } else {
                // Store the result of the block in the first slot, which is where the
                // caller expects it.
                stackStart[0] = result;
                // Discard the stack slots for the call frame (leaving one slot for the
                // result).
                fiber->stackTop = frame->stackStart + 1;
            }
            LOAD_FRAME();
            DISPATCH();
        }
        CASE_CODE(CONSTRUCT) : 
            ASSERT(IS_CLASS(stackStart[0]), "'this' should be a class.");
            stackStart[0] = OBJ_VAL(ObjInstance::create(this, AS_CLASS(stackStart[0])));
            DISPATCH();
        CASE_CODE(FOREIGN_CONSTRUCT) : 
            ASSERT(IS_CLASS(stackStart[0]), "'this' should be a class.");
            this->createForeign(stackStart);
            if (fiber->hasError()) RUNTIME_ERROR();
            DISPATCH();
        CASE_CODE(CLOSURE) : {
            // Create the closure and push it on the stack before creating upvalues
            // so that it doesn't get collected.
            ObjFn* function = AS_FN(fn->constants.data[READ_SHORT()]);
            ObjClosure* closure = ObjClosure::create(this, function);
            PUSH(OBJ_VAL(closure));
            // Capture upvalues, if any.
            for (int i = 0; i < function->numUpvalues; i++) {
                u8 isLocal = READ_BYTE();
                u8 index = READ_BYTE();
                if (isLocal) {
                    // Make an new upvalue to close over the parent's local variable.
                    closure->upvalues[i] = fiber->captureUpvalue(this,
                                                        frame->stackStart + index);
                } else {
                    // Use the same upvalue as the current call frame.
                    closure->upvalues[i] = frame->closure->upvalues[index];
                }
            }
            DISPATCH();
        }
        CASE_CODE(END_CLASS) : {
            // Pull the attributes and class off the stack
            Value attributes = this->fiber->stackTop[-2];
            Value classValue = this->fiber->stackTop[-1];
            // Remove the stack items
            this->fiber->stackTop -= 2;
            ObjClass* classObj = AS_CLASS(classValue);
            classObj->attributes = attributes;
            if (fiber->hasError()) RUNTIME_ERROR();
            DISPATCH();
        }
        CASE_CODE(CLASS) : {
            this->createClass(READ_BYTE(), NULL);
            if (fiber->hasError()) RUNTIME_ERROR();
            DISPATCH();
        }
        CASE_CODE(FOREIGN_CLASS) : {
            this->createClass(-1, fn->module);
            if (fiber->hasError()) RUNTIME_ERROR();
            DISPATCH();
        }
        CASE_CODE(METHOD_INSTANCE) : 
        CASE_CODE(METHOD_STATIC) : {
            u16 symbol = READ_SHORT();
            ObjClass* classObj = AS_CLASS(PEEK());
            Value method = PEEK2();
            this->bindMethod((u8)instruction, symbol, fn->module, classObj, method);
            if (fiber->hasError()) RUNTIME_ERROR();
            DROP();
            DROP();
            DISPATCH();
        }
        CASE_CODE(END_MODULE) : {
            this->lastModule = fn->module;
            PUSH(NULL_VAL);
            DISPATCH();
        }
        CASE_CODE(IMPORT_MODULE) : {
            // Make a slot on the stack for the module's fiber to place the return
            // value. It will be popped after this fiber is resumed. Store the
            // imported module's closure in the slot in case a GC happens when
            // invoking the closure.
            PUSH(this->importModule(fn->constants.data[READ_SHORT()]));
            if (fiber->hasError()) RUNTIME_ERROR();
            // If we get a closure, call it to execute the module body.
            if (IS_CLOSURE(PEEK())) {
                STORE_FRAME();
                ObjClosure* closure = AS_CLOSURE(PEEK());
                this->callFunction(fiber, closure, 1);
                LOAD_FRAME();
            } else {
                // The module has already been loaded. Remember it so we can import
                // variables from it if needed.
                this->lastModule = AS_MODULE(PEEK());
            }
            DISPATCH();
        }
        CASE_CODE(IMPORT_VARIABLE) : {
            Value variable = fn->constants.data[READ_SHORT()];
            ASSERT(this->lastModule != NULL, "Should have already imported module.");
            ObjString* variableStr = AS_STRING(variable);
            u32 variableEntry = this->lastModule->variableNames.find(variableStr->value, variableStr->length);
            // It's a runtime error if the imported variable does not exist.
            if (variableEntry != u32_max) {
                PUSH(this->lastModule->variables.data[variableEntry]);
            } else {
                this->fiber->error = ObjString::format(this,
                                            "Could not find a variable named '@' in module '@'.",
                                            variable, OBJ_VAL(this->lastModule->name));
                RUNTIME_ERROR();
                PUSH(NULL_VAL);
            }
            DISPATCH();
        }
        CASE_CODE(END) : 
            // A Opcode::END should always be preceded by a Opcode::RETURN. If we get here,
            // the compiler generated wrong code.
            UNREACHABLE();
    }
    // We should only exit this function from an explicit return from Opcode::RETURN
    // or a runtime error.
    UNREACHABLE();
    return LangResult::RUNTIME_ERROR;
    #undef READ_BYTE
    #undef READ_SHORT
}
}  // namespace Cardinal