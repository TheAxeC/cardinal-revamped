#include "compiler.h"

#include "opcodes.h"
#include <format>
#if DEBUG_DUMP_COMPILED_CODE
    #include "utils/debug.h"
#endif

namespace Cardinal {

CRD_CODE Compiler::Compiler(Interpreter* obj, bool isMethod, Compiler* parent, Parser* parser): parser(parser)  {
    if (parent) this->emit.parent = &parent->emit;
    if (isMethod) this->emit.locals[0] = Local{"this", 4, -1, false};
    else this->emit.locals[0] = Local{nullptr, 0, -1, false};
    if (parent == nullptr) this->emit.scopeDepth = -1;
    else this->emit.scopeDepth = 0;
    this->obj = obj;
}

CRD_CODE void Compiler::init() {
    this->emit.setModule(this->emit.parent->getModule());
    this->emit.setFunction(ObjFn::create(this->obj, this->emit.getModule(), this->emit.getNumLocals()));
    this->emit.init(this->parser, this->obj);
}

CRD_CODE ObjFn* Compiler::compile(ObjModule* module, const char* source, bool isExpression, bool printErrors) {
    // Skip the UTF-8 BOM if there is one.
    // if (strncmp(source, "\xEF\xBB\xBF", 3) == 0) source += 3;
    std::string_view name = module->name ? std::string_view((const char*) &module->name->value) : "<unknown>";
    Parser p(source, printErrors, name, this->obj->config.errorFn);
    this->obj->compiler = &emit;
    this->parser = &p;
    this->emit.setModule(module);
    this->emit.setFunction(ObjFn::create(this->obj, this->emit.getModule(), this->emit.getNumLocals()));
    this->emit.init(this->parser, this->obj);
    // Read the first token into next
    this->parser->nextToken();
    // Copy next -> current
    this->parser->nextToken();
    int numExistingVariables = module->variables.count;
    this->parser->ignoreNewlines();
    if (isExpression) {
        this->expression();
        this->parser->consume(TokenType::TOKEN_EOF, "Expect end of expression.");
    }
    else {
        while (!this->parser->match(TokenType::TOKEN_EOF)) {
            this->definition();
            // If there is no newline, it must be the end of file on the same line.
            if (!this->parser->matchLine()) {
                this->parser->consume(TokenType::TOKEN_EOF, "Expect end of file.");
                break;
            }
        }
        this->emit.emitOp(Opcode::END_MODULE);
    }
    this->emit.emitOp(Opcode::RETURN);
    // See if there are any implicitly declared module-level variables that never
    // got an explicit definition. They will have values that are numbers
    // indicating the line where the variable was first used.
    for (int i = numExistingVariables; i < this->emit.getModule()->variables.count; i++) {
        if (IS_NUM(this->emit.getModule()->variables.data[i])) {
            // Synthesize a token for the original use site.
            this->parser->seePrevious().type = TokenType::NAME;
            this->parser->seePrevious().start = this->emit.getModule()->variableNames.data[i]->value;
            this->parser->seePrevious().length = this->emit.getModule()->variableNames.data[i]->length;
            this->parser->seePrevious().line = (int) AS_NUM(this->emit.getModule()->variables.data[i]);
            this->parser->parseError("Variable is used but not defined.");
        }
    }
    return finalizeCompilation("(script)", 8);
}

CRD_CODE ObjFn* Compiler::finalizeCompilation(const char* debugName, int length) {
  // If we hit an error, don't finish the function since it's borked anyway.
    if (this->parser->hasError()) {
        this->obj->compiler = this->emit.parent;
        return nullptr;
    }
    // Mark the end of the bytecode. Since it may contain multiple early returns,
    // we can't rely on (u8)Opcode::RETURN to tell us we're at the end.
    this->emit.emitOp(Opcode::END);
    this->emit.fn->bindName(this->obj, debugName, length);
    // In the function that contains this one, load the resulting function object.
    if (this->emit.parent != nullptr) {
        int constant = this->emit.parent->addConstant(OBJ_VAL(this->emit.fn));
        // Wrap the function in a closure. We do this even if it has no upvalues so
        // that the VM can uniformly assume all called objects are closures. This
        // makes creating a function a little slower, but makes invoking them
        // faster. Given that functions are invoked more often than they are
        // created, this is a win.
        this->emit.parent->emitShortArg(Opcode::CLOSURE, constant);
        // Emit arguments for each upvalue to know whether to capture a local or
        // an upvalue.
        for (int i = 0; i < this->emit.fn->numUpvalues; i++) {
            this->emit.parent->emitByte(this->emit.upvalues[i].isLocal ? 1 : 0);
            this->emit.parent->emitByte(this->emit.upvalues[i].index);
        }
    }
    this->obj->compiler = this->emit.parent;
    #if DEBUG_DUMP_COMPILED_CODE
        Debug::dumpCode(this->obj, this->emit.fn);
    #endif
    return this->emit.fn;
}

CRD_CODE void Compiler::expression() {
    this->parsePrecedence(Precedence::LOWEST);
}

CRD_CODE void Compiler::definition() {
    if (this->parser->match(TokenType::CLASS)) {
        ClassDefinition clsdef(*this, *this->parser, this->emit, false);
        clsdef.compile();
        return;
    } else if (this->parser->match(TokenType::FOREIGN)) {
        this->parser->consume(TokenType::CLASS, "Expect 'class' after 'foreign'.");
        ClassDefinition clsdef(*this, *this->parser, this->emit, true);
        clsdef.compile();
        return;
    }
    if (this->parser->match(TokenType::IMPORT)) {
        ImportDefinition importdef(*this, *this->parser, this->emit);
        importdef.compile();
    } else if (this->parser->match(TokenType::VAR)) {
        VariableDefinition vardef(*this, *this->parser, this->emit);
        vardef.compile();
    } else this->statement();
}

CRD_CODE void Compiler::statement() {
    if (this->parser->match(TokenType::BREAK)) {
        if (this->loop == nullptr) {
            this->parser->parseError("Cannot use 'break' outside of a loop.");
            return;
        }
        // Since we will be jumping out of the scope, make sure any locals in it
        // are discarded first.
        this->emit.discardLocals(this->loop->getScopeDepth() + 1);
        // Emit a placeholder instruction for the jump to the end of the body. When
        // we're done compiling the loop body and know where the end is, we'll
        // replace these with `(u8)Opcode::JUMP` instructions with appropriate offsets.
        // We use `(u8)Opcode::END` here because that can't occur in the middle of
        // bytecode.
        this->emit.emitJump(Opcode::END);
    }
    else if (this->parser->match(TokenType::CONTINUE)) {
        if (this->loop == nullptr) {
            this->parser->parseError("Cannot use 'continue' outside of a loop.");
            return;
        }
        // Since we will be jumping out of the scope, make sure any locals in it
        // are discarded first.
        this->emit.discardLocals(this->loop->getScopeDepth() + 1);
        // emit a jump back to the top of the loop
        int loopOffset = this->emit.fn->code.count - this->loop->getStart() + 2;
        this->emit.emitShortArg(Opcode::LOOP, loopOffset);
    }
    else if (this->parser->match(TokenType::FOR)) {
        ForStatement forstat(*this, *this->parser, this->emit);
        forstat.compile();
    }
    else if (this->parser->match(TokenType::IF)) {
        IfStatement ifstat(*this, *this->parser, this->emit);
        ifstat.compile();
    }
    else if (this->parser->match(TokenType::RETURN)) {
        // Compile the return value.
        if (this->parser->peek() == TokenType::LINE) {
            // If there's no expression after return, initializers should 
            // return 'this' and regular methods should return null
            Opcode result = this->isInitializer ? Opcode::LOAD_LOCAL_0 : Opcode::NIL;
            this->emit.emitOp(result);
        }
        else {
            if (this->isInitializer) {
                this->parser->parseError("A constructor cannot return a value.");
            }
            this->expression();
        }

        this->emit.emitOp(Opcode::RETURN);
    }
    else if (this->parser->match(TokenType::WHILE)) {
        WhileStatement whilestat(*this, *this->parser, this->emit);
        whilestat.compile();
    }
    else if (this->parser->match(TokenType::LEFT_BRACE)) {
        // Block statement.
        this->emit.pushScope();
        if (this->finishBlock()) {
            // Block was an expression, so discard it.
            this->emit.emitOp(Opcode::POP);
        }
        this->emit.popScope();
    }
    else {
        // Expression statement.
        this->expression();
        this->emit.emitOp(Opcode::POP);
    }
}

CRD_CODE void Compiler::parsePrecedence(Precedence precedence) {
    this->parser->nextToken();
    GrammarRule* rule = this->getRule(this->parser->seePrevious().type);
    if (rule->prefix == nullptr) {
        this->parser->parseError("Expected expression.");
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
    rule->prefix(*this, *this->parser, this->emit, *rule, canAssign);
    while (precedence <= this->getRule(this->parser->seeCurrent().type)->precedence) {
        this->parser->nextToken();
        rule = this->getRule(this->parser->seePrevious().type);
        rule->infix(*this, *this->parser, this->emit, *rule, canAssign);
    }
}

CRD_CODE GrammarRule* Compiler::getRule(TokenType type) {
    return &GrammarRule::s_rules[(u8)type];
}

CRD_CODE bool Compiler::finishBlock() {
    // Empty blocks do nothing.
    if (this->parser->match(TokenType::RIGHT_BRACE)) return false;
    // If there's no line after the "{", it's a single-expression body.
    if (!this->parser->matchLine()) {
        this->expression();
        this->parser->consume(TokenType::RIGHT_BRACE, "Expect '}' at end of block.");
        return true;
    }
    // Empty blocks (with just a newline inside) do nothing.
    if (this->parser->match(TokenType::RIGHT_BRACE)) return false;
    // Compile the definition list.
    do {
        this->definition();
        this->parser->consumeLine("Expect newline after statement.");
    } while (this->parser->peek() != TokenType::RIGHT_BRACE && this->parser->peek() != TokenType::TOKEN_EOF);

    this->parser->consume(TokenType::RIGHT_BRACE, "Expect '}' at end of block.");
    return false;
}

CRD_CODE void Compiler::finishBody() {
    bool isExpressionBody = this->finishBlock();
    if (this->isInitializer) {
        // If the initializer body evaluates to a value, discard it.
        if (isExpressionBody) this->emit.emitOp(Opcode::POP);
        // The receiver is always stored in the first local slot.
        this->emit.emitOp(Opcode::LOAD_LOCAL_0);
    } else if (!isExpressionBody) {
        // Implicitly return null in statement bodies.
        this->emit.emitOp(Opcode::NIL);
    }
    this->emit.emitOp(Opcode::RETURN);
}

CRD_CODE void Compiler::bindMethodCode(ObjClass* classObj, ObjFn* fn) {
    int ip = 0;
    int constant = 0;
    for (;;) {
        Opcode instruction = (Opcode)fn->code.data[ip];
        switch (instruction) {
            case Opcode::LOAD_FIELD:
            case Opcode::STORE_FIELD:
            case Opcode::LOAD_FIELD_THIS:
            case Opcode::STORE_FIELD_THIS:
                // Shift this class's fields down past the inherited ones. We don't
                // check for overflow here because we'll see if the number of fields
                // overflows when the subclass is created.
                fn->code.data[ip + 1] += classObj->superclass->numFields;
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
                constant = (fn->code.data[ip + 3] << 8) | fn->code.data[ip + 4];
                fn->constants.data[constant] = OBJ_VAL(classObj->superclass);
                break;
            case Opcode::CLOSURE:
                // Bind the nested closure too.
                constant = (fn->code.data[ip + 1] << 8) | fn->code.data[ip + 2];
                Compiler::bindMethodCode(classObj, AS_FN(fn->constants.data[constant]));
                break;
            case Opcode::END:
                return;
            default:
                // Other instructions are unaffected, so just skip over them.
                break;
        }
        ip += 1 + getByteCountForArguments(fn->code, fn->constants, ip);
    }
}
} // namespace Cardinal