#pragma once

#include "vm/vm.h"
#include "opcodes.h"

namespace Cardinal {
class Parser;

class CodeGenerator {
public:
    CodeGenerator();
    void init(Parser* parser, CardinalInterpreter* obj);

    void setFunction(ObjFn* fn);

    int emitByte(int byte);
    // Emits one bytecode instruction.
    void emitOp(Opcode instruction);
    // Emits one 16-bit argument, which will be written big endian.
    void emitShort(int arg);
    // Emits one bytecode instruction followed by a 8-bit argument. Returns the
    // index of the argument in the bytecode.
    int emitByteArg(Opcode instruction, int arg);
    // Emits one bytecode instruction followed by a 16-bit argument, which will be
    // written big endian.
    void emitShortArg(Opcode instruction, int arg);
    // Emits [instruction] followed by a placeholder for a jump offset. The
    // placeholder can be patched by calling [jumpPatch]. Returns the index of the
    // placeholder.
    int emitJump(Opcode instruction);
    // Replaces the placeholder argument for a previous CODE_JUMP or CODE_JUMP_IF
    // instruction with an offset that jumps to the current end of bytecode.
    void patchJump(int offset);
    // Compiles a method call with [numArgs] for a method with [name] with [length].
    void callMethod(int numArgs, const char* name, int length);
    // Creates a new constant for the current value and emits the bytecode to load
    // it from the constant table.
    void emitConstant(Value value);
    // Load a local variable from slot [slot]
    void loadLocal(int slot);
    // Adds [constant] to the constant pool and returns its index.
    int addConstant(Value constant);

    void popSlots(int popped);

    // The function being compiled.
    ObjFn* fn = nullptr;
    // The constants for the function being compiled.
    ObjMap* constants = nullptr;
private:
    CardinalInterpreter* obj;
    Parser* parser;

    // The current number of slots (locals and temporaries) in use.
    //
    // We use this and maxSlots to track the maximum number of additional slots
    // a function may need while executing. When the function is called, the
    // fiber will check to ensure its stack has enough room to cover that worst
    // case and grow the stack if needed.
    //
    // This value here doesn't include parameters to the function. Since those
    // are already pushed onto the stack by the caller and tracked there, we
    // don't need to double count them here.
    int numSlots = 1;

    // The maximum number of distinct constants that a function can contain. This
    // value is explicit in the bytecode since `CODE_CONSTANT` only takes a single
    // two-byte argument.
    static const int MAX_CONSTANTS = (1 << 16);

    // The maximum distance a CODE_JUMP or CODE_JUMP_IF instruction can move the
    // instruction pointer.
    static const int MAX_JUMP = (1 << 16);
};
} // namespace Cardinal