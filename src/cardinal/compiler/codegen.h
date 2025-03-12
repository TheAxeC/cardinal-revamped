#pragma once

#include "vm/vm.h"
#include "opcodes.h"

namespace Cardinal {
class Parser;


struct Local {
    // The name of the local variable. This points directly into the original
    // source code string.
    const char* name;
    // The length of the local variable's name.
    int length;
    // The depth in the scope chain that this variable was declared at. Zero is
    // the outermost scope--parameters for a method, or the first local block in
    // top level code. One is the scope within that, etc.
    int depth;
    // If this local variable is being used as an upvalue.
    bool isUpvalue;
};

struct CompilerUpvalue {
    // True if this upvalue is capturing a local variable from the enclosing
    // function. False if it's capturing an upvalue.
    bool isLocal;
    // The index of the local or upvalue being captured in the enclosing function.
    int index;
};

struct Signature;

// Bookkeeping information for compiling a class definition.
struct ClassInfo {
    // The name of the class.
    ObjString* name;
    // Symbol table for the fields of the class.
    SymbolTable fields;
    // Symbols for the methods defined by the class. Used to detect duplicate
    // method definitions.
    Buffer<int> methods;
    Buffer<int> staticMethods;
    // True if the class being compiled is a foreign class.
    bool isForeign;
    // True if the current method being compiled is static.
    bool inStatic;
    // The signature of the method being compiled.
    Signature* signature;

};

class CodeGenerator {
public:
    CodeGenerator();
    void init(Parser* parser, Interpreter* obj);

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
    Interpreter* obj;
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
    static const int MAX_CONSTANTS;;

    // The maximum distance a CODE_JUMP or CODE_JUMP_IF instruction can move the
    // instruction pointer.
    static const int MAX_JUMP = (1 << 16);
};


// Describes where a variable is declared.
enum class Scope {
    // A local variable in the current function.
    LOCAL,
    // A local variable declared in an enclosing function.
    UPVALUE,
    // A top-level module variable.
    MODULE
} ;

// A reference to a variable and the scope where it is defined. This contains
// enough information to emit correct code to load or store the variable.
struct Variable {
    Variable(Compiler& comp) : m_comp(comp) {}
    // Look up [name] in the current scope to see what variable it refers to.
    // Returns the variable either in local scope, or the enclosing function's
    // upvalue list. Does not search the module scope. Returns a variable with
    // index -1 if not found.
    Variable(Compiler& comp, const char* name, int length);
    // Emits the code to load [variable] onto the stack.
    void loadVariable();
    // Compiles a read or assignment to [variable].
    void bareName();
    // Look up [name] in the current scope to see what variable it refers to.
    // Returns the variable either in module scope, local scope, or the enclosing
    // function's upvalue list. Returns a variable with index -1 if not found.
    static Variable resolveName(Compiler& comp, const char* name, int length);
    
    int getIndex() const { return m_index; }

    void setIndex(int index) { this->m_index = index; }

    void setScope(Scope scope) { this->m_scope = scope; }
private:
    // The stack slot, upvalue slot, or module symbol defining the variable.
    int m_index;
    // Where the variable is declared.
    Scope m_scope;
    Compiler& m_comp;
};

} // namespace Cardinal