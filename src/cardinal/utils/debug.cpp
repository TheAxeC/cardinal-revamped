#include <iostream>

#include "debug.h"
#include "opcodes.h"

#include <format>

namespace Cardinal {
    
CRD_CODE void Debug::debugPrintStackTrace(ObjFiber* fiber, ErrorFn errorFn) {
    // Bail if the host doesn't enable printing errors.
    if (errorFn == nullptr) return;
    if (fiber->hasError()) {
        errorFn(LangResult::RUNTIME_ERROR, "", -1, fiber->getError());
    } else {
        errorFn(LangResult::RUNTIME_ERROR, "", -1, "[error object]");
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
        errorFn(LangResult::ERROR_STACK_TRACE, fn->getModuleName(), line, fn->getName());
    }
}

CRD_CODE std::string Debug::dumpObject(Obj* obj) {
    switch (obj->type) {
        case ObjType::CLASS:    return std::format("[class {} {:p}]", ((ObjClass*)obj)->getName(), static_cast<void*>(obj));
        case ObjType::CLOSURE:  return std::format("[closure {:p}]", static_cast<void*>(obj));
        case ObjType::FIBER:    return std::format("[fiber {:p}]", static_cast<void*>(obj));
        case ObjType::FN:       return std::format("[fn {:p}]", static_cast<void*>(obj));
        case ObjType::FOREIGN:  return std::format("[foreign {:p}]", static_cast<void*>(obj));
        case ObjType::INSTANCE: return std::format("[instance {:p}]", static_cast<void*>(obj));
        case ObjType::LIST:     return std::format("[list {:p}]", static_cast<void*>(obj));
        case ObjType::MAP:      return std::format("[map {:p}]", static_cast<void*>(obj));
        case ObjType::MODULE:   return std::format("[module {:p}]", static_cast<void*>(obj));
        case ObjType::RANGE:    return std::format("[range {:p}]", static_cast<void*>(obj));
        case ObjType::STRING:   return std::format("\"{}\"", ((ObjString*)obj)->value());
        case ObjType::UPVALUE:  return std::format("[upvalue {:p}]", static_cast<void*>(obj));
        default:                return std::format("[unknown object {}]", static_cast<int>(obj->type));
    }
}

CRD_CODE std::string Debug::dumpValue(Value value) {
    switch (value.getType()) {
        case ValueType::TAG_FALSE:     return "false";
        case ValueType::TAG_NIL:       return "null";
        case ValueType::TAG_NUM:       return std::format("{:.14g}", value.asNum());
        case ValueType::TAG_TRUE:      return "true";
        case ValueType::TAG_NAN:       return "NaN";
        case ValueType::TAG_OBJ:       return Debug::dumpObject(value.asObj());
        case ValueType::TAG_UNDEFINED: UNREACHABLE();
        case ValueType::TAG_MASK:      UNREACHABLE();
    }
    return "";
}

CRD_CODE std::string Debug::dumpInstruction(Environment* env, ObjFn* fn, int i, int* offset, int* lastLine) {
    int start = i;
    u8* bytecode = fn->getCode().data();
    Opcode code = (Opcode)bytecode[i];
    int line = fn->getLine(i);
    std::string output;
    if (lastLine == nullptr || *lastLine != line) {
        output += std::format("{:4d}:", line);
        if (lastLine != nullptr) *lastLine = line;
    } else output += "     ";
    output += std::format(" {:04d}  ", i++);
    auto readByte = [&]() { return bytecode[i++]; };
    auto readShort = [&]() {
        i += 2;
        return (bytecode[i - 2] << 8) | bytecode[i - 1];
    };
    std::string name = opcodeInfos[(int)code].name;
    OpcodeType type = opcodeInfos[(int)code].type;
    switch (type) {
        case OpcodeType::SIMPLE: output += name + "\n"; break;
        case OpcodeType::BYTE_ARG: output += std::format("{:<16} {:5d}\n", name, readByte()); break;
        case OpcodeType::MODULE_VAR: {
            int slot = readShort();
            output += std::format("{:<16} {:5d} '{}'\n", name, slot, fn->getModule()->getVariableName(slot));
            break;
        }
        case OpcodeType::CALL: {
            int numArgs = bytecode[i - 1] - (u8)Opcode::CALL_0;
            int symbol = readShort();
            output += std::format("{}_{:<11d} {:5d} '{}'\n", name, numArgs, symbol, env->getMethodName(symbol));
            break;
        }
        case OpcodeType::SUPER: {
            int numArgs = bytecode[i - 1] - (u8)Opcode::SUPER_0;
            int symbol = readShort();
            int superclass = readShort();
            output += std::format("{}_{:<10d} {:5d} '{}' {:5d}\n", name, numArgs, symbol, env->getMethodName(symbol), superclass);
            break;
        }
        case OpcodeType::JUMP: {
            int offset = readShort();
            output += std::format("{:<16} {:5d} to {:d}\n", name, offset, (code == Opcode::LOOP ? i - offset : i + offset));
            break;
        }
        case OpcodeType::CLOSURE: {
            int constant = readShort();
            output += std::format("{:<16} {:5d} ", name, constant);
            output += Debug::dumpValue(fn->getConstant(constant));
            output += " ";
            ObjFn* loadedFn = fn->getConstant(constant).as<ObjFn>();
            for (int j = 0; j < loadedFn->getNumUpvalues(); j++) {
                int isLocal = readByte();
                int index = readByte();
                if (j > 0) output += ", ";
                output += (isLocal ? "local" : "upvalue") + std::to_string(index);
            }
            output += "\n";
            break;
        }
        case OpcodeType::CLASS: output += std::format("{:<16} {:5d} fields\n", name, readByte()); break;
        case OpcodeType::METHOD: {
            int symbol = readShort();
            output += std::format("{:<16} {:5d} '{}'\n", name, symbol, env->getMethodName(symbol));
            break;
        }
        case OpcodeType::CONSTANT: {
            int variable = readShort();
            output += std::format("{:<16} {:5d} '{}'\n", name, variable, Debug::dumpValue(fn->getConstant(variable)));
            break;
        }
        default: output += std::format("UNKNOWN! [{}]\n", bytecode[i - 1]); break;
    }
    // Return how many bytes this instruction takes, or -1 if it's an END.
    if (offset == nullptr) return output;
    if (code == Opcode::END) *offset = -1;
    else *offset = i - start;
    return output;
}

CRD_CODE std::string Debug::dumpCode(Environment* env, ObjFn* fn) {
    std::string code = std::format("{}: {}\n", fn->getModuleName().empty() ? "<core>" : fn->getModuleName(), fn->getName());
    int i = 0;
    int lastLine = -1;
    for (;;) {
        int offset = -1;
        code += Debug::dumpInstruction(env, fn, i, &offset, &lastLine);
        if (offset == -1) break;
        i += offset;
    }
    return code + "\n";
}

CRD_CODE std::string Debug::dumpStack(ObjFiber* fiber) {
    std::string stack = std::format("(fiber {:p}) ", static_cast<void*>(fiber));
    for (int i = 0; i < fiber->getFrameCount(); i++) {
        CallFrame& frame = fiber->getFrame(i);
        stack += std::format("  (frame {} - {}) ", i, frame.closure->getFunction()->getName());
        Value* end = (i == fiber->getFrameCount() - 1) ? fiber->getStackTop() : fiber->getFrame(i + 1).stackStart;
        for (Value* slot = frame.stackStart; slot < end; slot++) stack += Debug::dumpValue(*slot) + " | ";
    }
    return stack + "\n";
}
} // namespace Cardinal