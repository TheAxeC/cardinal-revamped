#pragma once

#include <cstring>

#include "common.h"
#include "cardinal.h"
#include "runtime/default.h"

#include <unordered_map>
#include <vector>

namespace Cardinal {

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

struct Obj;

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

// A Value is a tagged 64-bit value that can hold any value in the language.
class Value {
private:
#if NAN_TAGGING
    u64 m_value;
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

    // static const Value Nil;
    // static const Value False;
    // static const Value True;

    // Value(Obj* obj) : m_value((u64)obj | QNAN | SIGN_BIT) {}
    // Value(double num) : m_value(*(u64*)&num) {}
    Value(u64 value) : m_value(value) {}
    Value() : m_value(NIL_VAL) {}
    // Value(const Value& other) : m_value(other.m_value) {}
    Value(bool boolean) : m_value(boolean ? TRUE_VAL : FALSE_VAL) {}

    static Value Nil() { return Value(); }
    static Value False() { return Value(false); }
    static Value True() { return Value(true); }
    static Value Undefined() { return Value(UNDEFINED_VAL); }

    // double asNum() const { return *(double*)&m_value; }
    inline Obj* asObj() const { return reinterpret_cast<Obj*>(m_value & ~(SIGN_BIT | QNAN)); }
    inline bool asBool() const { return m_value == TRUE_VAL; }
    inline bool isObj() const { return (m_value & (QNAN | SIGN_BIT)) == (QNAN | SIGN_BIT); }
    inline bool isFalse() const { return m_value == FALSE_VAL; }
    // bool isTrue() const { return m_value == TRUE_VAL; }
    // bool isBool() const { return m_value == TRUE_VAL || m_value == FALSE_VAL; }
    inline bool isNil() const { return m_value == NIL_VAL; }
    inline bool isNum() const { return (m_value & QNAN) != QNAN; }
    inline bool isUndefined() const { return m_value == UNDEFINED_VAL; }
    inline ValueType getType() const { 
        if (isNum()) return ValueType::TAG_NUM;
        if (isObj()) return ValueType::TAG_OBJ;
        return static_cast<ValueType>(m_value & static_cast<u64>(ValueType::TAG_MASK)); 
    }

    inline u64 asBits() const { return m_value; }

    #undef SIGN_BIT
    #undef QNAN
    #undef NIL_VAL
    #undef FALSE_VAL
    #undef TRUE_VAL
    #undef UNDEFINED_VAL
#else
    Value(Obj* obj) : type(ValueType::TAG_OBJ), as{.obj = obj} {}
    Value(double num) : type(ValueType::TAG_NUM), as{.num = num} {}
    Value() : type(ValueType::TAG_NIL), as{.num = 0} {}
    Value(const Value& other) : type(other.type), as(other.as) {}
    Value(bool boolean) : type(boolean ? ValueType::TAG_TRUE : ValueType::TAG_FALSE), as{.num = 0} {}

    double asNum() const { return as.num; }
    Obj* asObj() const { return as.obj; }
    bool asBool() const { return type == ValueType::TAG_TRUE; }
    bool isObj() const { return type == ValueType::TAG_OBJ; }
    bool isFalse() const { return type == ValueType::TAG_FALSE; }
    bool isTrue() const { return type == ValueType::TAG_TRUE; }
    bool isBool() const { return type == ValueType::TAG_TRUE || type == ValueType::TAG_FALSE; }
    bool isNull() const { return type == ValueType::TAG_NIL; }
    bool isNum() const { return type == ValueType::TAG_NUM; }
    bool isUndefined() const { return type == ValueType::TAG_UNDEFINED; }
    ValueType getType() const { return type; }
#endif
    inline bool isFalsy() { return this->isFalse() || this->isNil(); }
    bool operator==(const Value&) const = default;
};

#if NAN_TAGGING
    // The idea of this is to ensure that the Value type is 8 bytes. This is
    // necessary for the NaN tagging to work.
    static_assert(sizeof(Value) == 8, "Value must be 8 bytes");
#endif

#if NAN_TAGGING

// A mask that selects the sign bit.
#define SIGN_BIT ((u64)1 << 63)

// The bits that must be set to indicate a quiet NaN.
#define QNAN ((u64)0x7ffc000000000000)

// If the NaN bits are set, it's not a number.
#define IS_NUM(value) (value.isNum())

// An object pointer is a NaN with a set sign bit.
#define IS_OBJ(value) (value.isObj())

#define IS_FALSE(value) (value.isFalse())
#define IS_NULL(value) (value.isNil())
#define IS_UNDEFINED(value) (value.isUndefined())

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
#define AS_BOOL(value) (value.asBool())

// Value -> Obj*.
#define AS_OBJ(value) (value.asObj())

// Singleton values.
#define NULL_VAL (Value::Nil())
#define FALSE_VAL (Value::False())
#define TRUE_VAL (Value::True())
#define UNDEFINED_VAL (Value::Undefined())

// Gets the singleton type tag for a Value (which must be a singleton).
#define GET_TAG(value) (static_cast<u64>(value.getType()))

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

    bool operator==(const Value& other) const;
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

/**********************************************************
 * OBJ
 **********************************************************
*/

// Identifies which specific type a heap-allocated object is.
enum class ObjType {
    OBJ_CLASS,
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
    OBJ_UPVALUE,

    VAL_BOOL,
    VAL_NULL,
    VAL_NUM,
    VAL_OBJ
};

class ObjClass;

// Base struct for all heap-allocated objects.
struct Obj {
    ObjType type;
    bool isDark;
    // The object's class.
    ObjClass* classObj;
    // The next object in the linked list of all currently allocated objects.
    Obj* next;

    void init(Environment& env, ObjType type, ObjClass* classObj);
};

// A union to let us reinterpret a double as raw bits and back.
typedef union {
    u64 bits64;
    u32 bits32[2];
    double num;
} DoubleBits;

class ValueUtils {
public:
    static inline double doubleFromBits(u64 bits) {
        DoubleBits data;
        data.bits64 = bits;
        return data.num;
    }

    static inline u64 doubleToBits(double num) {
        DoubleBits data;
        data.num = num;
        return data.bits64;
    }

    static inline bool isFalsyValue(Value value) {
        return IS_FALSE(value) || IS_NULL(value);
    }

    // Interprets [value] as a [double].
    static inline double valueToNum(Value value) {
    #if NAN_TAGGING
        return ValueUtils::doubleFromBits(value.asBits());
    #else
        return value.as.num;
    #endif
    }

    // Converts [num] to a [Value].
    static inline Value numToValue(double num) {
    #if NAN_TAGGING
        return ValueUtils::doubleToBits(num);
    #else
        Value value;
        value.type = VAL_NUM;
        value.as.num = num;
        return value;
    #endif
    }

    // Returns true if [a] and [b] are strictly the same value. This is identity
    // for object values, and value equality for unboxed values.
    static inline bool valuesSame(Value a, Value b) {
    #if NAN_TAGGING
        // Value types have unique bit representations and we compare object types
        // by identity (i.e. pointer), so all we need to do is compare the bits.
        return a == b;
    #else
        if (a.type != b.type) return false;
        if (a.type == VAL_NUM) return a.as.num == b.as.num;
        return a.as.obj == b.as.obj;
    #endif
    }

    // Returns true if [a] and [b] are equivalent. Immutable values (null, bools,
    // numbers, ranges, and strings) are equal if they have the same data. All
    // other values are equal if they are identical objects.
    static bool valuesEqual(Value a, Value b);

    // Returns true if [value] is a bool. Do not call this directly, instead use
    // [IS_BOOL].
    static inline bool isBool(Value value) {
    #if NAN_TAGGING
        return value == TRUE_VAL || value == FALSE_VAL;
    #else
        return value.type == VAL_FALSE || value.type == VAL_TRUE;
    #endif
    }

    // Returns true if [value] is an object of type [type]. Do not call this
    // directly, instead use the [IS___] macro for the type in question.
    static inline bool isObjType(Value value, ObjType type) {
        return IS_OBJ(value) && AS_OBJ(value)->type == type;
    }

    // Converts the raw object pointer [obj] to a [Value].
    static inline Value objectToValue(Obj* obj) {
    #if NAN_TAGGING
        // The triple casting is necessary here to satisfy some compilers:
        // 1. (uptr) Convert the pointer to a number of the right size.
        // 2. (u64)  Pad it up to 64 bits in 32-bit builds.
        // 3. Or in the bits to make a tagged Nan.
        // 4. Cast to a typedef'd value.
        return (Value)(SIGN_BIT | QNAN | (u64)(uptr)(obj));
    #else
        Value value;
        value.type = VAL_OBJ;
        value.as.obj = obj;
        return value;
    #endif
    }
};

// These macros cast a Value to one of the specific object types. These do *not*
// perform any validation, so must only be used after the Value has been
// ensured to be the right type.
#define AS_CLASS(value) ((ObjClass*)AS_OBJ(value))        // ObjClass*
#define AS_CLOSURE(value) ((ObjClosure*)AS_OBJ(value))    // ObjClosure*
#define AS_FIBER(v) ((ObjFiber*)AS_OBJ(v))                // ObjFiber*
#define AS_FN(value) ((ObjFn*)AS_OBJ(value))              // ObjFn*
#define AS_FOREIGN(v) ((ObjForeign*)AS_OBJ(v))            // ObjForeign*
#define AS_FOREIGNCLASS(v) ((ObjForeignClass*)AS_OBJ(v))  // ObjForeignClass*
#define AS_INSTANCE(value) ((ObjInstance*)AS_OBJ(value))  // ObjInstance*
#define AS_LIST(value) ((ObjList*)AS_OBJ(value))          // ObjList*
#define AS_MAP(value) ((ObjMap*)AS_OBJ(value))            // ObjMap*
#define AS_MODULE(value) ((ObjModule*)AS_OBJ(value))      // ObjModule*
#define AS_NUM(value) (ValueUtils::valueToNum(value))             // double
#define AS_RANGE(v) ((ObjRange*)AS_OBJ(v))                // ObjRange*
#define AS_STRING(v) ((ObjString*)AS_OBJ(v))              // ObjString*
#define AS_CSTRING(v) (AS_STRING(v)->value())               // const char*

// These macros promote a primitive C value to a full Value. There are
// more defined below that are specific to the Nan tagged or other
// representation.
#define BOOL_VAL(boolean) ((boolean) ? TRUE_VAL : FALSE_VAL)  // boolean
#define NUM_VAL(num) (ValueUtils::numToValue(num))                    // double
#define OBJ_VAL(obj) (ValueUtils::objectToValue((Obj*)(obj)))         // Any Obj___*

// These perform type tests on a Value, returning `true` if the Value is of the
// given type.
#define IS_BOOL(value) (ValueUtils::isBool(value))                       // Bool
#define IS_CLASS(value) (ValueUtils::isObjType(value, ObjType::OBJ_CLASS))          // ObjClass
#define IS_CLOSURE(value) (ValueUtils::isObjType(value, ObjType::OBJ_CLOSURE))      // ObjClosure
#define IS_FIBER(value) (ValueUtils::isObjType(value, ObjType::OBJ_FIBER))          // ObjFiber
#define IS_FN(value) (ValueUtils::isObjType(value, ObjType::OBJ_FN))                // ObjFn
#define IS_FOREIGN(value) (ValueUtils::isObjType(value, ObjType::OBJ_FOREIGN))      // ObjForeign
#define IS_FOREIGNCLASS(value) (ValueUtils::isObjType(value, ObjType::OBJ_FOREIGNCLASS)) // ObjForeign
#define IS_INSTANCE(value) (ValueUtils::isObjType(value, ObjType::OBJ_INSTANCE))    // ObjInstance
#define IS_LIST(value) (ValueUtils::isObjType(value, ObjType::OBJ_LIST))            // ObjList
#define IS_MAP(value) (ValueUtils::isObjType(value, ObjType::OBJ_MAP))              // ObjMap
#define IS_RANGE(value) (ValueUtils::isObjType(value, ObjType::OBJ_RANGE))          // ObjRange
#define IS_STRING(value) (ValueUtils::isObjType(value, ObjType::OBJ_STRING))        // ObjString

/**********************************************************
 * OBJSTRING
 **********************************************************
*/

class UTF8Coder {
public:
    // Returns the number of bytes needed to encode [value] in UTF-8.
    // Returns 0 if [value] is too large to encode.
    static int encodeNumBytes(int value);
    // Encodes value as a series of bytes in [bytes], which is assumed to be large
    // enough to hold the encoded result.
    // Returns the number of written bytes.
    static int encode(int value, u8* bytes);
    // Decodes the UTF-8 sequence starting at [bytes] (which has max [length]),
    // returning the code point.
    // Returns -1 if the bytes are not a valid UTF-8 sequence.
    static int decode(const u8* bytes, u32 length);
    // Returns the number of bytes in the UTF-8 sequence starting with [byte].
    // If the character at that index is not the beginning of a UTF-8 sequence,
    // returns 0.
    static int decodeNumBytes(u8 byte);
};

// A heap-allocated string object.
class ObjString: public Obj {
public:
    ObjString(Environment& env, const char* text, size_t length);
    ObjString(Environment& env, std::string text);
    ObjString(Environment& env, size_t length);

    std::string& value() { return this->m_value; }
    int length() const { return this->m_value.length(); }
    static u32 hashString(std::string_view val);
private:
    std::string m_value;
};

/**********************************************************
 * OBJUPVALUE
 **********************************************************
*/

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
class ObjUpvalue: public Obj {
public:
    ObjUpvalue(Environment& env, Value* value);

    ObjUpvalue* next() const { return this->m_next; }
    void setNext(ObjUpvalue* next) { this->m_next = next; }
    Value* value() const { return this->m_value; }
    void updateValue(Value* value) { this->m_value = value; }
    Value closed() const { return this->m_closed; }
    void close() {
        this->m_closed = *this->m_value;
        this->m_value = &this->m_closed;
    }
private:
    // Pointer to the variable this upvalue is referencing.
    Value* m_value;
    // If the upvalue is closed (i.e. the local variable it was pointing to has
    // been popped off the stack) then the closed-over value will be hoisted out
    // of the stack into here. [value] will then be changed to point to this.
    Value m_closed;
    // Open upvalues are stored in a linked list by the fiber. This points to the next upvalue in that list.
    ObjUpvalue* m_next;
};

/**********************************************************
 * OBJMODULE
 **********************************************************
*/

class SymbolTable {
public:
    std::string& get(int index) { return this->m_data[index]; }
    u32 size() const { return this->m_data.size(); }
    // Adds name to the symbol table. Returns the index of it in the table.
    int add(Environment& env, const char* name, u32 length);
    // Adds name to the symbol table. Returns the index of it in the table. Will
    // use an existing symbol if already present.
    int ensure(Environment& env, const char* name, u32 length);
    // Looks up name in the symbol table. Returns its index if found or -1 if not.
    int find(const char* name, u32 length) const;
private:
    std::vector<std::string> m_data;
};

class ForeignClassData {
public:
    ForeignMethodFn getMethod(bool isStatic, int symbol);
    void addMethod(bool isStatic, int symbol, ForeignMethodFn method);
    void bindForeignClass(Environment& env, ObjClass* classObj);
    void addClassMethods(ForeignClassMethods methods) { this->m_classMethod = methods; }
private:
    ForeignClassMethods m_classMethod = {nullptr, nullptr};
    std::vector<ForeignMethodFn> m_methods;
    std::vector<ForeignMethodFn> m_staticMethods;
};

// A loaded module and the top-level variables it defines.
class ObjModule: public Obj {
    friend class GarbageCollector;
public:
    ObjModule(Environment& env, std::string name);
    // Adds a new top-level variable named [name] to [module], and optionally
    // populates line with the line of the implicit first use (line can be NULL).
    // Returns the symbol for the new variable, -1 if a variable with the given name
    // is already defined, or -2 if there are too many variables defined.
    // Returns -3 if this is a top-level lowercase variable (localname) that was
    // used before being defined.
    int defineVariable(Environment& env, const char* name, size_t length, Value value, int* line);
    void defineForeignClass(Environment& env, std::string& className, ForeignClassMethods methods);
    void defineForeignMethod(Environment& env, std::string& className, int symbol, bool isStatic, ForeignMethodFn method);
    ForeignClassData& ensureForeignClass(Environment& env, std::string& className);
    ForeignClassData* getForeignClass(Environment& env, std::string& className);
    void copyForeignMethods(ObjModule* coreModule) { this->m_foreignCls.insert(coreModule->m_foreignCls.begin(), coreModule->m_foreignCls.end());}
    Value findVariable(Environment& env, const char* name);
    // Adds a new implicitly declared top-level variable named [name] to [module]
    // based on a use site occurring on [line].
    // Does not check to see if a variable with that name is already declared or
    // defined. Returns the symbol for the new variable or -2 if there are too many
    // variables defined.
    int declareVariable(Environment& env, const char* name, size_t length, int line);
    std::string& getName() { return this->m_name; }
    std::string& getVariableName(int index) { return this->m_variableNames.get(index); }
    Value& getVariable(int index) { return this->m_variables[index]; }
    int getVariableCount() const { return this->m_variables.size(); }
    int getVariableSymbol(const char* name, size_t length) { return this->m_variableNames.find(name, length); }
    int getVariableSymbol(const std::string& name) { return this->m_variableNames.find(name.c_str(), name.length()); }
private:
    // The currently defined top-level variables.
    std::vector<Value> m_variables;
    // Symbol table for the names of all module variables. Indexes here directly
    // correspond to entries in [variables].
    SymbolTable m_variableNames;
    // The name of the module.
    std::string m_name;
    // All the foreign methods mapping the className to 
    std::unordered_map<std::string, ForeignClassData> m_foreignCls;
    // The maximum number of module-level variables that may be defined at one time.
    // This limitation comes from the 16 bits used for the arguments to
    // `CODE_LOAD_MODULE_VAR` and `CODE_STORE_MODULE_VAR`.
    const static int s_MAX_MODULE_VARS = 65536;
};

/**********************************************************
 * OBJFN
 **********************************************************
*/

// A function object. It wraps and owns the bytecode and other debug information
// for a callable chunk of code.
// Function objects are not passed around and invoked directly. Instead, they
// are always referenced by an [ObjClosure] which is the real first-class
// representation of a function. This isn't strictly necessary if they function
// has no upvalues, but lets the rest of the VM assume all called objects will
// be closures.
class ObjFn: public Obj {
    friend class GarbageCollector;
public:
    ObjFn(Environment& env, ObjModule* module, int maxSlots);

    int getArity() const { return this->m_arity; }
    void setArity(int arity) { this->m_arity = arity; }
    int getMaxSlots() const { return this->m_maxSlots; }
    void setMaxSlots(int maxSlots) { this->m_maxSlots = maxSlots; }
    int& getNumUpvalues() { return this->m_numUpvalues; }
    const std::string& getName() const { return this->m_name; }
    void setName(const std::string& name) { this->m_name = name; }
    std::string& getModuleName() const { return this->m_module->getName(); }
    ObjModule* getModule() const { return this->m_module; }

    std::vector<u8>& getCode() { return this->m_code; }
    int getCodeCount() const { return this->m_code.size(); }
    u8 getByte(int index) const { return this->m_code[index]; }
    void addByte(int index, u8 byte) { this->m_code[index] += byte; }
    void setByte(int index, u8 byte) { this->m_code[index] = byte; }
    int getLine(int index) const { return this->m_lines[index]; }

    std::vector<Value>& getConstants() { return this->m_constants; }
    Value& getConstant(int index) { return this->m_constants[index]; }
    int getConstantCount() const { return this->m_constants.size(); }
    void pushConstant(Value value) { this->m_constants.push_back(value); }

    // Returns the number of bytes for the arguments to the instruction 
    // at [ip] in [fn]'s bytecode.
    int getByteCountForArguments(int ip);

    // When a class is defined, its superclass is not known until runtime since
    // class definitions are just imperative statements. Most of the bytecode for a
    // a method doesn't care, but there are two places where it matters:
    //   - To load or store a field, we need to know the index of the field in the
    //     instance's field array. We need to adjust this so that subclass fields
    //     are positioned after superclass fields, and we don't know this until the
    //     superclass is known.
    //   - Superclass calls need to know which superclass to dispatch to.
    // We could handle this dynamically, but that adds overhead. Instead, when a
    // method is bound, we walk the bytecode for the function and patch it up.
    void bindMethodCode(ObjClass* classObj);

    void pushInstruction(u8 instruction, int line) {
        this->m_code.push_back(instruction);
        this->m_lines.push_back(line);
    }
private:
    std::vector<u8> m_code;
    // An array of line numbers. There is one element in this array for each
    // bytecode in the function's bytecode array. The value of that element is
    // the line in the source code that generated that instruction.
    std::vector<int> m_lines;
    std::vector<Value> m_constants;
    std::string m_name;
    // The module where this function was defined.
    ObjModule* m_module;
    // The maximum number of stack slots this function may use.
    int m_maxSlots;
    // The number of upvalues this function closes over.
    int m_numUpvalues = 0;
    // The number of parameters this function expects. Used to ensure that .call
    // handles a mismatch between number of parameters and arguments. This will
    // only be set for fns, and not ObjFns that represent methods or scripts.
    int m_arity = 0;
};

/**********************************************************
 * OBJCLOSURE
 **********************************************************
*/

// An instance of a first-class function and the environment it has closed over.
// Unlike [ObjFn], this has captured the upvalues that the function accesses.
class ObjClosure: public Obj {
    friend class GarbageCollector;
public:
    ObjClosure(Environment& env, ObjFn* fn);
    int getMaxSlots() const { return this->m_fn->getMaxSlots(); }
    int getArity() const { return this->m_fn->getArity(); }
    std::vector<u8>& getCode() { return this->m_fn->getCode(); }
    ObjFn* getFunction() const { return this->m_fn; }
    void setUpvalue(int index, ObjUpvalue* upvalue) { this->m_upvalues[index] = upvalue; }
    ObjUpvalue* getUpvalue(int index) const { return this->m_upvalues[index]; }
private:
    // The function that this closure is an instance of.
    ObjFn* m_fn;
    // The upvalues this function has closed over.
    std::vector<ObjUpvalue*> m_upvalues;
};

/**********************************************************
 * OBJFIBER
 **********************************************************
*/

struct CallFrame {
    // Pointer to the current (really next-to-be-executed) instruction in the
    // function's bytecode.
    u8* ip;
    // The closure being executed.
    ObjClosure* closure;
    // Pointer to the first stack slot used by this call frame. This will contain
    // the receiver, followed by the function's parameters, then local variables
    // and temporaries.
    Value* stackStart;
};

// Tracks how this fiber has been invoked, aside from the ways that can be
// detected from the state of other fields in the fiber.
enum class FiberState {
    // The fiber is being run from another fiber using a call to `try()`.
    TRY,
    // The fiber was directly invoked by `runInterpreter()`. This means it's the
    // initial fiber used by a call to running the VM.
    ROOT,
    // The fiber is invoked some other way. If [caller] is `NULL` then the fiber
    // was invoked using `call()`. If [numFrames] is zero, then the fiber has
    // finished running and is done. If [numFrames] is one and that frame's `ip`
    // points to the first byte of code, the fiber has not been started yet.
    OTHER,
};

class ObjFiber: public Obj {
    friend class GarbageCollector;
public:
    // Creates a new fiber object that will invoke [closure].
    ObjFiber(Environment& env, ObjClosure* closure);

    // Adds a new [CallFrame] to [fiber] invoking [closure] whose stack starts at
    // [stackStart].
    inline void appendCallFrame(ObjClosure* closure, Value* stackStart) {
        CallFrame& frame = this->m_frames.emplace_back();
        frame.stackStart = stackStart;
        frame.closure = closure;
        frame.ip = closure->getCode().data();
    }

    // Ensures [fiber]'s stack has at least [needed] slots.
    void ensureStack(int needed);
    inline Value* getStack() { return this->m_stack.data(); }

    // Captures the local variable [local] into an [Upvalue]. If that local is
    // already in an upvalue, the existing one will be used. (This is important to
    // ensure that multiple closures closing over the same variable actually see
    // the same variable.) Otherwise, it will create a new open upvalue and add it
    // the fiber's list of upvalues.
    ObjUpvalue* captureUpvalue(Environment& env, Value* local);

    // Closes any open upvalues that have been created for stack slots at [last]
    // and above.
    void closeUpvalues(Value* last);

    // Pushes [closure] onto [fiber]'s callstack to invoke it. Expects [numArgs]
    // arguments (including the receiver) to be on the top of the stack already.
    inline void callFunction(ObjClosure* closure, int numArgs) {
        int stackSize = (int)(this->m_stackTop - this->getStack());
        int needed = stackSize + closure->getMaxSlots();
        this->ensureStack(needed);
        this->appendCallFrame(closure, this->m_stackTop - numArgs);
    }

    inline void pushStack(Value val) { (*this->m_stackTop++ = val); }
    inline Value* getStackTop() { return this->m_stackTop; }
    inline void returnValue(Value stackTop) { this->m_stackTop[-1] = stackTop; }
    inline Value peekValue(int index) { return *(this->m_stackTop - index); }
    inline void dropStack() { this->m_stackTop--; }
    inline void dropStack(int count) { this->m_stackTop -= count; }
    inline Value popStack() { return *(--this->m_stackTop); }
    inline void setStackTop(Value* stackTop) { this->m_stackTop = stackTop; }

    inline int getFrameCount() const { return this->m_frames.size(); }
    inline CallFrame& getFrame(int index) { return this->m_frames[index]; }
    inline CallFrame& getTopFrame() { return this->m_frames.back(); }
    inline void popFrame() { this->m_frames.pop_back(); }

    inline std::string& getError() { return this->m_error; }
    inline void setError(std::string error) { this->m_error = error; }
    inline bool hasError() const { return !this->m_error.empty(); }
    inline void clearError() { this->m_error = ""; }
    inline void emptyUpvalues() { this->m_openUpvalues = nullptr; }

    void resetCaller() { this->m_caller = nullptr; }
    inline ObjFiber* getCaller() { return this->m_caller; }
    inline void setCaller(ObjFiber* caller) { this->m_caller = caller; }
    inline void returnArgument(Value value) { this->m_stackTop[-1] = value; }

    inline void setState(FiberState state) { this->m_state = state; }
    inline FiberState getState() const { return this->m_state; }
private:
    // The stack of value slots. This is used for holding local variables and
    // temporaries while the fiber is executing. It is heap-allocated and grown
    // as needed.
    std::vector<Value> m_stack;
    // A pointer to one past the top-most value on the stack.
    Value* m_stackTop;
    // The number of allocated slots in the stack array.
    int m_stackCapacity;
    // The stack of call frames. This is a dynamic array that grows as needed but
    // never shrinks.
    std::vector<CallFrame> m_frames;
    // Pointer to the first node in the linked list of open upvalues that are
    // pointing to values still on the stack. The head of the list will be the
    // upvalue closest to the top of the stack, and then the list works downwards.
    ObjUpvalue* m_openUpvalues;
    // The fiber that ran this one. If this fiber is yielded, control will resume
    // to this one. May be `NULL`.
    ObjFiber* m_caller;
    // If the fiber failed because of a runtime error, this will contain the
    // error object. Otherwise, it will be null.
    std::string m_error = "";
    FiberState m_state;

    // The number of call frames initially allocated when a fiber is created. Making
    // this smaller makes fibers use less memory (at first) but spends more time
    // reallocating when the call stack grows.
    static const int s_INITIAL_CALL_FRAMES = 4;
};

/**********************************************************
 * METHOD
 **********************************************************
*/

class PrimitiveInterface;

enum class MethodType {
    // A primitive method implemented in C in the VM. Unlike foreign methods,
    // this can directly manipulate the fiber's stack.
    PRIMITIVE,
    // A primitive that handles .call on Fn.
    FUNCTION_CALL,
    // A externally-defined C method.
    FOREIGN,
    // A normal user-defined method.
    BLOCK,
    // No method for the given symbol.
    NONE
};

// The type of a primitive function.
// Primitives are similar to foreign functions, but have more direct access to
// VM internals. It is passed the arguments in [args]. If it returns a value,
// it places it in `args[0]` and returns `true`. If it causes a runtime error
// or modifies the running fiber, it returns `false`.
// typedef bool (*Primitive)(CardinalEnvironment& env, Value* args);
typedef Value (*Primitive)(PrimitiveInterface* vm, Value* args);

struct Method {
    MethodType type = MethodType::NONE;
    union {
        Primitive primitive;
        ForeignMethodFn foreign;
        ObjClosure* closure;
    } as;
};

/**********************************************************
 * OBJCLASS
 **********************************************************
*/

class ObjClass: public Obj {
    friend class GarbageCollector;
public:
    // Creates a new "raw" class. It has no metaclass or superclass whatsoever.
    // This is only used for bootstrapping the initial Object and Class classes,
    // which are a little special.
    static ObjClass* createSingleClass(Environment& env, int numFields, std::string& name);
    // Creates a new class object as well as its associated metaclass.
    static ObjClass* create(Environment& env, ObjClass* superclass, int numFields, std::string& name);
    // Makes [superclass] the superclass of [this], and causes subclass to
    // inherit its methods. This should be called before any methods are defined
    // on subclass.
    void bindSuperclass(Environment& env, ObjClass* superclass);
    void bindMethod(Environment& env, int symbol, Method method);
    // The maximum number of fields a class can have, including inherited fields.
    // This is explicit in the bytecode since `CODE_CLASS` and `CODE_SUBCLASS` take
    // a single byte for the number of fields. Note that it's 255 and not 256
    // because creating a class takes the *number* of fields, not the *highest
    // field index*.
    static const int MAX_FIELDS;
    std::string& getName() { return this->m_name; }
    int getNumFields() const { return this->m_numFields; }
    int getMethodCount() const { return this->m_methods.size(); }
    Method& getMethod(int index) { return this->m_methods[index]; }
    ObjClass* getSuperclass() { return this->m_superclass; }
private:
    ObjClass* m_superclass;
    // The number of fields needed for an instance of this class, including all
    // of its superclass fields.
    int m_numFields;
    // The table of methods that are defined in or inherited by this class.
    // Methods are called by symbol, and the symbol directly maps to an index in
    // this table. This makes method calls fast at the expense of empty cells in
    // the list for methods the class doesn't support.
    // You can think of it as a hash table that never has collisions but has a
    // really low load factor. Since methods are pretty small (just a type and a
    // pointer), this should be a worthwhile trade-off.
    std::vector<Method> m_methods;
    // The name of the class.
    std::string m_name;
};

/**********************************************************
 * OBJFOREIGN
 **********************************************************
*/

class ObjForeign: public Obj {
public:
    // Creates a new instance of the given [classObj].
    ObjForeign(Environment& env, ObjClass* classObj, size_t size);
    ~ObjForeign();
    void* getData() { return this->m_data.data(); }
private:
    std::vector<u8> m_data;
    int m_destructor;
};

/**********************************************************
 * OBJINSTANCE
 **********************************************************
*/

class ObjInstance: public Obj {
    friend class GarbageCollector;
public:
    ObjInstance(Environment& env, ObjClass* classObj);
    Value& operator[](int index) { return this->m_fields[index]; }
    const Value& operator[](int index) const { return this->m_fields[index]; }
private:
    std::vector<Value> m_fields;
};

/**********************************************************
 * OBJLIST
 **********************************************************
*/

class ObjList: public Obj {
    friend class GarbageCollector;
public:
    // Creates a new list with [numElements] elements (which are left
    // uninitialized.)
    ObjList(Environment& env, u32 numElements);
    // Inserts [value] in [list] at [index], shifting down the other elements.
    void insert(Value value, u32 index);
    // Removes and returns the item at [index] from [list].
    Value removeAt(u32 index);
    // Searches for [value] in [list], returns the index or -1 if not found.
    int indexOf(Value value);
    // The number of elements in the list.
    int count() const { return this->m_elements.size(); }
    // Returns the element at [index] in [list].
    Value get(u32 index) const { return this->m_elements[index]; }
    // Sets the element at [index] in [list] to [value].
    void set(u32 index, Value value) { this->m_elements[index] = value; }
    // Appends [value] to the end of [list].
    void append(Value value) { this->m_elements.push_back(value); }
    // Clears all elements from [list].
    void clear() { this->m_elements.clear(); }
private:
    // The elements in the list.
    std::vector<Value> m_elements;
};

/**********************************************************
 * OBJMAP
 **********************************************************
*/

u32 hashValue(Value value);

// A hash table mapping keys to values.
class ObjMap: public Obj {
    friend class GarbageCollector;
    struct HashClass { std::size_t operator()(const Value& s) const /*noexcept*/ { return hashValue(s); } };
    struct KeyEqual { bool operator()(const Value& lhs, const Value& rhs) const { return ValueUtils::valuesEqual(lhs, rhs); } };
public:
    // Creates a new empty map.
    ObjMap(Environment& env);
    // Validates that [arg] is a valid object for use as a map key. Returns true if
    // it is and returns false otherwise. Use validateKey usually, for a runtime error.
    // This separation exists to aid the API in surfacing errors to the developer as well.
    static inline bool isValidKey(Value arg) {
        return IS_BOOL(arg) || IS_CLASS(arg) || IS_NULL(arg) || IS_NUM(arg) || IS_RANGE(arg) || IS_STRING(arg);
    }
    // Looks up [key] in [map]. If found, returns the value. Otherwise, returns `UNDEFINED_VAL`.
    Value get(Value key);
    // Associates [key] with [value] in [map].
    void set(Value key, Value value);
    // Returns the number of entries in [map].
    u32 count() const { return this->m_map.size(); }
    // Get the key at [index] in [map].
    Value getElementKey(u32 index);
    // Get the value at [index] in [map].
    Value getElementValue(u32 index);
    // Clears all entries from [map].
    void clear();
    // Removes [key] from [map], if present. Returns the value for the key if found or `NULL_VAL` otherwise.
    Value removeKey(Value key);
private:
    std::unordered_map<Value, Value, HashClass, KeyEqual> m_map;
};

/**********************************************************
 * OBJRANGE
 **********************************************************
*/

class ObjRange: public Obj {
public:
    ObjRange(Environment& env, double from, double to, bool isInclusive);
    // Returns the beginning of the range.
    double getFrom() const { return this->m_from; }
    // Returns the end of the range.
    double getTo() const { return this->m_to; }
    // Returns true if [to] is included in the range.
    bool isInclusive() const { return this->m_isInclusive; }
    bool operator==(const ObjRange& other) const {
        return this->m_from == other.m_from && this->m_to == other.m_to && this->m_isInclusive == other.m_isInclusive;
    }
private:
    // The beginning of the range.
    double m_from;
    // The end of the range. May be greater or less than [from].
    double m_to;
    // True if [to] is included in the range.
    bool m_isInclusive;
};

/**********************************************************
 * ENVIRONMENT
 **********************************************************
*/

// A handle to a value, basically just a linked list of extra GC roots.
// Note that even non-heap-allocated values can be stored here.
struct Handle {
    Value value;
    Handle* prev;
    Handle* next;
};

struct Arguments {
    Value* args;
    int numargs;
};

class CodeGenerator;
class GarbageCollector;

class Environment {
    friend class GarbageCollector;
public:
    Environment(Configuration& config);
    ~Environment();

    void addObject(Obj* obj);

    inline ObjModule* getModule(Value name) {
        Value moduleValue = this->m_modules->get(name);
        return !IS_UNDEFINED(moduleValue) ? AS_MODULE(moduleValue) : nullptr;
    }

    inline void addModule(Value name, ObjModule* module) {
        this->m_modules->set(name, OBJ_VAL(module));
    }

    inline std::string resolveModule(const char* importer, const char* name) {
        return this->m_config.moduleLoader->resolveModule(importer, name);
    }

    inline std::string loadModule(const char* module, bool& error) {
        return this->m_config.moduleLoader->loadModule(module, error);
    }

    inline void pushRoot(Obj* obj) {
        ASSERT(obj != nullptr, "Can't root nullptr.");
        ASSERT(this->m_numTempRoots < Environment::s_MAX_TEMP_ROOTS, "Too many temporary roots.");
        this->m_tempRoots[this->m_numTempRoots++] = obj;
    }

    inline void popRoot() {
        ASSERT(this->m_numTempRoots > 0, "No temporary roots to release.");
        this->m_numTempRoots--;
    }

    inline void setCompiler(CodeGenerator* compiler) {
        this->m_compiler = compiler;
    }

    inline u32 ensureMethodName(std::string_view name) {
        auto it = std::find(m_methodNames.begin(), m_methodNames.end(), name);
        if (it != m_methodNames.end()) return it - m_methodNames.begin();
        m_methodNames.push_back(std::string(name));
        return m_methodNames.size() - 1;
    }

    inline i32 findMethodName(std::string_view name) {
        auto it = std::find(m_methodNames.begin(), m_methodNames.end(), name);
        if (it != m_methodNames.end()) return it - m_methodNames.begin();
        return -1;
    }

    inline std::string& getMethodName(int index) {
        ASSERT(index >= 0 && index < m_methodNames.size(), "Invalid method name index.");
        return m_methodNames[index];
    }

    template <class T, class... Args>
    T* create(MemoryTag tag, Args&&...p_args) {
        return this->m_mem.create<T>(tag, p_args...);
    }

    template <class T>
    void destroy(T *p_class, MemoryTag tag = MemoryTag::UNKNOWN) {
        this->m_mem.destroy(p_class, tag);
    }

    Handle* makeHandle(Value value);
    void freeHandle(Handle* handle);
    LangResult runSource(const char* module, const char* source);
    // Compile [source] in the context of [module] and wrap in a fiber that can
    // execute it.
    // Returns NULL if a compile error occurred.
    ObjClosure* compileSource(const char* module, const char* source, bool isExpression, bool printErrors);

    LangResult runFiber(ObjFiber* fiber);

    // Compile [source] in the context of [module] and wrap in a fiber that can execute it.
    // Returns NULL if a compile error occurred.
    ObjClosure* compileInModule(Value name, const char* source, bool isExpression, bool printErrors);

    ObjFiber* createFunctionCall(const char* signature);

    void collectGarbage();

    Obj* getFirstObject();

    void setClass(ObjClass* cls, ObjType type);

    inline ObjClass* getBaseClass(ObjType type) {
        switch (type) {
            case ObjType::OBJ_CLASS:
                return this->m_classClass;
            // case ObjType::VAL_BOOL:
            //     return this->boolClass;
            case ObjType::OBJ_FIBER:
                return this->m_fiberClass;
            case ObjType::OBJ_FN:
                return this->m_fnClass;
            case ObjType::OBJ_LIST:
                return this->m_listClass;
            case ObjType::OBJ_MAP:
                return this->m_mapClass;
            // case ObjType::VAL_NULL:
            //     return this->nullClass;
            // case ObjType::VAL_NUM:
            //     return this->numClass;
            // case ObjType::VAL_OBJ:
            //     return this->objectClass;
            case ObjType::OBJ_RANGE:
                return this->m_rangeClass;
            case ObjType::OBJ_STRING:
                return this->m_stringClass;
            default:
                UNREACHABLE();
        }
        return nullptr;
    }

    // Returns the class of [value].
    // Defined here instead of in value.h because it's critical that this be
    // inlined. That means it must be defined in the header, but the value.h
    // header doesn't have a full definitely of CardinalInterpreter yet.
    inline ObjClass* getClass(Value value) {
        if (IS_NUM(value)) return this->m_numClass;
        if (IS_OBJ(value)) return AS_OBJ(value)->classObj;
    #if NAN_TAGGING
        switch (GET_TAG(value)) {
            case TAG_FALSE:
                return this->m_boolClass;
                break;
            case TAG_NAN:
                return this->m_numClass;
                break;
            case TAG_NULL:
                return this->m_nullClass;
                break;
            case TAG_TRUE:
                return this->m_boolClass;
                break;
            case TAG_UNDEFINED:
                UNREACHABLE();
        }
    #else
        switch (value.type) {
            case VAL_FALSE:
                return this->boolClass;
            case VAL_NULL:
                return this->nullClass;
            case VAL_NUM:
                return this->numClass;
            case VAL_TRUE:
                return this->boolClass;
            case VAL_OBJ:
                return AS_OBJ(value)->classObj;
            case VAL_UNDEFINED:
                UNREACHABLE();
        }
    #endif
        UNREACHABLE();
        return NULL;
    }

    void* getUserData() { return this->m_config.userData; }
    ErrorFn getErrorFn() { return this->m_config.errorFn; }
    ReallocateFn getReallocateFn() { return this->m_config.reallocateFn; }
    WriteFn getWriteFn() { return this->m_config.writeFn; }

    bool isBuiltin(ObjClass* cls) {
        return cls == this->m_boolClass || cls == this->m_classClass || cls == this->m_fiberClass ||
               cls == this->m_fnClass || cls == this->m_listClass || cls == this->m_mapClass ||
               cls == this->m_nullClass || cls == this->m_numClass || cls == this->m_stringClass ||
               cls == this->m_rangeClass;
    }

private:
    ObjModule* makeModule(Value name);

    // Memory management data:
    GarbageCollector* m_gc;
    Memory m_mem;

    std::vector<ObjFiber*> m_fibers;

    // Config of the Virtual Machine
    Configuration m_config;
    bool m_allocModuleLoader = false;

    bool m_initialised = false;

    // Pointer to the first node in the linked list of active handles or NULL if
    // there are none.
    Handle* m_handles = nullptr;

    // The compiler that is currently compiling code. This is used so that heap
    // allocated objects used by the compiler can be found if a GC is kicked off
    // in the middle of a compile.
    CodeGenerator* m_compiler = nullptr;

    // There is a single global symbol table for all method names on all classes.
    // Method calls are dispatched directly by index in this table.
    std::vector<std::string> m_methodNames;
    
    // The loaded modules. Each key is an ObjString (except for the main module,
    // whose key is null) for the module's name and the value is the ObjModule
    // for the module.
    ObjMap* m_modules = nullptr;

    ObjClass* m_boolClass;
    ObjClass* m_classClass;
    ObjClass* m_fiberClass;
    ObjClass* m_fnClass;
    ObjClass* m_listClass;
    ObjClass* m_mapClass;
    ObjClass* m_nullClass;
    ObjClass* m_numClass;
    ObjClass* m_objectClass;
    ObjClass* m_rangeClass;
    ObjClass* m_stringClass;

    // The maximum number of temporary objects that can be made visible to the GC
    // at one time.
    static const int s_MAX_TEMP_ROOTS = 8;
    // The list of temporary roots. This is for temporary or new objects that are
    // not otherwise reachable but should not be collected.
    // They are organized as a stack of pointers stored in this array. This
    // implies that temporary roots need to have stack semantics: only the most
    // recently pushed object can be released.
    Obj* m_tempRoots[Environment::s_MAX_TEMP_ROOTS];
    int m_numTempRoots = 0;

};

class PrimitiveInterface {
public:
    PrimitiveInterface(Environment* env, ObjFiber* fiber): env(env), fiber(fiber) {}
    Value setError(std::string msg) {
        this->fiber->setError(msg);
        this->status = false;
        return NULL_VAL;
    }
    bool hasError() { return this->status; }
    ObjClass* getClass(Value val) { return this->env->getClass(val); }

    Environment* env = nullptr;
    ObjFiber* fiber = nullptr;
    WriteFn writeFn = nullptr;
    bool status = true;
};

};  // namespace cardinal