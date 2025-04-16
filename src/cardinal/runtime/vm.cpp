#include <new>

#include "vm.h"

#include "cardinal.h"
#include "common.h"
#include "opcodes.h"

#include "core/core.h"
#include "compiler/compiler.h"

#include "default.h"

#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC || DEBUG_RUNTIME_ERROR_STACK_TRACE
    #include <iostream>
    #include "utils/debug.h"
#endif

namespace Cardinal {

/**********************************************************
 * VIRTUALMACHINE
 **********************************************************
*/

CRD_CODE VirtualMachine::VirtualMachine(): VirtualMachine(Configuration()) {}

CRD_CODE VirtualMachine::VirtualMachine(Configuration config) {
    config.reallocateFn = config.reallocateFn ? config.reallocateFn : defaultReallocate;
    this->env = new (config.reallocateFn(nullptr, sizeof(*this->env), config.userData)) Environment(config);
}

CRD_CODE VirtualMachine::~VirtualMachine() {
    ReallocateFn reallocate = this->env->getReallocateFn();
    this->env->~Environment();
    reallocate(this->env, 0, this->env->getUserData());
}

CRD_CODE LangResult VirtualMachine::interpret(const char* module, const char* source) {
    return env->runSource(module, source);
}

CRD_CODE void VirtualMachine::collectGarbage() {
    this->env->collectGarbage();
}

CRD_CODE int VirtualMachine::getVersion() {
    return VirtualMachine::VERSION;
}

CRD_CODE ForeignInterface VirtualMachine::getForeignInterface() {
    return {this->env};
}

/**********************************************************
 * INTERPRETER
 **********************************************************
*/

// CRD_CODE void* Interpreter::reallocate(void* memory, size_t oldSize, size_t newSize) {
//     // If new bytes are being allocated, add them to the total count. If objects
//     // are being completely deallocated, we don't track that (since we don't
//     // track the original size). Instead, that will be handled while marking
//     // during the next GC.
//     this->gc.addBytes(newSize - oldSize);
// #if DEBUG_GC_STRESS
//     // Since collecting calls this function to free things, make sure we don't
//     // recurse.
//     if (newSize > 0) this->gc.collectGarbage(this);
// #else
//     if (newSize > 0) this->gc.checkCollect(this);
// #endif
// #if DEBUG_TRACE_MEMORY
//     void* ptr = this->config.reallocateFn(memory, newSize, this->config.userData);
//     std::cout << "reallocate " << memory << " -> " << ptr << " (" << oldSize << " -> " << newSize << ")" << std::endl;
//     return ptr;
// #else
//     return this->config.reallocateFn(memory, newSize, this->config.userData);
// #endif
// }

CRD_CODE std::string Interpreter::validateSuperclass(Value name, Value superclassValue, int numFields) {
    // Make sure the superclass is a class.
    if (!superclassValue.is<ObjType::CLASS>()) {
        return std::format("Class '{}' cannot inherit from a non-class object.", name.as<ObjString>()->value());
    }
    // Make sure it doesn't inherit from a sealed built-in type. Primitive methods
    // on these classes assume the instance is one of the other Obj___ types and
    // will fail horribly if it's actually an ObjInstance.
    ObjClass* superclass = superclassValue.as<ObjClass>();
    if (this->m_env->isBuiltin(superclass)) {
        return std::format("Class '{}' cannot inherit from built-in class '{}'.", name.as<ObjString>()->value(), superclass->getName());
    }
    if (superclass->getNumFields() == -1) {
        return std::format("Class '{}' cannot inherit from foreign class '{}'.", name.as<ObjString>()->value(), superclass->getName());
    }
    if (numFields == -1 && superclass->getNumFields() > 0) {
        return std::format("Foreign class '{}' may not inherit from a class with fields.", name.as<ObjString>()->value());
    }
    if (superclass->getNumFields() + numFields > ObjClass::MAX_FIELDS) {
        return std::format("Class '{}' may not have more than 255 fields, including inherited ones.", name.as<ObjString>()->value());
    }
    return "";
}

CRD_CODE void Interpreter::runtimeError() {
    ASSERT(this->m_fiber->hasError(), "Should only call this after an error.");
    ObjFiber* current = this->m_fiber;
    std::string error = current->getError();
    while (current != nullptr) {
        // Every fiber along the call chain gets aborted with the same error.
        current->setError(error);
        // If the caller ran this fiber using "try", give it the error and stop.
        if (current->getState() == FiberState::TRY) {
            // Make the caller's try method return the error message.
            current->getCaller()->returnValue(Value(this->m_env->create<ObjString>(MemoryTag::OBJ_STRING, *this->m_env, this->m_fiber->getError())));
            this->m_fiber = current->getCaller();
            return;
        }
        // Otherwise, unhook the caller since we will never resume and return to it.
        ObjFiber* caller = current->getCaller();
        current->resetCaller();
        current = caller;
    }
    // If we got here, nothing caught the error, so show the stack trace.
    #if DEBUG_RUNTIME_ERROR_STACK_TRACE
        Debug::debugPrintStackTrace(this->m_fiber, this->m_env->getErrorFn());
    #endif
    this->m_fiber = nullptr;
}

CRD_CODE void Interpreter::bindMethod(int methodType, int symbol, ObjModule* module, ObjClass* classObj, Value methodValue) {
    std::string name(classObj->getName());
    if (methodType == (u8)Opcode::METHOD_STATIC) classObj = classObj->classObj;
    Method method;
    if (methodValue.is<ObjType::STRING>()) {
        method.type = MethodType::FOREIGN;
        method.as.foreign = nullptr;
        ForeignClassData* cls = module->getForeignClass(*this->m_env, name);
        if (cls != nullptr) {
            method.as.foreign = cls->getMethod(methodType == (u8)Opcode::METHOD_STATIC, symbol);
        }
        if (method.type != MethodType::FOREIGN || method.as.foreign == nullptr) {
            this->m_fiber->setError("Could not find foreign method '" + methodValue.as<ObjString>()->value() + "' for class "+classObj->getName()+" in module '"+module->getName()+"'.");
            return;
        }
    } else {
        method.as.closure = methodValue.as<ObjClosure>();
        method.type = MethodType::BLOCK;
        // Patch up the bytecode now that we know the superclass.
        method.as.closure->getFunction()->bindMethodCode(classObj);
        
    }
    classObj->bindMethod(*this->m_env, symbol, method);
}

CRD_CODE void Interpreter::createClass(int numFields, ObjModule* module) {
    // Pull the name and superclass off the stack.
    Value name = this->m_fiber->peekValue(2);
    Value superclass = this->m_fiber->peekValue(1);
    // We have two values on the stack and we are going to leave one, so discard
    // the other slot.
    this->m_fiber->dropStack();
    this->m_fiber->setError(this->validateSuperclass(name, superclass, numFields));
    if (this->m_fiber->hasError()) return;
    std::string nameStr = name.as<ObjString>()->value();
    ObjClass* classObj = ObjClass::create(*this->m_env, superclass.as<ObjClass>(), numFields, nameStr);
    this->m_fiber->returnValue(Value(classObj));
    if (numFields == -1) {
        ForeignClassData* cls = module->getForeignClass(*this->m_env, classObj->getName());
        if (cls == nullptr) return;
        cls->bindForeignClass(*this->m_env, classObj);
    }
}

CRD_CODE void Interpreter::createForeign(Value* stack) {
    ObjClass* classObj = stack[0].as<ObjClass>();
    ASSERT(classObj->getNumFields() == -1, "Class must be a foreign class.");
    int symbol = this->m_env->findMethodName("<allocate>");
    ASSERT(symbol != -1, "Should have defined <allocate> symbol.");
    ASSERT(classObj->getMethodCount() > symbol, "Class should have allocator.");
    Method* method = &classObj->getMethod(symbol);
    ASSERT(method->type == MethodType::FOREIGN, "Allocator should be foreign.");
    // Wrap arguments into a foreign-friendly buffer
    int numArgs = m_fiber->getStackTop() - stack;
    Arguments args = {stack, numArgs};
    MethodHandler handle = {this->m_env, &args};
    method->as.foreign(&handle);
}

CRD_CODE Value Interpreter::resolveModule(Value name) {
    ObjFiber* fiber = this->m_fiber;
    ObjFn* fn = fiber->getTopFrame().closure->getFunction();
    std::string& importer = fn->getModuleName();
    std::string resolved = this->m_env->resolveModule(importer.c_str(), name.as<ObjString>()->value().c_str());
    // If they resolved to the exact same string, we don't need to copy it.
    if (resolved == name.as<ObjString>()->value()) return name;
    // Copy the string into a String object.
    return Value(this->m_env->create<ObjString>(MemoryTag::OBJ_STRING, *this->m_env, resolved));
}

CRD_CODE Value Interpreter::importModule(Value name) {
    name = this->resolveModule(name);
    // If the module is already loaded, we don't need to do anything.
    ObjModule* existingMod = this->m_env->getModule(name);
    if (existingMod != nullptr) return Value(existingMod);
    this->m_env->pushRoot(name.asObj());
    bool error = false;
    std::string source = this->m_env->loadModule(name.as<ObjString>()->value().c_str(), error);
    if (error) {
        this->m_fiber->setError(std::format("Could not load module '{}'.", name.as<ObjString>()->value()));
        this->m_env->popRoot();  // name.
        return Value::Nil();
    }
    ObjClosure* moduleClosure = this->m_env->compileInModule(name, source.c_str(), false, true);
    if (moduleClosure == nullptr) {
        this->m_fiber->setError(std::format("Could not compile module '{}'.", name.as<ObjString>()->value()));
        this->m_env->popRoot();  // name.
        return Value::Nil();
    }
    this->m_env->popRoot();  // name.
    // Return the closure that executes the module.
    return Value(moduleClosure);
}

// The main bytecode interpreter loop. This is where the magic happens. It is
// also, as you can imagine, highly performance critical.
CRD_CODE LangResult Interpreter::runInterpreter(ObjFiber* fiber) {
    // Remember the current fiber so we can find it if a GC happens.
    this->m_fiber = fiber;
    fiber->setState(FiberState::ROOT);
    // Hoist these into local variables. They are accessed frequently in the loop
    // but assigned less frequently. Keeping them in locals and updating them when
    // a call frame has been pushed or popped gives a large speed boost.
    Arguments args = {nullptr, 0};
    MethodHandler handle = {this->m_env, &args};
    CallFrame* frame;
    Value* stackStart;
    u8* ip;
    ObjFn* fn;
    Opcode instruction;

    #if DEBUG_TRACE_INSTRUCTIONS
        // Prints the stack and instruction before each instruction is executed.
        auto debugTraceInstructions = [&fiber, this, &ip, &fn]() {
            Debug::dumpStack(fiber);
            Debug::dumpInstruction(this->env, fn, (int)(ip - fn->getCode().data()));
        };
        #define DEBUG_TRACE_INSTRUCTIONS_CODE() debugTraceInstructions();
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
        #define DISPATCH() {\
            DEBUG_TRACE_INSTRUCTIONS_CODE();\
            goto* dispatchTable[static_cast<u8>(instruction = (Opcode)readByte())];\
            }
    #else
        #define INTERPRET_LOOP               \
            loop:                            \
            DEBUG_TRACE_INSTRUCTIONS_CODE(); \
            switch (instruction = (Opcode)readByte())
        #define CASE_CODE(name) case Opcode::name
        #define DISPATCH() goto loop
    #endif

    auto readByte = [&ip]() -> u8 { return *ip++; };
    auto readShort = [&ip]() -> u16 {
        ip += 2;
        return (u16)((ip[-2] << 8) | ip[-1]);
    };

    auto storeFrame = [&frame, &ip]() {
        frame->ip = ip;
    };

    auto loadFrame = [&frame, &fiber, &stackStart, &ip, &fn]() {
        frame = &fiber->getTopFrame();
        stackStart = frame->stackStart;
        ip = frame->ip;
        fn = frame->closure->getFunction();
    };

    auto runtimeError = [&]() {
        storeFrame();
        this->runtimeError();
        if (this->m_fiber == nullptr) return false;
        fiber = this->m_fiber;
        loadFrame();
        return true;
    };      

    loadFrame();
    INTERPRET_LOOP {
        CASE_CODE(CONSTANT) : 
            fiber->pushStack(fn->getConstant(readShort()));
            DISPATCH();
        CASE_CODE(NIL) : fiber->pushStack(Value::Nil()); DISPATCH();
        CASE_CODE(FALSE) : fiber->pushStack(Value::False()); DISPATCH();
        CASE_CODE(TRUE) : fiber->pushStack(Value::True()); DISPATCH();
        CASE_CODE(LOAD_LOCAL_0): 
        CASE_CODE(LOAD_LOCAL_1) : 
        CASE_CODE(LOAD_LOCAL_2) : 
        CASE_CODE(LOAD_LOCAL_3) : 
        CASE_CODE(LOAD_LOCAL_4) : 
        CASE_CODE(LOAD_LOCAL_5) :
        CASE_CODE(LOAD_LOCAL_6) : 
        CASE_CODE(LOAD_LOCAL_7) : 
        CASE_CODE(LOAD_LOCAL_8) : 
            fiber->pushStack(stackStart[(u8)instruction - (u8)Opcode::LOAD_LOCAL_0]);
            DISPATCH();
        CASE_CODE(LOAD_LOCAL) : 
            fiber->pushStack(stackStart[readByte()]);
            DISPATCH();
        CASE_CODE(STORE_LOCAL) : 
            stackStart[readByte()] = fiber->peekValue(1);
            DISPATCH();
        
        CASE_CODE(LOAD_UPVALUE) : {
            fiber->pushStack(*frame->closure->getUpvalue(readByte())->value());
            DISPATCH();
        }
        CASE_CODE(STORE_UPVALUE) : {
            *frame->closure->getUpvalue(readByte())->value() = fiber->peekValue(1);
            DISPATCH();
        }
        CASE_CODE(LOAD_MODULE_VAR) : 
            fiber->pushStack(fn->getModule()->getVariable(readShort()));
            DISPATCH();
        CASE_CODE(STORE_MODULE_VAR) : 
            fn->getModule()->getVariable(readShort()) = fiber->peekValue(1);
            DISPATCH();
        CASE_CODE(LOAD_FIELD_THIS) : {
            u8 field = readByte();
            Value receiver = stackStart[0];
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = receiver.as<ObjInstance>();
            ASSERT(field < instance->classObj->getNumFields(), "Out of bounds field.");
            fiber->pushStack((*instance)[field]);
            DISPATCH();
        }
        CASE_CODE(STORE_FIELD_THIS) : {
            u8 field = readByte();
            Value receiver = stackStart[0];
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = receiver.as<ObjInstance>();
            ASSERT(field < instance->classObj->getNumFields(), "Out of bounds field.");
            (*instance)[field] = fiber->peekValue(1);
            DISPATCH();
        }
        CASE_CODE(LOAD_FIELD) : {
            u8 field = readByte();
            Value receiver = fiber->popStack();
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = receiver.as<ObjInstance>();
            ASSERT(field < instance->classObj->getNumFields(), "Out of bounds field.");
            fiber->pushStack((*instance)[field]);
            DISPATCH();
        }
        CASE_CODE(STORE_FIELD) : {
            u8 field = readByte();
            Value receiver = fiber->popStack();
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = receiver.as<ObjInstance>();
            ASSERT(field < instance->classObj->getNumFields(), "Out of bounds field.");
            (*instance)[field] = fiber->peekValue(1);
            DISPATCH();
        }
        CASE_CODE(POP) :  fiber->dropStack(); DISPATCH();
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
                symbol = readShort();
                // The receiver is the first argument.
                args = fiber->getStackTop() - numArgs;
                classObj = this->m_env->getClass(args[0]);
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
                symbol = readShort();
                // The receiver is the first argument.
                args = fiber->getStackTop() - numArgs;
                // The superclass is stored in a constant.
                classObj = fn->getConstant(readShort()).as<ObjClass>();
                goto completeCall;
            completeCall:
                // If the class's method table doesn't include the symbol, bail.
                if (symbol >= classObj->getMethodCount() ||
                    (method = &classObj->getMethod(symbol))->type == MethodType::NONE) {
                    this->m_fiber->setError(std::format("{} does not implement '{}'.", classObj->getName(), this->m_env->getMethodName(symbol)));
                    if (!runtimeError()) return LangResult::RUNTIME_ERROR;
                    DISPATCH();
                }
                switch (method->type) {
                    case MethodType::PRIMITIVE: {
                        PrimitiveInterface res(this->m_env, this->m_fiber);
                        res.writeFn = this->m_env->getWriteFn();
                        args[0] = method->as.primitive(&res, args);
                        if (res.status) {
                            // The result is now in the first arg slot. Discard the other
                            // stack slots.
                            fiber->dropStack(numArgs - 1);
                        } else {
                            // An error, fiber switch, or call frame change occurred.
                            storeFrame();
                            // If we don't have a fiber to switch to, stop interpreting.
                            fiber = res.fiber;
                            this->m_fiber = fiber;
                            if (fiber == NULL) return LangResult::SUCCESS;
                            if (fiber->hasError()) {
                                if (!runtimeError()) return LangResult::RUNTIME_ERROR;
                                DISPATCH();
                            }
                            loadFrame();
                        }
                        break;
                    }
                    case MethodType::FUNCTION_CALL: {
                        ASSERT(args[0].is<ObjType::CLOSURE>(), "Receiver must be a closure.");
                        // We only care about missing arguments, not extras. The "- 1" is because
                        // numArgs includes the receiver, the function itself, which we don't want to
                        // count.
                        if (numArgs - 1 < args[0].as<ObjClosure>()->getArity()) {
                            this->m_fiber->setError("Function expects more arguments.");
                            if (!runtimeError()) return LangResult::RUNTIME_ERROR;
                            break;
                        }
                        storeFrame();
                        PrimitiveInterface res(this->m_env, this->m_fiber);
                        res.writeFn = this->m_env->getWriteFn();
                        method->as.primitive(&res, args);
                        loadFrame();
                        break;
                    }
                    case MethodType::FOREIGN: {
                        handle.args->args = fiber->getStackTop() - numArgs;
                        method->as.foreign(&handle);
                        // Discard the stack slots for the arguments and temporaries but leave one
                        // for the result.
                        fiber->dropStack(numArgs - 1);
                        if (fiber->hasError() && !runtimeError()) return LangResult::RUNTIME_ERROR;
                        break;
                    }
                    case MethodType::BLOCK:
                        storeFrame();
                        fiber->callFunction((ObjClosure*)method->as.closure, numArgs);
                        loadFrame();
                        break;
                    case MethodType::NONE:
                        UNREACHABLE();
                        break;
            }
            DISPATCH();
        }
        CASE_CODE(JUMP) : {
            u16 offset = readShort();
            ip += offset;
            DISPATCH();
        }
        CASE_CODE(LOOP) : {
            // Jump back to the top of the loop.
            u16 offset = readShort();
            ip -= offset;
            DISPATCH();
        }
        CASE_CODE(JUMP_IF) : {
            u16 offset = readShort();
            Value condition = fiber->popStack();
            if (condition.isFalsy()) ip += offset;
            DISPATCH();
        }
        CASE_CODE(AND) : {
            u16 offset = readShort();
            Value condition = fiber->peekValue(1);
            if (condition.isFalsy()) {
                // Short-circuit the right hand side.
                ip += offset;
            } else {
                // Discard the condition and evaluate the right hand side.
                fiber->dropStack();
            }
            DISPATCH();
        }
        CASE_CODE(OR) : {
            u16 offset = readShort();
            Value condition = fiber->peekValue(1);
            if (condition.isFalsy()) {
                // Discard the condition and evaluate the right hand side.
                fiber->dropStack();
            } else {
                // Short-circuit the right hand side.
                ip += offset;
            }
            DISPATCH();
        }
        CASE_CODE(CLOSE_UPVALUE) :  // Close the upvalue for the local if we have one.
            fiber->closeUpvalues(fiber->getStackTop() - 1);
            fiber->dropStack();
            DISPATCH();
        CASE_CODE(RETURN) : {
            Value result = fiber->popStack();
            // Close any upvalues still in scope.
            fiber->closeUpvalues(stackStart);
            // If the fiber is complete, end it.
            if (fiber->getFrameCount() == 1) {
                // See if there's another fiber to return to. If not, we're done.
                if (fiber->getCaller() == nullptr) {
                    // Store the final result value at the beginning of the stack so the
                    // C API can get it.
                    fiber->getStack()[1] = result;
                    fiber->setStackTop(fiber->getStack() + 1);
                    return LangResult::SUCCESS;
                }
                fiber->popFrame();
                ObjFiber* resumingFiber = fiber->getCaller();
                fiber->resetCaller();
                fiber = resumingFiber;
                this->m_fiber = resumingFiber;
                // Store the result in the resuming fiber.
                fiber->returnValue(result);
            } else {
                fiber->popFrame();
                // Store the result of the block in the first slot, which is where the
                // caller expects it.
                stackStart[0] = result;
                // Discard the stack slots for the call frame (leaving one slot for the
                // result).
                fiber->setStackTop(frame->stackStart + 1);
            }
            loadFrame();
            DISPATCH();
        }
        CASE_CODE(CLOSURE) : {
            // Create the closure and push it on the stack before creating upvalues
            // so that it doesn't get collected.
            ObjFn* function = fn->getConstant(readShort()).as<ObjFn>();
            ObjClosure* closure = this->m_env->create<ObjClosure>(MemoryTag::OBJ_CLOSURE, *this->m_env, function);
            fiber->pushStack(Value(closure));
            // Capture upvalues, if any.
            for (int i = 0; i < function->getNumUpvalues(); i++) {
                u8 isLocal = readByte();
                u8 index = readByte();
                if (isLocal) {
                    // Make an new upvalue to close over the parent's local variable.
                    closure->setUpvalue(i, fiber->captureUpvalue(*this->m_env, frame->stackStart + index));
                } else {
                    // Use the same upvalue as the current call frame.
                    closure->setUpvalue(i, frame->closure->getUpvalue(index));
                }
            }
            DISPATCH();
        }
        CASE_CODE(CONSTRUCT) : 
            ASSERT(IS_CLASS(stackStart[0]), "'this' should be a class.");
            stackStart[0] = Value(this->m_env->create<ObjInstance>(MemoryTag::OBJ_INSTANCE, *this->m_env, stackStart[0].as<ObjClass>()));
            DISPATCH();
        CASE_CODE(FOREIGN_CONSTRUCT) : 
            ASSERT(IS_CLASS(stackStart[0]), "'this' should be a class.");
            this->createForeign(stackStart);
            if (fiber->hasError() && !runtimeError()) return LangResult::RUNTIME_ERROR;
            DISPATCH();
        CASE_CODE(CLASS) : {
            this->createClass(readByte(), NULL);
            if (fiber->hasError() && !runtimeError()) return LangResult::RUNTIME_ERROR;
            DISPATCH();
        }
        CASE_CODE(FOREIGN_CLASS) : {
            this->createClass(-1, fn->getModule());
            if (fiber->hasError() && !runtimeError()) return LangResult::RUNTIME_ERROR;
            DISPATCH();
        }
        CASE_CODE(METHOD_INSTANCE) : 
        CASE_CODE(METHOD_STATIC) : {
            u16 symbol = readShort();
            ObjClass* classObj = fiber->peekValue(1).as<ObjClass>();
            Value method = fiber->peekValue(2);
            this->bindMethod((u8)instruction, symbol, fn->getModule(), classObj, method);
            if (fiber->hasError() && !runtimeError()) return LangResult::RUNTIME_ERROR;
            if (!fiber->hasError()) {
                fiber->dropStack();
                fiber->dropStack();
            }
            DISPATCH();
        }
        CASE_CODE(END_MODULE) : {
            this->m_lastModule = fn->getModule();
            fiber->pushStack(Value::Nil());
            DISPATCH();
        }
        CASE_CODE(IMPORT_MODULE) : {
            // Make a slot on the stack for the module's fiber to place the return
            // value. It will be popped after this fiber is resumed. Store the
            // imported module's closure in the slot in case a GC happens when
            // invoking the closure.
            fiber->pushStack(this->importModule(fn->getConstant(readShort())));
            if (fiber->hasError()) {
                if (!runtimeError()) return LangResult::RUNTIME_ERROR;
                DISPATCH();
            }
            // If we get a closure, call it to execute the module body.
            if (fiber->peekValue(1).is<ObjType::CLOSURE>()) {
                storeFrame();
                ObjClosure* closure = fiber->peekValue(1).as<ObjClosure>();
                fiber->callFunction(closure, 1);
                loadFrame();
            } else {
                // The module has already been loaded. Remember it so we can import
                // variables from it if needed.
                this->m_lastModule = fiber->peekValue(1).as<ObjModule>();
            }
            DISPATCH();
        }
        CASE_CODE(IMPORT_VARIABLE) : {
            Value variable = fn->getConstant(readShort());
            ASSERT(this->m_lastModule != NULL, "Should have already imported module.");
            ObjString* variableStr = variable.as<ObjString>();
            u32 variableEntry = this->m_lastModule->getVariableSymbol(variableStr->value());
            // It's a runtime error if the imported variable does not exist.
            if (variableEntry != u32_max) {
                fiber->pushStack(this->m_lastModule->getVariable(variableEntry));
            } else {
                this->m_fiber->setError("Could not find a variable named '" + variableStr->value() + "' in module '" + this->m_lastModule->getName() + "'.");
                if (!runtimeError()) return LangResult::RUNTIME_ERROR;
                DISPATCH();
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
}
}  // namespace Cardinal