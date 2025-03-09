#include <cstdio>

#include "debug.h"
#include "opcodes.h"

namespace Cardinal {
    
CRD_CODE void Debug::debugPrintStackTrace(CardinalInterpreter* vm) {
    // Bail if the host doesn't enable printing errors.
    if (vm->config.errorFn == nullptr) return;
    ObjFiber* fiber = vm->fiber;
    if (IS_STRING(fiber->error)) {
        vm->config.errorFn(LangResult::RUNTIME_ERROR,
                          nullptr, -1, AS_CSTRING(fiber->error));
    } else {
        vm->config.errorFn(LangResult::RUNTIME_ERROR,
                          nullptr, -1, "[error object]");
    }
    for (int i = fiber->numFrames - 1; i >= 0; i--) {
        CallFrame* frame = &fiber->frames[i];
        ObjFn* fn = frame->closure->fn;
        // Skip over stub functions for calling methods from the C API.
        if (fn->module == nullptr) continue;
        // The built-in core module has no name. We explicitly omit it from stack
        // traces since we don't want to highlight to a user the implementation
        // detail of what part of the core module is written in C and what is Custom.
        if (fn->module->name == nullptr) continue;
        // -1 because IP has advanced past the instruction that it just executed.
        int line = fn->debug->sourceLines.data[frame->ip - fn->code.data - 1];
        vm->config.errorFn(LangResult::ERROR_STACK_TRACE,
                          fn->module->name->value, line,
                          fn->debug->name);
    }
}

CRD_CODE void Debug::dumpObject(Obj* obj) {
  switch (obj->type) {
    case ObjType::OBJ_CLASS:
      printf("[class %s %p]", ((ObjClass*)obj)->name->value, obj);
      break;
    case ObjType::OBJ_CLOSURE: printf("[closure %p]", obj); break;
    case ObjType::OBJ_FIBER: printf("[fiber %p]", obj); break;
    case ObjType::OBJ_FN: printf("[fn %p]", obj); break;
    case ObjType::OBJ_FOREIGN: printf("[foreign %p]", obj); break;
    case ObjType::OBJ_INSTANCE: printf("[instance %p]", obj); break;
    case ObjType::OBJ_LIST: printf("[list %p]", obj); break;
    case ObjType::OBJ_MAP: printf("[map %p]", obj); break;
    case ObjType::OBJ_MODULE: printf("[module %p]", obj); break;
    case ObjType::OBJ_RANGE: printf("[range %p]", obj); break;
    case ObjType::OBJ_STRING: printf("%s", ((ObjString*)obj)->value); break;
    case ObjType::OBJ_UPVALUE: printf("[upvalue %p]", obj); break;
    default: printf("[unknown object %d]", static_cast<int>(obj->type)); break;
  }
}

CRD_CODE void Debug::dumpValue(Value value) {
#if NAN_TAGGING
    if (IS_NUM(value)) {
        printf("%.14g", AS_NUM(value));
    } else if (IS_OBJ(value)) {
        Debug::dumpObject(AS_OBJ(value));
    } else {
        switch (GET_TAG(value)) {
            case TAG_FALSE:     printf("false"); break;
            case TAG_NAN:       printf("NaN"); break;
            case TAG_NULL:      printf("null"); break;
            case TAG_TRUE:      printf("true"); break;
            case TAG_UNDEFINED: UNREACHABLE();
        }
    }
#else
  switch (value.type) {
    case VAL_FALSE:     printf("false"); break;
    case VAL_NULL:      printf("null"); break;
    case VAL_NUM:       printf("%.14g", AS_NUM(value)); break;
    case VAL_TRUE:      printf("true"); break;
    case VAL_OBJ:       Debug::dumpObject(AS_OBJ(value)); break;
    case VAL_UNDEFINED: UNREACHABLE();
  }
#endif
}

CRD_CODE int Debug::dumpInstruction(CardinalInterpreter* vm, ObjFn* fn, int i, int* lastLine) {
  int start = i;
  u8* bytecode = fn->code.data;
  Opcode code = (Opcode)bytecode[i];
  int line = fn->debug->sourceLines.data[i];
  if (lastLine == nullptr || *lastLine != line) {
      printf("%4d:", line);
      if (lastLine != nullptr) *lastLine = line;
  } else printf("     ");
  printf(" %04d  ", i++);
  #define READ_BYTE() (bytecode[i++])
  #define READ_SHORT() (i += 2, (bytecode[i - 2] << 8) | bytecode[i - 1])
  #define BYTE_INSTRUCTION(name)                                               \
      printf("%-16s %5d\n", name, READ_BYTE());                                \
      break
  switch (code) {
    case Opcode::CONSTANT: {
      int constant = READ_SHORT();
      printf("%-16s %5d '", "CONSTANT", constant);
      Debug::dumpValue(fn->constants.data[constant]);
      printf("'\n");
      break;
    }
    case Opcode::NIL:  printf("NULL\n"); break;
    case Opcode::FALSE: printf("FALSE\n"); break;
    case Opcode::TRUE:  printf("TRUE\n"); break;
    case Opcode::LOAD_LOCAL_0: printf("LOAD_LOCAL_0\n"); break;
    case Opcode::LOAD_LOCAL_1: printf("LOAD_LOCAL_1\n"); break;
    case Opcode::LOAD_LOCAL_2: printf("LOAD_LOCAL_2\n"); break;
    case Opcode::LOAD_LOCAL_3: printf("LOAD_LOCAL_3\n"); break;
    case Opcode::LOAD_LOCAL_4: printf("LOAD_LOCAL_4\n"); break;
    case Opcode::LOAD_LOCAL_5: printf("LOAD_LOCAL_5\n"); break;
    case Opcode::LOAD_LOCAL_6: printf("LOAD_LOCAL_6\n"); break;
    case Opcode::LOAD_LOCAL_7: printf("LOAD_LOCAL_7\n"); break;
    case Opcode::LOAD_LOCAL_8: printf("LOAD_LOCAL_8\n"); break;

    case Opcode::LOAD_LOCAL: BYTE_INSTRUCTION("LOAD_LOCAL");
    case Opcode::STORE_LOCAL: BYTE_INSTRUCTION("STORE_LOCAL");
    case Opcode::LOAD_UPVALUE: BYTE_INSTRUCTION("LOAD_UPVALUE");
    case Opcode::STORE_UPVALUE: BYTE_INSTRUCTION("STORE_UPVALUE");
    case Opcode::LOAD_MODULE_VAR: {
      int slot = READ_SHORT();
      printf("%-16s %5d '%s'\n", "LOAD_MODULE_VAR", slot,
            fn->module->variableNames.data[slot]->value);
      break;
    }
    case Opcode::STORE_MODULE_VAR: {
      int slot = READ_SHORT();
      printf("%-16s %5d '%s'\n", "STORE_MODULE_VAR", slot,
            fn->module->variableNames.data[slot]->value);
      break;
    }
    case Opcode::LOAD_FIELD_THIS: BYTE_INSTRUCTION("LOAD_FIELD_THIS");
    case Opcode::STORE_FIELD_THIS: BYTE_INSTRUCTION("STORE_FIELD_THIS");
    case Opcode::LOAD_FIELD: BYTE_INSTRUCTION("LOAD_FIELD");
    case Opcode::STORE_FIELD: BYTE_INSTRUCTION("STORE_FIELD");
    case Opcode::POP: printf("POP\n"); break;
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
      printf("CALL_%-11d %5d '%s'\n", numArgs, symbol,
            vm->methodNames.data[symbol]->value);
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
      printf("SUPER_%-10d %5d '%s' %5d\n", numArgs, symbol,
            vm->methodNames.data[symbol]->value, superclass);
      break;
    }
    case Opcode::JUMP: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "JUMP", offset, i + offset);
      break;
    }
    case Opcode::LOOP: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "LOOP", offset, i - offset);
      break;
    }
    case Opcode::JUMP_IF: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "JUMP_IF", offset, i + offset);
      break;
    }
    case Opcode::AND: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "AND", offset, i + offset);
      break;
    }
    case Opcode::OR: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "OR", offset, i + offset);
      break;
    }
    case Opcode::CLOSE_UPVALUE: printf("CLOSE_UPVALUE\n"); break;
    case Opcode::RETURN:        printf("RETURN\n"); break;
    case Opcode::CLOSURE: {
      int constant = READ_SHORT();
      printf("%-16s %5d ", "CLOSURE", constant);
      Debug::dumpValue(fn->constants.data[constant]);
      printf(" ");
      ObjFn* loadedFn = AS_FN(fn->constants.data[constant]);
      for (int j = 0; j < loadedFn->numUpvalues; j++) {
        int isLocal = READ_BYTE();
        int index = READ_BYTE();
        if (j > 0) printf(", ");
        printf("%s %d", isLocal ? "local" : "upvalue", index);
      }
      printf("\n");
      break;
    }
    case Opcode::CONSTRUCT:         printf("CONSTRUCT\n"); break;
    case Opcode::FOREIGN_CONSTRUCT: printf("FOREIGN_CONSTRUCT\n"); break;
    case Opcode::CLASS: {
      int numFields = READ_BYTE();
      printf("%-16s %5d fields\n", "CLASS", numFields);
      break;
    }
    case Opcode::FOREIGN_CLASS: printf("FOREIGN_CLASS\n"); break;
    case Opcode::END_CLASS: printf("END_CLASS\n"); break;
    case Opcode::METHOD_INSTANCE: {
      int symbol = READ_SHORT();
      printf("%-16s %5d '%s'\n", "METHOD_INSTANCE", symbol,
            vm->methodNames.data[symbol]->value);
      break;
    }
    case Opcode::METHOD_STATIC: {
      int symbol = READ_SHORT();
      printf("%-16s %5d '%s'\n", "METHOD_STATIC", symbol,
            vm->methodNames.data[symbol]->value);
      break;
    }
    case Opcode::END_MODULE:
      printf("END_MODULE\n");
      break;
    case Opcode::IMPORT_MODULE: {
      int name = READ_SHORT();
      printf("%-16s %5d '", "IMPORT_MODULE", name);
      Debug::dumpValue(fn->constants.data[name]);
      printf("'\n");
      break;
    }
    case Opcode::IMPORT_VARIABLE: {
      int variable = READ_SHORT();
      printf("%-16s %5d '", "IMPORT_VARIABLE", variable);
      Debug::dumpValue(fn->constants.data[variable]);
      printf("'\n");
      break;
    }
    case Opcode::END:
      printf("END\n");
      break;
    default:
      printf("UKNOWN! [%d]\n", bytecode[i - 1]);
      break;
  }
  // Return how many bytes this instruction takes, or -1 if it's an END.
  if (code == Opcode::END) return -1;
  return i - start;
  #undef READ_BYTE
  #undef READ_SHORT
}

CRD_CODE void Debug::dumpCode(CardinalInterpreter* vm, ObjFn* fn) {
    printf("%s: %s\n",
          fn->module->name == nullptr ? "<core>" : fn->module->name->value,
          fn->debug->name);
    int i = 0;
    int lastLine = -1;
    for (;;) {
        int offset = Debug::dumpInstruction(vm, fn, i, &lastLine);
        if (offset == -1) break;
        i += offset;
    }
    printf("\n");
}

CRD_CODE void Debug::dumpStack(ObjFiber* fiber) {
    printf("(fiber %p) ", fiber);
    for (Value* slot = fiber->stack; slot < fiber->stackTop; slot++) {
        Debug::dumpValue(*slot);
        printf(" | ");
    }
    printf("\n");
}
} // namespace Cardinal