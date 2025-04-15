#include <iostream>

#include "debug.h"
#include "opcodes.h"

#include <format>

namespace Cardinal {
    
CRD_CODE void Debug::debugPrintStackTrace(Interpreter* vm) {
    // Bail if the host doesn't enable printing errors.
    if (vm->config.errorFn == nullptr) return;
    ObjFiber* fiber = vm->fiber;
    if (fiber->hasError()) {
        vm->config.errorFn(LangResult::RUNTIME_ERROR, "", -1, fiber->getError());
    } else {
        vm->config.errorFn(LangResult::RUNTIME_ERROR, "", -1, "[error object]");
    }
    for (int i = fiber->getFrameCount() - 1; i >= 0; i--) {
        CallFrame& frame = fiber->getFrame(i);
        ObjFn* fn = frame.closure->getFunction();
        // Skip over stub functions for calling methods from the C API.
        if (fn->getModule() == nullptr) continue;
        // The built-in core module has no name. We explicitly omit it from stack
        // traces since we don't want to highlight to a user the implementation
        // detail of what part of the core module is written in C and what is Custom.
        if (fn->getModuleName() == "") continue;
        // -1 because IP has advanced past the instruction that it just executed.
        int line = fn->getLine(frame.ip - fn->getCode().data() - 1);
        vm->config.errorFn(LangResult::ERROR_STACK_TRACE, fn->getModuleName(), line, fn->getName());
    }
}

CRD_CODE void Debug::dumpObject(Obj* obj) {
    switch (obj->type) {
        case ObjType::OBJ_CLASS:
            std::cout << "[class " << ((ObjClass*)obj)->getName() << " " << obj << "]";
            break;
        case ObjType::OBJ_CLOSURE: std::cout << "[closure " << obj << "]"; break;
        case ObjType::OBJ_FIBER: std::cout << "[fiber " << obj << "]"; break;
        case ObjType::OBJ_FN: std::cout << "[fn " << obj << "]"; break;
        case ObjType::OBJ_FOREIGN: std::cout << "[foreign " << obj << "]"; break;
        case ObjType::OBJ_INSTANCE: std::cout << "[instance " << obj << "]"; break;
        case ObjType::OBJ_LIST: std::cout << "[list " << obj << "]"; break;
        case ObjType::OBJ_MAP: std::cout << "[map " << obj << "]"; break;
        case ObjType::OBJ_MODULE: std::cout << "[module " << obj << "]"; break;
        case ObjType::OBJ_RANGE: std::cout << "[range " << obj << "]"; break;
        case ObjType::OBJ_STRING: std::cout << "\"" << ((ObjString*)obj)->value() << "\""; break;
        case ObjType::OBJ_UPVALUE: std::cout << "[upvalue " << obj << "]"; break;
        default: std::cout << "[unknown object " << static_cast<int>(obj->type) << "]"; break;
    }
}

CRD_CODE void Debug::dumpValue(Value value) {
#if NAN_TAGGING
    if (IS_NUM(value)) {
        std::cout << std::format("{:.14g}", AS_NUM(value));
    } else if (IS_OBJ(value)) {
        Debug::dumpObject(AS_OBJ(value));
    } else {
        switch (GET_TAG(value)) {
            case TAG_FALSE:     std::cout << "false"; break;
            case TAG_NAN:       std::cout << "NaN"; break;
            case TAG_NULL:      std::cout << "null"; break;
            case TAG_TRUE:      std::cout << "true"; break;
            case TAG_UNDEFINED: UNREACHABLE();
        }
    }
#else
  switch (value.type) {
    case VAL_FALSE:     std::cout << "false"; break;
    case VAL_NULL:      std::cout << "null"; break;
    case VAL_NUM:       std::cout << std::format("{:.14g}", AS_NUM(value)); break;
    case VAL_TRUE:      std::cout << "true"; break;
    case VAL_OBJ:       Debug::dumpObject(AS_OBJ(value)); break;
    case VAL_UNDEFINED: UNREACHABLE();
  }
#endif
}

CRD_CODE int Debug::dumpInstruction(Interpreter* vm, ObjFn* fn, int i, int* lastLine) {
    int start = i;
    u8* bytecode = fn->getCode().data();
    Opcode code = (Opcode)bytecode[i];
    int line = fn->getLine(i);
    if (lastLine == nullptr || *lastLine != line) {
        std::cout << std::format("{:4d}:", line);
        if (lastLine != nullptr) *lastLine = line;
    } else std::cout << "     ";
    std::cout << std::format(" {:04d}  ", i++);
    #define READ_BYTE() (bytecode[i++])
    #define READ_SHORT() (i += 2, (bytecode[i - 2] << 8) | bytecode[i - 1])
    #define BYTE_INSTRUCTION(name)                                               \
        std::cout << std::format("{:<16} {:5d}\n", name, READ_BYTE());           \
        break
    switch (code) {
        case Opcode::CONSTANT: {
            int constant = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} '", "CONSTANT", constant);
            Debug::dumpValue(fn->getConstant(constant));
            std::cout << "'\n";
            break;
        }
        case Opcode::NIL:  std::cout << "NULL\n"; break;
        case Opcode::FALSE: std::cout << "FALSE\n"; break;
        case Opcode::TRUE:  std::cout << "TRUE\n"; break;
        case Opcode::LOAD_LOCAL_0: std::cout << "LOAD_LOCAL_0\n"; break;
        case Opcode::LOAD_LOCAL_1: std::cout << "LOAD_LOCAL_1\n"; break;
        case Opcode::LOAD_LOCAL_2: std::cout << "LOAD_LOCAL_2\n"; break;
        case Opcode::LOAD_LOCAL_3: std::cout << "LOAD_LOCAL_3\n"; break;
        case Opcode::LOAD_LOCAL_4: std::cout << "LOAD_LOCAL_4\n"; break;
        case Opcode::LOAD_LOCAL_5: std::cout << "LOAD_LOCAL_5\n"; break;
        case Opcode::LOAD_LOCAL_6: std::cout << "LOAD_LOCAL_6\n"; break;
        case Opcode::LOAD_LOCAL_7: std::cout << "LOAD_LOCAL_7\n"; break;
        case Opcode::LOAD_LOCAL_8: std::cout << "LOAD_LOCAL_8\n"; break;

        case Opcode::LOAD_LOCAL: BYTE_INSTRUCTION("LOAD_LOCAL");
        case Opcode::STORE_LOCAL: BYTE_INSTRUCTION("STORE_LOCAL");
        case Opcode::LOAD_UPVALUE: BYTE_INSTRUCTION("LOAD_UPVALUE");
        case Opcode::STORE_UPVALUE: BYTE_INSTRUCTION("STORE_UPVALUE");
        case Opcode::LOAD_MODULE_VAR: {
        int slot = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} '{}'\n", "LOAD_MODULE_VAR", slot, fn->getModule()->getVariableName(slot));
            break;
        }
        case Opcode::STORE_MODULE_VAR: {
            int slot = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} '{}'\n", "STORE_MODULE_VAR", slot, fn->getModule()->getVariableName(slot));
            break;
        }
        case Opcode::LOAD_FIELD_THIS: BYTE_INSTRUCTION("LOAD_FIELD_THIS");
        case Opcode::STORE_FIELD_THIS: BYTE_INSTRUCTION("STORE_FIELD_THIS");
        case Opcode::LOAD_FIELD: BYTE_INSTRUCTION("LOAD_FIELD");
        case Opcode::STORE_FIELD: BYTE_INSTRUCTION("STORE_FIELD");
        case Opcode::POP: std::cout << "POP\n"; break;
        case Opcode::CALL_0:
        case Opcode::CALL_1:
        case Opcode::CALL_2:
        case Opcode::CALL_3:
        case Opcode::CALL_4:
        case Opcode::CALL_5:
        case Opcode::CALL_6:
        case Opcode::CALL_7:
        case Opcode::CALL_8:
        case Opcode::CALL_9:
        case Opcode::CALL_10:
        case Opcode::CALL_11:
        case Opcode::CALL_12:
        case Opcode::CALL_13:
        case Opcode::CALL_14:
        case Opcode::CALL_15:
        case Opcode::CALL_16: {
            int numArgs = bytecode[i - 1] - (u8)Opcode::CALL_0;
            int symbol = READ_SHORT();
            std::cout << std::format("CALL_{:<11d} {:5d} '{}'\n", numArgs, symbol,
                vm->methodNames[symbol]);
            break;
        }
        case Opcode::SUPER_0:
        case Opcode::SUPER_1:
        case Opcode::SUPER_2:
        case Opcode::SUPER_3:
        case Opcode::SUPER_4:
        case Opcode::SUPER_5:
        case Opcode::SUPER_6:
        case Opcode::SUPER_7:
        case Opcode::SUPER_8:
        case Opcode::SUPER_9:
        case Opcode::SUPER_10:
        case Opcode::SUPER_11:
        case Opcode::SUPER_12:
        case Opcode::SUPER_13:
        case Opcode::SUPER_14:
        case Opcode::SUPER_15:
        case Opcode::SUPER_16: {
            int numArgs = bytecode[i - 1] - (u8)Opcode::SUPER_0;
            int symbol = READ_SHORT();
            int superclass = READ_SHORT();
            std::cout << std::format("SUPER_{:<10d} {:5d} '{}' {:5d}\n", numArgs, symbol,
                vm->methodNames[symbol], superclass);
            break;
        }
        case Opcode::JUMP: {
            int offset = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} to {:d}\n", "JUMP", offset, i + offset);
            break;
        }
        case Opcode::LOOP: {
            int offset = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} to {:d}\n", "LOOP", offset, i - offset);
            break;
        }
        case Opcode::JUMP_IF: {
            int offset = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} to {:d}\n", "JUMP_IF", offset, i + offset);
            break;
        }
        case Opcode::AND: {
            int offset = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} to {:d}\n", "AND", offset, i + offset);
            break;
        }
        case Opcode::OR: {
            int offset = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} to {:d}\n", "OR", offset, i + offset);
            break;
        }
        case Opcode::CLOSE_UPVALUE: std::cout << "CLOSE_UPVALUE\n"; break;
        case Opcode::RETURN: std::cout << "RETURN\n"; break;
        case Opcode::CLOSURE: {
            int constant = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} ", "CLOSURE", constant);
            Debug::dumpValue(fn->getConstant(constant));
            std::cout << " ";
            ObjFn* loadedFn = AS_FN(fn->getConstant(constant));
            for (int j = 0; j < loadedFn->getNumUpvalues(); j++) {
                int isLocal = READ_BYTE();
                int index = READ_BYTE();
                if (j > 0) std::cout << ", ";
                std::cout << (isLocal ? "local" : "upvalue") << " " << index;
            }
            std::cout << "\n";
            break;
        }
        case Opcode::CONSTRUCT:         std::cout << "CONSTRUCT\n"; break;
        case Opcode::FOREIGN_CONSTRUCT: std::cout << "FOREIGN_CONSTRUCT\n"; break;
        case Opcode::CLASS: {
            int numFields = READ_BYTE();
            std::cout << std::format("{:<16} {:5d} fields\n", "CLASS", numFields);
            break;
        }
        case Opcode::FOREIGN_CLASS: std::cout << "FOREIGN_CLASS\n"; break;
        case Opcode::METHOD_INSTANCE: {
            int symbol = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} '{}'\n", "METHOD_INSTANCE", symbol,
                vm->methodNames[symbol]);
            break;
        }
        case Opcode::METHOD_STATIC: {
            int symbol = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} '{}'\n", "METHOD_STATIC", symbol,
                vm->methodNames[symbol]);
            break;
        }
        case Opcode::END_MODULE:
            std::cout << "END_MODULE\n";
            break;
        case Opcode::IMPORT_MODULE: {
            int name = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} '", "IMPORT_MODULE", name);
            Debug::dumpValue(fn->getConstant(name));
            std::cout << "'\n";
            break;
        }
        case Opcode::IMPORT_VARIABLE: {
            int variable = READ_SHORT();
            std::cout << std::format("{:<16} {:5d} '", "IMPORT_VARIABLE", variable);
            Debug::dumpValue(fn->getConstant(variable));
            std::cout << "'\n";
            break;
        }
        case Opcode::END:
            std::cout << "END\n";
            break;
        default:
            std::cout << std::format("UNKNOWN! [{}]\n", bytecode[i - 1]);
            break;
    }
    // Return how many bytes this instruction takes, or -1 if it's an END.
    if (code == Opcode::END) return -1;
    return i - start;
    #undef READ_BYTE
    #undef READ_SHORT
}

CRD_CODE void Debug::dumpCode(Interpreter* vm, ObjFn* fn) {
    std::cout << (fn->getModuleName() == "" ? "<core>" : fn->getModuleName()) << ": " << fn->getName() << std::endl;
    int i = 0;
    int lastLine = -1;
    for (;;) {
        int offset = Debug::dumpInstruction(vm, fn, i, &lastLine);
        if (offset == -1) break;
        i += offset;
    }
    std::cout << std::endl;
}

CRD_CODE void Debug::dumpStack(ObjFiber* fiber) {
    std::cout << "(fiber " << &fiber << ") ";
    // for (Value* slot = fiber->stack; slot < fiber->stackTop; slot++) {
    //     Debug::dumpValue(*slot);
    //     std::cout << " | ";
    // }
    // std::cout << std::endl;
    for (int i = 0; i < fiber->getFrameCount(); i++) {
        CallFrame& frame = fiber->getFrame(i);
        ObjFn* fn = frame.closure->getFunction();
        std::cout << "  (frame " << i << " - " << fn->getName() << ") ";
        Value* end = (i == fiber->getFrameCount() - 1) ? fiber->getStackTop() : fiber->getFrame(i + 1).stackStart;
        for (Value* slot = frame.stackStart; slot < end; slot++) {
            Debug::dumpValue(*slot);
            std::cout << " | ";
        }
    }
    std::cout << std::endl;
}
} // namespace Cardinal