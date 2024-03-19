#include "base.h"

#include "validation.h"

#include <cctype>
#include <cerrno>
#include <cfloat>
#include <cmath>

namespace Cardinal {
CRD_CODE primitiveMap numMetaMethods[] = {
    {"fromString(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[1]);
        // Corner case: Can't parse an empty string.
        if (string->length == 0) return NULL_VAL;
        errno = 0;
        char* end;
        double number = strtod(string->value, &end);
        // Skip past any trailing whitespace.
        while (*end != '\0' && isspace((unsigned char)*end)) end++;
        if (errno == ERANGE) return meth->setError("Number literal is too large.");
        // We must have consumed the entire string. Otherwise, it contains non-number
        // characters and we can't parse it.
        if (end < string->value + string->length) return NULL_VAL;
        return NUM_VAL(number);
    }},
    {"infinity", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(INFINITY); }},
    {"nan", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(ValueUtils::doubleFromBits((u64)0x7FF8000000000000)); }}, // Max bits: 0x7FFFFFFFFFFFFFFF
    {"pi", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(3.14159265358979323846264338327950288); }},
    {"tau", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(6.28318530717958647692528676655900577); }},
    {"largest", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(DBL_MAX); }},
    {"smallest", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(DBL_MIN); }},
    {"maxSafeInteger", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(9007199254740991.0); }},
    {"minSafeInteger", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(-9007199254740991.0); }}
};

#define DEF_NUM_INFIX(name, op, type)                                 \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {                                       \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL; \
        return type(AS_NUM(args[0]) op AS_NUM(args[1]));            \
    }},

// Defines a primitive on Num that call infix bitwise [op].
#define DEF_NUM_BITWISE(name, op)                                     \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {                                \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL; \
        u32 left = (u32)AS_NUM(args[0]);                              \
        u32 right = (u32)AS_NUM(args[1]);                             \
        return NUM_VAL(left op right);                                    \
    }},

// Defines a primitive method on Num that returns the result of [fn].
#define DEF_NUM_FN(name, fn)             \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {          \
        return NUM_VAL(fn(AS_NUM(args[0]))); \
    }},

CRD_CODE primitiveMap numMethods[] = {
    // Defines a primitive on Num that calls infix [op] and returns [type].
    DEF_NUM_INFIX("-(_)", -, NUM_VAL)
    DEF_NUM_INFIX("+(_)", +, NUM_VAL)
    DEF_NUM_INFIX("*(_)", *, NUM_VAL)
    DEF_NUM_INFIX("/(_)", /, NUM_VAL)
    DEF_NUM_INFIX("<(_)", <, BOOL_VAL)
    DEF_NUM_INFIX(">(_)", >, BOOL_VAL)
    DEF_NUM_INFIX("<=(_)", <=, BOOL_VAL)
    DEF_NUM_INFIX(">=(_)", >=, BOOL_VAL)

    DEF_NUM_BITWISE("&(_)", &)
    DEF_NUM_BITWISE("|(_)", |)
    DEF_NUM_BITWISE("^(_)", ^)
    DEF_NUM_BITWISE("<<(_)", <<)
    DEF_NUM_BITWISE(">>(_)", >>)

    DEF_NUM_FN("abs", fabs)
    DEF_NUM_FN("acos", acos)
    DEF_NUM_FN("asin", asin)
    DEF_NUM_FN("atan", atan)
    DEF_NUM_FN("cbrt", cbrt)
    DEF_NUM_FN("ceil", ceil)
    DEF_NUM_FN("cos", cos)
    DEF_NUM_FN("floor", floor)
    DEF_NUM_FN("-", -)
    DEF_NUM_FN("round", round)
    DEF_NUM_FN("sin", sin)
    DEF_NUM_FN("sqrt", sqrt)
    DEF_NUM_FN("tan", tan)
    DEF_NUM_FN("log", log)
    DEF_NUM_FN("log2", log2)
    DEF_NUM_FN("exp", exp)

    {"%(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL;
        return NUM_VAL(fmod(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"atan(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "x value")) return NULL_VAL;
        return NUM_VAL(atan2(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"==(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!IS_NUM(args[1])) return FALSE_VAL;
        return BOOL_VAL(AS_NUM(args[0]) == AS_NUM(args[1]));
    }},
    {"!=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!IS_NUM(args[1])) return TRUE_VAL;
        return BOOL_VAL(AS_NUM(args[0]) != AS_NUM(args[1]));
    }},
    {"~", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Bitwise operators always work on 32-bit unsigned ints.
        return NUM_VAL(~(u32)AS_NUM(args[0]));
    }},
    {"..(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return NULL_VAL;
        double from = AS_NUM(args[0]);
        double to = AS_NUM(args[1]);
        return (OBJ_VAL(ObjRange::create(meth->vm, from, to, true)));
    }},
    {"...(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return NULL_VAL;
        double from = AS_NUM(args[0]);
        double to = AS_NUM(args[1]);
        return (OBJ_VAL(ObjRange::create(meth->vm, from, to, false)));
    }},
    {"min(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double other = AS_NUM(args[1]);
        return NUM_VAL(value <= other ? value : other);
    }},
    {"max(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double other = AS_NUM(args[1]);
        return NUM_VAL(value > other ? value : other);
    }},
    {"clamp(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Min value")) return NULL_VAL;
        if (!Validation::validateNum(meth, args[2], "Max value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double min = AS_NUM(args[1]);
        double max = AS_NUM(args[2]);
        double result = (value < min) ? min : ((value > max) ? max : value);
        return NUM_VAL(result);
    }},
    {"pow(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Power value")) return NULL_VAL;
        return NUM_VAL(pow(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"fraction", [](PrimitiveInterface* meth, Value* args) -> Value {
        double unused;
        return NUM_VAL(modf(AS_NUM(args[0]), &unused));
    }},
    {"isInfinity", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(std::isinf(AS_NUM(args[0])));
    }},
    {"isInteger", [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = AS_NUM(args[0]);
        if (std::isnan(value) || std::isinf(value)) return FALSE_VAL;
        return BOOL_VAL(trunc(value) == value);
    }},
    {"isNan", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(std::isnan(AS_NUM(args[0])));
    }},
    {"sign", [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = AS_NUM(args[0]);
        if (value > 0) {
            return NUM_VAL(1);
        } else if (value < 0) {
            return NUM_VAL(-1);
        } else {
            return NUM_VAL(0);
        }
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (ObjString::createNum(meth->vm, AS_NUM(args[0])));
    }},
    {"truncate", [](PrimitiveInterface* meth, Value* args) -> Value {
        double integer;
        modf(AS_NUM(args[0]), &integer);
        return NUM_VAL(integer);
    }}
};

CRD_CODE primitiveFuncList numFuncs = {
    sizeof(numMethods) / sizeof(numMethods[0]),
    numMethods};

CRD_CODE primitiveFuncList numMetaFuncs = {
    sizeof(numMetaMethods) / sizeof(numMetaMethods[0]),
    numMetaMethods};

CRD_CODE extern void initialize_core_num(CoreInterface* core) {
    core->vm->numClass = core->setupBaseClass("Num", numFuncs, numMetaFuncs, core->empty);
}
} // namespace Cardinal