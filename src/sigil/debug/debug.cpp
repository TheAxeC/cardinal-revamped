#include "debug.h"

#include "sigil.h"
#include "opcode.h"
#include "value.h"

#include <iostream>
#include <iomanip>

namespace Sigil {

SIGIL_CODE void Debug::debugPrintStackTrace(Interpreter& vm) {
    // // Bail if the host doesn't enable printing errors.
    // if (vm->config.errorFn == nullptr) return;
    // ObjFiber* fiber = vm->fiber;
    // if (IS_STRING(fiber->error)) {
    //     vm->config.errorFn(LangResult::RUNTIME_ERROR,
    //                       nullptr, -1, AS_CSTRING(fiber->error));
    // } else {
    //     vm->config.errorFn(LangResult::RUNTIME_ERROR,
    //                       nullptr, -1, "[error object]");
    // }
    // for (int i = fiber->numFrames - 1; i >= 0; i--) {
    //     CallFrame* frame = &fiber->frames[i];
    //     ObjFn* fn = frame->closure->fn;
    //     // Skip over stub functions for calling methods from the C API.
    //     if (fn->module == nullptr) continue;
    //     // The built-in core module has no name. We explicitly omit it from stack
    //     // traces since we don't want to highlight to a user the implementation
    //     // detail of what part of the core module is written in C and what is Custom.
    //     if (fn->module->name == nullptr) continue;
    //     // -1 because IP has advanced past the instruction that it just executed.
    //     int line = fn->debug->sourceLines.data[frame->ip - fn->code.data - 1];
    //     vm->config.errorFn(LangResult::ERROR_STACK_TRACE,
    //                       fn->module->name->value, line,
    //                       fn->debug->name);
    // }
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
        case ValueType::TAG_NULL:      std::cout << "null"; break;
        case ValueType::TAG_FALSE:     std::cout << "false"; break;
        case ValueType::TAG_TRUE:      std::cout << "true"; break;
        case ValueType::TAG_UNDEFINED: UNREACHABLE();
        case ValueType::TAG_NUM:       std::cout << std::setprecision(14) << value.asNum(); break;
        case ValueType::TAG_OBJ:       Debug::dumpObject(value.asObj()); break;
        default:            UNREACHABLE();
    }
}

SIGIL_CODE int Debug::dumpInstruction(Interpreter& vm, ObjFn& fn, int i, int* lastLine) {
//   int start = i;
//   u8* bytecode = fn->code.data;
//   Code code = (Code)bytecode[i];
//   int line = fn->debug->sourceLines.data[i];
//   if (lastLine == nullptr || *lastLine != line) {
//       printf("%4d:", line);
//       if (lastLine != nullptr) *lastLine = line;
//   } else printf("     ");
//   printf(" %04d  ", i++);
//   #define READ_BYTE() (bytecode[i++])
//   #define READ_SHORT() (i += 2, (bytecode[i - 2] << 8) | bytecode[i - 1])
//   #define BYTE_INSTRUCTION(name)                                               \
//       printf("%-16s %5d\n", name, READ_BYTE());                                \
//       break
//   switch (code) {
//     case CODE_CONSTANT: {
//       int constant = READ_SHORT();
//       printf("%-16s %5d '", "CONSTANT", constant);
//       Debug::dumpValue(fn->constants.data[constant]);
//       printf("'\n");
//       break;
//     }
//     case CODE_NULL:  printf("NULL\n"); break;
//     case CODE_FALSE: printf("FALSE\n"); break;
//     case CODE_TRUE:  printf("TRUE\n"); break;
//     case CODE_LOAD_LOCAL_0: printf("LOAD_LOCAL_0\n"); break;
//     case CODE_LOAD_LOCAL_1: printf("LOAD_LOCAL_1\n"); break;
//     case CODE_LOAD_LOCAL_2: printf("LOAD_LOCAL_2\n"); break;
//     case CODE_LOAD_LOCAL_3: printf("LOAD_LOCAL_3\n"); break;
//     case CODE_LOAD_LOCAL_4: printf("LOAD_LOCAL_4\n"); break;
//     case CODE_LOAD_LOCAL_5: printf("LOAD_LOCAL_5\n"); break;
//     case CODE_LOAD_LOCAL_6: printf("LOAD_LOCAL_6\n"); break;
//     case CODE_LOAD_LOCAL_7: printf("LOAD_LOCAL_7\n"); break;
//     case CODE_LOAD_LOCAL_8: printf("LOAD_LOCAL_8\n"); break;

//     case CODE_LOAD_LOCAL: BYTE_INSTRUCTION("LOAD_LOCAL");
//     case CODE_STORE_LOCAL: BYTE_INSTRUCTION("STORE_LOCAL");
//     case CODE_LOAD_UPVALUE: BYTE_INSTRUCTION("LOAD_UPVALUE");
//     case CODE_STORE_UPVALUE: BYTE_INSTRUCTION("STORE_UPVALUE");
//     case CODE_LOAD_MODULE_VAR: {
//       int slot = READ_SHORT();
//       printf("%-16s %5d '%s'\n", "LOAD_MODULE_VAR", slot,
//             fn->module->variableNames.data[slot]->value);
//       break;
//     }
//     case CODE_STORE_MODULE_VAR: {
//       int slot = READ_SHORT();
//       printf("%-16s %5d '%s'\n", "STORE_MODULE_VAR", slot,
//             fn->module->variableNames.data[slot]->value);
//       break;
//     }
//     case CODE_LOAD_FIELD_THIS: BYTE_INSTRUCTION("LOAD_FIELD_THIS");
//     case CODE_STORE_FIELD_THIS: BYTE_INSTRUCTION("STORE_FIELD_THIS");
//     case CODE_LOAD_FIELD: BYTE_INSTRUCTION("LOAD_FIELD");
//     case CODE_STORE_FIELD: BYTE_INSTRUCTION("STORE_FIELD");
//     case CODE_POP: printf("POP\n"); break;
//     case CODE_CALL_0:
//     case CODE_CALL_1:
//     case CODE_CALL_2:
//     case CODE_CALL_3:
//     case CODE_CALL_4:
//     case CODE_CALL_5:
//     case CODE_CALL_6:
//     case CODE_CALL_7:
//     case CODE_CALL_8:
//     case CODE_CALL_9:
//     case CODE_CALL_10:
//     case CODE_CALL_11:
//     case CODE_CALL_12:
//     case CODE_CALL_13:
//     case CODE_CALL_14:
//     case CODE_CALL_15:
//     case CODE_CALL_16: {
//       int numArgs = bytecode[i - 1] - CODE_CALL_0;
//       int symbol = READ_SHORT();
//       printf("CALL_%-11d %5d '%s'\n", numArgs, symbol,
//             vm->methodNames.data[symbol]->value);
//       break;
//     }
//     case CODE_SUPER_0:
//     case CODE_SUPER_1:
//     case CODE_SUPER_2:
//     case CODE_SUPER_3:
//     case CODE_SUPER_4:
//     case CODE_SUPER_5:
//     case CODE_SUPER_6:
//     case CODE_SUPER_7:
//     case CODE_SUPER_8:
//     case CODE_SUPER_9:
//     case CODE_SUPER_10:
//     case CODE_SUPER_11:
//     case CODE_SUPER_12:
//     case CODE_SUPER_13:
//     case CODE_SUPER_14:
//     case CODE_SUPER_15:
//     case CODE_SUPER_16: {
//       int numArgs = bytecode[i - 1] - CODE_SUPER_0;
//       int symbol = READ_SHORT();
//       int superclass = READ_SHORT();
//       printf("SUPER_%-10d %5d '%s' %5d\n", numArgs, symbol,
//             vm->methodNames.data[symbol]->value, superclass);
//       break;
//     }
//     case CODE_JUMP: {
//       int offset = READ_SHORT();
//       printf("%-16s %5d to %d\n", "JUMP", offset, i + offset);
//       break;
//     }
//     case CODE_LOOP: {
//       int offset = READ_SHORT();
//       printf("%-16s %5d to %d\n", "LOOP", offset, i - offset);
//       break;
//     }
//     case CODE_JUMP_IF: {
//       int offset = READ_SHORT();
//       printf("%-16s %5d to %d\n", "JUMP_IF", offset, i + offset);
//       break;
//     }
//     case CODE_AND: {
//       int offset = READ_SHORT();
//       printf("%-16s %5d to %d\n", "AND", offset, i + offset);
//       break;
//     }
//     case CODE_OR: {
//       int offset = READ_SHORT();
//       printf("%-16s %5d to %d\n", "OR", offset, i + offset);
//       break;
//     }
//     case CODE_CLOSE_UPVALUE: printf("CLOSE_UPVALUE\n"); break;
//     case CODE_RETURN:        printf("RETURN\n"); break;
//     case CODE_CLOSURE: {
//       int constant = READ_SHORT();
//       printf("%-16s %5d ", "CLOSURE", constant);
//       Debug::dumpValue(fn->constants.data[constant]);
//       printf(" ");
//       ObjFn* loadedFn = AS_FN(fn->constants.data[constant]);
//       for (int j = 0; j < loadedFn->numUpvalues; j++) {
//         int isLocal = READ_BYTE();
//         int index = READ_BYTE();
//         if (j > 0) printf(", ");
//         printf("%s %d", isLocal ? "local" : "upvalue", index);
//       }
//       printf("\n");
//       break;
//     }
//     case CODE_CONSTRUCT:         printf("CONSTRUCT\n"); break;
//     case CODE_FOREIGN_CONSTRUCT: printf("FOREIGN_CONSTRUCT\n"); break;
//     case CODE_CLASS: {
//       int numFields = READ_BYTE();
//       printf("%-16s %5d fields\n", "CLASS", numFields);
//       break;
//     }
//     case CODE_FOREIGN_CLASS: printf("FOREIGN_CLASS\n"); break;
//     case CODE_END_CLASS: printf("END_CLASS\n"); break;
//     case CODE_METHOD_INSTANCE: {
//       int symbol = READ_SHORT();
//       printf("%-16s %5d '%s'\n", "METHOD_INSTANCE", symbol,
//             vm->methodNames.data[symbol]->value);
//       break;
//     }
//     case CODE_METHOD_STATIC: {
//       int symbol = READ_SHORT();
//       printf("%-16s %5d '%s'\n", "METHOD_STATIC", symbol,
//             vm->methodNames.data[symbol]->value);
//       break;
//     }
//     case CODE_END_MODULE:
//       printf("END_MODULE\n");
//       break;
//     case CODE_IMPORT_MODULE: {
//       int name = READ_SHORT();
//       printf("%-16s %5d '", "IMPORT_MODULE", name);
//       Debug::dumpValue(fn->constants.data[name]);
//       printf("'\n");
//       break;
//     }
//     case CODE_IMPORT_VARIABLE: {
//       int variable = READ_SHORT();
//       printf("%-16s %5d '", "IMPORT_VARIABLE", variable);
//       Debug::dumpValue(fn->constants.data[variable]);
//       printf("'\n");
//       break;
//     }
//     case CODE_END:
//       printf("END\n");
//       break;
//     default:
//       printf("UKNOWN! [%d]\n", bytecode[i - 1]);
//       break;
//   }
//   // Return how many bytes this instruction takes, or -1 if it's an END.
//   if (code == CODE_END) return -1;
//   return i - start;
//   #undef READ_BYTE
//   #undef READ_SHORT
}

SIGIL_CODE void Debug::dumpCode(Interpreter& vm, ObjFn& fn) {
    std::cout << (fn.module->name) << ": " << fn.name << std::endl;
    int i = 0;
    int lastLine = -1;
    for (;;) {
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