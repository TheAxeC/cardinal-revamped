#pragma once

#include "sigil.h"

#include "value.h"

namespace Sigil {

    class ObjFiber;
    
    class Interpreter {
    public:
        static const int VERSION_MAJOR = 0;
        static const int VERSION_MINOR = 0;
        static const int VERSION_PATCH = 0;
        static const int VERSION = (VERSION_MAJOR * 1000000 + VERSION_MINOR * 1000 + VERSION_PATCH);


        // Interpreter();
        // ~Interpreter();
        
        LangResult interpret(const char* module, const char* source);

        ObjFn* compileSource(const char* module, const char* source, bool isExpression, bool printErrors);
        
    private:
        Environment m_env;

        LangResult runInterpreter(ObjFiber* fiber);
    };

} // namespace Sigil