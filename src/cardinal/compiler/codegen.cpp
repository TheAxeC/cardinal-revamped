#include "codegen.h"

#include "parser.h"
#include <format>

#if DEBUG_DUMP_COMPILED_CODE
    #include "utils/debug.h"
#endif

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

CRD_CODE const int CodeGenerator::s_MAX_LOCALS = 256;

CRD_CODE const int CodeGenerator::s_MAX_VARIABLE_NAME = 64;

CRD_CODE const int CodeGenerator::s_MAX_CONSTANTS = (1 << 16);;

CRD_CODE CodeGenerator::CodeGenerator(Interpreter& obj, Parser& parser, bool isMethod, CodeGenerator* parent) : m_obj(obj), m_parser(parser) {
    if (parent) {
        this->m_parent = parent;
        this->m_module = parent->m_module;
        this->m_fn = ObjFn::create(&this->m_obj, this->m_module, this->m_numLocals);
    }
    if (isMethod) this->m_locals[0] = Local{"this", 4, -1, false};
    else this->m_locals[0] = Local{nullptr, 0, -1, false};
    if (parent == nullptr) this->m_scopeDepth = -1;
    else this->m_scopeDepth = 0;
}

// CRD_CODE void CodeGenerator::init(Parser* parser, Interpreter* obj) {
//     this->parser = parser;
//     this->obj = obj;
// }

CRD_CODE void CodeGenerator::setFunction(ObjFn* fn) {
    this->m_fn = fn;
}

CRD_CODE ObjFn* CodeGenerator::finalizeCompilation(const char* debugName, int length) {
    // If we hit an error, don't finish the function since it's borked anyway.
    if (this->m_parser.hasError()) {
        this->m_obj.compiler = this->m_parent;
        return nullptr;
    }
    // Mark the end of the bytecode. Since it may contain multiple early returns,
    // we can't rely on (u8)Opcode::RETURN to tell us we're at the end.
    this->emitOp(Opcode::END);
    this->m_fn->bindName(&this->m_obj, debugName, length);
    // In the function that contains this one, load the resulting function object.
    if (this->m_parent != nullptr) {
        int constant = this->m_parent->addConstant(OBJ_VAL(this->m_fn));
        // Wrap the function in a closure. We do this even if it has no upvalues so
        // that the VM can uniformly assume all called objects are closures. This
        // makes creating a function a little slower, but makes invoking them
        // faster. Given that functions are invoked more often than they are
        // created, this is a win.
        this->m_parent->emitShortArg(Opcode::CLOSURE, constant);
        // Emit arguments for each upvalue to know whether to capture a local or
        // an upvalue.
        for (int i = 0; i < this->m_fn->numUpvalues; i++) {
            this->m_parent->emitByte(this->m_upvalues[i].isLocal ? 1 : 0);
            this->m_parent->emitByte(this->m_upvalues[i].index);
        }
    }
    this->m_obj.compiler = this->m_parent;
    #if DEBUG_DUMP_COMPILED_CODE
        if (this->m_obj.initialised) Debug::dumpCode(&this->m_obj, this->m_fn);
    #endif
    return this->m_fn;
}

// Emits one single-byte argument. Returns its index.
CRD_CODE int CodeGenerator::emitByte(int byte) {
    this->m_fn->code.write(&this->m_obj, (u8)byte);
    this->m_fn->debug->sourceLines.write(&this->m_obj, this->m_parser.getLine());
    return this->m_fn->code.count - 1;
}

// Emits one bytecode instruction.
CRD_CODE void CodeGenerator::emitOp(Opcode instruction) {
    this->emitByte((u8)instruction);
    // Keep track of the stack's high water mark.
    this->m_numSlots += opcodeInfos[(u8)instruction].stackEffect;
    if (this->m_numSlots > this->m_fn->maxSlots) this->m_fn->maxSlots = this->m_numSlots;
}

// Emits one 16-bit argument, which will be written big endian.
CRD_CODE void CodeGenerator::emitShort(int arg) {
    this->emitByte((arg >> 8) & 0xff);
    this->emitByte(arg & 0xff);
}

// Emits one bytecode instruction followed by a 8-bit argument. Returns the
// index of the argument in the bytecode.
CRD_CODE int CodeGenerator::emitByteArg(Opcode instruction, int arg) {
    this->emitOp(instruction);
    return this->emitByte(arg);
}

// Emits one bytecode instruction followed by a 16-bit argument, which will be
// written big endian.
CRD_CODE void CodeGenerator::emitShortArg(Opcode instruction, int arg) {
    this->emitOp(instruction);
    this->emitShort(arg);
}

// Emits [instruction] followed by a placeholder for a jump offset. The
// placeholder can be patched by calling [jumpPatch]. Returns the index of the
// placeholder.
CRD_CODE int CodeGenerator::emitJump(Opcode instruction) {
    this->emitOp(instruction);
    this->emitByte(0xff);
    return this->emitByte(0xff) - 1;
}

CRD_CODE void CodeGenerator::patchJump(int offset) {
    // -2 to adjust for the bytecode for the jump offset itself.
    int jump = this->m_fn->code.count - offset - 2;
    if (jump > CodeGenerator::s_MAX_JUMP) this->m_parser.parseError("Too much code to jump over.");

    this->m_fn->code.data[offset] = (jump >> 8) & 0xff;
    this->m_fn->code.data[offset + 1] = jump & 0xff;
}

CRD_CODE void CodeGenerator::replacePlaceholderJump(int i) {
    while (i < this->m_fn->code.count) {
        if (this->m_fn->code.data[i] == (u8)Opcode::END) {
            this->m_fn->code.data[i] = (u8)Opcode::JUMP;
            this->patchJump(i + 1);
            i += 3;
        }
        else {
            // Skip this instruction and its arguments.
            i += 1 + getByteCountForArguments(this->m_fn->code, this->m_fn->constants, i);
        }
    }
}

CRD_CODE void CodeGenerator::updateForeignClass(int numFieldsInstruction, u8 cnt) {
    this->m_fn->code.data[numFieldsInstruction] = cnt;
}

CRD_CODE void CodeGenerator::callMethod(int numArgs, const char* name, int length) {
    int symbol = this->m_obj.ensureMethodName(std::string_view(name, length));
    this->emitShortArg((Opcode)((u8)Opcode::CALL_0 + numArgs), symbol);
}

// Creates a new constant for the current value and emits the bytecode to load
// it from the constant table.
CRD_CODE void CodeGenerator::emitConstant(Value value) {
    int constant = this->addConstant(value);
    // Compile the code to load the constant.
    this->emitShortArg(Opcode::CONSTANT, constant);
}

// Adds [constant] to the constant pool and returns its index.
CRD_CODE int CodeGenerator::addConstant(Value constant) {
    if (this->m_parser.hasError()) return -1;
    // See if we already have a constant for the value. If so, reuse it.
    if (this->m_constants != nullptr) {
        Value existing = this->m_constants->get(constant);
        if (IS_NUM(existing)) return (int)AS_NUM(existing);
    }
    // It's a new constant.
    if (this->m_fn->constants.count < CodeGenerator::s_MAX_CONSTANTS) {
        if (IS_OBJ(constant)) this->m_obj.pushRoot(AS_OBJ(constant));
        this->m_fn->constants.write(&this->m_obj, constant);
        if (IS_OBJ(constant)) this->m_obj.popRoot();

        if (this->m_constants == NULL) {
            this->m_constants = ObjMap::create(&this->m_obj);
        }
        this->m_constants->set(&this->m_obj, constant, NUM_VAL(this->m_fn->constants.count - 1));
    }
    else this->m_parser.parseError(std::format("A function may only contain {} unique constants.", CodeGenerator::s_MAX_CONSTANTS));

    return this->m_fn->constants.count - 1;
}

CRD_CODE void CodeGenerator::loadLocal(int slot) {
    if (slot <= 8) this->emitOp((Opcode)((u8)Opcode::LOAD_LOCAL_0 + slot));
    else this->emitByteArg(Opcode::LOAD_LOCAL, slot);
}

CRD_CODE void CodeGenerator::popSlots(int popped) {
    this->m_numSlots -= popped;
}

CRD_CODE int CodeGenerator::addLocal(const char* name, int length) {
    Local* local = &this->m_locals[this->m_numLocals];
    local->name = name;
    local->length = length;
    local->depth = this->m_scopeDepth;
    local->isUpvalue = false;
    return this->m_numLocals++;
}

CRD_CODE int CodeGenerator::declareVariable(Token* token) {
    if (token == nullptr) token = &this->m_parser.seePrevious();
    if (token->length > CodeGenerator::s_MAX_VARIABLE_NAME) this->m_parser.parseError(std::format("Variable name cannot be longer than {} characters.", CodeGenerator::s_MAX_VARIABLE_NAME));
    // Top-level module scope.
    if (this->m_scopeDepth == -1) {
        int line = -1;
        int symbol = this->m_module->defineVariable(&this->m_obj, token->start, token->length, NULL_VAL, &line);
        if (symbol == -1) {
            this->m_parser.parseError("Module variable is already defined.");
        }
        else if (symbol == -2) this->m_parser.parseError("Too many module variables defined.");
        else if (symbol == -3) this->m_parser.parseError(std::format("Variable '{}' referenced before this definition (first use at line {}).", std::string_view(token->start, token->length), line));
        return symbol;
    }
    // See if there is already a variable with this name declared in the current
    // scope. (Outer scopes are OK: those get shadowed.)
    for (int i = this->m_numLocals - 1; i >= 0; i--) {
        Local* local = &this->m_locals[i];
        // Once we escape this scope and hit an outer one, we can stop.
        if (local->depth < this->m_scopeDepth) break;
        if (local->length == token->length &&
            memcmp(local->name, token->start, token->length) == 0) {
            this->m_parser.parseError("Variable is already declared in this scope.");
            return i;
        }
    }
    if (this->m_numLocals == CodeGenerator::s_MAX_LOCALS) {
        this->m_parser.parseError(std::format("Cannot declare more than {} variables in one scope.", CodeGenerator::s_MAX_LOCALS));
        return -1;
    }
    return this->addLocal(token->start, token->length);
}

CRD_CODE int CodeGenerator::declareNamedVariable() {
    this->m_parser.consume(TokenType::NAME, "Expect variable name.");
    return declareVariable(nullptr);
}

CRD_CODE void CodeGenerator::defineVariable(int symbol) {
    // Store the variable. If it's a local, the result of the initializer is
    // in the correct slot on the stack already so we're done.
    if (this->m_scopeDepth >= 0) return;
    // It's a module-level variable, so store the value in the module slot and
    // then discard the temporary for the initializer.
    this->emitShortArg(Opcode::STORE_MODULE_VAR, symbol);
    this->emitOp(Opcode::POP);
}

CRD_CODE void CodeGenerator::pushScope() {
    this->m_scopeDepth++;
}


CRD_CODE void CodeGenerator::loadCoreVariable(const char* name) {
    int symbol = this->m_module->variableNames.find(name, strlen(name));
    ASSERT(symbol != -1, "Should have already defined core name.");
    this->emitShortArg(Opcode::LOAD_MODULE_VAR, symbol);
}

CRD_CODE void CodeGenerator::loadThis() {
    Variable var(*this, "this", 4);
    var.loadVariable();
}

CRD_CODE int CodeGenerator::resolveLocal(const char* name, int length) {
    // Look it up in the local scopes. Look in reverse order so that the most
    // nested variable is found first and shadows outer ones.
    for (int i = this->m_numLocals - 1; i >= 0; i--) {
        if (this->m_locals[i].length == length &&
            memcmp(name, this->m_locals[i].name, length) == 0) {
            return i;
        }
    }
    return -1;
}

CRD_CODE CodeGenerator* CodeGenerator::getEnclosingClassCompiler() {
    CodeGenerator* comp = this;
    while (comp != nullptr) {
        if (comp->m_enclosingClass != nullptr) return comp;
        comp = comp->m_parent;
    }
    return nullptr;
}

CRD_CODE int CodeGenerator::findUpvalue(const char* name, int length) {
    // If we are at the top level, we didn't find it.
    if (this->m_parent == nullptr) return -1;
    // If we hit the method boundary (and the name isn't a static field), then
    // stop looking for it. We'll instead treat it as a self send.
    if (name[0] != '_' && this->m_parent->m_enclosingClass != nullptr) return -1;
    // See if it's a local variable in the immediately enclosing function.
    int local = this->m_parent->resolveLocal(name, length);
    if (local != -1) {
        // Mark the local as an upvalue so we know to close it when it goes out of
        // scope.
        this->m_parent->m_locals[local].isUpvalue = true;
        return this->addUpvalue(true, local);
    }
    // See if it's an upvalue in the immediately enclosing function. In other
    // words, if it's a local variable in a non-immediately enclosing function.
    // This "flattens" closures automatically: it adds upvalues to all of the
    // intermediate functions to get from the function where a local is declared
    // all the way into the possibly deeply nested function that is closing over
    // it.
    int upvalue = this->m_parent->findUpvalue(name, length);
    if (upvalue != -1) return this->addUpvalue(false, upvalue);
    // If we got here, we walked all the way up the parent chain and couldn't
    // find it.
    return -1;
}

CRD_CODE void CodeGenerator::popScope() {
    int popped = this->discardLocals(this->m_scopeDepth);
    this->m_numLocals -= popped;
    this->popSlots(popped);
    this->m_scopeDepth--;
}

CRD_CODE int CodeGenerator::addUpvalue(bool isLocal, int index) {
    // Look for an existing one.
    for (int i = 0; i < this->m_fn->numUpvalues; i++) {
        CompilerUpvalue* upvalue = &this->m_upvalues[i];
        if (upvalue->index == index && upvalue->isLocal == isLocal) return i;
    }
    // If we got here, it's a new upvalue.
    this->m_upvalues[this->m_fn->numUpvalues].isLocal = isLocal;
    this->m_upvalues[this->m_fn->numUpvalues].index = index;
    return this->m_fn->numUpvalues++;
}

CRD_CODE int CodeGenerator::discardLocals(int depth) {
    ASSERT(this->m_scopeDepth > -1, "Cannot exit top-level scope.");
    int local = this->m_numLocals - 1;
    while (local >= 0 && this->m_locals[local].depth >= depth) {
        // If the local was closed over, make sure the upvalue gets closed when it
        // goes out of scope on the stack. We use emitByte() and not emitOp() here
        // because we don't want to track that stack effect of these pops since the
        // variables are still in scope after the break.
        if (this->m_locals[local].isUpvalue) this->emitByte((u8)Opcode::CLOSE_UPVALUE);
        else this->emitByte((u8)Opcode::POP);
        local--;
    }
    return this->m_numLocals - local - 1;
}

/************************************************************************
 * VARIABLE
 ************************************************************************
*/

CRD_CODE Variable::Variable(CodeGenerator& comp, const char* name, int length): m_comp(comp) {
    this->m_scope = Scope::LOCAL;
    this->m_index = comp.resolveLocal(name, length);
    if (this->m_index != -1) return;
    // Tt's not a local, so guess that it's an upvalue.
    this->m_scope = Scope::UPVALUE;
    this->m_index = comp.findUpvalue(name, length);
}

CRD_CODE void Variable::loadVariable() {
    switch (this->m_scope) {
        case Scope::LOCAL: this->m_comp.loadLocal(this->m_index); break;
        case Scope::UPVALUE: this->m_comp.emitByteArg(Opcode::LOAD_UPVALUE, this->m_index); break;
        case Scope::MODULE: this->m_comp.emitShortArg(Opcode::LOAD_MODULE_VAR, this->m_index); break;
        default: break;
    }
}

CRD_CODE void Variable::bareName() {
    // Emit the store instruction.
    switch (this->m_scope) {
        case Scope::LOCAL: this->m_comp.emitByteArg(Opcode::STORE_LOCAL, this->m_index); break;
        case Scope::UPVALUE: this->m_comp.emitByteArg(Opcode::STORE_UPVALUE, this->m_index); break;
        case Scope::MODULE: this->m_comp.emitShortArg(Opcode::STORE_MODULE_VAR, this->m_index); break;
        default: break;
    }
}

CRD_CODE Variable Variable::resolveName(CodeGenerator& comp, const char* name, int length) {
    Variable variable(comp, name, length);
    if (variable.m_index != -1) return variable;
    variable.m_scope = Scope::MODULE;
    variable.m_index = comp.getModule()->variableNames.find(name, length);
    return variable;
}

}  // namespace Cardinal