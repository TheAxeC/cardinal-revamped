#include "statements.h"

#include "compiler.h"
#include "parser.h"

#include <format>

namespace Cardinal {

static inline bool isLocalName(std::string_view name) {
    return name[0] >= 'a' && name[0] <= 'z';
}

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


CRD_CODE const int Signature::s_MAX_PARAMETERS = 16;

CRD_CODE const int Signature::s_MAX_METHOD_NAME = 64;

CRD_CODE Signature::Signature(std::string_view name, SignatureType type, int arity, Compiler& p, Parser& parser, CodeGenerator& emit): m_name(name), m_type(type), m_arity(arity), m_comp(p), m_emit(emit), m_parser(parser) {
    // Get the token for the method name.
    if (this->m_name.length() > Signature::s_MAX_METHOD_NAME) {
        this->m_parser.parseError(std::format("Method names cannot be longer than {} characters.", Signature::s_MAX_METHOD_NAME));
        this->m_name = this->m_name.substr(0, Signature::s_MAX_METHOD_NAME);
    }
}

CRD_CODE std::string Signature::signatureParameterList(int numParams, char leftBracket, char rightBracket) {
    std::string signature = std::string(1, leftBracket);
    for (int i = 0; i < numParams; i++) {
        if (i > 0) signature += ',';
        signature += '_';
    }
    return signature + rightBracket;
}

CRD_CODE std::string Signature::signatureToString() {
    switch (this->m_type) {
    case SignatureType::METHOD: return this->m_name + this->signatureParameterList(this->m_arity, '(', ')');
    case SignatureType::GETTER: return this->m_name;
    case SignatureType::SETTER: return this->m_name + "=" + this->signatureParameterList(1, '(', ')');
    case SignatureType::SUBSCRIPT: return this->m_name + this->signatureParameterList(this->m_arity, '[', ']');
    case SignatureType::SUBSCRIPT_SETTER: return this->m_name + this->signatureParameterList(this->m_arity - 1, '[', ']') + "=" + this->signatureParameterList(1, '(', ')');
    case SignatureType::INITIALIZER: return "init " + this->m_name + this->signatureParameterList(this->m_arity, '(', ')');
    }
    return "";
}


// Gets the symbol for a method with [signature].
CRD_CODE int Signature::signatureSymbol() {
    std::string str = this->signatureToString();
    return this->m_comp.obj->methodNames.ensure(this->m_comp.obj, str.data(), str.length());
    // return this->m_emit.ensureMethodName();
}

CRD_CODE void Signature::call(Opcode instruction) {
    int symbol = this->signatureSymbol();
    this->m_emit.emitShortArg((Opcode)(static_cast<u8>(instruction) + this->m_arity), symbol);
    // Super calls need to be statically bound to the class's superclass. This
    // ensures we call the right method even when a method containing a super
    // call is inherited by another subclass.
    // We bind it at class definition time by storing a reference to the
    // superclass in a constant. So, here, we create a slot in the constant
    // table and store NULL in it. When the method is bound, we'll look up the
    // superclass then and store it in the constant slot.
    if (instruction == Opcode::SUPER_0) this->m_emit.emitShort(this->m_emit.addConstant(Value()));
}

CRD_CODE void Signature::methodCall(Opcode instruction) {
    // Make a new signature that contains the updated arity and type based on
    // the arguments we find.
    Signature called(this->m_name, SignatureType::GETTER, 0, this->m_comp, this->m_parser, this->m_emit);
    // Parse the argument list, if any.
    if (this->m_parser.match(TokenType::LEFT_PAREN)) {
        called.m_type = SignatureType::METHOD;
        // Allow new line before an empty argument list
        this->m_parser.ignoreNewlines();
        // Allow empty an argument list.
        if (this->m_parser.peek() != TokenType::RIGHT_PAREN) called.finishArgOrParamList(true);
        this->m_parser.consume(TokenType::RIGHT_PAREN, "Expect ')' after arguments.");
    }
    // Parse the block argument, if any.
    if (this->m_parser.match(TokenType::LEFT_BRACE)) {
        // Include the block argument in the arity.
        called.m_type = SignatureType::METHOD;
        called.m_arity++;
        // Compiler fnCompiler(this->m_comp, this->m_parser, false, &this->m_emit);
        Compiler fnCompiler(this->m_comp.obj, false, &this->m_comp, this->m_comp.parser);
        fnCompiler.init();
        // Make a dummy signature to track the arity.
        Signature fnSignature("", SignatureType::METHOD, 0, fnCompiler, this->m_parser, this->m_emit);
        // Parse the parameter list, if any.
        if (this->m_parser.match(TokenType::PIPE)) {
            fnSignature.finishArgOrParamList(false);
            this->m_parser.consume(TokenType::PIPE, "Expect '|' after function parameters.");
        }
        // fnCompiler.setArity(fnSignature.m_arity);
        fnCompiler.emit.fn->arity = fnSignature.getArity();
        fnCompiler.finishBody(); 
        // Name the function based on the method its passed to.
        // fnCompiler.getEmitter().finalizeCompilation(this->signatureToString() + " block argument");
        std::string res = this->signatureToString() + " block argument";
        fnCompiler.finalizeCompilation(res.c_str(), res.length());
    }
    // If this is a super() call for an initializer, make sure we got an actual
    // argument list.
    if (this->m_type == SignatureType::INITIALIZER) {
        if (called.m_type != SignatureType::METHOD) this->m_parser.parseError("A superclass constructor must have an argument list.");
        called.m_type = SignatureType::INITIALIZER;
    }
    called.call(instruction);
}

CRD_CODE void Signature::finishArgOrParamList(bool isArgList) {
    do {
        this->m_parser.ignoreNewlines();
        this->validateNumParameters();
        if (isArgList) this->m_comp.expression();
        else this->m_comp.declareNamedVariable();
        // else this->m_emit.declareNamedVariable(); / TODO
    } while (this->m_parser.match(TokenType::COMMA));
    // Allow a newline before the closing delimiter.
    if (isArgList) this->m_parser.ignoreNewlines();
}

CRD_CODE void Signature::validateNumParameters() {
    // Only show an error at exactly max + 1 so that we can keep parsing the
    // parameters and minimize cascaded errors.
    this->m_arity++;
    if (this->m_arity == Signature::s_MAX_PARAMETERS + 1) this->m_parser.parseError(std::format("Methods cannot have more than {} parameters.", Signature::s_MAX_PARAMETERS));
}

CRD_CODE bool Signature::maybeSetter() {
    // See if it's a setter.
    if (!this->m_parser.match(TokenType::EQ)) return false;
    // It's a setter.
    if (this->m_type == SignatureType::SUBSCRIPT) this->m_type = SignatureType::SUBSCRIPT_SETTER;
    else this->m_type = SignatureType::SETTER;
    // Parse the value parameter.
    this->m_parser.consume(TokenType::LEFT_PAREN, "Expect '(' after '='.");
    this->m_comp.declareNamedVariable();
    // this->m_emit.declareNamedVariable(); // TODO
    this->m_parser.consume(TokenType::RIGHT_PAREN, "Expect ')' after parameter name.");
    this->m_arity++;
    return true;
}

CRD_CODE void Signature::namedCall(Compiler& comp, Parser& parser, CodeGenerator& emit, bool canAssign, Opcode instruction) {
    // Get the token for the method name.
    Token& token = parser.seePrevious();
    std::string_view name(token.start, token.length);
    Signature signature(name, SignatureType::GETTER, 0, comp, parser, emit);
    if (canAssign && parser.match(TokenType::EQ)) {
        parser.ignoreNewlines();
        // Build the setter signature.
        signature.m_type = SignatureType::SETTER;
        signature.m_arity = 1;
        // Compile the assigned value.
        comp.expression();
        signature.call(instruction);
    }
    else {
        signature.methodCall(instruction);
        parser.allowLineBeforeDot();
    }
}

/************************************************************************
 * EXPRESSIONS
 ************************************************************************
*/

CRD_CODE void infix_operator(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    // An infix operator cannot end an expression.
    parse.ignoreNewlines();
    // Compile the right-hand side.
    comp.parsePrecedence((Precedence)(static_cast<u8>(rule.precedence) + 1));
    // Call the operator method on the left-hand side.
    Signature signature(rule.name, SignatureType::METHOD, 1, comp, parse, emit);
    signature.call(Opcode::CALL_0);
}

CRD_CODE void prefix_unaryOp(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    // An infix operator cannot end an expression.
    parse.ignoreNewlines();
    // Compile the right-hand side.
    comp.parsePrecedence((Precedence)(static_cast<u8>(Precedence::UNARY) + 1));
    // Call the operator method on the left-hand side.
    emit.callMethod(0, rule.name, 1);
}

CRD_CODE void signature_mixed(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, Signature& sign) {
    // If there is a parameter, it's an infix operator, otherwise it's unary.
    if (parse.match(TokenType::LEFT_PAREN)) {
        // Add the RHS parameter.
        sign.setType(SignatureType::METHOD);
        sign.setArity(1);
        // Parse the parameter name.
        comp.declareNamedVariable();
        parse.consume(TokenType::RIGHT_PAREN, "Expect ')' after parameter name.");
    } else {
        sign.setType(SignatureType::GETTER);
    }
}

CRD_CODE void signature_infix(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, Signature& sign) {
    // Add the RHS parameter.
    sign.setType(SignatureType::METHOD);
    sign.setArity(1);
    // Parse the parameter name.
    parse.consume(TokenType::LEFT_PAREN, "Expect '(' after operator name.");
    comp.declareNamedVariable();
    parse.consume(TokenType::RIGHT_PAREN, "Expect ')' after parameter name.");
}

CRD_CODE void signature_unary(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, Signature& sign) {
    // Do nothing. The name is already complete.
    sign.setType(SignatureType::GETTER);
}

CRD_CODE void prefix_constant(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign, Opcode code) {
    Token& prev = parse.seePrevious();
    if (prev.type == TokenType::NUMBER) emit.emitConstant(NUM_VAL(std::get<double>(prev.value.value)));
    else if (prev.type == TokenType::STRING) {
        const char* str = std::get<LexValue::str_type>(prev.value.value).data();
        int len = std::get<LexValue::str_type>(prev.value.value).length();
        emit.emitConstant(OBJ_VAL(ObjString::create(comp.obj, str, len)));
    }
    else emit.emitOp(code);
}

CRD_CODE void infix_logical(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign, Opcode code) {
    parse.ignoreNewlines();
    int jump = emit.emitJump(code);
    comp.parsePrecedence(rule.precedence);
    emit.patchJump(jump);
}

CRD_CODE void infix_conditional(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    // Ignore newline after '?'.
    parse.ignoreNewlines();
    // Jump to the else branch if the condition is false.
    int ifJump = emit.emitJump(Opcode::JUMP_IF);
    // Compile the then branch.
    comp.parsePrecedence(Precedence::CONDITIONAL);
    parse.consume(TokenType::COLON, "Expect ':' after then branch of conditional operator.");
    parse.ignoreNewlines();
    // Jump over the else branch when the if branch is taken.
    int elseJump = emit.emitJump(Opcode::JUMP);
    // Compile the else branch.
    emit.patchJump(ifJump);
    comp.parsePrecedence(Precedence::ASSIGNMENT);
    // Patch the jump over the else.
    emit.patchJump(elseJump);
}

CRD_CODE void infix_call(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    parse.ignoreNewlines();
    parse.consume(TokenType::NAME, "Expect method name after '.'.");
    Signature::namedCall(comp, parse, emit, canAssign, Opcode::CALL_0);
}

// A parenthesized expression.
CRD_CODE void prefix_grouping(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    comp.expression();
    parse.consume(TokenType::RIGHT_PAREN, "Expect ')' after expression.");
}

CRD_CODE void prefix_listmap(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign, bool isList) {
    // Instantiate a new list.
    comp.loadCoreVariable(isList ? "List" : "Map");
    emit.callMethod(0, "new()", 5);
    // Compile the list elements. Each one compiles to a ".add()" call.
    do {
        parse.ignoreNewlines();
        // Stop if we hit the end of the list.
        TokenType type = isList ? TokenType::RIGHT_BRACKET : TokenType::RIGHT_BRACE;
        if (parse.peek() == type) break;
        if (!isList) {
            // The key.
            comp.parsePrecedence(Precedence::UNARY);
            parse.consume(TokenType::COLON, "Expect ':' after map key.");
            parse.ignoreNewlines();
        }
        // The element or value
        comp.expression();
        int coreLen = isList ? 11 : 13;
        emit.callMethod(isList ? 1 : 2, isList ? "addCore_(_)" : "addCore_(_,_)", coreLen);
    } while (parse.match(TokenType::COMMA));

    // Allow newlines before the closing ']'.
    parse.ignoreNewlines();
    TokenType type = isList ? TokenType::RIGHT_BRACKET : TokenType::RIGHT_BRACE;
    const char* mess = isList ? "Expect ']' after list elements." : "Expect '}' after map entries.";
    parse.consume(type, mess);
}

// Subscript or "array indexing" operator like `foo[bar]`.
CRD_CODE void infix_listmap(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    Signature signature("", SignatureType::SUBSCRIPT, 0, comp, parse, emit);
    // Parse the argument list.
    signature.finishArgOrParamList(true);
    parse.consume(TokenType::RIGHT_BRACKET, "Expect ']' after arguments.");
    parse.allowLineBeforeDot();
    if (canAssign && parse.match(TokenType::EQ)) {
        signature.setType(SignatureType::SUBSCRIPT_SETTER);
        // Compile the assigned value.
        signature.validateNumParameters();
        comp.expression();
    }
    signature.call(Opcode::CALL_0);
}

CRD_CODE void signature_listmap(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, Signature& sign) {
    sign.setType(SignatureType::SUBSCRIPT);
    // The signature currently has "[" as its name since that was the token that
    // matched it. Clear that out.
    // sign.length = 0; // TODO
    sign.setName("");
    // Parse the parameters inside the subscript.
    sign.finishArgOrParamList(false);
    parse.consume(TokenType::RIGHT_BRACKET, "Expect ']' after parameters.");
    sign.maybeSetter();
}

CRD_CODE void signature_constructor(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, Signature& sign) {
    parse.consume(TokenType::NAME, "Expect constructor name after 'construct'.");
    // Capture the name.
    sign.setArity(0);
    sign.setType(SignatureType::INITIALIZER);
    sign.setName(std::string_view(parse.seePrevious().start, parse.seePrevious().length));
    if (parse.match( TokenType::EQ)) parse.parseError("A constructor cannot be a setter.");
    if (!parse.match(TokenType::LEFT_PAREN)) parse.parseError("A constructor cannot be a getter.");
    else if (parse.match(TokenType::RIGHT_PAREN)) return;
    else {
        sign.finishArgOrParamList(false);
        parse.consume(TokenType::RIGHT_PAREN, "Expect ')' after parameters.");
    }
}

CRD_CODE void prefix_classkeyword(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign, bool isSuper) {
    Compiler* enclosingClassComp = comp.getEnclosingClassCompiler();
    if (enclosingClassComp == nullptr) parse.parseError(isSuper ? "Cannot use 'super' outside of a method." :  "Cannot use 'this' outside of a method.");
    comp.loadThis();
    // See if it's a named super call, or an unnamed one.
    if (isSuper && parse.match(TokenType::DOT)) {
        // Compile the superclass call.
        parse.consume(TokenType::NAME, "Expect method name after 'super.'.");
        Signature::namedCall(comp, parse, emit, canAssign, Opcode::SUPER_0);
    } else if (isSuper && enclosingClassComp != nullptr) {
        // No explicit name, so use the name of the enclosing method. Make sure we
        // check that enclosingClass isn't nullptr first. We've already reported the
        // error, but we don't want to crash here.
        // enclosingClassComp->callEnclosingMethod(Opcode::SUPER_0);
        enclosingClassComp->enclosingClass->signature->methodCall(Opcode::SUPER_0);
    }
}

CRD_CODE void prefix_field(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    // Initialize it with a fake value so we can keep parsing and minimize the
    // number of cascaded errors.
    int field = ObjClass::MAX_FIELDS;
    // CodeGenerator* test = emit.getEnclosingClassCompiler();
    Compiler* test = comp.getEnclosingClassCompiler();
    ClassInfo* enclosingClass = nullptr;
    // if (test != nullptr) enclosingClass = test->getEnclosingClass();
    if (test != nullptr) enclosingClass = test->enclosingClass;
    if (enclosingClass == nullptr) parse.parseError("Cannot reference a field outside of a class definition.");
    else if (enclosingClass->isForeign) parse.parseError("Cannot define fields in a foreign class.");
    else if (enclosingClass->inStatic) parse.parseError("Cannot use an instance field in a static method.");
    else {
        // Look up the field, or implicitly define it.
        // field = enclosingClass->ensureField(parse.seePrevious().str);
        field = enclosingClass->fields.ensure(comp.obj, parse.seePrevious().start, parse.seePrevious().length);
        if (field >= ObjClass::MAX_FIELDS) parse.parseError(std::format("A class can only have {} fields.", ObjClass::MAX_FIELDS));
    }
    // If there's an "=" after a field name, it's an assignment.
    bool isLoad = true;
    if (canAssign && parse.match(TokenType::EQ)) {
        // Compile the right-hand side.
        comp.expression();
        isLoad = false;
    }
    // If we're directly inside a method, use a more optimal instruction.
    // if (emit.insideMethod(enclosingClass)) {
    if (comp.parent != nullptr && comp.parent->enclosingClass == enclosingClass) {
        emit.emitByteArg(isLoad ? Opcode::LOAD_FIELD_THIS : Opcode::STORE_FIELD_THIS, field);
    }
    else {
        comp.loadThis();
        emit.emitByteArg(isLoad ? Opcode::LOAD_FIELD : Opcode::STORE_FIELD, field);
    }

    parse.allowLineBeforeDot();
}

CRD_CODE void prefix_staticfield(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    Compiler* classCompiler = comp.getEnclosingClassCompiler();
    if (classCompiler == nullptr) {
        parse.parseError("Cannot use a static field outside of a class definition.");
        return;
    }
    // Look up the name in the scope chain.
    Token token = parse.seePrevious();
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
    Variable variable = Variable::resolveName(&comp, token.start, token.length);
    variable.bareName(canAssign);
    // if (canAssign && parse.match(TokenType::EQ)) {
    //     // Compile the right-hand side.
    //     comp.expression();
    //     variable.bareName();
    // }
    // variable.loadVariable();
    // parse.allowLineBeforeDot();
}

// Compiles a variable name or method call with an implicit receiver.
CRD_CODE void prefix_name(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    // Look for the name in the scope chain up to the nearest enclosing method.
    Token token = parse.seePrevious();
    Variable variable(&comp, token.start, token.length);
    if (variable.index != -1) {
        variable.bareName(canAssign);
        // if (canAssign && parse.match(TokenType::EQ)) {
        //     // Compile the right-hand side.
        //     comp.expression();
        //     variable.bareName();
        // }
        // variable.loadVariable();
        // parse.allowLineBeforeDot();
        return;
    }
    // If we're inside a method and the name is lowercase, treat it as a method
    // on this.
    Compiler* test = comp.getEnclosingClassCompiler();
    if (isLocalName(std::string_view(token.start, token.length)) && test != nullptr && test->enclosingClass != nullptr) {
        comp.loadThis();
        Signature::namedCall(comp, parse, emit, canAssign, Opcode::CALL_0);
        return;
    }
    // Otherwise, look for a module-level variable with the name.
    // variable.setIndex(emit.getVariable(token.str));
    // variable.setScope(Scope::MODULE);
    variable.scope = Scope::MODULE;
    variable.index = comp.module->variableNames.find(token.start, token.length);
    if (variable.index == -1) {
        // Implicitly define a module-level variable in
        // the hopes that we get a real definition later.
        variable.index = comp.module->declareVariable(comp.obj, token.start, token.length, token.line);
        // variable.setIndex(emit.declareVariableModule(token.str, token.line));
        if (variable.index == -2) parse.parseError("Too many module variables defined.");
    }
    // If there's an "=" after a bare name, it's a variable assignment.
    variable.bareName(canAssign);
    // if (canAssign && parse.match(TokenType::EQ)) {
    //     // Compile the right-hand side.
    //     comp.expression();
    //     variable.bareName();
    // }
    // variable.loadVariable();
    // parse.allowLineBeforeDot();
}

// Compiles a method signature for a named method or setter.
CRD_CODE void signature_name(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, Signature& signature) {
    signature.setType(SignatureType::GETTER);
    // If it's a setter, it can't also have a parameter list.
    if (signature.maybeSetter()) return;
    // The parameter list is optional.
    if (!parse.match(TokenType::LEFT_PAREN)) return;
    signature.setType(SignatureType::METHOD);
    // Allow new line before an empty argument list
    parse.ignoreNewlines();
    // Allow an empty parameter list.
    if (parse.match(TokenType::RIGHT_PAREN)) return;
    signature.finishArgOrParamList(false);
    parse.consume(TokenType::RIGHT_PAREN, "Expect ')' after parameters.");
}



// A string literal that contains interpolated expressions.
// Interpolation is syntactic sugar for calling ".join()" on a list. So the
// string:
//     "a %(b + c) d"
// is compiled roughly like:
//     ["a ", b + c, " d"].join()
CRD_CODE static void stringInterpolation(Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) {
    // Instantiate a new list.
    comp.loadCoreVariable("List");
    comp.emit.callMethod(0, "new()", 5);
    do {
        // The opening string part.
        const char* val = (const char*) std::get<LexValue::str_type>(parse.seePrevious().value.value).data();
        int len = (int) std::get<LexValue::str_type>(parse.seePrevious().value.value).length();
        comp.emit.emitConstant(OBJ_VAL(ObjString::create(comp.obj, val, len)));
        comp.emit.callMethod(1, "addCore_(_)", 11);
        // The interpolated expression.
        parse.ignoreNewlines();
        comp.expression();
        comp.emit.callMethod(1, "addCore_(_)", 11);
        parse.ignoreNewlines();
    } while (parse.match(TokenType::INTERPOLATION));
    // The trailing string part.
    parse.consume(TokenType::STRING, "Expect end of string interpolation.");
    const char* val = (const char*) std::get<LexValue::str_type>(parse.seePrevious().value.value).data();
    int len = (int) std::get<LexValue::str_type>(parse.seePrevious().value.value).length();
    comp.emit.emitConstant(OBJ_VAL(ObjString::create(comp.obj, val, len)));
    comp.emit.callMethod(1, "addCore_(_)", 11);
    // The list of interpolated parts.
    comp.emit.callMethod(0, "join()", 6);
}

CRD_CODE static GrammarRule makePrefix(GrammarFn prefix) {
    return GrammarRule(prefix, nullptr, nullptr, Precedence::NONE, nullptr);
}

CRD_CODE static GrammarRule makeInfix(Precedence prec, GrammarFn infix) {
    return GrammarRule(nullptr, infix, nullptr, prec, nullptr);
}

CRD_CODE static GrammarRule makeInfixOperator(Precedence prec, const char* name) {
    return GrammarRule(nullptr, infix_operator, signature_infix, prec, name);
}

CRD_CODE static GrammarRule makePrefixOperator(const char* name) {
    return GrammarRule(prefix_unaryOp, nullptr, signature_unary, Precedence::NONE, name);
}

CRD_CODE static GrammarRule makeOperator(const char* name) {
    return GrammarRule(prefix_unaryOp, infix_operator, signature_mixed, Precedence::TERM, name);
}

CRD_CODE GrammarRule GrammarRule::s_rules[] = {
        /* TokenType::LEFT_PAREN    */ makePrefix(prefix_grouping),
        /* TokenType::RIGHT_PAREN   */ GrammarRule(),
        /* TokenType::LEFT_BRACKET  */ GrammarRule(
            [](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_listmap(comp, parse, emit, rule, canAssign, true); }, 
                infix_listmap, signature_listmap, Precedence::CALL, nullptr),
        /* TokenType::RIGHT_BRACKET */ GrammarRule(),
        /* TokenType::LEFT_BRACE    */ makePrefix(
            [](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_listmap(comp, parse, emit, rule, canAssign, false); }
        ),
        /* TokenType::RIGHT_BRACE   */ GrammarRule(),
        /* TokenType::COLON         */ GrammarRule(),
        /* TokenType::DOT           */ makeInfix(Precedence::CALL, infix_call),
        /* TokenType::DOTDOT        */ makeInfixOperator(Precedence::RANGE, ".."),
        /* TokenType::DOTDOTDOT     */ makeInfixOperator(Precedence::RANGE, "..."),
        /* TokenType::COMMA         */ GrammarRule(),
        /* TokenType::STAR          */ makeInfixOperator(Precedence::FACTOR, "*"),
        /* TokenType::SLASH         */ makeInfixOperator(Precedence::FACTOR, "/"),
        /* TokenType::PERCENT       */ makeInfixOperator(Precedence::FACTOR, "%"),
        /* TokenType::HASH          */ GrammarRule(),
        /* TokenType::PLUS          */ makeInfixOperator(Precedence::TERM, "+"),
        /* TokenType::MINUS         */ makeOperator("-"),
        /* TokenType::LTLT          */ makeInfixOperator(Precedence::BITWISE_SHIFT, "<<"),
        /* TokenType::GTGT          */ makeInfixOperator(Precedence::BITWISE_SHIFT, ">>"),
        /* TokenType::PIPE          */ makeInfixOperator(Precedence::BITWISE_OR, "|"),
        /* TokenType::PIPEPIPE      */ makeInfix(Precedence::LOGICAL_OR, [](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { infix_logical(comp, parse, emit, rule, canAssign, Opcode::OR); }),
        /* TokenType::CARET         */ makeInfixOperator(Precedence::BITWISE_XOR, "^"),
        /* TokenType::AMP           */ makeInfixOperator(Precedence::BITWISE_AND, "&"),
        /* TokenType::AMPAMP        */ makeInfix(Precedence::LOGICAL_AND, [](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { infix_logical(comp, parse, emit, rule, canAssign, Opcode::AND); }),
        /* TokenType::BANG          */ makePrefixOperator("!"),
        /* TokenType::TILDE         */ makePrefixOperator("~"),
        /* TokenType::QUESTION      */ makeInfix(Precedence::ASSIGNMENT, infix_conditional),
        /* TokenType::EQ            */ GrammarRule(),
        /* TokenType::LT            */ makeInfixOperator(Precedence::COMPARISON, "<"),
        /* TokenType::GT            */ makeInfixOperator(Precedence::COMPARISON, ">"),
        /* TokenType::LTEQ          */ makeInfixOperator(Precedence::COMPARISON, "<="),
        /* TokenType::GTEQ          */ makeInfixOperator(Precedence::COMPARISON, ">="),
        /* TokenType::EQEQ          */ makeInfixOperator(Precedence::EQUALITY, "=="),
        /* TokenType::BANGEQ        */ makeInfixOperator(Precedence::EQUALITY, "!="),
        /* TokenType::BREAK         */ GrammarRule(),
        /* TokenType::CONTINUE      */ GrammarRule(),
        /* TokenType::CLASS         */ GrammarRule(),
        /* TokenType::CONSTRUCT     */ GrammarRule(nullptr, nullptr, signature_constructor, Precedence::NONE, nullptr),
        /* TokenType::ELSE          */ GrammarRule(),
        /* TokenType::FALSE         */ makePrefix([](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_constant(comp, parse, emit, rule, canAssign, Opcode::FALSE); }),
        /* TokenType::FOR           */ GrammarRule(),
        /* TokenType::FOREIGN       */ GrammarRule(),
        /* TokenType::IF            */ GrammarRule(),
        /* TokenType::IMPORT        */ GrammarRule(),
        /* TokenType::AS            */ GrammarRule(),
        /* TokenType::IN            */ GrammarRule(),
        /* TokenType::IS            */ makeInfixOperator(Precedence::IS, "is"),
        /* TokenType::NULL          */ makePrefix([](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_constant(comp, parse, emit, rule, canAssign, Opcode::NIL); }),
        /* TokenType::RETURN        */ GrammarRule(),
        /* TokenType::STATIC        */ GrammarRule(),
        /* TokenType::SUPER         */ makePrefix([](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_classkeyword(comp, parse, emit, rule, canAssign, true); }),
        /* TokenType::THIS          */ makePrefix([](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_classkeyword(comp, parse, emit, rule, canAssign, false); }),
        /* TokenType::TRUE          */ makePrefix([](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_constant(comp, parse, emit, rule, canAssign, Opcode::TRUE); }),
        /* TokenType::VAR           */ GrammarRule(),
        /* TokenType::WHILE         */ GrammarRule(),
        /* TokenType::FIELD         */ makePrefix(prefix_field),
        /* TokenType::STATIC_FIELD  */ makePrefix(prefix_staticfield),
        /* TokenType::NAME          */ GrammarRule(prefix_name, nullptr, signature_name, Precedence::NONE, nullptr),
        /* TokenType::NUMBER        */ makePrefix([](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_constant(comp, parse, emit, rule, canAssign, Opcode::CONSTANT); }),
        /* TokenType::STRING        */ makePrefix([](Compiler& comp, Parser& parse, CodeGenerator& emit, GrammarRule& rule, bool canAssign) { prefix_constant(comp, parse, emit, rule, canAssign, Opcode::CONSTANT); }),
        /* TokenType::LINE          */ GrammarRule(),
        /* TokenType::INTERPOLATION */ makePrefix(stringInterpolation),
        /* TokenType::ERROR         */ GrammarRule(),
        /* TokenType::EOF           */ GrammarRule()};

/************************************************************************
 * STATEMENTS & DEFINITIONS
 ************************************************************************
*/

CRD_CODE Statement::Statement(Compiler& compiler, Parser& parser, CodeGenerator& emit) : m_compiler(compiler), m_parser(parser), m_emit(emit) {}

CRD_CODE void IfStatement::compile() {
    // Compile the condition.
    this->m_parser.consume(TokenType::LEFT_PAREN, "Expect '(' after 'if'.");
    this->m_compiler.expression();
    this->m_parser.consume(TokenType::RIGHT_PAREN, "Expect ')' after if condition.");
    // Jump to the else branch if the condition is false.
    int ifJump = this->m_emit.emitJump(Opcode::JUMP_IF);
    // Compile the then branch.
    this->m_compiler.statement();
    // Compile the else branch if there is one.
    if (this->m_parser.match(TokenType::ELSE)) {
        // Jump over the else branch when the if branch is taken.
        int elseJump = this->m_emit.emitJump(Opcode::JUMP);
        this->m_emit.patchJump(ifJump);
        this->m_compiler.statement();
        // Patch the jump over the else.
        this->m_emit.patchJump(elseJump);
    }
    else this->m_emit.patchJump(ifJump);
}

CRD_CODE Loop::Loop(Compiler& compiler, Parser& parser, CodeGenerator& emit): Statement(compiler, parser, emit) {}

CRD_CODE void Loop::startLoop() {
    this->m_enclosing = this->m_compiler.getLoop();
    // this->m_start = this->m_emit.getBytecodeSize() - 1;
    // this->m_scopeDepth = this->m_emit.getScopeDepth();
    this->m_start = m_emit.fn->code.count - 1;
    this->m_scopeDepth = m_compiler.scopeDepth;
    this->m_compiler.setLoop(this);
}

CRD_CODE void Loop::testExitLoop() {
    this->m_exitJump = this->m_emit.emitJump(Opcode::JUMP_IF);
}

CRD_CODE void Loop::loopBody() {
    this->m_body = this->m_emit.fn->code.count; //= this->m_emit.getBytecodeSize();
    this->m_compiler.statement();
}

CRD_CODE void Loop::endLoop() {
    // We don't check for overflow here since the forward jump over the loop body
    // will report an error for the same problem.
    // int loopOffset = this->m_emit.getBytecodeSize() - this->m_start + 2;
    int loopOffset = this->m_emit.fn->code.count - this->m_start + 2;
    this->m_emit.emitShortArg(Opcode::LOOP, loopOffset);
    this->m_emit.patchJump(this->m_exitJump);
    // Find any break placeholder instructions (which will be Opcode::END in the
    // bytecode) and replace them with real jumps.
    int i = this->m_body;
    // while (i < this->m_emit.getBytecodeSize()) {
    //     if (this->m_emit.getCode()[i] == static_cast<u8>(Opcode::END)) {
    //         this->m_emit.getCode()[i] = static_cast<u8>(Opcode::JUMP);
    while (i < this->m_emit.fn->code.count) {
        if (this->m_emit.fn->code.data[i] == (u8)Opcode::END) {
            this->m_emit.fn->code.data[i] = (u8)Opcode::JUMP;
            this->m_emit.patchJump(i + 1);
            i += 3;
        }
        else {
            // Skip this instruction and its arguments.
            // i += 1 + getByteCountForArguments(this->m_emit.getCode(), this->m_emit.getConstants(), i);
            i += 1 + getByteCountForArguments(this->m_emit.fn->code, this->m_emit.fn->constants, i);
        }
    }
    this->m_compiler.setLoop(this->m_enclosing);
}

CRD_CODE void WhileStatement::compile() {
    this->startLoop();
    this->m_parser.consume(TokenType::LEFT_PAREN, "Expect '(' after 'while'.");
    this->m_compiler.expression();
    this->m_parser.consume(TokenType::RIGHT_PAREN, "Expect ')' after while condition.");
    this->testExitLoop();
    this->loopBody();
    this->endLoop();
}

CRD_CODE void ForStatement::compile() {
    // Create a scope for the hidden local variables used for the iterator.
    this->m_compiler.pushScope();
    this->m_parser.consume(TokenType::LEFT_PAREN, "Expect '(' after 'for'.");
    this->m_parser.consume(TokenType::NAME, "Expect for loop variable name.");
    // Remember the name of the loop variable.
    std::string_view name = std::string_view(this->m_parser.seePrevious().start, this->m_parser.seePrevious().length);
    this->m_parser.consume(TokenType::IN, "Expect 'in' after loop variable.");
    this->m_parser.ignoreNewlines();
    // Evaluate the sequence expression and store it in a hidden local variable.
    // The space in the variable name ensures it won't collide with a user-defined
    // variable.
    this->m_compiler.expression();
    // Verify that there is space to hidden local variables.
    // Note that we expect only two addLocal calls next to each other in the
    // following code.
    if (this->m_compiler.numLocals + 2 > Compiler::MAX_LOCALS) {
        this->m_parser.parseError(std::format("Cannot declare more than {} variables in one scope. (Not enough space for for-loops internal variables)", Compiler::MAX_LOCALS));
        return;
    }
    int seqSlot = this->m_compiler.addLocal("seq ", 4);
    // Create another hidden local for the iterator object.
    this->m_emit.emitOp(Opcode::NIL);
    int iterSlot = this->m_compiler.addLocal("iter ", 5);
    this->m_parser.consume(TokenType::RIGHT_PAREN, "Expect ')' after loop expression.");
    this->startLoop();
    // Advance the iterator by calling the ".iterate" method on the sequence.
    this->m_emit.loadLocal(seqSlot);
    this->m_emit.loadLocal(iterSlot);
    // Update and test the iterator.
    this->m_emit.callMethod(1, "iterate(_)", 10);
    this->m_emit.emitByteArg(Opcode::STORE_LOCAL, iterSlot);
    this->testExitLoop();
    // Get the current value in the sequence by calling ".iteratorValue".
    this->m_emit.loadLocal(seqSlot);
    this->m_emit.loadLocal(iterSlot);
    this->m_emit.callMethod(1, "iteratorValue(_)", 16);
    // Bind the loop variable in its own scope. This ensures we get a fresh
    // variable each iteration so that closures for it don't all see the same one.
    this->m_compiler.pushScope();
    this->m_compiler.addLocal(name.data(), name.length());
    this->loopBody();
    // Loop variable.
    this->m_compiler.popScope();
    this->endLoop();
    // Hidden variables.
    this->m_compiler.popScope();
}

CRD_CODE void VariableDefinition::compile() {
    // Grab its name, but don't declare it yet. A (local) variable shouldn't be
    // in scope in its own initializer.
    this->m_parser.consume(TokenType::NAME, "Expect variable name.");
    Token nameToken = this->m_parser.seePrevious();
    // Compile the initializer.
    if (this->m_parser.match(TokenType::EQ)) {
        this->m_parser.ignoreNewlines();
        this->m_compiler.expression();
    }
    else {
        // Default initialize it to null.
        this->m_emit.emitOp(Opcode::NIL);
    }
    // Now put it in scope.
    int symbol = this->m_compiler.declareVariable(&nameToken);
    this->m_compiler.defineVariable(symbol);
}

CRD_CODE void ImportDefinition::compile() {
    this->m_parser.ignoreNewlines();
    this->m_parser.consume(TokenType::STRING, "Expect a string after 'import'.");
    const char* module = (const char*) std::get<LexValue::str_type>(this->m_parser.seePrevious().value.value).data();
    int len = (int) std::get<LexValue::str_type>(this->m_parser.seePrevious().value.value).length();
    int moduleConstant = this->m_emit.addConstant(OBJ_VAL(ObjString::create(this->m_compiler.obj, module, len)));
    // Load the module.
    this->m_emit.emitShortArg(Opcode::IMPORT_MODULE, moduleConstant);
    // Discard the unused result value from calling the module body's closure.
    this->m_emit.emitOp(Opcode::POP);
    // The for clause is optional.
    if (!this->m_parser.match(TokenType::FOR)) return;
    // Compile the comma-separated list of variables to import.
    do {
        this->m_parser.ignoreNewlines();
        this->m_parser.consume(TokenType::NAME, "Expect variable name.");
        // We need to hold onto the source variable,
        // in order to reference it in the import later
        Token& sourceVariableToken = this->m_parser.seePrevious();
        // Define a string constant for the original variable name.
        Value obj = ObjString::create(this->m_compiler.obj, sourceVariableToken.start, sourceVariableToken.length);
        int sourceVariableConstant = this->m_emit.addConstant(obj);
        // Store the symbol we care about for the variable
        int slot = -1;
        if (this->m_parser.match(TokenType::AS)) {
            // import "module" for Source as Dest
            // Use 'Dest' as the name by declaring a new variable for it.
            // This parses a name after the 'as' and defines it.
            slot = this->m_compiler.declareNamedVariable();
        } else {
            // import "module" for Source
            // Uses 'Source' as the name directly
            slot = this->m_compiler.declareVariable(&sourceVariableToken);
        }
        // Load the variable from the other module.
        this->m_emit.emitShortArg(Opcode::IMPORT_VARIABLE, sourceVariableConstant);
        // Store the result in the variable here.
        this->m_compiler.defineVariable(slot);
    } while (this->m_parser.match(TokenType::COMMA));
}

CRD_CODE void ClassDefinition::compile() {
    // Create a variable to store the class in.
    Variable classVariable(&this->m_compiler);
    classVariable.setScope(this->m_compiler.getScopeDepth() == -1 ? Scope::MODULE : Scope::LOCAL);
    classVariable.setIndex(this->m_compiler.declareNamedVariable());
    // Create shared class name value
    Value obj = ObjString::create(this->m_compiler.obj, this->m_parser.seePrevious().start, this->m_parser.seePrevious().length);
    // Make a string constant for the name.
    this->m_emit.emitConstant(obj);
    // Load the superclass (if there is one).
    // Implicitly inherit from Object.
    if (this->m_parser.match(TokenType::IS)) {
        this->m_compiler.parsePrecedence(Precedence::CALL);
    } else this->m_compiler.loadCoreVariable("Object");
    // Store a placeholder for the number of fields argument. We don't know the
    // count until we've compiled all the methods to see which fields are used.
    int numFieldsInstruction = -1;
    if (this->m_isForeign) {
        this->m_emit.emitOp(Opcode::FOREIGN_CLASS);
    } else {
        numFieldsInstruction =this->m_emit.emitByteArg(Opcode::CLASS, 255);
    }
    // Store it in its name.
    this->m_compiler.defineVariable(classVariable.index);
    // Push a local variable scope. Static fields in a class body are hoisted out
    // into local variables declared in this scope. Methods that use them will
    // have upvalues referencing them.
    this->m_compiler.pushScope();
    ClassInfo classInfo;
    classInfo.isForeign = m_isForeign;
    classInfo.name = AS_STRING(obj);
    // Set up a symbol table for the class's fields. We'll initially compile
    // them to slots starting at zero. When the method is bound to the class, the
    // bytecode will be adjusted by [bindMethod] to take inherited fields
    // into account.
    classInfo.fields.init();
    // Set up symbol buffers to track duplicate static and instance methods.
    classInfo.methods.init();
    classInfo.staticMethods.init();
    m_compiler.enclosingClass = &classInfo;
    // Compile the method definitions.
    this->m_parser.consume(TokenType::LEFT_BRACE, "Expect '{' after class declaration.");
    this->m_parser.matchLine();
    while (!this->m_parser.match(TokenType::RIGHT_BRACE)) {
        if (!this->method(classVariable)) break;
        // Don't require a newline after the last definition.
        if (this->m_parser.match(TokenType::RIGHT_BRACE)) break;
        this->m_parser.consumeLine("Expect newline after definition in class.");
    }
    // Update the class with the number of fields.
    // if (!this->m_isForeign) this->m_emit.getCode()[numFieldsInstruction] = (u8) classInfo.fields.size();
    if (!this->m_isForeign) this->m_emit.fn->code.data[numFieldsInstruction] = (u8) classInfo.fields.count;
    // this->m_emit.setEnclosingClass(nullptr);
    // Clear symbol tables for tracking field and method names.
    classInfo.fields.clear(this->m_compiler.obj);
    classInfo.methods.clear(this->m_compiler.obj);
    classInfo.staticMethods.clear(this->m_compiler.obj);
    m_compiler.enclosingClass = nullptr;
    this->m_compiler.popScope();
}

CRD_CODE void ClassDefinition::createConstructor(Signature& signature, int initializerSymbol) {
    Compiler methodCompiler(this->m_compiler.obj, true, &this->m_compiler, &this->m_parser);
    methodCompiler.init();
    // Allocate the instance.
    methodCompiler.getEmitter().emitOp(this->m_compiler.enclosingClass->isForeign ? Opcode::FOREIGN_CONSTRUCT : Opcode::CONSTRUCT);
    // Run its initializer.
    methodCompiler.getEmitter().emitShortArg((Opcode)(static_cast<u8>(Opcode::CALL_0) + signature.getArity()), initializerSymbol);
    // Return the instance.
    methodCompiler.getEmitter().emitOp(Opcode::RETURN);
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
    this->m_emit.emitShortArg(instruction, methodSymbol);
}

CRD_CODE int ClassDefinition::declareMethod(Signature& signature, std::string_view name) {
    int symbol = signature.signatureSymbol();
    // See if the class has already declared method with this signature.
    ClassInfo* classInfo = m_compiler.enclosingClass;
    Buffer<int>* methods = classInfo->inStatic
                               ? &classInfo->staticMethods
                               : &classInfo->methods;
    for (int i = 0; i < methods->count; i++) {
        if (methods->data[i] == symbol) {
            const char* staticPrefix = classInfo->inStatic ? "static " : "";
            this->m_parser.parseError(std::format("Class {} already defines a {}method '{}'.", (const char*) classInfo->name->value, staticPrefix, name));
            break;
        }
    }
    methods->write(this->m_compiler.obj, symbol);
    return symbol;
}

CRD_CODE bool ClassDefinition::method(Variable classVariable) {
    bool isForeignMethod = this->m_parser.match(TokenType::FOREIGN);
    bool isStatic = this->m_parser.match(TokenType::STATIC);
    this->m_compiler.enclosingClass->inStatic = isStatic;
    GrammarRule& signatureFn = *this->m_compiler.getRule(this->m_parser.seeCurrent().type);
    this->m_parser.nextToken();
    if (signatureFn.method == nullptr) {
        this->m_parser.parseError("Expect method definition.");
        return false;
    }
    // Build the method signature.
    Compiler methodCompiler(this->m_compiler.obj, true, &this->m_compiler, &this->m_parser);
    std::string_view str(this->m_parser.seePrevious().start, this->m_parser.seePrevious().length);
    Signature signature(str, SignatureType::GETTER, 0, methodCompiler, this->m_parser, methodCompiler.emit);
    this->m_compiler.enclosingClass->signature = &signature;
    methodCompiler.init();
    // Compile the method signature.
    signatureFn.method(methodCompiler, this->m_parser, methodCompiler.emit, signatureFn, signature);
    // methodCompiler.setInitializer(signature.getType() == SignatureType::INITIALIZER);
    methodCompiler.isInitializer = signature.getType() == SignatureType::INITIALIZER;
    if (isStatic && signature.getType() == SignatureType::INITIALIZER) {
        this->m_parser.parseError("A constructor cannot be static.");
    }
    // Check for duplicate methods. Doesn't matter that it's already been
    // defined, error will discard bytecode anyway.
    // Check if the method table already contains this symbol
    std::string fullSignature = signature.signatureToString();
    int methodSymbol = this->declareMethod(signature, fullSignature);
    if (isForeignMethod) {
        // Define a constant for the signature.
        this->m_emit.emitConstant(ObjString::create(this->m_compiler.obj,
            fullSignature.c_str(), fullSignature.length()));
        // We don't need the function we started compiling in the parameter list
        // any more.
        methodCompiler.obj->compiler = methodCompiler.parent;
    } else {
        this->m_parser.consume(TokenType::LEFT_BRACE, "Expect '{' to begin method body.");
        methodCompiler.finishBody();
        // methodCompiler.getEmitter().finalizeCompilation(fullSignature);
        methodCompiler.finalizeCompilation(fullSignature.c_str(), fullSignature.length());
    }
    // Define the method. For a constructor, this defines the instance
    // initializer method.
    this->defineMethod(classVariable, isStatic, methodSymbol);
    if (signature.getType() == SignatureType::INITIALIZER) {
        // Also define a matching constructor method on the metaclass.
        signature.setType(SignatureType::METHOD);
        int constructorSymbol = signature.signatureSymbol();
        this->createConstructor(signature, methodSymbol);
        this->defineMethod(classVariable, true, constructorSymbol);
    }
    return true;
}

} // namespace 