#include "base.h"

#include "validation.h"

namespace Cardinal {
CRD_CODE primitiveMap nullMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (TRUE_VAL);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (CONST_STRING(meth->vm, "null"));
    }}};

CRD_CODE primitiveFuncList nullFuncs = {
    sizeof(nullMethods) / sizeof(nullMethods[0]),
    nullMethods};

CRD_CODE extern void initialize_core_null(CoreInterface* core) {
    core->vm->nullClass = core->setupBaseClass("Null", nullFuncs, core->empty, core->empty);
}
} // namespace Cardinal