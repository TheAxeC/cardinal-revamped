#pragma once

#ifndef SIGIL_API
    #if defined(_MSC_VER) && defined(SIGIL_API_DLLEXPORT)
        #define SIGIL_API __declspec(dllexport)
    #else
        #define SIGIL_API
    #endif
#endif  // SIGIL_API

#include <string>

namespace Sigil {

    /**********************************************************
     * BINDINGS
     **********************************************************
    */

    // A single virtual machine for executing Cardinal code.
    // Cardinal has no global state, so all state stored by a running interpreter lives
    // here.
    class Interpreter;

    enum class LangResult {
        ERROR_STACK_TRACE,
        COMPILE_ERROR,
        RUNTIME_ERROR,
        SUCCESS
    };

    class ModuleLoader {
    public:
        virtual ~ModuleLoader() {};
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
        virtual std::string resolveModule(const char* importer, const char* name) { return name; }
        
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
        virtual std::string loadModule(const char* name) { return ""; }
    };

    /**********************************************************
     * VIRTUALMACHINE
     **********************************************************
    */

    class Configuration {

    };

    class VM {
    public:
        VM();
        VM(Configuration config);
        ~VM();

        static int getVersion();
        LangResult interpret(const char* sourcePath, const char* source);
        void collectGarbage();

        // ForeignInterface getForeignInterface();
    private: 
        Interpreter* vm;
    };

}; // namespace Sigil
