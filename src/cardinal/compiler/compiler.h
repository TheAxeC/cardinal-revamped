#pragma once

#include "statements.h"
#include "parser.h"

namespace Cardinal {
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
    Compiler(CardinalInterpreter* obj, bool isMethod = false, Compiler* parent = nullptr, Parser* parser = nullptr);

    void init();

    // Finishes [compiler], which is compiling a function, method, or chunk of top
    // level code. If there is a parent compiler, then this emits code in the
    // parent compiler to load the resulting function.
    ObjFn* finalizeCompilation(const char* name, int length);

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

    // Reaches all of the heap-allocated objects in use by [compiler] (and all of
    // its parents) so that they are not collected by the GC.
    void markCompiler() {}

    // Parses an expression. Unlike statements, expressions leave a resulting value on the stack.
    void expression();

    // Compiles a "definition". These are the statements that bind new variables.
    // They can only appear at the top level of a block and are prohibited in places
    // like the non-curly body of an if or while.
    void definition();

    // Compiles a simple statement. These can only appear at the top-level or
    // within curly blocks. Simple statements exclude variable binding statements
    // like "var" and "class" which are not allowed directly in places like the
    // branches of an "if" statement.
    // Unlike expressions, statements do not leave a value on the stack.
    void statement();

    // The main entrypoint for the top-down operator precedence parser.
    void parsePrecedence(Precedence precedence);
    
    GrammarRule* getRule(TokenType type);

    // Parses a block body, after the initial "{" has been consumed.
    // Returns true if it was a expression body, false if it was a statement body.
    // (More precisely, returns true if a value was left on the stack. An empty
    // block returns false.)
    bool finishBlock();
    
    // Parses a method or function body, after the initial "{" has been consumed.
    // If [Compiler->isInitializer] is `true`, this is the body of a constructor
    // initializer. In that case, this adds the code to ensure it returns `this`.
    void finishBody();

    // Loads the receiver of the currently enclosing method. Correctly handles
    // functions defined inside methods.
    void loadThis();

    Compiler* getEnclosingClassCompiler();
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

    // Throw an error if any attributes were found preceding, 
    // and clear the attributes so the error doesn't keep happening.
    void disallowAttributes();
    // Add an attribute to a given group in the compiler attribues map
    void addToAttributeGroup(Value group, Value key, Value value);
    // Copy the current attributes stored in the compiler into the method specific
    // attributes for the current enclosingClass.
    // This also resets the counter, since the intent is to consume the attributes
    void copyMethodAttributes(bool isForeign, bool isStatic, const char* fullSignature, i32 length, ClassInfo* encl);
    // Copy the current attributes stored in the compiler into a destination map
    // This also resets the counter, since the intent is to consume the attributes
    void copyAttributes(ObjMap* into);

    // The maximum length of an identifier. The only real reason for this limitation
    // is so that error messages mentioning variables can be stack allocated.
    static const int MAX_VARIABLE_NAME = 64;

    // The maximum number of local (i.e. not module level) variables that can be
    // declared in a single function, method, or chunk of top level code. This is
    // the maximum number of variables in scope at one time, and spans block scopes.
    // Note that this limitation is also explicit in the bytecode. Since
    // `CODE_LOAD_LOCAL` and `CODE_STORE_LOCAL` use a single argument byte to
    // identify the local, only 256 can be in scope at one time.
    static const int MAX_LOCALS = 256;
    // The maximum number of upvalues (i.e. variables from enclosing functions)
    // that a function can close over.
    static const int MAX_UPVALUES = 256;
    // The currently in scope local variables.
    Local locals[Compiler::MAX_LOCALS];
    // The number of local variables currently in scope.
    int numLocals = 1;
    // The upvalues that this function has captured from outer scopes. The count
    // of them is stored in [numUpvalues].
    CompilerUpvalue upvalues[Compiler::MAX_UPVALUES];
    // The current level of block scope nesting, where zero is no nesting. A -1
    // here means top-level code is being compiled and there is no block scope
    // in effect at all. Any variables declared will be module-level.
    int scopeDepth;

    // The current innermost loop being compiled, or NULL if not in a loop.
    Loop* loop = nullptr;
    // If this is a compiler for a method, keeps track of the class enclosing it.
    ClassInfo* enclosingClass = nullptr;
    // Whether or not the compiler is for a constructor initializer
    bool isInitializer = false;

    // The number of attributes seen while parsing.
    // We track this separately as compile time attributes
    // are not stored, so we can't rely on attributes->count
    // to enforce an error message when attributes are used
    // anywhere other than methods or classes.
    int numAttributes = 0;
    // Attributes for the next class or method.
    ObjMap* attributes = nullptr;

    // The various compiler components
    CodeGenerator emit;
    Parser* parser;
    CardinalInterpreter* obj;

    ObjModule* module;
    Compiler* parent = nullptr;
};
}  // namespace Cardinal