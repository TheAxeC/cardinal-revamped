#include "codegen.h"

#include "parser.h"

namespace Cardinal {
// The stack effect of each opcode. The index in the array is the opcode, and
// the value is the stack effect of that instruction.
static const int stackEffects[] = {
    #define OPCODE(_, effect, __) effect,
    #include "vm/opcodes.h"
    #undef OPCODE
};

CRD_CODE CodeGenerator::CodeGenerator() {}

CRD_CODE void CodeGenerator::init(Parser* parser, CardinalInterpreter* obj) {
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
CRD_CODE void CodeGenerator::emitOp(Code instruction) {
    this->emitByte(instruction);
    // Keep track of the stack's high water mark.
    this->numSlots += stackEffects[instruction];
    if (this->numSlots > this->fn->maxSlots) this->fn->maxSlots = this->numSlots;
}

// Emits one 16-bit argument, which will be written big endian.
CRD_CODE void CodeGenerator::emitShort(int arg) {
    this->emitByte((arg >> 8) & 0xff);
    this->emitByte(arg & 0xff);
}

// Emits one bytecode instruction followed by a 8-bit argument. Returns the
// index of the argument in the bytecode.
CRD_CODE int CodeGenerator::emitByteArg(Code instruction, int arg) {
    this->emitOp(instruction);
    return this->emitByte(arg);
}

// Emits one bytecode instruction followed by a 16-bit argument, which will be
// written big endian.
CRD_CODE void CodeGenerator::emitShortArg(Code instruction, int arg) {
    this->emitOp(instruction);
    this->emitShort(arg);
}

// Emits [instruction] followed by a placeholder for a jump offset. The
// placeholder can be patched by calling [jumpPatch]. Returns the index of the
// placeholder.
CRD_CODE int CodeGenerator::emitJump(Code instruction) {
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
    this->emitShortArg((Code)(CODE_CALL_0 + numArgs), symbol);
}

// Creates a new constant for the current value and emits the bytecode to load
// it from the constant table.
CRD_CODE void CodeGenerator::emitConstant(Value value) {
    int constant = this->addConstant(value);
    // Compile the code to load the constant.
    this->emitShortArg(CODE_CONSTANT, constant);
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
    else this->parser->parseError("A function may only contain %d unique constants.",
              CodeGenerator::MAX_CONSTANTS);

    return this->fn->constants.count - 1;
}

CRD_CODE void CodeGenerator::loadLocal(int slot) {
    if (slot <= 8) this->emitOp((Code)(CODE_LOAD_LOCAL_0 + slot));
    else this->emitByteArg(CODE_LOAD_LOCAL, slot);
}

CRD_CODE void CodeGenerator::popSlots(int popped) {
    this->numSlots -= popped;
}
}  // namespace Cardinal