#pragma once

#include <vector>
#include <list>
#include <string>
#include <unordered_map>

#include <sigil.h>
#include <common.h>
#include <opcode.h>

namespace Sigil {
    
/**********************************************************
 * DEFAULTS
 **********************************************************
*/

typedef void (*ErrorFn)(LangResult type, std::string_view module, int line, std::string_view message);

extern void defaultErrorFn(LangResult type, std::string_view module, int line, std::string_view message);

extern void emptyErrorFn(LangResult type, std::string_view module, int line, std::string_view message);

class DefaultModuleLoader: public ModuleLoader {
public:
    // Gives the host a chance to canonicalize the imported module name,
    std::string resolveModule(const char* importer, const char* name);

    // The callback used to load a module.
    std::string loadModule(const char* name);
};

/**********************************************************
 * VALUES
 **********************************************************
*/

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

    static const Value Nil;
    static const Value False;
    static const Value True;

    Value(Obj* obj) : m_value((u64)obj | QNAN | SIGN_BIT) {}
    Value(double num) : m_value(*(u64*)&num) {}
    Value(u64 value) : m_value(value) {}
    Value() : m_value(NIL_VAL) {}
    Value(const Value& other) : m_value(other.m_value) {}
    Value(bool boolean) : m_value(boolean ? TRUE_VAL : FALSE_VAL) {}

    double asNum() const { return *(double*)&m_value; }
    Obj* asObj() const { return reinterpret_cast<Obj*>(m_value & ~(SIGN_BIT | QNAN)); }
    bool asBool() const { return m_value == TRUE_VAL; }
    bool isObj() const { return (m_value & (QNAN | SIGN_BIT)) == (QNAN | SIGN_BIT); }
    bool isFalse() const { return m_value == FALSE_VAL; }
    bool isTrue() const { return m_value == TRUE_VAL; }
    bool isBool() const { return m_value == TRUE_VAL || m_value == FALSE_VAL; }
    bool isNull() const { return m_value == NIL_VAL; }
    bool isNum() const { return (m_value & QNAN) != QNAN; }
    bool isUndefined() const { return m_value == UNDEFINED_VAL; }
    ValueType getType() const { 
        if (isNum()) return ValueType::TAG_NUM;
        if (isObj()) return ValueType::TAG_OBJ;
        return static_cast<ValueType>(m_value & static_cast<u64>(ValueType::TAG_MASK)); 
    }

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
    inline bool isFalsy() { return this->isFalse() || this->isNull(); }
    bool operator==(const Value&) const = default;
};

#if NAN_TAGGING
    // The idea of this is to ensure that the Value type is 8 bytes. This is
    // necessary for the NaN tagging to work.
    static_assert(sizeof(Value) == 8, "Value must be 8 bytes");

    
#endif

using Bytecode = std::pmr::vector<u8>;
using LineArray = std::pmr::vector<u32>;
using IntArray = std::pmr::vector<u32>;
using ValueArray = std::pmr::vector<Value>;
using SymbolTable = std::pmr::vector<std::string>;

/**********************************************************
 * ENVIRONMENT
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

class ObjClass;

class Environment {
private:
    std::pmr::vector<std::string> m_methodNames;

    ObjClass* boolClass;
    ObjClass* classClass;
    ObjClass* fiberClass;
    ObjClass* fnClass;
    ObjClass* listClass;
    ObjClass* mapClass;
    ObjClass* nullClass;
    ObjClass* numClass;
    ObjClass* objectClass;
    ObjClass* rangeClass;
    ObjClass* stringClass;
public:
    u32 ensureMethodName(std::string_view name) {
        auto it = std::find(m_methodNames.begin(), m_methodNames.end(), name);
        if (it != m_methodNames.end()) return it - m_methodNames.begin();
        m_methodNames.push_back(std::string(name));
        return m_methodNames.size() - 1;
    }

    i32 getMethodName(std::string_view name) {
        auto it = std::find(m_methodNames.begin(), m_methodNames.end(), name);
        if (it != m_methodNames.end()) return it - m_methodNames.begin();
        return -1;
    }

    std::string_view getMethodName(u32 index) { return m_methodNames[index]; }

    ObjClass& getClass(ObjType type) {
        switch (type) {
            case ObjType::OBJ_CLASS: return *classClass;
            case ObjType::OBJ_FOREIGNCLASS: return *classClass;
            case ObjType::OBJ_FIBER: return *fiberClass;
            case ObjType::OBJ_FN: return *fnClass;
            case ObjType::OBJ_LIST: return *listClass;
            case ObjType::OBJ_MAP: return *mapClass;
            case ObjType::OBJ_MODULE: return *mapClass;
            case ObjType::OBJ_RANGE: return *rangeClass;
            case ObjType::OBJ_STRING: return *stringClass;
            default: return *objectClass;
        }
    }
};


/**********************************************************
 * OBJ
 **********************************************************
*/

// Base struct for all heap-allocated objects.
class Obj {
public:
    // bool isDark = false;
    // The next object in the linked list of all currently allocated objects.
    // Obj* next = nullptr;

    // The object's class.
    ObjClass* classObj;
    // The type of the object.
    ObjType type;
};

/**********************************************************
 * OBJSTRING
 **********************************************************
*/

class ObjString: public Obj {
    std::string str;
public:
    ObjString(std::string_view str) : str(str) {
        this->type = ObjType::OBJ_STRING;
    }

    std::string_view getStr() { return str; }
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
    // If [type] is [UPVALUE_OPEN], then this upvalue is a reference to a
    // local variable declared in the enclosing function. This is the index
    // of that local variable in the stack of the enclosing function.
    Value* value;
    // If [type] is [UPVALUE_CLOSED], then this upvalue is closed and has a
    // value. This is that value.
    Value closed;

    ObjUpvalue(Value* value) : value(value) {
        this->type = ObjType::OBJ_UPVALUE;
    }
};

/**********************************************************
 * OBJFOREIGNCLASS
 **********************************************************
*/

struct ObjForeignClass: public Obj {
    ForeignMethodFn getMethod(bool isStatic, int symbol);
    void addMethod(bool isStatic, int symbol, ForeignMethodFn method);

    void setClassMethods(ForeignClassMethods methods) { m_classMethod = methods; }
private:
    ForeignClassMethods m_classMethod;

    std::pmr::vector<ForeignMethodFn> m_methods;
    std::pmr::vector<ForeignMethodFn> m_staticMethods;
};

/**********************************************************
 * OBJMODULE
 **********************************************************
*/

// A loaded module and the top-level variables it defines.
//
// While this is an Obj and is managed by the GC, it never appears as a
// first-class object.
class ObjModule: public Obj {
private:
    // The currently defined top-level variables.
    ValueArray m_variables;
    // Symbol table for the names of all module variables. Indexes here directly
    // correspond to entries in [variables].
    std::pmr::vector<std::string> m_variableNames;
    // The name of the module.
    std::string m_name = "<unknown>"; // "<core>";
    // All the foreign methods mapping the className to foreignCls;
    std::unordered_map<std::string, ObjForeignClass*> m_foreignClasses;

    // The maximum number of module-level variables that may be defined at one time.
    // This limitation comes from the 16 bits used for the arguments to
    // `CODE_LOAD_MODULE_VAR` and `CODE_STORE_MODULE_VAR`.
    const static int s_MAX_MODULE_VARS = 65536;
public:
    std::string_view getName() { return m_name; }

    Value& getVariable(u32 index) { return m_variables[index]; }

    u32 getVariableCount() { return m_variables.size(); }

    u32 getVariable(std::string_view name) {
        auto it = std::find(m_variableNames.begin(), m_variableNames.end(), name);
        if (it != m_variableNames.end()) return it - m_variableNames.begin();
        return -1;
    }

    std::string_view getVariableName(u32 index) { return m_variableNames[index]; }

    // Returns the value of the module-level variable named [name] in the main
    // module.
    Value findVariable(std::string_view name);

    // Adds a new implicitly declared top-level variable named [name] to [module]
    // based on a use site occurring on [line].
    //
    // Does not check to see if a variable with that name is already declared or
    // defined. Returns the symbol for the new variable or -2 if there are too many
    // variables defined.
    int declareVariable(std::string_view name, int line);

    // Adds a new top-level variable named [name] to [module], and optionally
    // populates line with the line of the implicit first use (line can be NULL).
    //
    // Returns the symbol for the new variable, -1 if a variable with the given name
    // is already defined, or -2 if there are too many variables defined.
    // Returns -3 if this is a top-level lowercase variable (localname) that was
    // used before being defined.
    int defineVariable(std::string_view name, Value value, int* line);

    void defineForeignClass(std::string_view className, ForeignClassMethods methods);
        
    void defineForeignMethod(std::string_view className, int symbol, bool isStatic, ForeignMethodFn method);
    
    ObjForeignClass* ensureForeignClass(std::string_view className);
    
    ObjForeignClass* getForeignClass(std::string_view className);
};

/**********************************************************
 * OBJFN
 **********************************************************
*/

class ObjFn: public Obj {
private:
    Bytecode m_code;
    // An array of line numbers. There is one element in this array for each
    // bytecode in the function's bytecode array. The value of that element is
    // the line in the source code that generated that instruction.
    LineArray m_sourceLines;
    // The constants used by the function. These are all of the ObjStrings,
    ValueArray m_constants;
    std::pmr::vector<ObjUpvalue> m_upvalues;

    // The module where this function was defined.
    ObjModule* m_module;
    // The maximum number of stack slots this function may use.
    int m_maxSlots;

    int m_numUpvalues;
    // The number of parameters this function expects. Used to ensure that .call
    // handles a mismatch between number of parameters and arguments. This will
    // only be set for fns, and not ObjFns that represent methods or scripts.
    int m_arity;

    // The name of the function.
    std::string m_name;
public:
    ObjFn() {}
    ObjFn(ObjModule* module, std::string_view name, int arity, int maxSlots, Bytecode code, LineArray sourceLines, ValueArray constants) 
        : m_code(code), m_sourceLines(sourceLines), m_constants(constants), m_module(module), m_maxSlots(maxSlots), m_arity(arity), m_name(name) {}

    Bytecode& getCode() { return m_code; }
    LineArray& getSourceLines() { return m_sourceLines; }
    ValueArray& getConstants() { return m_constants; }
    int getMaxSlots() { return m_maxSlots; }

    std::string_view getName() { return m_name; }
    std::string_view getModuleName() { return m_module->getName(); }
    void bindName(std::string_view name) { m_name = name; }

    Value& getModuleVariable(u32 index) { return m_module->getVariable(index); }
    bool hasModule() { return m_module != nullptr; }
    std::string_view getModuleVariableName(u32 index) { return m_module->getVariableName(index); }
    ObjUpvalue& getUpvalue(int index) { return m_upvalues[index]; }
    u32 getUpvalueCount() { return m_numUpvalues; }
    void setUpvalue(int index, Value& value) { *m_upvalues[index].value = value; }
};

/**********************************************************
 * OBJCLOSURE
 **********************************************************
*/

// An instance of a first-class function and the environment it has closed over.
// Unlike [ObjFn], this has captured the upvalues that the function accesses.
struct ObjClosure: public Obj {
    // The function that this closure is an instance of.
    ObjFn* fn;
    // The upvalues this function has closed over.
    std::pmr::vector<ObjUpvalue*> upvalues;

    // Creates a new closure object that invokes [fn]. Allocates room for its
    // upvalues, but assumes outside code will populate it.
    static ObjClosure* create(Environment& vm, ObjFn* fn);
};

/**********************************************************
 * OBJFIBER
 **********************************************************
*/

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
    ObjClosure* closure;
    // Pointer to the first stack slot used by this call frame. This will contain
    // the receiver, followed by the function's parameters, then local variables
    // and temporaries.
    Value* stackStart;
};

class ObjFiber: public Obj {
    friend class Debug;
    friend class Interpreter;
private:
    // The stack of value slots. This is used for holding local variables and
    // temporaries while the fiber is executing. It is heap-allocated and grown
    // as needed.
    ValueArray m_stack;
    int m_stackCapacity;

    // The stack of call frames. This is a dynamic array that grows as needed but
    // never shrinks.
    std::pmr::vector<CallFrame> m_frames;

    // Pointer to the first node in the linked list of open upvalues that are
    // pointing to values still on the stack. The head of the list will be the
    // upvalue closest to the top of the stack, and then the list works downwards.
    std::pmr::list<ObjUpvalue> m_openUpvalues;

    // The fiber that ran this one. If this fiber is yielded, control will resume
    // to this one. May be `NULL`.
    ObjFiber* m_caller;

    // If the fiber failed because of a runtime error, this will contain the
    // error object. Otherwise, it will be null.
    std::string m_error;

    // Tracks how this fiber has been invoked, aside from the ways that can be
    // detected from the state of other fields in the fiber.
    FiberState m_state;

    // The number of call frames initially allocated when a fiber is created. Making
    // this smaller makes fibers use less memory (at first) but spends more time
    // reallocating when the call stack grows.
    static const int s_INITIAL_CALL_FRAMES = 4;
public:
    ObjFiber(Environment& env, ObjClosure* closure);

    // Set the state of the fiber.
    void setState(FiberState state) { this->m_state = state; }

    void push(const Value& value) { m_stack.push_back(value); }

    Value& pop() { 
        Value& value = m_stack.back();
        m_stack.pop_back();
        return value;
    }

    Value& peek() { return m_stack.back(); }

    Value& peek2() { return m_stack[m_stack.size() - 2]; }

    inline bool hasError() const { return !this->m_error.empty(); }

    // Adds a new [CallFrame] to [fiber] invoking [closure] whose stack starts at
    // [stackStart].
    inline void appendCallFrame(ObjClosure* closure, Value* stackStart) {
        this->m_frames.emplace_back(&closure->fn->getCode()[0], closure, stackStart);
    }

    // Ensures [fiber]'s stack has at least [needed] slots.
    void ensureStack(int needed);

    // Captures the local variable [local] into an [Upvalue]. If that local is
    // already in an upvalue, the existing one will be used. (This is important to
    // ensure that multiple closures closing over the same variable actually see
    // the same variable.) Otherwise, it will create a new open upvalue and add it
    // the fiber's list of upvalues.
    ObjUpvalue* captureUpvalue(Value* local);

    // Closes any open upvalues that have been created for stack slots at [last]
    // and above.
    void closeUpvalues(Value* last);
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
// typedef bool (*Primitive)(Environment& vm, Value* args);
typedef Value (*Primitive)(PrimitiveInterface* vm, Value* args);

struct Method {
    MethodType type = MethodType::NONE;
    // The method function itself. The [type] determines which field of the union
    // is used.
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
public:
    ObjClass* superclass;
    // The number of fields needed for an instance of this class, including all
    // of its superclass fields.
    int numFields;
    // The table of methods that are defined in or inherited by this class.
    // Methods are called by symbol, and the symbol directly maps to an index in
    // this table. This makes method calls fast at the expense of empty cells in
    // the list for methods the class doesn't support.
    // You can think of it as a hash table that never has collisions but has a
    // really low load factor. Since methods are pretty small (just a type and a
    // pointer), this should be a worthwhile trade-off.
    std::pmr::vector<Method> methods;
    // The name of the class.
    std::string name;
    // The ClassAttribute for the class, if any
    Value attributes;
    // Creates a new "raw" class. It has no metaclass or superclass whatsoever.
    // This is only used for bootstrapping the initial Object and Class classes,
    // which are a little special.
    static ObjClass* createSingleClass(Environment& vm, int numFields, std::string_view name);
    // Creates a new class object as well as its associated metaclass.
    static ObjClass* create(Environment& vm, ObjClass* superclass, int numFields, std::string_view name);
    // Makes [superclass] the superclass of [this], and causes subclass to
    // inherit its methods. This should be called before any methods are defined
    // on subclass.
    void bindSuperclass(ObjClass* superclass);
    void bindMethod(int symbol, Method method);
    // The maximum number of fields a class can have, including inherited fields.
    // This is explicit in the bytecode since `CODE_CLASS` and `CODE_SUBCLASS` take
    // a single byte for the number of fields. Note that it's 255 and not 256
    // because creating a class takes the *number* of fields, not the *highest
    // field index*.
    static const int MAX_FIELDS; // = 255;
};

/**********************************************************
 * OBJFOREIGN
 **********************************************************
*/

struct ObjForeign: public Obj {
    u32 size;
    void* data;
    
    void freeForeign(Environment& vm);
};

/**********************************************************
 * OBJINSTANCE
 **********************************************************
*/

struct ObjInstance: public Obj {
    std::pmr::vector<Value> fields;
};

/**********************************************************
 * OBJLIST
 **********************************************************
*/

struct ObjList: public Obj {
    std::pmr::vector<Value> elements;
};

/**********************************************************
 * OBJMAP
 **********************************************************
*/

struct ObjMap: public Obj {
    // std::pmr::unordered_map<Value, Value> entries;
};

/**********************************************************
 * OBJRANGE
 **********************************************************
*/

struct ObjRange: public Obj {
    Value from;
    Value to;
    bool fromInclusive;
    bool toInclusive;
};

} // namespace