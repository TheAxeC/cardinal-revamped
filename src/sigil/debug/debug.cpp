#include "debug.h"

#include "sigil.h"
#include "opcode.h"
#include "value.h"

#include <iostream>
#include <iomanip>

namespace Sigil {

SIGIL_CODE void Debug::debugPrintStackTrace(ErrorFn out, ObjFiber& fiber) {
    if (fiber.error.empty()) {
        out(LangResult::RUNTIME_ERROR, nullptr, -1, "[error object]");
    } else {
        out(LangResult::RUNTIME_ERROR, nullptr, -1, fiber.error); 
    }
    for(CallFrame& frame : fiber.frames) {
        ObjFn* fn = frame.closure;
        // Skip over stub functions for calling methods from the C API.
        if (fn->module == nullptr) continue;
        // The built-in core module has no name. We explicitly omit it from stack
        // traces since we don't want to highlight to a user the implementation
        // detail of what part of the core module is written in C and what is Custom.
        if (fn->getModuleName() == "<unknown>") continue;
        // -1 because IP has advanced past the instruction that it just executed.
        int line = fn->sourceLines[frame.ip - fn->getCode().data() - 1];
        out(LangResult::ERROR_STACK_TRACE, fn->getModuleName(), line, fn->name);
    }
}

SIGIL_CODE void Debug::dumpObject(Obj* obj) {
    switch (obj->type) {
        case ObjType::OBJ_CLASS:
            // std::cout << "[class " << ((ObjClass*)obj)->name->value << " " << obj << "]";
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
        // case ObjType::OBJ_STRING: std::cout << ((ObjString*)obj)->value; break;
        case ObjType::OBJ_UPVALUE: std::cout << "[upvalue " << obj << "]"; break;
        default: std::cout << "[unknown object " << static_cast<u8>(obj->type) << "]"; break;
    }
}

SIGIL_CODE void Debug::dumpValue(Value& value) {
    switch (value.getType()) {
        case ValueType::TAG_NAN:       std::cout << "NaN"; break;
        case ValueType::TAG_NIL:      std::cout << "null"; break;
        case ValueType::TAG_FALSE:     std::cout << "false"; break;
        case ValueType::TAG_TRUE:      std::cout << "true"; break;
        case ValueType::TAG_UNDEFINED: UNREACHABLE();
        case ValueType::TAG_NUM:       std::cout << std::setprecision(14) << value.asNum(); break;
        case ValueType::TAG_OBJ:       Debug::dumpObject(value.asObj()); break;
        default:                       UNREACHABLE();
    }
}

SIGIL_CODE int Debug::dumpInstruction(Interpreter& vm, ObjFn& fn, int i, int* lastLine) {
    int start = i;
    Bytecode& bytecode = fn.getCode();
    Opcode code = static_cast<Opcode>(bytecode[i]);
    int line = fn.getSourceLines()[i];
    if (lastLine == nullptr || *lastLine != line) {
        std::cout << std::setw(4) << std::setfill(' ') << line << ":" << std::setw(0) << std::setfill(' ');
        if (lastLine != nullptr) *lastLine = line;
    } else {
        std::cout << "     ";
    }
    std::cout << " " << std::setw(4) << std::setfill('0') << i++ << std::setw(0) << std::setfill(' ') << "  ";
    auto readByte = [&bytecode, &i]() -> u8 {
        return bytecode[i++];
    };

    auto readShort = [&bytecode, &i]() -> int {
        i += 2;
        return (bytecode[i - 2] << 8) | bytecode[i - 1];
    };

    auto byteInstruction = [&readByte](const char* name) {
        std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << readByte() << std::endl;
    };

    const char* name = opcodeInfos[static_cast<int>(code)].name;
    switch (code) {
        case Opcode::CONSTANT: {
            int constant = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << constant << " '";
            Debug::dumpValue(fn.getConstants()[constant]);
            std::cout << "'" << std::endl;
            break;
        }
        case Opcode::NIL:  
        case Opcode::FALSE: 
        case Opcode::TRUE:  
        case Opcode::LOAD_LOCAL_0: 
        case Opcode::LOAD_LOCAL_1: 
        case Opcode::LOAD_LOCAL_2: 
        case Opcode::LOAD_LOCAL_3: 
        case Opcode::LOAD_LOCAL_4: 
        case Opcode::LOAD_LOCAL_5: 
        case Opcode::LOAD_LOCAL_6: 
        case Opcode::LOAD_LOCAL_7: 
        case Opcode::LOAD_LOCAL_8: 
            std::cout << std::setw(16) << std::left << name << std::right << std::endl; break;
        case Opcode::LOAD_LOCAL: 
        case Opcode::STORE_LOCAL: 
        case Opcode::LOAD_UPVALUE: 
        case Opcode::STORE_UPVALUE: 
            byteInstruction(name); break;
        case Opcode::LOAD_MODULE_VAR: {
            int slot = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << slot << " '"
                      << fn.getModuleVariableName(slot) << "'" << std::endl;
            break;
        }
        case Opcode::STORE_MODULE_VAR: {
            int slot = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << slot << " '"
                      << fn.getModuleVariableName(slot) << "'" << std::endl;
            break;
        }
        case Opcode::LOAD_FIELD_THIS: 
        case Opcode::STORE_FIELD_THIS:
        case Opcode::LOAD_FIELD:
        case Opcode::STORE_FIELD:
            byteInstruction(name); break;
        case Opcode::POP: 
            std::cout << std::setw(16) << std::left << name << std::right << std::endl; break;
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
            // int numArgs = bytecode[i - 1] - static_cast<u8>(Opcode::CALL_0);
            // int symbol = readShort();
            // std::cout << std::setw(16) << std::left << name << std::right << std::setw(11) << numArgs << " " << std::setw(5) << symbol << " '"
            //           << vm.methodNames.data[symbol]->value << "'" << std::endl;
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
            // int numArgs = bytecode[i - 1] - static_cast<u8>(Opcode::SUPER_0);
            // int symbol = readShort();
            // int superclass = readShort();
            // std::cout << std::setw(16) << std::left << name << std::right << std::setw(10) << numArgs << " " << std::setw(5) << symbol << " '"
            //           << vm.methodNames.data[symbol]->value << "' " << std::setw(5) << superclass << std::endl;
            break;
        }
        case Opcode::JUMP: {
            int offset = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << offset << " to " << i + offset << std::endl;
            break;
        }
        case Opcode::LOOP: {
            int offset = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << offset << " to " << i - offset << std::endl;
            break;
        }
        case Opcode::JUMP_IF: {
            int offset = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << offset << " to " << i + offset << std::endl;
            break;
        }
        case Opcode::AND: {
            int offset = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << offset << " to " << i + offset << std::endl;
            break;
        }
        case Opcode::OR: {
            int offset = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << offset << " to " << i + offset << std::endl;
            break;
        }
        case Opcode::CLOSE_UPVALUE: std::cout << std::setw(16) << std::left << name << std::right << std::endl; break;
        case Opcode::RETURN: std::cout << std::setw(16) << std::left << name << std::right << std::endl; break;
        case Opcode::CLOSURE: {
            int constant = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << constant << " ";
            Debug::dumpValue(fn.getConstants()[constant]);
            std::cout << " ";
            // ObjFn* loadedFn = AS_FN(fn.getConstants()[constant]);
            // for (int j = 0; j < loadedFn->numUpvalues; j++) {
            //     int isLocal = readByte();
            //     int index = readByte();
            //     if (j > 0) std::cout << ", ";
            //     std::cout << (isLocal ? "local" : "upvalue") << " " << index;
            // }
            std::cout << std::endl;
            break;
        }
        case Opcode::CONSTRUCT: std::cout << std::setw(16) << std::left << name << std::right << std::endl; break;
        case Opcode::FOREIGN_CONSTRUCT: std::cout << std::setw(16) << std::left << name << std::right << std::endl; break;
        case Opcode::CLASS: {
            int numFields = readByte();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << numFields << " fields" << std::endl;
            break;
        }
        case Opcode::FOREIGN_CLASS: std::cout << std::setw(16) << std::left << name << std::right << std::endl; break;
        case Opcode::END_CLASS: std::cout << std::setw(16) << std::left << name << std::right << std::endl; break;
        case Opcode::METHOD_INSTANCE: {
            // int symbol = readShort();
            // std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << symbol << " '"
            //           << vm.methodNames.data[symbol]->value << "'" << std::endl;
            break;
        }
        case Opcode::METHOD_STATIC: {
            // int symbol = readShort();
            // std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << symbol << " '"
            //           << vm.methodNames.data[symbol]->value << "'" << std::endl;
            break;
        }
        case Opcode::END_MODULE:
            std::cout << std::setw(16) << std::left << name << std::right << std::endl;
            break;
        case Opcode::IMPORT_MODULE: {
            int nameIndex = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << nameIndex << " '";
            Debug::dumpValue(fn.getConstants()[nameIndex]);
            std::cout << "'" << std::endl;
            break;
        }
        case Opcode::IMPORT_VARIABLE: {
            int variable = readShort();
            std::cout << std::setw(16) << std::left << name << std::right << " " << std::setw(5) << variable << " '";
            Debug::dumpValue(fn.getConstants()[variable]);
            std::cout << "'" << std::endl;
            break;
        }
        case Opcode::END:
            std::cout << std::setw(16) << std::left << name << std::right << std::endl;
            break;
        default:
            std::cout << "UNKNOWN! [" << static_cast<int>(bytecode[i - 1]) << "]" << std::endl;
            break;
    }
    // Return how many bytes this instruction takes, or -1 if it's an END.
    if (code == Opcode::END) return -1;
    return i - start;
}

SIGIL_CODE void Debug::dumpCode(Interpreter& vm, ObjFn& fn) {
    std::cout << fn.getModuleName() << ": " << fn.name << std::endl;
    int i = 0;
    int lastLine = -1;
    while (i < fn.getCode().size()) {
        int offset = Debug::dumpInstruction(vm, fn, i, &lastLine);
        if (offset == -1) break;
        i += offset;
    }
    std::cout << std::endl;
}

SIGIL_CODE void Debug::dumpStack(ObjFiber& fiber) {
    std::cout << "(fiber " << &fiber << ") ";
    for(Value& slot : fiber.stack) {
        Debug::dumpValue(slot);
        std::cout << " | ";
    }
    std::cout << std::endl;
}

} // namespace 