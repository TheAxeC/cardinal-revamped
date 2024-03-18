#include "base.h"

#include "validation.h"

#include <ctime>

namespace Cardinal {
CRD_CODE primitiveMap systemMeta[] = {
    {"clock", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL((double)clock() / CLOCKS_PER_SEC);
    }},
    {"gc()", [](PrimitiveInterface* meth, Value* args) -> Value {
        meth->vm->gc.collectGarbage(meth->vm);
        return NULL_VAL;
    }},
    {"writeString_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (meth->writeFn != NULL) meth->writeFn(AS_CSTRING(args[1]));
        return (args[1]);
    }}};

CRD_CODE primitiveFuncList systemMetaFuncs = {
    sizeof(systemMeta) / sizeof(systemMeta[0]),
    systemMeta};

CRD_CODE extern void initialize_core_system(CoreInterface* core) {
    core->setupBaseClass("System", core->empty, systemMetaFuncs, core->empty);
}

CRD_CODE primitiveMap metamMeta[] = {
    {"compile_(_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return NULL_VAL;
        if (!Validation::validateBool(meth, args[2], "isExpression")) return NULL_VAL;
        if (!Validation::validateBool(meth, args[3], "PrintErrors")) return NULL_VAL;
        // Look up the module surrounding the callsite. This is brittle. The -2 walks
        // up the callstack assuming that the meta module has one level of
        // indirection before hitting the user's code. Any change to meta may require
        // this constant to be tweaked.
        ObjFiber* currentFiber = meth->vm->fiber;
        ObjFn* fn = currentFiber->frames[currentFiber->numFrames - 2].closure->fn;
        ObjString* module = fn->module->name;
        ObjClosure* closure = meth->vm->compileSource(module->value, AS_CSTRING(args[1]), AS_BOOL(args[2]), AS_BOOL(args[3]));
        // Return the result. We can't use the public API for this since we have a
        // bare ObjClosure*.
        return (closure == nullptr) ? NULL_VAL : OBJ_VAL(closure);
    }},
    {"getModuleVariables_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        Value moduleValue = meth->vm->modules->get(args[1]);
        if (IS_UNDEFINED(moduleValue)) return NULL_VAL;
        ObjModule* module = AS_MODULE(moduleValue);
        ObjList* names = ObjList::create(meth->vm, module->variableNames.count);
        // Initialize the elements to null in case a collection happens when we
        // allocate the strings below.
        for (int i = 0; i < names->elements.count; i++) names->elements.data[i] = NULL_VAL;
        for (int i = 0; i < names->elements.count; i++) {
            names->elements.data[i] = OBJ_VAL(module->variableNames.data[i]);
        }
        return OBJ_VAL(names);
    }}};

CRD_CODE primitiveFuncList metaMetaFuncs = {
    sizeof(metamMeta) / sizeof(metamMeta[0]),
    metamMeta};

CRD_CODE extern void initialize_core_meta(CoreInterface* core) {
    core->setupBaseClass("Meta", core->empty, metaMetaFuncs, core->empty);
}
} // namespace Cardinal