#pragma once

#include "vm/vm.h"

struct primitiveMap {
    const char* name;
    Primitive prim;
};

struct primitiveFuncList {
    int length;
    primitiveMap* list;
};

class CoreInterface {
public:
    CoreInterface(CardinalInterpreter* vm);

    ObjClass* setupBaseClass(const char* name, primitiveFuncList funcs, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs);
    void registerPrimitiveFunc(ObjClass* cls, const char* name, Primitive func, MethodType type = MethodType::METHOD_PRIMITIVE);  
    ObjClass* defineClass(const char* name);
    ObjClass* defineFullClass(ObjClass* cls, const char* name);

    CardinalInterpreter* vm;
    ObjModule* coreModule;
    primitiveFuncList empty = {0, nullptr};
};

void initialize_core_bool(CoreInterface* core);
void initialize_core_fiber(CoreInterface* core);
void initialize_core_fn(CoreInterface* core);
void initialize_core_null(CoreInterface* core);
void initialize_core_num(CoreInterface* core);
void initialize_core_string(CoreInterface* core);
void initialize_core_list(CoreInterface* core);
void initialize_core_map(CoreInterface* core);
void initialize_core_range(CoreInterface* core);
void initialize_core_system(CoreInterface* core);
void initialize_core_meta(CoreInterface* core);