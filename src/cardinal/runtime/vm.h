#pragma once

#include "garbage.h"
#include "default.h"

namespace Cardinal {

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

struct Interpreter {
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

    bool initialised = false;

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
    Memory mem;

    // Compiler and debugger data:

    // The compiler that is currently compiling code. This is used so that heap
    // allocated objects used by the compiler can be found if a GC is kicked off
    // in the middle of a compile.
    CodeGenerator* compiler = nullptr;

    // There is a single global symbol table for all method names on all classes.
    // Method calls are dispatched directly by index in this table.
    std::vector<std::string> methodNames;

    u32 ensureMethodName(std::string_view name) {
        auto it = std::find(methodNames.begin(), methodNames.end(), name);
        if (it != methodNames.end()) return it - methodNames.begin();
        methodNames.push_back(std::string(name));
        return methodNames.size() - 1;
    }

    i32 findMethodName(std::string_view name) {
        auto it = std::find(methodNames.begin(), methodNames.end(), name);
        if (it != methodNames.end()) return it - methodNames.begin();
        return -1;
    }

    // The maximum number of temporary objects that can be made visible to the GC
    // at one time.
    static const int MAX_TEMP_ROOTS = 8;
    // The list of temporary roots. This is for temporary or new objects that are
    // not otherwise reachable but should not be collected.
    // They are organized as a stack of pointers stored in this array. This
    // implies that temporary roots need to have stack semantics: only the most
    // recently pushed object can be released.
    Obj* tempRoots[Interpreter::MAX_TEMP_ROOTS];
    int numTempRoots = 0;

    // Pointer to the first node in the linked list of active handles or NULL if
    // there are none.
    Handle* handles = nullptr;

    // Config of the Virtual Machine
    Configuration config;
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

    Handle* makeHandle(Value value);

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
        // if (fiber->numFrames + 1 > fiber->frameCapacity) {
        //     int max = fiber->frameCapacity * 2;
        //     fiber->frames = (CallFrame*)this->reallocate(fiber->frames,
        //                                             sizeof(CallFrame) * fiber->frameCapacity, sizeof(CallFrame) * max);
        //     fiber->frameCapacity = max;
        // }
        // Grow the stack if needed.
        int stackSize = (int)(fiber->stackTop - fiber->stack);
        int needed = stackSize + closure->getMaxSlots();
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

using Environment = Interpreter;

class PrimitiveInterface {
public:
    PrimitiveInterface(Interpreter* vm) : vm(vm) {}
    Value setError(const char* msg) {
        this->vm->fiber->error = OBJ_VAL(this->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, this->vm, msg, strlen(msg)));
        this->status = false;
        return NULL_VAL;
    }
    Value setErrorFormat(std::string mes) {
        this->vm->fiber->error = OBJ_VAL(this->vm->mem.create<ObjString>(MemoryTag::OBJ_STRING, this->vm, mes));
        this->status = false;
        return NULL_VAL;
    }
    bool hasError() { return this->status; }
    ObjClass* getClass(Value val) { return this->vm->getClass(val); }

    Interpreter* vm = nullptr;
    WriteFn writeFn = nullptr;
    bool status = true;
};

extern void* cardinalRealloc(Interpreter* vm, void* memory, u32 oldSize, u32 newSize);
} // namespace Cardinal