#include "variables.h"

#include "parser.h"
#include "compiler.h"

namespace Cardinal {
CRD_CODE Signature::Signature(Compiler* comp, SignatureType type) {
    // Get the token for the method name.
    Token* token = comp->parser->previous;
    this->name = token->start;
    this->length = token->length;
    this->type = type;
    this->arity = 0;
    this->comp = comp;
    if (this->length > Signature::MAX_METHOD_NAME) {
        comp->parser->parseError("Method names cannot be longer than %d characters.",
              Signature::MAX_METHOD_NAME);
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
    if (numArgs == Signature::MAX_PARAMETERS + 1) this->comp->parser->parseError("Methods cannot have more than %d parameters.", Signature::MAX_PARAMETERS);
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

CRD_CODE Variable::Variable(Compiler* comp, const char* name, int length) {
    this->comp = comp;
    this->scope = SCOPE_LOCAL;
    this->index = comp->resolveLocal(name, length);
    if (this->index != -1) return;
    // Tt's not a local, so guess that it's an upvalue.
    this->scope = SCOPE_UPVALUE;
    this->index = comp->findUpvalue(name, length);
}

CRD_CODE void Variable::loadVariable() {
    switch (this->scope) {
    case SCOPE_LOCAL:
        this->comp->emit.loadLocal(this->index);
        break;
    case SCOPE_UPVALUE:
        this->comp->emit.emitByteArg(Opcode::LOAD_UPVALUE, this->index);
        break;
    case SCOPE_MODULE:
        this->comp->emit.emitShortArg(Opcode::LOAD_MODULE_VAR, this->index);
        break;
    default:
        break;
    }
}

// Compiles a read or assignment to [variable].
CRD_CODE void Variable::bareName(bool canAssign) {
    // If there's an "=" after a bare name, it's a variable assignment.
    if (canAssign && this->comp->parser->match(TokenType::EQ)) {
        // Compile the right-hand side.
        this->comp->expression();
        // Emit the store instruction.
        switch (this->scope) {
            case SCOPE_LOCAL:
                this->comp->emit.emitByteArg(Opcode::STORE_LOCAL, this->index);
                break;
            case SCOPE_UPVALUE:
                this->comp->emit.emitByteArg(Opcode::STORE_UPVALUE, this->index);
                break;
            case SCOPE_MODULE:
                this->comp->emit.emitShortArg(Opcode::STORE_MODULE_VAR, this->index);
                break;
            default:
                break;
        }
        return;
    }
    // Emit the load instruction.
    this->loadVariable();
    this->comp->parser->allowLineBeforeDot();
}

CRD_CODE Variable Variable::resolveName(Compiler* comp, const char* name, int length) {
    Variable variable(comp, name, length);
    if (variable.index != -1) return variable;
    variable.scope = SCOPE_MODULE;
    variable.index = comp->module->variableNames.find(name, length);
    return variable;
}

// Emit the final ClassAttributes that exists at runtime
CRD_CODE void ClassInfo::emitClassAttributes(Compiler* compiler, CodeGenerator* emit) {
    compiler->loadCoreVariable("ClassAttributes");
    (this->classAttributes != nullptr) ? this->emitAttributes(compiler, emit, this->classAttributes) : emit->emitOp(Opcode::NIL);
    (this->methodAttributes != nullptr) ? this->emitAttributeMethods(compiler, emit, this->methodAttributes) : emit->emitOp(Opcode::NIL);
    emit->callMethod(2, "new(_,_)", 8);
}

// Methods are stored as method <-> attributes, so we have to have
// an indirection to resolve for methods
CRD_CODE void ClassInfo::emitAttributeMethods(Compiler* compiler, CodeGenerator* emit, ObjMap* attributes) {
    // Instantiate a new map for the attributes
    compiler->loadCoreVariable("Map");
    emit->callMethod(0, "new()", 5);
    for (u32 methodIdx = 0; methodIdx < attributes->capacity; methodIdx++) {
        const MapEntry* methodEntry = &attributes->entries[methodIdx];
        if (IS_UNDEFINED(methodEntry->key)) continue;
        emit->emitConstant(methodEntry->key);
        ObjMap* attributeMap = AS_MAP(methodEntry->value);
        this->emitAttributes(compiler, emit, attributeMap);
        emit->callMethod(2, "addCore_(_,_)", 13);
    }
}

// Emit the attributes in the give map onto the stack
CRD_CODE void ClassInfo::emitAttributes(Compiler* compiler, CodeGenerator* emit, ObjMap* attributes) {
    // Instantiate a new map for the attributes
    compiler->loadCoreVariable("Map");
    emit->callMethod(0, "new()", 5);
    // The attributes are stored as group = { key:[value, value, ...] }
    // so our first level is the group map
    for (u32 groupIdx = 0; groupIdx < attributes->capacity; groupIdx++) {
        const MapEntry* groupEntry = &attributes->entries[groupIdx];
        if (IS_UNDEFINED(groupEntry->key)) continue;
        // group key
        emit->emitConstant(groupEntry->key);
        // group value is gonna be a map
        compiler->loadCoreVariable("Map");
        emit->callMethod(0, "new()", 5);
        ObjMap* groupItems = AS_MAP(groupEntry->value);
        for (u32 itemIdx = 0; itemIdx < groupItems->capacity; itemIdx++) {
            const MapEntry* itemEntry = &groupItems->entries[itemIdx];
            if (IS_UNDEFINED(itemEntry->key)) continue;
            emit->emitConstant(itemEntry->key);
            // Attribute key value, key = []
            compiler->loadCoreVariable("List");
            emit->callMethod(0, "new()", 5);
            // Add the items to the key list
            ObjList* items = AS_LIST(itemEntry->value);
            for (int itemIdx = 0; itemIdx < items->elements.count; ++itemIdx) {
                emit->emitConstant(items->elements.data[itemIdx]);
                emit->callMethod(1, "addCore_(_)", 11);
            }
            // Add the list to the map
            emit->callMethod(2, "addCore_(_,_)", 13);
        }
        // Add the key/value to the map
        emit->callMethod(2, "addCore_(_,_)", 13);
    }
}
} // namespace Cardinal