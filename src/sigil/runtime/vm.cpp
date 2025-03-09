#include "vm.h"

#include "common.h"
#include "opcode.h"
#include "value.h"

#include "compiler/compiler.h"

#if DEBUG_TRACE_INSTRUCTIONS
    #include "debug/debug.h"
#endif

namespace Sigil {

/**********************************************************
 * VIRTUALMACHINE
 **********************************************************
*/

SIGIL_CODE VM::VM(): VM(Configuration()) {}

SIGIL_CODE VM::VM(Configuration config) {
    // void* userData = config.userData;
    // ReallocateFn reallocate = config.reallocateFn ? config.reallocateFn : defaultReallocate;
    // this->vm = new (reallocate(NULL, sizeof(*vm), userData)) Interpreter();
    // // Copy the configuration if given one.
    // this->vm->config = config;
    // // We choose to set this after copying,
    // // rather than modifying the user config pointer
    // this->vm->config.reallocateFn = reallocate;
    // this->vm->gc.gray = (Obj**)reallocate(NULL, this->vm->gc.grayCapacity * sizeof(Obj*), userData);
    // this->vm->gc.nextGC = config.initialHeapSize;
    // this->vm->gc.minHeapSize = config.minHeapSize;
    // this->vm->gc.heapGrowthPercent = config.heapGrowthPercent;
    // this->vm->config.writeFn = config.writeFn ? config.writeFn : defaultWriter;
    // this->vm->config.errorFn = config.errorFn ? config.errorFn : defaultErrorFn;
    // if (config.moduleLoader == nullptr) {
    //     this->vm->config.moduleLoader = new (reallocate(NULL, sizeof(DefaultModuleLoader), userData)) DefaultModuleLoader(); ;
    //     this->vm->allocModuleLoader = true;
    // }
    // this->vm->methodNames.init();
    // this->vm->modules = ObjMap::create(vm);
    // CoreFunctionality core(this->vm);
}

SIGIL_CODE VM::~VM() {
    // ASSERT(this->vm->methodNames.count > 0, "VM appears to have already been freed.");
    // // Free all of the GC objects.
    // this->vm->gc.freeAll(this->vm);
    // // Tell the user if they didn't free any handles. We don't want to just free
    // // them here because the host app may still have pointers to them that they
    // // may try to use. Better to tell them about the bug early.
    // ASSERT(this->vm->handles == NULL, "All handles have not been released.");
    // if (this->vm->allocModuleLoader) 
    //     this->vm->deallocate<DefaultModuleLoader>((DefaultModuleLoader*) this->vm->config.moduleLoader);
    // this->vm->methodNames.clear(this->vm);
    // this->vm->config.reallocateFn(this->vm, 0, this->vm->config.userData);
}

SIGIL_CODE LangResult VM::interpret(const char* module, const char* source) {
    return vm->interpret(module, source);
}

SIGIL_CODE void VM::collectGarbage() {
    // this->vm->gc.collectGarbage(this->vm);
}

SIGIL_CODE int VM::getVersion() {
    return Interpreter::VERSION;
}

// SIGIL_CODE ForeignInterface VM::getForeignInterface() {
//     return {this->vm};
// }

/**********************************************************
 * INTERPRETER
 **********************************************************
*/

SIGIL_CODE LangResult Interpreter::interpret(const char* module, const char* source) {
    ObjFn* closure = this->compileSource(module, source, false, true);
    if (closure == nullptr) return LangResult::COMPILE_ERROR;
    return LangResult::SUCCESS;
    // ObjFiber* fiber = new ObjFiber();
    // CallFrame frame;
    // Sigil::ObjFn test;
    // // test.addConstant(Sigil::Value(1.0), 1);
    // // test.addConstant(Sigil::Value(2.0), 2);
    // // test.addConstant(Sigil::Value(2.0), 2);
    // // test.addReturn(3);
    // frame.closure = &test;
    // frame.ip = test.getCode().data();
    // frame.stackStart = fiber->m_stack.data();
    // fiber->m_frames.push_back(frame);
    
    // return this->runInterpreter(fiber);
}

SIGIL_CODE ObjFn* Interpreter::compileSource(const char* moduleName, const char* source, bool isExpression, bool printErrors) {
    // See if the module has already been loaded.
    // ObjModule* module = this->makeModule(name); // TODO
    ObjModule* module = new ObjModule();
    Parser parser(source, printErrors);
    Compiler comp(m_env, parser);
    ObjFn* fn = comp.compile(module, source, isExpression, printErrors);
    return fn;
}

SIGIL_CODE LangResult Interpreter::runInterpreter(ObjFiber* fiber) {
    fiber->setState(FiberState::FIBER_ROOT);

    u8* ip;
    ObjFn* fn;
    CallFrame& frame = fiber->m_frames.back();
    Value* stackStart;
    Opcode instruction;

    #if DEBUG_TRACE_INSTRUCTIONS
        // Prints the stack and instruction before each instruction is executed.
        auto debugTraceInstructions = [&fiber, this, &ip, &fn]() {
            Debug::dumpStack(*fiber);
            Debug::dumpInstruction(this->m_env, *fn, (int)(ip - fn->getCode().data()));
        };
        #define DEBUG_TRACE_INSTRUCTIONS_CODE() debugTraceInstructions();
    #else
        #define DEBUG_TRACE_INSTRUCTIONS_CODE()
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
        #define DISPATCH() {\
            DEBUG_TRACE_INSTRUCTIONS_CODE()\
            goto* dispatchTable[static_cast<u8>(instruction = (Opcode)readByte())];\
            }
        #define CASE_CODE(name) GOTO_##name
    #else 
        #define INTERPRET_LOOP \
            loop:\
            DEBUG_TRACE_INSTRUCTIONS_CODE();\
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
        frame.ip = ip;
    };

    auto loadFrame = [&frame, &fiber, &stackStart, &ip, &fn]() {
        frame = fiber->m_frames.back();
        stackStart = frame.stackStart;
        ip = frame.ip;
        fn = frame.closure->fn;
    };

    auto runtimeError = [&]() {
        storeFrame();
        // this->runtimeError();
        if (fiber->m_caller == nullptr) return LangResult::RUNTIME_ERROR;
        fiber = fiber->m_caller;
        loadFrame();
        return LangResult::SUCCESS;
    };

    loadFrame();
    INTERPRET_LOOP {
        CASE_CODE(CONSTANT): {
            u16 idx = readShort();
            fiber->push(fn->getConstants()[idx]);
            DISPATCH();
        }
        CASE_CODE(NIL): {
            fiber->push(Value::Nil);
            DISPATCH();
        }
        CASE_CODE(FALSE): {
            fiber->push(Value::False);
            DISPATCH();
        }
        CASE_CODE(TRUE): {
            fiber->push(Value::True);
            DISPATCH();
        }
        CASE_CODE(LOAD_LOCAL_0) : 
        CASE_CODE(LOAD_LOCAL_1) : 
        CASE_CODE(LOAD_LOCAL_2) : 
        CASE_CODE(LOAD_LOCAL_3) : 
        CASE_CODE(LOAD_LOCAL_4) : 
        CASE_CODE(LOAD_LOCAL_5) :
        CASE_CODE(LOAD_LOCAL_6) : 
        CASE_CODE(LOAD_LOCAL_7) : 
        CASE_CODE(LOAD_LOCAL_8) : {
            fiber->push(stackStart[(u8) instruction - (u8) Opcode::LOAD_LOCAL_0]);
            DISPATCH();
        }
        CASE_CODE(LOAD_LOCAL): {
            u8 slot = readByte();
            fiber->push(stackStart[slot]);
            DISPATCH();
        }
        CASE_CODE(STORE_LOCAL): {
            stackStart[readByte()] = fiber->peek();
            DISPATCH();
        }
        CASE_CODE(LOAD_UPVALUE) : {
            // fiber->push(frame.closure->getUpvalue(readByte()).upvalue.value);
            DISPATCH();
        }
        CASE_CODE(STORE_UPVALUE) : {
            // frame.closure->setUpvalue(readByte(), fiber->peek());
            DISPATCH();
        }
        CASE_CODE(LOAD_MODULE_VAR): {
            fiber->push(fn->getModuleVariable(readShort()));
            DISPATCH();
        }
        CASE_CODE(STORE_MODULE_VAR): {
            fn->getModuleVariable(readShort()) = fiber->peek();
            DISPATCH();
        }
        CASE_CODE(LOAD_FIELD_THIS): {
            u8 field = readByte();
            Value receiver = stackStart[0];
            // ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            // ObjInstance* instance = AS_INSTANCE(receiver);
            // ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            // PUSH(instance->fields[field]);
            DISPATCH();
        }
        CASE_CODE(STORE_FIELD_THIS): {
            u8 field = readByte();
            Value receiver = stackStart[0];
            // ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            // ObjInstance* instance = AS_INSTANCE(receiver);
            // ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            // instance->fields[field] = PEEK();
            DISPATCH();
        }
        CASE_CODE(LOAD_FIELD): {
            u8 field = readByte();
            Value receiver = fiber->pop();
            // ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            // ObjInstance* instance = AS_INSTANCE(receiver);
            // ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            // PUSH(instance->fields[field]);
            DISPATCH();
        }
        CASE_CODE(STORE_FIELD): {
            u8 field = readByte();
            Value receiver = fiber->pop();
            // ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            // ObjInstance* instance = AS_INSTANCE(receiver);
            // ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            // instance->fields[field] = PEEK();
            DISPATCH();
        }
        CASE_CODE(POP): {
            fiber->pop();
            DISPATCH();
        }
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
            // ObjClass* classObj;
            // Method* method;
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
                numArgs = static_cast<u8>(instruction) - static_cast<u8>(Opcode::CALL_0) + 1;
                symbol = readShort();
                // The receiver is the first argument.
                // args = fiber->stackTop - numArgs;
                // classObj = this->getClass(args[0]);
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
                numArgs = static_cast<u8>(instruction) - static_cast<u8>(Opcode::SUPER_0) + 1;
                symbol = readShort();
                // The receiver is the first argument.
                // args = fiber->stackTop - numArgs;
                // // The superclass is stored in a constant.
                // classObj = AS_CLASS(fn->constants.data[READ_SHORT()]);
                goto completeCall;
            completeCall:
                // If the class's method table doesn't include the symbol, bail.
                // if (symbol >= classObj->methods.count ||
                //     (method = &classObj->methods.data[symbol])->type == MethodType::METHOD_NONE) {
                //     this->fiber->error = ObjString::format(this, "@ does not implement '$'.",
                //                             OBJ_VAL(classObj->name), this->methodNames.data[symbol]->value);
                //     RUNTIME_ERROR();
                // }
                // switch (method->type) {
                //     case MethodType::METHOD_PRIMITIVE: {
                //         PrimitiveInterface res(this);
                //         res.writeFn = this->config.writeFn;
                //         args[0] = method->as.primitive(&res, args);
                //         if (res.status) {
                //             // The result is now in the first arg slot. Discard the other
                //             // stack slots.
                //             fiber->stackTop -= numArgs - 1;
                //         } else {
                //             // An error, fiber switch, or call frame change occurred.
                //             STORE_FRAME();
                //             // If we don't have a fiber to switch to, stop interpreting.
                //             fiber = this->fiber;
                //             if (fiber == NULL) return LangResult::SUCCESS;
                //             if (fiber->hasError()) RUNTIME_ERROR();
                //             LOAD_FRAME();
                //         }
                //         break;
                //     }
                //     case MethodType::METHOD_FUNCTION_CALL: {
                //         ASSERT(IS_CLOSURE(args[0]), "Receiver must be a closure.");
                //         // We only care about missing arguments, not extras. The "- 1" is because
                //         // numArgs includes the receiver, the function itself, which we don't want to
                //         // count.
                //         if (numArgs - 1 < AS_CLOSURE(args[0])->fn->arity) {
                //             this->fiber->error = CONST_STRING(this, "Function expects more arguments.");
                //             RUNTIME_ERROR();
                //             break;
                //         }
                //         STORE_FRAME();
                //         PrimitiveInterface res(this);
                //         res.writeFn = this->config.writeFn;
                //         method->as.primitive(&res, args);
                //         LOAD_FRAME();
                //         break;
                //     }
                //     case MethodType::METHOD_FOREIGN: {
                //         handle.args->args = fiber->stackTop - numArgs;
                //         method->as.foreign(&handle);
                //         // Discard the stack slots for the arguments and temporaries but leave one
                //         // for the result.
                //         fiber->stackTop = fiber->stackTop - numArgs + 1;
                //         if (fiber->hasError()) RUNTIME_ERROR();
                //         break;
                //     }
                //     case MethodType::METHOD_BLOCK:
                //         STORE_FRAME();
                //         this->callFunction(fiber, (ObjClosure*)method->as.closure, numArgs);
                //         LOAD_FRAME();
                //         break;
                //     case MethodType::METHOD_NONE:
                //         UNREACHABLE();
                //         break;
                // }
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
            Value condition = fiber->pop();
            if (condition.isFalsy()) ip += offset;
            DISPATCH();
        }
        CASE_CODE(AND) : {
            u16 offset = readShort();
            Value& condition = fiber->peek();
            if (condition.isFalsy()) {
                // Short-circuit the right hand side.
                ip += offset;
            } else {
                // Discard the condition and evaluate the right hand side.
                fiber->pop();
            }
            DISPATCH();
        }
        CASE_CODE(OR) : {
            u16 offset = readShort();
            Value condition = fiber->peek();
            if (condition.isFalsy()) {
                // Discard the condition and evaluate the right hand side.
                fiber->pop();
            } else {
                // Short-circuit the right hand side.
                ip += offset;
            }
            DISPATCH();
        }
        CASE_CODE(CLOSE_UPVALUE): {  // Close the upvalue for the local if we have one.
            // fiber->closeUpvalues(fiber->stackTop - 1);
            fiber->pop();
            DISPATCH();
        }
        CASE_CODE(RETURN): {
            Value& result = fiber->pop();
            fiber->m_frames.pop_back();
            if (fiber->m_frames.size() == 0) {
                fiber->push(result);
                return LangResult::SUCCESS;
            } else {
                // fiber->(result);
                
            }
            loadFrame();
            DISPATCH();
        }
        CASE_CODE(CLOSURE): {

            DISPATCH();
        }
        CASE_CODE(CONSTRUCT): {
            
            DISPATCH();
        }
        CASE_CODE(FOREIGN_CONSTRUCT): {
            
            DISPATCH();
        }
        CASE_CODE(CLASS): {
            u16 numFields = readShort();
            // ObjClass* classObj = this->createClass(numFields);
            // fiber->push(Value(classObj));
            DISPATCH();
        }
        CASE_CODE(END_CLASS): {
            // ObjClass* classObj = AS_CLASS(fiber->pop());
            // classObj->finalize();
            DISPATCH();
        }
        CASE_CODE(FOREIGN_CLASS): {
            u16 numFields = readShort();
            // ObjClass* classObj = this->createForeignClass(numFields);
            // fiber->push(Value(classObj));
            DISPATCH();
        }
        CASE_CODE(METHOD_INSTANCE): {
            u16 symbol = readShort();
            // ObjClass* classObj = AS_CLASS(fiber->peek());
            // classObj->bindMethod(symbol, MethodType::METHOD_BLOCK, fiber->pop());
            DISPATCH();
        }
        CASE_CODE(METHOD_STATIC): {
            u16 symbol = readShort();
            // ObjClass* classObj = AS_CLASS(fiber->peek());
            // classObj->bindMethod(symbol, MethodType::METHOD_BLOCK, fiber->pop(), true);
            DISPATCH();
        }
        CASE_CODE(END_MODULE): {
            // ObjModule* module = AS_MODULE(fiber->pop());
            // module->finalize();
            DISPATCH();
        }
        CASE_CODE(IMPORT_MODULE): {
            u16 constant = readShort();
            // ObjString* moduleName = AS_STRING(fn->getConstants()[constant]);
            // ObjModule* module = this->importModule(moduleName);
            // fiber->push(Value(module));
            DISPATCH();
        }
        CASE_CODE(IMPORT_VARIABLE): {
            u16 moduleConstant = readShort();
            u16 variableConstant = readShort();
            // ObjModule* module = AS_MODULE(fn->getConstants()[moduleConstant]);
            // ObjString* variableName = AS_STRING(fn->getConstants()[variableConstant]);
            // Value variable = module->getVariable(variableName);
            // fiber->push(variable);
            DISPATCH();
        }
        CASE_CODE(END): {
            // A CODE_END should always be preceded by a CODE_RETURN. If we get here,
            // the compiler generated wrong code.
            UNREACHABLE();
        }
    }
    // We should only exit this function from an explicit return from CODE_RETURN or a runtime error.
    UNREACHABLE();
    return LangResult::RUNTIME_ERROR;
}

} // namespace 