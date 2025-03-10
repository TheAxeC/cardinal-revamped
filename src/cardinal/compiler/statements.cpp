#include "statements.h"

#include <format>
#include "compiler.h"
#include "parser.h"

namespace Cardinal {

// Returns the number of bytes for the arguments to the instruction 
// at [ip] in [fn]'s bytecode.
CRD_CODE extern int getByteCountForArguments(const Buffer<u8>& bytecode, Buffer<Value>& constants, int ip) {
    int byteCnt = opcodeInfos[bytecode.data[ip]].argCount;
    if (byteCnt < 0) {
        int constant = (bytecode.data[ip + 1] << 8) | bytecode.data[ip + 2];
        ObjFn* loadedFn = AS_FN(constants.data[constant]);
        // There are two bytes for the constant, then two for each upvalue.
        byteCnt = 2 + (loadedFn->numUpvalues * 2);
    }
    return byteCnt;
};


CRD_CODE const int Signature::MAX_PARAMETERS = 16;

CRD_CODE Signature::Signature(Compiler* comp, SignatureType type) {
    // Get the token for the method name.
    Token& token = comp->parser->seePrevious();
    this->name = token.start;
    this->length = token.length;
    this->type = type;
    this->arity = 0;
    this->comp = comp;
    if (this->length > Signature::MAX_METHOD_NAME) {
        comp->parser->parseError(std::format("Method names cannot be longer than {} characters.", Signature::MAX_METHOD_NAME));
        this->length = Signature::MAX_METHOD_NAME;
    }
}

// Appends characters to [name] (and updates [length]) for [numParams] "_"
// surrounded by [leftBracket] and [rightBracket].
CRD_CODE void Signature::signatureParameterList(char name[Signature::MAX_METHOD_SIGNATURE], int* length,
                                   int numParams, char leftBracket, char rightBracket) {
    name[(*length)++] = leftBracket;
    // This function may be called with too many parameters. When that happens,
    // a compile error has already been reported, but we need to make sure we
    // don't overflow the string too, hence the MAX_PARAMETERS check.
    for (int i = 0; i < numParams && i < MAX_PARAMETERS; i++) {
        if (i > 0) name[(*length)++] = ',';
        name[(*length)++] = '_';
    }
    name[(*length)++] = rightBracket;
}

// Fills [name] with the stringified version of [signature] and updates
// [length] to the resulting length.
CRD_CODE void Signature::signatureToString(char name[Signature::MAX_METHOD_SIGNATURE], int* length) {
    *length = 0;
    // Build the full name from the signature.
    memcpy(name + *length, this->name, this->length);
    *length += this->length;
    switch (this->type) {
    case SIG_METHOD:
        this->signatureParameterList(name, length, this->arity, '(', ')');
        break;
    case SIG_GETTER:
        // The signature is just the name.
        break;
    case SIG_SETTER:
        name[(*length)++] = '=';
        this->signatureParameterList(name, length, 1, '(', ')');
        break;
    case SIG_SUBSCRIPT:
        this->signatureParameterList(name, length, this->arity, '[', ']');
        break;
    case SIG_SUBSCRIPT_SETTER:
        this->signatureParameterList(name, length, this->arity - 1, '[', ']');
        name[(*length)++] = '=';
        this->signatureParameterList(name, length, 1, '(', ')');
        break;
    case SIG_INITIALIZER:
        memcpy(name, "init ", 5);
        memcpy(name + 5, this->name, this->length);
        *length = 5 + this->length;
        this->signatureParameterList(name, length, this->arity, '(', ')');
        break;
    }
}

// Gets the symbol for a method with [signature].
CRD_CODE int Signature::signatureSymbol() {
    // Build the full name from the signature.
    char name[Signature::MAX_METHOD_SIGNATURE];
    int length;
    this->signatureToString(name, &length);
    return this->comp->obj->methodNames.ensure(this->comp->obj, name, length);
}

CRD_CODE void Signature::call(Opcode instruction) {
    int symbol = this->signatureSymbol();
    this->comp->emit.emitShortArg((Opcode)((u8)instruction + this->arity), symbol);
    // Super calls need to be statically bound to the class's superclass. This
    // ensures we call the right method even when a method containing a super
    // call is inherited by another subclass.
    // We bind it at class definition time by storing a reference to the
    // superclass in a constant. So, here, we create a slot in the constant
    // table and store NULL in it. When the method is bound, we'll look up the
    // superclass then and store it in the constant slot.
    if (instruction == Opcode::SUPER_0) this->comp->emit.emitShort(this->comp->emit.addConstant(NULL_VAL));
}

// Compiles an (optional) argument list for a method call with [methodSignature]
// and then calls it.
CRD_CODE void Signature::methodCall(Opcode instruction) {
    // Make a new signature that contains the updated arity and type based on
    // the arguments we find.
    Signature called = { this->name, this->length, SIG_GETTER, 0, this->comp };
    // Parse the argument list, if any.
    if (this->comp->parser->match(TokenType::LEFT_PAREN)) {
        called.type = SIG_METHOD;
        // Allow new line before an empty argument list
        this->comp->parser->ignoreNewlines();
        // Allow empty an argument list.
        if (this->comp->parser->peek() != TokenType::RIGHT_PAREN) called.finishArgOrParamList(true);
        this->comp->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after arguments.");
    }
    // Parse the block argument, if any.
    if (this->comp->parser->match(TokenType::LEFT_BRACE)) {
        // Include the block argument in the arity.
        called.type = SIG_METHOD;
        called.arity++;
        Compiler fnCompiler(this->comp->obj, false, this->comp, this->comp->parser);
        fnCompiler.init();
        // Make a dummy signature to track the arity.
        Signature fnSignature = { "", 0, SIG_METHOD, 0, &fnCompiler };
        // Parse the parameter list, if any.
        if (this->comp->parser->match(TokenType::PIPE)) {
            fnSignature.finishArgOrParamList(false);
            this->comp->parser->consume(TokenType::PIPE, "Expect '|' after function parameters.");
        }
        fnCompiler.emit.fn->arity = fnSignature.arity;
        fnCompiler.finishBody(); 
        // Name the function based on the method its passed to.
        char blockName[Signature::MAX_METHOD_SIGNATURE + 15];
        int blockLength;
        this->signatureToString(blockName, &blockLength);
        memmove(blockName + blockLength, " block argument", 16);
        fnCompiler.finalizeCompilation(blockName, blockLength + 15);
    }
    // If this is a super() call for an initializer, make sure we got an actual
    // argument list.
    if (this->type == SIG_INITIALIZER) {
        if (called.type != SIG_METHOD) this->comp->parser->parseError("A superclass constructor must have an argument list.");
        called.type = SIG_INITIALIZER;
    }
    called.call(instruction);
}

// Parses a comma-separated list of arguments. Modifies [signature] to include
// the arity of the argument list.
CRD_CODE void Signature::finishArgOrParamList(bool isArgList) {
    do {
        this->comp->parser->ignoreNewlines();
        this->validateNumParameters(++this->arity);
        if (isArgList) this->comp->expression();
        else this->comp->declareNamedVariable();
    } while (this->comp->parser->match(TokenType::COMMA));
    // Allow a newline before the closing delimiter.
    if (isArgList) this->comp->parser->ignoreNewlines();
}

// The VM can only handle a certain number of parameters, so check that we
// haven't exceeded that and give a usable error.
CRD_CODE void Signature::validateNumParameters(int numArgs) {
    // Only show an error at exactly max + 1 so that we can keep parsing the
    // parameters and minimize cascaded errors.
    if (numArgs == Signature::MAX_PARAMETERS + 1) this->comp->parser->parseError(std::format("Methods cannot have more than {} parameters.", Signature::MAX_PARAMETERS));
}

// Compiles an optional setter parameter in a method [signature].
// Returns `true` if it was a setter.
CRD_CODE bool Signature::maybeSetter() {
    // See if it's a setter.
    if (!this->comp->parser->match(TokenType::EQ)) return false;
    // It's a setter.
    if (this->type == SIG_SUBSCRIPT) this->type = SIG_SUBSCRIPT_SETTER;
    else this->type = SIG_SETTER;
    // Parse the value parameter.
    this->comp->parser->consume(TokenType::LEFT_PAREN, "Expect '(' after '='.");
    this->comp->declareNamedVariable();
    this->comp->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after parameter name.");
    this->arity++;
    return true;
}

// Compiles a call whose name is the previously consumed token. This includes
// getters, method calls with arguments, and setter calls.
CRD_CODE void Signature::namedCall(Compiler* comp, bool canAssign, Opcode instruction) {
    // Get the token for the method name.
    Signature signature(comp, SIG_GETTER);
    if (canAssign && comp->parser->match(TokenType::EQ)) {
        comp->parser->ignoreNewlines();
        // Build the setter signature.
        signature.type = SIG_SETTER;
        signature.arity = 1;
        // Compile the assigned value.
        comp->expression();
        signature.call(instruction);
    }
    else {
        signature.methodCall(instruction);
        comp->parser->allowLineBeforeDot();
    }
}

/************************************************************************
 * EXPRESSIONS
 ************************************************************************
*/

CRD_CODE void infix_operator(GrammarRule* rule, bool canAssign) {
    // An infix operator cannot end an expression.
    rule->parser->ignoreNewlines();
    // Compile the right-hand side.
    rule->comp->parsePrecedence((Precedence)(rule->precedence + 1));
    // Call the operator method on the left-hand side.
    Signature signature = { rule->name, (int)strlen(rule->name), SIG_METHOD, 1, rule->comp };
    signature.call(Opcode::CALL_0);
}

CRD_CODE void prefix_unaryOp(GrammarRule* rule, bool canAssign) {
    // An infix operator cannot end an expression.
    rule->parser->ignoreNewlines();
    // Compile the right-hand side.
    rule->comp->parsePrecedence((Precedence)(PREC_UNARY + 1));
    // Call the operator method on the left-hand side.
    rule->comp->emit.callMethod(0, rule->name, 1);
}

CRD_CODE void signature_mixed(GrammarRule* rule, Signature* sign) {
    sign->type = SIG_GETTER;
    // If there is a parameter, it's an infix operator, otherwise it's unary.
    if (rule->parser->match(TokenType::LEFT_PAREN)) {
        // Add the RHS parameter.
        sign->type = SIG_METHOD;
        sign->arity = 1;
        // Parse the parameter name.
        rule->comp->declareNamedVariable();
        rule->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after parameter name.");
    }
}

CRD_CODE void signature_infix(GrammarRule* rule, Signature* sign) {
    // Add the RHS parameter.
    sign->type = SIG_METHOD;
    sign->arity = 1;
    // Parse the parameter name.
    rule->parser->consume(TokenType::LEFT_PAREN, "Expect '(' after operator name.");
    rule->comp->declareNamedVariable();
    rule->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after parameter name.");
}

CRD_CODE void signature_unary(GrammarRule* rule, Signature* sign) {
    // Do nothing. The name is already complete.
    sign->type = SIG_GETTER;
}

CRD_CODE void prefix_constant(GrammarRule* rule, bool canAssign, Opcode code) {
    Token& prev = rule->parser->seePrevious();
    if (prev.type == TokenType::NUMBER) rule->comp->emit.emitConstant(NUM_VAL(std::get<double>(prev.value.value)));
    else if (prev.type == TokenType::STRING) {
        const char* str = std::get<LexValue::str_type>(prev.value.value).data();
        int len = std::get<LexValue::str_type>(prev.value.value).length();
        rule->comp->emit.emitConstant(OBJ_VAL(ObjString::create(rule->comp->obj, str, len)));
    }
    else rule->comp->emit.emitOp(code);
}

CRD_CODE void infix_logical(GrammarRule* rule, bool canAssign, Opcode code) {
    rule->parser->ignoreNewlines();
    int jump = rule->comp->emit.emitJump(code);
    rule->comp->parsePrecedence(rule->precedence);
    rule->comp->emit.patchJump(jump);
}

CRD_CODE void infix_conditional(GrammarRule* rule, bool canAssign) {
    // Ignore newline after '?'.
    rule->parser->ignoreNewlines();
    // Jump to the else branch if the condition is false.
    int ifJump = rule->comp->emit.emitJump(Opcode::JUMP_IF);
    // Compile the then branch.
    rule->comp->parsePrecedence(PREC_CONDITIONAL);
    rule->parser->consume(TokenType::COLON, "Expect ':' after then branch of conditional operator.");
    rule->parser->ignoreNewlines();
    // Jump over the else branch when the if branch is taken.
    int elseJump = rule->comp->emit.emitJump(Opcode::JUMP);
    // Compile the else branch.
    rule->comp->emit.patchJump(ifJump);
    rule->comp->parsePrecedence(PREC_ASSIGNMENT);
    // Patch the jump over the else.
    rule->comp->emit.patchJump(elseJump);
}

CRD_CODE void infix_call(GrammarRule* rule, bool canAssign) {
    rule->parser->ignoreNewlines();
    rule->parser->consume(TokenType::NAME, "Expect method name after '.'.");
    Signature::namedCall(rule->comp, canAssign, Opcode::CALL_0);
}

// A parenthesized expression.
CRD_CODE void prefix_grouping(GrammarRule* rule, bool canAssign) {
    rule->comp->expression();
    rule->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after expression.");
}

CRD_CODE void prefix_listmap(GrammarRule* rule, bool canAssign, bool isList) {
    // Instantiate a new list.
    rule->comp->loadCoreVariable(isList ? "List" : "Map");
    rule->comp->emit.callMethod(0, "new()", 5);
    // Compile the list elements. Each one compiles to a ".add()" call.
    do {
        rule->parser->ignoreNewlines();
        // Stop if we hit the end of the list.
        TokenType type = isList ? TokenType::RIGHT_BRACKET : TokenType::RIGHT_BRACE;
        if (rule->parser->peek() == type) break;
        if (!isList) {
            // The key.
            rule->comp->parsePrecedence(PREC_UNARY);
            rule->parser->consume(TokenType::COLON, "Expect ':' after map key.");
            rule->parser->ignoreNewlines();
        }
        // The element or value
        rule->comp->expression();
        const char* addCore = isList ? "addCore_(_)" : "addCore_(_,_)";
        int coreLen = isList ? 11 : 13;
        rule->comp->emit.callMethod(isList ? 1 : 2, addCore, coreLen);
    } while (rule->parser->match(TokenType::COMMA));

    // Allow newlines before the closing ']'.
    rule->parser->ignoreNewlines();
    TokenType type = isList ? TokenType::RIGHT_BRACKET : TokenType::RIGHT_BRACE;
    const char* mess = isList ? "Expect ']' after list elements." : "Expect '}' after map entries.";
    rule->parser->consume(type, mess);
}

// Subscript or "array indexing" operator like `foo[bar]`.
CRD_CODE void infix_listmap(GrammarRule* rule, bool canAssign) {
    Signature signature = { "", 0, SIG_SUBSCRIPT, 0, rule->comp };
    // Parse the argument list.
    signature.finishArgOrParamList(true);
    rule->parser->consume(TokenType::RIGHT_BRACKET, "Expect ']' after arguments.");
    rule->parser->allowLineBeforeDot();
    if (canAssign && rule->parser->match(TokenType::EQ)) {
        signature.type = SIG_SUBSCRIPT_SETTER;
        // Compile the assigned value.
        signature.validateNumParameters(++signature.arity);
        rule->comp->expression();
    }
    signature.call(Opcode::CALL_0);
}

CRD_CODE void signature_listmap(GrammarRule* rule, Signature* sign) {
    sign->type = SIG_SUBSCRIPT;
    // The signature currently has "[" as its name since that was the token that
    // matched it. Clear that out.
    sign->length = 0;
    // Parse the parameters inside the subscript.
    sign->finishArgOrParamList(false);
    rule->parser->consume(TokenType::RIGHT_BRACKET, "Expect ']' after parameters.");
    sign->maybeSetter();
}

CRD_CODE void signature_constructor(GrammarRule* rule, Signature* sign) {
    rule->parser->consume(TokenType::NAME, "Expect constructor name after 'construct'.");
    // Capture the name.
    *sign = Signature(rule->comp, SIG_INITIALIZER);
    if (rule->parser->match( TokenType::EQ)) rule->parser->parseError("A constructor cannot be a setter.");
    if (!rule->parser->match(TokenType::LEFT_PAREN)) rule->parser->parseError("A constructor cannot be a getter.");
    else if (rule->parser->match(TokenType::RIGHT_PAREN)) return;
    else {
        sign->finishArgOrParamList(false);
        rule->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after parameters.");
    }
}

CRD_CODE void prefix_classkeyword(GrammarRule* rule, bool canAssign, bool isSuper) {
    Compiler* enclosingClassComp = rule->comp->getEnclosingClassCompiler();
    if (enclosingClassComp == nullptr) rule->parser->parseError(isSuper ? "Cannot use 'super' outside of a method." :  "Cannot use 'this' outside of a method.");
    rule->comp->loadThis();
    // See if it's a named super call, or an unnamed one.
    if (isSuper && rule->parser->match(TokenType::DOT)) {
        // Compile the superclass call.
        rule->parser->consume(TokenType::NAME, "Expect method name after 'super.'.");
        Signature::namedCall(rule->comp, canAssign, Opcode::SUPER_0);
    } else if (isSuper && enclosingClassComp != nullptr) {
        // No explicit name, so use the name of the enclosing method. Make sure we
        // check that enclosingClass isn't nullptr first. We've already reported the
        // error, but we don't want to crash here.
        enclosingClassComp->enclosingClass->signature->methodCall(Opcode::SUPER_0);
    }
}

CRD_CODE void prefix_field(GrammarRule* rule, bool canAssign) {
    // Initialize it with a fake value so we can keep parsing and minimize the
    // number of cascaded errors.
    int field = ObjClass::MAX_FIELDS;
    Compiler* test = rule->comp->getEnclosingClassCompiler();
    ClassInfo* enclosingClass = nullptr;
    if (test != nullptr) enclosingClass = test->enclosingClass;
    if (enclosingClass == nullptr) rule->parser->parseError("Cannot reference a field outside of a class definition.");
    else if (enclosingClass->isForeign) rule->parser->parseError("Cannot define fields in a foreign class.");
    else if (enclosingClass->inStatic) rule->parser->parseError("Cannot use an instance field in a static method.");
    else {
        // Look up the field, or implicitly define it.
        field = enclosingClass->fields.ensure(rule->comp->obj, rule->parser->seePrevious().start, rule->parser->seePrevious().length);

        if (field >= ObjClass::MAX_FIELDS) rule->parser->parseError(std::format("A class can only have {} fields.", ObjClass::MAX_FIELDS));
    }
    // If there's an "=" after a field name, it's an assignment.
    bool isLoad = true;
    if (canAssign && rule->parser->match(TokenType::EQ)) {
        // Compile the right-hand side.
        rule->comp->expression();
        isLoad = false;
    }
    // If we're directly inside a method, use a more optimal instruction.
    if (rule->comp->parent != nullptr && rule->comp->parent->enclosingClass == enclosingClass) {
        rule->comp->emit.emitByteArg(isLoad ? Opcode::LOAD_FIELD_THIS : Opcode::STORE_FIELD_THIS, field);
    }
    else {
        rule->comp->loadThis();
        rule->comp->emit.emitByteArg(isLoad ? Opcode::LOAD_FIELD : Opcode::STORE_FIELD, field);
    }

    rule->parser->allowLineBeforeDot();
}

CRD_CODE void prefix_staticfield(GrammarRule* rule, bool canAssign) {
    Compiler* classCompiler = rule->comp->getEnclosingClassCompiler();
    if (classCompiler == nullptr) {
        rule->parser->parseError("Cannot use a static field outside of a class definition.");
        return;
    }
    // Look up the name in the scope chain.
    Token token = rule->parser->seePrevious();
    // If this is the first time we've seen this static field, implicitly
    // define it as a variable in the scope surrounding the class definition.
    if (classCompiler->resolveLocal(token.start, token.length) == -1) {
        int symbol = classCompiler->declareVariable(nullptr);
        // Implicitly initialize it to null.
        classCompiler->emit.emitOp(Opcode::NIL);
        classCompiler->defineVariable(symbol);
    }
    // It definitely exists now, so resolve it properly. This is different from
    // the above resolveLocal() call because we may have already closed over it
    // as an upvalue.
    Variable variable = Variable::resolveName(rule->comp, token.start, token.length);
    variable.bareName(canAssign);
}

// Compiles a variable name or method call with an implicit receiver.
CRD_CODE void prefix_name(GrammarRule* rule, bool canAssign) {
    // Look for the name in the scope chain up to the nearest enclosing method.
    Token token = rule->parser->seePrevious();
    Variable variable(rule->comp, token.start, token.length);
    if (variable.index != -1) {
        variable.bareName(canAssign);
        return;
    }
    // If we're inside a method and the name is lowercase, treat it as a method
    // on this.
    Compiler* test = rule->comp->getEnclosingClassCompiler();
    if (Utils::isLocalName(token.start) && test != nullptr && test->enclosingClass != nullptr) {
        rule->comp->loadThis();
        Signature::namedCall(rule->comp, canAssign, Opcode::CALL_0);
        return;
    }
    // Otherwise, look for a module-level variable with the name.
    variable.scope = SCOPE_MODULE;
    variable.index = rule->comp->module->variableNames.find(token.start, token.length);
    if (variable.index == -1) {
        // Implicitly define a module-level variable in
        // the hopes that we get a real definition later.
        variable.index = rule->comp->module->declareVariable(rule->comp->obj, token.start, token.length, token.line);
        if (variable.index == -2) rule->parser->parseError("Too many module variables defined.");
    }
    variable.bareName(canAssign);
}

// Compiles a method signature for a named method or setter.
CRD_CODE void signature_name(GrammarRule* rule, Signature* signature) {
    signature->type = SIG_GETTER;
    // If it's a setter, it can't also have a parameter list.
    if (signature->maybeSetter()) return;
    // The parameter list is optional.
    if (!rule->parser->match(TokenType::LEFT_PAREN)) return;
    signature->type = SIG_METHOD;
    // Allow new line before an empty argument list
    rule->parser->ignoreNewlines();
    // Allow an empty parameter list.
    if (rule->parser->match(TokenType::RIGHT_PAREN)) return;
    signature->finishArgOrParamList(false);
    rule->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after parameters.");
}


// A string literal that contains interpolated expressions.
// Interpolation is syntactic sugar for calling ".join()" on a list. So the
// string:
//     "a %(b + c) d"
// is compiled roughly like:
//     ["a ", b + c, " d"].join()
CRD_CODE static void stringInterpolation(GrammarRule* rule, bool canAssign) {
    // Instantiate a new list.
    rule->comp->loadCoreVariable("List");
    rule->comp->emit.callMethod(0, "new()", 5);
    do {
        // The opening string part.
        const char* val = (const char*) std::get<LexValue::str_type>(rule->parser->seePrevious().value.value).data();
        int len = (int) std::get<LexValue::str_type>(rule->parser->seePrevious().value.value).length();
        rule->comp->emit.emitConstant(OBJ_VAL(ObjString::create(rule->comp->obj, val, len)));
        rule->comp->emit.callMethod(1, "addCore_(_)", 11);
        // The interpolated expression.
        rule->parser->ignoreNewlines();
        rule->comp->expression();
        rule->comp->emit.callMethod(1, "addCore_(_)", 11);
        rule->parser->ignoreNewlines();
    } while (rule->parser->match(TokenType::INTERPOLATION));
    // The trailing string part.
    rule->parser->consume(TokenType::STRING, "Expect end of string interpolation.");
    const char* val = (const char*) std::get<LexValue::str_type>(rule->parser->seePrevious().value.value).data();
    int len = (int) std::get<LexValue::str_type>(rule->parser->seePrevious().value.value).length();
    rule->comp->emit.emitConstant(OBJ_VAL(ObjString::create(rule->comp->obj, val, len)));
    rule->comp->emit.callMethod(1, "addCore_(_)", 11);
    // The list of interpolated parts.
    rule->comp->emit.callMethod(0, "join()", 6);
}

CRD_CODE void GrammarRule::init(Compiler* comp) { 
    this->comp = comp; 
    this->parser = comp->parser;
}

CRD_CODE static GrammarRule makePrefix(GrammarFn prefix) {
    return GrammarRule(prefix, nullptr, nullptr, PREC_NONE, nullptr);
}

CRD_CODE static GrammarRule makeInfix(Precedence prec, GrammarFn infix) {
    return GrammarRule(nullptr, infix, nullptr, prec, nullptr);
}

CRD_CODE static GrammarRule makeInfixOperator(Precedence prec, const char* name) {
    return GrammarRule(nullptr, infix_operator, signature_infix, prec, name);
}

CRD_CODE static GrammarRule makePrefixOperator(const char* name) {
    return GrammarRule(prefix_unaryOp, nullptr, signature_unary, PREC_NONE, name);
}

CRD_CODE static GrammarRule makeOperator(const char* name) {
    return GrammarRule(prefix_unaryOp, infix_operator, signature_mixed, PREC_TERM, name);
}

CRD_CODE GrammarRule GrammarRule::rules[] = {
        /* TokenType::LEFT_PAREN    */ makePrefix(prefix_grouping),
        /* TokenType::RIGHT_PAREN   */ GrammarRule(),
        /* TokenType::LEFT_BRACKET  */ GrammarRule(
            [](GrammarRule* rule, bool canAssign) { prefix_listmap(rule, canAssign, true); }, 
                infix_listmap, signature_listmap, PREC_CALL, nullptr),
        /* TokenType::RIGHT_BRACKET */ GrammarRule(),
        /* TokenType::LEFT_BRACE    */ makePrefix(
            [](GrammarRule* rule, bool canAssign) { prefix_listmap(rule, canAssign, false); }
        ),
        /* TokenType::RIGHT_BRACE   */ GrammarRule(),
        /* TokenType::COLON         */ GrammarRule(),
        /* TokenType::DOT           */ makeInfix(PREC_CALL, infix_call),
        /* TokenType::DOTDOT        */ makeInfixOperator(PREC_RANGE, ".."),
        /* TokenType::DOTDOTDOT     */ makeInfixOperator(PREC_RANGE, "..."),
        /* TokenType::COMMA         */ GrammarRule(),
        /* TokenType::STAR          */ makeInfixOperator(PREC_FACTOR, "*"),
        /* TokenType::SLASH         */ makeInfixOperator(PREC_FACTOR, "/"),
        /* TokenType::PERCENT       */ makeInfixOperator(PREC_FACTOR, "%"),
        /* TokenType::HASH          */ GrammarRule(),
        /* TokenType::PLUS          */ makeInfixOperator(PREC_TERM, "+"),
        /* TokenType::MINUS         */ makeOperator("-"),
        /* TokenType::LTLT          */ makeInfixOperator(PREC_BITWISE_SHIFT, "<<"),
        /* TokenType::GTGT          */ makeInfixOperator(PREC_BITWISE_SHIFT, ">>"),
        /* TokenType::PIPE          */ makeInfixOperator(PREC_BITWISE_OR, "|"),
        /* TokenType::PIPEPIPE      */ makeInfix(PREC_LOGICAL_OR, [](GrammarRule* rule, bool canAssign) { infix_logical(rule, canAssign, Opcode::OR); }),
        /* TokenType::CARET         */ makeInfixOperator(PREC_BITWISE_XOR, "^"),
        /* TokenType::AMP           */ makeInfixOperator(PREC_BITWISE_AND, "&"),
        /* TokenType::AMPAMP        */ makeInfix(PREC_LOGICAL_AND, [](GrammarRule* rule, bool canAssign) { infix_logical(rule, canAssign, Opcode::AND); }),
        /* TokenType::BANG          */ makePrefixOperator("!"),
        /* TokenType::TILDE         */ makePrefixOperator("~"),
        /* TokenType::QUESTION      */ makeInfix(PREC_ASSIGNMENT, infix_conditional),
        /* TokenType::EQ            */ GrammarRule(),
        /* TokenType::LT            */ makeInfixOperator(PREC_COMPARISON, "<"),
        /* TokenType::GT            */ makeInfixOperator(PREC_COMPARISON, ">"),
        /* TokenType::LTEQ          */ makeInfixOperator(PREC_COMPARISON, "<="),
        /* TokenType::GTEQ          */ makeInfixOperator(PREC_COMPARISON, ">="),
        /* TokenType::EQEQ          */ makeInfixOperator(PREC_EQUALITY, "=="),
        /* TokenType::BANGEQ        */ makeInfixOperator(PREC_EQUALITY, "!="),
        /* TokenType::BREAK         */ GrammarRule(),
        /* TokenType::CONTINUE      */ GrammarRule(),
        /* TokenType::CLASS         */ GrammarRule(),
        /* TokenType::CONSTRUCT     */ GrammarRule(nullptr, nullptr, signature_constructor, PREC_NONE, nullptr),
        /* TokenType::ELSE          */ GrammarRule(),
        /* TokenType::FALSE         */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, Opcode::FALSE); }),
        /* TokenType::FOR           */ GrammarRule(),
        /* TokenType::FOREIGN       */ GrammarRule(),
        /* TokenType::IF            */ GrammarRule(),
        /* TokenType::IMPORT        */ GrammarRule(),
        /* TokenType::AS            */ GrammarRule(),
        /* TokenType::IN            */ GrammarRule(),
        /* TokenType::IS            */ makeInfixOperator(PREC_IS, "is"),
        /* TokenType::NULL          */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, Opcode::NIL); }),
        /* TokenType::RETURN        */ GrammarRule(),
        /* TokenType::STATIC        */ GrammarRule(),
        /* TokenType::SUPER         */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_classkeyword(rule, canAssign, true); }),
        /* TokenType::THIS          */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_classkeyword(rule, canAssign, false); }),
        /* TokenType::TRUE          */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, Opcode::TRUE); }),
        /* TokenType::VAR           */ GrammarRule(),
        /* TokenType::WHILE         */ GrammarRule(),
        /* TokenType::FIELD         */ makePrefix(prefix_field),
        /* TokenType::STATIC_FIELD  */ makePrefix(prefix_staticfield),
        /* TokenType::NAME          */ GrammarRule(prefix_name, nullptr, signature_name, PREC_NONE, nullptr),
        /* TokenType::NUMBER        */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, Opcode::CONSTANT); }),
        /* TokenType::STRING        */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, Opcode::CONSTANT); }),
        /* TokenType::LINE          */ GrammarRule(),
        /* TokenType::INTERPOLATION */ makePrefix(stringInterpolation),
        /* TokenType::ERROR         */ GrammarRule(),
        /* TokenType::EOF           */ GrammarRule()};

/************************************************************************
 * STATEMENTS & DEFINITIONS
 ************************************************************************
*/

CRD_CODE Statement::Statement(Compiler* compiler) {
    this->compiler = compiler;
}

CRD_CODE void IfStatement::compile() {
    // Compile the condition.
    this->compiler->parser->consume(TokenType::LEFT_PAREN, "Expect '(' after 'if'.");
    this->compiler->expression();
    this->compiler->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after if condition.");
    // Jump to the else branch if the condition is false.
    int ifJump = this->compiler->emit.emitJump(Opcode::JUMP_IF);
    // Compile the then branch.
    this->compiler->statement();
    // Compile the else branch if there is one.
    if (this->compiler->parser->match(TokenType::ELSE)) {
        // Jump over the else branch when the if branch is taken.
        int elseJump = this->compiler->emit.emitJump(Opcode::JUMP);
        this->compiler->emit.patchJump(ifJump);
        this->compiler->statement();
        // Patch the jump over the else.
        this->compiler->emit.patchJump(elseJump);
    }
    else this->compiler->emit.patchJump(ifJump);
}

CRD_CODE Loop::Loop(Compiler* compiler): Statement(compiler) {
    this->emit = &compiler->emit;
}

CRD_CODE void Loop::startLoop() {
    this->enclosing = compiler->loop;
    this->start = compiler->emit.fn->code.count - 1;
    this->scopeDepth = compiler->scopeDepth;
    compiler->loop = this;
}

CRD_CODE void Loop::testExitLoop() {
    this->exitJump = this->emit->emitJump(Opcode::JUMP_IF);
}

CRD_CODE void Loop::loopBody() {
    this->body = this->emit->fn->code.count;
    this->compiler->statement();
}

CRD_CODE void Loop::endLoop() {
    // We don't check for overflow here since the forward jump over the loop body
    // will report an error for the same problem.
    int loopOffset = this->emit->fn->code.count - this->start + 2;
    this->emit->emitShortArg(Opcode::LOOP, loopOffset);
    this->emit->patchJump(this->exitJump);
    // Find any break placeholder instructions (which will be Opcode::END in the
    // bytecode) and replace them with real jumps.
    int i = this->body;
    while (i < this->emit->fn->code.count) {
        if (this->emit->fn->code.data[i] == (u8)Opcode::END) {
            this->emit->fn->code.data[i] = (u8)Opcode::JUMP;
            this->emit->patchJump(i + 1);
            i += 3;
        }
        else {
            // Skip this instruction and its arguments.
            i += 1 + getByteCountForArguments(this->emit->fn->code, this->emit->fn->constants, i);
        }
    }
    this->compiler->loop = this->enclosing;
}

CRD_CODE void WhileStatement::compile() {
    this->startLoop();
    this->compiler->parser->consume(TokenType::LEFT_PAREN, "Expect '(' after 'while'.");
    this->compiler->expression();
    this->compiler->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after while condition.");
    this->testExitLoop();
    this->loopBody();
    this->endLoop();
}

CRD_CODE void ForStatement::compile() {
    // Create a scope for the hidden local variables used for the iterator.
    this->compiler->pushScope();
    this->compiler->parser->consume(TokenType::LEFT_PAREN, "Expect '(' after 'for'.");
    this->compiler->parser->consume(TokenType::NAME, "Expect for loop variable name.");
    // Remember the name of the loop variable.
    const char* name = this->compiler->parser->seePrevious().start;
    int nameLength = this->compiler->parser->seePrevious().length;
    this->compiler->parser->consume(TokenType::IN, "Expect 'in' after loop variable.");
    this->compiler->parser->ignoreNewlines();
    // Evaluate the sequence expression and store it in a hidden local variable.
    // The space in the variable name ensures it won't collide with a user-defined
    // variable.
    this->compiler->expression();
    // Verify that there is space to hidden local variables.
    // Note that we expect only two addLocal calls next to each other in the
    // following code.
    if (compiler->numLocals + 2 > Compiler::MAX_LOCALS) {
        this->compiler->parser->parseError(std::format("Cannot declare more than {} variables in one scope. (Not enough space for for-loops internal variables)", Compiler::MAX_LOCALS));
        return;
    }
    int seqSlot = this->compiler->addLocal("seq ", 4);
    // Create another hidden local for the iterator object.
    this->compiler->emit.emitOp(Opcode::NIL);
    int iterSlot = this->compiler->addLocal("iter ", 5);
    this->compiler->parser->consume(TokenType::RIGHT_PAREN, "Expect ')' after loop expression.");
    this->startLoop();
    // Advance the iterator by calling the ".iterate" method on the sequence.
    this->compiler->emit.loadLocal(seqSlot);
    this->compiler->emit.loadLocal(iterSlot);
    // Update and test the iterator.
    this->compiler->emit.callMethod(1, "iterate(_)", 10);
    this->compiler->emit.emitByteArg(Opcode::STORE_LOCAL, iterSlot);
    this->testExitLoop();
    // Get the current value in the sequence by calling ".iteratorValue".
    this->compiler->emit.loadLocal(seqSlot);
    this->compiler->emit.loadLocal(iterSlot);
    this->compiler->emit.callMethod(1, "iteratorValue(_)", 16);
    // Bind the loop variable in its own scope. This ensures we get a fresh
    // variable each iteration so that closures for it don't all see the same one.
    this->compiler->pushScope();
    this->compiler->addLocal(name, nameLength);
    this->loopBody();
    // Loop variable.
    this->compiler->popScope();
    this->endLoop();
    // Hidden variables.
    this->compiler->popScope();
}

CRD_CODE void VariableDefinition::compile() {
    // Grab its name, but don't declare it yet. A (local) variable shouldn't be
    // in scope in its own initializer.
    this->compiler->parser->consume(TokenType::NAME, "Expect variable name.");
    Token nameToken = this->compiler->parser->seePrevious();
    // Compile the initializer.
    if (this->compiler->parser->match(TokenType::EQ)) {
        this->compiler->parser->ignoreNewlines();
        this->compiler->expression();
    }
    else {
        // Default initialize it to null.
        this->compiler->emit.emitOp(Opcode::NIL);
    }
    // Now put it in scope.
    int symbol = this->compiler->declareVariable(&nameToken);
    this->compiler->defineVariable(symbol);
}

CRD_CODE void ImportDefinition::compile() {
    this->compiler->parser->ignoreNewlines();
    this->compiler->parser->consume(TokenType::STRING, "Expect a string after 'import'.");
    const char* module = (const char*) std::get<LexValue::str_type>(this->compiler->parser->seePrevious().value.value).data();
    int len = (int) std::get<LexValue::str_type>(this->compiler->parser->seePrevious().value.value).length();
    int moduleConstant = this->compiler->emit.addConstant(OBJ_VAL(ObjString::create(this->compiler->obj, module, len)));
    // Load the module.
    this->compiler->emit.emitShortArg(Opcode::IMPORT_MODULE, moduleConstant);
    // Discard the unused result value from calling the module body's closure.
    this->compiler->emit.emitOp(Opcode::POP);
    // The for clause is optional.
    if (!this->compiler->parser->match(TokenType::FOR)) return;
    // Compile the comma-separated list of variables to import.
    do {
        this->compiler->parser->ignoreNewlines();
        this->compiler->parser->consume(TokenType::NAME, "Expect variable name.");
        // We need to hold onto the source variable,
        // in order to reference it in the import later
        Token& sourceVariableToken = this->compiler->parser->seePrevious();
        // Define a string constant for the original variable name.
        Value obj = ObjString::create(this->compiler->obj, sourceVariableToken.start, sourceVariableToken.length);
        int sourceVariableConstant = this->compiler->emit.addConstant(obj);
        // Store the symbol we care about for the variable
        int slot = -1;
        if (this->compiler->parser->match(TokenType::AS)) {
            // import "module" for Source as Dest
            // Use 'Dest' as the name by declaring a new variable for it.
            // This parses a name after the 'as' and defines it.
            slot = this->compiler->declareNamedVariable();
        } else {
            // import "module" for Source
            // Uses 'Source' as the name directly
            slot = this->compiler->declareVariable(&sourceVariableToken);
        }
        // Load the variable from the other module.
        this->compiler->emit.emitShortArg(Opcode::IMPORT_VARIABLE, sourceVariableConstant);
        // Store the result in the variable here.
        this->compiler->defineVariable(slot);
    } while (this->compiler->parser->match(TokenType::COMMA));
}

CRD_CODE void ClassDefinition::compile() {
    // Create a variable to store the class in.
    Variable classVariable(this->compiler);
    classVariable.scope = this->compiler->scopeDepth == -1 ? SCOPE_MODULE : SCOPE_LOCAL;
    classVariable.index = this->compiler->declareNamedVariable();
    // Create shared class name value
    Value obj = ObjString::create(this->compiler->obj, this->compiler->parser->seePrevious().start, this->compiler->parser->seePrevious().length);
    // Make a string constant for the name.
    this->compiler->emit.emitConstant(obj);
    // Load the superclass (if there is one).
    // Implicitly inherit from Object.
    if (this->compiler->parser->match(TokenType::IS)) {
        this->compiler->parsePrecedence(PREC_CALL);
    } else this->compiler->loadCoreVariable("Object");
    // Store a placeholder for the number of fields argument. We don't know the
    // count until we've compiled all the methods to see which fields are used.
    int numFieldsInstruction = -1;
    if (this->isForeign) {
        this->compiler->emit.emitOp(Opcode::FOREIGN_CLASS);
    } else {
        numFieldsInstruction =this->compiler->emit.emitByteArg(Opcode::CLASS, 255);
    }
    // Store it in its name.
    this->compiler->defineVariable(classVariable.index);
    // Push a local variable scope. Static fields in a class body are hoisted out
    // into local variables declared in this scope. Methods that use them will
    // have upvalues referencing them.
    this->compiler->pushScope();
    ClassInfo classInfo(this->compiler->obj);
    classInfo.isForeign = isForeign;
    classInfo.name = AS_STRING(obj);
    // Set up a symbol table for the class's fields. We'll initially compile
    // them to slots starting at zero. When the method is bound to the class, the
    // bytecode will be adjusted by [bindMethod] to take inherited fields
    // into account.
    classInfo.fields.init();
    // Set up symbol buffers to track duplicate static and instance methods.
    classInfo.methods.init();
    classInfo.staticMethods.init();
    compiler->enclosingClass = &classInfo;
    // Compile the method definitions.
    this->compiler->parser->consume(TokenType::LEFT_BRACE, "Expect '{' after class declaration.");
    this->compiler->parser->matchLine();
    while (!this->compiler->parser->match(TokenType::RIGHT_BRACE)) {
        if (!this->method(classVariable)) break;
        // Don't require a newline after the last definition.
        if (this->compiler->parser->match(TokenType::RIGHT_BRACE)) break;
        this->compiler->parser->consumeLine("Expect newline after definition in class.");
    }
    // Update the class with the number of fields.
    if (!this->isForeign) this->compiler->emit.fn->code.data[numFieldsInstruction] = (u8) classInfo.fields.count;
    // Clear symbol tables for tracking field and method names.
    classInfo.fields.clear(this->compiler->obj);
    classInfo.methods.clear(this->compiler->obj);
    classInfo.staticMethods.clear(this->compiler->obj);
    compiler->enclosingClass = nullptr;
    this->compiler->popScope();
}

CRD_CODE void ClassDefinition::createConstructor(Signature* signature, int initializerSymbol) {
    Compiler methodCompiler(this->compiler->obj, true, this->compiler, this->compiler->parser);
    methodCompiler.init();
    // Allocate the instance.
    methodCompiler.emit.emitOp(this->compiler->enclosingClass->isForeign ? Opcode::FOREIGN_CONSTRUCT : Opcode::CONSTRUCT);
    // Run its initializer.
    methodCompiler.emit.emitShortArg((Opcode)((u8)Opcode::CALL_0 + signature->arity), initializerSymbol);
    // Return the instance.
    methodCompiler.emit.emitOp(Opcode::RETURN);
    methodCompiler.finalizeCompilation("", 0);
}

CRD_CODE void ClassDefinition::defineMethod(Variable classVariable, bool isStatic, int methodSymbol) {
    // Load the class. We have to do this for each method because we can't
    // keep the class on top of the stack. If there are static fields, they
    // will be locals above the initial variable slot for the class on the
    // stack. To skip past those, we just load the class each time right before
    // defining a method.
    classVariable.loadVariable();
    // Define the method.
    Opcode instruction = isStatic ? Opcode::METHOD_STATIC : Opcode::METHOD_INSTANCE;
    this->compiler->emit.emitShortArg(instruction, methodSymbol);
}

CRD_CODE int ClassDefinition::declareMethod(Signature* signature, const char* name, int length) {
    int symbol = signature->signatureSymbol();
    // See if the class has already declared method with this signature.
    ClassInfo* classInfo = compiler->enclosingClass;
    Buffer<int>* methods = classInfo->inStatic
                               ? &classInfo->staticMethods
                               : &classInfo->methods;
    for (int i = 0; i < methods->count; i++) {
        if (methods->data[i] == symbol) {
            const char* staticPrefix = classInfo->inStatic ? "static " : "";
            this->compiler->parser->parseError(std::format("Class {} already defines a {}method '{}'.",
                  (const char*) &compiler->enclosingClass->name->value, staticPrefix, name));
            break;
        }
    }
    methods->write(this->compiler->obj, symbol);
    return symbol;
}

CRD_CODE bool ClassDefinition::method(Variable classVariable) {
    bool isForeignMethod = this->compiler->parser->match(TokenType::FOREIGN);
    bool isStatic = this->compiler->parser->match(TokenType::STATIC);
    compiler->enclosingClass->inStatic = isStatic;
    GrammarRule* signatureFn = this->compiler->getRule(this->compiler->parser->seeCurrent().type);
    this->compiler->parser->nextToken();
    if (signatureFn->method == nullptr) {
        this->compiler->parser->parseError("Expect method definition.");
        return false;
    }
    // Build the method signature.
    Compiler methodCompiler(this->compiler->obj, true, this->compiler, this->compiler->parser);
    Signature signature(&methodCompiler, SIG_GETTER);
    this->compiler->enclosingClass->signature = &signature;
    methodCompiler.init();
    // Compile the method signature.
    signatureFn->init(&methodCompiler);
    signatureFn->method(signatureFn, &signature);
    methodCompiler.isInitializer = signature.type == SIG_INITIALIZER;
    if (isStatic && signature.type == SIG_INITIALIZER) {
        this->compiler->parser->parseError("A constructor cannot be static.");
    }
    // Include the full signature in debug messages in stack traces.
    char fullSignature[Signature::MAX_METHOD_SIGNATURE];
    int length;
    signature.signatureToString(fullSignature, &length);
    // Check for duplicate methods. Doesn't matter that it's already been
    // defined, error will discard bytecode anyway.
    // Check if the method table already contains this symbol
    int methodSymbol = this->declareMethod(&signature, fullSignature, length);
    if (isForeignMethod) {
        // Define a constant for the signature.
        this->compiler->emit.emitConstant(ObjString::create(this->compiler->obj,
                                                 fullSignature, length));
        // We don't need the function we started compiling in the parameter list
        // any more.
        methodCompiler.obj->compiler = methodCompiler.parent;
    } else {
        this->compiler->parser->consume(TokenType::LEFT_BRACE, "Expect '{' to begin method body.");
        methodCompiler.finishBody();
        methodCompiler.finalizeCompilation(fullSignature, length);
    }
    // Define the method. For a constructor, this defines the instance
    // initializer method.
    this->defineMethod(classVariable, isStatic, methodSymbol);
    if (signature.type == SIG_INITIALIZER) {
        // Also define a matching constructor method on the metaclass.
        signature.type = SIG_METHOD;
        int constructorSymbol = signature.signatureSymbol();
        this->createConstructor(&signature, methodSymbol);
        this->defineMethod(classVariable, true, constructorSymbol);
    }
    return true;
}
} // namespace magpie