#pragma once

#include "variables.h"

namespace Cardinal {
// Returns the number of bytes for the arguments to the instruction 
// at [ip] in [fn]'s bytecode.
extern int getByteCountForArguments(const Buffer<u8>& bytecode, Buffer<Value>& constants, int ip);

/************************************************************************
 * EXPRESSIONS
 ************************************************************************
*/

// This table defines all of the parsing rules for the prefix and infix
// expressions in the grammar. Expressions are parsed using a Pratt parser.
// See: http://journal.stuffwithstuff.com/2011/03/19/pratt-parsers-expression-parsing-made-easy/

enum Precedence {
    PREC_NONE,
    PREC_LOWEST,
    PREC_ASSIGNMENT,    // =
    PREC_CONDITIONAL,   // ?:
    PREC_LOGICAL_OR,    // ||
    PREC_LOGICAL_AND,   // &&
    PREC_EQUALITY,      // == !=
    PREC_IS,            // is
    PREC_COMPARISON,    // < > <= >=
    PREC_BITWISE_OR,    // |
    PREC_BITWISE_XOR,   // ^
    PREC_BITWISE_AND,   // &
    PREC_BITWISE_SHIFT, // << >>
    PREC_RANGE,         // .. ...
    PREC_TERM,          // + -
    PREC_FACTOR,        // * / %
    PREC_UNARY,         // unary - ! ~
    PREC_CALL,          // . () []
    PREC_PRIMARY
};

struct GrammarRule;

typedef void (*GrammarFn)(GrammarRule*, bool canAssign);
typedef void (*SignatureFn)(GrammarRule*, Signature* signature);

struct GrammarRule {
    Compiler* comp = nullptr;
    Parser* parser = nullptr;

    GrammarFn prefix = nullptr;
    GrammarFn infix = nullptr;
    SignatureFn method = nullptr;
    Precedence precedence = PREC_NONE;
    const char* name = nullptr;

    GrammarRule() {}
    GrammarRule(GrammarFn prefix, GrammarFn infix, SignatureFn sign, Precedence prec, const char* name):
        prefix(prefix), infix(infix), method(sign), precedence(prec), name(name) {}

    void init(Compiler* comp);

    static GrammarRule rules[];
};

/************************************************************************
 * STATEMENTS & DEFINITIONS
 ************************************************************************
*/

class Statement {
public:
    Statement(Compiler* compiler);
    virtual void compile() {}
protected:
    Compiler* compiler;
};

class IfStatement : public Statement {
public:
    IfStatement(Compiler* compiler) : Statement(compiler) {};
    void compile();
};

// Bookkeeping information for the current loop being compiled.
class Loop : public Statement {
public:
    // Marks the beginning of a loop. Keeps track of the current instruction so we
    // know what to loop back to at the end of the body.
    Loop(Compiler* compiler);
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
    int exitJump;
    // Index of the first instruction of the body of the loop.
    int body;
    // The loop enclosing this one, or NULL if this is the outermost loop.
    Loop* enclosing;
    CodeGenerator* emit;
public:
    // Index of the instruction that the loop should jump back to.
    int start;
    // Depth of the scope(s) that need to be exited if a break is hit inside the
    // loop.
    int scopeDepth;
};

class WhileStatement: public Loop {
public:
    WhileStatement(Compiler* compiler) : Loop(compiler) {};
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
    ForStatement(Compiler* compiler) : Loop(compiler) {};
    void compile();
};

// Compiles a "var" variable definition statement.
class VariableDefinition : public Statement {
public:
    VariableDefinition(Compiler* compiler) : Statement(compiler) {};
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
    ImportDefinition(Compiler* compiler) : Statement(compiler) {};
    void compile();
};

// Compiles a class definition. Assumes the "class" token has already been
// consumed (along with a possibly preceding "foreign" token).
class ClassDefinition : public Statement {
public:
    ClassDefinition(Compiler* compiler, bool isForeign) : Statement(compiler), isForeign(isForeign) {};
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
    void createConstructor(Signature* signature, int initializerSymbol);
    // Loads the enclosing class onto the stack and then binds the function already
    // on the stack as a method on that class.
    void defineMethod(Variable classVariable, bool isStatic, int methodSymbol);
    // Declares a method in the enclosing class with [signature].
    // Reports an error if a method with that signature is already declared.
    // Returns the symbol for the method.
    int declareMethod(Signature* signature, const char* name, int length);
    // Compiles a method definition inside a class body.
    // Returns `true` if it compiled successfully, or `false` if the method couldn't
    // be parsed.
    bool method(Variable classVariable);
private:
    bool isForeign;
};
} // namespace Cardinal