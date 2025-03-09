#include "codegen.h"

#include "parser.h"
#include "statements.h"

#include <format>

#if DEBUG_DUMP_COMPILED_CODE
    #include "debug/debug.h"
#endif

namespace Sigil {

const int CodeGenerator::s_MAX_LOCALS = 255;

const int CodeGenerator::s_MAX_CONSTANTS = 65535;

SIGIL_CODE CodeGenerator::CodeGenerator(Environment& env, Parser& parser, bool isMethod, CodeGenerator* parent): m_env(env), m_parent(parent), m_parser(parser) {
    if (isMethod) this->m_locals.push_back(Local{"this", -1, false});
    else this->m_locals.push_back(Local{"", -1, false});

    if (parent == nullptr) this->m_scopeDepth = -1;
    else this->m_scopeDepth = 0;
}

SIGIL_CODE void CodeGenerator::setModule(ObjModule* module) {
    this->m_module = module;
}

SIGIL_CODE int CodeGenerator::emitByte(int byte) {
    this->m_code.push_back(byte);
    this->m_sourceLines.push_back(this->m_parser.getLine());
    return this->m_code.size() - 1;
}

SIGIL_CODE void CodeGenerator::emitOp(Opcode instruction) {
    this->emitByte(static_cast<u8>(instruction));
    this->m_numSlots += opcodeInfos[static_cast<u8>(instruction)].stackEffect;
    // if (this->m_numSlots > this->fn->maxSlots) this->fn->maxSlots = this->numSlots; // TODO
}

SIGIL_CODE void CodeGenerator::emitShort(int arg) {
    this->emitByte((arg >> 8) & 0xff);
    this->emitByte(arg & 0xff);
}

SIGIL_CODE int CodeGenerator::emitByteArg(Opcode instruction, int arg) {
    this->emitOp(instruction);
    return this->emitByte(arg);
}

SIGIL_CODE void CodeGenerator::emitShortArg(Opcode instruction, int arg) {
    this->emitOp(instruction);
    this->emitShort(arg);
}

SIGIL_CODE int CodeGenerator::emitJump(Opcode instruction) {
    this->emitOp(instruction);
    this->emitByte(0xff);
    return this->emitByte(0xff) - 1;
}

SIGIL_CODE void CodeGenerator::patchJump(int offset) {
    // -2 to adjust for the bytecode for the jump offset itself.
    int jump = this->m_code.size() - offset - 2;
    if (jump > CodeGenerator::s_MAX_JUMP) this->m_parser.parseError("Too much code to jump over.");

    this->m_code[offset] = (jump >> 8) & 0xff;
    this->m_code[offset + 1] = jump & 0xff;
}

SIGIL_CODE void CodeGenerator::callMethod(int numArgs, std::string_view name) {
    u32 symbol = this->m_env.ensureMethodName(name);
    this->emitShortArg((Opcode)(static_cast<u8>(Opcode::CALL_0) + numArgs), symbol);
}

SIGIL_CODE void CodeGenerator::emitConstant(Value value) {
    int constant = this->addConstant(value);
    this->emitShortArg(Opcode::CONSTANT, constant);
}

SIGIL_CODE int CodeGenerator::addConstant(const Value& constant) {
    if (this->m_parser.hasError()) return -1;
    // See if we already have a constant for the value. If so, reuse it.
    auto it = std::find(this->m_constants.begin(), this->m_constants.end(), constant);
    if (it != this->m_constants.end()) return std::distance(this->m_constants.begin(), it);
    // It's a new constant.
    if (this->m_constants.size() < CodeGenerator::s_MAX_CONSTANTS) this->m_constants.push_back(constant);
    else this->m_parser.parseError(std::format("A function may only contain {} unique constants.", CodeGenerator::s_MAX_CONSTANTS));
    return this->m_constants.size() - 1;
}

SIGIL_CODE void CodeGenerator::loadLocal(int slot) {
    if (slot <= 8) this->emitOp((Opcode)(static_cast<u8>(Opcode::LOAD_LOCAL_0) + slot));
    else this->emitByteArg(Opcode::LOAD_LOCAL, slot);
}

SIGIL_CODE void CodeGenerator::popSlots(int popped) {
    this->m_numSlots -= popped;
}

SIGIL_CODE void CodeGenerator::bindName(const std::string_view name) {
    this->m_name = name;
}

SIGIL_CODE ObjFn* CodeGenerator::finalizeCompilation(std::string_view debugName) {
    // If we hit an error, don't finish the function since it's borked anyway.
    if (this->m_parser.hasError()) {
        return nullptr;
    }
    // Mark the end of the bytecode. Since it may contain multiple early returns,
    // we can't rely on Opcode::RETURN to tell us we're at the end.
    this->emitOp(Opcode::END);
    this->bindName(debugName);
    // In the function that contains this one, load the resulting function object.
    ObjFn* result = new ObjFn(this->m_module, this->m_name, this->m_arity, this->m_numSlots, this->m_code, this->m_sourceLines, this->m_constants);
    if (this->m_parent != nullptr) {
        int constant = this->m_parent->addConstant(Value(result));
        // Wrap the function in a closure. We do this even if it has no upvalues so
        // that the VM can uniformly assume all called objects are closures. This
        // makes creating a function a little slower, but makes invoking them
        // faster. Given that functions are invoked more often than they are
        // created, this is a win.
        this->m_parent->emitShortArg(Opcode::CLOSURE, constant);
        // Emit arguments for each upvalue to know whether to capture a local or
        // an upvalue. 
        for (int i = 0; i < result->getUpvalueCount(); i++) {
            this->m_parent->emitByte(this->m_upvalues[i].isLocal ? 1 : 0);
            this->m_parent->emitByte(this->m_upvalues[i].index);
        }
    }
#if DEBUG_DUMP_COMPILED_CODE
    Debug::dumpCode(this->m_env, *result);
#endif
    return result;
}

SIGIL_CODE int CodeGenerator::addUpvalue(bool isLocal, int index) {
    // Look for an existing one.
    for (int i = 0; i < this->m_upvalues.size(); i++) {
        CompilerUpvalue* upvalue = &this->m_upvalues[i];
        if (upvalue->index == index && upvalue->isLocal == isLocal) return i;
    }
    // If we got here, it's a new upvalue.
    this->m_upvalues.emplace_back(isLocal, index);
    return this->m_upvalues.size();
}

SIGIL_CODE int CodeGenerator::addLocal(std::string_view str) {
    this->m_locals.emplace_back(str, this->m_scopeDepth, false);
    return this->m_locals.size();
}

SIGIL_CODE int CodeGenerator::declareVariable(Token* token) {
    if (token == nullptr) token = &this->m_parser.previousToken();
    // Top-level module scope.
    if (this->m_scopeDepth == -1) {
        int line = -1;
        int symbol = this->defineVariable(token->str, Value(), &line);
        if (symbol == -1) this->m_parser.parseError("Module variable is already defined.");
        else if (symbol == -2) this->m_parser.parseError("Too many module variables defined.");
        else if (symbol == -3) this->m_parser.parseError(std::format("Variable '{}' referenced before this definition (first use at line {}).", token->str, line));
        return symbol;
    }
    // See if there is already a variable with this name declared in the current
    // scope. (Outer scopes are OK: those get shadowed.)
    // for (int i = this->numLocals - 1; i >= 0; i--) {
    for(Local& local : this->m_locals) {
        // Once we escape this scope and hit an outer one, we can stop.
        if (local.depth < this->m_scopeDepth) break;
        if (token->str == local.str) {
            this->m_parser.parseError("Variable is already declared in this scope.");
            return std::find(this->m_locals.begin(), this->m_locals.end(), local) - this->m_locals.begin();
        }
    }
    if (this->m_locals.size() == CodeGenerator::s_MAX_LOCALS) {
        this->m_parser.parseError(std::format("Cannot declare more than {} variables in one scope.", CodeGenerator::s_MAX_LOCALS));
        return -1;
    }
    return this->addLocal(token->str);
}

SIGIL_CODE int CodeGenerator::declareNamedVariable() {
    this->m_parser.consume(TokenType::NAME, "Expect variable name.");
    return declareVariable(nullptr);
}

SIGIL_CODE void CodeGenerator::defineVariable(int symbol) {
    // Store the variable. If it's a local, the result of the initializer is
    // in the correct slot on the stack already so we're done.
    if (this->m_scopeDepth >= 0) return;
    // It's a module-level variable, so store the value in the module slot and
    // then discard the temporary for the initializer.
    this->emitShortArg(Opcode::STORE_MODULE_VAR, symbol);
    this->emitOp(Opcode::POP);
}

SIGIL_CODE void CodeGenerator::pushScope() {
    this->m_scopeDepth++;
}

SIGIL_CODE void CodeGenerator::loadCoreVariable(std::string_view name) {
    int symbol = this->getVariable(name);
    ASSERT(symbol != -1, "Should have already defined core name.");
    this->emitShortArg(Opcode::LOAD_MODULE_VAR, symbol);
}

SIGIL_CODE void CodeGenerator::loadThis() {
    Variable var(*this, "this");
    var.loadVariable();
}

SIGIL_CODE int CodeGenerator::resolveLocal(std::string_view name) {
    // Look it up in the local scopes. Look in reverse order so that the most
    // nested variable is found first and shadows outer ones.
    auto it = std::find(this->m_locals.rbegin(), this->m_locals.rend(), name);
    if (it != this->m_locals.rend()) {
        return std::distance(it, this->m_locals.rend()) - 1;
    }
    return -1;
}

SIGIL_CODE int CodeGenerator::findUpvalue(std::string_view name) {
    // If we are at the top level, we didn't find it.
    if (this->m_parent == nullptr) return -1;
    // If we hit the method boundary (and the name isn't a static field), then
    // stop looking for it. We'll instead treat it as a self send.
    if (name[0] != '_' && this->m_parent->m_enclosingClass != nullptr) return -1;
    // See if it's a local variable in the immediately enclosing function.
    int local = this->m_parent->resolveLocal(name);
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
    int upvalue = this->m_parent->findUpvalue(name);
    if (upvalue != -1) return this->addUpvalue(false, upvalue);
    // If we got here, we walked all the way up the parent chain and couldn't
    // find it.
    return -1;
}

SIGIL_CODE void CodeGenerator::popScope() {
    int popped = this->discardLocals(this->m_scopeDepth);
    for (int i = 0; i < popped; i++) this->m_locals.pop_back();
    this->popSlots(popped);
    this->m_scopeDepth--;
}

SIGIL_CODE int CodeGenerator::discardLocals(int depth) {
    ASSERT(this->m_scopeDepth > -1, "Cannot exit top-level scope.");
    int local = this->m_locals.size() - 1;
    while (local >= 0 && this->m_locals[local].depth >= depth) {
        // If the local was closed over, make sure the upvalue gets closed when it
        // goes out of scope on the stack. We use emitByte() and not emitOp() here
        // because we don't want to track that stack effect of these pops since the
        // variables are still in scope after the break.
        if (this->m_locals[local].isUpvalue) this->emitByte(static_cast<u8>(Opcode::CLOSE_UPVALUE));
        else this->emitByte(static_cast<u8>(Opcode::POP));
        local--;
    }
    return this->m_locals.size() - local - 1;
}

SIGIL_CODE CodeGenerator* CodeGenerator::getEnclosingClassCompiler() {
    CodeGenerator* comp = this;
    while (comp != nullptr) {
        if (comp->m_enclosingClass != nullptr) return comp;
        comp = comp->m_parent;
    }
    return nullptr;
}

SIGIL_CODE void CodeGenerator::callEnclosingMethod(Opcode instruction) {
    this->m_enclosingClass->signature->methodCall(instruction);
}

SIGIL_CODE Variable::Variable(CodeGenerator& comp, std::string_view name) : m_comp(comp) {
    this->m_scope = Scope::LOCAL;
    this->m_index = comp.resolveLocal(name);
    if (this->m_index != -1) return;
    // It's not a local, so guess that it's an upvalue.
    this->m_scope = Scope::UPVALUE;
    this->m_index = comp.findUpvalue(name);
}

SIGIL_CODE void Variable::loadVariable() {
    switch (this->m_scope) {
    case Scope::LOCAL:
        this->m_comp.loadLocal(this->m_index);
        break;
    case Scope::UPVALUE:
        this->m_comp.emitByteArg(Opcode::LOAD_UPVALUE, this->m_index);
        break;
    case Scope::MODULE:
        this->m_comp.emitShortArg(Opcode::LOAD_MODULE_VAR, this->m_index);
        break;
    default:
        break;
    }
}

SIGIL_CODE void Variable::bareName() {
    // Emit the store instruction.
    switch (this->m_scope) {
        case Scope::LOCAL: this->m_comp.emitByteArg(Opcode::STORE_LOCAL, this->m_index); break;
        case Scope::UPVALUE: this->m_comp.emitByteArg(Opcode::STORE_UPVALUE, this->m_index); break;
        case Scope::MODULE: this->m_comp.emitShortArg(Opcode::STORE_MODULE_VAR, this->m_index); break;
        default: break;
    }
}

SIGIL_CODE Variable Variable::resolveName(CodeGenerator& comp, std::string_view name) {
    Variable variable(comp, name);
    if (variable.m_index != -1) return variable;
    variable.m_scope = Scope::MODULE;
    variable.m_index = comp.getVariable(name);
    return variable;
}

}  // namespace