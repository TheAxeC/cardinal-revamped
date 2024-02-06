#include "base.h"

#include "validation.h"

static Value call_fn(PrimitiveInterface* meth, Value* args, int numArgs) {
    // +1 to include the function itself.
    meth->vm->callFunction(meth->vm->fiber, AS_CLOSURE(args[0]), numArgs + 1);
    meth->status = false;
    return NULL_VAL;
}

primitiveMap fnFuncMethods[] = {
    {"call()", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 0); }},
    {"call(_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 1); }},
    {"call(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 2); }},
    {"call(_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 3); }},
    {"call(_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 4); }},
    {"call(_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 5); }},
    {"call(_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 6); }},
    {"call(_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 7); }},
    {"call(_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 8); }},
    {"call(_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 9); }},
    {"call(_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 10); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 11); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 12); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 13); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 14); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 15); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 16); }}};

primitiveMap fnMetaMethods[] = {
    {"new(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         if (!Validation::validateFn(meth, args[1], "Argument")) return NULL_VAL;
         // The block argument is already a function, so just return it.
         return (args[1]);
     }}};

primitiveMap fnMethods[] = {
    {"arity", [](PrimitiveInterface* meth, Value* args) -> Value {
         return NUM_VAL(AS_CLOSURE(args[0])->fn->arity);
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         return (CONST_STRING(meth->vm, "<fn>"));
     }}};

primitiveFuncList fnFuncs = {
    sizeof(fnMethods) / sizeof(fnMethods[0]),
    fnMethods};

primitiveFuncList fnMetaFuncs = {
    sizeof(fnMetaMethods) / sizeof(fnMetaMethods[0]),
    fnMetaMethods};

primitiveFuncList fnFuncFuncs = {
    sizeof(fnFuncMethods) / sizeof(fnFuncMethods[0]),
    fnFuncMethods};

inline void initialize_core_fn(CoreInterface* core) {
    core->vm->fnClass = core->setupBaseClass("Fn", fnFuncs, fnMetaFuncs, fnFuncFuncs);
}