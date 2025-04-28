#pragma once

#include "value.h"

namespace Cardinal {
class Validation {
public:
    // Validates that [value] is an integer within `[0, count)`. Also allows
    // negative indices which map backwards from the end. Returns the valid positive
    // index value. If invalid, reports an error and returns `u32_max`.
    static u32 validateIndexValue(PrimitiveInterface* vm, u32 count, double value, const char* argName);
                    
    // Validates that the given [arg] is a function. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateFn(PrimitiveInterface* vm, Value arg, const char* argName);

    // Validates that the given [arg] is a Num. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateNum(PrimitiveInterface* vm, Value arg, const char* argName);

    // Validates that the given [arg] is a Bool. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateBool(PrimitiveInterface* vm, Value arg, const char* argName);

    // Validates that [value] is an integer. Returns true if it is. If not, reports
    // an error and returns false.
    static bool validateIntValue(PrimitiveInterface* vm, double value, const char* argName);

    // Validates that the given [arg] is an integer. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateInt(PrimitiveInterface* vm, Value arg, const char* argName);

    // Validates that [arg] is a valid object for use as a map key. Returns true if
    // it is. If not, reports an error and returns false.
    static bool validateKey(PrimitiveInterface* vm, Value arg);

    // Validates that the argument at [argIndex] is an integer within `[0, count)`.
    // Also allows negative indices which map backwards from the end. Returns the
    // valid positive index value. If invalid, reports an error and returns
    // `UINT32_MAX`.
    static u32 validateIndex(PrimitiveInterface* vm, Value arg, u32 count, const char* argName);

    // Validates that the given [arg] is a String. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateString(PrimitiveInterface* vm, Value arg, const char* argName);

    // Given a [range] and the [length] of the object being operated on, determines
    // the series of elements that should be chosen from the underlying object.
    // Handles ranges that count backwards from the end as well as negative ranges.
    //
    // Returns the index from which the range should start or `UINT32_MAX` if the
    // range is invalid. After calling, [length] will be updated with the number of
    // elements in the resulting sequence. [step] will be direction that the range
    // is going: `1` if the range is increasing from the start index or `-1` if the
    // range is decreasing.
    static u32 calculateRange(PrimitiveInterface* vm, ObjRange* range, u32* length, int* step);
};
} // namespace Cardinal