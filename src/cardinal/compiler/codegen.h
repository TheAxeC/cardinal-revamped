#pragma once

#include "token.h"
#include "opcodes.h"
#include "value.h"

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

// Describes where a variable is declared.
enum class Scope {
    // A local variable in the current function.
    LOCAL,
    // A local variable declared in an enclosing function.
    UPVALUE,
    // A top-level module variable.
    MODULE
};

enum class Jump {
    // Emit a placeholder instruction for the jump to the end of the body. When
    // we're done compiling the loop body and know where the end is, we'll
    // replace these with `(u8)Opcode::JUMP` instructions with appropriate offsets.
    // We use `(u8)Opcode::END` here because that can't occur in the middle of
    // bytecode.
    PLACEHOLDER,
    // A jump to the beginning of a loop.
    JUMP,
    // A jump to the end of a conditional block.
    JUMP_IF,
    OR,
    AND
};

struct Signature;

// Bookkeeping information for compiling a class definition.
struct ClassInfo {
    // The name of the class.
    std::string name;
    // Symbol table for the fields of the class.
    std::vector<std::string> fields;
    // Symbols for the methods defined by the class. Used to detect duplicate
    // method definitions.
    std::vector<int> methods;
    std::vector<int> staticMethods;
    // True if the class being compiled is a foreign class.
    bool isForeign;
    // True if the current method being compiled is static.
    bool inStatic;
    // The signature of the method being compiled.
    Signature* signature;
};

class CodeGenerator {
    friend class GarbageCollector;
public:
    CodeGenerator(Environment& obj, Parser& parser, bool isMethod, CodeGenerator* parent);
    void setFunction(ObjFn* fn);
    // Finishes [compiler], which is compiling a function, method, or chunk of top
    // level code. If there is a parent compiler, then this emits code in the
    // parent compiler to load the resulting function.
    ObjFn* finalizeCompilation(const char* debugName, int length);
    
    void emitSuperClass();
    void emitReturn() { this->emitOp(Opcode::RETURN); }
    void emitEndModule() { this->emitOp(Opcode::END_MODULE); }
    void finishBody(bool isInitializer, bool isExpressionBody);
    void popExpression() { this->emitOp(Opcode::POP); }
    void emitEmptyReturn(bool isInitializer) { this->emitOp(isInitializer ? Opcode::LOAD_LOCAL_0 : Opcode::NIL); }
    void emitLoopOffset(int offset) { this->emitShortArg(Opcode::LOOP, offset); }

    void emitCall(int arity, bool isSuper, int symbol) { this->emitShortArg(isSuper ? (Opcode)((u8)Opcode::SUPER_0 + arity) : (Opcode)((u8)Opcode::CALL_0 + arity), symbol); }

    void importModule(int moduleConstant) {
        this->emitShortArg(Opcode::IMPORT_MODULE, moduleConstant);
        // Discard the unused result value from calling the module body's closure.
        this->emitOp(Opcode::POP);
    }
    void importVariable(int sourceVariableConstant) { this->emitShortArg(Opcode::IMPORT_VARIABLE, sourceVariableConstant); }
    void storeVariable(Scope scope, int index);
    void loadVariable(Scope scope, int index);
    void emitTrue() { this->emitOp(Opcode::TRUE); }
    void emitFalse() { this->emitOp(Opcode::FALSE); }
    void emitNil() { this->emitOp(Opcode::NIL); }

    void defineMethod(int symbol, bool isStatic);
    void field(ClassInfo* enclosingClass, bool isLoad, int field);
    void createMetaclassConstructor(int arity, int symbol, bool isForeign);
    int emitClass(bool isForeign);
    
    // Emits [instruction] followed by a placeholder for a jump offset. The
    // placeholder can be patched by calling [jumpPatch]. Returns the index of the
    // placeholder.
    int emitJump(Jump instruction);
    // Replaces the placeholder argument for a previous CODE_JUMP or CODE_JUMP_IF
    // instruction with an offset that jumps to the current end of bytecode.
    void patchJump(int offset);
    // Find any break placeholder instructions (which will be Opcode::END in the
    // bytecode) and replace them with real jumps.
    void replacePlaceholderJump(int i);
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
    int getScopeDepth() const { return this->m_scopeDepth; }
    int getNumLocals() const { return this->m_numLocals; }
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
    // If [token] is `nullptr`, uses the previously consumed token. Returns its symbol.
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
    void updateForeignClass(int numFieldsInstruction, u8 cnt);
    void setArity(int arity) { this->m_fn->setArity(arity); }
    ObjModule* getModule() const { return this->m_module; }
    void setModule(ObjModule* module) { this->m_module = module; }
    CodeGenerator* getEnclosingClassCompiler();
    u32 ensureMethodName(std::string_view name) { return this->m_obj.ensureMethodName(name); }
    bool insideMethod(ClassInfo* info) { return this->m_parent != nullptr && this->m_parent->m_enclosingClass == info; }
    Signature* getEnclosingClassSignature() { return this->m_enclosingClass->signature; }
    ClassInfo* getEnclosingClass() { return this->m_enclosingClass; }
    void setEnclosingClass(ClassInfo* info) { this->m_enclosingClass = info; }
    int getCodeSize() const { return this->m_fn->getCodeCount(); }
    // The maximum number of local (i.e. not module level) variables that can be
    // declared in a single function, method, or chunk of top level code. This is
    // the maximum number of variables in scope at one time, and spans block scopes.
    // Note that this limitation is also explicit in the bytecode. Since
    // `CODE_LOAD_LOCAL` and `CODE_STORE_LOCAL` use a single argument byte to
    // identify the local, only 256 can be in scope at one time.
    static const int s_MAX_LOCALS;
private:
    int emitByte(int byte);
    // Emits one 16-bit argument, which will be written big endian.
    void emitShort(int arg);
    // Emits one bytecode instruction.
    void emitOp(Opcode instruction);
    // Emits one bytecode instruction followed by a 8-bit argument. Returns the
    // index of the argument in the bytecode.
    int emitByteArg(Opcode instruction, int arg);
    // Emits one bytecode instruction followed by a 16-bit argument, which will be
    // written big endian.
    void emitShortArg(Opcode instruction, int arg);

    Environment& m_obj;
    Parser& m_parser;
    ObjModule* m_module;
    // The function being compiled.
    ObjFn* m_fn = nullptr;
    // The constants for the function being compiled.
    ObjMap* m_constants = nullptr;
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
    int m_numSlots = 1;
    // The maximum length of an identifier. The only real reason for this limitation
    // is so that error messages mentioning variables can be stack allocated.
    static const int s_MAX_VARIABLE_NAME;
    // If this is a compiler for a method, keeps track of the class enclosing it.
    ClassInfo* m_enclosingClass = nullptr;
    CodeGenerator* m_parent = nullptr;
    // The maximum number of upvalues (i.e. variables from enclosing functions)
    // that a function can close over.
    static const int s_MAX_UPVALUES = 256;
    // The currently in scope local variables.
    Local m_locals[256];
    // The number of local variables currently in scope.
    int m_numLocals = 1;
    // The current level of block scope nesting, where zero is no nesting. A -1
    // here means top-level code is being compiled and there is no block scope
    // in effect at all. Any variables declared will be module-level.
    int m_scopeDepth;
    // The upvalues that this function has captured from outer scopes. The count
    // of them is stored in [numUpvalues].
    CompilerUpvalue m_upvalues[CodeGenerator::s_MAX_UPVALUES];
    // The maximum number of distinct constants that a function can contain. This
    // value is explicit in the bytecode since `CODE_CONSTANT` only takes a single
    // two-byte argument.
    static const int s_MAX_CONSTANTS;;
    // The maximum distance a CODE_JUMP or CODE_JUMP_IF instruction can move the
    // instruction pointer.
    static const int s_MAX_JUMP = (1 << 16);
};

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
    void storeVariable();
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