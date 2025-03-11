#include "codegen.h"

#include "parser.h"
#include "statements.h"

#include "compiler.h"
#include <format>

namespace Cardinal {

CRD_CODE const int CodeGenerator::MAX_CONSTANTS = (1 << 16);;

CRD_CODE CodeGenerator::CodeGenerator() {}

CRD_CODE void CodeGenerator::init(Parser* parser, Interpreter* obj) {
    this->parser = parser;
    this->obj = obj;
}

CRD_CODE void CodeGenerator::setFunction(ObjFn* fn) {
    this->fn = fn;
}

// Emits one single-byte argument. Returns its index.
CRD_CODE int CodeGenerator::emitByte(int byte) {
    this->fn->code.write(this->obj, (u8)byte);
    this->fn->debug->sourceLines.write(this->obj, this->parser->getLine());
    return this->fn->code.count - 1;
}

// Emits one bytecode instruction.
CRD_CODE void CodeGenerator::emitOp(Opcode instruction) {
    this->emitByte((u8)instruction);
    // Keep track of the stack's high water mark.
    this->numSlots += opcodeInfos[(u8)instruction].stackEffect;
    if (this->numSlots > this->fn->maxSlots) this->fn->maxSlots = this->numSlots;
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
    int jump = this->fn->code.count - offset - 2;
    if (jump > CodeGenerator::MAX_JUMP) this->parser->parseError("Too much code to jump over.");

    this->fn->code.data[offset] = (jump >> 8) & 0xff;
    this->fn->code.data[offset + 1] = jump & 0xff;
}

CRD_CODE void CodeGenerator::callMethod(int numArgs, const char* name, int length) {
    int symbol = this->obj->methodNames.ensure(this->obj, name, length);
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
    if (this->parser->hasError()) return -1;
    // See if we already have a constant for the value. If so, reuse it.
    if (this->constants != nullptr) {
        Value existing = this->constants->get(constant);
        if (IS_NUM(existing)) return (int)AS_NUM(existing);
    }
    // It's a new constant.
    if (this->fn->constants.count < CodeGenerator::MAX_CONSTANTS) {
        if (IS_OBJ(constant)) this->obj->pushRoot(AS_OBJ(constant));
        this->fn->constants.write(this->obj, constant);
        if (IS_OBJ(constant)) this->obj->popRoot();

        if (this->constants == NULL) {
            this->constants = ObjMap::create(this->obj);
        }
        this->constants->set(this->obj, constant, NUM_VAL(this->fn->constants.count - 1));
    }
    else this->parser->parseError(std::format("A function may only contain {} unique constants.", CodeGenerator::MAX_CONSTANTS));

    return this->fn->constants.count - 1;
}

CRD_CODE void CodeGenerator::loadLocal(int slot) {
    if (slot <= 8) this->emitOp((Opcode)((u8)Opcode::LOAD_LOCAL_0 + slot));
    else this->emitByteArg(Opcode::LOAD_LOCAL, slot);
}

CRD_CODE void CodeGenerator::popSlots(int popped) {
    this->numSlots -= popped;
}


CRD_CODE Variable::Variable(Compiler* comp, const char* name, int length) {
    this->comp = comp;
    this->scope = Scope::LOCAL;
    this->index = comp->resolveLocal(name, length);
    if (this->index != -1) return;
    // Tt's not a local, so guess that it's an upvalue.
    this->scope = Scope::UPVALUE;
    this->index = comp->findUpvalue(name, length);
}

CRD_CODE void Variable::loadVariable() {
    switch (this->scope) {
    case Scope::LOCAL:
        this->comp->emit.loadLocal(this->index);
        break;
    case Scope::UPVALUE:
        this->comp->emit.emitByteArg(Opcode::LOAD_UPVALUE, this->index);
        break;
    case Scope::MODULE:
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
            case Scope::LOCAL:
                this->comp->emit.emitByteArg(Opcode::STORE_LOCAL, this->index);
                break;
            case Scope::UPVALUE:
                this->comp->emit.emitByteArg(Opcode::STORE_UPVALUE, this->index);
                break;
            case Scope::MODULE:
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
    variable.scope = Scope::MODULE;
    variable.index = comp->module->variableNames.find(name, length);
    return variable;
}

}  // namespace Cardinal