#include "compiler.h"

#include "opcodes.h"

#if DEBUG_DUMP_COMPILED_CODE
    #include "utils/debug.h"
#endif

namespace Cardinal {
CRD_CODE Compiler::Compiler(CardinalInterpreter* obj, bool isMethod, Compiler* parent, Parser* parser): parser(parser), parent(parent)  {
    if (isMethod) this->locals[0] = Local{"this", 4, -1, false};
    else this->locals[0] = Local{nullptr, 0, -1, false};
    if (parent == nullptr) this->scopeDepth = -1;
    else this->scopeDepth = 0;
    this->obj = obj;
}

CRD_CODE void Compiler::init() {
    this->module = this->parent->module;
    this->emit.setFunction(ObjFn::create(this->obj, this->module, this->numLocals));
    this->emit.init(this->parser, this->obj);
    this->attributes = ObjMap::create(this->obj);
}

CRD_CODE ObjFn* Compiler::compile(ObjModule* module, const char* source, bool isExpression, bool printErrors) {
    // Skip the UTF-8 BOM if there is one.
    if (strncmp(source, "\xEF\xBB\xBF", 3) == 0) source += 3;
    Parser p(this->obj, module, source, printErrors);
    this->obj->compiler = this;
    this->parser = &p;
    this->module = module;
    this->emit.setFunction(ObjFn::create(this->obj, this->module, this->numLocals));
    this->emit.init(this->parser, this->obj);
    this->attributes = ObjMap::create(this->obj);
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
    for (int i = numExistingVariables; i < this->module->variables.count; i++) {
        if (IS_NUM(this->module->variables.data[i])) {
            // Synthesize a token for the original use site.
            this->parser->previous->type = TokenType::NAME;
            this->parser->previous->start = this->module->variableNames.data[i]->value;
            this->parser->previous->length = this->module->variableNames.data[i]->length;
            this->parser->previous->line = (int) AS_NUM(this->module->variables.data[i]);
            this->parser->parseError("Variable is used but not defined.");
        }
    }
    return finalizeCompilation("(script)", 8);
}

CRD_CODE ObjFn* Compiler::finalizeCompilation(const char* debugName, int length) {
  // If we hit an error, don't finish the function since it's borked anyway.
    if (this->parser->hasError()) {
        this->obj->compiler = this->parent;
        return nullptr;
    }
    // Mark the end of the bytecode. Since it may contain multiple early returns,
    // we can't rely on (u8)Opcode::RETURN to tell us we're at the end.
    this->emit.emitOp(Opcode::END);
    this->emit.fn->bindName(this->obj, debugName, length);
    // In the function that contains this one, load the resulting function object.
    if (this->parent != nullptr) {
        int constant = this->parent->emit.addConstant(OBJ_VAL(this->emit.fn));
        // Wrap the function in a closure. We do this even if it has no upvalues so
        // that the VM can uniformly assume all called objects are closures. This
        // makes creating a function a little slower, but makes invoking them
        // faster. Given that functions are invoked more often than they are
        // created, this is a win.
        this->parent->emit.emitShortArg(Opcode::CLOSURE, constant);
        // Emit arguments for each upvalue to know whether to capture a local or
        // an upvalue.
        for (int i = 0; i < this->emit.fn->numUpvalues; i++) {
            this->parent->emit.emitByte(this->upvalues[i].isLocal ? 1 : 0);
            this->parent->emit.emitByte(this->upvalues[i].index);
        }
    }
    this->obj->compiler = this->parent;
    #if DEBUG_DUMP_COMPILED_CODE
        Debug::dumpCode(this->obj, this->emit.fn);
    #endif
    return this->emit.fn;
}

CRD_CODE void Compiler::expression() {
    this->parsePrecedence(PREC_LOWEST);
}

CRD_CODE void Compiler::definition() {
    if(this->parser->matchAttribute(this)) {
        this->definition();
        return;
    }
    if (this->parser->match(TokenType::CLASS)) {
        ClassDefinition clsdef(this, false);
        clsdef.compile();
        return;
    } else if (this->parser->match(TokenType::FOREIGN)) {
        this->parser->consume(TokenType::CLASS, "Expect 'class' after 'foreign'.");
        ClassDefinition clsdef(this, true);
        clsdef.compile();
        return;
    }
    this->disallowAttributes();
    if (this->parser->match(TokenType::IMPORT)) {
        ImportDefinition importdef(this);
        importdef.compile();
    } else if (this->parser->match(TokenType::VAR)) {
        VariableDefinition vardef(this);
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
        this->discardLocals(this->loop->scopeDepth + 1);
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
        this->discardLocals(this->loop->scopeDepth + 1);
        // emit a jump back to the top of the loop
        int loopOffset = this->emit.fn->code.count - this->loop->start + 2;
        this->emit.emitShortArg(Opcode::LOOP, loopOffset);
    }
    else if (this->parser->match(TokenType::FOR)) {
        ForStatement forstat(this);
        forstat.compile();
    }
    else if (this->parser->match(TokenType::IF)) {
        IfStatement ifstat(this);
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
        WhileStatement whilestat(this);
        whilestat.compile();
    }
    else if (this->parser->match(TokenType::LEFT_BRACE)) {
        // Block statement.
        this->pushScope();
        if (this->finishBlock()) {
            // Block was an expression, so discard it.
            this->emit.emitOp(Opcode::POP);
        }
        this->popScope();
    }
    else {
        // Expression statement.
        this->expression();
        this->emit.emitOp(Opcode::POP);
    }
}

CRD_CODE void Compiler::parsePrecedence(Precedence precedence) {
    this->parser->nextToken();
    GrammarRule* rule = this->getRule(this->parser->previous->type);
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
    bool canAssign = precedence <= PREC_CONDITIONAL;
    rule->init(this);
    rule->prefix(rule, canAssign);
    while (precedence <= this->getRule(this->parser->current->type)->precedence) {
        this->parser->nextToken();
        rule = this->getRule(this->parser->previous->type);
        rule->init(this);
        rule->infix(rule, canAssign);
    }
}

CRD_CODE GrammarRule* Compiler::getRule(TokenType type) {
    return &GrammarRule::rules[(u8)type];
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

CRD_CODE int Compiler::addLocal(const char* name, int length) {
    Local* local = &this->locals[this->numLocals];
    local->name = name;
    local->length = length;
    local->depth = this->scopeDepth;
    local->isUpvalue = false;
    return this->numLocals++;
}

CRD_CODE int Compiler::declareVariable(Token* token) {
    if (token == nullptr) token = this->parser->previous;
    if (token->length > Compiler::MAX_VARIABLE_NAME) this->parser->parseError("Variable name cannot be longer than %d characters.",
              Compiler::MAX_VARIABLE_NAME);
    // Top-level module scope.
    if (this->scopeDepth == -1) {
        int line = -1;
        int symbol = this->module->defineVariable(this->obj, token->start, token->length, NULL_VAL, &line);
        if (symbol == -1) this->parser->parseError("Module variable is already defined.");
        else if (symbol == -2) this->parser->parseError("Too many module variables defined.");
        else if (symbol == -3) this->parser->parseError("Variable '%.*s' referenced before this definition (first use at line %d).",
                  token->length, token->start, line);
        return symbol;
    }
    // See if there is already a variable with this name declared in the current
    // scope. (Outer scopes are OK: those get shadowed.)
    for (int i = this->numLocals - 1; i >= 0; i--) {
        Local* local = &this->locals[i];
        // Once we escape this scope and hit an outer one, we can stop.
        if (local->depth < this->scopeDepth) break;
        if (local->length == token->length &&
            memcmp(local->name, token->start, token->length) == 0) {
            this->parser->parseError("Variable is already declared in this scope.");
            return i;
        }
    }
    if (this->numLocals == Compiler::MAX_LOCALS) {
        this->parser->parseError("Cannot declare more than %d variables in one scope.",
              Compiler::MAX_LOCALS);
        return -1;
    }
    return this->addLocal(token->start, token->length);
}

CRD_CODE int Compiler::declareNamedVariable() {
    this->parser->consume(TokenType::NAME, "Expect variable name.");
    return declareVariable(nullptr);
}

CRD_CODE void Compiler::defineVariable(int symbol) {
    // Store the variable. If it's a local, the result of the initializer is
    // in the correct slot on the stack already so we're done.
    if (this->scopeDepth >= 0) return;
    // It's a module-level variable, so store the value in the module slot and
    // then discard the temporary for the initializer.
    this->emit.emitShortArg(Opcode::STORE_MODULE_VAR, symbol);
    this->emit.emitOp(Opcode::POP);
}

CRD_CODE void Compiler::pushScope() {
    this->scopeDepth++;
}

CRD_CODE void Compiler::loadCoreVariable(const char* name) {
    int symbol = this->module->variableNames.find(name, strlen(name));
    ASSERT(symbol != -1, "Should have already defined core name.");
    this->emit.emitShortArg(Opcode::LOAD_MODULE_VAR, symbol);
}

CRD_CODE Compiler* Compiler::getEnclosingClassCompiler() {
    Compiler* comp = this;
    while (comp != nullptr) {
        if (comp->enclosingClass != nullptr) return comp;
        comp = comp->parent;
    }
    return nullptr;
}

CRD_CODE void Compiler::loadThis() {
    Variable var(this, "this", 4);
    var.loadVariable();
}

CRD_CODE int Compiler::resolveLocal(const char* name, int length) {
    // Look it up in the local scopes. Look in reverse order so that the most
    // nested variable is found first and shadows outer ones.
    for (int i = this->numLocals - 1; i >= 0; i--) {
        if (this->locals[i].length == length &&
            memcmp(name, this->locals[i].name, length) == 0) {
            return i;
        }
    }
    return -1;
}

CRD_CODE int Compiler::findUpvalue(const char* name, int length) {
    // If we are at the top level, we didn't find it.
    if (this->parent == nullptr) return -1;
    // If we hit the method boundary (and the name isn't a static field), then
    // stop looking for it. We'll instead treat it as a self send.
    if (name[0] != '_' && this->parent->enclosingClass != nullptr) return -1;
    // See if it's a local variable in the immediately enclosing function.
    int local = this->parent->resolveLocal(name, length);
    if (local != -1) {
        // Mark the local as an upvalue so we know to close it when it goes out of
        // scope.
        this->parent->locals[local].isUpvalue = true;
        return this->addUpvalue(true, local);
    }
    // See if it's an upvalue in the immediately enclosing function. In other
    // words, if it's a local variable in a non-immediately enclosing function.
    // This "flattens" closures automatically: it adds upvalues to all of the
    // intermediate functions to get from the function where a local is declared
    // all the way into the possibly deeply nested function that is closing over
    // it.
    int upvalue = this->parent->findUpvalue(name, length);
    if (upvalue != -1) return this->addUpvalue(false, upvalue);
    // If we got here, we walked all the way up the parent chain and couldn't
    // find it.
    return -1;
}

CRD_CODE void Compiler::popScope() {
    int popped = this->discardLocals(this->scopeDepth);
    this->numLocals -= popped;
    this->emit.popSlots(popped);
    this->scopeDepth--;
}

CRD_CODE int Compiler::addUpvalue(bool isLocal, int index) {
    // Look for an existing one.
    for (int i = 0; i < this->emit.fn->numUpvalues; i++) {
        CompilerUpvalue* upvalue = &this->upvalues[i];
        if (upvalue->index == index && upvalue->isLocal == isLocal) return i;
    }
    // If we got here, it's a new upvalue.
    this->upvalues[this->emit.fn->numUpvalues].isLocal = isLocal;
    this->upvalues[this->emit.fn->numUpvalues].index = index;
    return this->emit.fn->numUpvalues++;
}

CRD_CODE int Compiler::discardLocals(int depth) {
    ASSERT(this->scopeDepth > -1, "Cannot exit top-level scope.");
    int local = this->numLocals - 1;
    while (local >= 0 && this->locals[local].depth >= depth) {
        // If the local was closed over, make sure the upvalue gets closed when it
        // goes out of scope on the stack. We use emitByte() and not emitOp() here
        // because we don't want to track that stack effect of these pops since the
        // variables are still in scope after the break.
        if (this->locals[local].isUpvalue) this->emit.emitByte((u8)Opcode::CLOSE_UPVALUE);
        else this->emit.emitByte((u8)Opcode::POP);
        local--;
    }
    return this->numLocals - local - 1;
}

CRD_CODE void Compiler::disallowAttributes() {
    if (this->numAttributes > 0) {
        this->parser->parseError("Attributes can only specified before a class or a method");
        this->attributes->clear(this->obj);
        this->numAttributes = 0;
    }
}

CRD_CODE void Compiler::addToAttributeGroup(Value group, Value key, Value value) {
    CardinalInterpreter* vm = this->obj;
    if (IS_OBJ(group)) vm->pushRoot(AS_OBJ(group));
    if (IS_OBJ(key)) vm->pushRoot(AS_OBJ(key));
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    Value groupMapValue = this->attributes->get(group);
    if (IS_UNDEFINED(groupMapValue)) {
        groupMapValue = OBJ_VAL(ObjMap::create(vm));
        this->attributes->set(vm, group, groupMapValue);
    }
    // we store them as a map per so we can maintain duplicate keys
    // group = { key:[value, ...], }
    ObjMap* groupMap = AS_MAP(groupMapValue);
    // var keyItems = group[key]
    // if(!keyItems) keyItems = group[key] = []
    Value keyItemsValue = groupMap->get(key);
    if (IS_UNDEFINED(keyItemsValue)) {
        keyItemsValue = OBJ_VAL(ObjList::create(vm, 0));
        groupMap->set(vm, key, keyItemsValue);
    }
    // keyItems.add(value)
    ObjList* keyItems = AS_LIST(keyItemsValue);
    keyItems->elements.write(vm, value);
    if (IS_OBJ(group)) vm->popRoot();
    if (IS_OBJ(key)) vm->popRoot();
    if (IS_OBJ(value)) vm->popRoot();
}

CRD_CODE void Compiler::copyMethodAttributes(bool isForeign, bool isStatic, const char* fullSignature, i32 length, ClassInfo* encl) {
    this->numAttributes = 0;
    if(this->attributes->count == 0) return;
    ObjMap* methodAttr = ObjMap::create(this->obj);
    this->obj->pushRoot((Obj*)methodAttr);
    this->copyAttributes(methodAttr);
    // Include 'foreign static ' in front as needed
    i32 fullLength = length;
    if (isForeign) fullLength += 8;
    if (isStatic) fullLength += 7;
    char fullSignatureWithPrefix[Signature::MAX_METHOD_SIGNATURE + 8 + 7];
    const char* foreignPrefix = isForeign ? "foreign " : "";
    const char* staticPrefix = isStatic ? "static " : "";
    sprintf(fullSignatureWithPrefix, "%s%s%.*s", foreignPrefix, staticPrefix,
            length, fullSignature);
    fullSignatureWithPrefix[fullLength] = '\0';
    if (encl->methodAttributes == nullptr) {
        encl->methodAttributes = ObjMap::create(this->obj);
    }
    // Store the method attributes in the class map
    Value key = ObjString::create(this->obj, fullSignatureWithPrefix, fullLength);
    encl->methodAttributes->set(this->obj, key, OBJ_VAL(methodAttr));
    this->obj->popRoot();
}

CRD_CODE void Compiler::copyAttributes(ObjMap* into) {
    this->numAttributes = 0;
    if(this->attributes->count == 0) return;
    if (into == nullptr) return;
    // Note we copy the actual values as is since we'll take ownership
    // and clear the original map
    for (u32 attrIdx = 0; attrIdx < this->attributes->capacity; attrIdx++) {
        const MapEntry* attrEntry = &this->attributes->entries[attrIdx];
        if (IS_UNDEFINED(attrEntry->key)) continue;
        into->set(this->obj, attrEntry->key, attrEntry->value);
    }
    this->attributes->clear(this->obj);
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