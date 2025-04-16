#pragma once

#include "runtime/vm.h"

namespace Cardinal {

struct primitiveMap {
    const char* name;
    Primitive prim;
};

struct primitiveFuncList {
    int length;
    primitiveMap* list;
};

// This module defines the built-in classes and their primitives methods that
// are implemented directly in C code. Some languages try to implement as much
// of the core module itself in the primary language instead of in the host
// language.
//
// We try to do as much of it in C as possible. Primitive methods
// are always faster than scripting code written, and it minimizes startup time
// since we don't have to parse, compile, and execute scripting code.
//
// There is one limitation, though. Methods written in C cannot call custom ones.
// They can only be the top of the callstack, and immediately return. This
// makes it difficult to have primitive methods that rely on polymorphic
// behavior. For example, `System.print` should call `toString` on its argument,
// including user-defined `toString` methods on user-defined classes.
//
// The core class diagram ends up looking like this, where single lines point
// to a class's superclass, and double lines point to its metaclass:
//
//        .------------------------------------. .====.
//        |                  .---------------. | #    #
//        v                  |               v | v    #
//   .---------.   .-------------------.   .-------.  #
//   | Object  |==>| Object metaclass  |==>| Class |=="
//   '---------'   '-------------------'   '-------'
//        ^                                 ^ ^ ^ ^
//        |                  .--------------' # | #
//        |                  |                # | #
//   .---------.   .-------------------.      # | # -.
//   |  Base   |==>|  Base metaclass   |======" | #  |
//   '---------'   '-------------------'        | #  |
//        ^                                     | #  |
//        |                  .------------------' #  | Example classes
//        |                  |                    #  |
//   .---------.   .-------------------.          #  |
//   | Derived |==>| Derived metaclass |=========="  |
//   '---------'   '-------------------'            -'
 // This module defines the built-in classes and their primitives methods that
// are implemented directly in C code. Some languages try to implement as much
// of the core module itself in the primary language instead of in the host
// language.
class CoreFunctionality {
public:
    CoreFunctionality(Environment* env);
private:
    void setupClassDiagram(ObjModule* coreModule);

    void initialize_core_bool();
    void initialize_core_fiber();
    void initialize_core_fn();
    void initialize_core_null();
    void initialize_core_num();
    ObjClass* initialize_core_string();
    void initialize_core_list();
    void initialize_core_map();
    void initialize_core_range();
    void initialize_core_system();
    void initialize_core_meta();

    ObjClass* setupBaseClass(const char* name, primitiveFuncList funcs, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs);
    void registerPrimitiveFunc(ObjClass* cls, const char* name, Primitive func, MethodType type = MethodType::METHOD_PRIMITIVE);  
    ObjClass* defineClass(const char* name);
    ObjClass* defineFullClass(ObjClass* cls, const char* name);

    Environment* m_env;
    ObjModule* m_coreModule;
    primitiveFuncList m_empty = {0, nullptr};
};

} // namespace Cardinal