#pragma once

#include "grammar.h"
#include "parser.h"

namespace Cardinal {

class Analyser {
public:
    Analyser(Interpreter& env, Parser& parser);

    // Compiler(Compiler& env, Parser& parser, bool isMethod = false, CodeGenerator* parent = nullptr);
    Analyser(Interpreter* obj, bool isMethod = false, CodeGenerator* parent = nullptr, Parser* parser = nullptr);

    // Compiles [source], a string of source code located in [module], to an
    // [ObjFn] that will execute that code when invoked. Returns `NULL` if the
    // source contains any syntax errors.
    // If [isExpression] is `true`, [source] should be a single expression, and
    // this compiles it to a function that evaluates and returns that expression.
    // Otherwise, [source] should be a series of top level statements.
    // If [printErrors] is `true`, any compile errors are output to stderr.
    // Otherwise, they are silently discarded.
    ObjFn* compile(ObjModule* module, const char* source, bool isExpression, bool printErrors);

    // Parses an expression. Unlike statements, expressions leave a resulting value on the stack.
    void expression();

    // Compiles a simple statement. These can only appear at the top-level or
    // within curly blocks. Simple statements exclude variable binding statements
    // like "var" and "class" which are not allowed directly in places like the
    // branches of an "if" statement.
    // Unlike expressions, statements do not leave a value on the stack.
    void statement();

    // The main entrypoint for the top-down operator precedence parser.
    void parsePrecedence(Precedence precedence);
    
    GrammarRule* getRule(TokenType type);
    
    // Parses a method or function body, after the initial "{" has been consumed.
    // If [Compiler->isInitializer] is `true`, this is the body of a constructor
    // initializer. In that case, this adds the code to ensure it returns `this`.
    void finishBody();

    void setLoop(Loop* loop) { this->m_loop = loop; }
    Loop* getLoop() { return this->m_loop; }

    CodeGenerator& getEmitter() { return m_emit; }

    void setInitializer(bool isInitializer) { this->m_isInitializer = isInitializer; }

    Interpreter* getEnvironment() { return m_env; }

private:
    // Compiles a "definition". These are the statements that bind new variables.
    // They can only appear at the top level of a block and are prohibited in places
    // like the non-curly body of an if or while.
    void definition();

    // Parses a block body, after the initial "{" has been consumed.
    // Returns true if it was a expression body, false if it was a statement body.
    // (More precisely, returns true if a value was left on the stack. An empty
    // block returns false.)
    bool finishBlock();

    // The current innermost loop being compiled, or NULL if not in a loop.
    Loop* m_loop = nullptr;
    
    // Whether or not the compiler is for a constructor initializer
    bool m_isInitializer = false;

    // The various compiler components
    Parser* m_parser;
    CodeGenerator m_emit;
    Interpreter* m_env;
};

// This module defines the compiler. It takes a string of source code
// and lexes, parses, and compiles it. We use a single-pass compiler. It
// does not build an actual AST during parsing and then consume that to
// generate code. Instead, the parser directly emits bytecode.
// This forces a few restrictions on the grammar and semantics of the language.
// Things like forward references and arbitrary lookahead are much harder. We
// get a lot in return for that, though.
// The implementation is much simpler since we don't need to define a bunch of
// AST data structures. More so, we don't have to deal with managing memory for
// AST objects. The compiler does almost no dynamic allocation while running.
// Compilation is also faster since we don't create a bunch of temporary data
// structures and destroy them after generating code.
class Compiler {
public:
    Compiler(Interpreter& env, Parser& parser);

    // Compiles [source], a string of source code located in [module], to an
    // [ObjFn] that will execute that code when invoked. Returns `NULL` if the
    // source contains any syntax errors.
    // If [isExpression] is `true`, [source] should be a single expression, and
    // this compiles it to a function that evaluates and returns that expression.
    // Otherwise, [source] should be a series of top level statements.
    // If [printErrors] is `true`, any compile errors are output to stderr.
    // Otherwise, they are silently discarded.
    ObjFn* compile(ObjModule* module, const char* source, bool isExpression, bool printErrors);
    
    // When a class is defined, its superclass is not known until runtime since
    // class definitions are just imperative statements. Most of the bytecode for a
    // a method doesn't care, but there are two places where it matters:
    //   - To load or store a field, we need to know the index of the field in the
    //     instance's field array. We need to adjust this so that subclass fields
    //     are positioned after superclass fields, and we don't know this until the
    //     superclass is known.
    //   - Superclass calls need to know which superclass to dispatch to.
    // We could handle this dynamically, but that adds overhead. Instead, when a
    // method is bound, we walk the bytecode for the function and patch it up.
    static void bindMethodCode(ObjClass* classObj, ObjFn* fn);

private:
    Analyser analyser;
};

}  // namespace Cardinal