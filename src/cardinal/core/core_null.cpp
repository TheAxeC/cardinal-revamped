#include "base.h"

#include "validation.h"

primitiveMap nullMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
         return (TRUE_VAL);
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         return (CONST_STRING(meth->vm, "null"));
     }}};

primitiveFuncList nullFuncs = {
    sizeof(nullMethods) / sizeof(nullMethods[0]),
    nullMethods};

inline void initialize_core_null(CoreInterface* core) {
    core->vm->nullClass = core->setupBaseClass("Null", nullFuncs, core->empty, core->empty);
}