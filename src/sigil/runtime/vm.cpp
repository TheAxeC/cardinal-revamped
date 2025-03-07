#include "vm.h"

#include "common.h"
#include "opcode.h"
#include "value.h"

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
    // ObjClosure* closure = this->compileSource(module, source, false, true);
    // if (closure == NULL) return LangResult::COMPILE_ERROR;
    ObjFiber* fiber = new ObjFiber();
    CallFrame frame;
    Sigil::ObjFn test;
    test.addConstant(Sigil::Value(1.0), 1);
    test.addConstant(Sigil::Value(2.0), 2);
    test.addConstant(Sigil::Value(2.0), 2);
    test.addReturn(3);
    frame.closure = &test;
    frame.ip = test.getCode().data();
    frame.stackStart = fiber->stack.data();
    fiber->frames.push_back(frame);
    return this->runInterpreter(fiber);
}

SIGIL_CODE LangResult Interpreter::runInterpreter(ObjFiber* fiber) {
    // Remember the current fiber so we can find it if a GC happens.
    // this->fiber = fiber;
    fiber->setState(FiberState::FIBER_ROOT);

    u8* ip;
    ObjFn* fn;
    CallFrame& frame = fiber->frames.back();
    Value* stackStart;
    Opcode instruction;

    #if DEBUG_TRACE_INSTRUCTIONS
        // Prints the stack and instruction before each instruction is executed.
        auto debugTraceInstructions = [&fiber, this, &ip, &fn]() {
            Debug::dumpStack(*fiber);
            Debug::dumpInstruction(*this, *fn, (int)(ip - fn->getCode().data()));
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
        frame = fiber->frames.back();
        stackStart = frame.stackStart;
        ip = frame.ip;
        fn = frame.closure;
    };

    auto runtimeError = [&]() {
        storeFrame();
        // this->runtimeError();
        if (this->fiber == NULL) return LangResult::RUNTIME_ERROR;
        fiber = this->fiber;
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
            fiber->push(frame.closure->getUpvalue(readByte()));
            DISPATCH();
        }
        CASE_CODE(STORE_UPVALUE) : {
            frame.closure->setUpvalue(readByte(), fiber->peek());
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
        
        CASE_CODE(RETURN): {
            Value& result = fiber->pop();
            fiber->frames.pop_back();
            if (fiber->frames.size() == 0) {
                fiber->push(result);
                return LangResult::SUCCESS;
            } else {
                // fiber->(result);
                
            }
            loadFrame();
            DISPATCH();
        }
        CASE_CODE(POP): {
            fiber->pop();
            DISPATCH();
        }
        CASE_CODE(JUMP): {
            u16 offset = readShort();
            ip += offset;
            DISPATCH();
        }
        CASE_CODE(LOOP): {
            u16 offset = readShort();
            ip -= offset;
            DISPATCH();
        }
        CASE_CODE(JUMP_IF): {
            u16 offset = readShort();
            // if (fiber->peek(0).isFalse()) ip += offset;
            DISPATCH();
        }
        CASE_CODE(AND): {
            u16 offset = readShort();
            // if (fiber->peek(0).isFalse()) ip += offset;
            // else fiber->pop();
            DISPATCH();
        }
        CASE_CODE(OR): {
            u16 offset = readShort();
            // if (!fiber->peek(0).isFalse()) ip += offset;
            // else fiber->pop();
            DISPATCH();
        }
        CASE_CODE(CLOSE_UPVALUE): {
            // fiber->closeUpvalues(fiber->peek(0));
            fiber->pop();
            DISPATCH();
        }
        CASE_CODE(CLOSURE): {
            u16 idx = readShort();
            // ObjClosure* closure = fn->getConstants()[idx].asClosure();
            // fiber->push(Value(closure));
            DISPATCH();
        }
        CASE_CODE(CONSTRUCT): {
            // fiber->peek(0).asInstance()->initialize();
            DISPATCH();
        }
        CASE_CODE(CLASS): {
            u16 idx = readShort();
            // fiber->push(Value::classValue(fn->getConstants()[idx].asString()));
            DISPATCH();
        }
        CASE_CODE(METHOD_INSTANCE): {
            u16 idx = readShort();
            // fiber->defineMethod(fn->getConstants()[idx].asString());
            DISPATCH();
        }
        CASE_CODE(METHOD_STATIC): {
            u16 idx = readShort();
            // fiber->defineStaticMethod(fn->getConstants()[idx].asString());
            DISPATCH();
        }
        CASE_CODE(END_MODULE): {
            fiber->pop();
            DISPATCH();
        }
        CASE_CODE(IMPORT_MODULE): {
            u16 idx = readShort();
            // fiber->importModule(fn->getConstants()[idx].asString());
            DISPATCH();
        }
        CASE_CODE(IMPORT_VARIABLE): {
            u16 idx = readShort();
            // fiber->importVariable(fn->getConstants()[idx].asString());
            DISPATCH();
        }
        CASE_CODE(END): {
            return LangResult::SUCCESS;
        }
        CASE_CODE(LOAD_FIELD_THIS): {
            u8 field = readByte();
            // fiber->push(fiber->getThis()->getField(field));
            DISPATCH();
        }
        CASE_CODE(STORE_FIELD_THIS): {
            u8 field = readByte();
            // fiber->getThis()->setField(field, fiber->peek(0));
            DISPATCH();
        }
        CASE_CODE(LOAD_FIELD): {
            u8 field = readByte();
            // fiber->push(fiber->peek(0).asInstance()->getField(field));
            DISPATCH();
        }
        CASE_CODE(STORE_FIELD): {
            u8 field = readByte();
            // fiber->peek(1).asInstance()->setField(field, fiber->peek(0));
            fiber->pop();
            DISPATCH();
        }
        CASE_CODE(CALL_0): {
            // fiber->call(0);
            DISPATCH();
        }
        CASE_CODE(CALL_1): {
            // fiber->call(1);
            DISPATCH();
        }
        CASE_CODE(CALL_2): {
            // fiber->call(2);
            DISPATCH();
        }
        CASE_CODE(CALL_3): {
            // fiber->call(3);
            DISPATCH();
        }
        CASE_CODE(CALL_4): {
            // fiber->call(4);
            DISPATCH();
        }
        CASE_CODE(CALL_5): {
            // fiber->call(5);
            DISPATCH();
        }
        CASE_CODE(CALL_6): {
            // fiber->call(6);
            DISPATCH();
        }
        CASE_CODE(CALL_7): {
            // fiber->call(7);
            DISPATCH();
        }
        CASE_CODE(CALL_8): {
            // fiber->call(8);
            DISPATCH();
        }
        CASE_CODE(CALL_9): {
            // fiber->call(9);
            DISPATCH();
        }
        CASE_CODE(CALL_10): {
            // fiber->call(10);
            DISPATCH();
        }
        CASE_CODE(CALL_11): {
            // fiber->call(11);
            DISPATCH();
        }
        CASE_CODE(CALL_12): {
            // fiber->call(12);
            DISPATCH();
        }
        CASE_CODE(CALL_13): {
            // fiber->call(13);
            DISPATCH();
        }
        CASE_CODE(CALL_14): {
            // fiber->call(14);
            DISPATCH();
        }
        CASE_CODE(CALL_15): {
            // fiber->call(15);
            DISPATCH();
        }
        CASE_CODE(CALL_16): {
            // fiber->call(16);
            DISPATCH();
        }
        CASE_CODE(SUPER_0): {
            // fiber->superCall(0);
            DISPATCH();
        }
        CASE_CODE(SUPER_1): {
            // fiber->superCall(1);
            DISPATCH();
        }
        CASE_CODE(SUPER_2): {
            // fiber->superCall(2);
            DISPATCH();
        }
        CASE_CODE(SUPER_3): {
            // fiber->superCall(3);
            DISPATCH();
        }
        CASE_CODE(SUPER_4): {
            // fiber->superCall(4);
            DISPATCH();
        }
        CASE_CODE(SUPER_5): {
            // fiber->superCall(5);
            DISPATCH();
        }
        CASE_CODE(SUPER_6): {
            // fiber->superCall(6);
            DISPATCH();
        }
        CASE_CODE(SUPER_7): {
            // fiber->superCall(7);
            DISPATCH();
        }
        CASE_CODE(SUPER_8): {
            // fiber->superCall(8);
            DISPATCH();
        }
        CASE_CODE(SUPER_9): {
            // fiber->superCall(9);
            DISPATCH();
        }
        CASE_CODE(SUPER_10): {
            // fiber->superCall(10);
            DISPATCH();
        }
        CASE_CODE(SUPER_11): {
            // fiber->superCall(11);
            DISPATCH();
        }
        CASE_CODE(SUPER_12): {
            // fiber->superCall(12);
            DISPATCH();
        }
        CASE_CODE(SUPER_13): {
            // fiber->superCall(13);
            DISPATCH();
        }
        CASE_CODE(SUPER_14): {
            // fiber->superCall(14);
            DISPATCH();
        }
        CASE_CODE(SUPER_15): {
            // fiber->superCall(15);
            DISPATCH();
        }
        CASE_CODE(SUPER_16): {
            // fiber->superCall(16);
            DISPATCH();
        }
        CASE_CODE(FOREIGN_CONSTRUCT): {
            // fiber->foreignConstruct();
            DISPATCH();
        }
        CASE_CODE(FOREIGN_CLASS): {
            u16 idx = readShort();
            // fiber->push(Value::foreignClassValue(fn->getConstants()[idx].asString()));
            DISPATCH();
        }
        CASE_CODE(END_CLASS): {
            fiber->pop();
            DISPATCH();
        }
    }

    // We should only exit this function from an explicit return from CODE_RETURN or a runtime error.
    UNREACHABLE();
    return LangResult::RUNTIME_ERROR;
}

} // namespace 