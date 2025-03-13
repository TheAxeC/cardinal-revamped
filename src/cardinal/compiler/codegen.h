#pragma once

#include "vm/vm.h"
#include "token.h"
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
    // Pop [popped] slots from the stack.
    void popSlots(int popped);
    
    // Get the depth of the current scope.
    int getScopeDepth() const { return this->scopeDepth; }

    int getNumLocals() const { return this->numLocals; }

    // Loads the receiver of the currently enclosing method. Correctly handles
    // functions defined inside methods.
    void loadThis();
    // Pushes the value for a module-level variable implicitly imported from core.
    void loadCoreVariable(const char* name);
    // Create a new local variable with [name]. Assumes the current scope is local
    // and the name is unique.
    int addLocal(const char* name, int length);
    // Attempts to look up the name in the local variables of [compiler]. If found,
    // returns its index, otherwise returns -1.
    int resolveLocal(const char* name, int length);
    // Attempts to look up [name] in the functions enclosing the one being compiled
    // by [compiler]. If found, it adds an upvalue for it to this compiler's list
    // of upvalues (unless it's already in there) and returns its index. If not
    // found, returns -1.
    // If the name is found outside of the immediately enclosing function, this
    // will flatten the closure and add upvalues to all of the intermediate
    // functions so that it gets walked down to this one.
    // If it reaches a method boundary, this stops and returns -1 since methods do
    // not close over local variables.
    int findUpvalue(const char* name, int length);
    // Adds an upvalue to [compiler]'s function with the given properties. Does not
    // add one if an upvalue for that variable is already in the list. Returns the
    // index of the upvalue.
    int addUpvalue(bool isLocal, int index);
    // Generates code to discard local variables at [depth] or greater. Does *not*
    // actually undeclare variables or pop any scopes, though. This is called
    // directly when compiling "break" statements to ditch the local variables
    // before jumping out of the loop even though they are still in scope *past*
    // the break instruction.
    // Returns the number of local variables that were eliminated.
    int discardLocals(int depth);
    // Declares a variable in the current scope whose name is the given token.
    // If [token] is `NULL`, uses the previously consumed token. Returns its symbol.
    int declareVariable(Token* token);
    // Parses a name token and declares a variable in the current scope with that
    // name. Returns its slot.
    int declareNamedVariable();
    // Stores a variable with the previously defined symbol in the current scope.
    void defineVariable(int symbol);
    // Starts a new local block scope.
    void pushScope();
    // Closes the last pushed block scope and discards any local variables declared
    // in that scope. This should only be called in a statement context where no
    // temporaries are still on the stack.
    void popScope();

    ObjModule* getModule() const { return this->module; }

    // The function being compiled.
    ObjFn* fn = nullptr;
    // The constants for the function being compiled.
    ObjMap* constants = nullptr;

    // The maximum number of local (i.e. not module level) variables that can be
    // declared in a single function, method, or chunk of top level code. This is
    // the maximum number of variables in scope at one time, and spans block scopes.
    // Note that this limitation is also explicit in the bytecode. Since
    // `CODE_LOAD_LOCAL` and `CODE_STORE_LOCAL` use a single argument byte to
    // identify the local, only 256 can be in scope at one time.
    static const int MAX_LOCALS;

    void setModule(ObjModule* module) { this->module = module; }

    CodeGenerator* getEnclosingClassCompiler();
    // If this is a compiler for a method, keeps track of the class enclosing it.
    ClassInfo* enclosingClass = nullptr;
    CodeGenerator* parent = nullptr;
    // The maximum number of upvalues (i.e. variables from enclosing functions)
    // that a function can close over.
    static const int MAX_UPVALUES = 256;
    // The currently in scope local variables.
    Local locals[256];
    // The number of local variables currently in scope.
    int numLocals = 1;
    
    // The current level of block scope nesting, where zero is no nesting. A -1
    // here means top-level code is being compiled and there is no block scope
    // in effect at all. Any variables declared will be module-level.
    int scopeDepth;

    // The upvalues that this function has captured from outer scopes. The count
    // of them is stored in [numUpvalues].
    CompilerUpvalue upvalues[CodeGenerator::MAX_UPVALUES];
private:
    Interpreter* obj;
    Parser* parser;

    ObjModule* module;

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

    // The maximum length of an identifier. The only real reason for this limitation
    // is so that error messages mentioning variables can be stack allocated.
    static const int MAX_VARIABLE_NAME;
    
    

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
    Variable(CodeGenerator& comp) : m_comp(comp) {}
    // Look up [name] in the current scope to see what variable it refers to.
    // Returns the variable either in local scope, or the enclosing function's
    // upvalue list. Does not search the module scope. Returns a variable with
    // index -1 if not found.
    Variable(CodeGenerator& comp, const char* name, int length);
    // Emits the code to load [variable] onto the stack.
    void loadVariable();
    // Compiles a read or assignment to [variable].
    void bareName();
    // Look up [name] in the current scope to see what variable it refers to.
    // Returns the variable either in module scope, local scope, or the enclosing
    // function's upvalue list. Returns a variable with index -1 if not found.
    static Variable resolveName(CodeGenerator& comp, const char* name, int length);
    
    int getIndex() const { return m_index; }

    void setIndex(int index) { this->m_index = index; }

    void setScope(Scope scope) { this->m_scope = scope; }
private:
    // The stack slot, upvalue slot, or module symbol defining the variable.
    int m_index;
    // Where the variable is declared.
    Scope m_scope;
    CodeGenerator& m_comp;
};

} // namespace Cardinal