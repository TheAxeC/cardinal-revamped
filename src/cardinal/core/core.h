#pragma once

#include "value.h"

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
    ObjClass* setupClassDiagram(ObjModule* coreModule);
    ObjClass* setupBaseClass(std::string name, primitiveFuncList funcs, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs);
    void registerPrimitiveFunc(ObjClass* cls, std::string name, Primitive func, MethodType type = MethodType::PRIMITIVE);  
    ObjClass* defineClass(std::string name);
    ObjClass* defineFullClass(ObjClass* cls, std::string name);

    ObjClass* createCoreType(std::string name, ObjClass* superclass, primitiveFuncList funcs, ObjType type, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs);
    ObjClass* initializeCoreType(std::string name, primitiveFuncList funcs, ObjType type, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs);

    Environment* m_env;
    ObjModule* m_coreModule;
    primitiveFuncList m_empty = {0, nullptr};
};

} // namespace Cardinal