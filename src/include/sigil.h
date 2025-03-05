#pragma once

#ifndef SIGIL_API
    #if defined(_MSC_VER) && defined(SIGIL_API_DLLEXPORT)
        #define SIGIL_API __declspec(dllexport)
    #else
        #define SIGIL_API
    #endif
#endif  // SIGIL_API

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
