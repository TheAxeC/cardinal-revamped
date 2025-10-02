#include "codegen.h"

#include "parser.h"
#include <format>
#include <cstring>

#if DEBUG_DUMP_COMPILED_CODE
    #include "utils/debug.h"
#endif

namespace Cardinal {

CRD_CODE const int CodeGenerator::s_MAX_LOCALS = 256;
CRD_CODE const int CodeGenerator::s_MAX_VARIABLE_NAME = 64;
CRD_CODE const int CodeGenerator::s_MAX_CONSTANTS = (1 << 16);;

CRD_CODE CodeGenerator::CodeGenerator(Environment& obj, Parser& parser, bool isMethod, CodeGenerator* parent) : m_obj(obj), m_parser(parser) {
    if (parent) {
        this->m_parent = parent;
        this->m_obj.setCompiler(this);
        this->m_module = parent->m_module;
        this->m_fn = this->m_obj.create<ObjFn>(MemoryTag::OBJ_FN, this->m_obj, this->m_module, this->m_numLocals);
        this->m_obj.pushRoot(this->m_fn);
    }
    this->m_constants = this->m_obj.create<ObjMap>(MemoryTag::OBJ_MAP, this->m_obj);
    this->m_obj.pushRoot(this->m_constants);
    if (isMethod) this->m_locals[0] = Local{"this", 4, -1, false};
    else this->m_locals[0] = Local{nullptr, 0, -1, false};
    if (parent == nullptr) this->m_scopeDepth = -1;
    else this->m_scopeDepth = 0;
}

CRD_CODE void CodeGenerator::setFunction(ObjFn* fn) {
    ASSERT(this->m_fn == nullptr, "Function must be null.");
    this->m_fn = fn;
    this->m_obj.pushRoot(this->m_fn);
}

CRD_CODE ObjFn* CodeGenerator::finalizeCompilation(const char* debugName, int length) {
    // If we hit an error, don't finish the function since it's borked anyway.
    if (this->m_parser.hasError()) {
        this->m_obj.setCompiler(this->m_parent);
        return nullptr;
    }
    // Mark the end of the bytecode. Since it may contain multiple early returns,
    // we can't rely on (u8)Opcode::RETURN to tell us we're at the end.
    this->emitOp(Opcode::END);
    this->m_fn->setName(debugName);
    // In the function that contains this one, load the resulting function object.
    if (this->m_parent != nullptr) {
        int constant = this->m_parent->addConstant(Value(this->m_fn));
        // Wrap the function in a closure. We do this even if it has no upvalues so
        // that the VM can uniformly assume all called objects are closures. This
        // makes creating a function a little slower, but makes invoking them
        // faster. Given that functions are invoked more often than they are
        // created, this is a win.
        this->m_parent->emitShortArg(Opcode::CLOSURE, constant);
        // Emit arguments for each upvalue to know whether to capture a local or
        // an upvalue.
        for (int i = 0; i < this->m_fn->getNumUpvalues(); i++) {
            this->m_parent->emitByte(this->m_upvalues[i].isLocal ? 1 : 0);
            this->m_parent->emitByte(this->m_upvalues[i].index);
        }
    }
    this->m_obj.setCompiler(this->m_parent);
    this->m_obj.popRoot(2);
    #if DEBUG_DUMP_COMPILED_CODE
        this->m_obj.write(Debug::dumpCode(&this->m_obj, this->m_fn));
    #endif
    return this->m_fn;
}

CRD_CODE void CodeGenerator::finishBody(bool isInitializer, bool isExpressionBody) {
    if (isInitializer) {
        // If the initializer body evaluates to a value, discard it.
        if (isExpressionBody) this->emitOp(Opcode::POP);
        // The receiver is always stored in the first local slot.
        this->emitOp(Opcode::LOAD_LOCAL_0);
    } else if (!isExpressionBody) {
        // Implicitly return null in statement bodies.
        this->emitOp(Opcode::NIL);
    }
    this->emitOp(Opcode::RETURN);
}

// Emits one single-byte argument. Returns its index.
CRD_CODE int CodeGenerator::emitByte(int byte) {
    this->m_fn->pushInstruction(byte, this->m_parser.getLine());
    return this->m_fn->getCodeCount() - 1;
}

// Emits one bytecode instruction.
CRD_CODE void CodeGenerator::emitOp(Opcode instruction) {
    this->emitByte((u8)instruction);
    // Keep track of the stack's high water mark.
    this->m_numSlots += opcodeInfos[(u8)instruction].stackEffect;
    if (this->m_numSlots > this->m_fn->getMaxSlots()) this->m_fn->setMaxSlots(this->m_numSlots);
}

// Emits one 16-bit argument, which will be written big endian.
CRD_CODE void CodeGenerator::emitShort(int arg) {
    this->emitByte((arg >> 8) & 0xff);
    this->emitByte(arg & 0xff);
}

CRD_CODE void CodeGenerator::emitSuperClass() {
    this->emitShort(this->addConstant(Value::Nil()));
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
CRD_CODE int CodeGenerator::emitJump(Jump instruction) {
    switch (instruction) {
        case Jump::JUMP: this->emitOp(Opcode::JUMP); break;
        case Jump::JUMP_IF: this->emitOp(Opcode::JUMP_IF); break;
        case Jump::OR: this->emitOp(Opcode::OR); break;
        case Jump::AND: this->emitOp(Opcode::AND); break;
        case Jump::PLACEHOLDER: this->emitOp(Opcode::END); break;
        default:
            this->m_parser.parseError("Invalid jump instruction.");
            return -1;
    }
    this->emitByte(0xff);
    return this->emitByte(0xff) - 1;
}

CRD_CODE void CodeGenerator::patchJump(int offset) {
    // -2 to adjust for the bytecode for the jump offset itself.
    int jump = this->m_fn->getCodeCount() - offset - 2;
    if (jump > CodeGenerator::s_MAX_JUMP) this->m_parser.parseError("Too much code to jump over.");
    this->m_fn->setByte(offset, (jump >> 8) & 0xff);
    this->m_fn->setByte(offset + 1, jump & 0xff);
}

CRD_CODE void CodeGenerator::replacePlaceholderJump(int i) {
    while (i < this->m_fn->getCodeCount()) {
        if (this->m_fn->getByte(i) == (u8)Opcode::END) {
            this->m_fn->setByte(i, (u8)Opcode::JUMP);
            this->patchJump(i + 1);
            i += 3;
        }
        else {
            // Skip this instruction and its arguments.
            i += 1 + this->m_fn->getByteCountForArguments(i);
        }
    }
}

CRD_CODE void CodeGenerator::updateForeignClass(int numFieldsInstruction, u8 cnt) {
    this->m_fn->setByte(numFieldsInstruction, cnt);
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
        if (existing.isNum()) return (int) existing.asNum();
    }
    // It's a new constant.
    if (this->m_fn->getConstantCount() < CodeGenerator::s_MAX_CONSTANTS) {
        this->m_fn->pushConstant(constant);
        this->m_constants->set(constant, Value((double) (this->m_fn->getConstantCount() - 1)));
    }
    else this->m_parser.parseError(std::format("A function may only contain {} unique constants.", CodeGenerator::s_MAX_CONSTANTS));
    return this->m_fn->getConstantCount() - 1;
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
        int symbol = this->m_module->defineVariable(this->m_obj, token->start, token->length, Value::Nil(), &line);
        if (symbol == -1) this->m_parser.parseError("Module variable is already defined.");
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
        if (local->length == token->length && memcmp(local->name, token->start, token->length) == 0) {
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
    int symbol = this->m_module->getVariableSymbol(name, strlen(name));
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
        if (this->m_locals[i].length == length && memcmp(name, this->m_locals[i].name, length) == 0) {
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
    for (int i = 0; i < this->m_fn->getNumUpvalues(); i++) {
        CompilerUpvalue* upvalue = &this->m_upvalues[i];
        if (upvalue->index == index && upvalue->isLocal == isLocal) return i;
    }
    // If we got here, it's a new upvalue.
    this->m_upvalues[this->m_fn->getNumUpvalues()].isLocal = isLocal;
    this->m_upvalues[this->m_fn->getNumUpvalues()].index = index;
    return this->m_fn->getNumUpvalues()++;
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

CRD_CODE void CodeGenerator::storeVariable(Scope scope, int index) {
    switch (scope) {
        case Scope::LOCAL: this->emitByteArg(Opcode::STORE_LOCAL, index); break;
        case Scope::UPVALUE: this->emitByteArg(Opcode::STORE_UPVALUE, index); break;
        case Scope::MODULE: this->emitShortArg(Opcode::STORE_MODULE_VAR, index); break;
        default: break;
    }
}

CRD_CODE void CodeGenerator::loadVariable(Scope scope, int index) {
    switch (scope) {
        case Scope::LOCAL: this->loadLocal(index); break;
        case Scope::UPVALUE: this->emitByteArg(Opcode::LOAD_UPVALUE, index); break;
        case Scope::MODULE: this->emitShortArg(Opcode::LOAD_MODULE_VAR, index); break;
        default: break;
    }
}

CRD_CODE void CodeGenerator::field(ClassInfo* enclosingClass, bool isLoad, int field) {
    // If we're directly inside a method, use a more optimal instruction.
    if (this->insideMethod(enclosingClass)) { 
        this->emitByteArg(isLoad ? Opcode::LOAD_FIELD_THIS : Opcode::STORE_FIELD_THIS, field);
    }
    else {
        this->loadThis();
        this->emitByteArg(isLoad ? Opcode::LOAD_FIELD : Opcode::STORE_FIELD, field);
    }
}

CRD_CODE void CodeGenerator::defineMethod(int symbol, bool isStatic) {
    this->emitShortArg(isStatic ? Opcode::METHOD_STATIC : Opcode::METHOD_INSTANCE, symbol);
}

CRD_CODE void CodeGenerator::createMetaclassConstructor(int arity, int symbol, bool isForeign) {
    this->emitOp(isForeign ? Opcode::FOREIGN_CONSTRUCT : Opcode::CONSTRUCT);
    this->emitShortArg((Opcode)(static_cast<u8>(Opcode::CALL_0) + arity), symbol);
    this->emitOp(Opcode::RETURN);
    this->finalizeCompilation("", 0);
}

CRD_CODE int CodeGenerator::emitClass(bool isForeign) {
    if (!isForeign) return this->emitByteArg(Opcode::CLASS, 255);
    this->emitOp(Opcode::FOREIGN_CLASS);
    return -1;
}

/************************************************************************
 * VARIABLE
 ************************************************************************
*/

CRD_CODE Variable::Variable(CodeGenerator& comp, const char* name, int length): m_comp(comp) {
    this->m_scope = Scope::LOCAL;
    this->m_index = comp.resolveLocal(name, length);
    if (this->m_index != -1) return;
    // it's not a local, so guess that it's an upvalue.
    this->m_scope = Scope::UPVALUE;
    this->m_index = comp.findUpvalue(name, length);
}

CRD_CODE void Variable::loadVariable() {
    this->m_comp.loadVariable(this->m_scope, this->m_index);
}

CRD_CODE void Variable::storeVariable() {
    this->m_comp.storeVariable(this->m_scope, this->m_index);
}

CRD_CODE Variable Variable::resolveName(CodeGenerator& comp, const char* name, int length) {
    Variable variable(comp, name, length);
    if (variable.m_index != -1) return variable;
    variable.m_scope = Scope::MODULE;
    variable.m_index = comp.getModule()->getVariableSymbol(name, length);
    return variable;
}

}  // namespace Cardinal