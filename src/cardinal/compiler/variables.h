#pragma once

#include "codegen.h"

namespace Cardinal {
class Compiler;

// The different signature syntaxes for different kinds of methods.
enum SignatureType {
    // A name followed by a (possibly empty) parenthesized parameter list. Also
    // used for binary operators.
    SIG_METHOD,
    // Just a name. Also used for unary operators.
    SIG_GETTER,
    // A name followed by "=".
    SIG_SETTER,
    // A square bracketed parameter list.
    SIG_SUBSCRIPT,
    // A square bracketed parameter list followed by "=".
    SIG_SUBSCRIPT_SETTER,
    // A constructor initializer function. This has a distinct signature to
    // prevent it from being invoked directly outside of the constructor on the
    // metaclass.
    SIG_INITIALIZER
};

struct Signature {
    const char* name;
    int length;
    SignatureType type;
    int arity;
    Compiler* comp;

    // The maximum number of arguments that can be passed to a method. Note that
    // this limitation is hardcoded in other places in the VM, in particular, the
    // `CODE_CALL_XX` instructions assume a certain maximum number.
    static const int MAX_PARAMETERS = 16;
    // The maximum name of a method, not including the signature. This is an
    // arbitrary but enforced maximum just so we know how long the method name
    // strings need to be in the parser.
    static const int MAX_METHOD_NAME = 64;

    // The maximum length of a method signature. Signatures look like:
    //         foo          // Getter.
    //         foo()        // No-argument method.
    //         foo(_)       // One-argument method.
    //         foo(_,_)     // Two-argument method.
    //         init foo()   // Constructor initializer.
    // The maximum signature length takes into account the longest method name, the
    // maximum number of parameters with separators between them, "init ", and "()".
    static const int MAX_METHOD_SIGNATURE = (MAX_METHOD_NAME + (MAX_PARAMETERS * 2) + 6);

    Signature(const char* name, int length, SignatureType type, int arity, Compiler* p): name(name), length(length), type(type), arity(arity), comp(p) {};
    Signature(Compiler* p): comp(p) {}
    Signature(Compiler*p, SignatureType type);

    void call(Opcode instruction);
    // Compiles an (optional) argument list for a method call with [methodSignature]
    // and then calls it.
    void methodCall(Opcode instruction);
    // Parses a comma-separated list of arguments. Modifies [signature] to include
    // the arity of the argument list.
    // Parses the rest of a comma-separated parameter list after the opening
    // delimeter. Updates `arity` in [signature] with the number of parameters
    void finishArgOrParamList(bool isArgList = true);
    // The VM can only handle a certain number of parameters, so check that we
    // haven't exceeded that and give a usable error. 
    void validateNumParameters(int numArgs);
    // Compiles an optional setter parameter in a method [signature].
    // Returns `true` if it was a setter.
    bool maybeSetter();
    // Compiles a call whose name is the previously consumed token. This includes
    // getters, method calls with arguments, and setter calls.
    static void namedCall(Compiler* comp, bool canAssign, Opcode instruction);

    int signatureSymbol();
    void signatureToString(char name[Signature::MAX_METHOD_SIGNATURE], int* length);
    void signatureParameterList(char name[Signature::MAX_METHOD_SIGNATURE], int* length, int numParams, char leftBracket, char rightBracket);
};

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
enum Scope {
    // A local variable in the current function.
    SCOPE_LOCAL,
    // A local variable declared in an enclosing function.
    SCOPE_UPVALUE,
    // A top-level module variable.
    SCOPE_MODULE
} ;

// A reference to a variable and the scope where it is defined. This contains
// enough information to emit correct code to load or store the variable.
struct Variable {
    // The stack slot, upvalue slot, or module symbol defining the variable.
    int index;
    // Where the variable is declared.
    Scope scope;
    Compiler* comp;

    Variable(Compiler* comp) : comp(comp) {}
    // Look up [name] in the current scope to see what variable it refers to.
    // Returns the variable either in local scope, or the enclosing function's
    // upvalue list. Does not search the module scope. Returns a variable with
    // index -1 if not found.
    Variable(Compiler* comp, const char* name, int length);
    // Emits the code to load [variable] onto the stack.
    void loadVariable();
    // Compiles a read or assignment to [variable].
    void bareName(bool canAssign);
    // Look up [name] in the current scope to see what variable it refers to.
    // Returns the variable either in module scope, local scope, or the enclosing
    // function's upvalue list. Returns a variable with index -1 if not found.
    static Variable resolveName(Compiler* comp, const char* name, int length);
};

// Bookkeeping information for compiling a class definition.
struct ClassInfo {
    ClassInfo(CardinalInterpreter* obj) {}
    // The name of the class.
    ObjString* name;
    // Attributes for the class itself
    ObjMap* classAttributes = nullptr;
    // Attributes for methods in this class
    ObjMap* methodAttributes = nullptr;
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

    // Emit the final ClassAttributes that exists at runtime
    void emitClassAttributes(Compiler* compiler, CodeGenerator* emit);
    // Methods are stored as method <-> attributes, so we have to have
    // an indirection to resolve for methods
    void emitAttributeMethods(Compiler* compiler, CodeGenerator* emit, ObjMap* attributes);
    // Emit the attributes in the give map onto the stack
    void emitAttributes(Compiler* compiler, CodeGenerator* emit, ObjMap* attributes);
};
} // namespace Cardinal