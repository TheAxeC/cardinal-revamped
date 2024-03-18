#include "base.h"

#include "validation.h"

#include <cmath>

namespace Cardinal {
CRD_CODE primitiveMap rangeMethods[] = {
    {"from", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_RANGE(args[0])->from);
    }},
    {"to", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_RANGE(args[0])->to);
    }},
    {"min", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        return NUM_VAL(fmin(range->from, range->to));
    }},
    {"max", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        return NUM_VAL(fmax(range->from, range->to));
    }},
    {"isInclusive", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(AS_RANGE(args[0])->isInclusive);
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        // Special case: empty range.
        if (range->from == range->to && !range->isInclusive) return FALSE_VAL;
        // Start the iteration.
        if (IS_NULL(args[1])) return NUM_VAL(range->from);
        if (!Validation::validateNum(meth, args[1], "Iterator")) return NULL_VAL;
        double iterator = AS_NUM(args[1]);
        // Iterate towards [to] from [from].
        if (range->from < range->to) {
            iterator++;
            if (iterator > range->to) return FALSE_VAL;
        } else {
            iterator--;
            if (iterator < range->to) return FALSE_VAL;
        }
        if (!range->isInclusive && iterator == range->to) return FALSE_VAL;
        return NUM_VAL(iterator);
    }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Assume the iterator is a number so that is the value of the range.
        return (args[1]);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        Value from = ObjString::createNum(meth->vm, range->from);
        meth->vm->pushRoot(AS_OBJ(from));
        Value to = ObjString::createNum(meth->vm, range->to);
        meth->vm->pushRoot(AS_OBJ(to));
        Value result = ObjString::format(meth->vm, "@$@", from,
                                        range->isInclusive ? ".." : "...", to);
        meth->vm->popRoot();
        meth->vm->popRoot();
        return (result);
    }}};

CRD_CODE primitiveFuncList rangeFuncs = {
    sizeof(rangeMethods) / sizeof(rangeMethods[0]),
    rangeMethods};

CRD_CODE extern void initialize_core_range(CoreInterface* core) {
    core->vm->rangeClass = core->setupBaseClass("Range", rangeFuncs, core->empty, core->empty);
}
} // namespace Cardinal