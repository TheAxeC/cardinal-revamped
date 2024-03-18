#pragma once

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

} // namespace Cardinal