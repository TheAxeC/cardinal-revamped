#include "base.h"

#include "validation.h"

namespace Cardinal {
CRD_CODE primitiveMap boolMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(!AS_BOOL(args[0]));
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (AS_BOOL(args[0])) {
            return CONST_STRING(meth->vm, "true");
        } else {
            return CONST_STRING(meth->vm, "false");
        }
    }}};

CRD_CODE primitiveFuncList boolMethodList = {
    sizeof(boolMethods) / sizeof(boolMethods[0]),
    boolMethods};

CRD_CODE extern void initialize_core_bool(CoreInterface* core) {
    core->vm->boolClass = core->setupBaseClass("Bool", boolMethodList, core->empty, core->empty);
}
}  // namespace Cardinal