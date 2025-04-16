#pragma once

#include "value.h"

namespace Cardinal {

class Interpreter {
public:
    Interpreter(Environment* env): m_env(env) {}

    // The main bytecode interpreter loop. This is where the magic happens. It is
    // also, as you can imagine, highly performance critical.
    LangResult runInterpreter(ObjFiber* fiber);
private:
    // The fiber that is currently running.
    ObjFiber* m_fiber = nullptr;

    // The environment that this interpreter is running in. This is used to
    // access the global state of the VM, including the modules and classes.
    Environment* m_env = nullptr;

    // The most recently imported module. More specifically, the module whose
    // code has most recently finished executing.
    //
    // Not treated like a GC root since the module is already in [modules].
    ObjModule* m_lastModule = nullptr;

    // Verifies that [superclassValue] is a valid object to inherit from. That
    // means it must be a class and cannot be the class of any built-in type.
    // Also validates that it doesn't result in a class with too many fields and
    // the other limitations foreign classes have.
    // If successful, returns `null`. Otherwise, returns a string for the runtime
    // error message.
    std::string validateSuperclass(Value name, Value superclassValue, int numFields);

    // Handles the current fiber having aborted because of an error.
    // Walks the call chain of fibers, aborting each one until it hits a fiber that
    // handles the error. If none do, tells the VM to stop.
    void runtimeError();

    // Defines [methodValue] as a method on [classObj].
    // Handles both foreign methods where [methodValue] is a string containing the
    // method's signature and methods where [methodValue] is a function.
    // Aborts the current fiber if the method is a foreign method that could not be
    // found.
    void bindMethod(int methodType, int symbol, ObjModule* module, ObjClass* classObj, Value methodValue);

    // Creates a new class.
    // If [numFields] is -1, the class is a foreign class. The name and superclass
    // should be on top of the fiber's stack. After calling this, the top of the
    // stack will contain the new class.
    // Aborts the current fiber if an error occurs.
    void createClass(int numFields, ObjModule* module);

    void createForeign(Value* stack);

    // Let the host resolve an imported module name if it wants to.
    Value resolveModule(Value name);
    Value importModule(Value name);
};

} // namespace Cardinal