#include <cmath>

#include "validation.h"

namespace Cardinal {
// Validates that [value] is an integer within `[0, count)`. Also allows
// negative indices which map backwards from the end. Returns the valid positive
// index value. If invalid, reports an error and returns `u32_max`.
CRD_CODE u32 Validation::validateIndexValue(PrimitiveInterface* vm, u32 count, 
                                double value, const char* argName) {
    if (!Validation::validateIntValue(vm, value, argName)) return u32_max;
    // Negative indices count from the end.
    if (value < 0) value = count + value;
    // Check bounds.
    if (value >= 0 && value < count) return (u32)value;
    vm->setErrorFormat(std::string(argName) + " out of bounds.");
    return u32_max;
}

CRD_CODE bool Validation::validateFn(PrimitiveInterface* vm, Value arg, const char* argName) {
    if (IS_CLOSURE(arg)) return true;
    vm->setErrorFormat(std::string(argName) + " must be a function.");
    return false;
}

CRD_CODE bool Validation::validateNum(PrimitiveInterface* vm, Value arg, const char* argName) {
    if (IS_NUM(arg)) return true;
    vm->setErrorFormat(std::string(argName) + " must be a number.");
    return false;
}

CRD_CODE bool Validation::validateBool(PrimitiveInterface* vm, Value arg, const char* argName) {
    if (IS_BOOL(arg)) return true;
    vm->setErrorFormat(std::string(argName) + " must be a bool.");
    return false;
}

CRD_CODE bool Validation::validateIntValue(PrimitiveInterface* vm, double value, const char* argName) {
    if (trunc(value) == value) return true;
    vm->setErrorFormat(std::string(argName) + " must be an integer.");
    return false;
}

CRD_CODE bool Validation::validateInt(PrimitiveInterface* meth, Value arg, const char* argName) {
    // Make sure it's a number first.
    if (!Validation::Validation::validateNum(meth, arg, argName)) return false;
    return Validation::validateIntValue(meth, AS_NUM(arg), argName);
}

CRD_CODE bool Validation::validateKey(PrimitiveInterface* vm, Value arg) {
    if (ObjMap::isValidKey(arg)) return true;
    vm->setError("Key must be a value type.");
    return false;
}

CRD_CODE u32 Validation::validateIndex(PrimitiveInterface* meth, Value arg, u32 count,
                  const char* argName) {
    if (!Validation::Validation::validateNum(meth, arg, argName)) return u32_max;
    return Validation::validateIndexValue(meth, count, AS_NUM(arg), argName);
}

CRD_CODE bool Validation::validateString(PrimitiveInterface* vm, Value arg, const char* argName) {
    if (IS_STRING(arg)) return true;
    vm->setErrorFormat(std::string(argName) + " must be a string.");
    return false;
}

CRD_CODE u32 Validation::calculateRange(PrimitiveInterface* vm, ObjRange* range, u32* length, int* step) {
    *step = 0;
    // Edge case: an empty range is allowed at the end of a sequence. This way,
    // list[0..-1] and list[0...list.count] can be used to copy a list even when
    // empty.
    if (range->getFrom() == *length &&
        range->getTo() == (range->isInclusive() ? -1.0 : (double)*length)) {
        *length = 0;
        return 0;
    }
    u32 from = Validation::validateIndexValue(vm, *length, range->getFrom(), "Range start");
    if (from == u32_max) return u32_max;
    // Bounds check the end manually to handle exclusive ranges.
    double value = range->getTo();
    if (!Validation::validateIntValue(vm, value, "Range end")) return u32_max;
    // Negative indices count from the end.
    if (value < 0) value = *length + value;
    // Convert the exclusive range to an inclusive one.
    if (!range->isInclusive()) {
        // An exclusive range with the same start and end points is empty.
        if (value == from) {
            *length = 0;
            return from;
        }
        // Shift the endpoint to make it inclusive, handling both increasing and
        // decreasing ranges.
        value += value >= from ? -1 : 1;
    }
    // Check bounds.
    if (value < 0 || value >= *length) {
        vm->setError("Range end out of bounds.");
        return u32_max;
    }
    u32 to = (u32)value;
    *length = abs((int)(from - to)) + 1;
    *step = from < to ? 1 : -1;
    return from;
}
} // namespace Cardinal