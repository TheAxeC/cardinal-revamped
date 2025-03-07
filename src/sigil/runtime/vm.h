#pragma once

#include "sigil.h"

namespace Sigil {

    class ObjFiber;
    
    class Interpreter {
    public:
        static const int VERSION = 1;

        // Interpreter();
        // ~Interpreter();
        
        LangResult interpret(const char* module, const char* source);
        
    private:
        // The fiber that is currently running.
        ObjFiber* fiber = nullptr;

        LangResult runInterpreter(ObjFiber* fiber);
    };

} // namespace Sigil