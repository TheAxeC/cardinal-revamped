#pragma once

#include "base.h"

namespace Cardinal {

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
class CoreFunctionality : public CoreInterface {
public:
    CoreFunctionality(CardinalInterpreter* vm);
private:
    void setupClassDiagram(ObjModule* coreModule);
};

/*
Value callSingle(PrimitiveInterface* meth, Value cls, const char* name, Value arg) {
    ObjFiber* current = meth->vm->fiber;
    ObjFiber* newFib = meth->vm->createFunctionCall(name);
    newFib->pushStack(cls);
    newFib->pushStack(arg);
    meth->vm->runInterpreter(newFib);
    if (newFib->hasError()) {
        meth->status = false;
        current->error = newFib->error;
    }
    meth->vm->fiber = current;
    return newFib->stackTop[-1];
}

// A for statement like:
//     for (i in sequence.expression) {
//       System.print(i)
//     }
// Is compiled to bytecode almost as if the source looked like this:
//     {
//       var seq_ = sequence.expression
//       var iter_
//       while (iter_ = seq_.iterate(iter_)) {
//         var i = seq_.iteratorValue(iter_)
//         System.print(i)
//       }
//     }

typedef std::function<bool(PrimitiveInterface*, Value*, Value)> loopLambda;

void simulateForLoop(PrimitiveInterface* meth, Value* args, loopLambda lamb) {
    Value seq_ = args[0];
    Value iter_ = NULL_VAL;
    iter_ = callSingle(meth, seq_, "iterate(_)", iter_);
    while (!meth->vm->isFalsyValue(iter_)) {
        Value i = callSingle(meth, seq_, "iteratorValue(_)", iter_);
        if (lamb(meth, args, i)) return;
        if (meth->vm->fiber->hasError()) return;
        iter_ = callSingle(meth, seq_, "iterate(_)", iter_);
    }
}

primitiveMap sequenceMap[] = {
    {"all(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        Value result = TRUE_VAL;
        simulateForLoop(meth, args, [&result](PrimitiveInterface* meth, Value* args, Value element) {
            result = callSingle(meth, args[1], "call(_)", element);
            if (meth->vm->isFalsyValue(result)) return true;
            return false;
        });
        return result;
    }}
};

void initialize_core_sequence(CoreInterface* core) {
    core->defineFullClass(core->vm->objectClass, "Sequence");
    core->setupBaseClass("Sequence", sequenceFuncs, core->empty, core->empty);
}
*/
} // namespace Cardinal