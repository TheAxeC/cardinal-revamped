#pragma once

#include "runtime/vm.h"

namespace Cardinal {
// The "dump" functions are used for debugging. Normal code paths
// will not call them unless one of the various DEBUG_ flags is enabled.
class Debug {
public:
    // Prints the stack trace for the current fiber.
    // Used when a fiber throws a runtime error which is not caught.
    static void debugPrintStackTrace(ObjFiber* fiber, ErrorFn errorFn);
    // Prints a representation of [object] to stdout.
    static void dumpObject(Obj* obj);
    // Prints a representation of [value] to stdout.
    static void dumpValue(Value value);
    // Prints a representation of the bytecode for [fn] at instruction [i].
    static int dumpInstruction(Environment* env, ObjFn* fn, int i, int* lastLine = nullptr);
    // Prints the disassembled code for [fn] to stdout.
    static void dumpCode(Environment* env, ObjFn* fn);
    // Prints the contents of the current stack for [fiber] to stdout.
    static void dumpStack(ObjFiber* fiber);
};
} // namespace Cardinal