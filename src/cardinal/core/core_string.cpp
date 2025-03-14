#include "base.h"

#include "validation.h"

namespace Cardinal {
CRD_CODE primitiveMap stringMetaMethods[] = {
    {"fromCodePoint(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Code point")) return NULL_VAL;
        int codePoint = (int)AS_NUM(args[1]);
        if (codePoint < 0) {
            return meth->setError("Code point cannot be negative.");
        } else if (codePoint > 0x10ffff) {
            return meth->setError("Code point cannot be greater than 0x10ffff.");
        }
        return (ObjString::createFromCodePoint(meth->vm, codePoint));
    }},
    {"fromByte(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Byte")) return NULL_VAL;
        int byte = (int)AS_NUM(args[1]);
        if (byte < 0) {
            return meth->setError("Byte cannot be negative.");
        } else if (byte > 0xff) {
            return meth->setError("Byte cannot be greater than 0xff.");
        }
        return (ObjString::createFromByte(meth->vm, (u8)byte));
    }}};

CRD_CODE primitiveFuncList stringMetaFuncs = {
    sizeof(stringMetaMethods) / sizeof(stringMetaMethods[0]),
    stringMetaMethods};

CRD_CODE primitiveMap stringMethods[] = {
    {"byteAt_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length, "Index");
        if (index == u32_max) return NULL_VAL;
        return NUM_VAL((u8)string->value[index]);
    }},
    {"byteCount_", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_STRING(args[0])->length);
    }},
    {"codePointAt_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length, "Index");
        if (index == u32_max) return NULL_VAL;
        // If we are in the middle of a UTF-8 sequence, indicate that.
        const u8* bytes = (u8*)string->value;
        if ((bytes[index] & 0xc0) == 0x80) return NUM_VAL(-1);
        // Decode the UTF-8 sequence.
        return NUM_VAL(UTF8Coder::decode((u8*)string->value + index,
                                        string->length - index));
    }},
    {"contains(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        return BOOL_VAL(string->find(search, 0) != u32_max);
    }},
    {"endsWith(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        // Edge case: If the search string is longer then return false right away.
        if (search->length > string->length) return FALSE_VAL;
        return BOOL_VAL(memcmp(string->value + string->length - search->length,
                                search->value, search->length) == 0);
    }},
    {"indexOf(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        u32 index = string->find(search, 0);
        return NUM_VAL(index == u32_max ? -1 : (int)index);
    }},
    {"indexOf(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        u32 start = Validation::validateIndex(meth, args[2], string->length, "Start");
        if (start == u32_max) return NULL_VAL;
        u32 index = string->find(search, start);
        return NUM_VAL(index == u32_max ? -1 : (int)index);
    }},
    {"hash", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        if (string->hash == 0) {
            string->hashString();
        }
        return NUM_VAL(string->hash);

    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        // If we're starting the iteration, return the first index.
        if (IS_NULL(args[1])) {
            if (string->length == 0) return FALSE_VAL;
            return NUM_VAL(0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
        if (AS_NUM(args[1]) < 0) return FALSE_VAL;
        u32 index = (u32)AS_NUM(args[1]);
        // Advance to the beginning of the next UTF-8 sequence.
        do {
            index++;
            if (index >= string->length) return FALSE_VAL;
        } while ((string->value[index] & 0xc0) == 0x80);
        return NUM_VAL(index);
    }},
    {"iterateByte_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        // If we're starting the iteration, return the first index.
        if (IS_NULL(args[1])) {
            if (string->length == 0) return FALSE_VAL;
            return NUM_VAL(0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
        if (AS_NUM(args[1]) < 0) return FALSE_VAL;
        u32 index = (u32)AS_NUM(args[1]);
        // Advance to the next byte.
        index++;
        if (index >= string->length) return FALSE_VAL;
        return NUM_VAL(index);
    }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length, "Iterator");
        if (index == u32_max) return NULL_VAL;
        return (string->createCodePointAt(meth->vm, index));
    }},
    {"startsWith(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        // Edge case: If the search string is longer then return false right away.
        if (search->length > string->length) return FALSE_VAL;
        return BOOL_VAL(memcmp(string->value, search->value, search->length) == 0);
    }},
    {"+(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Right operand")) return NULL_VAL;
        return (ObjString::format(meth->vm, "@@", args[0], args[1]));
    }},
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        if (IS_NUM(args[1])) {
            int index = Validation::validateIndex(meth, args[1], string->length, "Subscript");
            if (index == -1) return NULL_VAL;
            return (string->createCodePointAt(meth->vm, index));
        }
        if (!IS_RANGE(args[1])) {
            return meth->setError("Subscript must be a number or a range.");
        }
        int step;
        u32 count = string->length;
        int start = Validation::calculateRange(meth, AS_RANGE(args[1]), &count, &step);
        if (start == -1) return NULL_VAL;
        return (string->createFromRange(meth->vm, start, count, step));
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (args[0]);
    }}};

CRD_CODE primitiveFuncList stringFuncs = {
    sizeof(stringMethods) / sizeof(stringMethods[0]),
    stringMethods};

CRD_CODE extern void initialize_core_string(CoreInterface* core) {
    core->vm->stringClass = core->setupBaseClass("String", stringFuncs, stringMetaFuncs, core->empty);
}
}  // namespace Cardinal