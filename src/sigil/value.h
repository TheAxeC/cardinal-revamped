#pragma once

#include <vector>

#include <common.h>
#include <opcode.h>

#include <iostream>

namespace Sigil {

// This defines the built-in types and their core representations in memory.
// Since the language is dynamically typed, any variable can hold a value of any type,
// and the type can change at runtime. Implementing this efficiently is
// critical for performance.
//
// The main type exposed by this is [Value]. A C variable of that type is a
// storage location that can hold any value. The stack, module variables,
// and instance fields are all implemented in C as variables of type Value.
//
// The built-in types for booleans, numbers, and null are unboxed: their value
// is stored directly in the Value, and copying a Value copies the value. Other
// types--classes, instances of classes, functions, lists, and strings--are all
// reference types. They are stored on the heap and the Value just stores a
// pointer to it. Copying the Value copies a reference to the same object. The
// implementation calls these "Obj", or objects, though to a user, all
// values are objects.
//
// There is also a special singleton value "undefined". It is used internally
// but never appears as a real value to a user. It has two uses:
//
// - It is used to identify module variables that have been implicitly declared
//   by use in a forward reference but not yet explicitly declared. These only
//   exist during compilation and do not appear at runtime.
//
// - It is used to represent unused map entries in an ObjMap.
//
// There are two supported Value representations. The main one uses a technique
// called "NaN tagging" (explained in detail below) to store a number, any of
// the value types, or a pointer, all inside one double-precision floating
// point number. A larger, slower, Value type that uses a struct to store these
// is also supported, and is useful for debugging the VM.
//
// The representation is controlled by the `NAN_TAGGING` define. If that's
// defined, Nan tagging is used.

struct Obj;

// An IEEE 754 double-precision float is a 64-bit value with bits laid out like:
//
// 1 Sign bit
// | 11 Exponent bits
// | |          52 Mantissa (i.e. fraction) bits
// | |          |
// S[Exponent-][Mantissa------------------------------------------]
//
// The details of how these are used to represent numbers aren't really
// relevant here as long we don't interfere with them. The important bit is NaN.
//
// An IEEE double can represent a few magical values like NaN ("not a number"),
// Infinity, and -Infinity. A NaN is any value where all exponent bits are set:
//
//  v--NaN bits
// -11111111111----------------------------------------------------
//
// Here, "-" means "doesn't matter". Any bit sequence that matches the above is
// a NaN. With all of those "-", it obvious there are a *lot* of different
// bit patterns that all mean the same thing. NaN tagging takes advantage of
// this. We'll use those available bit patterns to represent things other than
// numbers without giving up any valid numeric values.
//
// NaN values come in two flavors: "signalling" and "quiet". The former are
// intended to halt execution, while the latter just flow through arithmetic
// operations silently. We want the latter. Quiet NaNs are indicated by setting
// the highest mantissa bit:
//
//             v--Highest mantissa bit
// -[NaN      ]1---------------------------------------------------
//
// If all of the NaN bits are set, it's not a number. Otherwise, it is.
// That leaves all of the remaining bits as available for us to play with. We
// stuff a few different kinds of things here: special singleton values like
// "true", "false", and "null", and pointers to objects allocated on the heap.
// We'll use the sign bit to distinguish singleton values from pointers. If
// it's set, it's a pointer.
//
// v--Pointer or singleton?
// S[NaN      ]1---------------------------------------------------
//
// For singleton values, we just enumerate the different values. We'll use the
// low bits of the mantissa for that, and only need a few:
//
//                                                 3 Type bits--v
// 0[NaN      ]1------------------------------------------------[T]
//
// For pointers, we are left with 51 bits of mantissa to store an address.
// That's more than enough room for a 32-bit address. Even 64-bit machines
// only actually use 48 bits for addresses, so we've got plenty. We just stuff
// the address right into the mantissa.
//
// Ta-da, double precision numbers, pointers, and a bunch of singleton values,
// all stuffed into a single 64-bit sequence. Even better, we don't have to
// do any masking or work to extract number values: they are unmodified. This
// means math on numbers is fast.
#if NAN_TAGGING

typedef u64 Value;

// A mask that selects the sign bit.
#define SIGN_BIT ((u64)1 << 63)

// The bits that must be set to indicate a quiet NaN.
#define QNAN ((u64)0x7ffc000000000000)

// If the NaN bits are set, it's not a number.
#define IS_NUM(value) (((value) & QNAN) != QNAN)

// An object pointer is a NaN with a set sign bit.
#define IS_OBJ(value) (((value) & (QNAN | SIGN_BIT)) == (QNAN | SIGN_BIT))

#define IS_FALSE(value) ((value) == FALSE_VAL)
#define IS_NULL(value) ((value) == NULL_VAL)
#define IS_UNDEFINED(value) ((value) == UNDEFINED_VAL)

// Masks out the tag bits used to identify the singleton value.
#define MASK_TAG (7)

// Tag values for the different singleton values.
#define TAG_NAN (0)
#define TAG_NULL (1)
#define TAG_FALSE (2)
#define TAG_TRUE (3)
#define TAG_UNDEFINED (4)
#define TAG_UNUSED2 (5)
#define TAG_UNUSED3 (6)
#define TAG_UNUSED4 (7)

// Value -> 0 or 1.
#define AS_BOOL(value) ((value) == TRUE_VAL)

// Value -> Obj*.
#define AS_OBJ(value) ((Obj*)(uptr)((value) & ~(SIGN_BIT | QNAN)))

// Singleton values.
#define NULL_VAL ((Value)(u64)(QNAN | TAG_NULL))
#define FALSE_VAL ((Value)(u64)(QNAN | TAG_FALSE))
#define TRUE_VAL ((Value)(u64)(QNAN | TAG_TRUE))
#define UNDEFINED_VAL ((Value)(u64)(QNAN | TAG_UNDEFINED))

// Gets the singleton type tag for a Value (which must be a singleton).
#define GET_TAG(value) ((int)((value) & MASK_TAG))

#else

enum ValueType {
    VAL_FALSE,
    VAL_NULL,
    VAL_NUM,
    VAL_TRUE,
    VAL_UNDEFINED,
    VAL_OBJ
};

struct Value {
    ValueType type;
    union {
        double num;
        Obj* obj;
    } as;
};

// Value -> 0 or 1.
#define AS_BOOL(value) ((value).type == VAL_TRUE)

// Value -> Obj*.
#define AS_OBJ(v) ((v).as.obj)

// Determines if [value] is a garbage-collected object or not.
#define IS_OBJ(value) ((value).type == VAL_OBJ)

#define IS_FALSE(value) ((value).type == VAL_FALSE)
#define IS_NULL(value) ((value).type == VAL_NULL)
#define IS_NUM(value) ((value).type == VAL_NUM)
#define IS_UNDEFINED(value) ((value).type == VAL_UNDEFINED)

// Singleton values.
#define FALSE_VAL ((Value){VAL_FALSE, {0}})
#define NULL_VAL ((Value){VAL_NULL, {0}})
#define TRUE_VAL ((Value){VAL_TRUE, {0}})
#define UNDEFINED_VAL ((Value){VAL_UNDEFINED, {0}})

#endif


using Bytecode = std::pmr::vector<u8>;
using LineArray = std::pmr::vector<u32>;
using ValueArray = std::pmr::vector<Value>;



class ObjFn {
private:
    // Obj obj;
    Bytecode code;
    ValueArray constants;

    // // The module where this function was defined.
    // ObjModule* module;
    // // The maximum number of stack slots this function may use.
    // int maxSlots;
    // // The number of upvalues this function closes over.
    // int numUpvalues;
    // // The number of parameters this function expects. Used to ensure that .call
    // // handles a mismatch between number of parameters and arguments. This will
    // // only be set for fns, and not ObjFns that represent methods or scripts.
    // int arity;

    // Stores debugging information for a function used for things like stack
    // traces.
    class FnDebug {
        friend class ObjFn;
        private:
            // The name of the function. Heap allocated and owned by the FnDebug.
            std::string name;
            // An array of line numbers. There is one element in this array for each
            // bytecode in the function's bytecode array. The value of that element is
            // the line in the source code that generated that instruction.
            LineArray sourceLines;
    };
    // Debug information for this function.
    FnDebug debug;

public:
    Bytecode& getCode() { return code; }
    LineArray& getSourceLines() { return debug.sourceLines; }
    ValueArray& getConstants() { return constants; }

    // // Creates a new empty function. Before being used, it must have code,
    // // constants, etc. added to it.
    // static ObjFn* create(CardinalInterpreter* vm, ObjModule* module, int maxSlots);
    // void bindName(CardinalInterpreter* vm, const char* name, int length);
    void addConstant(Value value, u32 line) {
        constants.push_back(value);
        u16 idx = constants.size() - 1;
        code.push_back(static_cast<u8>(Opcode::CONSTANT));
        code.push_back((idx >> 8) & 0xff);
        code.push_back(idx & 0xff);
        debug.sourceLines.push_back(line);
        debug.sourceLines.push_back(line);
        debug.sourceLines.push_back(line);
    }

    void addReturn(u32 line) {
        code.push_back(static_cast<u8>(Opcode::RETURN));
        debug.sourceLines.push_back(line);
    }
};

} // namespace