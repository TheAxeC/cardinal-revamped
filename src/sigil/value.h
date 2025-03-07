#pragma once

#include <vector>
#include <list>
#include <string>
#include <unordered_map>

#include <sigil.h>
#include <common.h>
#include <opcode.h>

namespace Sigil {

typedef void (*ErrorFn)(LangResult type, std::string_view module, int line, std::string_view message);

extern void defaultErrorFn(LangResult type, std::string_view module, int line, std::string_view message);

extern void emptyErrorFn(LangResult type, std::string_view module, int line, std::string_view message);

class DefaultModuleLoader: public ModuleLoader {
public:
    // Gives the host a chance to canonicalize the imported module name,
    std::string resolveModule(const char* importer, const char* name);

    // The callback Cardinal uses to load a module.
    std::string loadModule(const char* name);
};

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

enum class ValueType {
    TAG_NAN = 0,
    TAG_NIL = 1,
    TAG_FALSE = 2,
    TAG_TRUE = 3,
    TAG_UNDEFINED = 4,
    TAG_NUM = 5,
    TAG_OBJ = 6,
    TAG_MASK = 7
};

class Obj;

// A Value is a tagged 64-bit value that can hold any value in the language.
class Value {
private:
#if NAN_TAGGING
    u64 value;
#else
    ValueType type;
    union {
        double num;
        Obj* obj;
    } as;
#endif
public:
#if NAN_TAGGING
    // A mask that selects the sign bit.
    #define SIGN_BIT ((u64)1 << 63)
    // The bits that must be set to indicate a quiet NaN.
    #define QNAN ((u64)0x7ffc000000000000)

    // Singleton values.
    #define NIL_VAL ((u64)(QNAN | static_cast<u64>(ValueType::TAG_NIL)))
    #define FALSE_VAL ((u64)(QNAN | static_cast<u64>(ValueType::TAG_FALSE)))
    #define TRUE_VAL ((u64)(QNAN | static_cast<u64>(ValueType::TAG_TRUE)))
    #define UNDEFINED_VAL ((u64)(QNAN | static_cast<u64>(ValueType::TAG_UNDEFINED)))

    static const Value Nil;
    static const Value False;
    static const Value True;

    Value(Obj* obj) : value((u64)obj | QNAN | SIGN_BIT) {}
    Value(double num) : value(*(u64*)&num) {}
    Value(u64 value) : value(value) {}
    Value() : value(NIL_VAL) {}
    Value(const Value& other) : value(other.value) {}
    Value(bool boolean) : value(boolean ? TRUE_VAL : FALSE_VAL) {}

    double asNum() const { return *(double*)&value; }
    Obj* asObj() const { return reinterpret_cast<Obj*>(value & ~(SIGN_BIT | QNAN)); }
    bool asBool() const { return value == TRUE_VAL; }
    bool isObj() const { return (value & (QNAN | SIGN_BIT)) == (QNAN | SIGN_BIT); }
    bool isFalse() const { return value == FALSE_VAL; }
    bool isTrue() const { return value == TRUE_VAL; }
    bool isBool() const { return value == TRUE_VAL || value == FALSE_VAL; }
    bool isNull() const { return value == NIL_VAL; }
    bool isNum() const { return (value & QNAN) != QNAN; }
    bool isUndefined() const { return value == UNDEFINED_VAL; }
    ValueType getType() const { 
        if (isNum()) return ValueType::TAG_NUM;
        if (isObj()) return ValueType::TAG_OBJ;
        return static_cast<ValueType>(value & static_cast<u64>(ValueType::TAG_MASK)); 
    }

    #undef SIGN_BIT
    #undef QNAN
    #undef NIL_VAL
    #undef FALSE_VAL
    #undef TRUE_VAL
    #undef UNDEFINED_VAL
#else
    Value(Obj* obj) : type(TAG_OBJ), as{.obj = obj} {}
    Value(double num) : type(TAG_NUM), as{.num = num} {}
    Value() : type(TAG_UNDEFINED), as{.num = 0} {}
    Value(const Value& other) : type(other.type), as(other.as) {}
    Value(bool boolean) : type(boolean ? TAG_TRUE : TAG_FALSE), as{.num = 0} {}

    double asNum() const { return as.num; }
    Obj* asObj() const { return as.obj; }
    bool asBool() const { return type == TAG_TRUE; }
    bool isObj() const { return type == TAG_OBJ; }
    bool isFalse() const { return type == TAG_FALSE; }
    bool isTrue() const { return type == TAG_TRUE; }
    bool isBool() const { return type == TAG_TRUE || type == TAG_FALSE; }
    bool isNull() const { return type == TAG_NULL; }
    bool isNum() const { return type == TAG_NUM; }
    bool isUndefined() const { return type == TAG_UNDEFINED; }
    ValueType getType() const { return type; }
#endif
};

#if NAN_TAGGING
    // The idea of this is to ensure that the Value type is 8 bytes. This is
    // necessary for the NaN tagging to work.
    static_assert(sizeof(Value) == 8, "Value must be 8 bytes");

    
#endif

using Bytecode = std::pmr::vector<u8>;
using LineArray = std::pmr::vector<u32>;
using ValueArray = std::pmr::vector<Value>;

/**********************************************************
 * OBJ
 **********************************************************
*/

// A loaded module and the top-level variables it defines.
//
// While this is an Obj and is managed by the GC, it never appears as a
// first-class object.
class ObjModule {
private:
    // The currently defined top-level variables.
    ValueArray variables;
    // Symbol table for the names of all module variables. Indexes here directly
    // correspond to entries in [variables].
    std::pmr::unordered_map<std::string, u32> variableNames;
    // The name of the module.
    std::string name = "<unknown>"; // "<core>";
    // // All the foreign methods mapping the className to 
    // ObjMap* foreignCls;

    // The maximum number of module-level variables that may be defined at one time.
    // This limitation comes from the 16 bits used for the arguments to
    // `CODE_LOAD_MODULE_VAR` and `CODE_STORE_MODULE_VAR`.
    const static int MAX_MODULE_VARS = 65536;
public:
    std::string_view getName() { return name; }

    Value& getVariable(u32 index) { return variables[index]; }

    std::string_view getVariableName(u32 index) { 
        auto it = std::find_if(variableNames.begin(), variableNames.end(), 
            [index](const std::pair<std::string, u32>& element) { return element.second == index; });
        return it->first;
    }
};

// The type of an upvalue.
enum class UpvalueType {
    OPEN,
    CLOSED
};

// The dynamically allocated data structure for a variable that has been used
// by a closure. Whenever a function accesses a variable declared in an
// enclosing function, it will get to it through this.
//
// An upvalue can be either "closed" or "open". An open upvalue points directly
// to a [Value] that is still stored on the fiber's stack because the local
// variable is still in scope in the function where it's declared.
//
// When that local variable goes out of scope, the upvalue pointing to it will
// be closed. When that happens, the value gets copied off the stack into the
// upvalue itself. That way, it can have a longer lifetime than the stack
// variable.
class ObjUpvalue {
public:
    // The type of this upvalue.
    UpvalueType type;
    union {
        // If [type] is [UPVALUE_OPEN], then this upvalue is a reference to a
        // local variable declared in the enclosing function. This is the index
        // of that local variable in the stack of the enclosing function.
        Value* value;
        // If [type] is [UPVALUE_CLOSED], then this upvalue is closed and has a
        // value. This is that value.
        Value closed;
    } upvalue;
};

class ObjFn {
    friend class Debug;
private:
    Bytecode code;
    ValueArray constants;
    std::pmr::vector<ObjUpvalue> upvalues;

    // The module where this function was defined.
    ObjModule* module;
    // The maximum number of stack slots this function may use.
    int maxSlots;
    // The number of upvalues this function closes over.
    int numUpvalues;
    // The number of parameters this function expects. Used to ensure that .call
    // handles a mismatch between number of parameters and arguments. This will
    // only be set for fns, and not ObjFns that represent methods or scripts.
    int arity;

    // The name of the function.
    std::string name;
    // An array of line numbers. There is one element in this array for each
    // bytecode in the function's bytecode array. The value of that element is
    // the line in the source code that generated that instruction.
    LineArray sourceLines;
public:
    Bytecode& getCode() { return code; }
    LineArray& getSourceLines() { return sourceLines; }
    ValueArray& getConstants() { return constants; }

    std::string_view getName() { return name; }
    std::string_view getModuleName() { return module->getName(); }

    Value& getModuleVariable(u32 index) { return module->getVariable(index); }

    std::string_view getModuleVariableName(u32 index) { return module->getVariableName(index); }

    Value& getUpvalue(int index) { return *upvalues[index].upvalue.value; }

    void setUpvalue(int index, Value& value) { *upvalues[index].upvalue.value = value; }

    void addConstant(Value value, u32 line) {
        constants.push_back(value);
        u16 idx = constants.size() - 1;
        code.push_back(static_cast<u8>(Opcode::CONSTANT));
        code.push_back((idx >> 8) & 0xff);
        code.push_back(idx & 0xff);
        sourceLines.push_back(line);
        sourceLines.push_back(line);
        sourceLines.push_back(line);
    }

    void addReturn(u32 line) {
        code.push_back(static_cast<u8>(Opcode::RETURN));
        sourceLines.push_back(line);
    }
};

// Tracks how this fiber has been invoked, aside from the ways that can be
// detected from the state of other fields in the fiber.
enum class FiberState {
    // The fiber is being run from another fiber using a call to `try()`.
    FIBER_TRY,
    // The fiber was directly invoked by `runInterpreter()`. This means it's the
    // initial fiber used by a call to running the VM.
    FIBER_ROOT,
    // The fiber is invoked some other way. If [caller] is `NULL` then the fiber
    // was invoked using `call()`. If [numFrames] is zero, then the fiber has
    // finished running and is done. If [numFrames] is one and that frame's `ip`
    // points to the first byte of code, the fiber has not been started yet.
    FIBER_OTHER,
};

// The callframe is a stack frame for a function call. It contains the function
// being called, the IP of the next instruction to execute, and the stack
// pointer for the function's stack frame.
struct CallFrame {
    // Pointer to the current (really next-to-be-executed) instruction in the
    // function's bytecode.
    u8* ip;
    // The closure being executed.
    ObjFn* closure;
    // Pointer to the first stack slot used by this call frame. This will contain
    // the receiver, followed by the function's parameters, then local variables
    // and temporaries.
    Value* stackStart;
};

class ObjFiber {
    friend class Debug;
    friend class Interpreter;
private:
    // The stack of value slots. This is used for holding local variables and
    // temporaries while the fiber is executing. It is heap-allocated and grown
    // as needed.
    ValueArray stack;

    // The stack of call frames. This is a dynamic array that grows as needed but
    // never shrinks.
    std::pmr::vector<CallFrame> frames;

    // Pointer to the first node in the linked list of open upvalues that are
    // pointing to values still on the stack. The head of the list will be the
    // upvalue closest to the top of the stack, and then the list works downwards.
    std::pmr::list<ObjUpvalue> openUpvalues;

    // The fiber that ran this one. If this fiber is yielded, control will resume
    // to this one. May be `NULL`.
    ObjFiber* caller;

    // If the fiber failed because of a runtime error, this will contain the
    // error object. Otherwise, it will be null.
    std::string error;

    // Tracks how this fiber has been invoked, aside from the ways that can be
    // detected from the state of other fields in the fiber.
    FiberState state;
public:
    // Set the state of the fiber.
    void setState(FiberState state) { this->state = state; }

    void push(const Value& value) { stack.push_back(value); }

    Value& pop() { 
        Value& value = stack.back();
        stack.pop_back();
        return value;
    }

    Value& peek() { return stack.back(); }

    Value& peek2() { return stack[stack.size() - 2]; }


};

/**********************************************************
 * OBJ
 **********************************************************
*/

// Identifies which specific type a heap-allocated object is.
enum class ObjType {
    OBJ_CLASS,
    OBJ_FOREIGNCLASS,
    OBJ_CLOSURE,
    OBJ_FIBER,
    OBJ_FN,
    OBJ_FOREIGN,
    OBJ_INSTANCE,
    OBJ_LIST,
    OBJ_MAP,
    OBJ_MODULE,
    OBJ_RANGE,
    OBJ_STRING,
    OBJ_UPVALUE
};

// Base struct for all heap-allocated objects.
class Obj {
public:
    // bool isDark = false;
    // The object's class.
    // ObjClass* classObj;
    // The next object in the linked list of all currently allocated objects.
    // Obj* next = nullptr;

    ObjType type;
    std::variant<
        // OBJ_CLASS,
        // OBJ_FOREIGNCLASS,
        ObjFn,
        ObjFiber,
        // OBJ_FOREIGN,
        // OBJ_INSTANCE,
        std::pmr::vector<Value>,
        // std::pmr::unordered_map<Value, Value>,
        ObjModule,
        std::tuple<u32, u32, bool>,
        std::string,
        ObjUpvalue
    > value;

    // void init(CardinalInterpreter* vm, ObjType type, ObjClass* classObj);

    Obj(std::string_view string) : type(ObjType::OBJ_STRING) {
        string = std::string(string);
    }
};

static_assert(sizeof(Obj) == 192, "Obj must be 192 bytes");

} // namespace