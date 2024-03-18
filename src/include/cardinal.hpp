// MIT License
// 
// Copyright (c) 2023 Axel Faes
// 
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
// 
// 
// MIT License
// 
// Copyright (c) 2013-2021 Robert Nystrom and Wren Contributors
// 
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

// requires C++17 due to inlining variables
// This is necessary in order to avoid multiple definitions errors
#pragma once
#define CRD_CODE inline 
// BEGIN FILE "cardinal.h"

#ifndef CARDINAL_API
    #if defined(_MSC_VER) && defined(CARDINAL_API_DLLEXPORT)
        #define CARDINAL_API __declspec(dllexport)
    #else
        #define CARDINAL_API
    #endif
#endif  // CARDINAL_API

namespace Cardinal {

    // A single virtual machine for executing Cardinal code.
    // Cardinal has no global state, so all state stored by a running interpreter lives
    // here.
    struct CardinalInterpreter;

    /**********************************************************
     * BINDINGS
     **********************************************************
    */

    enum class LangResult {
        ERROR_STACK_TRACE,
        COMPILE_ERROR,
        RUNTIME_ERROR,
        SUCCESS
    };

    // Reports an error to the user.
    // An error detected during compile time is reported by calling this once with
    // [type] `ERROR_COMPILE`, the resolved name of the [module] and [line]
    // where the error occurs, and the compiler's error [message].
    // A runtime error is reported by calling this once with [type]
    // `ERROR_RUNTIME`, no [module] or [line], and the runtime error's
    // [message]. After that, a series of [type] `ERROR_STACK_TRACE` calls are
    // made for each line in the stack trace. Each of those has the resolved
    // [module] and [line] where the method or function is defined and [message] is
    // the name of the method or function.
    typedef void (*CardinalErrorFn)(LangResult type, const char* module, int line, const char* message);

    // A generic allocation function that handles all explicit memory management
    // used by Cardinal. It's used like so:
    //
    // - To allocate new memory, [memory] is NULL and [newSize] is the desired
    //   size. It should return the allocated memory or NULL on failure.
    //
    // - To attempt to grow an existing allocation, [memory] is the memory, and
    //   [newSize] is the desired size. It should return [memory] if it was able to
    //   grow it in place, or a new pointer if it had to move it.
    //
    // - To shrink memory, [memory] and [newSize] are the same as above but it will
    //   always return [memory].
    //
    // - To free memory, [memory] will be the memory to free and [newSize] will be
    //   zero. It should return NULL.
    typedef void* (*CardinalReallocateFn)(void* memory, unsigned int newSize, void* userData);

    // Displays a string of text to the user.
    typedef void (*CardinalWriteFn)(const char* text);

    class CardinalModuleLoader {
    public:
        virtual ~CardinalModuleLoader() {};
        // Gives the host a chance to canonicalize the imported module name,
        // potentially taking into account the (previously resolved) name of the module
        // that contains the import. Typically, this is used to implement relative
        // imports.
        // The callback Cardinal uses to resolve a module name.
        // Some host applications may wish to support "relative" imports, where the
        // meaning of an import string depends on the module that contains it. To
        // support that without baking any policy into Cardinal itself, the VM gives the
        // host a chance to resolve an import string.
        // Before an import is loaded, it calls this, passing in the name of the
        // module that contains the import and the import string. The host app can
        // look at both of those and produce a new "canonical" string that uniquely
        // identifies the module. This string is then used as the name of the module
        // going forward. It is what is passed to [loadModuleFn], how duplicate
        // imports of the same module are detected, and how the module is reported in
        // stack traces.
        // If you leave this function NULL, then the original import string is
        // treated as the resolved string.
        // If an import cannot be resolved by the embedder, it should return NULL and
        // Cardinal will report that as a runtime error.
        // Cardinal will take ownership of the string you return and free it for you, so
        // it should be allocated using the same allocation function you provide
        // above.
        virtual const char* resolveModule(const char* importer, const char* name) { return name; }
        
        // The callback Cardinal uses to load a module.
        // Since Cardinal does not talk directly to the file system, it relies on the
        // embedder to physically locate and read the source code for a module. The
        // first time an import appears, Cardinal will call this and pass in the name of
        // the module being imported. The method will return a result, which contains
        // the source code for that module. Memory for the source is owned by the 
        // host application, and can be freed using the onComplete callback.
        // This will only be called once for any given module name. Cardinal caches the
        // result internally so subsequent imports of the same module will use the
        // previous source and not call this.
        // If a module with the given name could not be found by the embedder, it
        // should return NULL and Cardinal will report that as a runtime error.
        virtual void loadModule(const char* name) {}

        // Called after loadModuleFn is called for module [name]. The original returned result
        // is handed back to you in this callback, so that you can free memory if appropriate.
        virtual void onComplete(const char* name) {}

        char* source = nullptr;
    };

    /**********************************************************
     * CONFIGURATION
     **********************************************************
    */

    struct CardinalConfiguration {
        // The callback Cardinal will use to allocate, reallocate, and deallocate memory.
        // If `NULL`, defaults to a built-in function that uses `realloc` and `free`.
        CardinalReallocateFn reallocateFn = nullptr;

        // The callback used to load a module.
        CardinalModuleLoader* moduleLoader = nullptr;

        // The callback Cardinal uses to display text when `System.print()` or the other
        // related functions are called.
        // If this is `NULL`, Cardinal discards any printed text.
        CardinalWriteFn writeFn = nullptr;

        // The callback Cardinal uses to report errors.
        // When an error occurs, this will be called with the module name, line
        // number, and an error message. If this is `NULL`, Cardinal doesn't report any
        // errors.
        CardinalErrorFn errorFn = nullptr;

        // The number of bytes Cardinal will allocate before triggering the first garbage
        // collection.
        // If zero, defaults to 10MB.
        unsigned int initialHeapSize = 1024 * 1024 * 10;

        // After a collection occurs, the threshold for the next collection is
        // determined based on the number of bytes remaining in use. This allows Cardinal
        // to shrink its memory usage automatically after reclaiming a large amount
        // of memory.
        // This can be used to ensure that the heap does not get too small, which can
        // in turn lead to a large number of collections afterwards as the heap grows
        // back to a usable size.
        // If zero, defaults to 1MB.
        unsigned int minHeapSize = 1024 * 1024;

        // Cardinal will resize the heap automatically as the number of bytes
        // remaining in use after a collection changes. This number determines the
        // amount of additional memory Cardinal will use after a collection, as a
        // percentage of the current heap size.
        // For example, say that this is 50. After a garbage collection, when there
        // are 400 bytes of memory still in use, the next collection will be triggered
        // after a total of 600 bytes are allocated (including the 400 already in
        // use.)
        // Setting this to a smaller number wastes less memory, but triggers more
        // frequent garbage collections.
        // If zero, defaults to 50.
        int heapGrowthPercent = 50;

        // User-defined data associated with the VM.
        void* userData = nullptr;
    };

    /**********************************************************
     * FOREIGN INTERFACE 
     *      [SLOTS AND HANDLES]
     *      [CARDINAL VALUES]
     **********************************************************
    */

    // A handle to a Cardinal object.
    // This lets code outside of the VM hold a persistent reference to an object.
    // After a handle is acquired, and until it is released, this ensures the
    // garbage collector will not reclaim the object it references.
    struct CardinalHandle;

    // A Cardinal Value
    // This represents a basic value
    struct CardinalValue {
        CardinalHandle* obj;
        CardinalInterpreter* vm;

        // Releases the reference stored in [obj]. After calling this, [obj] can
        // no longer be used.
        void release();

        // Reads a boolean value.
        // It is an error to call this if the slot does not contain a boolean value.
        bool getBool();
        // Reads a byte array.
        // The memory for the returned string is owned by Cardinal. You can inspect it
        // while in your foreign method, but cannot keep a pointer to it after the
        // function returns, since the garbage collector may reclaim it.
        // Returns a pointer to the first byte of the array and fill [length] with the
        // number of bytes in the array.
        // It is an error to call this if the slot does not contain a string.
        const char* getBytes(int* length);
        // Reads a number from [slot].
        // It is an error to call this if the slot does not contain a number.
        double getNum();
        // Reads a foreign object from [slot] and returns a pointer to the foreign data
        // stored with it.
        // It is an error to call this if the slot does not contain an instance of a
        // foreign class.
        void* getForeign();

        // Stores a new empty list
        void makeList(int size);
        // Stores a new empty map
        void makeMap();
    };

    struct CardinalFunction : public CardinalValue {
        CardinalFunction(CardinalInterpreter* vm, CardinalHandle* val);

        // Calls [method], using the receiver and arguments previously set up on the
        // stack.
        // [method] must have been created by a call to [makeCallHandle]. The
        // arguments to the method must be already on the stack. The receiver should be
        // in slot 0 with the remaining arguments following it, in order. It is an
        // error if the number of arguments provided does not match the method's
        // signature.
        // After this returns, you can access the return value from slot 0 on the stack.
        LangResult call();

        // Push a value onto the stack
        void pushSlot(double param);
        void pushSlot(bool param);
        void pushSlot();
        void pushSlot(const char* param, int length=-1);
        void pushSlot(CardinalValue* param);

        // Get the result from a function call
        CardinalValue getResult();
        double getResultNum();
        bool getResultBool();
    };

    /**********************************************************
     * FOREIGN INTERFACE 
     *      [CALLING CARDINAL FROM C]
     **********************************************************
    */

    struct CardinalArguments;

    struct CardinalMethodHandler {
        CardinalInterpreter* vm;
        CardinalArguments* args;

        double getSlotNum(int slot);
        bool getSlotBool(int slot);
        CardinalValue getSlotValue(int slot);
        // TODO: add type function

        void setReturn(double val);
        void setReturn(bool val);
        void setReturn();
        void setReturn(const char* param, int length=-1);
        void setReturn(CardinalValue* param);

        void interpret(const char* sourcePath, const char* source);
        // TODO: add compile function

        // Creates a new instance of the foreign class stored in [classSlot] with [size]
        // bytes of raw storage and places the resulting object in [slot].
        // This does not invoke the foreign class's constructor on the new instance. If
        // you need that to happen, call the constructor from Cardinal, which will then
        // call the allocator foreign method. In there, call this to create the object
        // and then the constructor will be invoked when the allocator returns.
        // Returns a pointer to the foreign object's data.
        CardinalValue initForeign(int size);

        // Creates a handle that can be used to invoke a method with [signature] on
        // using a receiver and arguments that are set up on the stack.
        // This handle can be used repeatedly to directly invoke that method from C
        // code using [call].
        // When you are done with this handle, it must be released using
        // [releaseHandle].
        CardinalFunction createCallHandle(const char* signature);

        // Returns true if [module] has been imported/resolved before, false if not.
        bool hasModule(const char* module);

        // Looks up the top level variable with [name] in resolved [module],
        // returns false if not found. The module must be imported at the time,
        // use hasModule to ensure that before calling.
        bool hasVariable(const char* module, const char* name);

        // Looks up the top level variable with [name] in resolved [module]
        CardinalValue getVariable(const char* module, const char* name);
    };

    /**********************************************************
     * FOREIGN INTERFACE 
     *      [CALLING C FROM CARDINAL]
     *      [STORING C DATA]
     **********************************************************
    */

    // A function callable from Cardinal code, but implemented in C.
    typedef void (*CardinalForeignMethodFn)(CardinalMethodHandler* handle);

    // A finalizer function for freeing resources owned by an instance of a foreign
    // class. Unlike most foreign methods, finalizers do not have access to the VM
    // and should not interact with it since it's in the middle of a garbage
    // collection.
    typedef void (*CardinalFinalizerFn)(void* data);

    struct CardinalForeignClassMethods {
        // The callback invoked when the foreign object is created.
        // This must be provided.
        CardinalForeignMethodFn allocate;

        // The callback invoked when the garbage collector is about to collect a
        // foreign object's memory.
        // This may be `NULL` if the foreign class does not need to finalize.
        CardinalFinalizerFn finalize;
    };

    struct CardinalForeignInterface {
        CardinalInterpreter* vm;

        // Returns a pointer to a foreign method on [className] in [module] with
        // [signature].
        // Foreign Methods can be used to call C methods in Cardinal
        void foreignMethod(const char* module, const char* className, bool isStatic, 
                const char* signature, CardinalForeignMethodFn method);
        // Returns a pair of pointers to the foreign methods used to allocate and
        // finalize the data for instances of [className] in resolved [module].
        // Foreign Classes can be used to store C data in Cardinal
        void foreignClass(const char* module, const char* className, 
                CardinalForeignClassMethods methods);
    };

    /**********************************************************
     * VIRTUALMACHINE
     **********************************************************
    */

    class CardinalVM {
    public:
        CardinalVM();
        CardinalVM(CardinalConfiguration config);
        ~CardinalVM();

        static int getVersion();
        LangResult interpret(const char* sourcePath, const char* source);
        void collectGarbage();

        CardinalForeignInterface getForeignInterface();
    private: 
        CardinalInterpreter* vm;
    };

} // namespace Cardinal// END FILE "cardinal.h"
// BEGIN FILE "debug.h"

// BEGIN FILE "vm.h"

// BEGIN FILE "garbage.h"

// BEGIN FILE "value.h"

#include <cstring>

// BEGIN FILE "common.h"

// This header contains macros and defines used across the entire
// implementation. In particular, it contains "configuration" defines that
// control how everything works. Some of these are only used while hacking.
//
// This header is *not* intended to be included by code outside of this project
// itself.

#ifndef CRD_CUSTOM_TYPES
    // Pointer
    typedef unsigned long long uptr;
    // Unsigned int types.
    typedef unsigned char u8;
    typedef unsigned short u16;
    typedef unsigned int u32;
    typedef unsigned long long u64;

    // Signed int types.
    typedef signed char i8;
    typedef signed short i16;
    typedef signed int i32;
    typedef signed long long i64;

    // Floating point types
    typedef float f32;
    typedef double f64;

    // Boolean types
    typedef int b32;
    typedef char b8;
#endif

const int u32_max = (0xffffffff);
const int u8_max = (0xff);

/**********************************************************
 * CONFIGURATION
 **********************************************************
 */

#ifndef CRD_CODE
    #define CRD_CODE
#endif

// These flags let you control some details of the interpreter's implementation.
// Usually they trade-off a bit of portability for speed. They default to the
// most efficient behavior.

#define FILE_EXTENSION ".crd"

// If true, then the language uses a NaN-tagged double for its core value
// representation. Otherwise, it uses a larger more conventional struct. The
// former is significantly faster and more compact. The latter is useful for
// debugging and may be more portable.
//
// Defaults to on.
#ifndef NAN_TAGGING
    #define NAN_TAGGING 1
#endif

// If true, the VM's interpreter loop uses computed gotos. See this for more:
// http://gcc.gnu.org/onlinedocs/gcc-3.1.1/gcc/Labels-as-Values.html
// Enabling this speeds up the main dispatch loop a bit, but requires compiler
// support.
// see https://bullno1.com/blog/switched-goto for alternative
// Defaults to true on supported compilers.
#ifndef COMPUTED_GOTO
    #if defined(_MSC_VER) && !defined(__clang__)
        // No computed gotos in Visual Studio.
        #define COMPUTED_GOTO 0
    #else
        #define COMPUTED_GOTO 1
    #endif
#endif

// These flags are useful for debugging and hacking on the language itself. They are not
// intended to be used for production code. They default to off.

// Set this to true to print Stacktraces during runtime errors.
#define DEBUG_RUNTIME_ERROR_STACK_TRACE 1

// Set this to true to stress test the GC. It will perform a collection before
// every allocation. This is useful to ensure that memory is always correctly
// reachable.
#define DEBUG_GC_STRESS 0

// Set this to true to log memory operations as they occur.
#define DEBUG_TRACE_MEMORY 0

// Set this to true to log garbage collections as they occur.
#define DEBUG_TRACE_GC 0

// Set this to true to print out the compiled bytecode of each function.
#define DEBUG_DUMP_COMPILED_CODE 0

// Set this to trace each instruction as it's executed.
#define DEBUG_TRACE_INSTRUCTIONS 0

/**********************************************************
 * DEFINITIONS
 **********************************************************
 */

// The Microsoft compiler does not support the "inline" modifier when compiling
// as plain C.
#if defined(_MSC_VER) && !defined(__cplusplus)
    #define inline _inline
#endif

// This is used to clearly mark flexible-sized arrays that appear at the end of
// some dynamically-allocated structs, known as the "struct hack".
#if __STDC_VERSION__ >= 199901L
    // In C99, a flexible array member is just "[]".
    #define FLEXIBLE_ARRAY
#else
    // Elsewhere, use a zero-sized array. It's technically undefined behavior,
    // but works reliably in most known compilers.
    #define FLEXIBLE_ARRAY 0
#endif

// Assertions are used to validate program invariants. They indicate things the
// program expects to be true about its internal state during execution. If an
// assertion fails, there is a bug.
//
// Assertions add significant overhead, so are only enabled in debug builds.
#ifdef CRD_DEBUG_BUILD
    #include <cstdio>
    #define ASSERT(condition, message)                                 \
        do {                                                           \
            if (!(condition)) {                                        \
                fprintf(stderr, "[%s:%d] Assert failed in %s(): %s\n", \
                        __FILE__, __LINE__, __func__, message);        \
                abort();                                               \
            }                                                          \
        } while (false)

    // Indicates that we know execution should never reach this point in the
    // program. In debug mode, we assert this fact because it's a bug to get here.
    //
    // In release mode, we use compiler-specific built in functions to tell the
    // compiler the code can't be reached. This avoids "missing return" warnings
    // in some cases and also lets it perform some optimizations by assuming the
    // code is never reached.
    #define UNREACHABLE()                                                        \
        do {                                                                     \
            fprintf(stderr, "[%s:%d] This code should not be reached in %s()\n", \
                    __FILE__, __LINE__, __func__);                               \
            abort();                                                             \
        } while (false)
#else
#define ASSERT(condition, message) \
      do {                           \
      } while (false)
    // Tell the compiler that this part of the code will never be reached.
    #if defined(_MSC_VER)
        #define UNREACHABLE() __assume(0)
    #elif (__GNUC__ > 4 || (__GNUC__ == 4 && __GNUC_MINOR__ >= 5))
        #define UNREACHABLE() __builtin_unreachable()
    #else
        #define UNREACHABLE()
    #endif
#endif// END FILE "common.h"
// BEGIN FILE "utils.h"


namespace Cardinal {

// Reusable data structures and other utility functions.
struct ObjString;

class Utils {
public:
    // Returns the smallest power of two that is equal to or greater than [n].
    // From: http://graphics.stanford.edu/~seander/bithacks.html#RoundUpPowerOf2Float
    static int powerOf2Ceil(int n);
    // Validates that [value] is within `[0, count)`. Also allows
    // negative indices which map backwards from the end. Returns the valid positive
    // index value. If invalid, returns `UINT32_MAX`.
    static u32 validateIndex(u32 count, i64 value);
    // Returns `true` if [name] is a local variable name (starts with a lowercase
    // letter).
    static inline bool isLocalName(const char* name) {
        return name[0] >= 'a' && name[0] <= 'z';
    }
};

// We need buffers of a few different types. To avoid lots of casting between
// void* and back, we'll use the preprocessor as a poor man's generics and let
// it generate a few type-specific ones.
template <class T>
class Buffer {
public:
    T* data;
    int capacity;
    int count;

    void init() {
        this->data = nullptr;
        this->count = 0;
        this->capacity = 0;
    }

    void clear(CardinalInterpreter* vm) {
        cardinalRealloc(vm, this->data, 0, 0);
        this->init();
    }

    void fill(CardinalInterpreter* vm, T data, int count) {
        if (this->capacity < this->count + count) {
            int capacity = Utils::powerOf2Ceil(this->count + count);
            this->data = (T*) cardinalRealloc(vm, this->data, this->capacity * sizeof(T), capacity * sizeof(T));
            this->capacity = capacity;
        }
        for (int i = 0; i < count; i++) {
            this->data[this->count++] = data;
        }
    }

    void write(CardinalInterpreter* vm, T data) {
        this->fill(vm, data, 1);
    }
};

class SymbolTable : public Buffer<ObjString*> {
public:
    // Adds name to the symbol table. Returns the index of it in the table.
    int add(CardinalInterpreter* vm, const char* name, u32 length);
    // Adds name to the symbol table. Returns the index of it in the table. Will
    // use an existing symbol if already present.
    int ensure(CardinalInterpreter* vm, const char* name, u32 length);
    // Looks up name in the symbol table. Returns its index if found or -1 if not.
    int find(const char* name, u32 length) const;
    // blacken the elements in the symbol table.
    void blacken(CardinalInterpreter* vm);
};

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

}  // namespace Cardinal// END FILE "utils.h"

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

struct ObjClass;

// Base struct for all heap-allocated objects.
struct Obj {
    ObjType type;
    bool isDark;
    // The object's class.
    ObjClass* classObj;
    // The next object in the linked list of all currently allocated objects.
    Obj* next;

    void init(CardinalInterpreter* vm, ObjType type, ObjClass* classObj);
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

    // Interprets [value] as a [double].
    static inline double valueToNum(Value value) {
    #if NAN_TAGGING
        return ValueUtils::doubleFromBits(value);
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
#define AS_CSTRING(v) (AS_STRING(v)->value)               // const char*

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

// Creates a new string object from [text], which should be a bare C string
// literal. This determines the length of the string automatically at compile
// time based on the size of the character array (-1 for the terminating '\0').
#define CONST_STRING(vm, text) ObjString::create((vm), (text), sizeof(text) - 1)

/**********************************************************
 * OBJSTRING
 **********************************************************
*/

// A heap-allocated string object.
struct ObjString {
    Obj obj;
    // Number of bytes in the string, not including the null terminator.
    u32 length;
    // The hash value of the string's contents.
    u32 hash;
    // Inline array of the string's bytes followed by a null terminator.
    char value[FLEXIBLE_ARRAY];

    // Creates a new string object with a null-terminated buffer large enough to
    // hold a string of [length] but does not fill in the bytes.
    //
    // The caller is expected to fill in the buffer and then calculate the string's
    // hash.
    static ObjString* allocate(CardinalInterpreter* vm, size_t length);

    // Creates a new string object of [length] and copies [text] into it.
    //
    // [text] may be NULL if [length] is zero.
    static Value create(CardinalInterpreter* vm, const char* text, int length = -1);

    // Creates a new string object by taking a range of characters from [source].
    // The range starts at [start], contains [count] bytes, and increments by
    // [step].
    Value createFromRange(CardinalInterpreter* vm, int start, u32 count, int step);

    // Produces a string representation of [value].
    static Value createNum(CardinalInterpreter* vm, double value);

    // Creates a new formatted string from [format] and any additional arguments
    // used in the format string.
    //
    // This is a very restricted flavor of formatting, intended only for internal
    // use by the VM. Two formatting characters are supported, each of which reads
    // the next argument as a certain type:
    //
    // $ - A C string.
    // @ - A string object.
    static Value format(CardinalInterpreter* vm, const char* format, ...);

    // Creates a new string containing the UTF-8 encoding of [value].
    static Value createFromCodePoint(CardinalInterpreter* vm, int value);

    // Creates a new string from the integer representation of a byte
    static Value createFromByte(CardinalInterpreter* vm, u8 value);

    // Creates a new string containing the code point in [string] starting at byte
    // [index]. If [index] points into the middle of a UTF-8 sequence, returns an
    // empty string.
    Value createCodePointAt(CardinalInterpreter* vm, u32 index);

    // Search for the first occurence of [needle] within [haystack] and returns its
    // zero-based offset. Returns `UINT32_MAX` if [haystack] does not contain
    // [needle].
    u32 find(ObjString* needle, u32 startIndex);

    // Returns true if [a] and [b] represent the same string.
    inline bool equalsCString(const char* b, size_t length) {
        return this->length == length && memcmp(this->value, b, length) == 0;
    }

    // Calculates and stores the hash code for [string].
    void hashString();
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
struct ObjUpvalue {
    // The object header. Note that upvalues have this because they are garbage
    // collected, but they are not first class objects.
    Obj obj;
    // Pointer to the variable this upvalue is referencing.
    Value* value;
    // If the upvalue is closed (i.e. the local variable it was pointing to has
    // been popped off the stack) then the closed-over value will be hoisted out
    // of the stack into here. [value] will then be changed to point to this.
    Value closed;
    // Open upvalues are stored in a linked list by the fiber. This points to the
    // next upvalue in that list.
    ObjUpvalue* next;

    // Creates a new open upvalue pointing to [value] on the stack.
    static ObjUpvalue* create(CardinalInterpreter* vm, Value* value);
};

/**********************************************************
 * OBJFOREIGNCLASS
 **********************************************************
*/

struct ObjMap;

struct ObjForeignClass {
    Obj obj;
    CardinalForeignClassMethods classMethod;

    Buffer<CardinalForeignMethodFn> methods;
    Buffer<CardinalForeignMethodFn> staticMethods;

    static ObjForeignClass* create(CardinalInterpreter* vm);
    CardinalForeignMethodFn getMethod(bool isStatic, int symbol);
    void addMethod(CardinalInterpreter* vm, bool isStatic, int symbol, CardinalForeignMethodFn method);
};

/**********************************************************
 * OBJMODULE
 **********************************************************
*/

// A loaded module and the top-level variables it defines.
//
// While this is an Obj and is managed by the GC, it never appears as a
// first-class object.
struct ObjModule {
    Obj obj;
    // The currently defined top-level variables.
    Buffer<Value> variables;
    // Symbol table for the names of all module variables. Indexes here directly
    // correspond to entries in [variables].
    SymbolTable variableNames;
    // The name of the module.
    ObjString* name;
    // All the foreign methods mapping the className to 
    ObjMap* foreignCls;

    // Creates a new module.
    static ObjModule* create(CardinalInterpreter* vm, ObjString* name);

    // Returns the value of the module-level variable named [name] in the main
    // module.
    Value findVariable(CardinalInterpreter* vm, const char* name);

    // Adds a new implicitly declared top-level variable named [name] to [module]
    // based on a use site occurring on [line].
    //
    // Does not check to see if a variable with that name is already declared or
    // defined. Returns the symbol for the new variable or -2 if there are too many
    // variables defined.
    int declareVariable(CardinalInterpreter* vm, const char* name, size_t length, int line);

    // Adds a new top-level variable named [name] to [module], and optionally
    // populates line with the line of the implicit first use (line can be NULL).
    //
    // Returns the symbol for the new variable, -1 if a variable with the given name
    // is already defined, or -2 if there are too many variables defined.
    // Returns -3 if this is a top-level lowercase variable (localname) that was
    // used before being defined.
    int defineVariable(CardinalInterpreter* vm, const char* name, size_t length, Value value, int* line);

    void defineForeignClass(CardinalInterpreter* vm, const char* className, 
            CardinalForeignClassMethods methods);
        
    void defineForeignMethod(CardinalInterpreter* vm, const char* className, 
            int symbol, bool isStatic, CardinalForeignMethodFn method);
    
    ObjForeignClass* ensureForeignClass(CardinalInterpreter* vm, const char* className);
    
    ObjForeignClass* getForeignClass(CardinalInterpreter* vm, ObjString* className);

    // The maximum number of module-level variables that may be defined at one time.
    // This limitation comes from the 16 bits used for the arguments to
    // `CODE_LOAD_MODULE_VAR` and `CODE_STORE_MODULE_VAR`.
    const static int MAX_MODULE_VARS = 65536;
};

/**********************************************************
 * OBJFN
 **********************************************************
*/

// Stores debugging information for a function used for things like stack
// traces.
struct FnDebug {
    // The name of the function. Heap allocated and owned by the FnDebug.
    char* name;
    // An array of line numbers. There is one element in this array for each
    // bytecode in the function's bytecode array. The value of that element is
    // the line in the source code that generated that instruction.
    Buffer<int> sourceLines;
};

// A function object. It wraps and owns the bytecode and other debug information
// for a callable chunk of code.
//
// Function objects are not passed around and invoked directly. Instead, they
// are always referenced by an [ObjClosure] which is the real first-class
// representation of a function. This isn't strictly necessary if they function
// has no upvalues, but lets the rest of the VM assume all called objects will
// be closures.
struct ObjFn {
    Obj obj;
    Buffer<u8> code;
    Buffer<Value> constants;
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
    FnDebug* debug;

    // Creates a new empty function. Before being used, it must have code,
    // constants, etc. added to it.
    static ObjFn* create(CardinalInterpreter* vm, ObjModule* module, int maxSlots);

    void bindName(CardinalInterpreter* vm, const char* name, int length);
};

/**********************************************************
 * OBJCLOSURE
 **********************************************************
*/

// An instance of a first-class function and the environment it has closed over.
// Unlike [ObjFn], this has captured the upvalues that the function accesses.
struct ObjClosure {
    Obj obj;
    // The function that this closure is an instance of.
    ObjFn* fn;
    // The upvalues this function has closed over.
    ObjUpvalue* upvalues[FLEXIBLE_ARRAY];

    // Creates a new closure object that invokes [fn]. Allocates room for its
    // upvalues, but assumes outside code will populate it.
    static ObjClosure* create(CardinalInterpreter* vm, ObjFn* fn);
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

struct ObjFiber {
    Obj obj;
    // The stack of value slots. This is used for holding local variables and
    // temporaries while the fiber is executing. It is heap-allocated and grown
    // as needed.
    Value* stack;
    // A pointer to one past the top-most value on the stack.
    Value* stackTop;
    // The number of allocated slots in the stack array.
    int stackCapacity;
    // The stack of call frames. This is a dynamic array that grows as needed but
    // never shrinks.
    CallFrame* frames;
    // The number of frames currently in use in [frames].
    int numFrames;
    // The number of [frames] allocated.
    int frameCapacity;
    // Pointer to the first node in the linked list of open upvalues that are
    // pointing to values still on the stack. The head of the list will be the
    // upvalue closest to the top of the stack, and then the list works downwards.
    ObjUpvalue* openUpvalues;
    // The fiber that ran this one. If this fiber is yielded, control will resume
    // to this one. May be `NULL`.
    struct ObjFiber* caller;
    // If the fiber failed because of a runtime error, this will contain the
    // error object. Otherwise, it will be null.
    Value error;
    FiberState state;

    // Creates a new fiber object that will invoke [closure].
    static ObjFiber* create(CardinalInterpreter* vm, ObjClosure* closure);

    // Adds a new [CallFrame] to [fiber] invoking [closure] whose stack starts at
    // [stackStart].
    inline void appendCallFrame(CardinalInterpreter* vm, ObjClosure* closure, Value* stackStart) {
        // The caller should have ensured we already have enough capacity.
        ASSERT(this->frameCapacity > this->numFrames, "No memory for call frame.");

        CallFrame* frame = &this->frames[this->numFrames++];
        frame->stackStart = stackStart;
        frame->closure = closure;
        frame->ip = closure->fn->code.data;
    }

    // Ensures [fiber]'s stack has at least [needed] slots.
    void ensureStack(CardinalInterpreter* vm, int needed);

    // Captures the local variable [local] into an [Upvalue]. If that local is
    // already in an upvalue, the existing one will be used. (This is important to
    // ensure that multiple closures closing over the same variable actually see
    // the same variable.) Otherwise, it will create a new open upvalue and add it
    // the fiber's list of upvalues.
    ObjUpvalue* captureUpvalue(CardinalInterpreter* vm, Value* local);

    // Closes any open upvalues that have been created for stack slots at [last]
    // and above.
    void closeUpvalues(Value* last);

    inline bool hasError() const {
        return !IS_NULL(this->error);
    }

    inline void pushStack(Value val) {
        (*this->stackTop++ = val);
    }

    // The number of call frames initially allocated when a fiber is created. Making
    // this smaller makes fibers use less memory (at first) but spends more time
    // reallocating when the call stack grows.
    static const int INITIAL_CALL_FRAMES = 4;
};

/**********************************************************
 * METHOD
 **********************************************************
*/

class PrimitiveInterface;

enum class MethodType {
    // A primitive method implemented in C in the VM. Unlike foreign methods,
    // this can directly manipulate the fiber's stack.
    METHOD_PRIMITIVE,
    // A primitive that handles .call on Fn.
    METHOD_FUNCTION_CALL,
    // A externally-defined C method.
    METHOD_FOREIGN,
    // A normal user-defined method.
    METHOD_BLOCK,
    // No method for the given symbol.
    METHOD_NONE
};

// The type of a primitive function.
// Primitives are similar to foreign functions, but have more direct access to
// VM internals. It is passed the arguments in [args]. If it returns a value,
// it places it in `args[0]` and returns `true`. If it causes a runtime error
// or modifies the running fiber, it returns `false`.
// typedef bool (*Primitive)(CardinalInterpreter* vm, Value* args);
typedef Value (*Primitive)(PrimitiveInterface* vm, Value* args);

struct Method {
    MethodType type = MethodType::METHOD_NONE;
    // The method function itself. The [type] determines which field of the union
    // is used.
    union {
        Primitive primitive;
        CardinalForeignMethodFn foreign;
        ObjClosure* closure;
    } as;
};

/**********************************************************
 * OBJCLASS
 **********************************************************
*/

struct ObjClass {
    Obj obj;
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
    Buffer<Method> methods;
    // The name of the class.
    ObjString* name;
    // The ClassAttribute for the class, if any
    Value attributes;

    // Creates a new "raw" class. It has no metaclass or superclass whatsoever.
    // This is only used for bootstrapping the initial Object and Class classes,
    // which are a little special.
    static ObjClass* createSingleClass(CardinalInterpreter* vm, int numFields, ObjString* name);

    // Creates a new class object as well as its associated metaclass.
    static ObjClass* create(CardinalInterpreter* vm, ObjClass* superclass, int numFields, ObjString* name);

    // Makes [superclass] the superclass of [this], and causes subclass to
    // inherit its methods. This should be called before any methods are defined
    // on subclass.
    void bindSuperclass(CardinalInterpreter* vm, ObjClass* superclass);

    void bindMethod(CardinalInterpreter* vm, int symbol, Method method);

    // The maximum number of fields a class can have, including inherited fields.
    // This is explicit in the bytecode since `CODE_CLASS` and `CODE_SUBCLASS` take
    // a single byte for the number of fields. Note that it's 255 and not 256
    // because creating a class takes the *number* of fields, not the *highest
    // field index*.
    static const int MAX_FIELDS = 255;
};

/**********************************************************
 * OBJFOREIGN
 **********************************************************
*/

struct ObjForeign {
    Obj obj;
    u32 size;
    u8 data[FLEXIBLE_ARRAY];

    // Creates a new instance of the given [classObj].
    static ObjForeign* create(CardinalInterpreter* vm, ObjClass* classObj, size_t size);

    void freeForeign(CardinalInterpreter* vm);
};

/**********************************************************
 * OBJINSTANCE
 **********************************************************
*/

struct ObjInstance {
    Obj obj;
    Value fields[FLEXIBLE_ARRAY];

    // Creates a new instance of the given [classObj].
    static ObjInstance* create(CardinalInterpreter* vm, ObjClass* classObj);
};

/**********************************************************
 * OBJLIST
 **********************************************************
*/

struct ObjList {
    Obj obj;
    // The elements in the list.
    Buffer<Value> elements;

    // Creates a new list with [numElements] elements (which are left
    // uninitialized.)
    static ObjList* create(CardinalInterpreter* vm, u32 numElements);

    // Inserts [value] in [list] at [index], shifting down the other elements.
    void insert(CardinalInterpreter* vm, Value value, u32 index);

    // Removes and returns the item at [index] from [list].
    Value removeAt(CardinalInterpreter* vm, u32 index);

    // Searches for [value] in [list], returns the index or -1 if not found.
    int indexOf(CardinalInterpreter* vm, Value value);

    // The rate at which a collection's capacity grows when the size exceeds the
    // current capacity. The new capacity will be determined by *multiplying* the
    // old capacity by this. Growing geometrically is necessary to ensure that
    // adding to a collection has O(1) amortized complexity.
    static const int GROW_FACTOR = 2;
};

/**********************************************************
 * OBJMAP
 **********************************************************
*/

struct MapEntry {
    // The entry's key, or UNDEFINED_VAL if the entry is not in use.
    Value key;
    // The value associated with the key. If the key is UNDEFINED_VAL, this will
    // be false to indicate an open available entry or true to indicate a
    // tombstone -- an entry that was previously in use but was then deleted.
    Value value;
};

// A hash table mapping keys to values.
//
// We use something very simple: open addressing with linear probing. The hash
// table is an array of entries. Each entry is a key-value pair. If the key is
// the special UNDEFINED_VAL, it indicates no value is currently in that slot.
// Otherwise, it's a valid key, and the value is the value associated with it.
//
// When entries are added, the array is dynamically scaled by GROW_FACTOR to
// keep the number of filled slots under MAP_LOAD_PERCENT. Likewise, if the map
// gets empty enough, it will be resized to a smaller array. When this happens,
// all existing entries are rehashed and re-added to the new array.
//
// When an entry is removed, its slot is replaced with a "tombstone". This is an
// entry whose key is UNDEFINED_VAL and whose value is TRUE_VAL. When probing
// for a key, we will continue past tombstones, because the desired key may be
// found after them if the key that was removed was part of a prior collision.
// When the array gets resized, all tombstones are discarded.
struct ObjMap {
    Obj obj;
    // The number of entries allocated.
    u32 capacity;
    // The number of entries in the map.
    u32 count;
    // Pointer to a contiguous array of [capacity] entries.
    MapEntry* entries;

    // Creates a new empty map.
    static ObjMap* create(CardinalInterpreter* vm);

    // Validates that [arg] is a valid object for use as a map key. Returns true if
    // it is and returns false otherwise. Use validateKey usually, for a runtime error.
    // This separation exists to aid the API in surfacing errors to the developer as well.
    static inline bool isValidKey(Value arg) {
        return IS_BOOL(arg) || IS_CLASS(arg) || IS_NULL(arg) || IS_NUM(arg) || IS_RANGE(arg) || IS_STRING(arg);
    }

    // Looks up [key] in [map]. If found, returns the value. Otherwise, returns
    // `UNDEFINED_VAL`.
    Value get(Value key);

    // Associates [key] with [value] in [map].
    void set(CardinalInterpreter* vm, Value key, Value value);

    void clear(CardinalInterpreter* vm);

    // Removes [key] from [map], if present. Returns the value for the key if found
    // or `NULL_VAL` otherwise.
    Value removeKey(CardinalInterpreter* vm, Value key);

    // The rate at which a collection's capacity grows when the size exceeds the
    // current capacity. The new capacity will be determined by *multiplying* the
    // old capacity by this. Growing geometrically is necessary to ensure that
    // adding to a collection has O(1) amortized complexity.
    static const int GROW_FACTOR = 2;

    // The initial (and minimum) capacity of a non-empty list or map object.
    static const int MIN_CAPACITY = 16;

    // The maximum percentage of map entries that can be filled before the map is
    // grown. A lower load takes more memory but reduces collisions which makes
    // lookup faster.
    static const int MAP_LOAD_PERCENT = 75;

private:
    // Updates [map]'s entry array to [capacity].
    void resizeMap(CardinalInterpreter* vm, u32 capacity);

    // Inserts [key] and [value] in the array of [entries] with the given
    // [capacity].
    // Returns `true` if this is the first time [key] was added to the map.
    bool insertEntry(Value key, Value value);

    // Looks for an entry with [key] in an array of [capacity] [entries].
    //
    // If found, sets [result] to point to it and returns `true`. Otherwise,
    // returns `false` and points [result] to the entry where the key/value pair
    // should be inserted.
    bool findEntry(Value key, MapEntry** result);
};

/**********************************************************
 * OBJRANGE
 **********************************************************
*/

struct ObjRange {
    Obj obj;
    // The beginning of the range.
    double from;
    // The end of the range. May be greater or less than [from].
    double to;
    // True if [to] is included in the range.
    bool isInclusive;

    // Creates a new range from [from] to [to].
    static ObjRange* create(CardinalInterpreter* vm, double from, double to, bool isInclusive);
};

};  // namespace cardinal// END FILE "value.h"

namespace Cardinal {

struct CardinalInterpreter;

struct GarbageCollector {
    // The number of bytes that are known to be currently allocated. Includes all
    // memory that was proven live after the last GC, as well as any new bytes
    // that were allocated since then. Does *not* include bytes for objects that
    // were freed since the last GC.
    u64 bytesAllocated = 0;

    // The number of total allocated bytes that will trigger the next GC.
    u64 nextGC;

    // The first object in the linked list of all currently allocated objects.
    Obj* first = nullptr;

    // The "gray" set for the garbage collector. This is the stack of unprocessed
    // objects while a garbage collection pass is in process.
    Obj** gray;
    int grayCount = 0;
    int grayCapacity = 4;

    // After a collection occurs, the threshold for the next collection is
    // determined based on the number of bytes remaining in use. This allows us
    // to shrink its memory usage automatically after reclaiming a large amount
    // of memory.
    // This can be used to ensure that the heap does not get too small, which can
    // in turn lead to a large number of collections afterwards as the heap grows
    // back to a usable size.
    // If zero, defaults to 1MB.
    u64 minHeapSize;
    
    // We will resize the heap automatically as the number of bytes
    // remaining in use after a collection changes. This number determines the
    // amount of additional memory we will use after a collection, as a
    // percentage of the current heap size.
    // For example, say that this is 50. After a garbage collection, when there
    // are 400 bytes of memory still in use, the next collection will be triggered
    // after a total of 600 bytes are allocated (including the 400 already in
    // use.)
    // Setting this to a smaller number wastes less memory, but triggers more
    // frequent garbage collections.
    // If zero, defaults to 50.
    u64 heapGrowthPercent;

    void collectGarbage(CardinalInterpreter* vm);
    // Mark [obj] as reachable and still in use. This should only be called
    // during the sweep phase of a garbage collection.
    void grayObj(CardinalInterpreter* vm, Obj* obj);
    // Mark [value] as reachable and still in use. This should only be called
    // during the sweep phase of a garbage collection.
    void grayValue(CardinalInterpreter* vm, Value value);
    void freeAll(CardinalInterpreter* vm);
    // Reaches all of the heap-allocated objects in use by [compiler] (and all of
    // its parents) so that they are not collected by the GC.
    void markCompiler(CardinalInterpreter* vm);
private:
    void grayRootObjects(CardinalInterpreter* man);
    void whiteOrFreeObjects(CardinalInterpreter* man);

    // Mark the values in [buffer] as reachable and still in use. This should only
    // be called during the sweep phase of a garbage collection.
    void grayBuffer(CardinalInterpreter* vm, Buffer<Value>* buffer);
    // Processes every object in the gray stack until all reachable objects have
    // been marked. After that, all objects are either white (freeable) or black
    // (in use and fully traversed).
    void blackenObjects(CardinalInterpreter* vm);
    // Releases all memory owned by [obj], including [obj] itself.
    void freeObj(CardinalInterpreter* vm, Obj* obj);

    void blackenObject(CardinalInterpreter* vm, Obj* obj);
    void blackenUpvalue(CardinalInterpreter* vm, ObjUpvalue* upvalue);
    void blackenString(CardinalInterpreter* vm, ObjString* string);
    void blackenRange(CardinalInterpreter* vm, ObjRange* range);
    void blackenModule(CardinalInterpreter* vm, ObjModule* module);
    void blackenMap(CardinalInterpreter* vm, ObjMap* map);
    void blackenList(CardinalInterpreter* vm, ObjList* list);
    void blackenInstance(CardinalInterpreter* vm, ObjInstance* instance);
    void blackenForeign(CardinalInterpreter* vm, ObjForeign* foreign);
    void blackenFn(CardinalInterpreter* vm, ObjFn* fn);
    void blackenFiber(CardinalInterpreter* vm, ObjFiber* fiber);
    void blackenClosure(CardinalInterpreter* vm, ObjClosure* closure);
    void blackenClass(CardinalInterpreter* vm, ObjClass* classObj);
    void blackenForeignClass(CardinalInterpreter* vm, ObjForeignClass* classObj);
};

} // namespace Cardinal// END FILE "garbage.h"

namespace Cardinal {

typedef enum {
    #define OPCODE(name, _, __) CODE_##name,
// BEGIN FILE "opcodes.h"
// This defines the bytecode instructions used by the VM. It does so by invoking
// an OPCODE() macro which is expected to be defined at the point that this is
// included. (See: http://en.wikipedia.org/wiki/X_Macro for more.)
//
// The first argument is the name of the opcode. The second is its "stack
// effect" -- the amount that the op code changes the size of the stack. A
// stack effect of 1 means it pushes a value and the stack grows one larger.
// -2 means it pops two values, etc.
//
// Note that the order of instructions here affects the order of the dispatch
// table in the VM's interpreter loop. That in turn affects caching which
// affects overall performance. Take care to run benchmarks if you change the
// order here.

// Load the constant at index [arg].
OPCODE(CONSTANT, 1, 2)

// Push null onto the stack.
OPCODE(NULL, 1, 0)

// Push false onto the stack.
OPCODE(FALSE, 1, 0)

// Push true onto the stack.
OPCODE(TRUE, 1, 0)

// Pushes the value in the given local slot.
OPCODE(LOAD_LOCAL_0, 1, 0)
OPCODE(LOAD_LOCAL_1, 1, 0)
OPCODE(LOAD_LOCAL_2, 1, 0)
OPCODE(LOAD_LOCAL_3, 1, 0)
OPCODE(LOAD_LOCAL_4, 1, 0)
OPCODE(LOAD_LOCAL_5, 1, 0)
OPCODE(LOAD_LOCAL_6, 1, 0)
OPCODE(LOAD_LOCAL_7, 1, 0)
OPCODE(LOAD_LOCAL_8, 1, 0)

// Note: The compiler assumes the following _STORE instructions always
// immediately follow their corresponding _LOAD ones.

// Pushes the value in local slot [arg].
OPCODE(LOAD_LOCAL, 1, 1)

// Stores the top of stack in local slot [arg]. Does not pop it.
OPCODE(STORE_LOCAL, 0, 1)

// Pushes the value in upvalue [arg].
OPCODE(LOAD_UPVALUE, 1, 1)

// Stores the top of stack in upvalue [arg]. Does not pop it.
OPCODE(STORE_UPVALUE, 0, 1)

// Pushes the value of the top-level variable in slot [arg].
OPCODE(LOAD_MODULE_VAR, 1, 2)

// Stores the top of stack in top-level variable slot [arg]. Does not pop it.
OPCODE(STORE_MODULE_VAR, 0, 2)

// Pushes the value of the field in slot [arg] of the receiver of the current
// function. This is used for regular field accesses on "this" directly in
// methods. This instruction is faster than the more general CODE_LOAD_FIELD
// instruction.
OPCODE(LOAD_FIELD_THIS, 1, 1)

// Stores the top of the stack in field slot [arg] in the receiver of the
// current value. Does not pop the value. This instruction is faster than the
// more general CODE_LOAD_FIELD instruction.
OPCODE(STORE_FIELD_THIS, 0, 1)

// Pops an instance and pushes the value of the field in slot [arg] of it.
OPCODE(LOAD_FIELD, 0, 1)

// Pops an instance and stores the subsequent top of stack in field slot
// [arg] in it. Does not pop the value.
OPCODE(STORE_FIELD, -1, 1)

// Pop and discard the top of stack.
OPCODE(POP, -1, 0)

// Invoke the method with symbol [arg]. The number indicates the number of
// arguments (not including the receiver).
OPCODE(CALL_0, 0, 2)
OPCODE(CALL_1, -1, 2)
OPCODE(CALL_2, -2, 2)
OPCODE(CALL_3, -3, 2)
OPCODE(CALL_4, -4, 2)
OPCODE(CALL_5, -5, 2)
OPCODE(CALL_6, -6, 2)
OPCODE(CALL_7, -7, 2)
OPCODE(CALL_8, -8, 2)
OPCODE(CALL_9, -9, 2)
OPCODE(CALL_10, -10, 2)
OPCODE(CALL_11, -11, 2)
OPCODE(CALL_12, -12, 2)
OPCODE(CALL_13, -13, 2)
OPCODE(CALL_14, -14, 2)
OPCODE(CALL_15, -15, 2)
OPCODE(CALL_16, -16, 2)

// Invoke a superclass method with symbol [arg]. The number indicates the
// number of arguments (not including the receiver).
OPCODE(SUPER_0, 0, 4)
OPCODE(SUPER_1, -1, 4)
OPCODE(SUPER_2, -2, 4)
OPCODE(SUPER_3, -3, 4)
OPCODE(SUPER_4, -4, 4)
OPCODE(SUPER_5, -5, 4)
OPCODE(SUPER_6, -6, 4)
OPCODE(SUPER_7, -7, 4)
OPCODE(SUPER_8, -8, 4)
OPCODE(SUPER_9, -9, 4)
OPCODE(SUPER_10, -10, 4)
OPCODE(SUPER_11, -11, 4)
OPCODE(SUPER_12, -12, 4)
OPCODE(SUPER_13, -13, 4)
OPCODE(SUPER_14, -14, 4)
OPCODE(SUPER_15, -15, 4)
OPCODE(SUPER_16, -16, 4)

// Jump the instruction pointer [arg] forward.
OPCODE(JUMP, 0, 2)

// Jump the instruction pointer [arg] backward.
OPCODE(LOOP, 0, 2)

// Pop and if not truthy then jump the instruction pointer [arg] forward.
OPCODE(JUMP_IF, -1, 2)

// If the top of the stack is false, jump [arg] forward. Otherwise, pop and
// continue.
OPCODE(AND, -1, 2)

// If the top of the stack is non-false, jump [arg] forward. Otherwise, pop
// and continue.
OPCODE(OR, -1, 2)

// Close the upvalue for the local on the top of the stack, then pop it.
OPCODE(CLOSE_UPVALUE, -1, 0)

// Exit from the current function and return the value on the top of the
// stack.
OPCODE(RETURN, 0, 0)

// Creates a closure for the function stored at [arg] in the constant table.
// Following the function argument is a number of arguments, two for each
// upvalue. The first is true if the variable being captured is a local (as
// opposed to an upvalue), and the second is the index of the local or
// upvalue being captured.
//
// Pushes the created closure.
OPCODE(CLOSURE, 1, -1)

// Creates a new instance of a class.
// Assumes the class object is in slot zero, and replaces it with the new
// uninitialized instance of that class. This opcode is only emitted by the
// compiler-generated constructor metaclass methods.
OPCODE(CONSTRUCT, 0, 0)

// Creates a new instance of a foreign class.
// Assumes the class object is in slot zero, and replaces it with the new
// uninitialized instance of that class. This opcode is only emitted by the
// compiler-generated constructor metaclass methods.
OPCODE(FOREIGN_CONSTRUCT, 0, 0)

// Creates a class. Top of stack is the superclass. Below that is a string for
// the name of the class. Byte [arg] is the number of fields in the class.
OPCODE(CLASS, -1, 1)

// Ends a class. 
// Atm the stack contains the class and the ClassAttributes (or null).
OPCODE(END_CLASS, -2, 0)

// Creates a foreign class. Top of stack is the superclass. Below that is a
// string for the name of the class.
OPCODE(FOREIGN_CLASS, -1, 0)

// Define a method for symbol [arg]. The class receiving the method is popped
// off the stack, then the function defining the body is popped.
//
// If a foreign method is being defined, the "function" will be a string
// identifying the foreign method. Otherwise, it will be a function or
// closure.
OPCODE(METHOD_INSTANCE, -2, 2)

// Define a method for symbol [arg]. The class whose metaclass will receive
// the method is popped off the stack, then the function defining the body is
// popped.
// If a foreign method is being defined, the "function" will be a string
// identifying the foreign method. Otherwise, it will be a function or
// closure.
OPCODE(METHOD_STATIC, -2, 2)

// This is executed at the end of the module's body. Pushes NULL onto the stack
// as the "return value" of the import statement and stores the module as the
// most recently imported one.
OPCODE(END_MODULE, 1, 0)

// Import a module whose name is the string stored at [arg] in the constant
// table.
// Pushes null onto the stack so that the fiber for the imported module can
// replace that with a dummy value when it returns. (Fibers always return a
// value when resuming a caller.)
OPCODE(IMPORT_MODULE, 1, 2)

// Import a variable from the most recently imported module. The name of the
// variable to import is at [arg] in the constant table. Pushes the loaded
// variable's value.
OPCODE(IMPORT_VARIABLE, 1, 2)

// This pseudo-instruction indicates the end of the bytecode. It should
// always be preceded by a `CODE_RETURN`, so is never actually executed.
OPCODE(END, 0, 0)
// END FILE "opcodes.h"
    #undef OPCODE
} Code;

// A handle to a value, basically just a linked list of extra GC roots.
// Note that even non-heap-allocated values can be stored here.
struct CardinalHandle {
    Value value;
    CardinalHandle* prev;
    CardinalHandle* next;
};

struct CardinalArguments {
    Value* args;
    int numargs;
};

class Compiler;

struct CardinalInterpreter {
    static const int VERSION_MAJOR = 0;
    static const int VERSION_MINOR = 0;
    static const int VERSION_PATCH = 0;
    static const int VERSION = (VERSION_MAJOR * 1000000 + VERSION_MINOR * 1000 + VERSION_PATCH);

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

    // The fiber that is currently running.
    ObjFiber* fiber = nullptr;

    // The loaded modules. Each key is an ObjString (except for the main module,
    // whose key is null) for the module's name and the value is the ObjModule
    // for the module.
    ObjMap* modules = nullptr;

    // The most recently imported module. More specifically, the module whose
    // code has most recently finished executing.
    //
    // Not treated like a GC root since the module is already in [modules].
    ObjModule* lastModule = nullptr;

    // Memory management data:
    GarbageCollector gc;

    // Compiler and debugger data:

    // The compiler that is currently compiling code. This is used so that heap
    // allocated objects used by the compiler can be found if a GC is kicked off
    // in the middle of a compile.
    Compiler* compiler = nullptr;

    // There is a single global symbol table for all method names on all classes.
    // Method calls are dispatched directly by index in this table.
    SymbolTable methodNames;

    // The maximum number of temporary objects that can be made visible to the GC
    // at one time.
    static const int MAX_TEMP_ROOTS = 8;
    // The list of temporary roots. This is for temporary or new objects that are
    // not otherwise reachable but should not be collected.
    // They are organized as a stack of pointers stored in this array. This
    // implies that temporary roots need to have stack semantics: only the most
    // recently pushed object can be released.
    Obj* tempRoots[CardinalInterpreter::MAX_TEMP_ROOTS];
    int numTempRoots = 0;

    // Pointer to the first node in the linked list of active handles or NULL if
    // there are none.
    CardinalHandle* handles = nullptr;

    // Config of the Virtual Machine
    CardinalConfiguration config;
    bool allocModuleLoader = false;

    LangResult interpret(const char* module, const char* source);

    // Marks [obj] as a GC root so that it doesn't get collected.
    void pushRoot(Obj* obj);
    // Removes the most recently pushed temporary root.
    void popRoot();

    // The main bytecode interpreter loop. This is where the magic happens. It is
    // also, as you can imagine, highly performance critical.
    LangResult runInterpreter(ObjFiber* fiber);

    // Compile [source] in the context of [module] and wrap in a fiber that can
    // execute it.
    // Returns NULL if a compile error occurred.
    ObjClosure* compileSource(const char* module, const char* source, 
                                bool isExpression, bool printErrors);

    CardinalHandle* makeHandle(Value value);

    ObjModule* makeModule(Value name);

    // A generic allocation function that handles all explicit memory management.
    // It's used like so:
    //
    // - To allocate new memory, [memory] is NULL and [oldSize] is zero. It should
    //   return the allocated memory or NULL on failure.
    //
    // - To attempt to grow an existing allocation, [memory] is the memory,
    //   [oldSize] is its previous size, and [newSize] is the desired size.
    //   It should return [memory] if it was able to grow it in place, or a new
    //   pointer if it had to move it.
    //
    // - To shrink memory, [memory], [oldSize], and [newSize] are the same as above
    //   but it will always return [memory].
    //
    // - To free memory, [memory] will be the memory to free and [newSize] and
    //   [oldSize] will be zero. It should return NULL.
    void* reallocate(void* memory, size_t oldSize, size_t newSize);

    template <class T>
    T* allocate() { return (T*) this->reallocate(nullptr, 0, sizeof(T)); }

    template <class T, class A>
    T* allocateFlex(u32 count) { return (T*) this->reallocate(nullptr, 0, sizeof(T) + sizeof(A) * count); }

    template <class T>
    T* allocateArray(u32 count) { return (T*) this->reallocate(nullptr, 0, sizeof(T) * count); }

    template <class T>
    T* deallocate(T* pointer) { return (T*) this->reallocate(pointer, 0, 0); }
public:
    // Compile [source] in the context of [module] and wrap in a fiber that can execute it.
    // Returns NULL if a compile error occurred.
    ObjClosure* compileInModule(Value name, const char* source, bool isExpression, bool printErrors);
    
    // Looks up the previously loaded module with [name].
    // Returns `NULL` if no module with that name has been loaded.
    ObjModule* getModule(Value name);
    
    // Handles the current fiber having aborted because of an error.
    // Walks the call chain of fibers, aborting each one until it hits a fiber that
    // handles the error. If none do, tells the VM to stop.
    void runtimeError();

    // Defines [methodValue] as a method on [classObj].
    // Handles both foreign methods where [methodValue] is a string containing the
    // method's signature and methods where [methodValue] is a function.
    // Aborts the current fiber if the method is a foreign method that could not be
    // found.
    void bindMethod(int methodType, int symbol, ObjModule* module, ObjClass* classObj, Value methodValue);

    // Verifies that [superclassValue] is a valid object to inherit from. That
    // means it must be a class and cannot be the class of any built-in type.
    // Also validates that it doesn't result in a class with too many fields and
    // the other limitations foreign classes have.
    // If successful, returns `null`. Otherwise, returns a string for the runtime
    // error message.
    Value validateSuperclass(Value name, Value superclassValue, int numFields);

    void bindForeignClass(ObjClass* classObj, ObjModule* module);

    // Creates a new class.
    // If [numFields] is -1, the class is a foreign class. The name and superclass
    // should be on top of the fiber's stack. After calling this, the top of the
    // stack will contain the new class.
    // Aborts the current fiber if an error occurs.
    void createClass(int numFields, ObjModule* module);

    void createForeign(Value* stack);

    // Let the host resolve an imported module name if it wants to.
    Value resolveModule(Value name);
    Value importModule(Value name);

    ObjFiber* createFunctionCall(const char* signature);

    // Pushes [closure] onto [fiber]'s callstack to invoke it. Expects [numArgs]
    // arguments (including the receiver) to be on the top of the stack already.
    inline void callFunction(ObjFiber* fiber,
                            ObjClosure* closure, int numArgs) {
        // Grow the call frame array if needed.
        if (fiber->numFrames + 1 > fiber->frameCapacity) {
            int max = fiber->frameCapacity * 2;
            fiber->frames = (CallFrame*)this->reallocate(fiber->frames,
                                                    sizeof(CallFrame) * fiber->frameCapacity, sizeof(CallFrame) * max);
            fiber->frameCapacity = max;
        }
        // Grow the stack if needed.
        int stackSize = (int)(fiber->stackTop - fiber->stack);
        int needed = stackSize + closure->fn->maxSlots;
        fiber->ensureStack(this, needed);
        fiber->appendCallFrame(this, closure, fiber->stackTop - numArgs);
    }

    // Returns the class of [value].
    // Defined here instead of in value.h because it's critical that this be
    // inlined. That means it must be defined in the header, but the value.h
    // header doesn't have a full definitely of CardinalInterpreter yet.
    inline ObjClass* getClass(Value value) {
        if (IS_NUM(value)) return this->numClass;
        if (IS_OBJ(value)) return AS_OBJ(value)->classObj;
    #if NAN_TAGGING
        switch (GET_TAG(value)) {
            case TAG_FALSE:
                return this->boolClass;
                break;
            case TAG_NAN:
                return this->numClass;
                break;
            case TAG_NULL:
                return this->nullClass;
                break;
            case TAG_TRUE:
                return this->boolClass;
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
    
    inline bool isFalsyValue(Value value) {
        return IS_FALSE(value) || IS_NULL(value);
    }
};

class PrimitiveInterface {
public:
    PrimitiveInterface(CardinalInterpreter* vm) : vm(vm) {}
    Value setError(const char* msg) {
        this->vm->fiber->error = ObjString::create(this->vm, msg, strlen(msg));
        this->status = false;
        return NULL_VAL;
    }
    template<typename... Args>
    Value setErrorFormat(Args... args) {
        this->vm->fiber->error = ObjString::format(this->vm, args...);
        this->status = false;
        return NULL_VAL;
    }
    bool hasError() { return this->status; }
    ObjClass* getClass(Value val) { return this->vm->getClass(val); }

    CardinalInterpreter* vm = nullptr;
    CardinalWriteFn writeFn = nullptr;
    bool status = true;
};

extern void* cardinalRealloc(CardinalInterpreter* vm, void* memory, u32 oldSize, u32 newSize);

} // namespace Cardinal// END FILE "vm.h"

namespace Cardinal {

// The "dump" functions are used for debugging. Normal code paths
// will not call them unless one of the various DEBUG_ flags is enabled.
class Debug {
public:
    // Prints the stack trace for the current fiber.
    // Used when a fiber throws a runtime error which is not caught.
    static void debugPrintStackTrace(CardinalInterpreter* vm);
    // Prints a representation of [object] to stdout.
    static void dumpObject(Obj* obj);
    // Prints a representation of [value] to stdout.
    static void dumpValue(Value value);
    // Prints a representation of the bytecode for [fn] at instruction [i].
    static int dumpInstruction(CardinalInterpreter* vm, ObjFn* fn, int i, int* lastLine = nullptr);
    // Prints the disassembled code for [fn] to stdout.
    static void dumpCode(CardinalInterpreter* vm, ObjFn* fn);
    // Prints the contents of the current stack for [fiber] to stdout.
    static void dumpStack(ObjFiber* fiber);
};

} // namespace Cardinal// END FILE "debug.h"
// BEGIN FILE "core_bool.cpp"
// BEGIN FILE "base.h"


namespace Cardinal {
struct primitiveMap {
    const char* name;
    Primitive prim;
};

struct primitiveFuncList {
    int length;
    primitiveMap* list;
};

class CoreInterface {
public:
    CoreInterface(CardinalInterpreter* vm);

    ObjClass* setupBaseClass(const char* name, primitiveFuncList funcs, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs);
    void registerPrimitiveFunc(ObjClass* cls, const char* name, Primitive func, MethodType type = MethodType::METHOD_PRIMITIVE);  
    ObjClass* defineClass(const char* name);
    ObjClass* defineFullClass(ObjClass* cls, const char* name);

    CardinalInterpreter* vm;
    ObjModule* coreModule;
    primitiveFuncList empty = {0, nullptr};
};

extern void initialize_core_bool(CoreInterface* core);
extern void initialize_core_fiber(CoreInterface* core);
extern void initialize_core_fn(CoreInterface* core);
extern void initialize_core_null(CoreInterface* core);
extern void initialize_core_num(CoreInterface* core);
extern void initialize_core_string(CoreInterface* core);
extern void initialize_core_list(CoreInterface* core);
extern void initialize_core_map(CoreInterface* core);
extern void initialize_core_range(CoreInterface* core);
extern void initialize_core_system(CoreInterface* core);
extern void initialize_core_meta(CoreInterface* core);
} // namespace Cardinal// END FILE "base.h"

// BEGIN FILE "validation.h"


namespace Cardinal {

class Validation {
public:
    static u32 validateIndexValue(PrimitiveInterface* vm, u32 count, double value, const char* argName);
                    
    // Validates that the given [arg] is a function. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateFn(PrimitiveInterface* vm, Value arg, const char* argName);

    // Validates that the given [arg] is a Num. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateNum(PrimitiveInterface* vm, Value arg, const char* argName);

    // Validates that the given [arg] is a Bool. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateBool(PrimitiveInterface* vm, Value arg, const char* argName);

    // Validates that [value] is an integer. Returns true if it is. If not, reports
    // an error and returns false.
    static bool validateIntValue(PrimitiveInterface* vm, double value, const char* argName);

    // Validates that the given [arg] is an integer. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateInt(PrimitiveInterface* vm, Value arg, const char* argName);

    // Validates that [arg] is a valid object for use as a map key. Returns true if
    // it is. If not, reports an error and returns false.
    static bool validateKey(PrimitiveInterface* vm, Value arg);

    // Validates that the argument at [argIndex] is an integer within `[0, count)`.
    // Also allows negative indices which map backwards from the end. Returns the
    // valid positive index value. If invalid, reports an error and returns
    // `UINT32_MAX`.
    static u32 validateIndex(PrimitiveInterface* vm, Value arg, u32 count,
                    const char* argName);

    // Validates that the given [arg] is a String. Returns true if it is. If not,
    // reports an error and returns false.
    static bool validateString(PrimitiveInterface* vm, Value arg, const char* argName);

    // Given a [range] and the [length] of the object being operated on, determines
    // the series of elements that should be chosen from the underlying object.
    // Handles ranges that count backwards from the end as well as negative ranges.
    //
    // Returns the index from which the range should start or `UINT32_MAX` if the
    // range is invalid. After calling, [length] will be updated with the number of
    // elements in the resulting sequence. [step] will be direction that the range
    // is going: `1` if the range is increasing from the start index or `-1` if the
    // range is decreasing.
    static u32 calculateRange(PrimitiveInterface* vm, ObjRange* range, u32* length,
                    int* step);
};

} // namespace Cardinal// END FILE "validation.h"

namespace Cardinal {
CRD_CODE primitiveMap boolMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(!AS_BOOL(args[0]));
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (AS_BOOL(args[0])) {
            return CONST_STRING(meth->vm, "true");
        } else {
            return CONST_STRING(meth->vm, "false");
        }
    }}};

CRD_CODE primitiveFuncList boolMethodList = {
    sizeof(boolMethods) / sizeof(boolMethods[0]),
    boolMethods};


CRD_CODE extern void initialize_core_bool(CoreInterface* core) {
    core->vm->boolClass = core->setupBaseClass("Bool", boolMethodList, core->empty, core->empty);
}
}  // namespace Cardinal// END FILE "core_bool.cpp"
// BEGIN FILE "core_fiber.cpp"


namespace Cardinal {
// Transfer execution to [fiber] coming from the current fiber whose stack has
// [args].
//
// [isCall] is true if [fiber] is being called and not transferred.
//
// [hasValue] is true if a value in [args] is being passed to the new fiber.
// Otherwise, `null` is implicitly being passed.
static Value runFiber(PrimitiveInterface* vm, ObjFiber* fiber, Value* args, bool isCall,
                    bool hasValue, const char* verb) {
    if (fiber->hasError()) {
        return vm->setErrorFormat("Cannot $ an aborted fiber.", verb);
    }
    if (isCall) {
        // You can't call a called fiber, but you can transfer directly to it,
        // which is why this check is gated on `isCall`. This way, after resuming a
        // suspended fiber, it will run and then return to the fiber that called it
        // and so on.
        if (fiber->caller != NULL) return vm->setError("Fiber has already been called.");
        if (fiber->state == FiberState::FIBER_ROOT) return vm->setError("Cannot call root fiber.");
        // Remember who ran it.
        fiber->caller = vm->vm->fiber;
    }
    if (fiber->numFrames == 0) {
        return vm->setErrorFormat("Cannot $ a finished fiber.", verb);
    }
    // When the calling fiber resumes, we'll store the result of the call in its
    // stack. If the call has two arguments (the fiber and the value), we only
    // need one slot for the result, so discard the other slot now.
    if (hasValue) vm->vm->fiber->stackTop--;
    if (fiber->numFrames == 1 &&
        fiber->frames[0].ip == fiber->frames[0].closure->fn->code.data) {
        // The fiber is being started for the first time. If its function takes a
        // parameter, bind an argument to it.
        if (fiber->frames[0].closure->fn->arity == 1) {
            fiber->stackTop[0] = hasValue ? args[1] : NULL_VAL;
            fiber->stackTop++;
        }
    } else {
        // The fiber is being resumed, make yield() or transfer() return the result.
        fiber->stackTop[-1] = hasValue ? args[1] : NULL_VAL;
    }
    vm->vm->fiber = fiber;
    vm->status = false;
    return hasValue ? args[1] : NULL_VAL;
}

CRD_CODE primitiveMap fiberMetaMethods[] = {
    {"new(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return NULL_VAL;
        ObjClosure* closure = AS_CLOSURE(args[1]);
        if (closure->fn->arity > 1) {
            return meth->setError("Function cannot take more than one parameter.");
        }
        return OBJ_VAL(ObjFiber::create(meth->vm, closure));
    }},
    {"abort(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        meth->vm->fiber->error = args[1];
        meth->status = IS_NULL(args[1]);
        // If the error is explicitly null, it's not really an abort.
        return args[1];
    }},
    {"suspend()", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Switching to a null fiber tells the interpreter to stop and exit.
        meth->vm->fiber = nullptr;
        meth->status = false;
        return NULL_VAL;
    }},
    {"current", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(meth->vm->fiber);
    }},
    {"yield()", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* current = meth->vm->fiber;
        meth->vm->fiber = current->caller;
        // Unhook this fiber from the one that called it.
        current->caller = NULL;
        current->state = FiberState::FIBER_OTHER;
        if (meth->vm->fiber != NULL) {
            // Make the caller's run method return null.
            meth->vm->fiber->stackTop[-1] = NULL_VAL;
        }
        meth->status = false;
        return NULL_VAL;
    }},
    {"yield(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* current = meth->vm->fiber;
        meth->vm->fiber = current->caller;
        // Unhook this fiber from the one that called it.
        current->caller = NULL;
        current->state = FiberState::FIBER_OTHER;
        if (meth->vm->fiber != NULL) {
            // Make the caller's run method return the argument passed to yield.
            meth->vm->fiber->stackTop[-1] = args[1];
            // When the yielding fiber resumes, we'll store the result of the yield
            // call in its stack. Since Fiber.yield(value) has two arguments (the Fiber
            // class and the value) and we only need one slot for the result, discard
            // the other slot now.
            current->stackTop--;
        }
        meth->status = false;
        return NULL_VAL;
    }}};

CRD_CODE primitiveMap fiberMethods[] = {
    {"call()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, true, false, "call");
    }},
    {"call(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, true, true, "call");
    }},
    {"error", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (AS_FIBER(args[0])->error);
    }},
    {"isDone", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjFiber* runFiber = AS_FIBER(args[0]);
        return BOOL_VAL(runFiber->numFrames == 0 || runFiber->hasError());
    }},
    {"transfer()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, false, false, "transfer to");
    }},
    {"transfer(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        return runFiber(meth, AS_FIBER(args[0]), args, false, true, "transfer to");
    }},
    {"transferError(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, AS_FIBER(args[0]), args, false, true, "transfer to");
        meth->vm->fiber->error = args[1];
        meth->status = false;
        return NULL_VAL;
    }},
    {"try()", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, AS_FIBER(args[0]), args, true, false, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->vm->fiber->hasError()) meth->vm->fiber->state = FiberState::FIBER_TRY;
        meth->status = false;
        return NULL_VAL;
    }},
    {"try(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        runFiber(meth, AS_FIBER(args[0]), args, true, true, "try");
        // If we're switching to a valid fiber to try, remember that we're trying it.
        if (!meth->vm->fiber->hasError()) meth->vm->fiber->state = FiberState::FIBER_TRY;
        meth->status = false;
        return NULL_VAL;
    }}};

CRD_CODE primitiveFuncList fiberFuncs = {
    sizeof(fiberMethods) / sizeof(fiberMethods[0]),
    fiberMethods};

CRD_CODE primitiveFuncList fiberMetaFuncs = {
    sizeof(fiberMetaMethods) / sizeof(fiberMetaMethods[0]),
    fiberMetaMethods};

CRD_CODE extern void initialize_core_fiber(CoreInterface* core) {
    core->vm->fiberClass = core->setupBaseClass("Fiber", fiberFuncs, fiberMetaFuncs, core->empty);
}

} // namespace Cardinal// END FILE "core_fiber.cpp"
// BEGIN FILE "validation.cpp"
#include <cmath>


namespace Cardinal {

/**********************************************************
 * VALIDATION
 **********************************************************
 */

// Validates that [value] is an integer within `[0, count)`. Also allows
// negative indices which map backwards from the end. Returns the valid positive
// index value. If invalid, reports an error and returns `u32_max`.
CRD_CODE u32 Validation::validateIndexValue(PrimitiveInterface* vm, u32 count, 
                                double value, const char* argName) {
    if (!Validation::validateIntValue(vm, value, argName)) return u32_max;
    // Negative indices count from the end.
    if (value < 0) value = count + value;
    // Check bounds.
    if (value >= 0 && value < count) return (u32)value;
    vm->setErrorFormat("$ out of bounds.", argName);
    return u32_max;
}

CRD_CODE bool Validation::validateFn(PrimitiveInterface* vm, Value arg, const char* argName) {
    if (IS_CLOSURE(arg)) return true;
    vm->setErrorFormat("$ must be a function.", argName);
    return false;
}

CRD_CODE bool Validation::validateNum(PrimitiveInterface* vm, Value arg, const char* argName) {
    if (IS_NUM(arg)) return true;
    vm->setErrorFormat("$ must be a number.", argName);
    return false;
}

CRD_CODE bool Validation::validateBool(PrimitiveInterface* vm, Value arg, const char* argName) {
    if (IS_BOOL(arg)) return true;
    vm->setErrorFormat("$ must be a bool.", argName);
    return false;
}

CRD_CODE bool Validation::validateIntValue(PrimitiveInterface* vm, double value, const char* argName) {
    if (trunc(value) == value) return true;
    vm->setErrorFormat("$ must be an integer.", argName);
    return false;
}

CRD_CODE bool Validation::validateInt(PrimitiveInterface* meth, Value arg, const char* argName) {
    // Make sure it's a number first.
    if (!Validation::Validation::validateNum(meth, arg, argName)) return false;
    return Validation::validateIntValue(meth, AS_NUM(arg), argName);
}

CRD_CODE bool Validation::validateKey(PrimitiveInterface* vm, Value arg) {
    if (ObjMap::isValidKey(arg)) return true;
    vm->setError("Key must be a value type.");
    return false;
}

CRD_CODE u32 Validation::validateIndex(PrimitiveInterface* meth, Value arg, u32 count,
                  const char* argName) {
    if (!Validation::Validation::validateNum(meth, arg, argName)) return u32_max;
    return Validation::validateIndexValue(meth, count, AS_NUM(arg), argName);
}

CRD_CODE bool Validation::validateString(PrimitiveInterface* vm, Value arg, const char* argName) {
    if (IS_STRING(arg)) return true;
    vm->setErrorFormat("$ must be a string.", argName);
    return false;
}

CRD_CODE u32 Validation::calculateRange(PrimitiveInterface* vm, ObjRange* range, u32* length,
                   int* step) {
    *step = 0;
    // Edge case: an empty range is allowed at the end of a sequence. This way,
    // list[0..-1] and list[0...list.count] can be used to copy a list even when
    // empty.
    if (range->from == *length &&
        range->to == (range->isInclusive ? -1.0 : (double)*length)) {
        *length = 0;
        return 0;
    }
    u32 from = Validation::validateIndexValue(vm, *length, range->from, "Range start");
    if (from == u32_max) return u32_max;
    // Bounds check the end manually to handle exclusive ranges.
    double value = range->to;
    if (!Validation::validateIntValue(vm, value, "Range end")) return u32_max;
    // Negative indices count from the end.
    if (value < 0) value = *length + value;
    // Convert the exclusive range to an inclusive one.
    if (!range->isInclusive) {
        // An exclusive range with the same start and end points is empty.
        if (value == from) {
            *length = 0;
            return from;
        }
        // Shift the endpoint to make it inclusive, handling both increasing and
        // decreasing ranges.
        value += value >= from ? -1 : 1;
    }
    // Check bounds.
    if (value < 0 || value >= *length) {
        vm->setError("Range end out of bounds.");
        return u32_max;
    }
    u32 to = (u32)value;
    *length = abs((int)(from - to)) + 1;
    *step = from < to ? 1 : -1;
    return from;
}

} // namespace Cardinal// END FILE "validation.cpp"
// BEGIN FILE "core_string.cpp"


namespace Cardinal {

CRD_CODE primitiveMap stringMetaMethods[] = {
    {"fromCodePoint(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Code point")) return NULL_VAL;
        int codePoint = (int)AS_NUM(args[1]);
        if (codePoint < 0) {
            return meth->setError("Code point cannot be negative.");
        } else if (codePoint > 0x10ffff) {
            return meth->setError("Code point cannot be greater than 0x10ffff.");
        }
        return (ObjString::createFromCodePoint(meth->vm, codePoint));
    }},
    {"fromByte(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Byte")) return NULL_VAL;
        int byte = (int)AS_NUM(args[1]);
        if (byte < 0) {
            return meth->setError("Byte cannot be negative.");
        } else if (byte > 0xff) {
            return meth->setError("Byte cannot be greater than 0xff.");
        }
        return (ObjString::createFromByte(meth->vm, (u8)byte));
    }}};

CRD_CODE primitiveFuncList stringMetaFuncs = {
    sizeof(stringMetaMethods) / sizeof(stringMetaMethods[0]),
    stringMetaMethods};

CRD_CODE primitiveMap stringMethods[] = {
    {"byteAt_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length, "Index");
        if (index == u32_max) return NULL_VAL;
        return NUM_VAL((u8)string->value[index]);
    }},
    {"byteCount_", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_STRING(args[0])->length);
    }},
    {"codePointAt_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length, "Index");
        if (index == u32_max) return NULL_VAL;
        // If we are in the middle of a UTF-8 sequence, indicate that.
        const u8* bytes = (u8*)string->value;
        if ((bytes[index] & 0xc0) == 0x80) return NUM_VAL(-1);
        // Decode the UTF-8 sequence.
        return NUM_VAL(UTF8Coder::decode((u8*)string->value + index,
                                        string->length - index));
    }},
    {"contains(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        return BOOL_VAL(string->find(search, 0) != u32_max);
    }},
    {"endsWith(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        // Edge case: If the search string is longer then return false right away.
        if (search->length > string->length) return FALSE_VAL;
        return BOOL_VAL(memcmp(string->value + string->length - search->length,
                                search->value, search->length) == 0);
    }},
    {"indexOf(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        u32 index = string->find(search, 0);
        return NUM_VAL(index == u32_max ? -1 : (int)index);
    }},
    {"indexOf(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        u32 start = Validation::validateIndex(meth, args[2], string->length, "Start");
        if (start == u32_max) return NULL_VAL;
        u32 index = string->find(search, start);
        return NUM_VAL(index == u32_max ? -1 : (int)index);
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        // If we're starting the iteration, return the first index.
        if (IS_NULL(args[1])) {
            if (string->length == 0) return FALSE_VAL;
            return NUM_VAL(0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
        if (AS_NUM(args[1]) < 0) return FALSE_VAL;
        u32 index = (u32)AS_NUM(args[1]);
        // Advance to the beginning of the next UTF-8 sequence.
        do {
            index++;
            if (index >= string->length) return FALSE_VAL;
        } while ((string->value[index] & 0xc0) == 0x80);
        return NUM_VAL(index);
    }},
    {"iterateByte_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        // If we're starting the iteration, return the first index.
        if (IS_NULL(args[1])) {
            if (string->length == 0) return FALSE_VAL;
            return NUM_VAL(0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
        if (AS_NUM(args[1]) < 0) return FALSE_VAL;
        u32 index = (u32)AS_NUM(args[1]);
        // Advance to the next byte.
        index++;
        if (index >= string->length) return FALSE_VAL;
        return NUM_VAL(index);
    }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], string->length, "Iterator");
        if (index == u32_max) return NULL_VAL;
        return (string->createCodePointAt(meth->vm, index));
    }},
    {"startsWith(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[0]);
        ObjString* search = AS_STRING(args[1]);
        // Edge case: If the search string is longer then return false right away.
        if (search->length > string->length) return FALSE_VAL;
        return BOOL_VAL(memcmp(string->value, search->value, search->length) == 0);
    }},
    {"+(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Right operand")) return NULL_VAL;
        return (ObjString::format(meth->vm, "@@", args[0], args[1]));
    }},
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjString* string = AS_STRING(args[0]);
        if (IS_NUM(args[1])) {
            int index = Validation::validateIndex(meth, args[1], string->length, "Subscript");
            if (index == -1) return NULL_VAL;
            return (string->createCodePointAt(meth->vm, index));
        }
        if (!IS_RANGE(args[1])) {
            return meth->setError("Subscript must be a number or a range.");
        }
        int step;
        u32 count = string->length;
        int start = Validation::calculateRange(meth, AS_RANGE(args[1]), &count, &step);
        if (start == -1) return NULL_VAL;
        return (string->createFromRange(meth->vm, start, count, step));
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (args[0]);
    }}};

CRD_CODE primitiveFuncList stringFuncs = {
    sizeof(stringMethods) / sizeof(stringMethods[0]),
    stringMethods};

CRD_CODE extern void initialize_core_string(CoreInterface* core) {
    core->vm->stringClass = core->setupBaseClass("String", stringFuncs, stringMetaFuncs, core->empty);
}

}  // namespace Cardinal// END FILE "core_string.cpp"
// BEGIN FILE "core_num.cpp"


#include <cctype>
#include <cerrno>
#include <cfloat>
#include <cmath>

namespace Cardinal {

CRD_CODE primitiveMap numMetaMethods[] = {
    {"fromString(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Argument")) return NULL_VAL;
        ObjString* string = AS_STRING(args[1]);
        // Corner case: Can't parse an empty string.
        if (string->length == 0) return NULL_VAL;
        errno = 0;
        char* end;
        double number = strtod(string->value, &end);
        // Skip past any trailing whitespace.
        while (*end != '\0' && isspace((unsigned char)*end)) end++;
        if (errno == ERANGE) return meth->setError("Number literal is too large.");
        // We must have consumed the entire string. Otherwise, it contains non-number
        // characters and we can't parse it.
        if (end < string->value + string->length) return NULL_VAL;
        return NUM_VAL(number);
    }},
    {"infinity", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(INFINITY); }},
    {"nan", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(ValueUtils::doubleFromBits((u64)0x7FF8000000000000)); }}, // Max bits: 0x7FFFFFFFFFFFFFFF
    {"pi", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(3.14159265358979323846264338327950288); }},
    {"tau", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(6.28318530717958647692528676655900577); }},
    {"largest", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(DBL_MAX); }},
    {"smallest", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(DBL_MIN); }},
    {"maxSafeInteger", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(9007199254740991.0); }},
    {"minSafeInteger", [](PrimitiveInterface* meth, Value* args) -> Value { return NUM_VAL(-9007199254740991.0); }}
};

#define DEF_NUM_INFIX(name, op, type)                                 \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {                                       \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL; \
        return type(AS_NUM(args[0]) op AS_NUM(args[1]));            \
    }},

// Defines a primitive on Num that call infix bitwise [op].
#define DEF_NUM_BITWISE(name, op)                                     \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {                                \
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL; \
        u32 left = (u32)AS_NUM(args[0]);                              \
        u32 right = (u32)AS_NUM(args[1]);                             \
        return NUM_VAL(left op right);                                    \
    }},

// Defines a primitive method on Num that returns the result of [fn].
#define DEF_NUM_FN(name, fn)             \
    {name, [](PrimitiveInterface* meth, Value* args) -> Value {          \
        return NUM_VAL(fn(AS_NUM(args[0]))); \
    }},

CRD_CODE primitiveMap numMethods[] = {
    // Defines a primitive on Num that calls infix [op] and returns [type].
    DEF_NUM_INFIX("-(_)", -, NUM_VAL)
    DEF_NUM_INFIX("+(_)", +, NUM_VAL)
    DEF_NUM_INFIX("*(_)", *, NUM_VAL)
    DEF_NUM_INFIX("/(_)", /, NUM_VAL)
    DEF_NUM_INFIX("<(_)", <, BOOL_VAL)
    DEF_NUM_INFIX(">(_)", >, BOOL_VAL)
    DEF_NUM_INFIX("<=(_)", <=, BOOL_VAL)
    DEF_NUM_INFIX(">=(_)", >=, BOOL_VAL)

    DEF_NUM_BITWISE("&(_)", &)
    DEF_NUM_BITWISE("|(_)", |)
    DEF_NUM_BITWISE("^(_)", ^)
    DEF_NUM_BITWISE("<<(_)", <<)
    DEF_NUM_BITWISE(">>(_)", >>)

    DEF_NUM_FN("abs", fabs)
    DEF_NUM_FN("acos", acos)
    DEF_NUM_FN("asin", asin)
    DEF_NUM_FN("atan", atan)
    DEF_NUM_FN("cbrt", cbrt)
    DEF_NUM_FN("ceil", ceil)
    DEF_NUM_FN("cos", cos)
    DEF_NUM_FN("floor", floor)
    DEF_NUM_FN("-", -)
    DEF_NUM_FN("round", round)
    DEF_NUM_FN("sin", sin)
    DEF_NUM_FN("sqrt", sqrt)
    DEF_NUM_FN("tan", tan)
    DEF_NUM_FN("log", log)
    DEF_NUM_FN("log2", log2)
    DEF_NUM_FN("exp", exp)

    {"%(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right operand")) return NULL_VAL;
        return NUM_VAL(fmod(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"atan(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "x value")) return NULL_VAL;
        return NUM_VAL(atan2(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"==(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!IS_NUM(args[1])) return FALSE_VAL;
        return BOOL_VAL(AS_NUM(args[0]) == AS_NUM(args[1]));
    }},
    {"!=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!IS_NUM(args[1])) return TRUE_VAL;
        return BOOL_VAL(AS_NUM(args[0]) != AS_NUM(args[1]));
    }},
    {"~", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Bitwise operators always work on 32-bit unsigned ints.
        return NUM_VAL(~(u32)AS_NUM(args[0]));
    }},
    {"..(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return NULL_VAL;
        double from = AS_NUM(args[0]);
        double to = AS_NUM(args[1]);
        return (OBJ_VAL(ObjRange::create(meth->vm, from, to, true)));
    }},
    {"...(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Right hand side of range")) return NULL_VAL;
        double from = AS_NUM(args[0]);
        double to = AS_NUM(args[1]);
        return (OBJ_VAL(ObjRange::create(meth->vm, from, to, false)));
    }},
    {"min(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double other = AS_NUM(args[1]);
        return NUM_VAL(value <= other ? value : other);
    }},
    {"max(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Other value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double other = AS_NUM(args[1]);
        return NUM_VAL(value > other ? value : other);
    }},
    {"clamp(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Min value")) return NULL_VAL;
        if (!Validation::validateNum(meth, args[2], "Max value")) return NULL_VAL;
        double value = AS_NUM(args[0]);
        double min = AS_NUM(args[1]);
        double max = AS_NUM(args[2]);
        double result = (value < min) ? min : ((value > max) ? max : value);
        return NUM_VAL(result);
    }},
    {"pow(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateNum(meth, args[1], "Power value")) return NULL_VAL;
        return NUM_VAL(pow(AS_NUM(args[0]), AS_NUM(args[1])));
    }},
    {"fraction", [](PrimitiveInterface* meth, Value* args) -> Value {
        double unused;
        return NUM_VAL(modf(AS_NUM(args[0]), &unused));
    }},
    {"isInfinity", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(isinf(AS_NUM(args[0])));
    }},
    {"isInteger", [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = AS_NUM(args[0]);
        if (isnan(value) || isinf(value)) return FALSE_VAL;
        return BOOL_VAL(trunc(value) == value);
    }},
    {"isNan", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(isnan(AS_NUM(args[0])));
    }},
    {"sign", [](PrimitiveInterface* meth, Value* args) -> Value {
        double value = AS_NUM(args[0]);
        if (value > 0) {
            return NUM_VAL(1);
        } else if (value < 0) {
            return NUM_VAL(-1);
        } else {
            return NUM_VAL(0);
        }
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (ObjString::createNum(meth->vm, AS_NUM(args[0])));
    }},
    {"truncate", [](PrimitiveInterface* meth, Value* args) -> Value {
        double integer;
        modf(AS_NUM(args[0]), &integer);
        return NUM_VAL(integer);
    }}
};

CRD_CODE primitiveFuncList numFuncs = {
    sizeof(numMethods) / sizeof(numMethods[0]),
    numMethods};

CRD_CODE primitiveFuncList numMetaFuncs = {
    sizeof(numMetaMethods) / sizeof(numMetaMethods[0]),
    numMetaMethods};

CRD_CODE extern void initialize_core_num(CoreInterface* core) {
    core->vm->numClass = core->setupBaseClass("Num", numFuncs, numMetaFuncs, core->empty);
}

} // namespace Cardinal// END FILE "core_num.cpp"
// BEGIN FILE "core.cpp"
// BEGIN FILE "core.h"


namespace Cardinal {

// This module defines the built-in classes and their primitives methods that
// are implemented directly in C code. Some languages try to implement as much
// of the core module itself in the primary language instead of in the host
// language.
//
// We try to do as much of it in C as possible. Primitive methods
// are always faster than scripting code written, and it minimizes startup time
// since we don't have to parse, compile, and execute scripting code.
//
// There is one limitation, though. Methods written in C cannot call custom ones.
// They can only be the top of the callstack, and immediately return. This
// makes it difficult to have primitive methods that rely on polymorphic
// behavior. For example, `System.print` should call `toString` on its argument,
// including user-defined `toString` methods on user-defined classes.
//
// The core class diagram ends up looking like this, where single lines point
// to a class's superclass, and double lines point to its metaclass:
//
//        .------------------------------------. .====.
//        |                  .---------------. | #    #
//        v                  |               v | v    #
//   .---------.   .-------------------.   .-------.  #
//   | Object  |==>| Object metaclass  |==>| Class |=="
//   '---------'   '-------------------'   '-------'
//        ^                                 ^ ^ ^ ^
//        |                  .--------------' # | #
//        |                  |                # | #
//   .---------.   .-------------------.      # | # -.
//   |  Base   |==>|  Base metaclass   |======" | #  |
//   '---------'   '-------------------'        | #  |
//        ^                                     | #  |
//        |                  .------------------' #  | Example classes
//        |                  |                    #  |
//   .---------.   .-------------------.          #  |
//   | Derived |==>| Derived metaclass |=========="  |
//   '---------'   '-------------------'            -'
 // This module defines the built-in classes and their primitives methods that
// are implemented directly in C code. Some languages try to implement as much
// of the core module itself in the primary language instead of in the host
// language.
class CoreFunctionality : public CoreInterface {
public:
    CoreFunctionality(CardinalInterpreter* vm);
private:
    void setupClassDiagram(ObjModule* coreModule);
};

/*
Value callSingle(PrimitiveInterface* meth, Value cls, const char* name, Value arg) {
    ObjFiber* current = meth->vm->fiber;
    ObjFiber* newFib = meth->vm->createFunctionCall(name);
    newFib->pushStack(cls);
    newFib->pushStack(arg);
    meth->vm->runInterpreter(newFib);
    if (newFib->hasError()) {
        meth->status = false;
        current->error = newFib->error;
    }
    meth->vm->fiber = current;
    return newFib->stackTop[-1];
}

// A for statement like:
//     for (i in sequence.expression) {
//       System.print(i)
//     }
// Is compiled to bytecode almost as if the source looked like this:
//     {
//       var seq_ = sequence.expression
//       var iter_
//       while (iter_ = seq_.iterate(iter_)) {
//         var i = seq_.iteratorValue(iter_)
//         System.print(i)
//       }
//     }

typedef std::function<bool(PrimitiveInterface*, Value*, Value)> loopLambda;

void simulateForLoop(PrimitiveInterface* meth, Value* args, loopLambda lamb) {
    Value seq_ = args[0];
    Value iter_ = NULL_VAL;
    iter_ = callSingle(meth, seq_, "iterate(_)", iter_);
    while (!meth->vm->isFalsyValue(iter_)) {
        Value i = callSingle(meth, seq_, "iteratorValue(_)", iter_);
        if (lamb(meth, args, i)) return;
        if (meth->vm->fiber->hasError()) return;
        iter_ = callSingle(meth, seq_, "iterate(_)", iter_);
    }
}

primitiveMap sequenceMap[] = {
    {"all(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        Value result = TRUE_VAL;
        simulateForLoop(meth, args, [&result](PrimitiveInterface* meth, Value* args, Value element) {
            result = callSingle(meth, args[1], "call(_)", element);
            if (meth->vm->isFalsyValue(result)) return true;
            return false;
        });
        return result;
    }}
};

void initialize_core_sequence(CoreInterface* core) {
    core->defineFullClass(core->vm->objectClass, "Sequence");
    core->setupBaseClass("Sequence", sequenceFuncs, core->empty, core->empty);
}
*/
} // namespace Cardinal// END FILE "core.h"


// BEGIN FILE "core_source.inc"
// Generated automatically from /Users/axelfaes/My Drive/workspace/projects/scripting-engine/src/cardinal/core/core_source.crd. Do not edit.
static const char* coreModuleSource =
"class Bool {}\n"
"class Fiber {}\n"
"class Fn {}\n"
"class Null {}\n"
"class Num {}\n"
"\n"
"class Sequence {\n"
"  all(f) {\n"
"    var result = true\n"
"    for (element in this) {\n"
"      result = f.call(element)\n"
"      if (!result) return result\n"
"    }\n"
"    return result\n"
"  }\n"
"\n"
"  any(f) {\n"
"    var result = false\n"
"    for (element in this) {\n"
"      result = f.call(element)\n"
"      if (result) return result\n"
"    }\n"
"    return result\n"
"  }\n"
"\n"
"  contains(element) {\n"
"    for (item in this) {\n"
"      if (element == item) return true\n"
"    }\n"
"    return false\n"
"  }\n"
"\n"
"  count {\n"
"    var result = 0\n"
"    for (element in this) {\n"
"      result = result + 1\n"
"    }\n"
"    return result\n"
"  }\n"
"\n"
"  count(f) {\n"
"    var result = 0\n"
"    for (element in this) {\n"
"      if (f.call(element)) result = result + 1\n"
"    }\n"
"    return result\n"
"  }\n"
"\n"
"  each(f) {\n"
"    for (element in this) {\n"
"      f.call(element)\n"
"    }\n"
"  }\n"
"\n"
"  isEmpty { iterate(null) ? false : true }\n"
"\n"
"  map(transformation) { MapSequence.new(this, transformation) }\n"
"\n"
"  skip(count) {\n"
"    if (!(count is Num) || !count.isInteger || count < 0) {\n"
"      Fiber.abort(\"Count must be a non-negative integer.\")\n"
"    }\n"
"\n"
"    return SkipSequence.new(this, count)\n"
"  }\n"
"\n"
"  take(count) {\n"
"    if (!(count is Num) || !count.isInteger || count < 0) {\n"
"      Fiber.abort(\"Count must be a non-negative integer.\")\n"
"    }\n"
"\n"
"    return TakeSequence.new(this, count)\n"
"  }\n"
"\n"
"  where(predicate) { WhereSequence.new(this, predicate) }\n"
"\n"
"  reduce(acc, f) {\n"
"    for (element in this) {\n"
"      acc = f.call(acc, element)\n"
"    }\n"
"    return acc\n"
"  }\n"
"\n"
"  reduce(f) {\n"
"    var iter = iterate(null)\n"
"    if (!iter) Fiber.abort(\"Can't reduce an empty sequence.\")\n"
"\n"
"    // Seed with the first element.\n"
"    var result = iteratorValue(iter)\n"
"    while (iter = iterate(iter)) {\n"
"      result = f.call(result, iteratorValue(iter))\n"
"    }\n"
"\n"
"    return result\n"
"  }\n"
"\n"
"  join() { join(\"\") }\n"
"\n"
"  join(sep) {\n"
"    var first = true\n"
"    var result = \"\"\n"
"\n"
"    for (element in this) {\n"
"      if (!first) result = result + sep\n"
"      first = false\n"
"      result = result + element.toString\n"
"    }\n"
"\n"
"    return result\n"
"  }\n"
"\n"
"  toList {\n"
"    var result = List.new()\n"
"    for (element in this) {\n"
"      result.add(element)\n"
"    }\n"
"    return result\n"
"  }\n"
"}\n"
"\n"
"class MapSequence is Sequence {\n"
"  construct new(sequence, fn) {\n"
"    _sequence = sequence\n"
"    _fn = fn\n"
"  }\n"
"\n"
"  iterate(iterator) { _sequence.iterate(iterator) }\n"
"  iteratorValue(iterator) { _fn.call(_sequence.iteratorValue(iterator)) }\n"
"}\n"
"\n"
"class SkipSequence is Sequence {\n"
"  construct new(sequence, count) {\n"
"    _sequence = sequence\n"
"    _count = count\n"
"  }\n"
"\n"
"  iterate(iterator) {\n"
"    if (iterator) {\n"
"      return _sequence.iterate(iterator)\n"
"    } else {\n"
"      iterator = _sequence.iterate(iterator)\n"
"      var count = _count\n"
"      while (count > 0 && iterator) {\n"
"        iterator = _sequence.iterate(iterator)\n"
"        count = count - 1\n"
"      }\n"
"      return iterator\n"
"    }\n"
"  }\n"
"\n"
"  iteratorValue(iterator) { _sequence.iteratorValue(iterator) }\n"
"}\n"
"\n"
"class TakeSequence is Sequence {\n"
"  construct new(sequence, count) {\n"
"    _sequence = sequence\n"
"    _count = count\n"
"  }\n"
"\n"
"  iterate(iterator) {\n"
"    if (!iterator) _taken = 1 else _taken = _taken + 1\n"
"    return _taken > _count ? null : _sequence.iterate(iterator)\n"
"  }\n"
"\n"
"  iteratorValue(iterator) { _sequence.iteratorValue(iterator) }\n"
"}\n"
"\n"
"class WhereSequence is Sequence {\n"
"  construct new(sequence, fn) {\n"
"    _sequence = sequence\n"
"    _fn = fn\n"
"  }\n"
"\n"
"  iterate(iterator) {\n"
"    while (iterator = _sequence.iterate(iterator)) {\n"
"      if (_fn.call(_sequence.iteratorValue(iterator))) break\n"
"    }\n"
"    return iterator\n"
"  }\n"
"\n"
"  iteratorValue(iterator) { _sequence.iteratorValue(iterator) }\n"
"}\n"
"\n"
"class String is Sequence {\n"
"  bytes { StringByteSequence.new(this) }\n"
"  codePoints { StringCodePointSequence.new(this) }\n"
"\n"
"  split(delimiter) {\n"
"    if (!(delimiter is String) || delimiter.isEmpty) {\n"
"      Fiber.abort(\"Delimiter must be a non-empty string.\")\n"
"    }\n"
"\n"
"    var result = []\n"
"\n"
"    var last = 0\n"
"    var index = 0\n"
"\n"
"    var delimSize = delimiter.byteCount_\n"
"    var size = byteCount_\n"
"\n"
"    while (last < size && (index = indexOf(delimiter, last)) != -1) {\n"
"      result.add(this[last...index])\n"
"      last = index + delimSize\n"
"    }\n"
"\n"
"    if (last < size) {\n"
"      result.add(this[last..-1])\n"
"    } else {\n"
"      result.add(\"\")\n"
"    }\n"
"    return result\n"
"  }\n"
"\n"
"  replace(from, to) {\n"
"    if (!(from is String) || from.isEmpty) {\n"
"      Fiber.abort(\"From must be a non-empty string.\")\n"
"    } else if (!(to is String)) {\n"
"      Fiber.abort(\"To must be a string.\")\n"
"    }\n"
"\n"
"    var result = \"\"\n"
"\n"
"    var last = 0\n"
"    var index = 0\n"
"\n"
"    var fromSize = from.byteCount_\n"
"    var size = byteCount_\n"
"\n"
"    while (last < size && (index = indexOf(from, last)) != -1) {\n"
"      result = result + this[last...index] + to\n"
"      last = index + fromSize\n"
"    }\n"
"\n"
"    if (last < size) result = result + this[last..-1]\n"
"\n"
"    return result\n"
"  }\n"
"\n"
"  trim() { trim_(\"\\t\\r\\n \", true, true) }\n"
"  trim(chars) { trim_(chars, true, true) }\n"
"  trimEnd() { trim_(\"\\t\\r\\n \", false, true) }\n"
"  trimEnd(chars) { trim_(chars, false, true) }\n"
"  trimStart() { trim_(\"\\t\\r\\n \", true, false) }\n"
"  trimStart(chars) { trim_(chars, true, false) }\n"
"\n"
"  trim_(chars, trimStart, trimEnd) {\n"
"    if (!(chars is String)) {\n"
"      Fiber.abort(\"Characters must be a string.\")\n"
"    }\n"
"\n"
"    var codePoints = chars.codePoints.toList\n"
"\n"
"    var start\n"
"    if (trimStart) {\n"
"      while (start = iterate(start)) {\n"
"        if (!codePoints.contains(codePointAt_(start))) break\n"
"      }\n"
"\n"
"      if (start == false) return \"\"\n"
"    } else {\n"
"      start = 0\n"
"    }\n"
"\n"
"    var end\n"
"    if (trimEnd) {\n"
"      end = byteCount_ - 1\n"
"      while (end >= start) {\n"
"        var codePoint = codePointAt_(end)\n"
"        if (codePoint != -1 && !codePoints.contains(codePoint)) break\n"
"        end = end - 1\n"
"      }\n"
"\n"
"      if (end < start) return \"\"\n"
"    } else {\n"
"      end = -1\n"
"    }\n"
"\n"
"    return this[start..end]\n"
"  }\n"
"\n"
"  *(count) {\n"
"    if (!(count is Num) || !count.isInteger || count < 0) {\n"
"      Fiber.abort(\"Count must be a non-negative integer.\")\n"
"    }\n"
"\n"
"    var result = \"\"\n"
"    for (i in 0...count) {\n"
"      result = result + this\n"
"    }\n"
"    return result\n"
"  }\n"
"}\n"
"\n"
"class StringByteSequence is Sequence {\n"
"  construct new(string) {\n"
"    _string = string\n"
"  }\n"
"\n"
"  [index] { _string.byteAt_(index) }\n"
"  iterate(iterator) { _string.iterateByte_(iterator) }\n"
"  iteratorValue(iterator) { _string.byteAt_(iterator) }\n"
"\n"
"  count { _string.byteCount_ }\n"
"}\n"
"\n"
"class StringCodePointSequence is Sequence {\n"
"  construct new(string) {\n"
"    _string = string\n"
"  }\n"
"\n"
"  [index] { _string.codePointAt_(index) }\n"
"  iterate(iterator) { _string.iterate(iterator) }\n"
"  iteratorValue(iterator) { _string.codePointAt_(iterator) }\n"
"\n"
"  count { _string.count }\n"
"}\n"
"\n"
"class List is Sequence {\n"
"  addAll(other) {\n"
"    for (element in other) {\n"
"      add(element)\n"
"    }\n"
"    return other\n"
"  }\n"
"\n"
"  sort() { sort {|low, high| low < high } }\n"
"\n"
"  sort(comparer) {\n"
"    if (!(comparer is Fn)) {\n"
"      Fiber.abort(\"Comparer must be a function.\")\n"
"    }\n"
"    quicksort_(0, count - 1, comparer)\n"
"    return this\n"
"  }\n"
"\n"
"  quicksort_(low, high, comparer) {\n"
"    if (low < high) {\n"
"      var p = partition_(low, high, comparer)\n"
"      quicksort_(low, p - 1, comparer)\n"
"      quicksort_(p + 1, high, comparer)\n"
"    }\n"
"  }\n"
"\n"
"  partition_(low, high, comparer) {\n"
"    var p = this[high]\n"
"    var i = low - 1\n"
"    for (j in low..(high-1)) {\n"
"      if (comparer.call(this[j], p)) {  \n"
"        i = i + 1\n"
"        var t = this[i]\n"
"        this[i] = this[j]\n"
"        this[j] = t\n"
"      }\n"
"    }\n"
"    var t = this[i+1]\n"
"    this[i+1] = this[high]\n"
"    this[high] = t\n"
"    return i+1\n"
"  }\n"
"\n"
"  toString { \"[%(join(\", \"))]\" }\n"
"\n"
"  +(other) {\n"
"    var result = this[0..-1]\n"
"    for (element in other) {\n"
"      result.add(element)\n"
"    }\n"
"    return result\n"
"  }\n"
"\n"
"  *(count) {\n"
"    if (!(count is Num) || !count.isInteger || count < 0) {\n"
"      Fiber.abort(\"Count must be a non-negative integer.\")\n"
"    }\n"
"\n"
"    var result = []\n"
"    for (i in 0...count) {\n"
"      result.addAll(this)\n"
"    }\n"
"    return result\n"
"  }\n"
"}\n"
"\n"
"class Map is Sequence {\n"
"  keys { MapKeySequence.new(this) }\n"
"  values { MapValueSequence.new(this) }\n"
"\n"
"  toString {\n"
"    var first = true\n"
"    var result = \"{\"\n"
"\n"
"    for (key in keys) {\n"
"      if (!first) result = result + \", \"\n"
"      first = false\n"
"      result = result + \"%(key): %(this[key])\"\n"
"    }\n"
"\n"
"    return result + \"}\"\n"
"  }\n"
"\n"
"  iteratorValue(iterator) {\n"
"    return MapEntry.new(\n"
"        keyIteratorValue_(iterator),\n"
"        valueIteratorValue_(iterator))\n"
"  }\n"
"}\n"
"\n"
"class MapEntry {\n"
"  construct new(key, value) {\n"
"    _key = key\n"
"    _value = value\n"
"  }\n"
"\n"
"  key { _key }\n"
"  value { _value }\n"
"\n"
"  toString { \"%(_key):%(_value)\" }\n"
"}\n"
"\n"
"class MapKeySequence is Sequence {\n"
"  construct new(map) {\n"
"    _map = map\n"
"  }\n"
"\n"
"  iterate(n) { _map.iterate(n) }\n"
"  iteratorValue(iterator) { _map.keyIteratorValue_(iterator) }\n"
"}\n"
"\n"
"class MapValueSequence is Sequence {\n"
"  construct new(map) {\n"
"    _map = map\n"
"  }\n"
"\n"
"  iterate(n) { _map.iterate(n) }\n"
"  iteratorValue(iterator) { _map.valueIteratorValue_(iterator) }\n"
"}\n"
"\n"
"class Range is Sequence {}\n"
"\n"
"class System {\n"
"  static print() {\n"
"    writeString_(\"\\n\")\n"
"  }\n"
"\n"
"  static print(obj) {\n"
"    writeObject_(obj)\n"
"    writeString_(\"\\n\")\n"
"    return obj\n"
"  }\n"
"\n"
"  static printAll(sequence) {\n"
"    for (object in sequence) writeObject_(object)\n"
"    writeString_(\"\\n\")\n"
"  }\n"
"\n"
"  static write(obj) {\n"
"    writeObject_(obj)\n"
"    return obj\n"
"  }\n"
"\n"
"  static writeAll(sequence) {\n"
"    for (object in sequence) writeObject_(object)\n"
"  }\n"
"\n"
"  static writeObject_(obj) {\n"
"    var string = obj.toString\n"
"    if (string is String) {\n"
"      writeString_(string)\n"
"    } else {\n"
"      writeString_(\"[invalid toString]\")\n"
"    }\n"
"  }\n"
"}\n"
"\n"
"class ClassAttributes {\n"
"  self { _attributes }\n"
"  methods { _methods }\n"
"  construct new(attributes, methods) {\n"
"    _attributes = attributes\n"
"    _methods = methods\n"
"  }\n"
"  toString { \"attributes:%(_attributes) methods:%(_methods)\" }\n"
"}\n"
"\n"
"class Meta {\n"
"  static getModuleVariables(module) {\n"
"    if (!(module is String)) Fiber.abort(\"Module name must be a string.\")\n"
"    var result = getModuleVariables_(module)\n"
"    if (result != null) return result\n"
"\n"
"    Fiber.abort(\"Could not find a module named '%(module)'.\")\n"
"  }\n"
"\n"
"  static eval(source) {\n"
"    if (!(source is String)) Fiber.abort(\"Source code must be a string.\")\n"
"\n"
"    var closure = compile_(source, false, false)\n"
"    if (closure == null) Fiber.abort(\"Could not compile source code.\")\n"
"\n"
"    closure.call()\n"
"  }\n"
"\n"
"  static compileExpression(source) {\n"
"    if (!(source is String)) Fiber.abort(\"Source code must be a string.\")\n"
"    return compile_(source, true, true)\n"
"  }\n"
"\n"
"  static compile(source) {\n"
"    if (!(source is String)) Fiber.abort(\"Source code must be a string.\")\n"
"    return compile_(source, false, true)\n"
"  }\n"
"}\n";
// END FILE "core_source.inc"

namespace Cardinal {

CRD_CODE primitiveMap classMethods[] = {
    {"name", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(AS_CLASS(args[0])->name);
     }},
    {"supertype", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjClass* classObj = AS_CLASS(args[0]);

         // Object has no superclass.
         if (classObj->superclass == NULL) return NULL_VAL;

         return OBJ_VAL(classObj->superclass);
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(AS_CLASS(args[0])->name);
     }},
    {"attributes", [](PrimitiveInterface* meth, Value* args) -> Value {
         return (AS_CLASS(args[0])->attributes);
     }}};

CRD_CODE primitiveFuncList classMethodList = {
    sizeof(classMethods) / sizeof(classMethods[0]),
    classMethods};

CRD_CODE primitiveMap classMetaMethods[] = {
    {"same(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return BOOL_VAL(ValueUtils::valuesEqual(args[1], args[2]));
     }}};

CRD_CODE primitiveFuncList classMetaMethodList = {
    sizeof(classMetaMethods) / sizeof(classMetaMethods[0]),
    classMetaMethods};

CRD_CODE primitiveMap objectMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
         return FALSE_VAL;
     }},
    {"==(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return BOOL_VAL(ValueUtils::valuesEqual(args[0], args[1]));
     }},
    {"!=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         return BOOL_VAL(!ValueUtils::valuesEqual(args[0], args[1]));
     }},
    {"is(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         if (!IS_CLASS(args[1])) {
             return meth->setError("Right operand must be a class.");
         }
         ObjClass* classObj = meth->vm->getClass(args[0]);
         ObjClass* baseClassObj = AS_CLASS(args[1]);
         // Walk the superclass chain looking for the class.
         do {
             if (baseClassObj == classObj) return BOOL_VAL(true);

             classObj = classObj->superclass;
         } while (classObj != nullptr);

         return BOOL_VAL(false);
     }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
         Obj* obj = AS_OBJ(args[0]);
         Value name = OBJ_VAL(obj->classObj->name);
         return (ObjString::format(meth->vm, "instance of @", name));
     }},
    {"type", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(meth->vm->getClass(args[0]));
     }}};

CRD_CODE primitiveFuncList objectMethodList = {
    sizeof(objectMethods) / sizeof(objectMethods[0]),
    objectMethods};

CRD_CODE void CoreFunctionality::setupClassDiagram(ObjModule* coreModule) {
    // Define the root Object class. This has to be done a little specially
    // because it has no superclass.
    this->vm->objectClass = this->defineClass("Object");
    for (int i=0;i<objectMethodList.length;i++) 
        this->registerPrimitiveFunc(this->vm->objectClass, objectMethodList.list[i].name, objectMethodList.list[i].prim);
    
    // Now we can define Class, which is a subclass of Object.
    this->vm->classClass = this->defineClass("Class");
    this->vm->classClass->bindSuperclass(this->vm, this->vm->objectClass);
    for (int i=0;i<classMethodList.length;i++) 
        this->registerPrimitiveFunc(this->vm->classClass, classMethodList.list[i].name, classMethodList.list[i].prim);

    // Finally, we can define Object's metaclass which is a subclass of Class.
    ObjClass* objectMetaclass = this->defineClass("Object metaclass");
    // Wire up the metaclass relationships now that all three classes are built.
    this->vm->objectClass->obj.classObj = objectMetaclass;
    objectMetaclass->obj.classObj = this->vm->classClass;
    this->vm->classClass->obj.classObj =  this->vm->classClass;
    // Do this after wiring up the metaclasses so objectMetaclass doesn't get collected.
    objectMetaclass->bindSuperclass(this->vm, this->vm->classClass);
    for (int i=0;i<classMetaMethodList.length;i++) 
        this->registerPrimitiveFunc(objectMetaclass, classMetaMethodList.list[i].name, classMetaMethodList.list[i].prim);
}

CRD_CODE CoreFunctionality::CoreFunctionality(CardinalInterpreter* vm): CoreInterface(vm) {
    this->coreModule = ObjModule::create(vm, nullptr);
    vm->pushRoot((Obj*)this->coreModule);
    this->vm->modules->set(this->vm, NULL_VAL, OBJ_VAL(this->coreModule));
    vm->popRoot();
    this->setupClassDiagram(this->coreModule);
    // The rest of the classes can now be defined normally.
    this->vm->interpret(NULL, coreModuleSource);
    initialize_core_bool(this);
    initialize_core_fiber(this);
    initialize_core_fn(this);
    initialize_core_null(this);
    initialize_core_num(this);
    initialize_core_string(this);
    initialize_core_list(this);
    initialize_core_map(this);
    initialize_core_range(this);
    initialize_core_system(this);
    initialize_core_meta(this);
    // While bootstrapping the core types and running the core module, a number
    // of string objects have been created, many of which were instantiated
    // before stringClass was stored in the VM. Some of them *must* be created
    // first -- the ObjClass for string itself has a reference to the ObjString
    // for its name.
    // These all currently have a NULL classObj pointer, so go back and assign
    // them now that the string class is known.
    for (Obj* obj = this->vm->gc.first; obj != NULL; obj = obj->next) {
        if (obj->type == ObjType::OBJ_STRING) obj->classObj = this->vm->stringClass;
    }
}

} // namespace Cardinal// END FILE "core.cpp"
// BEGIN FILE "core_list.cpp"


namespace Cardinal {

CRD_CODE primitiveMap listMetaMethods[] = {
    // Creates a new list of size args[1], with all elements initialized to args[2].
    {"filled(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateInt(meth, args[1], "Size")) return NULL_VAL;
        if (AS_NUM(args[1]) < 0) return meth->setError("Size cannot be negative.");
        u32 size = (u32)AS_NUM(args[1]);
        ObjList* list = ObjList::create(meth->vm, size);
        for (u32 i = 0; i < size; i++) {
            list->elements.data[i] = args[2];
        }
        return OBJ_VAL(list);
    }},
    {"new()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(ObjList::create(meth->vm, 0));
    }}};

CRD_CODE primitiveMap listMethods[] = {
    {"add(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        AS_LIST(args[0])->elements.write(meth->vm, args[1]);
        return (args[1]);
    }},
    // Adds an element to the list and then returns the list itself. This is called
    // by the compiler when compiling list literals instead of using add() to
    // minimize stack churn.
    {"addCore_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        AS_LIST(args[0])->elements.write(meth->vm, args[1]);
        // Return the list.
        return (args[0]);
    }},
    {"clear()", [](PrimitiveInterface* meth, Value* args) -> Value {
        AS_LIST(args[0])->elements.clear(meth->vm);
        return NULL_VAL;
    }},
    {"count", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_LIST(args[0])->elements.count);
    }},
    {"insert(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        // count + 1 here so you can "insert" at the very end.
        u32 index = Validation::validateIndex(meth, args[1], list->elements.count + 1,
                                            "Index");
        if (index == u32_max) return NULL_VAL;
        list->insert(meth->vm, args[2], index);
        return (args[2]);
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        // If we're starting the iteration, return the first index.
        if (IS_NULL(args[1])) {
            if (list->elements.count == 0) return FALSE_VAL;
            return NUM_VAL(0);
        }
        if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
        // Stop if we're out of bounds.
        double index = AS_NUM(args[1]);
        if (index < 0 || index >= list->elements.count - 1) return FALSE_VAL;
        // Otherwise, move to the next index.
        return NUM_VAL(index + 1);
    }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], list->elements.count, "Iterator");
        if (index == u32_max) return NULL_VAL;
        return (list->elements.data[index]);
    }},
    {"removeAt(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], list->elements.count, "Index");
        if (index == u32_max) return NULL_VAL;
        return (list->removeAt(meth->vm, index));
    }},
    {"remove(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        int index = list->indexOf(meth->vm, args[1]);
        if (index == -1) return NULL_VAL;
        return (list->removeAt(meth->vm, index));
    }},
    {"indexOf(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        return NUM_VAL(list->indexOf(meth->vm, args[1]));
    }},
    {"swap(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        u32 indexA = Validation::validateIndex(meth, args[1], list->elements.count, "Index 0");
        if (indexA == u32_max) return NULL_VAL;
        u32 indexB = Validation::validateIndex(meth, args[2], list->elements.count, "Index 1");
        if (indexB == u32_max) return NULL_VAL;
        Value a = list->elements.data[indexA];
        list->elements.data[indexA] = list->elements.data[indexB];
        list->elements.data[indexB] = a;
        return NULL_VAL;
    }},
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        if (IS_NUM(args[1])) {
            u32 index = Validation::validateIndex(meth, args[1], list->elements.count,
                                                "Subscript");
            if (index == u32_max) return NULL_VAL;
            return (list->elements.data[index]);
        }
        if (!IS_RANGE(args[1])) {
            return meth->setError("Subscript must be a number or a range.");
        }
        int step;
        u32 count = list->elements.count;
        u32 start = Validation::calculateRange(meth, AS_RANGE(args[1]), &count, &step);
        if (start == u32_max) return NULL_VAL;
        ObjList* result = ObjList::create(meth->vm, count);
        for (u32 i = 0; i < count; i++) {
            result->elements.data[i] = list->elements.data[start + i * step];
        }
        return OBJ_VAL(result);
    }},
    {"[_]=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjList* list = AS_LIST(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], list->elements.count,
                                            "Subscript");
        if (index == u32_max) return NULL_VAL;
        list->elements.data[index] = args[2];
        return (args[2]);
    }}};

CRD_CODE primitiveFuncList listFuncs = {
    sizeof(listMethods) / sizeof(listMethods[0]),
    listMethods};

CRD_CODE primitiveFuncList listMetaFuncs = {
    sizeof(listMetaMethods) / sizeof(listMetaMethods[0]),
    listMetaMethods};

CRD_CODE extern void initialize_core_list(CoreInterface* core) {
    core->vm->listClass =  core->setupBaseClass("List", listFuncs, listMetaFuncs, core->empty);
}

} // namespace Cardinal// END FILE "core_list.cpp"
// BEGIN FILE "core_fn.cpp"


namespace Cardinal {
static Value call_fn(PrimitiveInterface* meth, Value* args, int numArgs) {
    // +1 to include the function itself.
    meth->vm->callFunction(meth->vm->fiber, AS_CLOSURE(args[0]), numArgs + 1);
    meth->status = false;
    return NULL_VAL;
}

CRD_CODE primitiveMap fnFuncMethods[] = {
    {"call()", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 0); }},
    {"call(_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 1); }},
    {"call(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 2); }},
    {"call(_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 3); }},
    {"call(_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 4); }},
    {"call(_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 5); }},
    {"call(_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 6); }},
    {"call(_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 7); }},
    {"call(_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 8); }},
    {"call(_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 9); }},
    {"call(_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 10); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 11); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 12); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 13); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 14); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 15); }},
    {"call(_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value { return call_fn(meth, args, 16); }}};

CRD_CODE primitiveMap fnMetaMethods[] = {
    {"new(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateFn(meth, args[1], "Argument")) return NULL_VAL;
        // The block argument is already a function, so just return it.
        return (args[1]);
    }}};

CRD_CODE primitiveMap fnMethods[] = {
    {"arity", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_CLOSURE(args[0])->fn->arity);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (CONST_STRING(meth->vm, "<fn>"));
    }}};

CRD_CODE primitiveFuncList fnFuncs = {
    sizeof(fnMethods) / sizeof(fnMethods[0]),
    fnMethods};

CRD_CODE primitiveFuncList fnMetaFuncs = {
    sizeof(fnMetaMethods) / sizeof(fnMetaMethods[0]),
    fnMetaMethods};

CRD_CODE primitiveFuncList fnFuncFuncs = {
    sizeof(fnFuncMethods) / sizeof(fnFuncMethods[0]),
    fnFuncMethods};

CRD_CODE extern void initialize_core_fn(CoreInterface* core) {
    core->vm->fnClass = core->setupBaseClass("Fn", fnFuncs, fnMetaFuncs, fnFuncFuncs);
}
} // namespace Cardinal// END FILE "core_fn.cpp"
// BEGIN FILE "base.cpp"


namespace Cardinal {
CRD_CODE CoreInterface::CoreInterface(CardinalInterpreter* vm): vm(vm) {}

CRD_CODE void CoreInterface::registerPrimitiveFunc(ObjClass* cls, const char* name, Primitive func, MethodType type) {
    int symbol = this->vm->methodNames.ensure(this->vm, name, strlen(name));
    Method method;
    method.type = type;
    method.as.primitive = func;
    cls->bindMethod(this->vm, symbol, method);
}

CRD_CODE ObjClass* CoreInterface::setupBaseClass(const char* name, primitiveFuncList funcs, primitiveFuncList metaFuncs, primitiveFuncList funcFuncs) {
    ObjClass* newcls = AS_CLASS(this->coreModule->findVariable(vm, name)); 
    for (int i=0;i<metaFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls->obj.classObj, metaFuncs.list[i].name, metaFuncs.list[i].prim);
    for (int i=0;i<funcs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcs.list[i].name, funcs.list[i].prim);
    for (int i=0;i<funcFuncs.length;i++) 
        this->registerPrimitiveFunc(newcls, funcFuncs.list[i].name, funcFuncs.list[i].prim, MethodType::METHOD_FUNCTION_CALL);
    return newcls;
}

CRD_CODE ObjClass* CoreInterface::defineClass(const char* name) {
    ObjString* nameString = AS_STRING(ObjString::create(vm, name));
    vm->pushRoot((Obj*)nameString);
    ObjClass* classObj = ObjClass::createSingleClass(vm, 0, nameString);
    this->coreModule->defineVariable(vm, name, nameString->length, OBJ_VAL(classObj), nullptr);
    vm->popRoot();
    return classObj;
}

CRD_CODE ObjClass* CoreInterface::defineFullClass(ObjClass* cls, const char* name) {
    ObjString* nameString = AS_STRING(ObjString::create(vm, name));
    vm->pushRoot((Obj*)nameString);
    ObjClass* classObj = ObjClass::create(vm, cls, 0, nameString);
    this->coreModule->defineVariable(vm, name, nameString->length, OBJ_VAL(classObj), nullptr);
    vm->popRoot();
    return classObj;
}
}  // namespace Cardinal// END FILE "base.cpp"
// BEGIN FILE "core_range.cpp"


#include <cmath>

namespace Cardinal {

CRD_CODE primitiveMap rangeMethods[] = {
    {"from", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_RANGE(args[0])->from);
    }},
    {"to", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_RANGE(args[0])->to);
    }},
    {"min", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        return NUM_VAL(fmin(range->from, range->to));
    }},
    {"max", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        return NUM_VAL(fmax(range->from, range->to));
    }},
    {"isInclusive", [](PrimitiveInterface* meth, Value* args) -> Value {
        return BOOL_VAL(AS_RANGE(args[0])->isInclusive);
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        // Special case: empty range.
        if (range->from == range->to && !range->isInclusive) return FALSE_VAL;
        // Start the iteration.
        if (IS_NULL(args[1])) return NUM_VAL(range->from);
        if (!Validation::validateNum(meth, args[1], "Iterator")) return NULL_VAL;
        double iterator = AS_NUM(args[1]);
        // Iterate towards [to] from [from].
        if (range->from < range->to) {
            iterator++;
            if (iterator > range->to) return FALSE_VAL;
        } else {
            iterator--;
            if (iterator < range->to) return FALSE_VAL;
        }
        if (!range->isInclusive && iterator == range->to) return FALSE_VAL;
        return NUM_VAL(iterator);
    }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        // Assume the iterator is a number so that is the value of the range.
        return (args[1]);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjRange* range = AS_RANGE(args[0]);
        Value from = ObjString::createNum(meth->vm, range->from);
        meth->vm->pushRoot(AS_OBJ(from));
        Value to = ObjString::createNum(meth->vm, range->to);
        meth->vm->pushRoot(AS_OBJ(to));
        Value result = ObjString::format(meth->vm, "@$@", from,
                                        range->isInclusive ? ".." : "...", to);
        meth->vm->popRoot();
        meth->vm->popRoot();
        return (result);
    }}};

CRD_CODE primitiveFuncList rangeFuncs = {
    sizeof(rangeMethods) / sizeof(rangeMethods[0]),
    rangeMethods};

CRD_CODE extern void initialize_core_range(CoreInterface* core) {
    core->vm->rangeClass = core->setupBaseClass("Range", rangeFuncs, core->empty, core->empty);
}

} // namespace Cardinal// END FILE "core_range.cpp"
// BEGIN FILE "core_map.cpp"


namespace Cardinal {

CRD_CODE primitiveMap mapMetaMethods[] = {
    {"new()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(ObjMap::create(meth->vm));
    }}};

CRD_CODE primitiveMap mapMethods[] = {
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        ObjMap* map = AS_MAP(args[0]);
        Value value = map->get(args[1]);
        if (IS_UNDEFINED(value)) return NULL_VAL;
        return (value);
    }},
    {"[_]=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        AS_MAP(args[0])->set(meth->vm, args[1], args[2]);
        return (args[2]);
    }},
    // Adds an entry to the map and then returns the map itself. This is called by
    // the compiler when compiling map literals instead of using [_]=(_) to
    // minimize stack churn.
    {"addCore_(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        AS_MAP(args[0])->set(meth->vm, args[1], args[2]);
        // Return the map itself.
        return (args[0]);
    }},
    {"clear()", [](PrimitiveInterface* meth, Value* args) -> Value {
        AS_MAP(args[0])->clear(meth->vm);
        return NULL_VAL;
    }},
    {"containsKey(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        return BOOL_VAL(!IS_UNDEFINED(AS_MAP(args[0])->get(args[1])));
    }},
    {"count", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_MAP(args[0])->count);
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        if (map->count == 0) return FALSE_VAL;
        // If we're starting the iteration, start at the first used entry.
        u32 index = 0;
        // Otherwise, start one past the last entry we stopped at.
        if (!IS_NULL(args[1])) {
            if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
            if (AS_NUM(args[1]) < 0) return FALSE_VAL;
            index = (u32)AS_NUM(args[1]);
            if (index >= map->capacity) return FALSE_VAL;
            // Advance the iterator.
            index++;
        }
        // Find a used entry, if any.
        for (; index < map->capacity; index++) {
            if (!IS_UNDEFINED(map->entries[index].key)) return NUM_VAL(index);
        }
        // If we get here, walked all of the entries.
        return FALSE_VAL;
    }},
    {"remove(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        return (AS_MAP(args[0])->removeKey(meth->vm, args[1]));
    }},
    {"keyIteratorValue_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], map->capacity, "Iterator");
        if (index == u32_max) return NULL_VAL;
        MapEntry* entry = &map->entries[index];
        if (IS_UNDEFINED(entry->key)) {
            return meth->setError("Invalid map iterator.");
        }
        return (entry->key);
    }},
    {"valueIteratorValue_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], map->capacity, "Iterator");
        if (index == u32_max) return NULL_VAL;
        MapEntry* entry = &map->entries[index];
        if (IS_UNDEFINED(entry->key)) {
            return meth->setError("Invalid map iterator.");
        }
        return (entry->value);
    }}};

CRD_CODE primitiveFuncList mapFuncs = {
    sizeof(mapMethods) / sizeof(mapMethods[0]),
    mapMethods};

CRD_CODE primitiveFuncList mapMetaFuncs = {
    sizeof(mapMetaMethods) / sizeof(mapMetaMethods[0]),
    mapMetaMethods};

CRD_CODE extern void initialize_core_map(CoreInterface* core) {
    core->vm->mapClass = core->setupBaseClass("Map", mapFuncs, mapMetaFuncs, core->empty);
}

} // namespace Cardinal// END FILE "core_map.cpp"
// BEGIN FILE "core_null.cpp"


namespace Cardinal {

CRD_CODE primitiveMap nullMethods[] = {
    {"!", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (TRUE_VAL);
    }},
    {"toString", [](PrimitiveInterface* meth, Value* args) -> Value {
        return (CONST_STRING(meth->vm, "null"));
    }}};

CRD_CODE primitiveFuncList nullFuncs = {
    sizeof(nullMethods) / sizeof(nullMethods[0]),
    nullMethods};

CRD_CODE extern void initialize_core_null(CoreInterface* core) {
    core->vm->nullClass = core->setupBaseClass("Null", nullFuncs, core->empty, core->empty);
}

} // namespace Cardinal// END FILE "core_null.cpp"
// BEGIN FILE "core_system.cpp"


#include <ctime>

namespace Cardinal {

CRD_CODE primitiveMap systemMeta[] = {
    {"clock", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL((double)clock() / CLOCKS_PER_SEC);
    }},
    {"gc()", [](PrimitiveInterface* meth, Value* args) -> Value {
        meth->vm->gc.collectGarbage(meth->vm);
        return NULL_VAL;
    }},
    {"writeString_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (meth->writeFn != NULL) meth->writeFn(AS_CSTRING(args[1]));
        return (args[1]);
    }}};

CRD_CODE primitiveFuncList systemMetaFuncs = {
    sizeof(systemMeta) / sizeof(systemMeta[0]),
    systemMeta};

CRD_CODE extern void initialize_core_system(CoreInterface* core) {
    core->setupBaseClass("System", core->empty, systemMetaFuncs, core->empty);
}

CRD_CODE primitiveMap metamMeta[] = {
    {"compile_(_,_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateString(meth, args[1], "Source code")) return NULL_VAL;
        if (!Validation::validateBool(meth, args[2], "isExpression")) return NULL_VAL;
        if (!Validation::validateBool(meth, args[3], "PrintErrors")) return NULL_VAL;
        // Look up the module surrounding the callsite. This is brittle. The -2 walks
        // up the callstack assuming that the meta module has one level of
        // indirection before hitting the user's code. Any change to meta may require
        // this constant to be tweaked.
        ObjFiber* currentFiber = meth->vm->fiber;
        ObjFn* fn = currentFiber->frames[currentFiber->numFrames - 2].closure->fn;
        ObjString* module = fn->module->name;
        ObjClosure* closure = meth->vm->compileSource(module->value, AS_CSTRING(args[1]), AS_BOOL(args[2]), AS_BOOL(args[3]));
        // Return the result. We can't use the public API for this since we have a
        // bare ObjClosure*.
        return (closure == nullptr) ? NULL_VAL : OBJ_VAL(closure);
    }},
    {"getModuleVariables_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        Value moduleValue = meth->vm->modules->get(args[1]);
        if (IS_UNDEFINED(moduleValue)) return NULL_VAL;
        ObjModule* module = AS_MODULE(moduleValue);
        ObjList* names = ObjList::create(meth->vm, module->variableNames.count);
        // Initialize the elements to null in case a collection happens when we
        // allocate the strings below.
        for (int i = 0; i < names->elements.count; i++) names->elements.data[i] = NULL_VAL;
        for (int i = 0; i < names->elements.count; i++) {
            names->elements.data[i] = OBJ_VAL(module->variableNames.data[i]);
        }
        return OBJ_VAL(names);
    }}};

CRD_CODE primitiveFuncList metaMetaFuncs = {
    sizeof(metamMeta) / sizeof(metamMeta[0]),
    metamMeta};

CRD_CODE extern void initialize_core_meta(CoreInterface* core) {
    core->setupBaseClass("Meta", core->empty, metaMetaFuncs, core->empty);
}

} // namespace Cardinal// END FILE "core_system.cpp"
// BEGIN FILE "foreign.cpp"


namespace Cardinal {

/**********************************************************
 * FOREIGN INTERFACE 
 *      [CALLING C FROM CARDINAL]
 *      [STORING C DATA]
 **********************************************************
*/

CRD_CODE static ObjModule* getCheckedModule(CardinalInterpreter* vm, const char* module) {
    ASSERT(name != nullptr, "Variable name cannot be nullptr.");
    if (module == nullptr) return vm->getModule(NULL_VAL);
    Value moduleName = ObjString::format(vm, "$", module);
    vm->pushRoot(AS_OBJ(moduleName));
    ObjModule* moduleObj = vm->getModule(moduleName);
    ASSERT(moduleObj != nullptr, "Could not find module.");
    vm->popRoot();  // moduleName.
    return moduleObj;
}

CRD_CODE void CardinalForeignInterface::foreignClass(const char* module, 
            const char* className, CardinalForeignClassMethods methods) {
    ObjModule* mod = getCheckedModule(this->vm, module);
    mod->defineForeignClass(this->vm, className, methods);
}

CRD_CODE void CardinalForeignInterface::foreignMethod(const char* module, const char* className, 
            bool isStatic, const char* signature, CardinalForeignMethodFn func) {
    int symbol = this->vm->methodNames.ensure(this->vm, signature, strlen(signature));
    ObjModule* mod = getCheckedModule(this->vm, module);
    mod->defineForeignMethod(this->vm, className, symbol, isStatic, func);
}

/**********************************************************
 * FOREIGN INTERFACE 
 *      [CALLING CARDINAL FROM C]
 **********************************************************
*/

CRD_CODE CardinalFunction CardinalMethodHandler::createCallHandle(const char* signature) {
    ASSERT(signature != nullptr, "Signature cannot be nullptr.");
    CardinalHandle* handle = this->vm->makeHandle(OBJ_VAL(this->vm->createFunctionCall(signature)));
    return CardinalFunction(this->vm, handle);
}

CRD_CODE bool CardinalMethodHandler::hasModule(const char* module) {
    return getCheckedModule(this->vm, module) != nullptr;
}

CRD_CODE bool CardinalMethodHandler::hasVariable(const char* module, const char* name) {
    ObjModule* moduleObj = getCheckedModule(this->vm, module);
    int variableSlot = moduleObj->variableNames.find(name, strlen(name));
    return variableSlot != -1;
}

CRD_CODE CardinalValue CardinalMethodHandler::getVariable(const char* module, const char* name) {
    ObjModule* moduleObj = getCheckedModule(this->vm, module);
    int variableSlot = moduleObj->variableNames.find(name, strlen(name));
    ASSERT(variableSlot != -1, "Could not find variable.");
    return {this->vm->makeHandle(moduleObj->variables.data[variableSlot]), this->vm};
}

CRD_CODE double CardinalMethodHandler::getSlotNum(int slot) {
    return AS_NUM(this->args->args[slot]);
}

CRD_CODE bool CardinalMethodHandler::getSlotBool(int slot) {
    return AS_BOOL(this->args->args[slot]);
}

CRD_CODE CardinalValue CardinalMethodHandler::getSlotValue(int slot) {
    return {this->vm->makeHandle(this->args->args[slot]), this->vm};
}

CRD_CODE void CardinalMethodHandler::setReturn(double val) {
    this->args->args[0] = NUM_VAL(val);
}

CRD_CODE void CardinalMethodHandler::setReturn(bool val) {
    this->args->args[0] = BOOL_VAL(val);
}

CRD_CODE void CardinalMethodHandler::setReturn() {
    this->args->args[0] = NULL_VAL;
}

CRD_CODE void CardinalMethodHandler::setReturn(const char* param, int length) {
    this->args->args[0] = ObjString::create(vm, param, length);
}

CRD_CODE void CardinalMethodHandler::setReturn(CardinalValue* param) {
    this->args->args[0] = param->obj->value;
}

CRD_CODE CardinalValue CardinalMethodHandler::initForeign(int size) {
    ObjClass* classObj = AS_CLASS(this->args->args[0]);
    ASSERT(classObj->numFields == -1, "Class must be a foreign class.");
    ObjForeign* foreign = ObjForeign::create(vm, classObj, size);
    return {this->vm->makeHandle(OBJ_VAL(foreign)), this->vm};
}

CRD_CODE void CardinalMethodHandler::interpret(const char* sourcePath, const char* source) {
    ObjFiber* current = this->vm->fiber;
    this->vm->interpret(sourcePath, source);
    this->vm->fiber = current;
}

/**********************************************************
 * CARDINAL VALUE
 **********************************************************
*/

CRD_CODE void CardinalValue::release() {
    if (this->obj == nullptr) return;
    CardinalHandle* handle = this->obj;
    // Update the VM's head pointer if we're releasing the first handle.
    if (this->vm->handles == handle) this->vm->handles = handle->next;
    // Unlink it from the list.
    if (handle->prev != nullptr) handle->prev->next = handle->next;
    if (handle->next != nullptr) handle->next->prev = handle->prev;
    // Clear it out. This isn't strictly necessary since we're going to free it,
    // but it makes for easier debugging.
    handle->prev = nullptr;
    handle->next = nullptr;
    handle->value = NULL_VAL;
    this->vm->deallocate<CardinalHandle>(handle);
    this->obj = nullptr;
}

CRD_CODE bool CardinalValue::getBool() {
    return AS_BOOL(this->obj->value);
}

CRD_CODE const char* CardinalValue::getBytes(int* length) {
    *length = AS_STRING(this->obj->value)->length;
    return AS_CSTRING(this->obj->value);
}

CRD_CODE double CardinalValue::getNum() {
    return AS_NUM(this->obj->value);
}

CRD_CODE void* CardinalValue::getForeign() {
    return AS_FOREIGN(this->obj->value)->data;
}

CRD_CODE void CardinalValue::makeList(int size) {
    this->obj->value = OBJ_VAL(ObjList::create(this->vm, size));
}

CRD_CODE void CardinalValue::makeMap() {
    this->obj->value = OBJ_VAL(ObjMap::create(this->vm));
}

/**********************************************************
 * CARDINAL FUNCTION
 **********************************************************
*/

CRD_CODE CardinalFunction::CardinalFunction(CardinalInterpreter* vm, CardinalHandle* val) {
    this->obj = val;
    this->vm = vm;
}

CRD_CODE LangResult CardinalFunction::call() {
    ObjFiber* handle = AS_FIBER(this->obj->value);
    ObjFiber* current = this->vm->fiber;
    LangResult result = this->vm->runInterpreter(handle);
    this->vm->fiber = current;
    if (handle->hasError()) {
        handle->stackTop[-1] = handle->error;

        handle->openUpvalues = NULL;
        handle->caller = NULL;
        handle->error = NULL_VAL;
        handle->state = FiberState::FIBER_OTHER;
    }
    handle->numFrames = 1;
    handle->frames[0].ip = AS_CLOSURE(handle->stack[0])->fn->code.data;
    // The first slot always holds the closure.
    handle->stackTop = handle->stack+1;
    return result;
}

CRD_CODE void CardinalFunction::pushSlot(double param) {
    AS_FIBER(this->obj->value)->pushStack(NUM_VAL(param));
}

CRD_CODE void CardinalFunction::pushSlot(bool param) {
    AS_FIBER(this->obj->value)->pushStack(BOOL_VAL(param));
}

CRD_CODE void CardinalFunction::pushSlot() {
    AS_FIBER(this->obj->value)->pushStack(NULL_VAL);
}

CRD_CODE void CardinalFunction::pushSlot(const char* bytes, int length) {
    AS_FIBER(this->obj->value)->pushStack(ObjString::create(vm, bytes, length));
}

CRD_CODE void CardinalFunction::pushSlot(CardinalValue* param) {
    AS_FIBER(this->obj->value)->pushStack(param->obj->value);
}

CRD_CODE CardinalValue CardinalFunction::getResult() {
    CardinalHandle* handle = this->vm->makeHandle(AS_FIBER(this->obj->value)->stackTop[0]);
    return {handle, this->vm};
}

CRD_CODE double CardinalFunction::getResultNum() {
    return AS_NUM(AS_FIBER(this->obj->value)->stackTop[0]);
}

CRD_CODE bool CardinalFunction::getResultBool() {
    return AS_NUM(AS_FIBER(this->obj->value)->stackTop[0]);
}

} // namespace Cardinal// END FILE "foreign.cpp"
// BEGIN FILE "garbage.cpp"

// BEGIN FILE "compiler.h"

// BEGIN FILE "statements.h"

// BEGIN FILE "variables.h"

// BEGIN FILE "codegen.h"


namespace Cardinal {
class Parser;

class CodeGenerator {
public:
    CodeGenerator();
    void init(Parser* parser, CardinalInterpreter* obj);

    void setFunction(ObjFn* fn);

    int emitByte(int byte);
    // Emits one bytecode instruction.
    void emitOp(Code instruction);
    // Emits one 16-bit argument, which will be written big endian.
    void emitShort(int arg);
    // Emits one bytecode instruction followed by a 8-bit argument. Returns the
    // index of the argument in the bytecode.
    int emitByteArg(Code instruction, int arg);
    // Emits one bytecode instruction followed by a 16-bit argument, which will be
    // written big endian.
    void emitShortArg(Code instruction, int arg);
    // Emits [instruction] followed by a placeholder for a jump offset. The
    // placeholder can be patched by calling [jumpPatch]. Returns the index of the
    // placeholder.
    int emitJump(Code instruction);
    // Replaces the placeholder argument for a previous CODE_JUMP or CODE_JUMP_IF
    // instruction with an offset that jumps to the current end of bytecode.
    void patchJump(int offset);
    // Compiles a method call with [numArgs] for a method with [name] with [length].
    void callMethod(int numArgs, const char* name, int length);
    // Creates a new constant for the current value and emits the bytecode to load
    // it from the constant table.
    void emitConstant(Value value);
    // Load a local variable from slot [slot]
    void loadLocal(int slot);
    // Adds [constant] to the constant pool and returns its index.
    int addConstant(Value constant);

    void popSlots(int popped);

    // The function being compiled.
    ObjFn* fn = nullptr;
    // The constants for the function being compiled.
    ObjMap* constants = nullptr;
private:
    CardinalInterpreter* obj;
    Parser* parser;

    // The current number of slots (locals and temporaries) in use.
    //
    // We use this and maxSlots to track the maximum number of additional slots
    // a function may need while executing. When the function is called, the
    // fiber will check to ensure its stack has enough room to cover that worst
    // case and grow the stack if needed.
    //
    // This value here doesn't include parameters to the function. Since those
    // are already pushed onto the stack by the caller and tracked there, we
    // don't need to double count them here.
    int numSlots = 1;

    // The maximum number of distinct constants that a function can contain. This
    // value is explicit in the bytecode since `CODE_CONSTANT` only takes a single
    // two-byte argument.
    static const int MAX_CONSTANTS = (1 << 16);

    // The maximum distance a CODE_JUMP or CODE_JUMP_IF instruction can move the
    // instruction pointer.
    static const int MAX_JUMP = (1 << 16);
};
} // namespace Cardinal// END FILE "codegen.h"

namespace Cardinal {
class Compiler;

// The different signature syntaxes for different kinds of methods.
enum SignatureType {
    // A name followed by a (possibly empty) parenthesized parameter list. Also
    // used for binary operators.
    SIG_METHOD,
    // Just a name. Also used for unary operators.
    SIG_GETTER,
    // A name followed by "=".
    SIG_SETTER,
    // A square bracketed parameter list.
    SIG_SUBSCRIPT,
    // A square bracketed parameter list followed by "=".
    SIG_SUBSCRIPT_SETTER,
    // A constructor initializer function. This has a distinct signature to
    // prevent it from being invoked directly outside of the constructor on the
    // metaclass.
    SIG_INITIALIZER
};

struct Signature {
    const char* name;
    int length;
    SignatureType type;
    int arity;
    Compiler* comp;

    // The maximum number of arguments that can be passed to a method. Note that
    // this limitation is hardcoded in other places in the VM, in particular, the
    // `CODE_CALL_XX` instructions assume a certain maximum number.
    static const int MAX_PARAMETERS = 16;
    // The maximum name of a method, not including the signature. This is an
    // arbitrary but enforced maximum just so we know how long the method name
    // strings need to be in the parser.
    static const int MAX_METHOD_NAME = 64;

    // The maximum length of a method signature. Signatures look like:
    //         foo          // Getter.
    //         foo()        // No-argument method.
    //         foo(_)       // One-argument method.
    //         foo(_,_)     // Two-argument method.
    //         init foo()   // Constructor initializer.
    // The maximum signature length takes into account the longest method name, the
    // maximum number of parameters with separators between them, "init ", and "()".
    static const int MAX_METHOD_SIGNATURE = (MAX_METHOD_NAME + (MAX_PARAMETERS * 2) + 6);

    Signature(const char* name, int length, SignatureType type, int arity, Compiler* p): name(name), length(length), type(type), arity(arity), comp(p) {};
    Signature(Compiler* p): comp(p) {}
    Signature(Compiler*p, SignatureType type);

    void call(Code instruction);
    // Compiles an (optional) argument list for a method call with [methodSignature]
    // and then calls it.
    void methodCall(Code instruction);
    // Parses a comma-separated list of arguments. Modifies [signature] to include
    // the arity of the argument list.
    // Parses the rest of a comma-separated parameter list after the opening
    // delimeter. Updates `arity` in [signature] with the number of parameters
    void finishArgOrParamList(bool isArgList = true);
    // The VM can only handle a certain number of parameters, so check that we
    // haven't exceeded that and give a usable error. 
    void validateNumParameters(int numArgs);
    // Compiles an optional setter parameter in a method [signature].
    // Returns `true` if it was a setter.
    bool maybeSetter();
    // Compiles a call whose name is the previously consumed token. This includes
    // getters, method calls with arguments, and setter calls.
    static void namedCall(Compiler* comp, bool canAssign, Code instruction);

    int signatureSymbol();
    void signatureToString(char name[Signature::MAX_METHOD_SIGNATURE], int* length);
    void signatureParameterList(char name[Signature::MAX_METHOD_SIGNATURE], int* length, int numParams, char leftBracket, char rightBracket);
};

struct Local {
    // The name of the local variable. This points directly into the original
    // source code string.
    const char* name;
    // The length of the local variable's name.
    int length;
    // The depth in the scope chain that this variable was declared at. Zero is
    // the outermost scope--parameters for a method, or the first local block in
    // top level code. One is the scope within that, etc.
    int depth;
    // If this local variable is being used as an upvalue.
    bool isUpvalue;
};

struct CompilerUpvalue {
    // True if this upvalue is capturing a local variable from the enclosing
    // function. False if it's capturing an upvalue.
    bool isLocal;
    // The index of the local or upvalue being captured in the enclosing function.
    int index;
};

// Describes where a variable is declared.
enum Scope {
    // A local variable in the current function.
    SCOPE_LOCAL,
    // A local variable declared in an enclosing function.
    SCOPE_UPVALUE,
    // A top-level module variable.
    SCOPE_MODULE
} ;

// A reference to a variable and the scope where it is defined. This contains
// enough information to emit correct code to load or store the variable.
struct Variable {
    // The stack slot, upvalue slot, or module symbol defining the variable.
    int index;
    // Where the variable is declared.
    Scope scope;
    Compiler* comp;

    Variable(Compiler* comp) : comp(comp) {}
    // Look up [name] in the current scope to see what variable it refers to.
    // Returns the variable either in local scope, or the enclosing function's
    // upvalue list. Does not search the module scope. Returns a variable with
    // index -1 if not found.
    Variable(Compiler* comp, const char* name, int length);
    // Emits the code to load [variable] onto the stack.
    void loadVariable();
    // Compiles a read or assignment to [variable].
    void bareName(bool canAssign);
    // Look up [name] in the current scope to see what variable it refers to.
    // Returns the variable either in module scope, local scope, or the enclosing
    // function's upvalue list. Returns a variable with index -1 if not found.
    static Variable resolveName(Compiler* comp, const char* name, int length);
};

// Bookkeeping information for compiling a class definition.
struct ClassInfo {
    ClassInfo(CardinalInterpreter* obj) {}
    // The name of the class.
    ObjString* name;
    // Attributes for the class itself
    ObjMap* classAttributes = nullptr;
    // Attributes for methods in this class
    ObjMap* methodAttributes = nullptr;
    // Symbol table for the fields of the class.
    SymbolTable fields;
    // Symbols for the methods defined by the class. Used to detect duplicate
    // method definitions.
    Buffer<int> methods;
    Buffer<int> staticMethods;
    // True if the class being compiled is a foreign class.
    bool isForeign;
    // True if the current method being compiled is static.
    bool inStatic;
    // The signature of the method being compiled.
    Signature* signature;

    // Emit the final ClassAttributes that exists at runtime
    void emitClassAttributes(Compiler* compiler, CodeGenerator* emit);
    // Methods are stored as method <-> attributes, so we have to have
    // an indirection to resolve for methods
    void emitAttributeMethods(Compiler* compiler, CodeGenerator* emit, ObjMap* attributes);
    // Emit the attributes in the give map onto the stack
    void emitAttributes(Compiler* compiler, CodeGenerator* emit, ObjMap* attributes);
};
} // namespace Cardinal// END FILE "variables.h"

namespace Cardinal {
// Returns the number of bytes for the arguments to the instruction 
// at [ip] in [fn]'s bytecode.
extern int getByteCountForArguments(const Buffer<u8>& bytecode, Buffer<Value>& constants, int ip);

/************************************************************************
 * EXPRESSIONS
 ************************************************************************
*/

// This table defines all of the parsing rules for the prefix and infix
// expressions in the grammar. Expressions are parsed using a Pratt parser.
// See: http://journal.stuffwithstuff.com/2011/03/19/pratt-parsers-expression-parsing-made-easy/

enum Precedence {
    PREC_NONE,
    PREC_LOWEST,
    PREC_ASSIGNMENT,    // =
    PREC_CONDITIONAL,   // ?:
    PREC_LOGICAL_OR,    // ||
    PREC_LOGICAL_AND,   // &&
    PREC_EQUALITY,      // == !=
    PREC_IS,            // is
    PREC_COMPARISON,    // < > <= >=
    PREC_BITWISE_OR,    // |
    PREC_BITWISE_XOR,   // ^
    PREC_BITWISE_AND,   // &
    PREC_BITWISE_SHIFT, // << >>
    PREC_RANGE,         // .. ...
    PREC_TERM,          // + -
    PREC_FACTOR,        // * / %
    PREC_UNARY,         // unary - ! ~
    PREC_CALL,          // . () []
    PREC_PRIMARY
};

struct GrammarRule;

typedef void (*GrammarFn)(GrammarRule*, bool canAssign);
typedef void (*SignatureFn)(GrammarRule*, Signature* signature);

struct GrammarRule {
    Compiler* comp = nullptr;
    Parser* parser = nullptr;

    GrammarFn prefix = nullptr;
    GrammarFn infix = nullptr;
    SignatureFn method = nullptr;
    Precedence precedence = PREC_NONE;
    const char* name = nullptr;

    GrammarRule() {}
    GrammarRule(GrammarFn prefix, GrammarFn infix, SignatureFn sign, Precedence prec, const char* name):
        prefix(prefix), infix(infix), method(sign), precedence(prec), name(name) {}

    void init(Compiler* comp);

    static GrammarRule rules[];
};

/************************************************************************
 * STATEMENTS & DEFINITIONS
 ************************************************************************
*/

class Statement {
public:
    Statement(Compiler* compiler);
    virtual void compile() {}
protected:
    Compiler* compiler;
};

class IfStatement : public Statement {
public:
    IfStatement(Compiler* compiler) : Statement(compiler) {};
    void compile();
};

// Bookkeeping information for the current loop being compiled.
class Loop : public Statement {
public:
    // Marks the beginning of a loop. Keeps track of the current instruction so we
    // know what to loop back to at the end of the body.
    Loop(Compiler* compiler);
protected:
    // Emits the [CODE_JUMP_IF] instruction used to test the loop condition and
    // potentially exit the loop. Keeps track of the instruction so we can patch it
    // later once we know where the end of the body is.
    void testExitLoop();
    // Compiles the body of the loop and tracks its extent so that contained "break"
    // statements can be handled correctly.
    void loopBody();
    // Ends the current innermost loop. Patches up all jumps and breaks now that
    // we know where the end of the loop is.
    void endLoop();
    // Marks the beginning of a loop. Keeps track of the current instruction so we
    // know what to loop back to at the end of the body.
    void startLoop();
    // Index of the argument for the CODE_JUMP_IF instruction used to exit the
    // loop. Stored so we can patch it once we know where the loop ends.
    int exitJump;
    // Index of the first instruction of the body of the loop.
    int body;
    // The loop enclosing this one, or NULL if this is the outermost loop.
    Loop* enclosing;
    CodeGenerator* emit;
public:
    // Index of the instruction that the loop should jump back to.
    int start;
    // Depth of the scope(s) that need to be exited if a break is hit inside the
    // loop.
    int scopeDepth;
};

class WhileStatement: public Loop {
public:
    WhileStatement(Compiler* compiler) : Loop(compiler) {};
    void compile();
};

// A for statement like:
//     for (i in sequence.expression) {
//       System.print(i)
//     }
// Is compiled to bytecode almost as if the source looked like this:
//     {
//       var seq_ = sequence.expression
//       var iter_
//       while (iter_ = seq_.iterate(iter_)) {
//         var i = seq_.iteratorValue(iter_)
//         System.print(i)
//       }
//     }
// It's not exactly this, because the synthetic variables `seq_` and `iter_`
// actually get names that aren't valid identfiers, but that's the basic
// idea.
// The important parts are:
// - The sequence expression is only evaluated once.
// - The .iterate() method is used to advance the iterator and determine if
//   it should exit the loop.
// - The .iteratorValue() method is used to get the value at the current
//   iterator position.
class ForStatement: public Loop {
public:
    ForStatement(Compiler* compiler) : Loop(compiler) {};
    void compile();
};

// Compiles a "var" variable definition statement.
class VariableDefinition : public Statement {
public:
    VariableDefinition(Compiler* compiler) : Statement(compiler) {};
    void compile();
};

// Compiles an "import" statement.
// An import compiles to a series of instructions. Given:
//     import "foo" for Bar, Baz
// We compile a single IMPORT_MODULE "foo" instruction to load the module
// itself. When that finishes executing the imported module, it leaves the
// ObjModule in vm->lastModule. Then, for Bar and Baz, we:
// * Declare a variable in the current scope with that name.
// * Emit an IMPORT_VARIABLE instruction to load the variable's value from the
//   other module.
// * Compile the code to store that value in the variable in this scope.
class ImportDefinition : public Statement {
public:
    ImportDefinition(Compiler* compiler) : Statement(compiler) {};
    void compile();
};

// Compiles a class definition. Assumes the "class" token has already been
// consumed (along with a possibly preceding "foreign" token).
class ClassDefinition : public Statement {
public:
    ClassDefinition(Compiler* compiler, bool isForeign) : Statement(compiler), isForeign(isForeign) {};
    void compile();
    // Creates a matching constructor method for an initializer with [signature]
    // and [initializerSymbol].
    // Construction is a two-stage process that involves two separate
    // methods. There is a static method that allocates a new instance of the class.
    // It then invokes an initializer method on the new instance, forwarding all of
    // the constructor arguments to it.
    // The allocator method always has a fixed implementation:
    //     CODE_CONSTRUCT - Replace the class in slot 0 with a new instance of it.
    //     CODE_CALL      - Invoke the initializer on the new instance.
    // This creates that method and calls the initializer with [initializerSymbol].
    void createConstructor(Signature* signature, int initializerSymbol);
    // Loads the enclosing class onto the stack and then binds the function already
    // on the stack as a method on that class.
    void defineMethod(Variable classVariable, bool isStatic, int methodSymbol);
    // Declares a method in the enclosing class with [signature].
    // Reports an error if a method with that signature is already declared.
    // Returns the symbol for the method.
    int declareMethod(Signature* signature, const char* name, int length);
    // Compiles a method definition inside a class body.
    // Returns `true` if it compiled successfully, or `false` if the method couldn't
    // be parsed.
    bool method(Variable classVariable);
private:
    bool isForeign;
};
} // namespace Cardinal// END FILE "statements.h"
// BEGIN FILE "parser.h"

#include <cstdio>

// BEGIN FILE "token.h"

namespace Cardinal {
enum TokenType {
    TOKEN_LEFT_PAREN,
    TOKEN_RIGHT_PAREN,
    TOKEN_LEFT_BRACKET,
    TOKEN_RIGHT_BRACKET,
    TOKEN_LEFT_BRACE,
    TOKEN_RIGHT_BRACE,
    TOKEN_COLON,
    TOKEN_DOT,
    TOKEN_DOTDOT,
    TOKEN_DOTDOTDOT,
    TOKEN_COMMA,
    TOKEN_STAR,
    TOKEN_SLASH,
    TOKEN_PERCENT,
    TOKEN_HASH,
    TOKEN_PLUS,
    TOKEN_MINUS,
    TOKEN_LTLT,
    TOKEN_GTGT,
    TOKEN_PIPE,
    TOKEN_PIPEPIPE,
    TOKEN_CARET,
    TOKEN_AMP,
    TOKEN_AMPAMP,
    TOKEN_BANG,
    TOKEN_TILDE,
    TOKEN_QUESTION,
    TOKEN_EQ,
    TOKEN_LT,
    TOKEN_GT,
    TOKEN_LTEQ,
    TOKEN_GTEQ,
    TOKEN_EQEQ,
    TOKEN_BANGEQ,

    TOKEN_BREAK,
    TOKEN_CONTINUE,
    TOKEN_CLASS,
    TOKEN_CONSTRUCT,
    TOKEN_ELSE,
    TOKEN_FALSE,
    TOKEN_FOR,
    TOKEN_FOREIGN,
    TOKEN_IF,
    TOKEN_IMPORT,
    TOKEN_AS,
    TOKEN_IN,
    TOKEN_IS,
    TOKEN_NULL,
    TOKEN_RETURN,
    TOKEN_STATIC,
    TOKEN_SUPER,
    TOKEN_THIS,
    TOKEN_TRUE,
    TOKEN_VAR,
    TOKEN_WHILE,

    TOKEN_FIELD,
    TOKEN_STATIC_FIELD,
    TOKEN_NAME,
    TOKEN_NUMBER,
    // A string literal without any interpolation, or the last section of a
    // string following the last interpolated expression.
    TOKEN_STRING,
    // A portion of a string literal preceding an interpolated expression. This
    // string:
    //     "a %(b) c %(d) e"
    // is tokenized to:
    //     TOKEN_INTERPOLATION "a "
    //     TOKEN_NAME          b
    //     TOKEN_INTERPOLATION " c "
    //     TOKEN_NAME          d
    //     TOKEN_STRING        " e"
    TOKEN_INTERPOLATION,
    TOKEN_LINE,
    TOKEN_ERROR,
    TOKEN_EOF
};
} // namespace Cardinal// END FILE "token.h"

namespace Cardinal {
/************************************************************************
 * LEXING
 ************************************************************************
*/

struct Token {
    Token() = default;
    TokenType type = TOKEN_ERROR;
    // The beginning of the token, pointing directly into the source.
    const char* start = nullptr;
    // The length of the token in characters.
    int length = 0;
    // The 1-based line where the token appears.
    int line = 1;
    // The parsed value if the token is a literal.
    Value value = NULL_VAL;
};

struct Keyword {
    const char* identifier;
    size_t length;
    TokenType tokenType;
};

class Lexer {
public:
    // The table of reserved words and their associated token types.
    static const Keyword keywords[];

    Lexer(CardinalInterpreter* manager, ObjModule* module, const char* source, bool printErrors);

    template<typename... Args>
    void printError(int line, const char* label,
                           const char* format, Args... args) {
        this->hasError = true;
        if (!this->printErrors) return;
        // Only report errors if there is a ErrorFn to handle them.
        if (this->vm->config.errorFn == NULL) return;
        // Format the label and message.
        char message[Lexer::ERROR_MESSAGE_SIZE];
        int length = sprintf(message, "%s: ", label);
        length += sprintf(message + length, format, args...);
        ASSERT(length < ERROR_MESSAGE_SIZE, "Error should not exceed buffer.");
        ObjString* module = this->module->name;
        const char* module_name = module ? module->value : "<unknown>";
        this->vm->config.errorFn(LangResult::COMPILE_ERROR,
                                   module_name, line, message);
    }

    // Outputs a lexical error.
    template<typename... Args>
    void lexError(const char* mes, Args... args) {
        printError(this->currentLine, "Error", mes, args...);
    }

    // Returns the current character the parser is sitting on.
    char nextChar(bool peek=false, int next=0);
    bool matchChar(char c);
    // Sets the parser's current token to the given [type] and current character
    // range.
    void makeToken(TokenType type);
    void twoCharToken(char c, TokenType two, TokenType one);
    // Skips the rest of a block comment.
    void skipBlockComment();
    // Reads the next character, which should be a hex digit (0-9, a-f, or A-F) and
    // returns its numeric value. If the character isn't a hex digit, returns -1.
    int readHexDigit();
    // Parses the numeric value of the current token.
    void makeNumber(bool isHex);
    // Finishes lexing a hexadecimal number literal.
    void readHexNumber();
    // Finishes lexing a number literal.
    void readNumber();
    // Finishes lexing an identifier. Handles reserved words.
    void readName(TokenType type, char firstChar);
    // Reads [digits] hex digits in a string literal and returns their number value.
    int readHexEscape(int digits, const char* description);
    // Reads a hex digit Unicode escape sequence in a string literal.
    void readUnicodeEscape(Buffer<u8>* string, int length);
    // Finishes lexing a raw """ """ string literal.
    void readRawString();
    // Finishes lexing a string literal.
    void readString();
    // Lex the next token and store it in [parser.next].
    void nextToken();

public:
    ObjModule* module;
    const char* source;
    // The beginning of the currently-being-lexed token in [source].
    const char* tokenStart;
    // The current character being lexed in [source].
    const char* currentChar;
    // The 1-based line number of [currentChar].
    int currentLine = 1;
    // The upcoming token.
    Token next;
    // The most recently lexed token.
    Token current;
    // The most recently consumed/advanced token.
    Token previous;
    // Needed to create String values
    CardinalInterpreter* vm;
    // The maximum depth that interpolation can nest. For example, this string has
    // three levels:
    //      "outside %(one + "%(two + "%(three)")")"
    static const int MAX_INTERPOLATION_NESTING = 8;
    // Tracks the lexing state when tokenizing interpolated strings.
    // Interpolated strings make the lexer not strictly regular: we don't know
    // whether a ")" should be treated as a RIGHT_PAREN token or as ending an
    // interpolated expression unless we know whether we are inside a string
    // interpolation and how many unmatched "(" there are. This is particularly
    // complex because interpolation can nest:
    //     " %( " %( inner ) " ) "
    // This tracks that state. The parser maintains a stack of ints, one for each
    // level of current interpolation nesting. Each value is the number of
    // unmatched "(" that are waiting to be closed.
    int parens[Lexer::MAX_INTERPOLATION_NESTING];
    int numParens = 0;
    // Whether compile errors should be printed to stderr or discarded.
    bool printErrors;
    // If a syntax or compile error has occurred.
    bool hasError = false;

    // The maximum length of an identifier. The only real reason for this limitation
    // is so that error messages mentioning variables can be stack allocated.
    static const int MAX_VARIABLE_NAME = 64;
    // The buffer size used to format a compile error message, excluding the header
    // with the module name and error location. Using a hardcoded buffer for this
    // is kind of hairy, but fortunately we can control what the longest possible
    // message is and handle that. Ideally, we'd use `snprintf()`, but that's not
    // available in standard C++98.
    static const int ERROR_MESSAGE_SIZE = (80 + Lexer::MAX_VARIABLE_NAME + 15);
};

/************************************************************************
 * PARSING
 ************************************************************************
*/

class Compiler;

class Parser {
public:
    Parser(CardinalInterpreter* vm, ObjModule* module, const char* source, bool printErrors);

    void nextToken();
    TokenType peek();
    TokenType peekNext();

    bool match(TokenType expected);
    void consume(TokenType expected, const char* errorMessage);
    bool matchLine();
    // Discards any newlines starting at the current token.
    void ignoreNewlines();
    // Consumes the current token. Emits an error if it is not a newline. Then discards any duplicate newlines following it.
    void consumeLine(const char* errorMessage);
    void allowLineBeforeDot();
    Value consumeLiteral(const char* message);
    bool matchAttribute(Compiler* comp);
    int getLine();

    // Outputs a compile or syntax error. This also marks the compilation as having
    // an error, which ensures that the resulting code will be discarded and never
    // run. This means that after calling error(), it's fine to generate whatever
    // invalid bytecode you want since it won't be used.
    // You'll note that most places that call error() continue to parse and compile
    // after that. That's so that we can try to find as many compilation errors in
    // one pass as possible instead of just bailing at the first one.
    template<typename... Args>
    void parseError(const char* format, Args... args) {
        Token* token = &this->lexer.previous;
        // If the parse error was caused by an error token, the lexer has already
        // reported it.
        if (token->type == TOKEN_ERROR) return;
        if (token->type == TOKEN_LINE) 
            this->lexer.printError(token->line, "Error at newline", format, args...);
        else if (token->type == TOKEN_EOF) 
            this->lexer.printError(token->line, "Error at end of file", format, args...);
        else {
            // Make sure we don't exceed the buffer with a very long token.
            char label[10 + Lexer::MAX_VARIABLE_NAME + 4 + 1];
            if (token->length <= Lexer::MAX_VARIABLE_NAME) {
                sprintf(label, "Error at '%.*s'", token->length, token->start);
            } else {
                sprintf(label, "Error at '%.*s...'", Lexer::MAX_VARIABLE_NAME, token->start);
            }
            this->lexer.printError(token->line, label, format, args...);
        }
    }
    bool hasError();
    // The most recently lexed token.
    Token* current;
    // The most recently consumed/advanced token.
    Token* previous;
    // The upcoming token.
    Token* next;
private:
    Lexer lexer;
};
} // namespace Cardinal// END FILE "parser.h"

namespace Cardinal {
// This module defines the compiler. It takes a string of source code
// and lexes, parses, and compiles it. We use a single-pass compiler. It
// does not build an actual AST during parsing and then consume that to
// generate code. Instead, the parser directly emits bytecode.
//
// This forces a few restrictions on the grammar and semantics of the language.
// Things like forward references and arbitrary lookahead are much harder. We
// get a lot in return for that, though.
//
// The implementation is much simpler since we don't need to define a bunch of
// AST data structures. More so, we don't have to deal with managing memory for
// AST objects. The compiler does almost no dynamic allocation while running.
//
// Compilation is also faster since we don't create a bunch of temporary data
// structures and destroy them after generating code.
class Compiler {
public:
    Compiler(CardinalInterpreter* obj, bool isMethod = false, Compiler* parent = nullptr, Parser* parser = nullptr);

    void init();

    // Finishes [compiler], which is compiling a function, method, or chunk of top
    // level code. If there is a parent compiler, then this emits code in the
    // parent compiler to load the resulting function.
    ObjFn* finalizeCompilation(const char* name, int length);

    // Compiles [source], a string of source code located in [module], to an
    // [ObjFn] that will execute that code when invoked. Returns `NULL` if the
    // source contains any syntax errors.
    // If [isExpression] is `true`, [source] should be a single expression, and
    // this compiles it to a function that evaluates and returns that expression.
    // Otherwise, [source] should be a series of top level statements.
    // If [printErrors] is `true`, any compile errors are output to stderr.
    // Otherwise, they are silently discarded.
    ObjFn* compile(ObjModule* module, const char* source, bool isExpression, bool printErrors);
    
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
    static void bindMethodCode(ObjClass* classObj, ObjFn* fn);

    // Reaches all of the heap-allocated objects in use by [compiler] (and all of
    // its parents) so that they are not collected by the GC.
    void markCompiler() {}

    // Parses an expression. Unlike statements, expressions leave a resulting value on the stack.
    void expression();

    // Compiles a "definition". These are the statements that bind new variables.
    // They can only appear at the top level of a block and are prohibited in places
    // like the non-curly body of an if or while.
    void definition();

    // Compiles a simple statement. These can only appear at the top-level or
    // within curly blocks. Simple statements exclude variable binding statements
    // like "var" and "class" which are not allowed directly in places like the
    // branches of an "if" statement.
    // Unlike expressions, statements do not leave a value on the stack.
    void statement();

    // The main entrypoint for the top-down operator precedence parser.
    void parsePrecedence(Precedence precedence);
    
    GrammarRule* getRule(TokenType type);

    // Parses a block body, after the initial "{" has been consumed.
    // Returns true if it was a expression body, false if it was a statement body.
    // (More precisely, returns true if a value was left on the stack. An empty
    // block returns false.)
    bool finishBlock();
    
    // Parses a method or function body, after the initial "{" has been consumed.
    // If [Compiler->isInitializer] is `true`, this is the body of a constructor
    // initializer. In that case, this adds the code to ensure it returns `this`.
    void finishBody();

    // Loads the receiver of the currently enclosing method. Correctly handles
    // functions defined inside methods.
    void loadThis();

    Compiler* getEnclosingClassCompiler();
    // Pushes the value for a module-level variable implicitly imported from core.
    void loadCoreVariable(const char* name);
    // Create a new local variable with [name]. Assumes the current scope is local
    // and the name is unique.
    int addLocal(const char* name, int length);
    // Attempts to look up the name in the local variables of [compiler]. If found,
    // returns its index, otherwise returns -1.
    int resolveLocal(const char* name, int length);
    // Attempts to look up [name] in the functions enclosing the one being compiled
    // by [compiler]. If found, it adds an upvalue for it to this compiler's list
    // of upvalues (unless it's already in there) and returns its index. If not
    // found, returns -1.
    // If the name is found outside of the immediately enclosing function, this
    // will flatten the closure and add upvalues to all of the intermediate
    // functions so that it gets walked down to this one.
    // If it reaches a method boundary, this stops and returns -1 since methods do
    // not close over local variables.
    int findUpvalue(const char* name, int length);
    // Adds an upvalue to [compiler]'s function with the given properties. Does not
    // add one if an upvalue for that variable is already in the list. Returns the
    // index of the upvalue.
    int addUpvalue(bool isLocal, int index);
    // Generates code to discard local variables at [depth] or greater. Does *not*
    // actually undeclare variables or pop any scopes, though. This is called
    // directly when compiling "break" statements to ditch the local variables
    // before jumping out of the loop even though they are still in scope *past*
    // the break instruction.
    // Returns the number of local variables that were eliminated.
    int discardLocals(int depth);
    // Declares a variable in the current scope whose name is the given token.
    // If [token] is `NULL`, uses the previously consumed token. Returns its symbol.
    int declareVariable(Token* token);
    // Parses a name token and declares a variable in the current scope with that
    // name. Returns its slot.
    int declareNamedVariable();
    // Stores a variable with the previously defined symbol in the current scope.
    void defineVariable(int symbol);
    // Starts a new local block scope.
    void pushScope();
    // Closes the last pushed block scope and discards any local variables declared
    // in that scope. This should only be called in a statement context where no
    // temporaries are still on the stack.
    void popScope();

    // Throw an error if any attributes were found preceding, 
    // and clear the attributes so the error doesn't keep happening.
    void disallowAttributes();
    // Add an attribute to a given group in the compiler attribues map
    void addToAttributeGroup(Value group, Value key, Value value);
    // Copy the current attributes stored in the compiler into the method specific
    // attributes for the current enclosingClass.
    // This also resets the counter, since the intent is to consume the attributes
    void copyMethodAttributes(bool isForeign, bool isStatic, const char* fullSignature, i32 length, ClassInfo* encl);
    // Copy the current attributes stored in the compiler into a destination map
    // This also resets the counter, since the intent is to consume the attributes
    void copyAttributes(ObjMap* into);

    // The maximum length of an identifier. The only real reason for this limitation
    // is so that error messages mentioning variables can be stack allocated.
    static const int MAX_VARIABLE_NAME = 64;

    // The maximum number of local (i.e. not module level) variables that can be
    // declared in a single function, method, or chunk of top level code. This is
    // the maximum number of variables in scope at one time, and spans block scopes.
    // Note that this limitation is also explicit in the bytecode. Since
    // `CODE_LOAD_LOCAL` and `CODE_STORE_LOCAL` use a single argument byte to
    // identify the local, only 256 can be in scope at one time.
    static const int MAX_LOCALS = 256;
    // The maximum number of upvalues (i.e. variables from enclosing functions)
    // that a function can close over.
    static const int MAX_UPVALUES = 256;
    // The currently in scope local variables.
    Local locals[Compiler::MAX_LOCALS];
    // The number of local variables currently in scope.
    int numLocals = 1;
    // The upvalues that this function has captured from outer scopes. The count
    // of them is stored in [numUpvalues].
    CompilerUpvalue upvalues[Compiler::MAX_UPVALUES];
    // The current level of block scope nesting, where zero is no nesting. A -1
    // here means top-level code is being compiled and there is no block scope
    // in effect at all. Any variables declared will be module-level.
    int scopeDepth;

    // The current innermost loop being compiled, or NULL if not in a loop.
    Loop* loop = nullptr;
    // If this is a compiler for a method, keeps track of the class enclosing it.
    ClassInfo* enclosingClass = nullptr;
    // Whether or not the compiler is for a constructor initializer
    bool isInitializer = false;

    // The number of attributes seen while parsing.
    // We track this separately as compile time attributes
    // are not stored, so we can't rely on attributes->count
    // to enforce an error message when attributes are used
    // anywhere other than methods or classes.
    int numAttributes = 0;
    // Attributes for the next class or method.
    ObjMap* attributes = nullptr;

    // The various compiler components
    CodeGenerator emit;
    Parser* parser;
    CardinalInterpreter* obj;

    ObjModule* module;
    Compiler* parent = nullptr;
};
}  // namespace Cardinal// END FILE "compiler.h"

#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
    #include <cstdio>
    #include <ctime>
#endif

namespace Cardinal {

    CRD_CODE void GarbageCollector::freeAll(CardinalInterpreter* vm) {
        Obj* obj = this->first;
        while (obj != nullptr) {
            Obj* next = obj->next;
            this->freeObj(vm, obj);
            obj = next;
        }
        // Free up the GC gray set.
        vm->config.reallocateFn(this->gray, 0, vm->config.userData);
    }

    CRD_CODE void GarbageCollector::collectGarbage(CardinalInterpreter* vm) {
    #if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
        printf("-- gc --\n");
        size_t before = this->bytesAllocated;
        double startTime = (double)clock() / CLOCKS_PER_SEC;
    #endif
        // Mark all reachable objects.
        // Reset this. As we mark objects, their size will be counted again so that
        // we can track how much memory is in use without needing to know the size
        // of each *freed* object.
        // This is important because when freeing an unmarked object, we don't always
        // know how much memory it is using. For example, when freeing an instance,
        // we need to know its class to know how big it is, but its class may have
        // already been freed.
        this->bytesAllocated = 0;
        this->grayRootObjects(vm);
        // Now that we have grayed the roots, do a depth-first search over all of the
        // reachable objects.
        this->blackenObjects(vm);
        // Collect the white objects.
        this->whiteOrFreeObjects(vm);
        // Calculate the next gc point, this is the current allocation plus
        // a configured percentage of the current allocation.
        this->nextGC = this->bytesAllocated + ((this->bytesAllocated * this->heapGrowthPercent) / 100);
        if (this->nextGC < this->minHeapSize) this->nextGC = this->minHeapSize;

    #if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
        double elapsed = ((double)clock() / CLOCKS_PER_SEC) - startTime;
        // Explicit cast because size_t has different sizes on 32-bit and 64-bit and
        // we need a consistent type for the format string.
        printf("GC %lu before, %lu after (%lu collected), next at %lu. Took %.3fms.\n",
            (unsigned long)before,
            (unsigned long)this->bytesAllocated,
            (unsigned long)(before - this->bytesAllocated),
            (unsigned long)this->nextGC,
            elapsed * 1000.0);
    #endif
    }

    CRD_CODE void GarbageCollector::grayRootObjects(CardinalInterpreter* vm) {
        this->grayObj(vm, (Obj*)vm->modules);
        // Temporary roots.
        for (int i = 0; i < vm->numTempRoots; i++) {
            this->grayObj(vm, vm->tempRoots[i]);
        }
        // The current fiber.
        this->grayObj(vm, (Obj*)vm->fiber);
        // The handles.
        for (CardinalHandle* handle = vm->handles;
            handle != nullptr;
            handle = handle->next) {
            this->grayValue(vm, handle->value);
        }
        // Any object the compiler is using (if there is one).
        if (vm->compiler != nullptr) this->markCompiler(vm);
        // Method names.
        vm->methodNames.blacken(vm);
    }

    CRD_CODE void GarbageCollector::whiteOrFreeObjects(CardinalInterpreter* vm) {
        Obj** obj = &this->first;
        while (*obj != nullptr) {
            if (!((*obj)->isDark)) {
                // This object wasn't reached, so remove it from the list and free it.
                Obj* unreached = *obj;
                *obj = unreached->next;
                this->freeObj(vm, unreached);
            } else {
                // This object was reached, so unmark it (for the next GC) and move on to
                // the next.
                (*obj)->isDark = false;
                obj = &(*obj)->next;
            }
        }
    }

    CRD_CODE void GarbageCollector::grayObj(CardinalInterpreter* vm, Obj* obj) {
        if (obj == nullptr) return;
        // Stop if the object is already darkened so we don't get stuck in a cycle.
        if (obj->isDark) return;
        // It's been reached.
        obj->isDark = true;
        // Add it to the gray list so it can be recursively explored for
        // more marks later.
        if (this->grayCount >= this->grayCapacity) {
            this->grayCapacity = this->grayCount * 2;
            this->gray = (Obj**)vm->config.reallocateFn(this->gray,
                                                    this->grayCapacity * sizeof(Obj*),
                                                    vm->config.userData);
        }
        this->gray[this->grayCount++] = obj;
    }

    CRD_CODE void GarbageCollector::grayValue(CardinalInterpreter* vm, Value value) {
        if (!IS_OBJ(value)) return;
        this->grayObj(vm, AS_OBJ(value));
    }

    CRD_CODE void GarbageCollector::grayBuffer(CardinalInterpreter* vm, Buffer<Value>* buffer) {
        for (int i = 0; i < buffer->count; i++) this->grayValue(vm, buffer->data[i]);
    }

    CRD_CODE void GarbageCollector::blackenClass(CardinalInterpreter* vm, ObjClass* classObj) {
        // The metaclass.
        this->grayObj(vm, (Obj*)classObj->obj.classObj);
        // The superclass.
        this->grayObj(vm, (Obj*)classObj->superclass);
        // Method function objects.
        for (int i = 0; i < classObj->methods.count; i++) {
            if (classObj->methods.data[i].type == MethodType::METHOD_BLOCK) {
                this->grayObj(vm, (Obj*)classObj->methods.data[i].as.closure);
            }
        }
        this->grayObj(vm, (Obj*)classObj->name);
        if (!IS_NULL(classObj->attributes)) this->grayObj(vm, AS_OBJ(classObj->attributes));
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjClass);
        this->bytesAllocated += classObj->methods.capacity * sizeof(Method);
    }

    CRD_CODE void GarbageCollector::blackenClosure(CardinalInterpreter* vm, ObjClosure* closure) {
        // Mark the function.
        this->grayObj(vm, (Obj*)closure->fn);
        // Mark the upvalues.
        for (int i = 0; i < closure->fn->numUpvalues; i++) {
            this->grayObj(vm, (Obj*)closure->upvalues[i]);
        }
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjClosure);
        this->bytesAllocated += sizeof(ObjUpvalue*) * closure->fn->numUpvalues;
    }

    CRD_CODE void GarbageCollector::blackenFiber(CardinalInterpreter* vm, ObjFiber* fiber) {
        // Stack functions.
        for (int i = 0; i < fiber->numFrames; i++) {
            this->grayObj(vm, (Obj*)fiber->frames[i].closure);
        }
        // Stack variables.
        for (Value* slot = fiber->stack; slot < fiber->stackTop; slot++) {
            this->grayValue(vm, *slot);
        }
        // Open upvalues.
        ObjUpvalue* upvalue = fiber->openUpvalues;
        while (upvalue != nullptr) {
            this->grayObj(vm, (Obj*)upvalue);
            upvalue = upvalue->next;
        }
        // The caller.
        this->grayObj(vm, (Obj*)fiber->caller);
        this->grayValue(vm, fiber->error);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjFiber);
        this->bytesAllocated += fiber->frameCapacity * sizeof(CallFrame);
        this->bytesAllocated += fiber->stackCapacity * sizeof(Value);
    }

    CRD_CODE void GarbageCollector::blackenFn(CardinalInterpreter* vm, ObjFn* fn) {
        // Mark the constants.
        this->grayBuffer(vm, &fn->constants);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjFn);
        this->bytesAllocated += sizeof(u8) * fn->code.capacity;
        this->bytesAllocated += sizeof(Value) * fn->constants.capacity;
        // The debug line number buffer.
        this->bytesAllocated += sizeof(int) * fn->code.capacity;
    }

    CRD_CODE void GarbageCollector::blackenForeign(CardinalInterpreter* vm, ObjForeign* foreign) {
        // Keep track of how much memory the foreign object uses. We can store
        // this in each foreign object, but it will balloon the size. We may not want
        // that much overhead. One option would be to let the foreign class register
        // a C function that returns a size for the object. That way the VM doesn't
        // always have to explicitly store it.
        this->bytesAllocated += sizeof(ObjForeign);
        this->bytesAllocated += sizeof(u8) * foreign->size;
    }

    CRD_CODE void GarbageCollector::blackenInstance(CardinalInterpreter* vm, ObjInstance* instance) {
        this->grayObj(vm, (Obj*)instance->obj.classObj);
        // Mark the fields.
        for (int i = 0; i < instance->obj.classObj->numFields; i++) {
            this->grayValue(vm, instance->fields[i]);
        }
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjInstance);
        this->bytesAllocated += sizeof(Value) * instance->obj.classObj->numFields;
    }

    CRD_CODE void GarbageCollector::blackenList(CardinalInterpreter* vm, ObjList* list) {
        // Mark the elements.
        this->grayBuffer(vm, &list->elements);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjList);
        this->bytesAllocated += sizeof(Value) * list->elements.capacity;
    }

    CRD_CODE void GarbageCollector::blackenMap(CardinalInterpreter* vm, ObjMap* map) {
        // Mark the entries.
        for (u32 i = 0; i < map->capacity; i++) {
            MapEntry* entry = &map->entries[i];
            if (IS_UNDEFINED(entry->key)) continue;
            this->grayValue(vm, entry->key);
            this->grayValue(vm, entry->value);
        }
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjMap);
        this->bytesAllocated += sizeof(MapEntry) * map->capacity;
    }

    CRD_CODE void GarbageCollector::blackenModule(CardinalInterpreter* vm, ObjModule* module) {
        // Top-level variables.
        for (int i = 0; i < module->variables.count; i++) {
            this->grayValue(vm, module->variables.data[i]);
        }
        module->variableNames.blacken(vm);
        this->grayObj(vm, (Obj*)module->name);
        this->grayObj(vm, (Obj*)module->foreignCls);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjModule);
    }

    CRD_CODE void GarbageCollector::blackenRange(CardinalInterpreter* vm, ObjRange* range) {
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjRange);
    }

    CRD_CODE void GarbageCollector::blackenString(CardinalInterpreter* vm, ObjString* string) {
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjString) + string->length + 1;
    }

    CRD_CODE void GarbageCollector::blackenUpvalue(CardinalInterpreter* vm, ObjUpvalue* upvalue) {
        // Mark the closed-over object (in case it is closed).
        this->grayValue(vm, upvalue->closed);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjUpvalue);
    }

    CRD_CODE void GarbageCollector::blackenForeignClass(CardinalInterpreter* vm, ObjForeignClass* classObj) {
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjForeignClass);
        this->bytesAllocated += sizeof(CardinalForeignMethodFn) * classObj->methods.capacity;
        this->bytesAllocated += sizeof(CardinalForeignMethodFn) * classObj->staticMethods.capacity;
    }

    CRD_CODE void GarbageCollector::blackenObject(CardinalInterpreter* vm, Obj* obj) {
    #if DEBUG_TRACE_MEMORY
        printf("mark ");
        Debug::dumpValue(OBJ_VAL(obj));
        printf(" @ %p\n", obj);
    #endif
        // Traverse the object's fields.
        switch (obj->type) {
            case ObjType::OBJ_CLASS:
                this->blackenClass(vm, (ObjClass*)obj);
                break;
            case ObjType::OBJ_CLOSURE:
                this->blackenClosure(vm, (ObjClosure*)obj);
                break;
            case ObjType::OBJ_FIBER:
                this->blackenFiber(vm, (ObjFiber*)obj);
                break;
            case ObjType::OBJ_FN:
                this->blackenFn(vm, (ObjFn*)obj);
                break;
            case ObjType::OBJ_FOREIGN:
                this->blackenForeign(vm, (ObjForeign*)obj);
                break;
            case ObjType::OBJ_INSTANCE:
                this->blackenInstance(vm, (ObjInstance*)obj);
                break;
            case ObjType::OBJ_LIST:
                this->blackenList(vm, (ObjList*)obj);
                break;
            case ObjType::OBJ_MAP:
                this->blackenMap(vm, (ObjMap*)obj);
                break;
            case ObjType::OBJ_MODULE:
                this->blackenModule(vm, (ObjModule*)obj);
                break;
            case ObjType::OBJ_RANGE:
                this->blackenRange(vm, (ObjRange*)obj);
                break;
            case ObjType::OBJ_STRING:
                this->blackenString(vm, (ObjString*)obj);
                break;
            case ObjType::OBJ_UPVALUE:
                this->blackenUpvalue(vm, (ObjUpvalue*)obj);
                break;
            case ObjType::OBJ_FOREIGNCLASS:
                this->blackenForeignClass(vm, (ObjForeignClass*)obj);
                break;
        }
    }

    CRD_CODE void GarbageCollector::blackenObjects(CardinalInterpreter* vm) {
        while (this->grayCount > 0) {
            // Pop an item from the gray stack.
            Obj* obj = this->gray[--this->grayCount];
            this->blackenObject(vm, obj);
        }
    }

    CRD_CODE void GarbageCollector::freeObj(CardinalInterpreter* vm, Obj* obj) {
    #if DEBUG_TRACE_MEMORY
        printf("free ");
        Debug::dumpValue(OBJ_VAL(obj));
        printf(" @ %p\n", obj);
    #endif
        switch (obj->type) {
            case ObjType::OBJ_CLASS:
                ((ObjClass*)obj)->methods.clear(vm);
                break;
            case ObjType::OBJ_FIBER: {
                ObjFiber* fiber = (ObjFiber*)obj;
                vm->deallocate<CallFrame>(fiber->frames);
                vm->deallocate<Value>(fiber->stack);
                break;
            }
            case ObjType::OBJ_FN: {
                ObjFn* fn = (ObjFn*)obj;
                fn->constants.clear(vm);
                fn->code.clear(vm);
                fn->debug->sourceLines.clear(vm);
                vm->deallocate<FnDebug>(fn->debug);
                vm->deallocate<char>(fn->debug->name);
                break;
            }
            case ObjType::OBJ_FOREIGN:
                ((ObjForeign*) obj)->freeForeign(vm);
                break;
            case ObjType::OBJ_LIST:
                ((ObjList*)obj)->elements.clear(vm);
                break;
            case ObjType::OBJ_MAP:
                vm->deallocate<MapEntry>(((ObjMap*)obj)->entries);
                break;
            case ObjType::OBJ_MODULE:
                ((ObjModule*)obj)->variables.clear(vm);
                ((ObjModule*)obj)->variableNames.clear(vm);
                break;
            case ObjType::OBJ_CLOSURE:
            case ObjType::OBJ_INSTANCE:
            case ObjType::OBJ_RANGE:
            case ObjType::OBJ_STRING:
            case ObjType::OBJ_UPVALUE:
            case ObjType::OBJ_FOREIGNCLASS:
                break;
        }
        vm->deallocate<Obj>(obj);
    }

    CRD_CODE void GarbageCollector::markCompiler(CardinalInterpreter* vm) {
        Compiler* compiler = vm->compiler;
        this->grayValue(vm, compiler->parser->current->value);
        this->grayValue(vm, compiler->parser->previous->value);
        this->grayValue(vm, compiler->parser->next->value);
        // Walk up the parent chain to mark the outer compilers too. The VM only
        // tracks the innermost one.
        do {
            this->grayObj(vm, (Obj*)compiler->emit.fn);
            this->grayObj(vm, (Obj*)compiler->emit.constants);
            this->grayObj(vm, (Obj*)compiler->attributes);
            if (compiler->enclosingClass != NULL) {
                compiler->enclosingClass->fields.blacken(vm);
                if (compiler->enclosingClass->methodAttributes != NULL) {
                    this->grayObj(vm, (Obj*)compiler->enclosingClass->methodAttributes);
                }
                if (compiler->enclosingClass->classAttributes != NULL) {
                    this->grayObj(vm, (Obj*)compiler->enclosingClass->classAttributes);
                }
            }
            compiler = compiler->parent;
        } while (compiler != NULL);
    }

} // namespace Cardinal// END FILE "garbage.cpp"
// BEGIN FILE "value.cpp"
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstring>


namespace Cardinal {

/**********************************************************
 * VALUE
 **********************************************************
*/

static inline u32 hashBits(u64 hash) {
    // From v8's ComputeLongHash() which in turn cites:
    // Thomas Wang, Integer Hash Functions.
    // http://www.concentric.net/~Ttwang/tech/inthash.htm
    hash = ~hash + (hash << 18);  // hash = (hash << 18) - hash - 1;
    hash = hash ^ (hash >> 31);
    hash = hash * 21;  // hash = (hash + (hash << 2)) + (hash << 4);
    hash = hash ^ (hash >> 11);
    hash = hash + (hash << 6);
    hash = hash ^ (hash >> 22);
    return (u32)(hash & 0x3fffffff);
}

// Generates a hash code for [num].
static inline u32 hashNumber(double num) {
    // Hash the raw bits of the value.
    return hashBits(ValueUtils::doubleToBits(num));
}

// Generates a hash code for [object].
static u32 hashObject(Obj* object) {
    switch (object->type) {
        case ObjType::OBJ_CLASS:
            // Classes just use their name.
            return hashObject((Obj*)((ObjClass*)object)->name);
            // Allow bare (non-closure) functions so that we can use a map to find
            // existing constants in a function's constant table. This is only used
            // internally. Since user code never sees a non-closure function, they
            // cannot use them as map keys.
        case ObjType::OBJ_FN: {
            ObjFn* fn = (ObjFn*)object;
            return hashNumber(fn->arity) ^ hashNumber(fn->code.count);
        }
        case ObjType::OBJ_RANGE: {
            ObjRange* range = (ObjRange*)object;
            return hashNumber(range->from) ^ hashNumber(range->to);
        }
        case ObjType::OBJ_STRING: return ((ObjString*)object)->hash;
        default:
            ASSERT(false, "Only immutable objects can be hashed.");
            return 0;
    }
}

// Generates a hash code for [value], which must be one of the built-in
// immutable types: null, bool, class, num, range, or string.
static u32 hashValue(Value value) {
#if NAN_TAGGING
    if (IS_OBJ(value)) return hashObject(AS_OBJ(value));
    // Hash the raw bits of the unboxed value.
    return hashBits(value);
#else
    switch (value.type) {
        case VAL_FALSE: return 0;
        case VAL_NULL: return 1;
        case VAL_NUM: return hashNumber(AS_NUM(value));
        case VAL_TRUE: return 2;
        case VAL_OBJ: return hashObject(AS_OBJ(value));
        default: UNREACHABLE();
    }
    return 0;
#endif
}

CRD_CODE bool ValueUtils::valuesEqual(Value a, Value b) {
    if (ValueUtils::valuesSame(a, b)) return true;
    // If we get here, it's only possible for two heap-allocated immutable objects
    // to be equal.
    if (!IS_OBJ(a) || !IS_OBJ(b)) return false;
    Obj* aObj = AS_OBJ(a);
    Obj* bObj = AS_OBJ(b);
    // Must be the same type.
    if (aObj->type != bObj->type) return false;
    switch (aObj->type) {
        case ObjType::OBJ_RANGE: {
            ObjRange* aRange = (ObjRange*)aObj;
            ObjRange* bRange = (ObjRange*)bObj;
            return aRange->from == bRange->from &&
                aRange->to == bRange->to &&
                aRange->isInclusive == bRange->isInclusive;
        }
        case ObjType::OBJ_STRING: {
            ObjString* aString = (ObjString*)aObj;
            ObjString* bString = (ObjString*)bObj;
            return aString->hash == bString->hash &&
                aString->equalsCString(bString->value, bString->length);
        }
        default:
            // All other types are only equal if they are same, which they aren't if
            // we get here.
            return false;
    }
}

/**********************************************************
 * OBJ
 **********************************************************
*/

CRD_CODE void Obj::init(CardinalInterpreter* vm, ObjType type, ObjClass* classObj) {
    this->type = type;
    this->isDark = false;
    this->classObj = classObj;
    this->next = vm->gc.first;
    vm->gc.first = this;
}

/**********************************************************
 * OBJSTRING
 **********************************************************
*/

CRD_CODE ObjString* ObjString::allocate(CardinalInterpreter* vm, size_t length) {
    ObjString* string = vm->allocateFlex<ObjString, char>(length + 1);
    string->obj.init(vm, ObjType::OBJ_STRING, vm->stringClass);
    string->length = (int)length;
    string->value[length] = '\0';
    return string;
}

// Calculates and stores the hash code for [string].
CRD_CODE void ObjString::hashString() {
    // FNV-1a hash. See: http://www.isthe.com/chongo/tech/comp/fnv/
    u32 hash = 2166136261u;
    // This is O(n) on the length of the string, but we only call this when a new
    // string is created. Since the creation is also O(n) (to copy/initialize all
    // the bytes), we allow this here.
    for (u32 i = 0; i < this->length; i++) {
        hash ^= this->value[i];
        hash *= 16777619;
    }
    this->hash = hash;
}

CRD_CODE Value ObjString::create(CardinalInterpreter* vm, const char* text, int length) {
    if (length < 0) length = strlen(text);
    // Allow NULL if the string is empty since byte buffers don't allocate any
    // characters for a zero-length string.
    ASSERT(length == 0 || text != NULL, "Unexpected NULL string.");
    ObjString* string = ObjString::allocate(vm, length);
    // Copy the string (if given one).
    if (length > 0 && text != NULL) memcpy(string->value, text, length);
    string->hashString();
    return OBJ_VAL(string);
}

CRD_CODE Value ObjString::createFromRange(CardinalInterpreter* vm, int start, u32 count, int step) {
    u8* from = (u8*)this->value;
    int length = 0;
    for (u32 i = 0; i < count; i++) {
        length += UTF8Coder::decodeNumBytes(from[start + i * step]);
    }
    ObjString* result = ObjString::allocate(vm, length);
    result->value[length] = '\0';
    u8* to = (u8*)result->value;
    for (u32 i = 0; i < count; i++) {
        int index = start + i * step;
        int codePoint = UTF8Coder::decode(from + index, this->length - index);
        if (codePoint != -1) {
            to += UTF8Coder::encode(codePoint, to);
        }
    }
    result->hashString();
    return OBJ_VAL(result);
}

CRD_CODE Value ObjString::createNum(CardinalInterpreter* vm, double value) {
    // Edge case: If the value is NaN or infinity, different versions of libc
    // produce different outputs (some will format it signed and some won't). To
    // get reliable output, handle it ourselves.
    if (isnan(value)) return CONST_STRING(vm, "nan");
    if (isinf(value)) {
        if (value > 0.0) return CONST_STRING(vm, "infinity");
        else return CONST_STRING(vm, "-infinity");
    }
    // This is large enough to hold any double converted to a string using
    // "%.14g". Example:
    //     -1.12345678901234e-1022
    // So we have:
    //  + 1 char for sign
    //  + 1 char for digit
    //  + 1 char for "."
    //  + 14 chars for decimal digits
    //  + 1 char for "e"
    //  + 1 char for "-" or "+"
    //  + 4 chars for exponent
    //  + 1 char for "\0"
    //  = 24
    char buffer[24];
    int length = sprintf(buffer, "%.14g", value);
    return ObjString::create(vm, buffer, length);
}

CRD_CODE Value ObjString::createFromCodePoint(CardinalInterpreter* vm, int value) {
    int length = UTF8Coder::encodeNumBytes(value);
    ASSERT(length != 0, "Value out of range.");
    ObjString* string = ObjString::allocate(vm, length);
    UTF8Coder::encode(value, (u8*)string->value);
    string->hashString();
    return OBJ_VAL(string);
}

CRD_CODE Value ObjString::createFromByte(CardinalInterpreter* vm, u8 value) {
    int length = 1;
    ObjString* string = ObjString::allocate(vm, length);
    string->value[0] = value;
    string->hashString();
    return OBJ_VAL(string);
}

CRD_CODE Value ObjString::format(CardinalInterpreter* vm, const char* format, ...) {
    va_list argList;
    // Calculate the length of the result string. Do this up front so we can
    // create the final string with a single allocation.
    va_start(argList, format);
    size_t totalLength = 0;
    for (const char* c = format; *c != '\0'; c++) {
        switch (*c) {
            case '$':
                totalLength += strlen(va_arg(argList, const char*));
                break;
            case '@':
                totalLength += AS_STRING(va_arg(argList, Value))->length;
                break;
            default:
                // Any other character is interpreted literally.
                totalLength++;
        }
    }
    va_end(argList);
    // Concatenate the string.
    ObjString* result = ObjString::allocate(vm, totalLength);
    va_start(argList, format);
    char* start = result->value;
    for (const char* c = format; *c != '\0'; c++) {
        switch (*c) {
            case '$': {
                const char* string = va_arg(argList, const char*);
                size_t length = strlen(string);
                memcpy(start, string, length);
                start += length;
                break;
            }
            case '@': {
                ObjString* string = AS_STRING(va_arg(argList, Value));
                memcpy(start, string->value, string->length);
                start += string->length;
                break;
            }
            default:
                // Any other character is interpreted literally.
                *start++ = *c;
        }
    }
    va_end(argList);
    result->hashString();
    return OBJ_VAL(result);
}

CRD_CODE Value ObjString::createCodePointAt(CardinalInterpreter* vm, u32 index) {
    ASSERT(index < this->length, "Index out of bounds.");
    int codePoint = UTF8Coder::decode((u8*)this->value + index,
                                    this->length - index);
    if (codePoint == -1) {
        // If it isn't a valid UTF-8 sequence, treat it as a single raw byte.
        char bytes[2];
        bytes[0] = this->value[index];
        bytes[1] = '\0';
        return ObjString::create(vm, bytes, 1);
    }
    return ObjString::createFromCodePoint(vm, codePoint);
}

CRD_CODE u32 ObjString::find(ObjString* needle, u32 start) {
    // Edge case: An empty needle is always found.
    if (needle->length == 0) return start;
    // If the needle goes past the haystack it won't be found.
    if (start + needle->length > this->length) return u32_max;
    // If the startIndex is too far it also won't be found.
    if (start >= this->length) return u32_max;
    // Pre-calculate the shift table. For each character (8-bit value), we
    // determine how far the search window can be advanced if that character is
    // the last character in the haystack where we are searching for the needle
    // and the needle doesn't match there.
    u32 shift[u8_max];
    u32 needleEnd = needle->length - 1;
    // By default, we assume the character is not the needle at all. In that case
    // case, if a match fails on that character, we can advance one whole needle
    // width since.
    for (u32 index = 0; index < u8_max; index++) {
        shift[index] = needle->length;
    }
    // Then, for every character in the needle, determine how far it is from the
    // end. If a match fails on that character, we can advance the window such
    // that it the last character in it lines up with the last place we could
    // find it in the needle.
    for (u32 index = 0; index < needleEnd; index++) {
        char c = needle->value[index];
        shift[(u8)c] = needleEnd - index;
    }
    // Slide the needle across the haystack, looking for the first match or
    // stopping if the needle goes off the end.
    char lastChar = needle->value[needleEnd];
    u32 range = this->length - needle->length;
    for (u32 index = start; index <= range;) {
        // Compare the last character in the haystack's window to the last character
        // in the needle. If it matches, see if the whole needle matches.
        char c = this->value[index + needleEnd];
        if (lastChar == c &&
            memcmp(this->value + index, needle->value, needleEnd) == 0) {
            // Found a match.
            return index;
        }
        // Otherwise, slide the needle forward.
        index += shift[(u8)c];
    }
    // Not found.
    return u32_max;
}

/**********************************************************
 * OBJUPVALUE
 **********************************************************
*/

CRD_CODE ObjUpvalue* ObjUpvalue::create(CardinalInterpreter* vm, Value* value) {
    ObjUpvalue* upvalue = vm->allocate<ObjUpvalue>();
    // Upvalues are never used as first-class objects, so don't need a class.
    upvalue->obj.init(vm, ObjType::OBJ_UPVALUE, NULL);
    upvalue->value = value;
    upvalue->closed = NULL_VAL;
    upvalue->next = NULL;
    return upvalue;
}

/**********************************************************
 * OBJFOREIGNCLASS
 **********************************************************
*/

CRD_CODE ObjForeignClass* ObjForeignClass::create(CardinalInterpreter* vm) {
    ObjForeignClass* cls = vm->allocate<ObjForeignClass>();
    // Upvalues are never used as first-class objects, so don't need a class.
    cls->obj.init(vm, ObjType::OBJ_FOREIGNCLASS, NULL);
    cls->classMethod = {nullptr, nullptr};
    cls->methods.init();
    cls->staticMethods.init();
    return cls;
}

CRD_CODE CardinalForeignMethodFn ObjForeignClass::getMethod(bool isStatic, int symbol) {
    Buffer<CardinalForeignMethodFn>* buff = (isStatic) ? &this->staticMethods : &this->methods;
    if (symbol >= buff->count) return nullptr;
    return buff->data[symbol];
}

CRD_CODE void ObjForeignClass::addMethod(CardinalInterpreter* vm, bool isStatic, int symbol, CardinalForeignMethodFn method) {
    if (isStatic && symbol >= this->staticMethods.count) 
        this->staticMethods.fill(vm, nullptr, symbol - this->staticMethods.count + 1);
    if (!isStatic && symbol >= this->methods.count) 
        this->methods.fill(vm, nullptr, symbol - this->methods.count + 1);
    if (isStatic) this->staticMethods.data[symbol] = method;
    else this->methods.data[symbol] = method;
}

/**********************************************************
 * OBJMODULE
 **********************************************************
*/

CRD_CODE ObjModule* ObjModule::create(CardinalInterpreter* vm, ObjString* name) {
    ObjModule* module = vm->allocate<ObjModule>();
    // Modules are never used as first-class objects, so don't need a class.
    module->obj.init(vm, ObjType::OBJ_MODULE, NULL);
    vm->pushRoot((Obj*)module);
    module->variables.init();
    module->variableNames.init();
    module->name = name;
    module->foreignCls = nullptr;
    vm->popRoot();
    return module;
}

CRD_CODE Value ObjModule::findVariable(CardinalInterpreter* vm, const char* name) {
    int symbol = this->variableNames.find(name, strlen(name));
    return this->variables.data[symbol];
}

CRD_CODE int ObjModule::declareVariable(CardinalInterpreter* vm, const char* name, size_t length, int line) {
    if (this->variables.count == ObjModule::MAX_MODULE_VARS) return -2;
    // Implicitly defined variables get a "value" that is the line where the
    // variable is first used. We'll use that later to report an error on the
    // right line.
    this->variables.write(vm, NUM_VAL(line));
    return this->variableNames.add(vm, name, length);
}

CRD_CODE int ObjModule::defineVariable(CardinalInterpreter* vm, const char* name, size_t length, Value value, int* line) {
    if (this->variables.count == ObjModule::MAX_MODULE_VARS) return -2;
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    // See if the variable is already explicitly or implicitly declared.
    int symbol = this->variableNames.find(name, length);
    if (symbol == -1) {
        // Brand new variable.
        symbol = this->variableNames.add(vm, name, length);
        this->variables.write(vm, value);
    } else if (IS_NUM(this->variables.data[symbol])) {
        // An implicitly declared variable's value will always be a number.
        // Now we have a real definition.
        if (line) *line = (int)AS_NUM(this->variables.data[symbol]);
        this->variables.data[symbol] = value;
        // If this was a localname we want to error if it was
        // referenced before this definition.
        if (Utils::isLocalName(name)) symbol = -3;
    } else {
        // Already explicitly declared.
        symbol = -1;
    }
    if (IS_OBJ(value)) vm->popRoot();
    return symbol;
}

CRD_CODE void ObjModule::defineForeignClass(CardinalInterpreter* vm, const char* className, 
            CardinalForeignClassMethods methods) {
    ObjForeignClass* foreign = this->ensureForeignClass(vm, className);
    foreign->classMethod = methods;
}

CRD_CODE void ObjModule::defineForeignMethod(CardinalInterpreter* vm, const char* className, 
            int symbol, bool isStatic, CardinalForeignMethodFn method) {
    ObjForeignClass* foreign = this->ensureForeignClass(vm, className);
    foreign->addMethod(vm, isStatic, symbol, method);
}

CRD_CODE ObjForeignClass* ObjModule::ensureForeignClass(CardinalInterpreter* vm, const char* className) {
    if (this->foreignCls == nullptr) this->foreignCls = ObjMap::create(vm);
    Value name = ObjString::create(vm, className);
    vm->pushRoot(AS_OBJ(name));
    ObjForeignClass* foreign = this->getForeignClass(vm, AS_STRING(name));
    if (foreign != nullptr) return foreign;    
    Value key = OBJ_VAL(ObjForeignClass::create(vm)); 
    vm->pushRoot(AS_OBJ(key));
    this->foreignCls->set(vm, name, key);
    vm->popRoot();
    vm->popRoot();
    return AS_FOREIGNCLASS(key);
}

CRD_CODE ObjForeignClass* ObjModule::getForeignClass(CardinalInterpreter* vm, ObjString* className) {
    if (this->foreignCls == nullptr) return nullptr;
    Value res = this->foreignCls->get(OBJ_VAL(className));
    if (!IS_UNDEFINED(res)) return AS_FOREIGNCLASS(res);
    return nullptr;
}

/**********************************************************
 * OBJFN
 **********************************************************
*/

CRD_CODE ObjFn* ObjFn::create(CardinalInterpreter* vm, ObjModule* module, int maxSlots) {
    FnDebug* debug = vm->allocate<FnDebug>();
    debug->name = NULL;
    debug->sourceLines.init();
    ObjFn* fn = vm->allocate<ObjFn>();
    fn->obj.init(vm, ObjType::OBJ_FN, vm->fnClass);
    fn->constants.init();
    fn->code.init();
    fn->module = module;
    fn->maxSlots = maxSlots;
    fn->numUpvalues = 0;
    fn->arity = 0;
    fn->debug = debug;
    return fn;
}

CRD_CODE void ObjFn::bindName(CardinalInterpreter* vm, const char* name, int length) {
    this->debug->name = vm->allocateArray<char>(length + 1);
    memcpy(this->debug->name, name, length);
    this->debug->name[length] = '\0';
}

/**********************************************************
 * OBJCLOSURE
 **********************************************************
*/

CRD_CODE ObjClosure* ObjClosure::create(CardinalInterpreter* vm, ObjFn* fn) {
    ObjClosure* closure = vm->allocateFlex<ObjClosure, ObjUpvalue>(fn->numUpvalues);
    closure->obj.init(vm, ObjType::OBJ_CLOSURE, vm->fnClass);
    closure->fn = fn;
    // Clear the upvalue array. We need to do this in case a GC is triggered
    // after the closure is created but before the upvalue array is populated.
    for (int i = 0; i < fn->numUpvalues; i++) closure->upvalues[i] = NULL;
    return closure;
}

/**********************************************************
 * OBJFIBER
 **********************************************************
*/

CRD_CODE ObjFiber* ObjFiber::create(CardinalInterpreter* vm, ObjClosure* closure) {
    // Allocate the arrays before the fiber in case it triggers a GC.
    CallFrame* frames = vm->allocateArray<CallFrame>(ObjFiber::INITIAL_CALL_FRAMES);
    // Add one slot for the unused implicit receiver slot that the compiler
    // assumes all functions have.
    int stackCapacity = closure == NULL ? 1
                            : Utils::powerOf2Ceil(closure->fn->maxSlots + 1);
    Value* stack = vm->allocateArray<Value>(stackCapacity);
    ObjFiber* fiber = vm->allocate<ObjFiber>();
    fiber->obj.init(vm, ObjType::OBJ_FIBER, vm->fiberClass);
    fiber->stack = stack;
    fiber->stackTop = fiber->stack;
    fiber->stackCapacity = stackCapacity;
    fiber->frames = frames;
    fiber->frameCapacity = ObjFiber::INITIAL_CALL_FRAMES;
    fiber->numFrames = 0;
    fiber->openUpvalues = NULL;
    fiber->caller = NULL;
    fiber->error = NULL_VAL;
    fiber->state = FiberState::FIBER_OTHER;
    if (closure != NULL) {
        // Initialize the first call frame.
        fiber->appendCallFrame(vm, closure, fiber->stack);
        // The first slot always holds the closure.
        fiber->stackTop[0] = OBJ_VAL(closure);
        fiber->stackTop++;
    }
    return fiber;
}

CRD_CODE void ObjFiber::ensureStack(CardinalInterpreter* vm, int needed) {
    if (this->stackCapacity >= needed) return;
    int capacity = Utils::powerOf2Ceil(needed);
    Value* oldStack = this->stack;
    this->stack = (Value*)vm->reallocate(this->stack,
                                        sizeof(Value) * this->stackCapacity,
                                        sizeof(Value) * capacity);
    this->stackCapacity = capacity;
    // If the reallocation moves the stack, then we need to recalculate every
    // pointer that points into the old stack to into the same relative distance
    // in the new stack. We have to be a little careful about how these are
    // calculated because pointer subtraction is only well-defined within a
    // single array, hence the slightly redundant-looking arithmetic below.
    if (this->stack != oldStack) {
        // Stack pointer for each call frame.
        for (int i = 0; i < this->numFrames; i++) {
            CallFrame* frame = &this->frames[i];
            frame->stackStart = this->stack + (frame->stackStart - oldStack);
        }
        // Open upvalues.
        for (ObjUpvalue* upvalue = this->openUpvalues;
            upvalue != NULL;
            upvalue = upvalue->next) {
            upvalue->value = this->stack + (upvalue->value - oldStack);
        }
        this->stackTop = this->stack + (this->stackTop - oldStack);
    }
}

CRD_CODE ObjUpvalue* ObjFiber::captureUpvalue(CardinalInterpreter* vm, Value* local) {
    // If there are no open upvalues at all, we must need a new one.
    if (this->openUpvalues == NULL) {
        this->openUpvalues = ObjUpvalue::create(vm, local);
        return this->openUpvalues;
    }
    ObjUpvalue* prevUpvalue = NULL;
    ObjUpvalue* upvalue = this->openUpvalues;
    // Walk towards the bottom of the stack until we find a previously existing
    // upvalue or pass where it should be.
    while (upvalue != NULL && upvalue->value > local) {
        prevUpvalue = upvalue;
        upvalue = upvalue->next;
    }
    // Found an existing upvalue for this local.
    if (upvalue != NULL && upvalue->value == local) return upvalue;
    // We've walked past this local on the stack, so there must not be an
    // upvalue for it already. Make a new one and link it in in the right
    // place to keep the list sorted.
    ObjUpvalue* createdUpvalue = ObjUpvalue::create(vm, local);
    // The new one is the first one in the list.
    if (prevUpvalue == NULL) this->openUpvalues = createdUpvalue;
    else prevUpvalue->next = createdUpvalue;
    createdUpvalue->next = upvalue;
    return createdUpvalue;
}

CRD_CODE void ObjFiber::closeUpvalues(Value* last) {
    while (this->openUpvalues != NULL && this->openUpvalues->value >= last) {
        ObjUpvalue* upvalue = this->openUpvalues;
        // Move the value into the upvalue itself and point the upvalue to it.
        upvalue->closed = *upvalue->value;
        upvalue->value = &upvalue->closed;
        // Remove it from the open upvalue list.
        this->openUpvalues = upvalue->next;
    }
}

/**********************************************************
 * OBJCLASS
 **********************************************************
*/

CRD_CODE ObjClass* ObjClass::createSingleClass(CardinalInterpreter* vm, int numFields, ObjString* name) {
    ObjClass* classObj = vm->allocate<ObjClass>();
    classObj->obj.init(vm, ObjType::OBJ_CLASS, NULL);
    classObj->superclass = NULL;
    classObj->numFields = numFields;
    classObj->name = name;
    classObj->attributes = NULL_VAL;
    vm->pushRoot((Obj*)classObj);
    classObj->methods.init();
    vm->popRoot();
    return classObj;
}

CRD_CODE void ObjClass::bindSuperclass(CardinalInterpreter* vm, ObjClass* superclass) {
    ASSERT(superclass != NULL, "Must have superclass.");
    this->superclass = superclass;
    // Include the superclass in the total number of fields.
    if (this->numFields != -1) {
        this->numFields += superclass->numFields;
    } else {
        ASSERT(superclass->numFields == 0,
            "A foreign class cannot inherit from a class with fields.");
    }
    // Inherit methods from its superclass.
    for (int i = 0; i < superclass->methods.count; i++) {
        this->bindMethod(vm, i, superclass->methods.data[i]);
    }
}

CRD_CODE ObjClass* ObjClass::create(CardinalInterpreter* vm, ObjClass* superclass, int numFields, ObjString* name) {
    // Create the metaclass.
    Value metaclassName = ObjString::format(vm, "@ metaclass", OBJ_VAL(name));
    vm->pushRoot(AS_OBJ(metaclassName));
    ObjClass* metaclass = ObjClass::createSingleClass(vm, 0, AS_STRING(metaclassName));
    metaclass->obj.classObj = vm->classClass;
    vm->popRoot();
    // Make sure the metaclass isn't collected when we allocate the class.
    vm->pushRoot((Obj*)metaclass);
    // Metaclasses always inherit Class and do not parallel the non-metaclass
    // hierarchy.
    metaclass->bindSuperclass(vm, vm->classClass);
    ObjClass* classObj = ObjClass::createSingleClass(vm, numFields, name);
    // Make sure the class isn't collected while the inherited methods are being
    // bound.
    vm->pushRoot((Obj*)classObj);
    classObj->obj.classObj = metaclass;
    classObj->bindSuperclass(vm, superclass);
    vm->popRoot();
    vm->popRoot();
    return classObj;
}

CRD_CODE void ObjClass::bindMethod(CardinalInterpreter* vm, int symbol, Method method) {
    // Make sure the buffer is big enough to contain the symbol's index.
    if (symbol >= this->methods.count) {
        this->methods.fill(vm, Method(), symbol - this->methods.count + 1);
    }
    this->methods.data[symbol] = method;
}

/**********************************************************
 * OBJFOREIGN
 **********************************************************
*/

CRD_CODE ObjForeign* ObjForeign::create(CardinalInterpreter* vm, ObjClass* classObj, size_t size) {
    ObjForeign* object = vm->allocateFlex<ObjForeign, u8>(size);
    object->obj.init(vm, ObjType::OBJ_FOREIGN, classObj);
    object->size = size;
    // Zero out the bytes.
    memset(object->data, 0, size);
    return object;
}

CRD_CODE void ObjForeign::freeForeign(CardinalInterpreter* vm) {
    int symbol = vm->methodNames.find("<finalize>", 10);
    ASSERT(symbol != -1, "Should have defined <finalize> symbol.");
    // If there are no finalizers, don't finalize it.
    if (symbol == -1) return;
    // If the class doesn't have a finalizer, bail out.
    ObjClass* classObj = this->obj.classObj;
    if (symbol >= classObj->methods.count) return;
    Method* method = &classObj->methods.data[symbol];
    if (method->type == MethodType::METHOD_NONE) return;
    ASSERT(method->type == MethodType::METHOD_FOREIGN, "Finalizer should be foreign.");
    CardinalFinalizerFn finalizer = (CardinalFinalizerFn)method->as.foreign;
    finalizer(this->data);
}

/**********************************************************
 * OBJINSTANCE
 **********************************************************
*/

CRD_CODE ObjInstance* ObjInstance::create(CardinalInterpreter* vm, ObjClass* classObj) {
    ObjInstance* instance = vm->allocateFlex<ObjInstance, Value>(classObj->numFields);
    instance->obj.init(vm, ObjType::OBJ_INSTANCE, classObj);
    // Initialize fields to null.
    for (int i = 0; i < classObj->numFields; i++) instance->fields[i] = NULL_VAL;
    return instance;
}

/**********************************************************
 * OBJLIST
 **********************************************************
*/

CRD_CODE ObjList* ObjList::create(CardinalInterpreter* vm, u32 numElements) {
    // Allocate this before the list object in case it triggers a GC which would
    // free the list.
    Value* elements = NULL;
    if (numElements > 0) {
        elements = vm->allocateArray<Value>(numElements);
    }
    ObjList* list = vm->allocate<ObjList>();
    list->obj.init(vm, ObjType::OBJ_LIST, vm->listClass);
    list->elements.capacity = numElements;
    list->elements.count = numElements;
    list->elements.data = elements;
    return list;
}

CRD_CODE void ObjList::insert(CardinalInterpreter* vm, Value value, u32 index) {
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    // Add a slot at the end of the list.
    this->elements.write(vm, NULL_VAL);
    if (IS_OBJ(value)) vm->popRoot();
    // Shift the existing elements down.
    for (u32 i = this->elements.count - 1; i > index; i--) {
        this->elements.data[i] = this->elements.data[i - 1];
    }
    // Store the new element.
    this->elements.data[index] = value;
}

CRD_CODE int ObjList::indexOf(CardinalInterpreter* vm, Value value) {
    int count = this->elements.count;
    for (int i = 0; i < count; i++) {
        Value item = this->elements.data[i];
        if (ValueUtils::valuesEqual(item, value)) return i;
    }
    return -1;
}

CRD_CODE Value ObjList::removeAt(CardinalInterpreter* vm, u32 index) {
    Value removed = this->elements.data[index];
    if (IS_OBJ(removed)) vm->pushRoot(AS_OBJ(removed));
    // Shift items up.
    for (int i = index; i < this->elements.count - 1; i++) {
        this->elements.data[i] = this->elements.data[i + 1];
    }
    // If we have too much excess capacity, shrink it.
    if (this->elements.capacity / ObjList::GROW_FACTOR >= this->elements.count) {
        this->elements.data = (Value*)vm->reallocate(this->elements.data,
                                                    sizeof(Value) * this->elements.capacity,
                                                    sizeof(Value) * (this->elements.capacity / ObjList::GROW_FACTOR));
        this->elements.capacity /= ObjList::GROW_FACTOR;
    }
    if (IS_OBJ(removed)) vm->popRoot();
    this->elements.count--;
    return removed;
}

/**********************************************************
 * OBJMAP
 **********************************************************
*/

CRD_CODE ObjMap* ObjMap::create(CardinalInterpreter* vm) {
    ObjMap* map = vm->allocate<ObjMap>();
    map->obj.init(vm, ObjType::OBJ_MAP, vm->mapClass);
    map->capacity = 0;
    map->count = 0;
    map->entries = nullptr;
    return map;
}

CRD_CODE bool ObjMap::findEntry(Value key, MapEntry** result) {
    // If there is no entry array (an empty map), we definitely won't find it.
    if (this->capacity == 0) return false;
    // Figure out where to insert it in the table. Use open addressing and
    // basic linear probing.
    u32 startIndex = hashValue(key) % this->capacity;
    u32 index = startIndex;
    // If we pass a tombstone and don't end up finding the key, its entry will
    // be re-used for the insert.
    MapEntry* tombstone = NULL;
    // Walk the probe sequence until we've tried every slot.
    do {
        MapEntry* entry = &this->entries[index];
        if (IS_UNDEFINED(entry->key)) {
            // If we found an empty slot, the key is not in the table. If we found a
            // slot that contains a deleted key, we have to keep looking.
            if (IS_FALSE(entry->value)) {
                // We found an empty slot, so we've reached the end of the probe
                // sequence without finding the key. If we passed a tombstone, then
                // that's where we should insert the item, otherwise, put it here at
                // the end of the sequence.
                *result = tombstone != NULL ? tombstone : entry;
                return false;
            } else {
                // We found a tombstone. We need to keep looking in case the key is
                // after it, but we'll use this entry as the insertion point if the
                // key ends up not being found.
                if (tombstone == NULL) tombstone = entry;
            }
        } else if (ValueUtils::valuesEqual(entry->key, key)) {
            // We found the key.
            *result = entry;
            return true;
        }
        // Try the next slot.
        index = (index + 1) % this->capacity;
    } while (index != startIndex);
    // If we get here, the table is full of tombstones. Return the first one we
    // found.
    ASSERT(tombstone != NULL, "Map should have tombstones or empty entries.");
    *result = tombstone;
    return false;
}

CRD_CODE bool ObjMap::insertEntry(Value key, Value value) {
    ASSERT(this->entries != NULL, "Should ensure capacity before inserting.");
    MapEntry* entry;
    if (this->findEntry(key, &entry)) {
        // Already present, so just replace the value.
        entry->value = value;
        return false;
    } else {
        entry->key = key;
        entry->value = value;
        return true;
    }
}

CRD_CODE void ObjMap::resizeMap(CardinalInterpreter* vm, u32 capacity) {
    // Create the new empty hash table.
    MapEntry* entries = vm->allocateArray<MapEntry>(capacity);
    for (u32 i = 0; i < capacity; i++) {
        entries[i].key = UNDEFINED_VAL;
        entries[i].value = FALSE_VAL;
    }
    // Re-add the existing entries.
    MapEntry* oldentries = this->entries;
    u32 oldcapacity = this->capacity;
    this->entries = entries;
    this->capacity = capacity;
    if (oldcapacity > 0) {
        for (u32 i = 0; i < oldcapacity; i++) {
            MapEntry* entry = &oldentries[i];
            // Don't copy empty entries or tombstones.
            if (IS_UNDEFINED(entry->key)) continue;
            this->insertEntry(entry->key, entry->value);
        }
    }
    // Replace the array.
    vm->deallocate<MapEntry>(oldentries);
}

CRD_CODE Value ObjMap::get(Value key) {
    MapEntry* entry;
    if (this->findEntry(key, &entry)) return entry->value;
    return UNDEFINED_VAL;
}

CRD_CODE void ObjMap::set(CardinalInterpreter* vm, Value key, Value value) {
    // If the map is getting too full, make room first.
    if (this->count + 1 > this->capacity * ObjMap::MAP_LOAD_PERCENT / 100) {
        // Figure out the new hash table size.
        u32 capacity = this->capacity * ObjMap::GROW_FACTOR;
        if (capacity < ObjMap::MIN_CAPACITY) capacity = ObjMap::MIN_CAPACITY;
        this->resizeMap(vm, capacity);
    }
    // A new key was added.
    if (this->insertEntry(key, value)) this->count++;
}

CRD_CODE void ObjMap::clear(CardinalInterpreter* vm) {
    vm->deallocate<MapEntry>(this->entries);
    this->entries = NULL;
    this->capacity = 0;
    this->count = 0;
}

CRD_CODE Value ObjMap::removeKey(CardinalInterpreter* vm, Value key) {
    MapEntry* entry;
    if (!this->findEntry(key, &entry)) return NULL_VAL;
    // Remove the entry from the map. Set this value to true, which marks it as a
    // deleted slot. When searching for a key, we will stop on empty slots, but
    // continue past deleted slots.
    Value value = entry->value;
    entry->key = UNDEFINED_VAL;
    entry->value = TRUE_VAL;
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    this->count--;
    // Removed the last item, so free the array.
    if (this->count == 0) this->clear(vm);
    else if (this->capacity > ObjMap::MIN_CAPACITY &&
            this->count < this->capacity / ObjMap::GROW_FACTOR * ObjMap::MAP_LOAD_PERCENT / 100) {
        u32 capacity = this->capacity / ObjMap::GROW_FACTOR;
        if (capacity < ObjMap::MIN_CAPACITY) capacity = ObjMap::MIN_CAPACITY;
        // The map is getting empty, so shrink the entry array back down.
        this->resizeMap(vm, capacity);
    }
    if (IS_OBJ(value)) vm->popRoot();
    return value;
}

/**********************************************************
 * OBJRANGE
 **********************************************************
*/

CRD_CODE ObjRange* ObjRange::create(CardinalInterpreter* vm, double from, double to, bool isInclusive) {
    ObjRange* range = vm->allocate<ObjRange>();
    range->obj.init(vm, ObjType::OBJ_RANGE, vm->rangeClass);
    range->from = from;
    range->to = to;
    range->isInclusive = isInclusive;
    return range;
}

} // namespace cardinal// END FILE "value.cpp"
// BEGIN FILE "utils.cpp"

namespace Cardinal {

CRD_CODE int SymbolTable::add(CardinalInterpreter* vm, const char* name, u32 length) {
    ObjString* symbol = AS_STRING(ObjString::create(vm, name, length));
    vm->pushRoot(&symbol->obj);
    this->write(vm, symbol);
    vm->popRoot();
    return this->count - 1;
}

CRD_CODE int SymbolTable::ensure(CardinalInterpreter* vm, const char* name, u32 length) {
    // See if the symbol is already defined.
    int existing = this->find(name, length);
    if (existing != -1) return existing;
    // New symbol, so add it.
    return this->add(vm, name, length);
}

CRD_CODE int SymbolTable::find(const char* name, u32 length) const {
    for (int i = 0; i < this->count; i++) {
        if (this->data[i]->equalsCString(name, length)) return i;
    }
    return -1;
}

CRD_CODE void SymbolTable::blacken(CardinalInterpreter* vm) {
    for (int i = 0; i < this->count; i++) {
        vm->gc.grayObj(vm, &this->data[i]->obj);
    }
    // Keep track of how much memory is still in use.
    vm->gc.bytesAllocated += this->capacity * sizeof(*this->data);
}

CRD_CODE int UTF8Coder::encodeNumBytes(int value) {
    ASSERT(value >= 0, "Cannot encode a negative value.");
    if (value <= 0x7f) return 1;
    if (value <= 0x7ff) return 2;
    if (value <= 0xffff) return 3;
    if (value <= 0x10ffff) return 4;
    return 0;
}

CRD_CODE int UTF8Coder::encode(int value, u8* bytes) {
    if (value <= 0x7f) {
        // Single byte (i.e. fits in ASCII).
        *bytes = value & 0x7f;
        return 1;
    } else if (value <= 0x7ff) {
        // Two byte sequence: 110xxxxx 10xxxxxx.
        *bytes = 0xc0 | ((value & 0x7c0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 2;
    } else if (value <= 0xffff) {
        // Three byte sequence: 1110xxxx 10xxxxxx 10xxxxxx.
        *bytes = 0xe0 | ((value & 0xf000) >> 12);
        bytes++;
        *bytes = 0x80 | ((value & 0xfc0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 3;
    } else if (value <= 0x10ffff) {
        // Four byte sequence: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx.
        *bytes = 0xf0 | ((value & 0x1c0000) >> 18);
        bytes++;
        *bytes = 0x80 | ((value & 0x3f000) >> 12);
        bytes++;
        *bytes = 0x80 | ((value & 0xfc0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 4;
    }
    // Invalid Unicode value. See: http://tools.ietf.org/html/rfc3629
    UNREACHABLE();
    return 0;
}

CRD_CODE int UTF8Coder::decode(const u8* bytes, u32 length) {
    // Single byte (i.e. fits in ASCII).
    if (*bytes <= 0x7f) return *bytes;
    int value;
    u32 remainingBytes;
    if ((*bytes & 0xe0) == 0xc0) {
        // Two byte sequence: 110xxxxx 10xxxxxx.
        value = *bytes & 0x1f;
        remainingBytes = 1;
    } else if ((*bytes & 0xf0) == 0xe0) {
        // Three byte sequence: 1110xxxx	 10xxxxxx 10xxxxxx.
        value = *bytes & 0x0f;
        remainingBytes = 2;
    } else if ((*bytes & 0xf8) == 0xf0) {
        // Four byte sequence: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx.
        value = *bytes & 0x07;
        remainingBytes = 3;
    } else {
        // Invalid UTF-8 sequence.
        return -1;
    }
    // Don't read past the end of the buffer on truncated UTF-8.
    if (remainingBytes > length - 1) return -1;
    while (remainingBytes > 0) {
        bytes++;
        remainingBytes--;
        // Remaining bytes must be of form 10xxxxxx.
        if ((*bytes & 0xc0) != 0x80) return -1;
        value = value << 6 | (*bytes & 0x3f);
    }
    return value;
}

CRD_CODE int UTF8Coder::decodeNumBytes(u8 byte) {
    // If the byte starts with 10xxxxx, it's the middle of a UTF-8 sequence, so
    // don't count it at all.
    if ((byte & 0xc0) == 0x80) return 0;
    // The first byte's high bits tell us how many bytes are in the UTF-8
    // sequence.
    if ((byte & 0xf8) == 0xf0) return 4;
    if ((byte & 0xf0) == 0xe0) return 3;
    if ((byte & 0xe0) == 0xc0) return 2;
    return 1;
}

CRD_CODE int Utils::powerOf2Ceil(int n) {
    n--;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    n++;
    return n;
}

CRD_CODE u32 Utils::validateIndex(u32 count, i64 value) {
    // Negative indices count from the end.
    if (value < 0) value = count + value;
    // Check bounds.
    if (value >= 0 && value < count) return (u32)value;
    return u32_max;
}

} // namespace Cardinal// END FILE "utils.cpp"
// BEGIN FILE "default.cpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

// BEGIN FILE "default.h"


namespace Cardinal {

/**********************************************************
 * DEFAULT
 **********************************************************
*/

extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _);

extern void defaultWriter(const char* str);

extern void defaultErrorFn(LangResult type, const char* module, int line, const char* message);

/**********************************************************
 * MODULELOADER
 **********************************************************
*/

struct CardinalPath;
struct CardinalSlice;

// Categorizes what form a path is.
enum class CardinalPathType {
    // An absolute path, starting with "/" on POSIX systems, a drive letter on
    // Windows, etc.
    PATH_TYPE_ABSOLUTE,

    // An explicitly relative path, starting with "./" or "../".
    PATH_TYPE_RELATIVE,

    // A path that has no leading prefix, like "foo/bar".
    PATH_TYPE_SIMPLE,
};

class DefaultModuleLoader: public CardinalModuleLoader {
public:
    // Gives the host a chance to canonicalize the imported module name,
    // potentially taking into account the (previously resolved) name of the module
    // that contains the import. Typically, this is used to implement relative
    // imports.
    // The callback we uses to resolve a module name.
    //
    // Some host applications may wish to support "relative" imports, where the
    // meaning of an import string depends on the module that contains it. To
    // support that without baking any policy into the language itself, the VM gives the
    // host a chance to resolve an import string.
    //
    // Before an import is loaded, it calls this, passing in the name of the
    // module that contains the import and the import string. The host app can
    // look at both of those and produce a new "canonical" string that uniquely
    // identifies the module. This string is then used as the name of the module
    // going forward. It is what is passed to [loadModuleFn], how duplicate
    // imports of the same module are detected, and how the module is reported in
    // stack traces.
    //
    // If you leave this function nullptr, then the original import string is
    // treated as the resolved string.
    //
    // If an import cannot be resolved by the embedder, it should return nullptr and
    // the language will report that as a runtime error.
    //
    // The VM will take ownership of the string you return and free it for you, so
    // it should be allocated using the same allocation function you provide
    // above.
    const char* resolveModule(const char* importer, const char* name);
    // The callback used to load a module.
    // Since the system does not talk directly to the file system, it relies on the
    // embedder to physically locate and read the source code for a module. The
    // first time an import appears, the language will call this and pass in the name of
    // the module being imported. The method will return a result, which contains
    // the source code for that module. Memory for the source is owned by the 
    // host application, and can be freed using the onComplete callback.
    //
    // This will only be called once for any given module name. We cache the
    // result internally so subsequent imports of the same module will use the
    // previous source and not call this.
    //
    // If a module with the given name could not be found by the embedder, it
    // should return nullptr and the language will report that as a runtime error.
    void loadModule(const char* name);
    // Called after loadModuleFn is called for module [name]. The original returned result
    // is handed back to you in this callback, so that you can free memory if appropriate.
    void onComplete(const char* name);
private:
    static char* readFile(const char* path);
    static char* pathToString(CardinalPath* path);
    static void pathNormalize(CardinalPath* path);
    static void pathJoin(CardinalPath* path, const char* string);
    static void pathAppendChar(CardinalPath* path, char c);
    static void pathRemoveExtension(CardinalPath* path);
    static void pathDirName(CardinalPath* path);
    static void pathFree(CardinalPath* path);
    static CardinalPath* pathNew(const char* string);
    static CardinalPathType pathType(const char* path);
    static void pathAppendString(CardinalPath* path, const char* string);
    static void appendSlice(CardinalPath* path, CardinalSlice slice);
    static void ensureCapacity(CardinalPath* path, int capacity);
};

} // namespace Cardinal// END FILE "default.h"

namespace Cardinal {

/************************************************************************
 * DEFAULT
 ************************************************************************
*/

// The behavior of realloc() when the size is 0 is implementation defined. It
// may return a non-NULL pointer which must not be dereferenced but nevertheless
// should be freed. To prevent that, we avoid calling realloc() with a zero
// size.
CRD_CODE extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _) {
    if (newSize == 0) {
        free(ptr);
        return NULL;
    }
    return realloc(ptr, newSize);
}

CRD_CODE extern void defaultWriter(const char* str) {
    printf("%s", str);
}

CRD_CODE extern void defaultErrorFn(LangResult type, const char* module, int line, const char* message) {
    switch (type) {
        case LangResult::COMPILE_ERROR:
            fprintf(stderr, "[%s line %d] %s\n", module, line, message);
            break;

        case LangResult::RUNTIME_ERROR:
            fprintf(stderr, "%s\n", message);
            break;

        case LangResult::ERROR_STACK_TRACE:
            fprintf(stderr, "[%s line %d] in %s\n", module, line, message);
            break;
        case LangResult::SUCCESS:
        default:
            break;
    }
}

/**********************************************************
 * MODULELOADER
 **********************************************************
*/

struct CardinalSlice {
    const char* start;
    const char* end;
};

struct CardinalPath {
    // Dynamically allocated array of characters.
    char* chars;
    // The number of characters currently in use in [chars], not including the
    // null terminator.
    size_t length;
    // Size of the allocated [chars] buffer.
    size_t capacity;
    // The maximum number of components in a path. We can't normalize a path that
    // contains more than this number of parts. The number here assumes a max path
    // length of 4096, which is common on Linux, and then assumes each component is
    // at least two characters, "/", and a single-letter directory name.
    static const int MAX_COMPONENTS = 2048;
};

CRD_CODE void DefaultModuleLoader::ensureCapacity(CardinalPath* path, int capacity) {
    // Capacity always needs to be one greater than the actual length to have
    // room for the null byte, which is stored in the buffer, but not counted in
    // the length. A zero-character path still needs a one-character array to
    // store the '\0'.
    capacity++;
    if (path->capacity >= capacity) return;
    // Grow by doubling in size.
    size_t newCapacity = 16;
    while (newCapacity < capacity) newCapacity *= 2;
    path->chars = (char*)realloc(path->chars, newCapacity);
    path->capacity = newCapacity;
}

CRD_CODE void DefaultModuleLoader::appendSlice(CardinalPath* path, CardinalSlice slice) {
    size_t length = slice.end - slice.start;
    DefaultModuleLoader::ensureCapacity(path, path->length + length);
    memcpy(path->chars + path->length, slice.start, length);
    path->length += length;
    path->chars[path->length] = '\0';
}

CRD_CODE void DefaultModuleLoader::pathAppendString(CardinalPath* path, const char* string) {
    CardinalSlice slice;
    slice.start = string;
    slice.end = string + strlen(string);
    DefaultModuleLoader::appendSlice(path, slice);
}

inline static bool isCardinalSeparator(char c) {
    // Slash is a separator on POSIX and Windows.
    if (c == '/') return true;
// Backslash is only a separator on Windows.
#ifdef _WIN32
    if (c == '\\') return true;
#endif
    return false;
}
#ifdef _WIN32
inline static bool isCardinalDriveLetter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
#endif

// Gets the length of the prefix of [path] that defines its absolute root.
// Returns 1 the leading "/". On Windows, also handles drive letters ("C:" or
// "C:\").
// If the path is not absolute, returns 0.
inline static size_t absoluteCardinalPrefixLength(const char* path) {
#ifdef _WIN32
    // Drive letter.
    if (isCardinalDriveLetter(path[0]) && path[1] == ':') {
        if (isCardinalSeparator(path[2])) {
            // Fully absolute path.
            return 3;
        } else {
            // "Half-absolute" path like "C:", which is relative to the current
            // working directory on drive. It's absolute for our purposes.
            return 2;
        }
    }
#endif
    // POSIX-style absolute path or absolute path in the current drive on Windows.
    if (isCardinalSeparator(path[0])) return 1;
    // Not absolute.
    return 0;
}

CRD_CODE CardinalPathType DefaultModuleLoader::pathType(const char* path) {
    if (absoluteCardinalPrefixLength(path) > 0) return CardinalPathType::PATH_TYPE_ABSOLUTE;
    // See if it must be relative.
    if ((path[0] == '.' && isCardinalSeparator(path[1])) ||
        (path[0] == '.' && path[1] == '.' && isCardinalSeparator(path[2]))) {
        return CardinalPathType::PATH_TYPE_RELATIVE;
    }
    // Otherwise, we don't know.
    return CardinalPathType::PATH_TYPE_SIMPLE;
}

CRD_CODE CardinalPath* DefaultModuleLoader::pathNew(const char* string) {
    CardinalPath* path = (CardinalPath*)malloc(sizeof(CardinalPath));
    path->chars = (char*)malloc(1);
    path->chars[0] = '\0';
    path->length = 0;
    path->capacity = 0;
    DefaultModuleLoader::pathAppendString(path, string);
    return path;
}

CRD_CODE void DefaultModuleLoader::pathFree(CardinalPath* path) {
    if (path->chars) free(path->chars);
    free(path);
}

CRD_CODE void DefaultModuleLoader::pathDirName(CardinalPath* path) {
    // Find the last path separator.
    for (size_t i = path->length - 1; i < path->length; i--) {
        if (isCardinalSeparator(path->chars[i])) {
            path->length = i;
            path->chars[i] = '\0';
            return;
        }
    }
    // If we got here, there was no separator so it must be a single component.
    path->length = 0;
    path->chars[0] = '\0';
}

CRD_CODE void DefaultModuleLoader::pathRemoveExtension(CardinalPath* path) {
    for (size_t i = path->length - 1; i < path->length; i--) {
        // If we hit a path separator before finding the extension, then the last
        // component doesn't have one.
        if (isCardinalSeparator(path->chars[i])) return;
        if (path->chars[i] == '.') {
            path->length = i;
            path->chars[path->length] = '\0';
        }
    }
}

CRD_CODE void DefaultModuleLoader::pathAppendChar(CardinalPath* path, char c) {
    DefaultModuleLoader::ensureCapacity(path, path->length + 1);
    path->chars[path->length++] = c;
    path->chars[path->length] = '\0';
}

CRD_CODE void DefaultModuleLoader::pathJoin(CardinalPath* path, const char* string) {
    if (path->length > 0 && !isCardinalSeparator(path->chars[path->length - 1])) {
        DefaultModuleLoader::pathAppendChar(path, '/');
    }
    DefaultModuleLoader::pathAppendString(path, string);
}

CRD_CODE void DefaultModuleLoader::pathNormalize(CardinalPath* path) {
    // Split the path into components.
    CardinalSlice components[CardinalPath::MAX_COMPONENTS];
    int numComponents = 0;
    char* start = path->chars;
    char* end = path->chars;
    // Split into parts and handle "." and "..".
    int leadingDoubles = 0;
    for (;;) {
        if (*end == '\0' || isCardinalSeparator(*end)) {
            // Add the current component.
            if (start != end) {
                size_t length = end - start;
                if (length == 1 && start[0] == '.') {
                    // Skip "." components.
                } else if (length == 2 && start[0] == '.' && start[1] == '.') {
                    // Walk out of directories on "..".
                    if (numComponents > 0) {
                        // Discard the previous component.
                        numComponents--;
                    } else {
                        // Can't back out any further, so preserve the "..".
                        leadingDoubles++;
                    }
                } else {
                    if (numComponents >= CardinalPath::MAX_COMPONENTS) {
                        fprintf(stderr, "Path cannot have more than %d path components.\n",
                                CardinalPath::MAX_COMPONENTS);
                        exit(1);
                    }
                    components[numComponents].start = start;
                    components[numComponents].end = end;
                    numComponents++;
                }
            }
            // Skip over separators.
            while (*end != '\0' && isCardinalSeparator(*end)) end++;
            start = end;
            if (*end == '\0') break;
        }
        end++;
    }
    // Preserve the path type. We don't want to turn, say, "./foo" into "foo"
    // because that changes the semantics of how that path is handled when used
    // as an import string.
    bool needsSeparator = false;
    CardinalPath* result = DefaultModuleLoader::pathNew("");
    size_t prefixLength = absoluteCardinalPrefixLength(path->chars);
    if (prefixLength > 0) {
        // It's an absolute path, so preserve the absolute prefix.
        CardinalSlice slice;
        slice.start = path->chars;
        slice.end = path->chars + prefixLength;
        DefaultModuleLoader::appendSlice(result, slice);
    } else if (leadingDoubles > 0) {
        // Add any leading "..".
        for (int i = 0; i < leadingDoubles; i++) {
            if (needsSeparator) DefaultModuleLoader::pathAppendChar(result, '/');
            DefaultModuleLoader::pathAppendString(result, "..");
            needsSeparator = true;
        }
    } else if (path->chars[0] == '.' && isCardinalSeparator(path->chars[1])) {
        // Preserve a leading "./", since we use that to distinguish relative from
        // logical imports.
        DefaultModuleLoader::pathAppendChar(result, '.');
        needsSeparator = true;
    }
    for (int i = 0; i < numComponents; i++) {
        if (needsSeparator) DefaultModuleLoader::pathAppendChar(result, '/');
        DefaultModuleLoader::appendSlice(result, components[i]);
        needsSeparator = true;
    }
    if (result->length == 0) DefaultModuleLoader::pathAppendChar(result, '.');
    // Copy back into the original path.
    free(path->chars);
    path->capacity = result->capacity;
    path->chars = result->chars;
    path->length = result->length;
    free(result);
}

CRD_CODE char* DefaultModuleLoader::pathToString(CardinalPath* path) {
    char* string = (char*)malloc(path->length + 1);
    memcpy(string, path->chars, path->length);
    string[path->length] = '\0';
    return string;
}

// Reads the contents of the file at [path] and returns it as a heap allocated
// string.
// Returns `NULL` if the path could not be found. Exits if it was found but
// could not be read.
CRD_CODE char* DefaultModuleLoader::readFile(const char* path) {
    FILE* file = fopen(path, "rb");
    if (file == NULL) return NULL;
    // Find out how big the file is.
    fseek(file, 0L, SEEK_END);
    size_t fileSize = ftell(file);
    rewind(file);
    // Allocate a buffer for it.
    char* buffer = (char*)malloc(fileSize + 1);
    if (buffer == NULL) return nullptr;
    // Read the entire file.
    size_t bytesRead = fread(buffer, 1, fileSize, file);
    if (bytesRead < fileSize) return nullptr;
    // Terminate the string.
    buffer[bytesRead] = '\0';
    fclose(file);
    return buffer;
}

CRD_CODE const char* DefaultModuleLoader::resolveModule(const char* importer, const char* name) {
    // Logical import strings are used as-is and need no resolution.
    if (DefaultModuleLoader::pathType(name) == CardinalPathType::PATH_TYPE_SIMPLE) return name;
    // Get the directory containing the importing module.
    CardinalPath* path = DefaultModuleLoader::pathNew(importer);
    DefaultModuleLoader::pathDirName(path);
    // Add the relative import path.
    DefaultModuleLoader::pathJoin(path, name);
    DefaultModuleLoader::pathNormalize(path);
    char* resolved = DefaultModuleLoader::pathToString(path);
    DefaultModuleLoader::pathFree(path);
    return resolved;
}

CRD_CODE void DefaultModuleLoader::loadModule(const char* module) {
    CardinalPath* filePath = DefaultModuleLoader::pathNew(module);
    // Add a file extension.
    DefaultModuleLoader::pathAppendString(filePath, FILE_EXTENSION);
    this->source = DefaultModuleLoader::readFile(filePath->chars);
    DefaultModuleLoader::pathFree(filePath);
}

CRD_CODE void DefaultModuleLoader::onComplete(const char* name) {
    if (this->source) {
        free((void*)this->source);
        this->source = nullptr;
    }
}

} // namespace Cardinal// END FILE "default.cpp"
// BEGIN FILE "debug.cpp"
#include <cstdio>


namespace Cardinal {

CRD_CODE void Debug::debugPrintStackTrace(CardinalInterpreter* vm) {
    // Bail if the host doesn't enable printing errors.
    if (vm->config.errorFn == nullptr) return;
    ObjFiber* fiber = vm->fiber;
    if (IS_STRING(fiber->error)) {
        vm->config.errorFn(LangResult::RUNTIME_ERROR,
                          nullptr, -1, AS_CSTRING(fiber->error));
    } else {
        vm->config.errorFn(LangResult::RUNTIME_ERROR,
                          nullptr, -1, "[error object]");
    }
    for (int i = fiber->numFrames - 1; i >= 0; i--) {
        CallFrame* frame = &fiber->frames[i];
        ObjFn* fn = frame->closure->fn;
        // Skip over stub functions for calling methods from the C API.
        if (fn->module == nullptr) continue;
        // The built-in core module has no name. We explicitly omit it from stack
        // traces since we don't want to highlight to a user the implementation
        // detail of what part of the core module is written in C and what is Custom.
        if (fn->module->name == nullptr) continue;
        // -1 because IP has advanced past the instruction that it just executed.
        int line = fn->debug->sourceLines.data[frame->ip - fn->code.data - 1];
        vm->config.errorFn(LangResult::ERROR_STACK_TRACE,
                          fn->module->name->value, line,
                          fn->debug->name);
    }
}

CRD_CODE void Debug::dumpObject(Obj* obj) {
  switch (obj->type) {
    case ObjType::OBJ_CLASS:
      printf("[class %s %p]", ((ObjClass*)obj)->name->value, obj);
      break;
    case ObjType::OBJ_CLOSURE: printf("[closure %p]", obj); break;
    case ObjType::OBJ_FIBER: printf("[fiber %p]", obj); break;
    case ObjType::OBJ_FN: printf("[fn %p]", obj); break;
    case ObjType::OBJ_FOREIGN: printf("[foreign %p]", obj); break;
    case ObjType::OBJ_INSTANCE: printf("[instance %p]", obj); break;
    case ObjType::OBJ_LIST: printf("[list %p]", obj); break;
    case ObjType::OBJ_MAP: printf("[map %p]", obj); break;
    case ObjType::OBJ_MODULE: printf("[module %p]", obj); break;
    case ObjType::OBJ_RANGE: printf("[range %p]", obj); break;
    case ObjType::OBJ_STRING: printf("%s", ((ObjString*)obj)->value); break;
    case ObjType::OBJ_UPVALUE: printf("[upvalue %p]", obj); break;
    default: printf("[unknown object %d]", static_cast<int>(obj->type)); break;
  }
}

CRD_CODE void Debug::dumpValue(Value value) {
#if NAN_TAGGING
    if (IS_NUM(value)) {
        printf("%.14g", AS_NUM(value));
    } else if (IS_OBJ(value)) {
        Debug::dumpObject(AS_OBJ(value));
    } else {
        switch (GET_TAG(value)) {
            case TAG_FALSE:     printf("false"); break;
            case TAG_NAN:       printf("NaN"); break;
            case TAG_NULL:      printf("null"); break;
            case TAG_TRUE:      printf("true"); break;
            case TAG_UNDEFINED: UNREACHABLE();
        }
    }
#else
  switch (value.type) {
    case VAL_FALSE:     printf("false"); break;
    case VAL_NULL:      printf("null"); break;
    case VAL_NUM:       printf("%.14g", AS_NUM(value)); break;
    case VAL_TRUE:      printf("true"); break;
    case VAL_OBJ:       Debug::dumpObject(AS_OBJ(value)); break;
    case VAL_UNDEFINED: UNREACHABLE();
  }
#endif
}

CRD_CODE int Debug::dumpInstruction(CardinalInterpreter* vm, ObjFn* fn, int i, int* lastLine) {
  int start = i;
  u8* bytecode = fn->code.data;
  Code code = (Code)bytecode[i];
  int line = fn->debug->sourceLines.data[i];
  if (lastLine == nullptr || *lastLine != line) {
      printf("%4d:", line);
      if (lastLine != nullptr) *lastLine = line;
  } else printf("     ");
  printf(" %04d  ", i++);
  #define READ_BYTE() (bytecode[i++])
  #define READ_SHORT() (i += 2, (bytecode[i - 2] << 8) | bytecode[i - 1])
  #define BYTE_INSTRUCTION(name)                                               \
      printf("%-16s %5d\n", name, READ_BYTE());                                \
      break
  switch (code) {
    case CODE_CONSTANT: {
      int constant = READ_SHORT();
      printf("%-16s %5d '", "CONSTANT", constant);
      Debug::dumpValue(fn->constants.data[constant]);
      printf("'\n");
      break;
    }
    case CODE_NULL:  printf("NULL\n"); break;
    case CODE_FALSE: printf("FALSE\n"); break;
    case CODE_TRUE:  printf("TRUE\n"); break;
    case CODE_LOAD_LOCAL_0: printf("LOAD_LOCAL_0\n"); break;
    case CODE_LOAD_LOCAL_1: printf("LOAD_LOCAL_1\n"); break;
    case CODE_LOAD_LOCAL_2: printf("LOAD_LOCAL_2\n"); break;
    case CODE_LOAD_LOCAL_3: printf("LOAD_LOCAL_3\n"); break;
    case CODE_LOAD_LOCAL_4: printf("LOAD_LOCAL_4\n"); break;
    case CODE_LOAD_LOCAL_5: printf("LOAD_LOCAL_5\n"); break;
    case CODE_LOAD_LOCAL_6: printf("LOAD_LOCAL_6\n"); break;
    case CODE_LOAD_LOCAL_7: printf("LOAD_LOCAL_7\n"); break;
    case CODE_LOAD_LOCAL_8: printf("LOAD_LOCAL_8\n"); break;

    case CODE_LOAD_LOCAL: BYTE_INSTRUCTION("LOAD_LOCAL");
    case CODE_STORE_LOCAL: BYTE_INSTRUCTION("STORE_LOCAL");
    case CODE_LOAD_UPVALUE: BYTE_INSTRUCTION("LOAD_UPVALUE");
    case CODE_STORE_UPVALUE: BYTE_INSTRUCTION("STORE_UPVALUE");
    case CODE_LOAD_MODULE_VAR: {
      int slot = READ_SHORT();
      printf("%-16s %5d '%s'\n", "LOAD_MODULE_VAR", slot,
            fn->module->variableNames.data[slot]->value);
      break;
    }
    case CODE_STORE_MODULE_VAR: {
      int slot = READ_SHORT();
      printf("%-16s %5d '%s'\n", "STORE_MODULE_VAR", slot,
            fn->module->variableNames.data[slot]->value);
      break;
    }
    case CODE_LOAD_FIELD_THIS: BYTE_INSTRUCTION("LOAD_FIELD_THIS");
    case CODE_STORE_FIELD_THIS: BYTE_INSTRUCTION("STORE_FIELD_THIS");
    case CODE_LOAD_FIELD: BYTE_INSTRUCTION("LOAD_FIELD");
    case CODE_STORE_FIELD: BYTE_INSTRUCTION("STORE_FIELD");
    case CODE_POP: printf("POP\n"); break;
    case CODE_CALL_0:
    case CODE_CALL_1:
    case CODE_CALL_2:
    case CODE_CALL_3:
    case CODE_CALL_4:
    case CODE_CALL_5:
    case CODE_CALL_6:
    case CODE_CALL_7:
    case CODE_CALL_8:
    case CODE_CALL_9:
    case CODE_CALL_10:
    case CODE_CALL_11:
    case CODE_CALL_12:
    case CODE_CALL_13:
    case CODE_CALL_14:
    case CODE_CALL_15:
    case CODE_CALL_16: {
      int numArgs = bytecode[i - 1] - CODE_CALL_0;
      int symbol = READ_SHORT();
      printf("CALL_%-11d %5d '%s'\n", numArgs, symbol,
            vm->methodNames.data[symbol]->value);
      break;
    }
    case CODE_SUPER_0:
    case CODE_SUPER_1:
    case CODE_SUPER_2:
    case CODE_SUPER_3:
    case CODE_SUPER_4:
    case CODE_SUPER_5:
    case CODE_SUPER_6:
    case CODE_SUPER_7:
    case CODE_SUPER_8:
    case CODE_SUPER_9:
    case CODE_SUPER_10:
    case CODE_SUPER_11:
    case CODE_SUPER_12:
    case CODE_SUPER_13:
    case CODE_SUPER_14:
    case CODE_SUPER_15:
    case CODE_SUPER_16: {
      int numArgs = bytecode[i - 1] - CODE_SUPER_0;
      int symbol = READ_SHORT();
      int superclass = READ_SHORT();
      printf("SUPER_%-10d %5d '%s' %5d\n", numArgs, symbol,
            vm->methodNames.data[symbol]->value, superclass);
      break;
    }
    case CODE_JUMP: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "JUMP", offset, i + offset);
      break;
    }
    case CODE_LOOP: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "LOOP", offset, i - offset);
      break;
    }
    case CODE_JUMP_IF: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "JUMP_IF", offset, i + offset);
      break;
    }
    case CODE_AND: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "AND", offset, i + offset);
      break;
    }
    case CODE_OR: {
      int offset = READ_SHORT();
      printf("%-16s %5d to %d\n", "OR", offset, i + offset);
      break;
    }
    case CODE_CLOSE_UPVALUE: printf("CLOSE_UPVALUE\n"); break;
    case CODE_RETURN:        printf("RETURN\n"); break;
    case CODE_CLOSURE: {
      int constant = READ_SHORT();
      printf("%-16s %5d ", "CLOSURE", constant);
      Debug::dumpValue(fn->constants.data[constant]);
      printf(" ");
      ObjFn* loadedFn = AS_FN(fn->constants.data[constant]);
      for (int j = 0; j < loadedFn->numUpvalues; j++) {
        int isLocal = READ_BYTE();
        int index = READ_BYTE();
        if (j > 0) printf(", ");
        printf("%s %d", isLocal ? "local" : "upvalue", index);
      }
      printf("\n");
      break;
    }
    case CODE_CONSTRUCT:         printf("CONSTRUCT\n"); break;
    case CODE_FOREIGN_CONSTRUCT: printf("FOREIGN_CONSTRUCT\n"); break;
    case CODE_CLASS: {
      int numFields = READ_BYTE();
      printf("%-16s %5d fields\n", "CLASS", numFields);
      break;
    }
    case CODE_FOREIGN_CLASS: printf("FOREIGN_CLASS\n"); break;
    case CODE_END_CLASS: printf("END_CLASS\n"); break;
    case CODE_METHOD_INSTANCE: {
      int symbol = READ_SHORT();
      printf("%-16s %5d '%s'\n", "METHOD_INSTANCE", symbol,
            vm->methodNames.data[symbol]->value);
      break;
    }
    case CODE_METHOD_STATIC: {
      int symbol = READ_SHORT();
      printf("%-16s %5d '%s'\n", "METHOD_STATIC", symbol,
            vm->methodNames.data[symbol]->value);
      break;
    }
    case CODE_END_MODULE:
      printf("END_MODULE\n");
      break;
    case CODE_IMPORT_MODULE: {
      int name = READ_SHORT();
      printf("%-16s %5d '", "IMPORT_MODULE", name);
      Debug::dumpValue(fn->constants.data[name]);
      printf("'\n");
      break;
    }
    case CODE_IMPORT_VARIABLE: {
      int variable = READ_SHORT();
      printf("%-16s %5d '", "IMPORT_VARIABLE", variable);
      Debug::dumpValue(fn->constants.data[variable]);
      printf("'\n");
      break;
    }
    case CODE_END:
      printf("END\n");
      break;
    default:
      printf("UKNOWN! [%d]\n", bytecode[i - 1]);
      break;
  }
  // Return how many bytes this instruction takes, or -1 if it's an END.
  if (code == CODE_END) return -1;
  return i - start;
  #undef READ_BYTE
  #undef READ_SHORT
}

CRD_CODE void Debug::dumpCode(CardinalInterpreter* vm, ObjFn* fn) {
    printf("%s: %s\n",
          fn->module->name == nullptr ? "<core>" : fn->module->name->value,
          fn->debug->name);
    int i = 0;
    int lastLine = -1;
    for (;;) {
        int offset = Debug::dumpInstruction(vm, fn, i, &lastLine);
        if (offset == -1) break;
        i += offset;
    }
    printf("\n");
}

CRD_CODE void Debug::dumpStack(ObjFiber* fiber) {
    printf("(fiber %p) ", fiber);
    for (Value* slot = fiber->stack; slot < fiber->stackTop; slot++) {
        Debug::dumpValue(*slot);
        printf(" | ");
    }
    printf("\n");
}

} // namespace Cardinal// END FILE "debug.cpp"
// BEGIN FILE "vm.cpp"
#include <new>




#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC || DEBUG_RUNTIME_ERROR_STACK_TRACE
    #include <ctime>
    #include <cstdio>
#endif

namespace Cardinal {

CRD_CODE extern void* cardinalRealloc(CardinalInterpreter* vm, void* memory, u32 oldSize, u32 newSize) {
    return vm->reallocate(memory, oldSize, newSize);
}

/**********************************************************
 * VIRTUALMACHINE
 **********************************************************
*/

CRD_CODE CardinalVM::CardinalVM(): CardinalVM(CardinalConfiguration()) {}

CRD_CODE CardinalVM::CardinalVM(CardinalConfiguration config) {
    void* userData = config.userData;
    CardinalReallocateFn reallocate = config.reallocateFn ? config.reallocateFn : defaultReallocate;
    this->vm = new (reallocate(NULL, sizeof(*vm), userData)) CardinalInterpreter();
    // Copy the configuration if given one.
    this->vm->config = config;
    // We choose to set this after copying,
    // rather than modifying the user config pointer
    this->vm->config.reallocateFn = reallocate;
    this->vm->gc.gray = (Obj**)reallocate(NULL, this->vm->gc.grayCapacity * sizeof(Obj*), userData);
    this->vm->gc.nextGC = config.initialHeapSize;
    this->vm->gc.minHeapSize = config.minHeapSize;
    this->vm->gc.heapGrowthPercent = config.heapGrowthPercent;
    this->vm->config.writeFn = config.writeFn ? config.writeFn : defaultWriter;
    this->vm->config.errorFn = config.errorFn ? config.errorFn : defaultErrorFn;
    if (config.moduleLoader == nullptr) {
        this->vm->config.moduleLoader = new (reallocate(NULL, sizeof(DefaultModuleLoader), userData)) DefaultModuleLoader(); ;
        this->vm->allocModuleLoader = true;
    }
    this->vm->methodNames.init();
    this->vm->modules = ObjMap::create(vm);
    CoreFunctionality core(this->vm);
}

CRD_CODE CardinalVM::~CardinalVM() {
    ASSERT(this->vm->methodNames.count > 0, "VM appears to have already been freed.");
    // Free all of the GC objects.
    this->vm->gc.freeAll(this->vm);
    // Tell the user if they didn't free any handles. We don't want to just free
    // them here because the host app may still have pointers to them that they
    // may try to use. Better to tell them about the bug early.
    ASSERT(this->vm->handles == NULL, "All handles have not been released.");
    if (this->vm->allocModuleLoader) 
        this->vm->deallocate<DefaultModuleLoader>((DefaultModuleLoader*) this->vm->config.moduleLoader);
    this->vm->methodNames.clear(this->vm);
    this->vm->config.reallocateFn(this->vm, 0, this->vm->config.userData);
}

CRD_CODE LangResult CardinalVM::interpret(const char* module, const char* source) {
    return vm->interpret(module, source);
}

CRD_CODE void CardinalVM::collectGarbage() {
    this->vm->gc.collectGarbage(this->vm);
}

CRD_CODE int CardinalVM::getVersion() {
    return CardinalInterpreter::VERSION;
}

CRD_CODE CardinalForeignInterface CardinalVM::getForeignInterface() {
    return {this->vm};
}

/**********************************************************
 * OBJECT MANAGEMENT
 **********************************************************
*/

CRD_CODE CardinalHandle* CardinalInterpreter::makeHandle(Value value) {
    if (IS_OBJ(value)) this->pushRoot(AS_OBJ(value));
    // Make a handle for it.
    CardinalHandle* handle = this->allocate<CardinalHandle>();
    handle->value = value;
    if (IS_OBJ(value)) this->popRoot();
    // Add it to the front of the linked list of handles.
    if (this->handles != nullptr) this->handles->prev = handle;
    handle->prev = nullptr;
    handle->next = this->handles;
    this->handles = handle;
    return handle;
}

CRD_CODE ObjModule* CardinalInterpreter::makeModule(Value name) {
    ObjModule* module = this->getModule(name);
    if (module == NULL) {
        module = ObjModule::create(this, AS_STRING(name));
        // It's possible for the set below to resize the modules map,
        // and trigger a GC while doing so. When this happens it will collect
        // the module we've just created. Once in the map it is safe.
        this->pushRoot((Obj*)module);
        // Store it in the VM's module registry so we don't load the same module
        // multiple times.
        this->modules->set(this, name, OBJ_VAL(module));
        this->popRoot();
        // Implicitly import the core module.
        ObjModule* coreModule = this->getModule(NULL_VAL);
        for (int i = 0; i < coreModule->variables.count; i++) {
            module->defineVariable(this,
                            coreModule->variableNames.data[i]->value,
                            coreModule->variableNames.data[i]->length,
                            coreModule->variables.data[i], NULL);
        }
        // Implicitly copy the foreign methods defined in the code module
        if (coreModule->foreignCls) {
            module->foreignCls = ObjMap::create(this);
            for (u32 attrIdx = 0; attrIdx < coreModule->foreignCls->capacity; attrIdx++) {
                const MapEntry* attrEntry = &coreModule->foreignCls->entries[attrIdx];
                if (IS_UNDEFINED(attrEntry->key)) continue;
                module->foreignCls->set(this, attrEntry->key, attrEntry->value);
            }
        }
    }
    return module;
}

CRD_CODE ObjModule* CardinalInterpreter::getModule(Value name) {
    Value moduleValue = this->modules->get(name);
    return !IS_UNDEFINED(moduleValue) ? AS_MODULE(moduleValue) : NULL;
}

CRD_CODE void CardinalInterpreter::pushRoot(Obj* obj) {
    ASSERT(obj != NULL, "Can't root NULL.");
    ASSERT(this->numTempRoots < CardinalInterpreter::MAX_TEMP_ROOTS, "Too many temporary roots.");
    this->tempRoots[this->numTempRoots++] = obj;
}

CRD_CODE void CardinalInterpreter::popRoot() {
    ASSERT(this->numTempRoots > 0, "No temporary roots to release.");
    this->numTempRoots--;
}

CRD_CODE void* CardinalInterpreter::reallocate(void* memory, size_t oldSize, size_t newSize) {
#if DEBUG_TRACE_MEMORY
    // Explicit cast because size_t has different sizes on 32-bit and 64-bit and
    // we need a consistent type for the format string.
    printf("reallocate %p %lu -> %lu\n", memory, (unsigned long)oldSize, (unsigned long)newSize);
#endif
    // If new bytes are being allocated, add them to the total count. If objects
    // are being completely deallocated, we don't track that (since we don't
    // track the original size). Instead, that will be handled while marking
    // during the next GC.
    this->gc.bytesAllocated += newSize - oldSize;
#if DEBUG_GC_STRESS
    // Since collecting calls this function to free things, make sure we don't
    // recurse.
    if (newSize > 0) this->collectGarbage();
#else
    if (newSize > 0 && this->gc.bytesAllocated > this->gc.nextGC) this->gc.collectGarbage(this);
#endif
    return this->config.reallocateFn(memory, newSize, this->config.userData);
}

CRD_CODE Value CardinalInterpreter::validateSuperclass(Value name, Value superclassValue, int numFields) {
    // Make sure the superclass is a class.
    if (!IS_CLASS(superclassValue)) {
        return ObjString::format(this,
                                "Class '@' cannot inherit from a non-class object.",
                                name);
    }
    // Make sure it doesn't inherit from a sealed built-in type. Primitive methods
    // on these classes assume the instance is one of the other Obj___ types and
    // will fail horribly if it's actually an ObjInstance.
    ObjClass* superclass = AS_CLASS(superclassValue);
    if (superclass == this->classClass ||
        superclass == this->fiberClass ||
        superclass == this->fnClass ||  // Includes OBJ_CLOSURE.
        superclass == this->listClass ||
        superclass == this->mapClass ||
        superclass == this->rangeClass ||
        superclass == this->stringClass ||
        superclass == this->boolClass ||
        superclass == this->nullClass ||
        superclass == this->numClass) {
        return ObjString::format(this,
                                "Class '@' cannot inherit from built-in class '@'.",
                                name, OBJ_VAL(superclass->name));
    }
    if (superclass->numFields == -1) {
        return ObjString::format(this,
                                "Class '@' cannot inherit from foreign class '@'.",
                                name, OBJ_VAL(superclass->name));
    }
    if (numFields == -1 && superclass->numFields > 0) {
        return ObjString::format(this,
                                "Foreign class '@' may not inherit from a class with fields.",
                                name);
    }
    if (superclass->numFields + numFields > ObjClass::MAX_FIELDS) {
        return ObjString::format(this,
                                "Class '@' may not have more than 255 fields, including inherited "
                                "ones.",
                                name);
    }
    return NULL_VAL;
}

CRD_CODE void CardinalInterpreter::runtimeError() {
    ASSERT(this->fiber->hasError(), "Should only call this after an error.");
    ObjFiber* current = this->fiber;
    Value error = current->error;
    while (current != nullptr) {
        // Every fiber along the call chain gets aborted with the same error.
        current->error = error;
        // If the caller ran this fiber using "try", give it the error and stop.
        if (current->state == FiberState::FIBER_TRY) {
            // Make the caller's try method return the error message.
            current->caller->stackTop[-1] = this->fiber->error;
            this->fiber = current->caller;
            return;
        }
        // Otherwise, unhook the caller since we will never resume and return to it.
        ObjFiber* caller = current->caller;
        current->caller = nullptr;
        current = caller;
    }
    // If we got here, nothing caught the error, so show the stack trace.
    #if DEBUG_RUNTIME_ERROR_STACK_TRACE
        Debug::debugPrintStackTrace(this);
    #endif
    this->fiber = nullptr;
}

CRD_CODE ObjFiber* CardinalInterpreter::createFunctionCall(const char* signature) {
    int signatureLength = (int)strlen(signature);
    int numParams = 0;
    if (signature[signatureLength - 1] == ')') {
        for (int i = signatureLength - 1; i > 0 && signature[i] != '('; i--) {
            if (signature[i] == '_') numParams++;
        }
    }
    // Count subscript arguments.
    if (signature[0] == '[') {
        for (int i = 0; i < signatureLength && signature[i] != ']'; i++) {
            if (signature[i] == '_') numParams++;
        }
    }
    // Add the signatue to the method table.
    int method = this->methodNames.ensure(this, signature, signatureLength);
    // Create a little stub function that assumes the arguments are on the stack
    // and calls the method.
    ObjFn* fn = ObjFn::create(this, nullptr, numParams + 1);
    // Wrap the function in a closure and then in a handle. Do this here so it
    // doesn't get collected as we fill it in.
    this->pushRoot((Obj*) fn);
    ObjClosure* closure = ObjClosure::create(this, fn);
    this->pushRoot((Obj*) closure);
    fn->code.write(this, (u8)(CODE_CALL_0 + numParams));
    fn->code.write(this, (method >> 8) & 0xff);
    fn->code.write(this, method & 0xff);
    fn->code.write(this, CODE_RETURN);
    fn->code.write(this, CODE_END);
    fn->debug->sourceLines.fill(this, 0, 5);
    fn->bindName(this, signature, signatureLength);
    ObjFiber* fiber = ObjFiber::create(this, closure);
    this->popRoot();
    this->popRoot();
    return fiber;
}

/**********************************************************
 * INTERPRETER
 **********************************************************
*/

CRD_CODE LangResult CardinalInterpreter::interpret(const char* module, const char* source) {
    ObjClosure* closure = this->compileSource(module, source, false, true);
    if (closure == NULL) return LangResult::COMPILE_ERROR;
    this->pushRoot((Obj*)closure);
    ObjFiber* fiber = ObjFiber::create(this, closure);
    this->popRoot();  // closure.
    return this->runInterpreter(fiber);
}

CRD_CODE ObjClosure* CardinalInterpreter::compileSource(const char* module, const char* source, bool isExpression, bool printErrors) {
    Value nameValue = NULL_VAL;
    if (module != NULL) {
        nameValue = ObjString::create(this, module);
        this->pushRoot(AS_OBJ(nameValue));
    }
    ObjClosure* closure = this->compileInModule(nameValue, source, isExpression, printErrors);
    if (module != NULL) this->popRoot();  // nameValue.
    return closure;
}

CRD_CODE ObjClosure* CardinalInterpreter::compileInModule(Value name, const char* source,
                                bool isExpression, bool printErrors) {
    // See if the module has already been loaded.
    ObjModule* module = this->makeModule(name);
    Compiler comp(this);
    ObjFn* fn = comp.compile(module, source, isExpression, printErrors);
    if (fn == NULL) return NULL;
    // Functions are always wrapped in closures.
    this->pushRoot((Obj*)fn);
    ObjClosure* closure = ObjClosure::create(this, fn);
    this->popRoot();  // fn.
    return closure;
}

CRD_CODE void CardinalInterpreter::bindMethod(int methodType, int symbol, ObjModule* module, ObjClass* classObj, Value methodValue) {
    ObjString* className = classObj->name;
    if (methodType == CODE_METHOD_STATIC) classObj = classObj->obj.classObj;
    Method method;
    if (IS_STRING(methodValue)) {
        method.type = MethodType::METHOD_FOREIGN;
        method.as.foreign = nullptr;
        ObjForeignClass* cls = module->getForeignClass(this, className);
        if (cls != nullptr) {
            method.as.foreign = cls->getMethod(methodType == CODE_METHOD_STATIC, symbol);
        }
        if (method.type != MethodType::METHOD_FOREIGN || method.as.foreign == nullptr) {
            this->fiber->error = ObjString::format(this,
                                                "Could not find foreign method '@' for class $ in module '$'.",
                                                methodValue, classObj->name->value, module->name->value);
            return;
        }
    } else {
        method.as.closure = AS_CLOSURE(methodValue);
        method.type = MethodType::METHOD_BLOCK;
        // Patch up the bytecode now that we know the superclass.
        Compiler::bindMethodCode(classObj, method.as.closure->fn);
        
    }
    classObj->bindMethod(this, symbol, method);
}

CRD_CODE void CardinalInterpreter::bindForeignClass(ObjClass* classObj, ObjModule* module) {
    // Retrieve the clsmethods alloc and finalize from the 
    //  foreign grouping and bind them to the cls 
    ObjForeignClass* cls = module->getForeignClass(this, classObj->name);
    if (cls == nullptr) return;
    Method method;
    method.type = MethodType::METHOD_FOREIGN;
    // Add the symbol even if there is no allocator so we can ensure that the
    // symbol itself is always in the symbol table.
    int symbol = this->methodNames.ensure(this, "<allocate>", 10);
    if (cls->classMethod.allocate != nullptr) {
        method.as.foreign = cls->classMethod.allocate;
        classObj->bindMethod(this, symbol, method);
    } 
    // Add the symbol even if there is no finalizer so we can ensure that the
    // symbol itself is always in the symbol table.
    symbol = this->methodNames.ensure(this, "<finalize>", 10);
    if (cls->classMethod.finalize != nullptr) {
        method.as.foreign = (CardinalForeignMethodFn) cls->classMethod.finalize;
        classObj->bindMethod(this, symbol, method);
    }
}

CRD_CODE void CardinalInterpreter::createClass(int numFields, ObjModule* module) {
    // Pull the name and superclass off the stack.
    Value name = this->fiber->stackTop[-2];
    Value superclass = this->fiber->stackTop[-1];
    // We have two values on the stack and we are going to leave one, so discard
    // the other slot.
    this->fiber->stackTop--;
    this->fiber->error = this->validateSuperclass(name, superclass, numFields);
    if (this->fiber->hasError()) return;
    ObjClass* classObj = ObjClass::create(this, AS_CLASS(superclass), numFields,
                                        AS_STRING(name));
    this->fiber->stackTop[-1] = OBJ_VAL(classObj);
    if (numFields == -1) this->bindForeignClass(classObj, module);
}

CRD_CODE void CardinalInterpreter::createForeign(Value* stack) {
    ObjClass* classObj = AS_CLASS(stack[0]);
    ASSERT(classObj->numFields == -1, "Class must be a foreign class.");
    int symbol = this->methodNames.find("<allocate>", 10);
    ASSERT(symbol != -1, "Should have defined <allocate> symbol.");
    ASSERT(classObj->methods.count > symbol, "Class should have allocator.");
    Method* method = &classObj->methods.data[symbol];
    ASSERT(method->type == MethodType::METHOD_FOREIGN, "Allocator should be foreign.");
    // Wrap arguments into a foreign-friendly buffer
    int numArgs = fiber->stackTop - stack;
    CardinalArguments args = {stack, numArgs};
    CardinalMethodHandler handle = {this, &args};
    method->as.foreign(&handle);
}

CRD_CODE Value CardinalInterpreter::resolveModule(Value name) {
    ObjFiber* fiber = this->fiber;
    ObjFn* fn = fiber->frames[fiber->numFrames - 1].closure->fn;
    ObjString* importer = fn->module->name;
    const char* resolved = this->config.moduleLoader->resolveModule(importer->value,
                                                    AS_CSTRING(name));
    if (resolved == nullptr) {
        this->fiber->error = ObjString::format(this,
                                            "Could not resolve module '@' imported from '@'.",
                                            name, OBJ_VAL(importer));
        return NULL_VAL;
    }
    // If they resolved to the exact same string, we don't need to copy it.
    if (resolved == AS_CSTRING(name)) return name;
    // Copy the string into a String object.
    name = ObjString::create(this, resolved);
    this->deallocate<char>((char*)resolved);
    return name;
}

CRD_CODE Value CardinalInterpreter::importModule(Value name) {
    name = this->resolveModule(name);
    // If the module is already loaded, we don't need to do anything.
    Value existing = this->modules->get(name);
    if (!IS_UNDEFINED(existing)) return existing;
    this->pushRoot(AS_OBJ(name));
    this->config.moduleLoader->loadModule(AS_CSTRING(name));
    const char* source = this->config.moduleLoader->source;
    if (source == nullptr) {
        this->fiber->error = ObjString::format(this, "Could not load module '@'.", name);
        this->popRoot();  // name.
        return NULL_VAL;
    }
    ObjClosure* moduleClosure = this->compileInModule(name, source, false, true);
    this->config.moduleLoader->onComplete(AS_CSTRING(name));
    if (moduleClosure == nullptr) {
        this->fiber->error = ObjString::format(this,
                                            "Could not compile module '@'.", name);
        this->popRoot();  // name.
        return NULL_VAL;
    }
    this->popRoot();  // name.
    // Return the closure that executes the module.
    return OBJ_VAL(moduleClosure);
}

// The main bytecode interpreter loop. This is where the magic happens. It is
// also, as you can imagine, highly performance critical.
CRD_CODE LangResult CardinalInterpreter::runInterpreter(ObjFiber* fiber) {
    // Remember the current fiber so we can find it if a GC happens.
    this->fiber = fiber;
    fiber->state = FiberState::FIBER_ROOT;
    // Hoist these into local variables. They are accessed frequently in the loop
    // but assigned less frequently. Keeping them in locals and updating them when
    // a call frame has been pushed or popped gives a large speed boost.
    CardinalArguments args = {nullptr, 0};
    CardinalMethodHandler handle = {this, &args};
    CallFrame* frame;
    Value* stackStart;
    u8* ip;
    ObjFn* fn;
    // These macros are designed to only be invoked within this function.
    #define PUSH(value) (*fiber->stackTop++ = value)
    #define POP() (*(--fiber->stackTop))
    #define DROP() (fiber->stackTop--)
    #define PEEK() (*(fiber->stackTop - 1))
    #define PEEK2() (*(fiber->stackTop - 2))
    #define READ_BYTE() (*ip++)
    #define READ_SHORT() (ip += 2, (u16)((ip[-2] << 8) | ip[-1]))
    // Use this before a CallFrame is pushed to store the local variables back
    // into the current one.
    #define STORE_FRAME() frame->ip = ip
    // Use this after a CallFrame has been pushed or popped to refresh the local
    // variables.
    #define LOAD_FRAME()                                  \
        do {                                              \
            frame = &fiber->frames[fiber->numFrames - 1]; \
            stackStart = frame->stackStart;               \
            ip = frame->ip;                               \
            fn = frame->closure->fn;                      \
        } while (false)
    // Terminates the current fiber with error string [error]. If another calling
    // fiber is willing to catch the error, transfers control to it, otherwise
    // exits the interpreter.
    #define RUNTIME_ERROR()                                          \
        do {                                                         \
            STORE_FRAME();                                           \
            this->runtimeError();                                        \
            if (this->fiber == NULL) return LangResult::RUNTIME_ERROR; \
            fiber = this->fiber;                                       \
            LOAD_FRAME();                                            \
            DISPATCH();                                              \
        } while (false)
    #if DEBUG_TRACE_INSTRUCTIONS
        // Prints the stack and instruction before each instruction is executed.
        #define DEBUG_TRACE_INSTRUCTIONS_CODE()                            \
            do {                                                           \
                Debug::dumpStack(fiber);                                   \
                Debug::dumpInstruction(this, fn, (int)(ip - fn->code.data)); \
            } while (false)
    #else
        #define DEBUG_TRACE_INSTRUCTIONS_CODE() \
            do {                                \
            } while (false)
    #endif
    #if COMPUTED_GOTO
        static void* dispatchTable[] = {
            #define OPCODE(name, _, __) &&code_##name,
// BEGIN FILE "opcodes.h"
// This defines the bytecode instructions used by the VM. It does so by invoking
// an OPCODE() macro which is expected to be defined at the point that this is
// included. (See: http://en.wikipedia.org/wiki/X_Macro for more.)
//
// The first argument is the name of the opcode. The second is its "stack
// effect" -- the amount that the op code changes the size of the stack. A
// stack effect of 1 means it pushes a value and the stack grows one larger.
// -2 means it pops two values, etc.
//
// Note that the order of instructions here affects the order of the dispatch
// table in the VM's interpreter loop. That in turn affects caching which
// affects overall performance. Take care to run benchmarks if you change the
// order here.

// Load the constant at index [arg].
OPCODE(CONSTANT, 1, 2)

// Push null onto the stack.
OPCODE(NULL, 1, 0)

// Push false onto the stack.
OPCODE(FALSE, 1, 0)

// Push true onto the stack.
OPCODE(TRUE, 1, 0)

// Pushes the value in the given local slot.
OPCODE(LOAD_LOCAL_0, 1, 0)
OPCODE(LOAD_LOCAL_1, 1, 0)
OPCODE(LOAD_LOCAL_2, 1, 0)
OPCODE(LOAD_LOCAL_3, 1, 0)
OPCODE(LOAD_LOCAL_4, 1, 0)
OPCODE(LOAD_LOCAL_5, 1, 0)
OPCODE(LOAD_LOCAL_6, 1, 0)
OPCODE(LOAD_LOCAL_7, 1, 0)
OPCODE(LOAD_LOCAL_8, 1, 0)

// Note: The compiler assumes the following _STORE instructions always
// immediately follow their corresponding _LOAD ones.

// Pushes the value in local slot [arg].
OPCODE(LOAD_LOCAL, 1, 1)

// Stores the top of stack in local slot [arg]. Does not pop it.
OPCODE(STORE_LOCAL, 0, 1)

// Pushes the value in upvalue [arg].
OPCODE(LOAD_UPVALUE, 1, 1)

// Stores the top of stack in upvalue [arg]. Does not pop it.
OPCODE(STORE_UPVALUE, 0, 1)

// Pushes the value of the top-level variable in slot [arg].
OPCODE(LOAD_MODULE_VAR, 1, 2)

// Stores the top of stack in top-level variable slot [arg]. Does not pop it.
OPCODE(STORE_MODULE_VAR, 0, 2)

// Pushes the value of the field in slot [arg] of the receiver of the current
// function. This is used for regular field accesses on "this" directly in
// methods. This instruction is faster than the more general CODE_LOAD_FIELD
// instruction.
OPCODE(LOAD_FIELD_THIS, 1, 1)

// Stores the top of the stack in field slot [arg] in the receiver of the
// current value. Does not pop the value. This instruction is faster than the
// more general CODE_LOAD_FIELD instruction.
OPCODE(STORE_FIELD_THIS, 0, 1)

// Pops an instance and pushes the value of the field in slot [arg] of it.
OPCODE(LOAD_FIELD, 0, 1)

// Pops an instance and stores the subsequent top of stack in field slot
// [arg] in it. Does not pop the value.
OPCODE(STORE_FIELD, -1, 1)

// Pop and discard the top of stack.
OPCODE(POP, -1, 0)

// Invoke the method with symbol [arg]. The number indicates the number of
// arguments (not including the receiver).
OPCODE(CALL_0, 0, 2)
OPCODE(CALL_1, -1, 2)
OPCODE(CALL_2, -2, 2)
OPCODE(CALL_3, -3, 2)
OPCODE(CALL_4, -4, 2)
OPCODE(CALL_5, -5, 2)
OPCODE(CALL_6, -6, 2)
OPCODE(CALL_7, -7, 2)
OPCODE(CALL_8, -8, 2)
OPCODE(CALL_9, -9, 2)
OPCODE(CALL_10, -10, 2)
OPCODE(CALL_11, -11, 2)
OPCODE(CALL_12, -12, 2)
OPCODE(CALL_13, -13, 2)
OPCODE(CALL_14, -14, 2)
OPCODE(CALL_15, -15, 2)
OPCODE(CALL_16, -16, 2)

// Invoke a superclass method with symbol [arg]. The number indicates the
// number of arguments (not including the receiver).
OPCODE(SUPER_0, 0, 4)
OPCODE(SUPER_1, -1, 4)
OPCODE(SUPER_2, -2, 4)
OPCODE(SUPER_3, -3, 4)
OPCODE(SUPER_4, -4, 4)
OPCODE(SUPER_5, -5, 4)
OPCODE(SUPER_6, -6, 4)
OPCODE(SUPER_7, -7, 4)
OPCODE(SUPER_8, -8, 4)
OPCODE(SUPER_9, -9, 4)
OPCODE(SUPER_10, -10, 4)
OPCODE(SUPER_11, -11, 4)
OPCODE(SUPER_12, -12, 4)
OPCODE(SUPER_13, -13, 4)
OPCODE(SUPER_14, -14, 4)
OPCODE(SUPER_15, -15, 4)
OPCODE(SUPER_16, -16, 4)

// Jump the instruction pointer [arg] forward.
OPCODE(JUMP, 0, 2)

// Jump the instruction pointer [arg] backward.
OPCODE(LOOP, 0, 2)

// Pop and if not truthy then jump the instruction pointer [arg] forward.
OPCODE(JUMP_IF, -1, 2)

// If the top of the stack is false, jump [arg] forward. Otherwise, pop and
// continue.
OPCODE(AND, -1, 2)

// If the top of the stack is non-false, jump [arg] forward. Otherwise, pop
// and continue.
OPCODE(OR, -1, 2)

// Close the upvalue for the local on the top of the stack, then pop it.
OPCODE(CLOSE_UPVALUE, -1, 0)

// Exit from the current function and return the value on the top of the
// stack.
OPCODE(RETURN, 0, 0)

// Creates a closure for the function stored at [arg] in the constant table.
// Following the function argument is a number of arguments, two for each
// upvalue. The first is true if the variable being captured is a local (as
// opposed to an upvalue), and the second is the index of the local or
// upvalue being captured.
//
// Pushes the created closure.
OPCODE(CLOSURE, 1, -1)

// Creates a new instance of a class.
// Assumes the class object is in slot zero, and replaces it with the new
// uninitialized instance of that class. This opcode is only emitted by the
// compiler-generated constructor metaclass methods.
OPCODE(CONSTRUCT, 0, 0)

// Creates a new instance of a foreign class.
// Assumes the class object is in slot zero, and replaces it with the new
// uninitialized instance of that class. This opcode is only emitted by the
// compiler-generated constructor metaclass methods.
OPCODE(FOREIGN_CONSTRUCT, 0, 0)

// Creates a class. Top of stack is the superclass. Below that is a string for
// the name of the class. Byte [arg] is the number of fields in the class.
OPCODE(CLASS, -1, 1)

// Ends a class. 
// Atm the stack contains the class and the ClassAttributes (or null).
OPCODE(END_CLASS, -2, 0)

// Creates a foreign class. Top of stack is the superclass. Below that is a
// string for the name of the class.
OPCODE(FOREIGN_CLASS, -1, 0)

// Define a method for symbol [arg]. The class receiving the method is popped
// off the stack, then the function defining the body is popped.
//
// If a foreign method is being defined, the "function" will be a string
// identifying the foreign method. Otherwise, it will be a function or
// closure.
OPCODE(METHOD_INSTANCE, -2, 2)

// Define a method for symbol [arg]. The class whose metaclass will receive
// the method is popped off the stack, then the function defining the body is
// popped.
// If a foreign method is being defined, the "function" will be a string
// identifying the foreign method. Otherwise, it will be a function or
// closure.
OPCODE(METHOD_STATIC, -2, 2)

// This is executed at the end of the module's body. Pushes NULL onto the stack
// as the "return value" of the import statement and stores the module as the
// most recently imported one.
OPCODE(END_MODULE, 1, 0)

// Import a module whose name is the string stored at [arg] in the constant
// table.
// Pushes null onto the stack so that the fiber for the imported module can
// replace that with a dummy value when it returns. (Fibers always return a
// value when resuming a caller.)
OPCODE(IMPORT_MODULE, 1, 2)

// Import a variable from the most recently imported module. The name of the
// variable to import is at [arg] in the constant table. Pushes the loaded
// variable's value.
OPCODE(IMPORT_VARIABLE, 1, 2)

// This pseudo-instruction indicates the end of the bytecode. It should
// always be preceded by a `CODE_RETURN`, so is never actually executed.
OPCODE(END, 0, 0)
// END FILE "opcodes.h"
            #undef OPCODE
        };
        #define INTERPRET_LOOP DISPATCH();
        #define CASE_CODE(name) code_##name
        #define DISPATCH()                                            \
            do {                                                      \
                DEBUG_TRACE_INSTRUCTIONS_CODE();                      \
                goto* dispatchTable[instruction = (Code)READ_BYTE()]; \
            } while (false)
    #else
        #define INTERPRET_LOOP               \
            loop:                            \
            DEBUG_TRACE_INSTRUCTIONS_CODE(); \
            switch (instruction = (Code)READ_BYTE())

        #define CASE_CODE(name) case CODE_##name
        #define DISPATCH() goto loop
    #endif
    LOAD_FRAME();
    Code instruction;
    INTERPRET_LOOP {
        CASE_CODE(LOAD_LOCAL_0) : 
        CASE_CODE(LOAD_LOCAL_1) : 
        CASE_CODE(LOAD_LOCAL_2) : 
        CASE_CODE(LOAD_LOCAL_3) : 
        CASE_CODE(LOAD_LOCAL_4) : 
        CASE_CODE(LOAD_LOCAL_5) :
        CASE_CODE(LOAD_LOCAL_6) : 
        CASE_CODE(LOAD_LOCAL_7) : 
        CASE_CODE(LOAD_LOCAL_8) : 
            PUSH(stackStart[instruction - CODE_LOAD_LOCAL_0]);
            DISPATCH();
        CASE_CODE(LOAD_LOCAL) : 
            PUSH(stackStart[READ_BYTE()]);
            DISPATCH();
        CASE_CODE(LOAD_FIELD_THIS) : {
            u8 field = READ_BYTE();
            Value receiver = stackStart[0];
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = AS_INSTANCE(receiver);
            ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            PUSH(instance->fields[field]);
            DISPATCH();
        }
        CASE_CODE(POP) :  DROP(); DISPATCH();
        CASE_CODE(NULL) : PUSH(NULL_VAL); DISPATCH();
        CASE_CODE(FALSE) : PUSH(FALSE_VAL); DISPATCH();
        CASE_CODE(TRUE) : PUSH(TRUE_VAL); DISPATCH();
        CASE_CODE(STORE_LOCAL) : 
            stackStart[READ_BYTE()] = PEEK();
            DISPATCH();
        CASE_CODE(CONSTANT) : 
            PUSH(fn->constants.data[READ_SHORT()]);
            DISPATCH();
        {
            // The opcodes for doing method and superclass calls share a lot of code.
            // However, doing an if() test in the middle of the instruction sequence
            // to handle the bit that is special to super calls makes the non-super
            // call path noticeably slower.
            // Instead, we do this old school using an explicit goto to share code for
            // everything at the tail end of the call-handling code that is the same
            // between normal and superclass calls.
            int numArgs;
            int symbol;
            Value* args;
            ObjClass* classObj;
            Method* method;
            CASE_CODE(CALL_0) : 
            CASE_CODE(CALL_1) : 
            CASE_CODE(CALL_2) : 
            CASE_CODE(CALL_3) : 
            CASE_CODE(CALL_4) : 
            CASE_CODE(CALL_5) : 
            CASE_CODE(CALL_6) : 
            CASE_CODE(CALL_7) : 
            CASE_CODE(CALL_8) : 
            CASE_CODE(CALL_9) : 
            CASE_CODE(CALL_10) : 
            CASE_CODE(CALL_11) : 
            CASE_CODE(CALL_12) : 
            CASE_CODE(CALL_13) : 
            CASE_CODE(CALL_14) : 
            CASE_CODE(CALL_15) : 
            CASE_CODE(CALL_16) :  // Add one for the implicit receiver argument.
                numArgs = instruction - CODE_CALL_0 + 1;
                symbol = READ_SHORT();
                // The receiver is the first argument.
                args = fiber->stackTop - numArgs;
                classObj = this->getClass(args[0]);
                goto completeCall;
            CASE_CODE(SUPER_0) : 
            CASE_CODE(SUPER_1) : 
            CASE_CODE(SUPER_2) : 
            CASE_CODE(SUPER_3) : 
            CASE_CODE(SUPER_4) : 
            CASE_CODE(SUPER_5) : 
            CASE_CODE(SUPER_6) : 
            CASE_CODE(SUPER_7) : 
            CASE_CODE(SUPER_8) : 
            CASE_CODE(SUPER_9) : 
            CASE_CODE(SUPER_10) : 
            CASE_CODE(SUPER_11) : 
            CASE_CODE(SUPER_12) : 
            CASE_CODE(SUPER_13) : 
            CASE_CODE(SUPER_14) : 
            CASE_CODE(SUPER_15) : 
            CASE_CODE(SUPER_16) :  // Add one for the implicit receiver argument.
                numArgs = instruction - CODE_SUPER_0 + 1;
                symbol = READ_SHORT();
                // The receiver is the first argument.
                args = fiber->stackTop - numArgs;
                // The superclass is stored in a constant.
                classObj = AS_CLASS(fn->constants.data[READ_SHORT()]);
                goto completeCall;
            completeCall:
                // If the class's method table doesn't include the symbol, bail.
                if (symbol >= classObj->methods.count ||
                    (method = &classObj->methods.data[symbol])->type == MethodType::METHOD_NONE) {
                    this->fiber->error = ObjString::format(this, "@ does not implement '$'.",
                                            OBJ_VAL(classObj->name), this->methodNames.data[symbol]->value);
                    RUNTIME_ERROR();
                }
                switch (method->type) {
                    case MethodType::METHOD_PRIMITIVE: {
                        PrimitiveInterface res(this);
                        res.writeFn = this->config.writeFn;
                        args[0] = method->as.primitive(&res, args);
                        if (res.status) {
                            // The result is now in the first arg slot. Discard the other
                            // stack slots.
                            fiber->stackTop -= numArgs - 1;
                        } else {
                            // An error, fiber switch, or call frame change occurred.
                            STORE_FRAME();
                            // If we don't have a fiber to switch to, stop interpreting.
                            fiber = this->fiber;
                            if (fiber == NULL) return LangResult::SUCCESS;
                            if (fiber->hasError()) RUNTIME_ERROR();
                            LOAD_FRAME();
                        }
                        break;
                    }
                    case MethodType::METHOD_FUNCTION_CALL: {
                        ASSERT(IS_CLOSURE(args[0]), "Receiver must be a closure.");
                        // We only care about missing arguments, not extras. The "- 1" is because
                        // numArgs includes the receiver, the function itself, which we don't want to
                        // count.
                        if (numArgs - 1 < AS_CLOSURE(args[0])->fn->arity) {
                            this->fiber->error = CONST_STRING(this, "Function expects more arguments.");
                            RUNTIME_ERROR();
                            break;
                        }
                        STORE_FRAME();
                        PrimitiveInterface res(this);
                        res.writeFn = this->config.writeFn;
                        method->as.primitive(&res, args);
                        LOAD_FRAME();
                        break;
                    }
                    case MethodType::METHOD_FOREIGN: {
                        handle.args->args = fiber->stackTop - numArgs;
                        method->as.foreign(&handle);
                        // Discard the stack slots for the arguments and temporaries but leave one
                        // for the result.
                        fiber->stackTop = fiber->stackTop - numArgs + 1;
                        if (fiber->hasError()) RUNTIME_ERROR();
                        break;
                    }
                    case MethodType::METHOD_BLOCK:
                        STORE_FRAME();
                        this->callFunction(fiber, (ObjClosure*)method->as.closure, numArgs);
                        LOAD_FRAME();
                        break;
                    case MethodType::METHOD_NONE:
                        UNREACHABLE();
                        break;
            }
            DISPATCH();
        }
        CASE_CODE(LOAD_UPVALUE) : {
            ObjUpvalue** upvalues = frame->closure->upvalues;
            PUSH(*upvalues[READ_BYTE()]->value);
            DISPATCH();
        }
        CASE_CODE(STORE_UPVALUE) : {
            ObjUpvalue** upvalues = frame->closure->upvalues;
            *upvalues[READ_BYTE()]->value = PEEK();
            DISPATCH();
        }
        CASE_CODE(LOAD_MODULE_VAR) : 
            PUSH(fn->module->variables.data[READ_SHORT()]);
            DISPATCH();
        CASE_CODE(STORE_MODULE_VAR) : 
            fn->module->variables.data[READ_SHORT()] = PEEK();
            DISPATCH();
        CASE_CODE(STORE_FIELD_THIS) : {
            u8 field = READ_BYTE();
            Value receiver = stackStart[0];
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = AS_INSTANCE(receiver);
            ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            instance->fields[field] = PEEK();
            DISPATCH();
        }
        CASE_CODE(LOAD_FIELD) : {
            u8 field = READ_BYTE();
            Value receiver = POP();
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = AS_INSTANCE(receiver);
            ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            PUSH(instance->fields[field]);
            DISPATCH();
        }
        CASE_CODE(STORE_FIELD) : {
            u8 field = READ_BYTE();
            Value receiver = POP();
            ASSERT(IS_INSTANCE(receiver), "Receiver should be instance.");
            ObjInstance* instance = AS_INSTANCE(receiver);
            ASSERT(field < instance->obj.classObj->numFields, "Out of bounds field.");
            instance->fields[field] = PEEK();
            DISPATCH();
        }
        CASE_CODE(JUMP) : {
            u16 offset = READ_SHORT();
            ip += offset;
            DISPATCH();
        }
        CASE_CODE(LOOP) : {
            // Jump back to the top of the loop.
            u16 offset = READ_SHORT();
            ip -= offset;
            DISPATCH();
        }
        CASE_CODE(JUMP_IF) : {
            u16 offset = READ_SHORT();
            Value condition = POP();
            if (this->isFalsyValue(condition)) ip += offset;
            DISPATCH();
        }
        CASE_CODE(AND) : {
            u16 offset = READ_SHORT();
            Value condition = PEEK();
            if (this->isFalsyValue(condition)) {
                // Short-circuit the right hand side.
                ip += offset;
            } else {
                // Discard the condition and evaluate the right hand side.
                DROP();
            }
            DISPATCH();
        }
        CASE_CODE(OR) : {
            u16 offset = READ_SHORT();
            Value condition = PEEK();
            if (this->isFalsyValue(condition)) {
                // Discard the condition and evaluate the right hand side.
                DROP();
            } else {
                // Short-circuit the right hand side.
                ip += offset;
            }
            DISPATCH();
        }
        CASE_CODE(CLOSE_UPVALUE) :  // Close the upvalue for the local if we have one.
            fiber->closeUpvalues(fiber->stackTop - 1);
            DROP();
            DISPATCH();
        CASE_CODE(RETURN) : {
            Value result = POP();
            fiber->numFrames--;
            // Close any upvalues still in scope.
            fiber->closeUpvalues(stackStart);
            // If the fiber is complete, end it.
            if (fiber->numFrames == 0) {
                // See if there's another fiber to return to. If not, we're done.
                if (fiber->caller == NULL) {
                    // Store the final result value at the beginning of the stack so the
                    // C API can get it.
                    fiber->stack[1] = result;
                    fiber->stackTop = fiber->stack + 1;
                    return LangResult::SUCCESS;
                }
                ObjFiber* resumingFiber = fiber->caller;
                fiber->caller = NULL;
                fiber = resumingFiber;
                this->fiber = resumingFiber;
                // Store the result in the resuming fiber.
                fiber->stackTop[-1] = result;
            } else {
                // Store the result of the block in the first slot, which is where the
                // caller expects it.
                stackStart[0] = result;
                // Discard the stack slots for the call frame (leaving one slot for the
                // result).
                fiber->stackTop = frame->stackStart + 1;
            }
            LOAD_FRAME();
            DISPATCH();
        }
        CASE_CODE(CONSTRUCT) : 
            ASSERT(IS_CLASS(stackStart[0]), "'this' should be a class.");
            stackStart[0] = OBJ_VAL(ObjInstance::create(this, AS_CLASS(stackStart[0])));
            DISPATCH();
        CASE_CODE(FOREIGN_CONSTRUCT) : 
            ASSERT(IS_CLASS(stackStart[0]), "'this' should be a class.");
            this->createForeign(stackStart);
            if (fiber->hasError()) RUNTIME_ERROR();
            DISPATCH();
        CASE_CODE(CLOSURE) : {
            // Create the closure and push it on the stack before creating upvalues
            // so that it doesn't get collected.
            ObjFn* function = AS_FN(fn->constants.data[READ_SHORT()]);
            ObjClosure* closure = ObjClosure::create(this, function);
            PUSH(OBJ_VAL(closure));
            // Capture upvalues, if any.
            for (int i = 0; i < function->numUpvalues; i++) {
                u8 isLocal = READ_BYTE();
                u8 index = READ_BYTE();
                if (isLocal) {
                    // Make an new upvalue to close over the parent's local variable.
                    closure->upvalues[i] = fiber->captureUpvalue(this,
                                                        frame->stackStart + index);
                } else {
                    // Use the same upvalue as the current call frame.
                    closure->upvalues[i] = frame->closure->upvalues[index];
                }
            }
            DISPATCH();
        }
        CASE_CODE(END_CLASS) : {
            // Pull the attributes and class off the stack
            Value attributes = this->fiber->stackTop[-2];
            Value classValue = this->fiber->stackTop[-1];
            // Remove the stack items
            this->fiber->stackTop -= 2;
            ObjClass* classObj = AS_CLASS(classValue);
            classObj->attributes = attributes;
            if (fiber->hasError()) RUNTIME_ERROR();
            DISPATCH();
        }
        CASE_CODE(CLASS) : {
            this->createClass(READ_BYTE(), NULL);
            if (fiber->hasError()) RUNTIME_ERROR();
            DISPATCH();
        }
        CASE_CODE(FOREIGN_CLASS) : {
            this->createClass(-1, fn->module);
            if (fiber->hasError()) RUNTIME_ERROR();
            DISPATCH();
        }
        CASE_CODE(METHOD_INSTANCE) : 
        CASE_CODE(METHOD_STATIC) : {
            u16 symbol = READ_SHORT();
            ObjClass* classObj = AS_CLASS(PEEK());
            Value method = PEEK2();
            this->bindMethod(instruction, symbol, fn->module, classObj, method);
            if (fiber->hasError()) RUNTIME_ERROR();
            DROP();
            DROP();
            DISPATCH();
        }
        CASE_CODE(END_MODULE) : {
            this->lastModule = fn->module;
            PUSH(NULL_VAL);
            DISPATCH();
        }
        CASE_CODE(IMPORT_MODULE) : {
            // Make a slot on the stack for the module's fiber to place the return
            // value. It will be popped after this fiber is resumed. Store the
            // imported module's closure in the slot in case a GC happens when
            // invoking the closure.
            PUSH(this->importModule(fn->constants.data[READ_SHORT()]));
            if (fiber->hasError()) RUNTIME_ERROR();
            // If we get a closure, call it to execute the module body.
            if (IS_CLOSURE(PEEK())) {
                STORE_FRAME();
                ObjClosure* closure = AS_CLOSURE(PEEK());
                this->callFunction(fiber, closure, 1);
                LOAD_FRAME();
            } else {
                // The module has already been loaded. Remember it so we can import
                // variables from it if needed.
                this->lastModule = AS_MODULE(PEEK());
            }
            DISPATCH();
        }
        CASE_CODE(IMPORT_VARIABLE) : {
            Value variable = fn->constants.data[READ_SHORT()];
            ASSERT(this->lastModule != NULL, "Should have already imported module.");
            ObjString* variableStr = AS_STRING(variable);
            u32 variableEntry = this->lastModule->variableNames.find(variableStr->value, variableStr->length);
            // It's a runtime error if the imported variable does not exist.
            if (variableEntry != u32_max) {
                PUSH(this->lastModule->variables.data[variableEntry]);
            } else {
                this->fiber->error = ObjString::format(this,
                                            "Could not find a variable named '@' in module '@'.",
                                            variable, OBJ_VAL(this->lastModule->name));
                RUNTIME_ERROR();
                PUSH(NULL_VAL);
            }
            DISPATCH();
        }
        CASE_CODE(END) : 
            // A CODE_END should always be preceded by a CODE_RETURN. If we get here,
            // the compiler generated wrong code.
            UNREACHABLE();
    }
    // We should only exit this function from an explicit return from CODE_RETURN
    // or a runtime error.
    UNREACHABLE();
    return LangResult::RUNTIME_ERROR;
    #undef READ_BYTE
    #undef READ_SHORT
}

}  // namespace Cardinal// END FILE "vm.cpp"
// BEGIN FILE "statements.cpp"


namespace Cardinal {
CRD_CODE static const int byteCount[] = {
    #define OPCODE(_, __, effect) effect,
// BEGIN FILE "opcodes.h"
// This defines the bytecode instructions used by the VM. It does so by invoking
// an OPCODE() macro which is expected to be defined at the point that this is
// included. (See: http://en.wikipedia.org/wiki/X_Macro for more.)
//
// The first argument is the name of the opcode. The second is its "stack
// effect" -- the amount that the op code changes the size of the stack. A
// stack effect of 1 means it pushes a value and the stack grows one larger.
// -2 means it pops two values, etc.
//
// Note that the order of instructions here affects the order of the dispatch
// table in the VM's interpreter loop. That in turn affects caching which
// affects overall performance. Take care to run benchmarks if you change the
// order here.

// Load the constant at index [arg].
OPCODE(CONSTANT, 1, 2)

// Push null onto the stack.
OPCODE(NULL, 1, 0)

// Push false onto the stack.
OPCODE(FALSE, 1, 0)

// Push true onto the stack.
OPCODE(TRUE, 1, 0)

// Pushes the value in the given local slot.
OPCODE(LOAD_LOCAL_0, 1, 0)
OPCODE(LOAD_LOCAL_1, 1, 0)
OPCODE(LOAD_LOCAL_2, 1, 0)
OPCODE(LOAD_LOCAL_3, 1, 0)
OPCODE(LOAD_LOCAL_4, 1, 0)
OPCODE(LOAD_LOCAL_5, 1, 0)
OPCODE(LOAD_LOCAL_6, 1, 0)
OPCODE(LOAD_LOCAL_7, 1, 0)
OPCODE(LOAD_LOCAL_8, 1, 0)

// Note: The compiler assumes the following _STORE instructions always
// immediately follow their corresponding _LOAD ones.

// Pushes the value in local slot [arg].
OPCODE(LOAD_LOCAL, 1, 1)

// Stores the top of stack in local slot [arg]. Does not pop it.
OPCODE(STORE_LOCAL, 0, 1)

// Pushes the value in upvalue [arg].
OPCODE(LOAD_UPVALUE, 1, 1)

// Stores the top of stack in upvalue [arg]. Does not pop it.
OPCODE(STORE_UPVALUE, 0, 1)

// Pushes the value of the top-level variable in slot [arg].
OPCODE(LOAD_MODULE_VAR, 1, 2)

// Stores the top of stack in top-level variable slot [arg]. Does not pop it.
OPCODE(STORE_MODULE_VAR, 0, 2)

// Pushes the value of the field in slot [arg] of the receiver of the current
// function. This is used for regular field accesses on "this" directly in
// methods. This instruction is faster than the more general CODE_LOAD_FIELD
// instruction.
OPCODE(LOAD_FIELD_THIS, 1, 1)

// Stores the top of the stack in field slot [arg] in the receiver of the
// current value. Does not pop the value. This instruction is faster than the
// more general CODE_LOAD_FIELD instruction.
OPCODE(STORE_FIELD_THIS, 0, 1)

// Pops an instance and pushes the value of the field in slot [arg] of it.
OPCODE(LOAD_FIELD, 0, 1)

// Pops an instance and stores the subsequent top of stack in field slot
// [arg] in it. Does not pop the value.
OPCODE(STORE_FIELD, -1, 1)

// Pop and discard the top of stack.
OPCODE(POP, -1, 0)

// Invoke the method with symbol [arg]. The number indicates the number of
// arguments (not including the receiver).
OPCODE(CALL_0, 0, 2)
OPCODE(CALL_1, -1, 2)
OPCODE(CALL_2, -2, 2)
OPCODE(CALL_3, -3, 2)
OPCODE(CALL_4, -4, 2)
OPCODE(CALL_5, -5, 2)
OPCODE(CALL_6, -6, 2)
OPCODE(CALL_7, -7, 2)
OPCODE(CALL_8, -8, 2)
OPCODE(CALL_9, -9, 2)
OPCODE(CALL_10, -10, 2)
OPCODE(CALL_11, -11, 2)
OPCODE(CALL_12, -12, 2)
OPCODE(CALL_13, -13, 2)
OPCODE(CALL_14, -14, 2)
OPCODE(CALL_15, -15, 2)
OPCODE(CALL_16, -16, 2)

// Invoke a superclass method with symbol [arg]. The number indicates the
// number of arguments (not including the receiver).
OPCODE(SUPER_0, 0, 4)
OPCODE(SUPER_1, -1, 4)
OPCODE(SUPER_2, -2, 4)
OPCODE(SUPER_3, -3, 4)
OPCODE(SUPER_4, -4, 4)
OPCODE(SUPER_5, -5, 4)
OPCODE(SUPER_6, -6, 4)
OPCODE(SUPER_7, -7, 4)
OPCODE(SUPER_8, -8, 4)
OPCODE(SUPER_9, -9, 4)
OPCODE(SUPER_10, -10, 4)
OPCODE(SUPER_11, -11, 4)
OPCODE(SUPER_12, -12, 4)
OPCODE(SUPER_13, -13, 4)
OPCODE(SUPER_14, -14, 4)
OPCODE(SUPER_15, -15, 4)
OPCODE(SUPER_16, -16, 4)

// Jump the instruction pointer [arg] forward.
OPCODE(JUMP, 0, 2)

// Jump the instruction pointer [arg] backward.
OPCODE(LOOP, 0, 2)

// Pop and if not truthy then jump the instruction pointer [arg] forward.
OPCODE(JUMP_IF, -1, 2)

// If the top of the stack is false, jump [arg] forward. Otherwise, pop and
// continue.
OPCODE(AND, -1, 2)

// If the top of the stack is non-false, jump [arg] forward. Otherwise, pop
// and continue.
OPCODE(OR, -1, 2)

// Close the upvalue for the local on the top of the stack, then pop it.
OPCODE(CLOSE_UPVALUE, -1, 0)

// Exit from the current function and return the value on the top of the
// stack.
OPCODE(RETURN, 0, 0)

// Creates a closure for the function stored at [arg] in the constant table.
// Following the function argument is a number of arguments, two for each
// upvalue. The first is true if the variable being captured is a local (as
// opposed to an upvalue), and the second is the index of the local or
// upvalue being captured.
//
// Pushes the created closure.
OPCODE(CLOSURE, 1, -1)

// Creates a new instance of a class.
// Assumes the class object is in slot zero, and replaces it with the new
// uninitialized instance of that class. This opcode is only emitted by the
// compiler-generated constructor metaclass methods.
OPCODE(CONSTRUCT, 0, 0)

// Creates a new instance of a foreign class.
// Assumes the class object is in slot zero, and replaces it with the new
// uninitialized instance of that class. This opcode is only emitted by the
// compiler-generated constructor metaclass methods.
OPCODE(FOREIGN_CONSTRUCT, 0, 0)

// Creates a class. Top of stack is the superclass. Below that is a string for
// the name of the class. Byte [arg] is the number of fields in the class.
OPCODE(CLASS, -1, 1)

// Ends a class. 
// Atm the stack contains the class and the ClassAttributes (or null).
OPCODE(END_CLASS, -2, 0)

// Creates a foreign class. Top of stack is the superclass. Below that is a
// string for the name of the class.
OPCODE(FOREIGN_CLASS, -1, 0)

// Define a method for symbol [arg]. The class receiving the method is popped
// off the stack, then the function defining the body is popped.
//
// If a foreign method is being defined, the "function" will be a string
// identifying the foreign method. Otherwise, it will be a function or
// closure.
OPCODE(METHOD_INSTANCE, -2, 2)

// Define a method for symbol [arg]. The class whose metaclass will receive
// the method is popped off the stack, then the function defining the body is
// popped.
// If a foreign method is being defined, the "function" will be a string
// identifying the foreign method. Otherwise, it will be a function or
// closure.
OPCODE(METHOD_STATIC, -2, 2)

// This is executed at the end of the module's body. Pushes NULL onto the stack
// as the "return value" of the import statement and stores the module as the
// most recently imported one.
OPCODE(END_MODULE, 1, 0)

// Import a module whose name is the string stored at [arg] in the constant
// table.
// Pushes null onto the stack so that the fiber for the imported module can
// replace that with a dummy value when it returns. (Fibers always return a
// value when resuming a caller.)
OPCODE(IMPORT_MODULE, 1, 2)

// Import a variable from the most recently imported module. The name of the
// variable to import is at [arg] in the constant table. Pushes the loaded
// variable's value.
OPCODE(IMPORT_VARIABLE, 1, 2)

// This pseudo-instruction indicates the end of the bytecode. It should
// always be preceded by a `CODE_RETURN`, so is never actually executed.
OPCODE(END, 0, 0)
// END FILE "opcodes.h"
    #undef OPCODE
};

// Returns the number of bytes for the arguments to the instruction 
// at [ip] in [fn]'s bytecode.
CRD_CODE extern int getByteCountForArguments(const Buffer<u8>& bytecode, Buffer<Value>& constants, int ip) {
    int byteCnt = byteCount[bytecode.data[ip]];
    if (byteCnt < 0) {
        int constant = (bytecode.data[ip + 1] << 8) | bytecode.data[ip + 2];
        ObjFn* loadedFn = AS_FN(constants.data[constant]);
        // There are two bytes for the constant, then two for each upvalue.
        byteCnt = 2 + (loadedFn->numUpvalues * 2);
    }
    return byteCnt;
};

/************************************************************************
 * EXPRESSIONS
 ************************************************************************
*/

CRD_CODE void infix_operator(GrammarRule* rule, bool canAssign) {
    // An infix operator cannot end an expression.
    rule->parser->ignoreNewlines();
    // Compile the right-hand side.
    rule->comp->parsePrecedence((Precedence)(rule->precedence + 1));
    // Call the operator method on the left-hand side.
    Signature signature = { rule->name, (int)strlen(rule->name), SIG_METHOD, 1, rule->comp };
    signature.call(CODE_CALL_0);
}

CRD_CODE void prefix_unaryOp(GrammarRule* rule, bool canAssign) {
    // An infix operator cannot end an expression.
    rule->parser->ignoreNewlines();
    // Compile the right-hand side.
    rule->comp->parsePrecedence((Precedence)(PREC_UNARY + 1));
    // Call the operator method on the left-hand side.
    rule->comp->emit.callMethod(0, rule->name, 1);
}

CRD_CODE void signature_mixed(GrammarRule* rule, Signature* sign) {
    sign->type = SIG_GETTER;
    // If there is a parameter, it's an infix operator, otherwise it's unary.
    if (rule->parser->match(TOKEN_LEFT_PAREN)) {
        // Add the RHS parameter.
        sign->type = SIG_METHOD;
        sign->arity = 1;
        // Parse the parameter name.
        rule->comp->declareNamedVariable();
        rule->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after parameter name.");
    }
}

CRD_CODE void signature_infix(GrammarRule* rule, Signature* sign) {
    // Add the RHS parameter.
    sign->type = SIG_METHOD;
    sign->arity = 1;
    // Parse the parameter name.
    rule->parser->consume(TOKEN_LEFT_PAREN, "Expect '(' after operator name.");
    rule->comp->declareNamedVariable();
    rule->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after parameter name.");
}

CRD_CODE void signature_unary(GrammarRule* rule, Signature* sign) {
    // Do nothing. The name is already complete.
    sign->type = SIG_GETTER;
}

CRD_CODE void prefix_constant(GrammarRule* rule, bool canAssign, Code code) {
    Token* prev = rule->parser->previous;
    if (prev->type == TOKEN_NUMBER || prev->type == TOKEN_STRING) rule->comp->emit.emitConstant(prev->value);
    else rule->comp->emit.emitOp(code);
}

CRD_CODE void infix_logical(GrammarRule* rule, bool canAssign, Code code) {
    rule->parser->ignoreNewlines();
    int jump = rule->comp->emit.emitJump(code);
    rule->comp->parsePrecedence(rule->precedence);
    rule->comp->emit.patchJump(jump);
}

CRD_CODE void infix_conditional(GrammarRule* rule, bool canAssign) {
    // Ignore newline after '?'.
    rule->parser->ignoreNewlines();
    // Jump to the else branch if the condition is false.
    int ifJump = rule->comp->emit.emitJump(CODE_JUMP_IF);
    // Compile the then branch.
    rule->comp->parsePrecedence(PREC_CONDITIONAL);
    rule->parser->consume(TOKEN_COLON, "Expect ':' after then branch of conditional operator.");
    rule->parser->ignoreNewlines();
    // Jump over the else branch when the if branch is taken.
    int elseJump = rule->comp->emit.emitJump(CODE_JUMP);
    // Compile the else branch.
    rule->comp->emit.patchJump(ifJump);
    rule->comp->parsePrecedence(PREC_ASSIGNMENT);
    // Patch the jump over the else.
    rule->comp->emit.patchJump(elseJump);
}

CRD_CODE void infix_call(GrammarRule* rule, bool canAssign) {
    rule->parser->ignoreNewlines();
    rule->parser->consume(TOKEN_NAME, "Expect method name after '.'.");
    Signature::namedCall(rule->comp, canAssign, CODE_CALL_0);
}

// A parenthesized expression.
CRD_CODE void prefix_grouping(GrammarRule* rule, bool canAssign) {
    rule->comp->expression();
    rule->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after expression.");
}

CRD_CODE void prefix_listmap(GrammarRule* rule, bool canAssign, bool isList) {
    // Instantiate a new list.
    rule->comp->loadCoreVariable(isList ? "List" : "Map");
    rule->comp->emit.callMethod(0, "new()", 5);
    // Compile the list elements. Each one compiles to a ".add()" call.
    do {
        rule->parser->ignoreNewlines();
        // Stop if we hit the end of the list.
        TokenType type = isList ? TOKEN_RIGHT_BRACKET : TOKEN_RIGHT_BRACE;
        if (rule->parser->peek() == type) break;
        if (!isList) {
            // The key.
            rule->comp->parsePrecedence(PREC_UNARY);
            rule->parser->consume(TOKEN_COLON, "Expect ':' after map key.");
            rule->parser->ignoreNewlines();
        }
        // The element or value
        rule->comp->expression();
        const char* addCore = isList ? "addCore_(_)" : "addCore_(_,_)";
        int coreLen = isList ? 11 : 13;
        rule->comp->emit.callMethod(isList ? 1 : 2, addCore, coreLen);
    } while (rule->parser->match(TOKEN_COMMA));

    // Allow newlines before the closing ']'.
    rule->parser->ignoreNewlines();
    TokenType type = isList ? TOKEN_RIGHT_BRACKET : TOKEN_RIGHT_BRACE;
    const char* mess = isList ? "Expect ']' after list elements." : "Expect '}' after map entries.";
    rule->parser->consume(type, mess);
}

// Subscript or "array indexing" operator like `foo[bar]`.
CRD_CODE void infix_listmap(GrammarRule* rule, bool canAssign) {
    Signature signature = { "", 0, SIG_SUBSCRIPT, 0, rule->comp };
    // Parse the argument list.
    signature.finishArgOrParamList(true);
    rule->parser->consume(TOKEN_RIGHT_BRACKET, "Expect ']' after arguments.");
    rule->parser->allowLineBeforeDot();
    if (canAssign && rule->parser->match(TOKEN_EQ)) {
        signature.type = SIG_SUBSCRIPT_SETTER;
        // Compile the assigned value.
        signature.validateNumParameters(++signature.arity);
        rule->comp->expression();
    }
    signature.call(CODE_CALL_0);
}

CRD_CODE void signature_listmap(GrammarRule* rule, Signature* sign) {
    sign->type = SIG_SUBSCRIPT;
    // The signature currently has "[" as its name since that was the token that
    // matched it. Clear that out.
    sign->length = 0;
    // Parse the parameters inside the subscript.
    sign->finishArgOrParamList(false);
    rule->parser->consume(TOKEN_RIGHT_BRACKET, "Expect ']' after parameters.");
    sign->maybeSetter();
}

CRD_CODE void signature_constructor(GrammarRule* rule, Signature* sign) {
    rule->parser->consume(TOKEN_NAME, "Expect constructor name after 'construct'.");
    // Capture the name.
    *sign = Signature(rule->comp, SIG_INITIALIZER);
    if (rule->parser->match( TOKEN_EQ)) rule->parser->parseError("A constructor cannot be a setter.");
    if (!rule->parser->match(TOKEN_LEFT_PAREN)) rule->parser->parseError("A constructor cannot be a getter.");
    else if (rule->parser->match(TOKEN_RIGHT_PAREN)) return;
    else {
        sign->finishArgOrParamList(false);
        rule->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after parameters.");
    }
}

CRD_CODE void prefix_classkeyword(GrammarRule* rule, bool canAssign, bool isSuper) {
    Compiler* enclosingClassComp = rule->comp->getEnclosingClassCompiler();
    if (enclosingClassComp == nullptr) rule->parser->parseError(isSuper ? "Cannot use 'super' outside of a method." :  "Cannot use 'this' outside of a method.");
    rule->comp->loadThis();
    // See if it's a named super call, or an unnamed one.
    if (isSuper && rule->parser->match(TOKEN_DOT)) {
        // Compile the superclass call.
        rule->parser->consume(TOKEN_NAME, "Expect method name after 'super.'.");
        Signature::namedCall(rule->comp, canAssign, CODE_SUPER_0);
    } else if (isSuper && enclosingClassComp != nullptr) {
        // No explicit name, so use the name of the enclosing method. Make sure we
        // check that enclosingClass isn't nullptr first. We've already reported the
        // error, but we don't want to crash here.
        enclosingClassComp->enclosingClass->signature->methodCall(CODE_SUPER_0);
    }
}

CRD_CODE void prefix_field(GrammarRule* rule, bool canAssign) {
    // Initialize it with a fake value so we can keep parsing and minimize the
    // number of cascaded errors.
    int field = ObjClass::MAX_FIELDS;
    Compiler* test = rule->comp->getEnclosingClassCompiler();
    ClassInfo* enclosingClass = nullptr;
    if (test != nullptr) enclosingClass = test->enclosingClass;
    if (enclosingClass == nullptr) rule->parser->parseError("Cannot reference a field outside of a class definition.");
    else if (enclosingClass->isForeign) rule->parser->parseError("Cannot define fields in a foreign class.");
    else if (enclosingClass->inStatic) rule->parser->parseError("Cannot use an instance field in a static method.");
    else {
        // Look up the field, or implicitly define it.
        field = enclosingClass->fields.ensure(rule->comp->obj, rule->parser->previous->start, rule->parser->previous->length);

        if (field >= ObjClass::MAX_FIELDS) rule->parser->parseError("A class can only have %d fields.", ObjClass::MAX_FIELDS);
    }
    // If there's an "=" after a field name, it's an assignment.
    bool isLoad = true;
    if (canAssign && rule->parser->match(TOKEN_EQ)) {
        // Compile the right-hand side.
        rule->comp->expression();
        isLoad = false;
    }
    // If we're directly inside a method, use a more optimal instruction.
    if (rule->comp->parent != nullptr && rule->comp->parent->enclosingClass == enclosingClass) {
        rule->comp->emit.emitByteArg(isLoad ? CODE_LOAD_FIELD_THIS : CODE_STORE_FIELD_THIS, field);
    }
    else {
        rule->comp->loadThis();
        rule->comp->emit.emitByteArg(isLoad ? CODE_LOAD_FIELD : CODE_STORE_FIELD, field);
    }

    rule->parser->allowLineBeforeDot();
}

CRD_CODE void prefix_staticfield(GrammarRule* rule, bool canAssign) {
    Compiler* classCompiler = rule->comp->getEnclosingClassCompiler();
    if (classCompiler == nullptr) {
        rule->parser->parseError("Cannot use a static field outside of a class definition.");
        return;
    }
    // Look up the name in the scope chain.
    Token token = *rule->parser->previous;
    // If this is the first time we've seen this static field, implicitly
    // define it as a variable in the scope surrounding the class definition.
    if (classCompiler->resolveLocal(token.start, token.length) == -1) {
        int symbol = classCompiler->declareVariable(nullptr);
        // Implicitly initialize it to null.
        classCompiler->emit.emitOp(CODE_NULL);
        classCompiler->defineVariable(symbol);
    }
    // It definitely exists now, so resolve it properly. This is different from
    // the above resolveLocal() call because we may have already closed over it
    // as an upvalue.
    Variable variable = Variable::resolveName(rule->comp, token.start, token.length);
    variable.bareName(canAssign);
}

// Compiles a variable name or method call with an implicit receiver.
CRD_CODE void prefix_name(GrammarRule* rule, bool canAssign) {
    // Look for the name in the scope chain up to the nearest enclosing method.
    Token token = *rule->parser->previous;
    Variable variable(rule->comp, token.start, token.length);
    if (variable.index != -1) {
        variable.bareName(canAssign);
        return;
    }
    // If we're inside a method and the name is lowercase, treat it as a method
    // on this.
    Compiler* test = rule->comp->getEnclosingClassCompiler();
    if (Utils::isLocalName(token.start) && test != nullptr && test->enclosingClass != nullptr) {
        rule->comp->loadThis();
        Signature::namedCall(rule->comp, canAssign, CODE_CALL_0);
        return;
    }
    // Otherwise, look for a module-level variable with the name.
    variable.scope = SCOPE_MODULE;
    variable.index = rule->comp->module->variableNames.find(token.start, token.length);
    if (variable.index == -1) {
        // Implicitly define a module-level variable in
        // the hopes that we get a real definition later.
        variable.index = rule->comp->module->declareVariable(rule->comp->obj, token.start, token.length, token.line);
        if (variable.index == -2) rule->parser->parseError("Too many module variables defined.");
    }
    variable.bareName(canAssign);
}

// Compiles a method signature for a named method or setter.
CRD_CODE void signature_name(GrammarRule* rule, Signature* signature) {
    signature->type = SIG_GETTER;
    // If it's a setter, it can't also have a parameter list.
    if (signature->maybeSetter()) return;
    // The parameter list is optional.
    if (!rule->parser->match(TOKEN_LEFT_PAREN)) return;
    signature->type = SIG_METHOD;
    // Allow new line before an empty argument list
    rule->parser->ignoreNewlines();
    // Allow an empty parameter list.
    if (rule->parser->match(TOKEN_RIGHT_PAREN)) return;
    signature->finishArgOrParamList(false);
    rule->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after parameters.");
}

// A string literal that contains interpolated expressions.
// Interpolation is syntactic sugar for calling ".join()" on a list. So the
// string:
//     "a %(b + c) d"
// is compiled roughly like:
//     ["a ", b + c, " d"].join()
CRD_CODE static void stringInterpolation(GrammarRule* rule, bool canAssign) {
    // Instantiate a new list.
    rule->comp->loadCoreVariable("List");
    rule->comp->emit.callMethod(0, "new()", 5);
    do {
        // The opening string part.
        rule->comp->emit.emitConstant(rule->parser->previous->value);
        rule->comp->emit.callMethod(1, "addCore_(_)", 11);
        // The interpolated expression.
        rule->parser->ignoreNewlines();
        rule->comp->expression();
        rule->comp->emit.callMethod(1, "addCore_(_)", 11);
        rule->parser->ignoreNewlines();
    } while (rule->parser->match(TOKEN_INTERPOLATION));
    // The trailing string part.
    rule->parser->consume(TOKEN_STRING, "Expect end of string interpolation.");
    rule->comp->emit.emitConstant(rule->parser->previous->value);
    rule->comp->emit.callMethod(1, "addCore_(_)", 11);
    // The list of interpolated parts.
    rule->comp->emit.callMethod(0, "join()", 6);
}

CRD_CODE void GrammarRule::init(Compiler* comp) { 
    this->comp = comp; 
    this->parser = comp->parser;
}

CRD_CODE static GrammarRule makePrefix(GrammarFn prefix) {
    return GrammarRule(prefix, nullptr, nullptr, PREC_NONE, nullptr);
}

CRD_CODE static GrammarRule makeInfix(Precedence prec, GrammarFn infix) {
    return GrammarRule(nullptr, infix, nullptr, prec, nullptr);
}

CRD_CODE static GrammarRule makeInfixOperator(Precedence prec, const char* name) {
    return GrammarRule(nullptr, infix_operator, signature_infix, prec, name);
}

CRD_CODE static GrammarRule makePrefixOperator(const char* name) {
    return GrammarRule(prefix_unaryOp, nullptr, signature_unary, PREC_NONE, name);
}

CRD_CODE static GrammarRule makeOperator(const char* name) {
    return GrammarRule(prefix_unaryOp, infix_operator, signature_mixed, PREC_TERM, name);
}

CRD_CODE GrammarRule GrammarRule::rules[] = {
        /* TOKEN_LEFT_PAREN    */ makePrefix(prefix_grouping),
        /* TOKEN_RIGHT_PAREN   */ GrammarRule(),
        /* TOKEN_LEFT_BRACKET  */ GrammarRule(
            [](GrammarRule* rule, bool canAssign) { prefix_listmap(rule, canAssign, true); }, 
                infix_listmap, signature_listmap, PREC_CALL, nullptr),
        /* TOKEN_RIGHT_BRACKET */ GrammarRule(),
        /* TOKEN_LEFT_BRACE    */ makePrefix(
            [](GrammarRule* rule, bool canAssign) { prefix_listmap(rule, canAssign, false); }
        ),
        /* TOKEN_RIGHT_BRACE   */ GrammarRule(),
        /* TOKEN_COLON         */ GrammarRule(),
        /* TOKEN_DOT           */ makeInfix(PREC_CALL, infix_call),
        /* TOKEN_DOTDOT        */ makeInfixOperator(PREC_RANGE, ".."),
        /* TOKEN_DOTDOTDOT     */ makeInfixOperator(PREC_RANGE, "..."),
        /* TOKEN_COMMA         */ GrammarRule(),
        /* TOKEN_STAR          */ makeInfixOperator(PREC_FACTOR, "*"),
        /* TOKEN_SLASH         */ makeInfixOperator(PREC_FACTOR, "/"),
        /* TOKEN_PERCENT       */ makeInfixOperator(PREC_FACTOR, "%"),
        /* TOKEN_HASH          */ GrammarRule(),
        /* TOKEN_PLUS          */ makeInfixOperator(PREC_TERM, "+"),
        /* TOKEN_MINUS         */ makeOperator("-"),
        /* TOKEN_LTLT          */ makeInfixOperator(PREC_BITWISE_SHIFT, "<<"),
        /* TOKEN_GTGT          */ makeInfixOperator(PREC_BITWISE_SHIFT, ">>"),
        /* TOKEN_PIPE          */ makeInfixOperator(PREC_BITWISE_OR, "|"),
        /* TOKEN_PIPEPIPE      */ makeInfix(PREC_LOGICAL_OR, [](GrammarRule* rule, bool canAssign) { infix_logical(rule, canAssign, CODE_OR); }),
        /* TOKEN_CARET         */ makeInfixOperator(PREC_BITWISE_XOR, "^"),
        /* TOKEN_AMP           */ makeInfixOperator(PREC_BITWISE_AND, "&"),
        /* TOKEN_AMPAMP        */ makeInfix(PREC_LOGICAL_AND, [](GrammarRule* rule, bool canAssign) { infix_logical(rule, canAssign, CODE_AND); }),
        /* TOKEN_BANG          */ makePrefixOperator("!"),
        /* TOKEN_TILDE         */ makePrefixOperator("~"),
        /* TOKEN_QUESTION      */ makeInfix(PREC_ASSIGNMENT, infix_conditional),
        /* TOKEN_EQ            */ GrammarRule(),
        /* TOKEN_LT            */ makeInfixOperator(PREC_COMPARISON, "<"),
        /* TOKEN_GT            */ makeInfixOperator(PREC_COMPARISON, ">"),
        /* TOKEN_LTEQ          */ makeInfixOperator(PREC_COMPARISON, "<="),
        /* TOKEN_GTEQ          */ makeInfixOperator(PREC_COMPARISON, ">="),
        /* TOKEN_EQEQ          */ makeInfixOperator(PREC_EQUALITY, "=="),
        /* TOKEN_BANGEQ        */ makeInfixOperator(PREC_EQUALITY, "!="),
        /* TOKEN_BREAK         */ GrammarRule(),
        /* TOKEN_CONTINUE      */ GrammarRule(),
        /* TOKEN_CLASS         */ GrammarRule(),
        /* TOKEN_CONSTRUCT     */ GrammarRule(nullptr, nullptr, signature_constructor, PREC_NONE, nullptr),
        /* TOKEN_ELSE          */ GrammarRule(),
        /* TOKEN_FALSE         */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, CODE_FALSE); }),
        /* TOKEN_FOR           */ GrammarRule(),
        /* TOKEN_FOREIGN       */ GrammarRule(),
        /* TOKEN_IF            */ GrammarRule(),
        /* TOKEN_IMPORT        */ GrammarRule(),
        /* TOKEN_AS            */ GrammarRule(),
        /* TOKEN_IN            */ GrammarRule(),
        /* TOKEN_IS            */ makeInfixOperator(PREC_IS, "is"),
        /* TOKEN_NULL          */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, CODE_NULL); }),
        /* TOKEN_RETURN        */ GrammarRule(),
        /* TOKEN_STATIC        */ GrammarRule(),
        /* TOKEN_SUPER         */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_classkeyword(rule, canAssign, true); }),
        /* TOKEN_THIS          */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_classkeyword(rule, canAssign, false); }),
        /* TOKEN_TRUE          */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, CODE_TRUE); }),
        /* TOKEN_VAR           */ GrammarRule(),
        /* TOKEN_WHILE         */ GrammarRule(),
        /* TOKEN_FIELD         */ makePrefix(prefix_field),
        /* TOKEN_STATIC_FIELD  */ makePrefix(prefix_staticfield),
        /* TOKEN_NAME          */ GrammarRule(prefix_name, nullptr, signature_name, PREC_NONE, nullptr),
        /* TOKEN_NUMBER        */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, CODE_CONSTANT); }),
        /* TOKEN_STRING        */ makePrefix([](GrammarRule* rule, bool canAssign) { prefix_constant(rule, canAssign, CODE_CONSTANT); }),
        /* TOKEN_INTERPOLATION */ makePrefix(stringInterpolation),
        /* TOKEN_LINE          */ GrammarRule(),
        /* TOKEN_ERROR         */ GrammarRule(),
        /* TOKEN_EOF           */ GrammarRule()};

/************************************************************************
 * STATEMENTS & DEFINITIONS
 ************************************************************************
*/

CRD_CODE Statement::Statement(Compiler* compiler) {
    this->compiler = compiler;
}

CRD_CODE void IfStatement::compile() {
    // Compile the condition.
    this->compiler->parser->consume(TOKEN_LEFT_PAREN, "Expect '(' after 'if'.");
    this->compiler->expression();
    this->compiler->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after if condition.");
    // Jump to the else branch if the condition is false.
    int ifJump = this->compiler->emit.emitJump(CODE_JUMP_IF);
    // Compile the then branch.
    this->compiler->statement();
    // Compile the else branch if there is one.
    if (this->compiler->parser->match(TOKEN_ELSE)) {
        // Jump over the else branch when the if branch is taken.
        int elseJump = this->compiler->emit.emitJump(CODE_JUMP);
        this->compiler->emit.patchJump(ifJump);
        this->compiler->statement();
        // Patch the jump over the else.
        this->compiler->emit.patchJump(elseJump);
    }
    else this->compiler->emit.patchJump(ifJump);
}

CRD_CODE Loop::Loop(Compiler* compiler): Statement(compiler) {
    this->emit = &compiler->emit;
}

CRD_CODE void Loop::startLoop() {
    this->enclosing = compiler->loop;
    this->start = compiler->emit.fn->code.count - 1;
    this->scopeDepth = compiler->scopeDepth;
    compiler->loop = this;
}

CRD_CODE void Loop::testExitLoop() {
    this->exitJump = this->emit->emitJump(CODE_JUMP_IF);
}

CRD_CODE void Loop::loopBody() {
    this->body = this->emit->fn->code.count;
    this->compiler->statement();
}

CRD_CODE void Loop::endLoop() {
    // We don't check for overflow here since the forward jump over the loop body
    // will report an error for the same problem.
    int loopOffset = this->emit->fn->code.count - this->start + 2;
    this->emit->emitShortArg(CODE_LOOP, loopOffset);
    this->emit->patchJump(this->exitJump);
    // Find any break placeholder instructions (which will be CODE_END in the
    // bytecode) and replace them with real jumps.
    int i = this->body;
    while (i < this->emit->fn->code.count) {
        if (this->emit->fn->code.data[i] == CODE_END) {
            this->emit->fn->code.data[i] = CODE_JUMP;
            this->emit->patchJump(i + 1);
            i += 3;
        }
        else {
            // Skip this instruction and its arguments.
            i += 1 + getByteCountForArguments(this->emit->fn->code, this->emit->fn->constants, i);
        }
    }
    this->compiler->loop = this->enclosing;
}

CRD_CODE void WhileStatement::compile() {
    this->startLoop();
    this->compiler->parser->consume(TOKEN_LEFT_PAREN, "Expect '(' after 'while'.");
    this->compiler->expression();
    this->compiler->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after while condition.");
    this->testExitLoop();
    this->loopBody();
    this->endLoop();
}

CRD_CODE void ForStatement::compile() {
    // Create a scope for the hidden local variables used for the iterator.
    this->compiler->pushScope();
    this->compiler->parser->consume(TOKEN_LEFT_PAREN, "Expect '(' after 'for'.");
    this->compiler->parser->consume(TOKEN_NAME, "Expect for loop variable name.");
    // Remember the name of the loop variable.
    const char* name = this->compiler->parser->previous->start;
    int nameLength = this->compiler->parser->previous->length;
    this->compiler->parser->consume(TOKEN_IN, "Expect 'in' after loop variable.");
    this->compiler->parser->ignoreNewlines();
    // Evaluate the sequence expression and store it in a hidden local variable.
    // The space in the variable name ensures it won't collide with a user-defined
    // variable.
    this->compiler->expression();
    // Verify that there is space to hidden local variables.
    // Note that we expect only two addLocal calls next to each other in the
    // following code.
    if (compiler->numLocals + 2 > Compiler::MAX_LOCALS) {
        this->compiler->parser->parseError("Cannot declare more than %d variables in one scope. (Not enough space for for-loops internal variables)", Compiler::MAX_LOCALS);
        return;
    }
    int seqSlot = this->compiler->addLocal("seq ", 4);
    // Create another hidden local for the iterator object.
    this->compiler->emit.emitOp(CODE_NULL);
    int iterSlot = this->compiler->addLocal("iter ", 5);
    this->compiler->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after loop expression.");
    this->startLoop();
    // Advance the iterator by calling the ".iterate" method on the sequence.
    this->compiler->emit.loadLocal(seqSlot);
    this->compiler->emit.loadLocal(iterSlot);
    // Update and test the iterator.
    this->compiler->emit.callMethod(1, "iterate(_)", 10);
    this->compiler->emit.emitByteArg(CODE_STORE_LOCAL, iterSlot);
    this->testExitLoop();
    // Get the current value in the sequence by calling ".iteratorValue".
    this->compiler->emit.loadLocal(seqSlot);
    this->compiler->emit.loadLocal(iterSlot);
    this->compiler->emit.callMethod(1, "iteratorValue(_)", 16);
    // Bind the loop variable in its own scope. This ensures we get a fresh
    // variable each iteration so that closures for it don't all see the same one.
    this->compiler->pushScope();
    this->compiler->addLocal(name, nameLength);
    this->loopBody();
    // Loop variable.
    this->compiler->popScope();
    this->endLoop();
    // Hidden variables.
    this->compiler->popScope();
}

CRD_CODE void VariableDefinition::compile() {
    // Grab its name, but don't declare it yet. A (local) variable shouldn't be
    // in scope in its own initializer.
    this->compiler->parser->consume(TOKEN_NAME, "Expect variable name.");
    Token nameToken = *this->compiler->parser->previous;
    // Compile the initializer.
    if (this->compiler->parser->match(TOKEN_EQ)) {
        this->compiler->parser->ignoreNewlines();
        this->compiler->expression();
    }
    else {
        // Default initialize it to null.
        this->compiler->emit.emitOp(CODE_NULL);
    }
    // Now put it in scope.
    int symbol = this->compiler->declareVariable(&nameToken);
    this->compiler->defineVariable(symbol);
}

CRD_CODE void ImportDefinition::compile() {
    this->compiler->parser->ignoreNewlines();
    this->compiler->parser->consume(TOKEN_STRING, "Expect a string after 'import'.");
    int moduleConstant = this->compiler->emit.addConstant(this->compiler->parser->previous->value);
    // Load the module.
    this->compiler->emit.emitShortArg(CODE_IMPORT_MODULE, moduleConstant);
    // Discard the unused result value from calling the module body's closure.
    this->compiler->emit.emitOp(CODE_POP);
    // The for clause is optional.
    if (!this->compiler->parser->match(TOKEN_FOR)) return;
    // Compile the comma-separated list of variables to import.
    do {
        this->compiler->parser->ignoreNewlines();
        this->compiler->parser->consume(TOKEN_NAME, "Expect variable name.");
        // We need to hold onto the source variable,
        // in order to reference it in the import later
        Token* sourceVariableToken = this->compiler->parser->previous;
        // Define a string constant for the original variable name.
        Value obj = ObjString::create(this->compiler->obj, sourceVariableToken->start, sourceVariableToken->length);
        int sourceVariableConstant = this->compiler->emit.addConstant(obj);
        // Store the symbol we care about for the variable
        int slot = -1;
        if (this->compiler->parser->match(TOKEN_AS)) {
            // import "module" for Source as Dest
            // Use 'Dest' as the name by declaring a new variable for it.
            // This parses a name after the 'as' and defines it.
            slot = this->compiler->declareNamedVariable();
        } else {
            // import "module" for Source
            // Uses 'Source' as the name directly
            slot = this->compiler->declareVariable(sourceVariableToken);
        }
        // Load the variable from the other module.
        this->compiler->emit.emitShortArg(CODE_IMPORT_VARIABLE, sourceVariableConstant);
        // Store the result in the variable here.
        this->compiler->defineVariable(slot);
    } while (this->compiler->parser->match(TOKEN_COMMA));
}

CRD_CODE void ClassDefinition::compile() {
    // Create a variable to store the class in.
    Variable classVariable(this->compiler);
    classVariable.scope = this->compiler->scopeDepth == -1 ? SCOPE_MODULE : SCOPE_LOCAL;
    classVariable.index = this->compiler->declareNamedVariable();
    // Create shared class name value
    Value obj = ObjString::create(this->compiler->obj, this->compiler->parser->previous->start, this->compiler->parser->previous->length);
    // Make a string constant for the name.
    this->compiler->emit.emitConstant(obj);
    // Load the superclass (if there is one).
    // Implicitly inherit from Object.
    if (this->compiler->parser->match(TOKEN_IS)) {
        this->compiler->parsePrecedence(PREC_CALL);
    } else this->compiler->loadCoreVariable("Object");
    // Store a placeholder for the number of fields argument. We don't know the
    // count until we've compiled all the methods to see which fields are used.
    int numFieldsInstruction = -1;
    if (this->isForeign) {
        this->compiler->emit.emitOp(CODE_FOREIGN_CLASS);
    } else {
        numFieldsInstruction =this->compiler->emit.emitByteArg(CODE_CLASS, 255);
    }
    // Store it in its name.
    this->compiler->defineVariable(classVariable.index);
    // Push a local variable scope. Static fields in a class body are hoisted out
    // into local variables declared in this scope. Methods that use them will
    // have upvalues referencing them.
    this->compiler->pushScope();
    ClassInfo classInfo(this->compiler->obj);
    classInfo.isForeign = isForeign;
    classInfo.name = AS_STRING(obj);
    // Allocate attribute maps if necessary.
    // A method will allocate the methods one if needed
    // Copy any existing attributes into the class
    // We use count instead of numAttributes to distinguish between compiletime 
    // attributes and runtime attributes
    classInfo.classAttributes = this->compiler->attributes->count > 0
                                    ? ObjMap::create(this->compiler->obj)
                                    : NULL;
    this->compiler->copyAttributes(classInfo.classAttributes);
    // Set up a symbol table for the class's fields. We'll initially compile
    // them to slots starting at zero. When the method is bound to the class, the
    // bytecode will be adjusted by [bindMethod] to take inherited fields
    // into account.
    classInfo.fields.init();
    // Set up symbol buffers to track duplicate static and instance methods.
    classInfo.methods.init();
    classInfo.staticMethods.init();
    compiler->enclosingClass = &classInfo;
    // Compile the method definitions.
    this->compiler->parser->consume(TOKEN_LEFT_BRACE, "Expect '{' after class declaration.");
    this->compiler->parser->matchLine();
    while (!this->compiler->parser->match(TOKEN_RIGHT_BRACE)) {
        if (!this->method(classVariable)) break;
        // Don't require a newline after the last definition.
        if (this->compiler->parser->match(TOKEN_RIGHT_BRACE)) break;
        this->compiler->parser->consumeLine("Expect newline after definition in class.");
    }
    // If any attributes are present,
    // instantiate a ClassAttributes instance for the class
    // and send it over to CODE_END_CLASS
    bool hasAttr = classInfo.classAttributes != nullptr || classInfo.methodAttributes != nullptr;
    if (hasAttr) {
        classInfo.emitClassAttributes(this->compiler, &this->compiler->emit);
        classVariable.loadVariable();
        // At the moment, we don't have other uses for CODE_END_CLASS,
        // so we put it inside this condition. Later, we can always
        // emit it and use it as needed.
        this->compiler->emit.emitOp(CODE_END_CLASS);
    }
    // Update the class with the number of fields.
    if (!this->isForeign) this->compiler->emit.fn->code.data[numFieldsInstruction] = (u8) classInfo.fields.count;
    // Clear symbol tables for tracking field and method names.
    classInfo.fields.clear(this->compiler->obj);
    classInfo.methods.clear(this->compiler->obj);
    classInfo.staticMethods.clear(this->compiler->obj);
    compiler->enclosingClass = nullptr;
    this->compiler->popScope();
}

CRD_CODE void ClassDefinition::createConstructor(Signature* signature, int initializerSymbol) {
    Compiler methodCompiler(this->compiler->obj, true, this->compiler, this->compiler->parser);
    methodCompiler.init();
    // Allocate the instance.
    methodCompiler.emit.emitOp(this->compiler->enclosingClass->isForeign ? CODE_FOREIGN_CONSTRUCT : CODE_CONSTRUCT);
    // Run its initializer.
    methodCompiler.emit.emitShortArg((Code)(CODE_CALL_0 + signature->arity), initializerSymbol);
    // Return the instance.
    methodCompiler.emit.emitOp(CODE_RETURN);
    methodCompiler.finalizeCompilation("", 0);
}

CRD_CODE void ClassDefinition::defineMethod(Variable classVariable, bool isStatic, int methodSymbol) {
    // Load the class. We have to do this for each method because we can't
    // keep the class on top of the stack. If there are static fields, they
    // will be locals above the initial variable slot for the class on the
    // stack. To skip past those, we just load the class each time right before
    // defining a method.
    classVariable.loadVariable();
    // Define the method.
    Code instruction = isStatic ? CODE_METHOD_STATIC : CODE_METHOD_INSTANCE;
    this->compiler->emit.emitShortArg(instruction, methodSymbol);
}

CRD_CODE int ClassDefinition::declareMethod(Signature* signature, const char* name, int length) {
    int symbol = signature->signatureSymbol();
    // See if the class has already declared method with this signature.
    ClassInfo* classInfo = compiler->enclosingClass;
    Buffer<int>* methods = classInfo->inStatic
                               ? &classInfo->staticMethods
                               : &classInfo->methods;
    for (int i = 0; i < methods->count; i++) {
        if (methods->data[i] == symbol) {
            const char* staticPrefix = classInfo->inStatic ? "static " : "";
            this->compiler->parser->parseError("Class %s already defines a %smethod '%s'.",
                  &compiler->enclosingClass->name->value, staticPrefix, name);
            break;
        }
    }
    methods->write(this->compiler->obj, symbol);
    return symbol;
}

CRD_CODE bool ClassDefinition::method(Variable classVariable) {
    // Parse any attributes before the method and store them
    if (this->compiler->parser->matchAttribute(this->compiler)) {
        return this->method(classVariable);
    }
    bool isForeignMethod = this->compiler->parser->match(TOKEN_FOREIGN);
    bool isStatic = this->compiler->parser->match(TOKEN_STATIC);
    compiler->enclosingClass->inStatic = isStatic;
    GrammarRule* signatureFn = this->compiler->getRule(this->compiler->parser->current->type);
    this->compiler->parser->nextToken();
    if (signatureFn->method == nullptr) {
        this->compiler->parser->parseError("Expect method definition.");
        return false;
    }
    // Build the method signature.
    Compiler methodCompiler(this->compiler->obj, true, this->compiler, this->compiler->parser);
    Signature signature(&methodCompiler, SIG_GETTER);
    this->compiler->enclosingClass->signature = &signature;
    methodCompiler.init();
    // Compile the method signature.
    signatureFn->init(&methodCompiler);
    signatureFn->method(signatureFn, &signature);
    methodCompiler.isInitializer = signature.type == SIG_INITIALIZER;
    if (isStatic && signature.type == SIG_INITIALIZER) {
        this->compiler->parser->parseError("A constructor cannot be static.");
    }
    // Include the full signature in debug messages in stack traces.
    char fullSignature[Signature::MAX_METHOD_SIGNATURE];
    int length;
    signature.signatureToString(fullSignature, &length);
    // Copy any attributes the compiler collected into the enclosing class
    this->compiler->copyMethodAttributes(isForeignMethod, isStatic, fullSignature, length, this->compiler->enclosingClass);
    // Check for duplicate methods. Doesn't matter that it's already been
    // defined, error will discard bytecode anyway.
    // Check if the method table already contains this symbol
    int methodSymbol = this->declareMethod(&signature, fullSignature, length);
    if (isForeignMethod) {
        // Define a constant for the signature.
        this->compiler->emit.emitConstant(ObjString::create(this->compiler->obj,
                                                 fullSignature, length));
        // We don't need the function we started compiling in the parameter list
        // any more.
        methodCompiler.obj->compiler = methodCompiler.parent;
    } else {
        this->compiler->parser->consume(TOKEN_LEFT_BRACE, "Expect '{' to begin method body.");
        methodCompiler.finishBody();
        methodCompiler.finalizeCompilation(fullSignature, length);
    }
    // Define the method. For a constructor, this defines the instance
    // initializer method.
    this->defineMethod(classVariable, isStatic, methodSymbol);
    if (signature.type == SIG_INITIALIZER) {
        // Also define a matching constructor method on the metaclass.
        signature.type = SIG_METHOD;
        int constructorSymbol = signature.signatureSymbol();
        this->createConstructor(&signature, methodSymbol);
        this->defineMethod(classVariable, true, constructorSymbol);
    }
    return true;
}
} // namespace magpie// END FILE "statements.cpp"
// BEGIN FILE "compiler.cpp"

#if DEBUG_DUMP_COMPILED_CODE
#endif

namespace Cardinal {
CRD_CODE Compiler::Compiler(CardinalInterpreter* obj, bool isMethod, Compiler* parent, Parser* parser): parser(parser), parent(parent)  {
    if (isMethod) this->locals[0] = Local{"this", 4, -1, false};
    else this->locals[0] = Local{nullptr, 0, -1, false};
    if (parent == nullptr) this->scopeDepth = -1;
    else this->scopeDepth = 0;
    this->obj = obj;
}

CRD_CODE void Compiler::init() {
    this->module = this->parent->module;
    this->emit.setFunction(ObjFn::create(this->obj, this->module, this->numLocals));
    this->emit.init(this->parser, this->obj);
    this->attributes = ObjMap::create(this->obj);
}

CRD_CODE ObjFn* Compiler::compile(ObjModule* module, const char* source, bool isExpression, bool printErrors) {
    // Skip the UTF-8 BOM if there is one.
    if (strncmp(source, "\xEF\xBB\xBF", 3) == 0) source += 3;
    Parser p(this->obj, module, source, printErrors);
    this->obj->compiler = this;
    this->parser = &p;
    this->module = module;
    this->emit.setFunction(ObjFn::create(this->obj, this->module, this->numLocals));
    this->emit.init(this->parser, this->obj);
    this->attributes = ObjMap::create(this->obj);
    // Read the first token into next
    this->parser->nextToken();
    // Copy next -> current
    this->parser->nextToken();
    int numExistingVariables = module->variables.count;
    this->parser->ignoreNewlines();
    if (isExpression) {
        this->expression();
        this->parser->consume(TOKEN_EOF, "Expect end of expression.");
    }
    else {
        while (!this->parser->match(TOKEN_EOF)) {
            this->definition();
            // If there is no newline, it must be the end of file on the same line.
            if (!this->parser->matchLine()) {
                this->parser->consume(TOKEN_EOF, "Expect end of file.");
                break;
            }
        }
        this->emit.emitOp(CODE_END_MODULE);
    }
    this->emit.emitOp(CODE_RETURN);
    // See if there are any implicitly declared module-level variables that never
    // got an explicit definition. They will have values that are numbers
    // indicating the line where the variable was first used.
    for (int i = numExistingVariables; i < this->module->variables.count; i++) {
        if (IS_NUM(this->module->variables.data[i])) {
            // Synthesize a token for the original use site.
            this->parser->previous->type = TOKEN_NAME;
            this->parser->previous->start = this->module->variableNames.data[i]->value;
            this->parser->previous->length = this->module->variableNames.data[i]->length;
            this->parser->previous->line = (int) AS_NUM(this->module->variables.data[i]);
            this->parser->parseError("Variable is used but not defined.");
        }
    }
    return finalizeCompilation("(script)", 8);
}

CRD_CODE ObjFn* Compiler::finalizeCompilation(const char* debugName, int length) {
  // If we hit an error, don't finish the function since it's borked anyway.
    if (this->parser->hasError()) {
        this->obj->compiler = this->parent;
        return nullptr;
    }
    // Mark the end of the bytecode. Since it may contain multiple early returns,
    // we can't rely on CODE_RETURN to tell us we're at the end.
    this->emit.emitOp(CODE_END);
    this->emit.fn->bindName(this->obj, debugName, length);
    // In the function that contains this one, load the resulting function object.
    if (this->parent != nullptr) {
        int constant = this->parent->emit.addConstant(OBJ_VAL(this->emit.fn));
        // Wrap the function in a closure. We do this even if it has no upvalues so
        // that the VM can uniformly assume all called objects are closures. This
        // makes creating a function a little slower, but makes invoking them
        // faster. Given that functions are invoked more often than they are
        // created, this is a win.
        this->parent->emit.emitShortArg(CODE_CLOSURE, constant);
        // Emit arguments for each upvalue to know whether to capture a local or
        // an upvalue.
        for (int i = 0; i < this->emit.fn->numUpvalues; i++) {
            this->parent->emit.emitByte(this->upvalues[i].isLocal ? 1 : 0);
            this->parent->emit.emitByte(this->upvalues[i].index);
        }
    }
    this->obj->compiler = this->parent;
    #if DEBUG_DUMP_COMPILED_CODE
        Debug::dumpCode(this->obj, this->emit.fn);
    #endif
    return this->emit.fn;
}

CRD_CODE void Compiler::expression() {
    this->parsePrecedence(PREC_LOWEST);
}

CRD_CODE void Compiler::definition() {
    if(this->parser->matchAttribute(this)) {
        this->definition();
        return;
    }
    if (this->parser->match(TOKEN_CLASS)) {
        ClassDefinition clsdef(this, false);
        clsdef.compile();
        return;
    } else if (this->parser->match(TOKEN_FOREIGN)) {
        this->parser->consume(TOKEN_CLASS, "Expect 'class' after 'foreign'.");
        ClassDefinition clsdef(this, true);
        clsdef.compile();
        return;
    }
    this->disallowAttributes();
    if (this->parser->match(TOKEN_IMPORT)) {
        ImportDefinition importdef(this);
        importdef.compile();
    } else if (this->parser->match(TOKEN_VAR)) {
        VariableDefinition vardef(this);
        vardef.compile();
    } else this->statement();
}

CRD_CODE void Compiler::statement() {
    if (this->parser->match(TOKEN_BREAK)) {
        if (this->loop == nullptr) {
            this->parser->parseError("Cannot use 'break' outside of a loop.");
            return;
        }
        // Since we will be jumping out of the scope, make sure any locals in it
        // are discarded first.
        this->discardLocals(this->loop->scopeDepth + 1);
        // Emit a placeholder instruction for the jump to the end of the body. When
        // we're done compiling the loop body and know where the end is, we'll
        // replace these with `CODE_JUMP` instructions with appropriate offsets.
        // We use `CODE_END` here because that can't occur in the middle of
        // bytecode.
        this->emit.emitJump(CODE_END);
    }
    else if (this->parser->match(TOKEN_CONTINUE)) {
        if (this->loop == nullptr) {
            this->parser->parseError("Cannot use 'continue' outside of a loop.");
            return;
        }
        // Since we will be jumping out of the scope, make sure any locals in it
        // are discarded first.
        this->discardLocals(this->loop->scopeDepth + 1);
        // emit a jump back to the top of the loop
        int loopOffset = this->emit.fn->code.count - this->loop->start + 2;
        this->emit.emitShortArg(CODE_LOOP, loopOffset);
    }
    else if (this->parser->match(TOKEN_FOR)) {
        ForStatement forstat(this);
        forstat.compile();
    }
    else if (this->parser->match(TOKEN_IF)) {
        IfStatement ifstat(this);
        ifstat.compile();
    }
    else if (this->parser->match(TOKEN_RETURN)) {
        // Compile the return value.
        if (this->parser->peek() == TOKEN_LINE) {
            // If there's no expression after return, initializers should 
            // return 'this' and regular methods should return null
            Code result = this->isInitializer ? CODE_LOAD_LOCAL_0 : CODE_NULL;
            this->emit.emitOp(result);
        }
        else {
            if (this->isInitializer) {
                this->parser->parseError("A constructor cannot return a value.");
            }
            this->expression();
        }

        this->emit.emitOp(CODE_RETURN);
    }
    else if (this->parser->match(TOKEN_WHILE)) {
        WhileStatement whilestat(this);
        whilestat.compile();
    }
    else if (this->parser->match(TOKEN_LEFT_BRACE)) {
        // Block statement.
        this->pushScope();
        if (this->finishBlock()) {
            // Block was an expression, so discard it.
            this->emit.emitOp(CODE_POP);
        }
        this->popScope();
    }
    else {
        // Expression statement.
        this->expression();
        this->emit.emitOp(CODE_POP);
    }
}

CRD_CODE void Compiler::parsePrecedence(Precedence precedence) {
    this->parser->nextToken();
    GrammarRule* rule = this->getRule(this->parser->previous->type);
    if (rule->prefix == nullptr) {
        this->parser->parseError("Expected expression.");
        return;
    }
    // Track if the precendence of the surrounding expression is low enough to
    // allow an assignment inside this one. We can't compile an assignment like
    // a normal expression because it requires us to handle the LHS specially --
    // it needs to be an lvalue, not an rvalue. So, for each of the kinds of
    // expressions that are valid lvalues -- names, subscripts, fields, etc. --
    // we pass in whether or not it appears in a context loose enough to allow
    // "=". If so, it will parse the "=" itself and handle it appropriately.
    bool canAssign = precedence <= PREC_CONDITIONAL;
    rule->init(this);
    rule->prefix(rule, canAssign);
    while (precedence <= this->getRule(this->parser->current->type)->precedence) {
        this->parser->nextToken();
        rule = this->getRule(this->parser->previous->type);
        rule->init(this);
        rule->infix(rule, canAssign);
    }
}

CRD_CODE GrammarRule* Compiler::getRule(TokenType type) {
    return &GrammarRule::rules[type];
}

CRD_CODE bool Compiler::finishBlock() {
    // Empty blocks do nothing.
    if (this->parser->match(TOKEN_RIGHT_BRACE)) return false;
    // If there's no line after the "{", it's a single-expression body.
    if (!this->parser->matchLine()) {
        this->expression();
        this->parser->consume(TOKEN_RIGHT_BRACE, "Expect '}' at end of block.");
        return true;
    }
    // Empty blocks (with just a newline inside) do nothing.
    if (this->parser->match(TOKEN_RIGHT_BRACE)) return false;
    // Compile the definition list.
    do {
        this->definition();
        this->parser->consumeLine("Expect newline after statement.");
    } while (this->parser->peek() != TOKEN_RIGHT_BRACE && this->parser->peek() != TOKEN_EOF);

    this->parser->consume(TOKEN_RIGHT_BRACE, "Expect '}' at end of block.");
    return false;
}

CRD_CODE void Compiler::finishBody() {
    bool isExpressionBody = this->finishBlock();
    if (this->isInitializer) {
        // If the initializer body evaluates to a value, discard it.
        if (isExpressionBody) this->emit.emitOp(CODE_POP);
        // The receiver is always stored in the first local slot.
        this->emit.emitOp(CODE_LOAD_LOCAL_0);
    } else if (!isExpressionBody) {
        // Implicitly return null in statement bodies.
        this->emit.emitOp(CODE_NULL);
    }
    this->emit.emitOp(CODE_RETURN);
}

CRD_CODE int Compiler::addLocal(const char* name, int length) {
    Local* local = &this->locals[this->numLocals];
    local->name = name;
    local->length = length;
    local->depth = this->scopeDepth;
    local->isUpvalue = false;
    return this->numLocals++;
}

CRD_CODE int Compiler::declareVariable(Token* token) {
    if (token == nullptr) token = this->parser->previous;
    if (token->length > Compiler::MAX_VARIABLE_NAME) this->parser->parseError("Variable name cannot be longer than %d characters.",
              Compiler::MAX_VARIABLE_NAME);
    // Top-level module scope.
    if (this->scopeDepth == -1) {
        int line = -1;
        int symbol = this->module->defineVariable(this->obj, token->start, token->length, NULL_VAL, &line);
        if (symbol == -1) this->parser->parseError("Module variable is already defined.");
        else if (symbol == -2) this->parser->parseError("Too many module variables defined.");
        else if (symbol == -3) this->parser->parseError("Variable '%.*s' referenced before this definition (first use at line %d).",
                  token->length, token->start, line);
        return symbol;
    }
    // See if there is already a variable with this name declared in the current
    // scope. (Outer scopes are OK: those get shadowed.)
    for (int i = this->numLocals - 1; i >= 0; i--) {
        Local* local = &this->locals[i];
        // Once we escape this scope and hit an outer one, we can stop.
        if (local->depth < this->scopeDepth) break;
        if (local->length == token->length &&
            memcmp(local->name, token->start, token->length) == 0) {
            this->parser->parseError("Variable is already declared in this scope.");
            return i;
        }
    }
    if (this->numLocals == Compiler::MAX_LOCALS) {
        this->parser->parseError("Cannot declare more than %d variables in one scope.",
              Compiler::MAX_LOCALS);
        return -1;
    }
    return this->addLocal(token->start, token->length);
}

CRD_CODE int Compiler::declareNamedVariable() {
    this->parser->consume(TOKEN_NAME, "Expect variable name.");
    return declareVariable(nullptr);
}

CRD_CODE void Compiler::defineVariable(int symbol) {
    // Store the variable. If it's a local, the result of the initializer is
    // in the correct slot on the stack already so we're done.
    if (this->scopeDepth >= 0) return;
    // It's a module-level variable, so store the value in the module slot and
    // then discard the temporary for the initializer.
    this->emit.emitShortArg(CODE_STORE_MODULE_VAR, symbol);
    this->emit.emitOp(CODE_POP);
}

CRD_CODE void Compiler::pushScope() {
    this->scopeDepth++;
}

CRD_CODE void Compiler::loadCoreVariable(const char* name) {
    int symbol = this->module->variableNames.find(name, strlen(name));
    ASSERT(symbol != -1, "Should have already defined core name.");
    this->emit.emitShortArg(CODE_LOAD_MODULE_VAR, symbol);
}

CRD_CODE Compiler* Compiler::getEnclosingClassCompiler() {
    Compiler* comp = this;
    while (comp != nullptr) {
        if (comp->enclosingClass != nullptr) return comp;
        comp = comp->parent;
    }
    return nullptr;
}

CRD_CODE void Compiler::loadThis() {
    Variable var(this, "this", 4);
    var.loadVariable();
}

CRD_CODE int Compiler::resolveLocal(const char* name, int length) {
    // Look it up in the local scopes. Look in reverse order so that the most
    // nested variable is found first and shadows outer ones.
    for (int i = this->numLocals - 1; i >= 0; i--) {
        if (this->locals[i].length == length &&
            memcmp(name, this->locals[i].name, length) == 0) {
            return i;
        }
    }
    return -1;
}

CRD_CODE int Compiler::findUpvalue(const char* name, int length) {
    // If we are at the top level, we didn't find it.
    if (this->parent == nullptr) return -1;
    // If we hit the method boundary (and the name isn't a static field), then
    // stop looking for it. We'll instead treat it as a self send.
    if (name[0] != '_' && this->parent->enclosingClass != nullptr) return -1;
    // See if it's a local variable in the immediately enclosing function.
    int local = this->parent->resolveLocal(name, length);
    if (local != -1) {
        // Mark the local as an upvalue so we know to close it when it goes out of
        // scope.
        this->parent->locals[local].isUpvalue = true;
        return this->addUpvalue(true, local);
    }
    // See if it's an upvalue in the immediately enclosing function. In other
    // words, if it's a local variable in a non-immediately enclosing function.
    // This "flattens" closures automatically: it adds upvalues to all of the
    // intermediate functions to get from the function where a local is declared
    // all the way into the possibly deeply nested function that is closing over
    // it.
    int upvalue = this->parent->findUpvalue(name, length);
    if (upvalue != -1) return this->addUpvalue(false, upvalue);
    // If we got here, we walked all the way up the parent chain and couldn't
    // find it.
    return -1;
}

CRD_CODE void Compiler::popScope() {
    int popped = this->discardLocals(this->scopeDepth);
    this->numLocals -= popped;
    this->emit.popSlots(popped);
    this->scopeDepth--;
}

CRD_CODE int Compiler::addUpvalue(bool isLocal, int index) {
    // Look for an existing one.
    for (int i = 0; i < this->emit.fn->numUpvalues; i++) {
        CompilerUpvalue* upvalue = &this->upvalues[i];
        if (upvalue->index == index && upvalue->isLocal == isLocal) return i;
    }
    // If we got here, it's a new upvalue.
    this->upvalues[this->emit.fn->numUpvalues].isLocal = isLocal;
    this->upvalues[this->emit.fn->numUpvalues].index = index;
    return this->emit.fn->numUpvalues++;
}

CRD_CODE int Compiler::discardLocals(int depth) {
    ASSERT(this->scopeDepth > -1, "Cannot exit top-level scope.");
    int local = this->numLocals - 1;
    while (local >= 0 && this->locals[local].depth >= depth) {
        // If the local was closed over, make sure the upvalue gets closed when it
        // goes out of scope on the stack. We use emitByte() and not emitOp() here
        // because we don't want to track that stack effect of these pops since the
        // variables are still in scope after the break.
        if (this->locals[local].isUpvalue) this->emit.emitByte(CODE_CLOSE_UPVALUE);
        else this->emit.emitByte(CODE_POP);
        local--;
    }
    return this->numLocals - local - 1;
}

CRD_CODE void Compiler::disallowAttributes() {
    if (this->numAttributes > 0) {
        this->parser->parseError("Attributes can only specified before a class or a method");
        this->attributes->clear(this->obj);
        this->numAttributes = 0;
    }
}

CRD_CODE void Compiler::addToAttributeGroup(Value group, Value key, Value value) {
    CardinalInterpreter* vm = this->obj;
    if (IS_OBJ(group)) vm->pushRoot(AS_OBJ(group));
    if (IS_OBJ(key)) vm->pushRoot(AS_OBJ(key));
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    Value groupMapValue = this->attributes->get(group);
    if (IS_UNDEFINED(groupMapValue)) {
        groupMapValue = OBJ_VAL(ObjMap::create(vm));
        this->attributes->set(vm, group, groupMapValue);
    }
    // we store them as a map per so we can maintain duplicate keys
    // group = { key:[value, ...], }
    ObjMap* groupMap = AS_MAP(groupMapValue);
    // var keyItems = group[key]
    // if(!keyItems) keyItems = group[key] = []
    Value keyItemsValue = groupMap->get(key);
    if (IS_UNDEFINED(keyItemsValue)) {
        keyItemsValue = OBJ_VAL(ObjList::create(vm, 0));
        groupMap->set(vm, key, keyItemsValue);
    }
    // keyItems.add(value)
    ObjList* keyItems = AS_LIST(keyItemsValue);
    keyItems->elements.write(vm, value);
    if (IS_OBJ(group)) vm->popRoot();
    if (IS_OBJ(key)) vm->popRoot();
    if (IS_OBJ(value)) vm->popRoot();
}

CRD_CODE void Compiler::copyMethodAttributes(bool isForeign, bool isStatic, const char* fullSignature, i32 length, ClassInfo* encl) {
    this->numAttributes = 0;
    if(this->attributes->count == 0) return;
    ObjMap* methodAttr = ObjMap::create(this->obj);
    this->obj->pushRoot((Obj*)methodAttr);
    this->copyAttributes(methodAttr);
    // Include 'foreign static ' in front as needed
    i32 fullLength = length;
    if (isForeign) fullLength += 8;
    if (isStatic) fullLength += 7;
    char fullSignatureWithPrefix[Signature::MAX_METHOD_SIGNATURE + 8 + 7];
    const char* foreignPrefix = isForeign ? "foreign " : "";
    const char* staticPrefix = isStatic ? "static " : "";
    sprintf(fullSignatureWithPrefix, "%s%s%.*s", foreignPrefix, staticPrefix,
            length, fullSignature);
    fullSignatureWithPrefix[fullLength] = '\0';
    if (encl->methodAttributes == nullptr) {
        encl->methodAttributes = ObjMap::create(this->obj);
    }
    // Store the method attributes in the class map
    Value key = ObjString::create(this->obj, fullSignatureWithPrefix, fullLength);
    encl->methodAttributes->set(this->obj, key, OBJ_VAL(methodAttr));
    this->obj->popRoot();
}

CRD_CODE void Compiler::copyAttributes(ObjMap* into) {
    this->numAttributes = 0;
    if(this->attributes->count == 0) return;
    if (into == nullptr) return;
    // Note we copy the actual values as is since we'll take ownership
    // and clear the original map
    for (u32 attrIdx = 0; attrIdx < this->attributes->capacity; attrIdx++) {
        const MapEntry* attrEntry = &this->attributes->entries[attrIdx];
        if (IS_UNDEFINED(attrEntry->key)) continue;
        into->set(this->obj, attrEntry->key, attrEntry->value);
    }
    this->attributes->clear(this->obj);
}

CRD_CODE void Compiler::bindMethodCode(ObjClass* classObj, ObjFn* fn) {
    int ip = 0;
    int constant = 0;
    for (;;) {
        Code instruction = (Code)fn->code.data[ip];
        switch (instruction) {
            case CODE_LOAD_FIELD:
            case CODE_STORE_FIELD:
            case CODE_LOAD_FIELD_THIS:
            case CODE_STORE_FIELD_THIS:
                // Shift this class's fields down past the inherited ones. We don't
                // check for overflow here because we'll see if the number of fields
                // overflows when the subclass is created.
                fn->code.data[ip + 1] += classObj->superclass->numFields;
                break;
            case CODE_SUPER_0:
            case CODE_SUPER_1:
            case CODE_SUPER_2:
            case CODE_SUPER_3:
            case CODE_SUPER_4:
            case CODE_SUPER_5:
            case CODE_SUPER_6:
            case CODE_SUPER_7:
            case CODE_SUPER_8:
            case CODE_SUPER_9:
            case CODE_SUPER_10:
            case CODE_SUPER_11:
            case CODE_SUPER_12:
            case CODE_SUPER_13:
            case CODE_SUPER_14:
            case CODE_SUPER_15:
            case CODE_SUPER_16:
                // Fill in the constant slot with a reference to the superclass.
                constant = (fn->code.data[ip + 3] << 8) | fn->code.data[ip + 4];
                fn->constants.data[constant] = OBJ_VAL(classObj->superclass);
                break;
            case CODE_CLOSURE:
                // Bind the nested closure too.
                constant = (fn->code.data[ip + 1] << 8) | fn->code.data[ip + 2];
                Compiler::bindMethodCode(classObj, AS_FN(fn->constants.data[constant]));
                break;
            case CODE_END:
                return;
            default:
                // Other instructions are unaffected, so just skip over them.
                break;
        }
        ip += 1 + getByteCountForArguments(fn->code, fn->constants, ip);
    }
}
} // namespace Cardinal// END FILE "compiler.cpp"
// BEGIN FILE "codegen.cpp"


namespace Cardinal {
// The stack effect of each opcode. The index in the array is the opcode, and
// the value is the stack effect of that instruction.
static const int stackEffects[] = {
    #define OPCODE(_, effect, __) effect,
// BEGIN FILE "opcodes.h"
// This defines the bytecode instructions used by the VM. It does so by invoking
// an OPCODE() macro which is expected to be defined at the point that this is
// included. (See: http://en.wikipedia.org/wiki/X_Macro for more.)
//
// The first argument is the name of the opcode. The second is its "stack
// effect" -- the amount that the op code changes the size of the stack. A
// stack effect of 1 means it pushes a value and the stack grows one larger.
// -2 means it pops two values, etc.
//
// Note that the order of instructions here affects the order of the dispatch
// table in the VM's interpreter loop. That in turn affects caching which
// affects overall performance. Take care to run benchmarks if you change the
// order here.

// Load the constant at index [arg].
OPCODE(CONSTANT, 1, 2)

// Push null onto the stack.
OPCODE(NULL, 1, 0)

// Push false onto the stack.
OPCODE(FALSE, 1, 0)

// Push true onto the stack.
OPCODE(TRUE, 1, 0)

// Pushes the value in the given local slot.
OPCODE(LOAD_LOCAL_0, 1, 0)
OPCODE(LOAD_LOCAL_1, 1, 0)
OPCODE(LOAD_LOCAL_2, 1, 0)
OPCODE(LOAD_LOCAL_3, 1, 0)
OPCODE(LOAD_LOCAL_4, 1, 0)
OPCODE(LOAD_LOCAL_5, 1, 0)
OPCODE(LOAD_LOCAL_6, 1, 0)
OPCODE(LOAD_LOCAL_7, 1, 0)
OPCODE(LOAD_LOCAL_8, 1, 0)

// Note: The compiler assumes the following _STORE instructions always
// immediately follow their corresponding _LOAD ones.

// Pushes the value in local slot [arg].
OPCODE(LOAD_LOCAL, 1, 1)

// Stores the top of stack in local slot [arg]. Does not pop it.
OPCODE(STORE_LOCAL, 0, 1)

// Pushes the value in upvalue [arg].
OPCODE(LOAD_UPVALUE, 1, 1)

// Stores the top of stack in upvalue [arg]. Does not pop it.
OPCODE(STORE_UPVALUE, 0, 1)

// Pushes the value of the top-level variable in slot [arg].
OPCODE(LOAD_MODULE_VAR, 1, 2)

// Stores the top of stack in top-level variable slot [arg]. Does not pop it.
OPCODE(STORE_MODULE_VAR, 0, 2)

// Pushes the value of the field in slot [arg] of the receiver of the current
// function. This is used for regular field accesses on "this" directly in
// methods. This instruction is faster than the more general CODE_LOAD_FIELD
// instruction.
OPCODE(LOAD_FIELD_THIS, 1, 1)

// Stores the top of the stack in field slot [arg] in the receiver of the
// current value. Does not pop the value. This instruction is faster than the
// more general CODE_LOAD_FIELD instruction.
OPCODE(STORE_FIELD_THIS, 0, 1)

// Pops an instance and pushes the value of the field in slot [arg] of it.
OPCODE(LOAD_FIELD, 0, 1)

// Pops an instance and stores the subsequent top of stack in field slot
// [arg] in it. Does not pop the value.
OPCODE(STORE_FIELD, -1, 1)

// Pop and discard the top of stack.
OPCODE(POP, -1, 0)

// Invoke the method with symbol [arg]. The number indicates the number of
// arguments (not including the receiver).
OPCODE(CALL_0, 0, 2)
OPCODE(CALL_1, -1, 2)
OPCODE(CALL_2, -2, 2)
OPCODE(CALL_3, -3, 2)
OPCODE(CALL_4, -4, 2)
OPCODE(CALL_5, -5, 2)
OPCODE(CALL_6, -6, 2)
OPCODE(CALL_7, -7, 2)
OPCODE(CALL_8, -8, 2)
OPCODE(CALL_9, -9, 2)
OPCODE(CALL_10, -10, 2)
OPCODE(CALL_11, -11, 2)
OPCODE(CALL_12, -12, 2)
OPCODE(CALL_13, -13, 2)
OPCODE(CALL_14, -14, 2)
OPCODE(CALL_15, -15, 2)
OPCODE(CALL_16, -16, 2)

// Invoke a superclass method with symbol [arg]. The number indicates the
// number of arguments (not including the receiver).
OPCODE(SUPER_0, 0, 4)
OPCODE(SUPER_1, -1, 4)
OPCODE(SUPER_2, -2, 4)
OPCODE(SUPER_3, -3, 4)
OPCODE(SUPER_4, -4, 4)
OPCODE(SUPER_5, -5, 4)
OPCODE(SUPER_6, -6, 4)
OPCODE(SUPER_7, -7, 4)
OPCODE(SUPER_8, -8, 4)
OPCODE(SUPER_9, -9, 4)
OPCODE(SUPER_10, -10, 4)
OPCODE(SUPER_11, -11, 4)
OPCODE(SUPER_12, -12, 4)
OPCODE(SUPER_13, -13, 4)
OPCODE(SUPER_14, -14, 4)
OPCODE(SUPER_15, -15, 4)
OPCODE(SUPER_16, -16, 4)

// Jump the instruction pointer [arg] forward.
OPCODE(JUMP, 0, 2)

// Jump the instruction pointer [arg] backward.
OPCODE(LOOP, 0, 2)

// Pop and if not truthy then jump the instruction pointer [arg] forward.
OPCODE(JUMP_IF, -1, 2)

// If the top of the stack is false, jump [arg] forward. Otherwise, pop and
// continue.
OPCODE(AND, -1, 2)

// If the top of the stack is non-false, jump [arg] forward. Otherwise, pop
// and continue.
OPCODE(OR, -1, 2)

// Close the upvalue for the local on the top of the stack, then pop it.
OPCODE(CLOSE_UPVALUE, -1, 0)

// Exit from the current function and return the value on the top of the
// stack.
OPCODE(RETURN, 0, 0)

// Creates a closure for the function stored at [arg] in the constant table.
// Following the function argument is a number of arguments, two for each
// upvalue. The first is true if the variable being captured is a local (as
// opposed to an upvalue), and the second is the index of the local or
// upvalue being captured.
//
// Pushes the created closure.
OPCODE(CLOSURE, 1, -1)

// Creates a new instance of a class.
// Assumes the class object is in slot zero, and replaces it with the new
// uninitialized instance of that class. This opcode is only emitted by the
// compiler-generated constructor metaclass methods.
OPCODE(CONSTRUCT, 0, 0)

// Creates a new instance of a foreign class.
// Assumes the class object is in slot zero, and replaces it with the new
// uninitialized instance of that class. This opcode is only emitted by the
// compiler-generated constructor metaclass methods.
OPCODE(FOREIGN_CONSTRUCT, 0, 0)

// Creates a class. Top of stack is the superclass. Below that is a string for
// the name of the class. Byte [arg] is the number of fields in the class.
OPCODE(CLASS, -1, 1)

// Ends a class. 
// Atm the stack contains the class and the ClassAttributes (or null).
OPCODE(END_CLASS, -2, 0)

// Creates a foreign class. Top of stack is the superclass. Below that is a
// string for the name of the class.
OPCODE(FOREIGN_CLASS, -1, 0)

// Define a method for symbol [arg]. The class receiving the method is popped
// off the stack, then the function defining the body is popped.
//
// If a foreign method is being defined, the "function" will be a string
// identifying the foreign method. Otherwise, it will be a function or
// closure.
OPCODE(METHOD_INSTANCE, -2, 2)

// Define a method for symbol [arg]. The class whose metaclass will receive
// the method is popped off the stack, then the function defining the body is
// popped.
// If a foreign method is being defined, the "function" will be a string
// identifying the foreign method. Otherwise, it will be a function or
// closure.
OPCODE(METHOD_STATIC, -2, 2)

// This is executed at the end of the module's body. Pushes NULL onto the stack
// as the "return value" of the import statement and stores the module as the
// most recently imported one.
OPCODE(END_MODULE, 1, 0)

// Import a module whose name is the string stored at [arg] in the constant
// table.
// Pushes null onto the stack so that the fiber for the imported module can
// replace that with a dummy value when it returns. (Fibers always return a
// value when resuming a caller.)
OPCODE(IMPORT_MODULE, 1, 2)

// Import a variable from the most recently imported module. The name of the
// variable to import is at [arg] in the constant table. Pushes the loaded
// variable's value.
OPCODE(IMPORT_VARIABLE, 1, 2)

// This pseudo-instruction indicates the end of the bytecode. It should
// always be preceded by a `CODE_RETURN`, so is never actually executed.
OPCODE(END, 0, 0)
// END FILE "opcodes.h"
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
}  // namespace Cardinal// END FILE "codegen.cpp"
// BEGIN FILE "variables.cpp"


namespace Cardinal {
CRD_CODE Signature::Signature(Compiler* comp, SignatureType type) {
    // Get the token for the method name.
    Token* token = comp->parser->previous;
    this->name = token->start;
    this->length = token->length;
    this->type = type;
    this->arity = 0;
    this->comp = comp;
    if (this->length > Signature::MAX_METHOD_NAME) {
        comp->parser->parseError("Method names cannot be longer than %d characters.",
              Signature::MAX_METHOD_NAME);
        this->length = Signature::MAX_METHOD_NAME;
    }
}

// Appends characters to [name] (and updates [length]) for [numParams] "_"
// surrounded by [leftBracket] and [rightBracket].
CRD_CODE void Signature::signatureParameterList(char name[Signature::MAX_METHOD_SIGNATURE], int* length,
                                   int numParams, char leftBracket, char rightBracket) {
    name[(*length)++] = leftBracket;
    // This function may be called with too many parameters. When that happens,
    // a compile error has already been reported, but we need to make sure we
    // don't overflow the string too, hence the MAX_PARAMETERS check.
    for (int i = 0; i < numParams && i < MAX_PARAMETERS; i++) {
        if (i > 0) name[(*length)++] = ',';
        name[(*length)++] = '_';
    }
    name[(*length)++] = rightBracket;
}

// Fills [name] with the stringified version of [signature] and updates
// [length] to the resulting length.
CRD_CODE void Signature::signatureToString(char name[Signature::MAX_METHOD_SIGNATURE], int* length) {
    *length = 0;
    // Build the full name from the signature.
    memcpy(name + *length, this->name, this->length);
    *length += this->length;
    switch (this->type) {
    case SIG_METHOD:
        this->signatureParameterList(name, length, this->arity, '(', ')');
        break;
    case SIG_GETTER:
        // The signature is just the name.
        break;
    case SIG_SETTER:
        name[(*length)++] = '=';
        this->signatureParameterList(name, length, 1, '(', ')');
        break;
    case SIG_SUBSCRIPT:
        this->signatureParameterList(name, length, this->arity, '[', ']');
        break;
    case SIG_SUBSCRIPT_SETTER:
        this->signatureParameterList(name, length, this->arity - 1, '[', ']');
        name[(*length)++] = '=';
        this->signatureParameterList(name, length, 1, '(', ')');
        break;
    case SIG_INITIALIZER:
        memcpy(name, "init ", 5);
        memcpy(name + 5, this->name, this->length);
        *length = 5 + this->length;
        this->signatureParameterList(name, length, this->arity, '(', ')');
        break;
    }
}

// Gets the symbol for a method with [signature].
CRD_CODE int Signature::signatureSymbol() {
    // Build the full name from the signature.
    char name[Signature::MAX_METHOD_SIGNATURE];
    int length;
    this->signatureToString(name, &length);
    return this->comp->obj->methodNames.ensure(this->comp->obj, name, length);
}

CRD_CODE void Signature::call(Code instruction) {
    int symbol = this->signatureSymbol();
    this->comp->emit.emitShortArg((Code)(instruction + this->arity), symbol);
    // Super calls need to be statically bound to the class's superclass. This
    // ensures we call the right method even when a method containing a super
    // call is inherited by another subclass.
    // We bind it at class definition time by storing a reference to the
    // superclass in a constant. So, here, we create a slot in the constant
    // table and store NULL in it. When the method is bound, we'll look up the
    // superclass then and store it in the constant slot.
    if (instruction == CODE_SUPER_0) this->comp->emit.emitShort(this->comp->emit.addConstant(NULL_VAL));
}

// Compiles an (optional) argument list for a method call with [methodSignature]
// and then calls it.
CRD_CODE void Signature::methodCall(Code instruction) {
    // Make a new signature that contains the updated arity and type based on
    // the arguments we find.
    Signature called = { this->name, this->length, SIG_GETTER, 0, this->comp };
    // Parse the argument list, if any.
    if (this->comp->parser->match(TOKEN_LEFT_PAREN)) {
        called.type = SIG_METHOD;
        // Allow new line before an empty argument list
        this->comp->parser->ignoreNewlines();
        // Allow empty an argument list.
        if (this->comp->parser->peek() != TOKEN_RIGHT_PAREN) called.finishArgOrParamList(true);
        this->comp->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after arguments.");
    }
    // Parse the block argument, if any.
    if (this->comp->parser->match(TOKEN_LEFT_BRACE)) {
        // Include the block argument in the arity.
        called.type = SIG_METHOD;
        called.arity++;
        Compiler fnCompiler(this->comp->obj, false, this->comp, this->comp->parser);
        fnCompiler.init();
        // Make a dummy signature to track the arity.
        Signature fnSignature = { "", 0, SIG_METHOD, 0, &fnCompiler };
        // Parse the parameter list, if any.
        if (this->comp->parser->match(TOKEN_PIPE)) {
            fnSignature.finishArgOrParamList(false);
            this->comp->parser->consume(TOKEN_PIPE, "Expect '|' after function parameters.");
        }
        fnCompiler.emit.fn->arity = fnSignature.arity;
        fnCompiler.finishBody(); 
        // Name the function based on the method its passed to.
        char blockName[Signature::MAX_METHOD_SIGNATURE + 15];
        int blockLength;
        this->signatureToString(blockName, &blockLength);
        memmove(blockName + blockLength, " block argument", 16);
        fnCompiler.finalizeCompilation(blockName, blockLength + 15);
    }
    // If this is a super() call for an initializer, make sure we got an actual
    // argument list.
    if (this->type == SIG_INITIALIZER) {
        if (called.type != SIG_METHOD) this->comp->parser->parseError("A superclass constructor must have an argument list.");
        called.type = SIG_INITIALIZER;
    }
    called.call(instruction);
}

// Parses a comma-separated list of arguments. Modifies [signature] to include
// the arity of the argument list.
CRD_CODE void Signature::finishArgOrParamList(bool isArgList) {
    do {
        this->comp->parser->ignoreNewlines();
        this->validateNumParameters(++this->arity);
        if (isArgList) this->comp->expression();
        else this->comp->declareNamedVariable();
    } while (this->comp->parser->match(TOKEN_COMMA));
    // Allow a newline before the closing delimiter.
    if (isArgList) this->comp->parser->ignoreNewlines();
}

// The VM can only handle a certain number of parameters, so check that we
// haven't exceeded that and give a usable error.
CRD_CODE void Signature::validateNumParameters(int numArgs) {
    // Only show an error at exactly max + 1 so that we can keep parsing the
    // parameters and minimize cascaded errors.
    if (numArgs == Signature::MAX_PARAMETERS + 1) this->comp->parser->parseError("Methods cannot have more than %d parameters.", Signature::MAX_PARAMETERS);
}

// Compiles an optional setter parameter in a method [signature].
//
// Returns `true` if it was a setter.
CRD_CODE bool Signature::maybeSetter() {
    // See if it's a setter.
    if (!this->comp->parser->match(TOKEN_EQ)) return false;
    // It's a setter.
    if (this->type == SIG_SUBSCRIPT) this->type = SIG_SUBSCRIPT_SETTER;
    else this->type = SIG_SETTER;
    // Parse the value parameter.
    this->comp->parser->consume(TOKEN_LEFT_PAREN, "Expect '(' after '='.");
    this->comp->declareNamedVariable();
    this->comp->parser->consume(TOKEN_RIGHT_PAREN, "Expect ')' after parameter name.");
    this->arity++;
    return true;
}

// Compiles a call whose name is the previously consumed token. This includes
// getters, method calls with arguments, and setter calls.
CRD_CODE void Signature::namedCall(Compiler* comp, bool canAssign, Code instruction) {
    // Get the token for the method name.
    Signature signature(comp, SIG_GETTER);
    if (canAssign && comp->parser->match(TOKEN_EQ)) {
        comp->parser->ignoreNewlines();
        // Build the setter signature.
        signature.type = SIG_SETTER;
        signature.arity = 1;
        // Compile the assigned value.
        comp->expression();
        signature.call(instruction);
    }
    else {
        signature.methodCall(instruction);
        comp->parser->allowLineBeforeDot();
    }
}

CRD_CODE Variable::Variable(Compiler* comp, const char* name, int length) {
    this->comp = comp;
    this->scope = SCOPE_LOCAL;
    this->index = comp->resolveLocal(name, length);
    if (this->index != -1) return;
    // Tt's not a local, so guess that it's an upvalue.
    this->scope = SCOPE_UPVALUE;
    this->index = comp->findUpvalue(name, length);
}

CRD_CODE void Variable::loadVariable() {
    switch (this->scope) {
    case SCOPE_LOCAL:
        this->comp->emit.loadLocal(this->index);
        break;
    case SCOPE_UPVALUE:
        this->comp->emit.emitByteArg(CODE_LOAD_UPVALUE, this->index);
        break;
    case SCOPE_MODULE:
        this->comp->emit.emitShortArg(CODE_LOAD_MODULE_VAR, this->index);
        break;
    default:
        break;
    }
}

// Compiles a read or assignment to [variable].
CRD_CODE void Variable::bareName(bool canAssign) {
    // If there's an "=" after a bare name, it's a variable assignment.
    if (canAssign && this->comp->parser->match(TOKEN_EQ)) {
        // Compile the right-hand side.
        this->comp->expression();
        // Emit the store instruction.
        switch (this->scope) {
            case SCOPE_LOCAL:
                this->comp->emit.emitByteArg(CODE_STORE_LOCAL, this->index);
                break;
            case SCOPE_UPVALUE:
                this->comp->emit.emitByteArg(CODE_STORE_UPVALUE, this->index);
                break;
            case SCOPE_MODULE:
                this->comp->emit.emitShortArg(CODE_STORE_MODULE_VAR, this->index);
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
    variable.scope = SCOPE_MODULE;
    variable.index = comp->module->variableNames.find(name, length);
    return variable;
}

// Emit the final ClassAttributes that exists at runtime
CRD_CODE void ClassInfo::emitClassAttributes(Compiler* compiler, CodeGenerator* emit) {
    compiler->loadCoreVariable("ClassAttributes");
    (this->classAttributes != nullptr) ? this->emitAttributes(compiler, emit, this->classAttributes) : emit->emitOp(CODE_NULL);
    (this->methodAttributes != nullptr) ? this->emitAttributeMethods(compiler, emit, this->methodAttributes) : emit->emitOp(CODE_NULL);
    emit->callMethod(2, "new(_,_)", 8);
}

// Methods are stored as method <-> attributes, so we have to have
// an indirection to resolve for methods
CRD_CODE void ClassInfo::emitAttributeMethods(Compiler* compiler, CodeGenerator* emit, ObjMap* attributes) {
    // Instantiate a new map for the attributes
    compiler->loadCoreVariable("Map");
    emit->callMethod(0, "new()", 5);
    for (u32 methodIdx = 0; methodIdx < attributes->capacity; methodIdx++) {
        const MapEntry* methodEntry = &attributes->entries[methodIdx];
        if (IS_UNDEFINED(methodEntry->key)) continue;
        emit->emitConstant(methodEntry->key);
        ObjMap* attributeMap = AS_MAP(methodEntry->value);
        this->emitAttributes(compiler, emit, attributeMap);
        emit->callMethod(2, "addCore_(_,_)", 13);
    }
}

// Emit the attributes in the give map onto the stack
CRD_CODE void ClassInfo::emitAttributes(Compiler* compiler, CodeGenerator* emit, ObjMap* attributes) {
    // Instantiate a new map for the attributes
    compiler->loadCoreVariable("Map");
    emit->callMethod(0, "new()", 5);
    // The attributes are stored as group = { key:[value, value, ...] }
    // so our first level is the group map
    for (u32 groupIdx = 0; groupIdx < attributes->capacity; groupIdx++) {
        const MapEntry* groupEntry = &attributes->entries[groupIdx];
        if (IS_UNDEFINED(groupEntry->key)) continue;
        // group key
        emit->emitConstant(groupEntry->key);
        // group value is gonna be a map
        compiler->loadCoreVariable("Map");
        emit->callMethod(0, "new()", 5);
        ObjMap* groupItems = AS_MAP(groupEntry->value);
        for (u32 itemIdx = 0; itemIdx < groupItems->capacity; itemIdx++) {
            const MapEntry* itemEntry = &groupItems->entries[itemIdx];
            if (IS_UNDEFINED(itemEntry->key)) continue;
            emit->emitConstant(itemEntry->key);
            // Attribute key value, key = []
            compiler->loadCoreVariable("List");
            emit->callMethod(0, "new()", 5);
            // Add the items to the key list
            ObjList* items = AS_LIST(itemEntry->value);
            for (int itemIdx = 0; itemIdx < items->elements.count; ++itemIdx) {
                emit->emitConstant(items->elements.data[itemIdx]);
                emit->callMethod(1, "addCore_(_)", 11);
            }
            // Add the list to the map
            emit->callMethod(2, "addCore_(_,_)", 13);
        }
        // Add the key/value to the map
        emit->callMethod(2, "addCore_(_,_)", 13);
    }
}
} // namespace Cardinal// END FILE "variables.cpp"
// BEGIN FILE "parser.cpp"


#include <cerrno>
#include <cstdlib>

namespace Cardinal {
// Returns true if [c] is a valid (non-initial) identifier character.
static bool isName(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

// Returns true if [c] is a digit.
static bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

/************************************************************************
 * LEXING
 ************************************************************************
*/

// The table of reserved words and their associated token types.
CRD_CODE const Keyword Lexer::keywords[] = {
    {"break", 5, TOKEN_BREAK},
    {"continue", 8, TOKEN_CONTINUE},
    {"class", 5, TOKEN_CLASS},
    {"construct", 9, TOKEN_CONSTRUCT},
    {"else", 4, TOKEN_ELSE},
    {"false", 5, TOKEN_FALSE},
    {"for", 3, TOKEN_FOR},
    {"foreign", 7, TOKEN_FOREIGN},
    {"if", 2, TOKEN_IF},
    {"import", 6, TOKEN_IMPORT},
    {"as", 2, TOKEN_AS},
    {"in", 2, TOKEN_IN},
    {"is", 2, TOKEN_IS},
    {"null", 4, TOKEN_NULL},
    {"return", 6, TOKEN_RETURN},
    {"static", 6, TOKEN_STATIC},
    {"super", 5, TOKEN_SUPER},
    {"this", 4, TOKEN_THIS},
    {"true", 4, TOKEN_TRUE},
    {"var", 3, TOKEN_VAR},
    {"while", 5, TOKEN_WHILE},
    {NULL, 0, TOKEN_EOF}  // Sentinel to mark the end of the array.
};

CRD_CODE Lexer::Lexer(CardinalInterpreter* manager, ObjModule* module, const char* source, bool printErrors): module(module), source(source), tokenStart(source), currentChar(source), vm(manager), printErrors(printErrors) {
    for(int i=0; i<Lexer::MAX_INTERPOLATION_NESTING; i++) 
        this->parens[i] = 0;
};

CRD_CODE char Lexer::nextChar(bool peek, int next) {
    if (*this->currentChar == '\0') return '\0';
    char c = *(this->currentChar + next);
    if (!peek) {
        this->currentChar++;
        if (c == '\n') this->currentLine++;
    }
    return c;
}

CRD_CODE bool Lexer::matchChar(char c) {
    return (this->nextChar(true) == c) ? bool(this->nextChar()) : false;
}

CRD_CODE void Lexer::makeToken(TokenType type) {
    this->next.type = type;
    this->next.start = this->tokenStart;
    this->next.length = (int)(this->currentChar - this->tokenStart);
    this->next.line = this->currentLine;
    // Make line tokens appear on the line containing the "\n".
    if (this->next.type == TOKEN_LINE) this->next.line--;
}

CRD_CODE void Lexer::twoCharToken(char c, TokenType two, TokenType one) {
    this->makeToken(this->matchChar(c) ? two : one);
}

CRD_CODE void Lexer::skipBlockComment() {
    int nesting = 1;
    while (nesting > 0) {
        if (this->nextChar(true) == '\0') {
            this->lexError("Unterminated block comment.");
            return;
        }
        if (this->nextChar(true)== '/' && this->nextChar(true, 1) == '*') {
            this->nextChar();
            this->nextChar();
            nesting++;
            continue;
        }
        if (this->nextChar(true) == '*' && this->nextChar(true, 1) == '/') {
            this->nextChar();
            this->nextChar();
            nesting--;
            continue;
        }
        // Regular comment character.
        this->nextChar();
    }
}

CRD_CODE int Lexer::readHexDigit() {
    char c = this->nextChar();
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    // Don't consume it if it isn't expected. Keeps us from reading past the end
    // of an unterminated string.
    this->currentChar--;
    return -1;
}

CRD_CODE void Lexer::makeNumber(bool isHex) {
    errno = 0;
    if (isHex) {
        this->next.value = NUM_VAL((double)strtoll(this->tokenStart, NULL, 16));
    } else {
        this->next.value = NUM_VAL(strtod(this->tokenStart, NULL));
    }
    if (errno == ERANGE) {
        this->lexError("Number literal was too large (%d).", sizeof(long int));
        this->next.value = NUM_VAL(0);
    }
    // We don't check that the entire token is consumed after calling strtoll()
    // or strtod() because we've already scanned it ourselves and know it's valid.
    this->makeToken(TOKEN_NUMBER);
}

CRD_CODE void Lexer::readHexNumber() {
    // Skip past the `x` used to denote a hexadecimal literal.
    this->nextChar();
    // Iterate over all the valid hexadecimal digits found.
    while (this->readHexDigit() != -1) continue;
    this->makeNumber(true);
}

CRD_CODE void Lexer::readNumber() {
    while (isDigit(this->nextChar(true))) this->nextChar();
    // See if it has a floating point. Make sure there is a digit after the "."
    // so we don't get confused by method calls on number literals.
    if (this->nextChar(true) == '.' && isDigit(this->nextChar(true, 1))) {
        this->nextChar();
        while (isDigit(this->nextChar(true))) this->nextChar();
    }
    // See if the number is in scientific notation.
    if (this->matchChar('e') || this->matchChar('E')) {
        // Allow a single positive/negative exponent symbol.
        if(!this->matchChar('+')) this->matchChar('-');
        if (!isDigit(this->nextChar(true))) this->lexError("Unterminated scientific notation.");
        while (isDigit(this->nextChar(true))) this->nextChar();
    }
    this->makeNumber(false);
}

CRD_CODE void Lexer::readName(TokenType type, char firstChar) {
    Buffer<u8> string;
    string.init();
    string.write(this->vm, firstChar);
    while (isName(this->nextChar(true)) || isDigit(this->nextChar(true))) {
        string.write(this->vm, this->nextChar());
    }
    // Update the type if it's a keyword.
    size_t length = this->currentChar - this->tokenStart;
    for (int i = 0; keywords[i].identifier != NULL; i++) {
        if (length == keywords[i].length &&
            memcmp(this->tokenStart, keywords[i].identifier, length) == 0) {
            type = keywords[i].tokenType;
            break;
        }
    }
    this->next.value = ObjString::create(this->vm, (char*)string.data, string.count);
    string.clear(this->vm);
    this->makeToken(type);
}

CRD_CODE int Lexer::readHexEscape(int digits, const char* description) {
    int value = 0;
    for (int i = 0; i < digits; i++) {
        if (this->nextChar(true) == '"' || this->nextChar(true) == '\0') {
            this->lexError("Incomplete %s escape sequence.", description);

            // Don't consume it if it isn't expected. Keeps us from reading past the
            // end of an unterminated string.
            this->currentChar--;
            break;
        }
        int digit = this->readHexDigit();
        if (digit == -1) {
            this->lexError("Invalid %s escape sequence.", description);
            break;
        }
        value = (value * 16) | digit;
    }
    return value;
}

CRD_CODE void Lexer::readUnicodeEscape(Buffer<u8>* string, int length) {
    int value = this->readHexEscape(length, "Unicode");
    // Grow the buffer enough for the encoded result.
    int numBytes = UTF8Coder::encodeNumBytes(value);
    if (numBytes != 0) {
        string->fill(this->vm, 0, numBytes);
        UTF8Coder::encode(value, string->data + string->count - numBytes);
    }
}

CRD_CODE void Lexer::readRawString() {
    Buffer<u8> string;
    string.init();
    TokenType type = TOKEN_STRING;
    // consume the second and third "
    this->nextChar();
    this->nextChar();
    int skipStart = 0;
    int firstNewline = -1;
    int skipEnd = -1;
    int lastNewline = -1;
    for (;;) {
        char c = this->nextChar();
        char c1 = this->nextChar(true);
        char c2 = this->nextChar(true, 1);
        if (c == '\r') continue;
        if (c == '\n') {
            lastNewline = string.count;
            skipEnd = lastNewline;
            firstNewline = firstNewline == -1 ? string.count : firstNewline;
        }
        if (c == '"' && c1 == '"' && c2 == '"') break;
        bool isWhitespace = c == ' ' || c == '\t';
        skipEnd = c == '\n' || isWhitespace ? skipEnd : -1;
        // If we haven't seen a newline or other character yet,
        // and still seeing whitespace, count the characters
        // as skippable till we know otherwise
        bool skippable = skipStart != -1 && isWhitespace && firstNewline == -1;
        skipStart = skippable ? string.count + 1 : skipStart;
        // We've counted leading whitespace till we hit something else,
        // but it's not a newline, so we reset skipStart since we need these characters
        if (firstNewline == -1 && !isWhitespace && c != '\n') skipStart = -1;
        if (c == '\0' || c1 == '\0' || c2 == '\0') {
            this->lexError("Unterminated raw string.");
            // Don't consume it if it isn't expected. Keeps us from reading past the
            // end of an unterminated string.
            this->currentChar--;
            break;
        }
        string.write(this->vm, c);
    }
    // consume the second and third "
    this->nextChar();
    this->nextChar();
    int offset = 0;
    int count = string.count;
    if (firstNewline != -1 && skipStart == firstNewline) offset = firstNewline + 1;
    if (lastNewline != -1 && skipEnd == lastNewline) count = lastNewline;
    count -= (offset > count) ? count : offset;
    this->next.value = ObjString::create(this->vm,
                                           ((char*)string.data) + offset, count);
    string.clear(this->vm);
    this->makeToken(type);
}

// Finishes lexing a string literal.
CRD_CODE void Lexer::readString() {
    Buffer<u8> string;
    TokenType type = TOKEN_STRING;
    string.init();
    for (;;) {
        char c = this->nextChar();
        if (c == '"') break;
        if (c == '\r') continue;
        if (c == '\0') {
            this->lexError("Unterminated string.");
            // Don't consume it if it isn't expected. Keeps us from reading past the
            // end of an unterminated string.
            this->currentChar--;
            break;
        }
        if (c == '%') {
            if (this->numParens < Lexer::MAX_INTERPOLATION_NESTING) {
                if (this->nextChar() != '(') this->lexError("Expect '(' after '%%'.");
                this->parens[this->numParens++] = 1;
                type = TOKEN_INTERPOLATION;
                break;
            }
            this->lexError("Interpolation may only nest %d levels deep.",
                     Lexer::MAX_INTERPOLATION_NESTING);
        }
        if (c == '\\') {
            switch (this->nextChar()) {
                case '"': string.write(this->vm, '"'); break;
                case '\\': string.write(this->vm, '\\'); break;
                case '%': string.write(this->vm, '%'); break;
                case '0': string.write(this->vm, '\0'); break;
                case 'a': string.write(this->vm, '\a'); break;
                case 'b': string.write(this->vm, '\b'); break;
                case 'e': string.write(this->vm, '\33'); break;
                case 'f': string.write(this->vm, '\f'); break;
                case 'n': string.write(this->vm, '\n'); break;
                case 'r': string.write(this->vm, '\r'); break;
                case 't': string.write(this->vm, '\t'); break;
                case 'v': string.write(this->vm, '\v'); break;
                case 'u':
                    this->readUnicodeEscape(&string, 4);
                    break;
                case 'U':
                    this->readUnicodeEscape(&string, 8);
                    break;
                case 'x':
                    string.write(this->vm,
                                 (u8)this->readHexEscape(2, "byte"));
                    break;
                default:
                    this->lexError("Invalid escape character '%c'.", *(this->currentChar - 1));
                    break;
            }
        } else {
            string.write(this->vm, c);
        }
    }
    this->next.value = ObjString::create(this->vm, (char*)string.data, string.count);
    string.clear(this->vm);
    this->makeToken(type);
}

CRD_CODE void Lexer::nextToken() {
    this->previous = this->current;
    this->current = this->next;
    // If we are out of tokens, don't try to tokenize any more. We *do* still
    // copy the TOKEN_EOF to previous so that code that expects it to be consumed
    // will still work.
    if (this->next.type == TOKEN_EOF) return;
    if (this->current.type == TOKEN_EOF) return;
    while (this->nextChar(true) != '\0') {
        this->tokenStart = this->currentChar;
        char c = this->nextChar();
        switch (c) {
            case '(':
                // If we are inside an interpolated expression, count the unmatched "(".
                if (this->numParens > 0) this->parens[this->numParens - 1]++;
                this->makeToken(TOKEN_LEFT_PAREN);
                return;
            case ')':
                // If we are inside an interpolated expression, count the ")".
                if (this->numParens > 0 &&
                    --this->parens[this->numParens - 1] == 0) {
                    // This is the final ")", so the interpolation expression has ended.
                    // This ")" now begins the next section of the template string.
                    this->numParens--;
                    this->readString();
                    return;
                }
                this->makeToken(TOKEN_RIGHT_PAREN);
                return;
            case '[': this->makeToken(TOKEN_LEFT_BRACKET); return;
            case ']': this->makeToken(TOKEN_RIGHT_BRACKET); return;
            case '{': this->makeToken(TOKEN_LEFT_BRACE); return;
            case '}': this->makeToken(TOKEN_RIGHT_BRACE); return;
            case ':': this->makeToken(TOKEN_COLON); return;
            case ',': this->makeToken(TOKEN_COMMA); return;
            case '*': this->makeToken(TOKEN_STAR); return;
            case '%': this->makeToken(TOKEN_PERCENT); return;
            case '#': {
                // Ignore shebang on the first line.
                if (this->currentLine == 1 && this->nextChar(true) == '!' && this->nextChar(true, 1) == '/') {
                    while (this->nextChar(true) != '\n' && this->nextChar(true) != '\0') this->nextChar();
                    break;
                }
                // Otherwise we treat it as a token
                this->makeToken(TOKEN_HASH);
                return;
            }
            case '^': this->makeToken(TOKEN_CARET); return;
            case '+': this->makeToken(TOKEN_PLUS); return;
            case '-': this->makeToken(TOKEN_MINUS); return;
            case '~': this->makeToken(TOKEN_TILDE); return;
            case '?': this->makeToken(TOKEN_QUESTION); return;
            case '|':
                this->twoCharToken('|', TOKEN_PIPEPIPE, TOKEN_PIPE);
                return;
            case '&':
                this->twoCharToken('&', TOKEN_AMPAMP, TOKEN_AMP);
                return;
            case '=':
                this->twoCharToken('=', TOKEN_EQEQ, TOKEN_EQ);
                return;
            case '!':
                this->twoCharToken('=', TOKEN_BANGEQ, TOKEN_BANG);
                return;
            case '.':
                if (this->matchChar('.')) {
                    this->twoCharToken('.', TOKEN_DOTDOTDOT, TOKEN_DOTDOT);
                    return;
                }
                this->makeToken(TOKEN_DOT);
                return;
            case '/':
                if (this->matchChar('/')) {
                    while (this->nextChar(true) != '\n' && this->nextChar(true) != '\0') this->nextChar();
                    break;
                }
                if (this->matchChar('*')) {
                    this->skipBlockComment();
                    break;
                }
                this->makeToken(TOKEN_SLASH);
                return;
            case '<':
                if (this->matchChar('<')) this->makeToken(TOKEN_LTLT);
                else this->twoCharToken('=', TOKEN_LTEQ, TOKEN_LT);
                return;

            case '>':
                if (this->matchChar('>')) this->makeToken(TOKEN_GTGT);
                else this->twoCharToken('=', TOKEN_GTEQ, TOKEN_GT);
                return;
            case '\n': this->makeToken(TOKEN_LINE); return;
            case ' ':
            case '\r':
            case '\t':
                // Skip forward until we run out of whitespace.
                while (this->nextChar(true) == ' ' ||
                       this->nextChar(true) == '\r' ||
                       this->nextChar(true) == '\t') {
                    this->nextChar();
                }
                break;
            case '"': {
                if (this->nextChar(true) == '"' && this->nextChar(true, 1) == '"') {
                    this->readRawString();
                    return;
                }
                this->readString();
                return;
            }
            case '_':
                this->readName(this->nextChar(true) == '_' ? TOKEN_STATIC_FIELD : TOKEN_FIELD, c);
                return;
            case '0':
                if (this->nextChar(true) == 'x') {
                    this->readHexNumber();
                    return;
                }
                this->readNumber();
                return;
            default:
                if (isName(c)) this->readName(TOKEN_NAME, c);
                else if (isDigit(c)) this->readNumber();
                else {
                    if (c >= 32 && c <= 126) {
                        this->lexError("Invalid character '%c'.", c);
                    } else {
                        // Don't show non-ASCII values since we didn't UTF-8 decode the
                        // bytes. Since there are no non-ASCII byte values that are
                        // meaningful code units, the lexer works on raw bytes,
                        // even though the source code and console output are UTF-8.
                        this->lexError("Invalid byte 0x%x.", (u8)c);
                    }
                    this->next.type = TOKEN_ERROR;
                    this->next.length = 0;
                }
                return;
        }
    }
    // If we get here, we're out of source, so just make EOF tokens.
    this->tokenStart = this->currentChar;
    this->makeToken(TOKEN_EOF);
}

/************************************************************************
 * PARSING
 ************************************************************************
*/

CRD_CODE Parser::Parser(CardinalInterpreter* vm, ObjModule* module, const char* source, bool printErrors): lexer(vm, module, source, printErrors) {
    this->current = &lexer.current;
    this->previous = &lexer.previous;
    this->next = &lexer.next;
}

CRD_CODE void Parser::nextToken() {
    this->lexer.nextToken();
}

CRD_CODE TokenType Parser::peek() {
    return this->lexer.current.type;
}

CRD_CODE TokenType Parser::peekNext() {
    return this->lexer.next.type;
}

CRD_CODE bool Parser::match(TokenType expected) {
    if (this->peek() != expected) return false;
    this->nextToken();
    return true;
}

CRD_CODE void Parser::consume(TokenType expected, const char* errorMessage) {
    this->nextToken();
    if (this->lexer.previous.type != expected) {
        this->parseError(errorMessage);
        // If the next token is the one we want, assume the current one is just a
        // spurious error and discard it to minimize the number of cascaded errors.
        if (this->lexer.current.type == expected) this->nextToken();
    }
}

CRD_CODE bool Parser::matchLine() {
    if (!this->match(TOKEN_LINE)) return false;
    while (this->match(TOKEN_LINE));
    return true;
}

CRD_CODE void Parser::ignoreNewlines() {
    this->matchLine();
}

CRD_CODE void Parser::consumeLine(const char* errorMessage) {
    this->consume(TOKEN_LINE, errorMessage);
    this->ignoreNewlines();
}

CRD_CODE void Parser::allowLineBeforeDot() {
    if (this->peek() == TOKEN_LINE && this->peekNext() == TOKEN_DOT) {
        this->nextToken();
    }
}

CRD_CODE Value Parser::consumeLiteral(const char* message) {
    if(this->match(TOKEN_FALSE))  return FALSE_VAL;
    if(this->match(TOKEN_TRUE))   return TRUE_VAL;
    if(this->match(TOKEN_NUMBER)) return this->previous->value;
    if(this->match(TOKEN_STRING)) return this->previous->value;
    if(this->match(TOKEN_NAME))   return this->previous->value;
    this->parseError(message);
    this->nextToken();
    return NULL_VAL;
}

CRD_CODE bool Parser::matchAttribute(Compiler* comp) {
    if(this->match(TOKEN_HASH)) {
        comp->numAttributes++;
        bool runtimeAccess = this->match(TOKEN_BANG);
        if(this->match(TOKEN_NAME)) {
            Value group = this->previous->value;
            TokenType ahead = this->peek();
            if(ahead == TOKEN_EQ || ahead == TOKEN_LINE) {
                Value key = group;
                Value value = NULL_VAL;
                if(this->match(TOKEN_EQ)) value = this->consumeLiteral("Expect a Bool, Num, String or Identifier literal for an attribute value.");
                if(runtimeAccess) comp->addToAttributeGroup(NULL_VAL, key, value);
            } else if(this->match(TOKEN_LEFT_PAREN)) {
                this->ignoreNewlines();
                if(this->match(TOKEN_RIGHT_PAREN)) this->parseError("Expected attributes in group, group cannot be empty.");
                else {
                    while(this->peek() != TOKEN_RIGHT_PAREN) {
                        this->consume(TOKEN_NAME, "Expect name for attribute key.");
                        Value key = this->previous->value;
                        Value value = NULL_VAL;
                        if(this->match(TOKEN_EQ)) {
                            value = this->consumeLiteral("Expect a Bool, Num, String or Identifier literal for an attribute value.");
                        }
                        if(runtimeAccess) comp->addToAttributeGroup(group, key, value);
                        this->ignoreNewlines();
                        if(!this->match(TOKEN_COMMA)) break;
                        this->ignoreNewlines();
                    }
                    this->ignoreNewlines();
                    this->consume(TOKEN_RIGHT_PAREN, "Expected ')' after grouped attributes.");
                }
            }
            else this->parseError("Expect an equal, newline or grouping after an attribute key.");
        }
        else this->parseError("Expect an attribute definition after #.");
        this->consumeLine("Expect newline after attribute.");
        return true;
    }
    return false;
}

CRD_CODE int Parser::getLine() {
    return this->lexer.previous.line;
}

CRD_CODE bool Parser::hasError() {
    return this->lexer.hasError;
}
} // namespace Cardinal// END FILE "parser.cpp"
