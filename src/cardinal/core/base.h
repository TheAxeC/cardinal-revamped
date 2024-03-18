#pragma once

#include "vm/vm.h"

namespace Cardinal {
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

extern void initialize_core_bool(CoreInterface* core);
extern void initialize_core_fiber(CoreInterface* core);
extern void initialize_core_fn(CoreInterface* core);
extern void initialize_core_null(CoreInterface* core);
extern void initialize_core_num(CoreInterface* core);
extern void initialize_core_string(CoreInterface* core);
extern void initialize_core_list(CoreInterface* core);
extern void initialize_core_map(CoreInterface* core);
extern void initialize_core_range(CoreInterface* core);
extern void initialize_core_system(CoreInterface* core);
extern void initialize_core_meta(CoreInterface* core);
} // namespace Cardinal