#pragma once

#include "common.h"

namespace Cardinal {
    
// This defines the bytecode instructions used by the VM. 
// Note that the order of instructions here affects the order of the dispatch
// table in the VM's interpreter loop. That in turn affects caching which
// affects overall performance. Take care to run benchmarks if you change the
// order here.
enum class Opcode {
    // Load the constant at index [arg].
    CONSTANT,
    // Push null onto the stack.
    NIL,
    // Push false onto the stack.
    FALSE,
    // Push true onto the stack.
    TRUE,
    // Pushes the value in the given local slot.
    LOAD_LOCAL_0,
    LOAD_LOCAL_1,
    LOAD_LOCAL_2,
    LOAD_LOCAL_3,
    LOAD_LOCAL_4,
    LOAD_LOCAL_5,
    LOAD_LOCAL_6,
    LOAD_LOCAL_7,
    LOAD_LOCAL_8,

    // Note: The compiler assumes the following _STORE instructions always
    // immediately follow their corresponding _LOAD ones.

    // Pushes the value in local slot [arg].
    LOAD_LOCAL,
    // Stores the top of stack in local slot [arg]. Does not pop it.
    STORE_LOCAL,
    // Pushes the value in upvalue [arg].
    LOAD_UPVALUE,
    // Stores the top of stack in upvalue [arg]. Does not pop it.
    STORE_UPVALUE,
    // Pushes the value of the top-level variable in slot [arg].
    LOAD_MODULE_VAR,
    // Stores the top of stack in top-level variable slot [arg]. Does not pop it.
    STORE_MODULE_VAR,
    // Pushes the value of the field in slot [arg] of the receiver of the current
    // function. This is used for regular field accesses on "this" directly in
    // methods. This instruction is faster than the more general CODE_LOAD_FIELD
    // instruction.
    LOAD_FIELD_THIS,
    // Stores the top of the stack in field slot [arg] in the receiver of the
    // current value. Does not pop the value. This instruction is faster than the
    // more general CODE_LOAD_FIELD instruction.
    STORE_FIELD_THIS,
    // Pops an instance and pushes the value of the field in slot [arg] of it.
    LOAD_FIELD,
    // Pops an instance and stores the subsequent top of stack in field slot
    // [arg] in it. Does not pop the value.
    STORE_FIELD,
    // Pop and discard the top of stack.
    POP,
    // Invoke the method with symbol [arg]. The number indicates the number of
    // arguments (not including the receiver).
    CALL_0,
    CALL_1,
    CALL_2,
    CALL_3,
    CALL_4,
    CALL_5,
    CALL_6,
    CALL_7,
    CALL_8,
    CALL_9,
    CALL_10,
    CALL_11,
    CALL_12,
    CALL_13,
    CALL_14,
    CALL_15,
    CALL_16,
    // Invoke a superclass method with symbol [arg]. The number indicates the
    // number of arguments (not including the receiver).
    SUPER_0,
    SUPER_1,
    SUPER_2,
    SUPER_3,
    SUPER_4,
    SUPER_5,
    SUPER_6,
    SUPER_7,
    SUPER_8,
    SUPER_9,
    SUPER_10,
    SUPER_11,
    SUPER_12,
    SUPER_13,
    SUPER_14,
    SUPER_15,
    SUPER_16,
    // Jump the instruction pointer [arg] forward.
    JUMP,
    // Jump the instruction pointer [arg] backward.
    LOOP,
    // Pop and if not truthy then jump the instruction pointer [arg] forward.
    JUMP_IF,
    // If the top of the stack is false, jump [arg] forward. Otherwise, pop and
    // continue.
    AND,
    // If the top of the stack is non-false, jump [arg] forward. Otherwise, pop
    // and continue.
    OR,
    // Close the upvalue for the local on the top of the stack, then pop it.
    CLOSE_UPVALUE,
    // Exit from the current function and return the value on the top of the
    // stack.
    RETURN,
    // Creates a closure for the function stored at [arg] in the constant table.
    // Following the function argument is a number of arguments, two for each
    // upvalue. The first is true if the variable being captured is a local (as
    // opposed to an upvalue), and the second is the index of the local or
    // upvalue being captured.
    // Pushes the created closure.
    CLOSURE,
    // Creates a new instance of a class.
    // Assumes the class object is in slot zero, and replaces it with the new
    // uninitialized instance of that class. This opcode is only emitted by the
    // compiler-generated constructor metaclass methods.
    CONSTRUCT,
    // Creates a new instance of a foreign class.
    // Assumes the class object is in slot zero, and replaces it with the new
    // uninitialized instance of that class. This opcode is only emitted by the
    // compiler-generated constructor metaclass methods.
    FOREIGN_CONSTRUCT,
    // Creates a class. Top of stack is the superclass. Below that is a string for
    // the name of the class. Byte [arg] is the number of fields in the class.
    CLASS,
    // Creates a foreign class. Top of stack is the superclass. Below that is a
    // string for the name of the class.
    FOREIGN_CLASS,
    // Define a method for symbol [arg]. The class receiving the method is popped
    // off the stack, then the function defining the body is popped.
    // If a foreign method is being defined, the "function" will be a string
    // identifying the foreign method. Otherwise, it will be a function or
    // closure.
    METHOD_INSTANCE,
    // Define a method for symbol [arg]. The class whose metaclass will receive
    // the method is popped off the stack, then the function defining the body is
    // popped.
    // If a foreign method is being defined, the "function" will be a string
    // identifying the foreign method. Otherwise, it will be a function or
    // closure.
    METHOD_STATIC,
    // This is executed at the end of the module's body. Pushes NULL onto the stack
    // as the "return value" of the import statement and stores the module as the
    // most recently imported one.
    END_MODULE,
    // Import a module whose name is the string stored at [arg] in the constant
    // table.
    // Pushes null onto the stack so that the fiber for the imported module can
    // replace that with a dummy value when it returns. (Fibers always return a
    // value when resuming a caller.)
    IMPORT_MODULE,
    // Import a variable from the most recently imported module. The name of the
    // variable to import is at [arg] in the constant table. Pushes the loaded
    // variable's value.
    IMPORT_VARIABLE,
    // This pseudo-instruction indicates the end of the bytecode. It should
    // always be preceded by a `CODE_RETURN`, so is never actually executed.
    END
};

enum class OpcodeType {
    SIMPLE,
    BYTE_ARG,
    MODULE_VAR,
    CALL,
    SUPER,
    JUMP,
    CLOSURE,
    CLASS,
    METHOD,
    CONSTANT
};

// Information about each opcode. 
struct OpcodeInfo {
    // The opcode.
    Opcode opcode;
    // The stack effect of the opcode.
    int stackEffect;
    // The number of bytes of arguments that follow the opcode.
    int argCount;
    // The name of the opcode.
    const char* name;
    // The type of opcode.
    OpcodeType type;
};

// Information about each opcode.
// This is used by the compiler to generate the bytecode.
// The stack effect is how many values the instruction pops off the stack
// (negative) or pushes onto the stack (positive).
// The arg count is the number of bytes of arguments that follow the opcode.
// For example, a CALL instruction is followed by a single byte argument
// that is the number of arguments to pass to the function.
// The compiler uses this to know how many bytes to read after the opcode.
// The order of the opcodes here must match the order of the opcodes in the
// enum in the header.
constexpr OpcodeInfo opcodeInfos[] = {
    {Opcode::CONSTANT, 1, 2, "CONSTANT", OpcodeType::CONSTANT},
    {Opcode::NIL, 1, 0, "NULL", OpcodeType::SIMPLE},
    {Opcode::FALSE, 1, 0, "FALSE", OpcodeType::SIMPLE},
    {Opcode::TRUE, 1, 0, "TRUE", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_0, 1, 0, "LOAD_LOCAL_0", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_1, 1, 0, "LOAD_LOCAL_1", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_2, 1, 0, "LOAD_LOCAL_2", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_3, 1, 0, "LOAD_LOCAL_3", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_4, 1, 0, "LOAD_LOCAL_4", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_5, 1, 0, "LOAD_LOCAL_5", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_6, 1, 0, "LOAD_LOCAL_6", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_7, 1, 0, "LOAD_LOCAL_7", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL_8, 1, 0, "LOAD_LOCAL_8", OpcodeType::SIMPLE},
    {Opcode::LOAD_LOCAL, 1, 1, "LOAD_LOCAL", OpcodeType::BYTE_ARG},
    {Opcode::STORE_LOCAL, 0, 1, "STORE_LOCAL", OpcodeType::BYTE_ARG},
    {Opcode::LOAD_UPVALUE, 1, 1, "LOAD_UPVALUE", OpcodeType::BYTE_ARG},
    {Opcode::STORE_UPVALUE, 0, 1, "STORE_UPVALUE", OpcodeType::BYTE_ARG},
    {Opcode::LOAD_MODULE_VAR, 1, 2, "LOAD_MODULE_VAR", OpcodeType::MODULE_VAR},
    {Opcode::STORE_MODULE_VAR, 0, 2, "STORE_MODULE_VAR", OpcodeType::MODULE_VAR},
    {Opcode::LOAD_FIELD_THIS, 1, 1, "LOAD_FIELD_THIS", OpcodeType::BYTE_ARG},
    {Opcode::STORE_FIELD_THIS, 0, 1, "STORE_FIELD_THIS", OpcodeType::BYTE_ARG},
    {Opcode::LOAD_FIELD, 0, 1, "LOAD_FIELD", OpcodeType::BYTE_ARG},
    {Opcode::STORE_FIELD, -1, 1, "STORE_FIELD", OpcodeType::BYTE_ARG},
    {Opcode::POP, -1, 0, "POP", OpcodeType::SIMPLE},
    {Opcode::CALL_0, 0, 2, "CALL_0", OpcodeType::CALL},
    {Opcode::CALL_1, -1, 2, "CALL_1", OpcodeType::CALL},
    {Opcode::CALL_2, -2, 2, "CALL_2", OpcodeType::CALL},
    {Opcode::CALL_3, -3, 2, "CALL_3", OpcodeType::CALL},
    {Opcode::CALL_4, -4, 2, "CALL_4", OpcodeType::CALL},
    {Opcode::CALL_5, -5, 2, "CALL_5", OpcodeType::CALL},
    {Opcode::CALL_6, -6, 2, "CALL_6", OpcodeType::CALL},
    {Opcode::CALL_7, -7, 2, "CALL_7", OpcodeType::CALL},
    {Opcode::CALL_8, -8, 2, "CALL_8", OpcodeType::CALL},
    {Opcode::CALL_9, -9, 2, "CALL_9", OpcodeType::CALL},
    {Opcode::CALL_10, -10, 2, "CALL_10", OpcodeType::CALL},
    {Opcode::CALL_11, -11, 2, "CALL_11", OpcodeType::CALL},
    {Opcode::CALL_12, -12, 2, "CALL_12", OpcodeType::CALL},
    {Opcode::CALL_13, -13, 2, "CALL_13", OpcodeType::CALL},
    {Opcode::CALL_14, -14, 2, "CALL_14", OpcodeType::CALL},
    {Opcode::CALL_15, -15, 2, "CALL_15", OpcodeType::CALL},
    {Opcode::CALL_16, -16, 2, "CALL_16", OpcodeType::CALL},
    {Opcode::SUPER_0, 0, 4, "SUPER_0", OpcodeType::SUPER},
    {Opcode::SUPER_1, -1, 4, "SUPER_1", OpcodeType::SUPER},
    {Opcode::SUPER_2, -2, 4, "SUPER_2", OpcodeType::SUPER},
    {Opcode::SUPER_3, -3, 4, "SUPER_3", OpcodeType::SUPER},
    {Opcode::SUPER_4, -4, 4, "SUPER_4", OpcodeType::SUPER},
    {Opcode::SUPER_5, -5, 4, "SUPER_5", OpcodeType::SUPER},
    {Opcode::SUPER_6, -6, 4, "SUPER_6", OpcodeType::SUPER},
    {Opcode::SUPER_7, -7, 4, "SUPER_7", OpcodeType::SUPER},
    {Opcode::SUPER_8, -8, 4, "SUPER_8", OpcodeType::SUPER},
    {Opcode::SUPER_9, -9, 4, "SUPER_9", OpcodeType::SUPER},
    {Opcode::SUPER_10, -10, 4, "SUPER_10", OpcodeType::SUPER},
    {Opcode::SUPER_11, -11, 4, "SUPER_11", OpcodeType::SUPER},
    {Opcode::SUPER_12, -12, 4, "SUPER_12", OpcodeType::SUPER},
    {Opcode::SUPER_13, -13, 4, "SUPER_13", OpcodeType::SUPER},
    {Opcode::SUPER_14, -14, 4, "SUPER_14", OpcodeType::SUPER},
    {Opcode::SUPER_15, -15, 4, "SUPER_15", OpcodeType::SUPER},
    {Opcode::SUPER_16, -16, 4, "SUPER_16", OpcodeType::SUPER},
    {Opcode::JUMP, 0, 2, "JUMP", OpcodeType::JUMP},
    {Opcode::LOOP, 0, 2, "LOOP", OpcodeType::JUMP},
    {Opcode::JUMP_IF, -1, 2, "JUMP_IF", OpcodeType::JUMP},
    {Opcode::AND, -1, 2, "AND", OpcodeType::JUMP},
    {Opcode::OR, -1, 2, "OR", OpcodeType::JUMP},
    {Opcode::CLOSE_UPVALUE, -1, 0, "CLOSE_UPVALUE", OpcodeType::SIMPLE},
    {Opcode::RETURN, 0, 0, "RETURN", OpcodeType::SIMPLE},
    {Opcode::CLOSURE, 1, -1, "CLOSURE", OpcodeType::CLOSURE},
    {Opcode::CONSTRUCT, 0, 0, "CONSTRUCT", OpcodeType::SIMPLE},
    {Opcode::FOREIGN_CONSTRUCT, 0, 0, "FOREIGN_CONSTRUCT", OpcodeType::SIMPLE},
    {Opcode::CLASS, -1, 1, "CLASS", OpcodeType::CLASS},
    {Opcode::FOREIGN_CLASS, -1, 0, "FOREIGN_CLASS", OpcodeType::SIMPLE},
    {Opcode::METHOD_INSTANCE, -2, 2, "METHOD_INSTANCE", OpcodeType::METHOD},
    {Opcode::METHOD_STATIC, -2, 2, "METHOD_STATIC", OpcodeType::METHOD},
    {Opcode::END_MODULE, 1, 0, "END_MODULE", OpcodeType::SIMPLE},
    {Opcode::IMPORT_MODULE, 1, 2, "IMPORT_MODULE", OpcodeType::CONSTANT},
    {Opcode::IMPORT_VARIABLE, 1, 2, "IMPORT_VARIABLE", OpcodeType::CONSTANT},
    {Opcode::END, 0, 0, "END", OpcodeType::SIMPLE}
};

} // namespace 