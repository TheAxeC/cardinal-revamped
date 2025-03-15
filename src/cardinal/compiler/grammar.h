#pragma once

#include "opcodes.h"
#include "value.h"
#include "token.h"

#include "codegen.h"

namespace Cardinal {

// Returns the number of bytes for the arguments to the instruction 
// at [ip] in [fn]'s bytecode.
extern int getByteCountForArguments(const std::vector<u8>& bytecode, std::vector<Value>& constants, int ip);

class Analyser;
class Parser;
class CodeGenerator;

/************************************************************************
 * SIGNATURES
 ************************************************************************
*/

// The different signature syntaxes for different kinds of methods.
enum class SignatureType {
    // A name followed by a (possibly empty) parenthesized parameter list. Also
    // used for binary operators.
    METHOD,
    // Just a name. Also used for unary operators.
    GETTER,
    // A name followed by "=".
    SETTER,
    // A square bracketed parameter list.
    SUBSCRIPT,
    // A square bracketed parameter list followed by "=".
    SUBSCRIPT_SETTER,
    // A constructor initializer function. This has a distinct signature to
    // prevent it from being invoked directly outside of the constructor on the
    // metaclass.
    INITIALIZER
};

struct Signature {
    Signature(std::string_view name, SignatureType type, int arity, Analyser& p, Parser& parser, CodeGenerator& emit);
    Signature(Analyser& p, Parser& parser, CodeGenerator& emit): m_comp(p), m_emit(emit), m_parser(parser) {}

    void setType(SignatureType type) { m_type = type; }
    SignatureType getType() { return m_type; }
    void setArity(int arity) { m_arity = arity; }
    int getArity() { return m_arity; }
    void setName(std::string_view name) { m_name = name; }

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
    void validateNumParameters();
    // Compiles an optional setter parameter in a method [signature].
    // Returns `true` if it was a setter.
    bool maybeSetter();
    // Compiles a call whose name is the previously consumed token. This includes
    // getters, method calls with arguments, and setter calls.
    static void namedCall(Analyser& p, Parser& parser, CodeGenerator& emit, bool canAssign, Opcode instruction);

    // Gets the symbol for a method with [signature].
    int signatureSymbol();

    // Fills [name] with the stringified version of [signature] and updates
    // [length] to the resulting length.
    std::string signatureToString();

private:
    std::string m_name = "";
    SignatureType m_type;
    int m_arity = 0;
    Analyser& m_comp;
    CodeGenerator& m_emit;
    Parser& m_parser;

    // The maximum number of arguments that can be passed to a method. Note that
    // this limitation is hardcoded in other places in the VM, in particular, the
    // `CODE_CALL_XX` instructions assume a certain maximum number.
    static const int s_MAX_PARAMETERS; // = 16;
    // The maximum name of a method, not including the signature. This is an
    // arbitrary but enforced maximum just so we know how long the method name
    // strings need to be in the parser.
    static const int s_MAX_METHOD_NAME; // = 64;

    // Appends characters to [name] (and updates [length]) for [numParams] "_"
    // surrounded by [leftBracket] and [rightBracket].
    std::string signatureParameterList(int numParams, char leftBracket, char rightBracket);
};

/************************************************************************
 * EXPRESSIONS
 ************************************************************************
*/

// This table defines all of the parsing rules for the prefix and infix
// expressions in the grammar. Expressions are parsed using a Pratt parser.
// See: http://journal.stuffwithstuff.com/2011/03/19/pratt-parsers-expression-parsing-made-easy/

enum class Precedence {
    NONE,
    LOWEST,
    ASSIGNMENT,    // =
    CONDITIONAL,   // ?:
    LOGICAL_OR,    // ||
    LOGICAL_AND,   // &&
    EQUALITY,      // == !=
    IS,            // is
    COMPARISON,    // < > <= >=
    BITWISE_OR,    // |
    BITWISE_XOR,   // ^
    BITWISE_AND,   // &
    BITWISE_SHIFT, // << >>
    RANGE,         // .. ...
    TERM,          // + -
    FACTOR,        // * / %
    UNARY,         // unary - ! ~
    CALL,          // . () []
    PRIMARY
};

struct GrammarRule;

typedef void (*GrammarFn)(Analyser&, Parser&, CodeGenerator&, GrammarRule&, bool canAssign);
typedef void (*SignatureFn)(Analyser&, Parser&, CodeGenerator&, GrammarRule&, Signature& signature);

struct GrammarRule {
    GrammarFn prefix = nullptr;
    GrammarFn infix = nullptr;
    SignatureFn method = nullptr;
    Precedence precedence = Precedence::NONE;
    const char* name = nullptr;

    static GrammarRule s_rules[];
};

/************************************************************************
 * STATEMENTS & DEFINITIONS
 ************************************************************************
*/

class Statement {
public:
    Statement(Analyser& compiler, Parser& parser, CodeGenerator& emit);
    virtual void compile() {}
protected:
    Analyser& m_compiler;
    Parser& m_parser;
    CodeGenerator& m_emit;
};

class IfStatement : public Statement {
public:
    IfStatement(Analyser& compiler, Parser& parser, CodeGenerator& emit) : Statement(compiler, parser, emit) {};
    void compile();
};

// Bookkeeping information for the current loop being compiled.
class Loop : public Statement {
public:
    // Marks the beginning of a loop. Keeps track of the current instruction so we
    // know what to loop back to at the end of the body.
    Loop(Analyser& compiler, Parser& parser, CodeGenerator& emit);

    int getScopeDepth() { return m_scopeDepth; }
    int getStart() { return m_start; }
protected:
    // Emits the [CODE_JUMP_IF] instruction used to test the loop condition and
    // potentially exit the loop. Keeps track of the instruction so we can patch it
    // later once we know where the end of the body is.
    void testExitLoop();
    // Compiles the body of the loop and tracks its extent so that contained "break"
    // statements can be handled correctly.
    void loopBody();
    // Ends the current innermost loop. Patches up all jumps and breaks now that
    // we know where the end of the loop is.
    void endLoop();
    // Marks the beginning of a loop. Keeps track of the current instruction so we
    // know what to loop back to at the end of the body.
    void startLoop();

    // Index of the argument for the CODE_JUMP_IF instruction used to exit the
    // loop. Stored so we can patch it once we know where the loop ends.
    int m_exitJump;
    // Index of the first instruction of the body of the loop.
    int m_body;
    // The loop enclosing this one, or NULL if this is the outermost loop.
    Loop* m_enclosing;
private:
    // Index of the instruction that the loop should jump back to.
    int m_start;
    // Depth of the scope(s) that need to be exited if a break is hit inside the
    // loop.
    int m_scopeDepth;
};

// A while statement like:
//     while (condition.expression) {
//       System.print("looping")
//     }
// The important parts are:
// - The condition expression is only evaluated once.
// - The body of the loop is a nested scope so that variables declared in the loop
//   are redeclared each iteration.
class WhileStatement: public Loop {
public:
    WhileStatement(Analyser& compiler, Parser& parser, CodeGenerator& emit) : Loop(compiler, parser, emit) {};
    void compile();
};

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
// It's not exactly this, because the synthetic variables `seq_` and `iter_`
// actually get names that aren't valid identfiers, but that's the basic
// idea.
// The important parts are:
// - The sequence expression is only evaluated once.
// - The .iterate() method is used to advance the iterator and determine if
//   it should exit the loop.
// - The .iteratorValue() method is used to get the value at the current
//   iterator position.
class ForStatement: public Loop {
public:
    ForStatement(Analyser& compiler, Parser& parser, CodeGenerator& emit) : Loop(compiler, parser, emit) {};
    void compile();
};

// Compiles a "var" variable definition statement.
class VariableDefinition : public Statement {
public:
    VariableDefinition(Analyser& compiler, Parser& parser, CodeGenerator& emit) : Statement(compiler, parser, emit) {};
    void compile();
};

// Compiles an "import" statement.
// An import compiles to a series of instructions. Given:
//     import "foo" for Bar, Baz
// We compile a single IMPORT_MODULE "foo" instruction to load the module
// itself. When that finishes executing the imported module, it leaves the
// ObjModule in vm->lastModule. Then, for Bar and Baz, we:
// * Declare a variable in the current scope with that name.
// * Emit an IMPORT_VARIABLE instruction to load the variable's value from the
//   other module.
// * Compile the code to store that value in the variable in this scope.
class ImportDefinition : public Statement {
public:
    ImportDefinition(Analyser& compiler, Parser& parser, CodeGenerator& emit) : Statement(compiler, parser, emit) {};
    void compile();
};

// Compiles a class definition. Assumes the "class" token has already been
// consumed (along with a possibly preceding "foreign" token).
class ClassDefinition : public Statement {
public:
    ClassDefinition(Analyser& compiler, Parser& parser, CodeGenerator& emit, bool isForeign) : Statement(compiler, parser, emit), m_isForeign(isForeign) {};
    void compile();
    // Creates a matching constructor method for an initializer with [signature]
    // and [initializerSymbol].
    // Construction is a two-stage process that involves two separate
    // methods. There is a static method that allocates a new instance of the class.
    // It then invokes an initializer method on the new instance, forwarding all of
    // the constructor arguments to it.
    // The allocator method always has a fixed implementation:
    //     CODE_CONSTRUCT - Replace the class in slot 0 with a new instance of it.
    //     CODE_CALL      - Invoke the initializer on the new instance.
    // This creates that method and calls the initializer with [initializerSymbol].
    void createConstructor(Signature& signature, int initializerSymbol);
    // Loads the enclosing class onto the stack and then binds the function already
    // on the stack as a method on that class.
    void defineMethod(Variable classVariable, bool isStatic, int methodSymbol);
    // Declares a method in the enclosing class with [signature].
    // Reports an error if a method with that signature is already declared.
    // Returns the symbol for the method.
    int declareMethod(Signature& signature, std::string_view str);
    // Compiles a method definition inside a class body.
    // Returns `true` if it compiled successfully, or `false` if the method couldn't
    // be parsed.
    bool method(Variable classVariable);
private:
    bool m_isForeign;
};
} // namespace Cardinal