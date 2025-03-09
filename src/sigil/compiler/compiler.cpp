#include "compiler.h"

#include <format>

namespace Sigil {

SIGIL_CODE Compiler::Compiler(Environment& env, Parser& parser): m_parser(parser), m_env(env), m_emit(env, parser, false, nullptr) {}

SIGIL_CODE Compiler::Compiler(Compiler& other, Parser& parser, bool isMethod, CodeGenerator* parent): m_parser(parser), m_env(other.m_env), m_emit(m_env, parser, isMethod, parent) {}

SIGIL_CODE ObjFn* Compiler::compile(ObjModule* module, const char* source, bool isExpression, bool printErrors) {
    // this->m_module = module;
    // this->m_emit.setFunction(ObjFn::create(this->obj, this->module, this->numLocals)); // TODO
    this->m_emit.setModule(module);
    this->m_parser.progressToken();
    this->m_parser.progressToken();
    int numExistingVariables = module->getVariableCount();
    this->m_parser.ignoreNewlines();
    if (isExpression) {
        this->expression();
        this->m_parser.consume(TokenType::TOKEN_EOF, "Expect end of expression.");
    }
    else {
        while (!this->m_parser.match(TokenType::TOKEN_EOF)) {
            this->definition();
            // If there is no newline, it must be the end of file on the same line.
            if (!this->m_parser.matchLine()) {
                this->m_parser.consume(TokenType::TOKEN_EOF, "Expect end of file.");
                break;
            }
        }
        this->m_emit.emitOp(Opcode::END_MODULE);
    }
    this->m_emit.emitOp(Opcode::RETURN);
    // See if there are any implicitly declared module-level variables that never
    // got an explicit definition. They will have values that are numbers
    // indicating the line where the variable was first used.
    for (int i = numExistingVariables; i < module->getVariableCount(); i++) {
        if (module->getVariable(i).isNum()) {
            // Synthesize a token for the original use site.
            this->m_parser.previousToken().type = TokenType::NAME;
            this->m_parser.previousToken().str = module->getVariableName(i);
            this->m_parser.previousToken().line = (int) module->getVariable(i).asNum();
            this->m_parser.parseError("Variable is used but not defined.");
        }
    }
    return this->m_emit.finalizeCompilation("(script)");
}

SIGIL_CODE void Compiler::expression() {
    this->parsePrecedence(Precedence::LOWEST);
}

SIGIL_CODE void Compiler::parsePrecedence(Precedence precedence) {
    this->m_parser.progressToken();
    GrammarRule& rule = this->getRule(this->m_parser.previousToken().type);
    if (rule.prefix == nullptr) {
        this->m_parser.parseError("Expected expression.");
        return;
    }
    // Track if the precendence of the surrounding expression is low enough to
    // allow an assignment inside this one. We can't compile an assignment like
    // a normal expression because it requires us to handle the LHS specially --
    // it needs to be an lvalue, not an rvalue. So, for each of the kinds of
    // expressions that are valid lvalues -- names, subscripts, fields, etc. --
    // we pass in whether or not it appears in a context loose enough to allow
    // "=". If so, it will parse the "=" itself and handle it appropriately.
    bool canAssign = precedence <= Precedence::CONDITIONAL;
    rule.prefix(*this, this->m_parser, this->m_emit, rule, canAssign);
    while (precedence <= this->getRule(this->m_parser.currentToken().type).precedence) {
        this->m_parser.progressToken();
        rule = this->getRule(this->m_parser.previousToken().type);
        rule.infix(*this, this->m_parser, this->m_emit, rule, canAssign);
    }
}

SIGIL_CODE GrammarRule& Compiler::getRule(TokenType type) {
    return GrammarRule::s_rules[static_cast<u8>(type)];
}

SIGIL_CODE void Compiler::definition() {
    if (this->m_parser.match(TokenType::CLASS)) {
        ClassDefinition clsdef(*this, this->m_parser, this->m_emit, false);
        clsdef.compile();
        return;
    } else if (this->m_parser.match(TokenType::FOREIGN)) {
        this->m_parser.consume(TokenType::CLASS, "Expect 'class' after 'foreign'.");
        ClassDefinition clsdef(*this, this->m_parser, this->m_emit, true);
        clsdef.compile();
        return;
    }
    if (this->m_parser.match(TokenType::IMPORT)) {
        ImportDefinition importdef(*this, this->m_parser, this->m_emit);
        importdef.compile();
    } else if (this->m_parser.match(TokenType::VAR)) {
        VariableDefinition vardef(*this, this->m_parser, this->m_emit);
        vardef.compile();
    } else this->statement();
}

SIGIL_CODE void Compiler::statement() {
    if (this->m_parser.match(TokenType::BREAK)) {
        if (this->m_loop == nullptr) {
            this->m_parser.parseError("Cannot use 'break' outside of a loop.");
            return;
        }
        // Since we will be jumping out of the scope, make sure any locals in it
        // are discarded first.
        this->m_emit.discardLocals(this->m_loop->getScopeDepth() + 1);
        // Emit a placeholder instruction for the jump to the end of the body. When
        // we're done compiling the loop body and know where the end is, we'll
        // replace these with `Opcode::JUMP` instructions with appropriate offsets.
        // We use `Opcode::END` here because that can't occur in the middle of
        // bytecode.
        this->m_emit.emitJump(Opcode::END);
    }
    else if (this->m_parser.match(TokenType::CONTINUE)) {
        if (this->m_loop == nullptr) {
            this->m_parser.parseError("Cannot use 'continue' outside of a loop.");
            return;
        }
        // Since we will be jumping out of the scope, make sure any locals in it
        // are discarded first.
        this->m_emit.discardLocals(this->m_loop->getScopeDepth() + 1);
        // emit a jump back to the top of the loop
        int loopOffset = this->m_emit.getBytecodeSize() - this->m_loop->getStart() + 2;
        this->m_emit.emitShortArg(Opcode::LOOP, loopOffset);
    }
    else if (this->m_parser.match(TokenType::FOR)) {
        ForStatement forstat(*this, this->m_parser, this->m_emit);
        forstat.compile();
    }
    else if (this->m_parser.match(TokenType::IF)) {
        IfStatement ifstat(*this, this->m_parser, this->m_emit);
        ifstat.compile();
    }
    else if (this->m_parser.match(TokenType::RETURN)) {
        // Compile the return value.
        if (this->m_parser.peek() == TokenType::LINE) {
            // If there's no expression after return, initializers should 
            // return 'this' and regular methods should return null
            Opcode result = this->m_isInitializer ? Opcode::LOAD_LOCAL_0 : Opcode::NIL;
            this->m_emit.emitOp(result);
        }
        else {
            if (this->m_isInitializer) {
                this->m_parser.parseError("A constructor cannot return a value.");
            }
            this->expression();
        }

        this->m_emit.emitOp(Opcode::RETURN);
    }
    else if (this->m_parser.match(TokenType::WHILE)) {
        WhileStatement whilestat(*this, this->m_parser, this->m_emit);
        whilestat.compile();
    }
    else if (this->m_parser.match(TokenType::LEFT_BRACE)) {
        // Block statement.
        this->m_emit.pushScope();
        if (this->finishBlock()) {
            // Block was an expression, so discard it.
            this->m_emit.emitOp(Opcode::POP);
        }
        this->m_emit.popScope();
    }
    else {
        // Expression statement.
        this->expression();
        this->m_emit.emitOp(Opcode::POP);
    }
}

SIGIL_CODE bool Compiler::finishBlock() {
    // Empty blocks do nothing.
    if (this->m_parser.match(TokenType::RIGHT_BRACE)) return false;
    // If there's no line after the "{", it's a single-expression body.
    if (!this->m_parser.matchLine()) {
        this->expression();
        this->m_parser.consume(TokenType::RIGHT_BRACE, "Expect '}' at end of block.");
        return true;
    }
    // Empty blocks (with just a newline inside) do nothing.
    if (this->m_parser.match(TokenType::RIGHT_BRACE)) return false;
    // Compile the definition list.
    do {
        this->definition();
        this->m_parser.consumeLine("Expect newline after statement.");
    } while (this->m_parser.peek() != TokenType::RIGHT_BRACE && this->m_parser.peek() != TokenType::TOKEN_EOF);

    this->m_parser.consume(TokenType::RIGHT_BRACE, "Expect '}' at end of block.");
    return false;
}

SIGIL_CODE void Compiler::finishBody() {
    bool isExpressionBody = this->finishBlock();
    if (this->m_isInitializer) {
        // If the initializer body evaluates to a value, discard it.
        if (isExpressionBody) this->m_emit.emitOp(Opcode::POP);
        // The receiver is always stored in the first local slot.
        this->m_emit.emitOp(Opcode::LOAD_LOCAL_0);
    } else if (!isExpressionBody) {
        // Implicitly return null in statement bodies.
        this->m_emit.emitOp(Opcode::NIL);
    }
    this->m_emit.emitOp(Opcode::RETURN);
}

SIGIL_CODE void Compiler::bindMethodCode(ObjClass& classObj, ObjFn& fn) {
    int ip = 0;
    int constant = 0;
    for (;;) {
        Opcode instruction = (Opcode)fn.getCode()[ip];
        switch (instruction) {
            case Opcode::LOAD_FIELD:
            case Opcode::STORE_FIELD:
            case Opcode::LOAD_FIELD_THIS:
            case Opcode::STORE_FIELD_THIS:
                // Shift this class's fields down past the inherited ones. We don't
                // check for overflow here because we'll see if the number of fields
                // overflows when the subclass is created.
                fn.getCode()[ip + 1] += classObj.superclass->numFields;
                break;
            case Opcode::SUPER_0:
            case Opcode::SUPER_1:
            case Opcode::SUPER_2:
            case Opcode::SUPER_3:
            case Opcode::SUPER_4:
            case Opcode::SUPER_5:
            case Opcode::SUPER_6:
            case Opcode::SUPER_7:
            case Opcode::SUPER_8:
            case Opcode::SUPER_9:
            case Opcode::SUPER_10:
            case Opcode::SUPER_11:
            case Opcode::SUPER_12:
            case Opcode::SUPER_13:
            case Opcode::SUPER_14:
            case Opcode::SUPER_15:
            case Opcode::SUPER_16:
                // Fill in the constant slot with a reference to the superclass.
                constant = (fn.getCode()[ip + 3] << 8) | fn.getCode()[ip + 4];
                fn.getConstants()[constant] = Value(classObj.superclass);
                break;
            case Opcode::CLOSURE:
                // Bind the nested closure too.
                constant = (fn.getCode()[ip + 1] << 8) | fn.getCode()[ip + 2];
                Compiler::bindMethodCode(classObj, *((ObjFn*) fn.getConstants()[constant].asObj()));
                break;
            case Opcode::END:
                return;
            default:
                // Other instructions are unaffected, so just skip over them.
                break;
        }
        ip += 1 + getByteCountForArguments(fn.getCode(), fn.getConstants(), ip);
    }
}

}