#pragma once

#include "sigil.h"

namespace Sigil {
    
    class Interpreter {
    public:
        static const int VERSION = 1;

        Interpreter();
        ~Interpreter();
        
        LangResult interpret(const char* module, const char* source);
        
    private:
        LangResult runInterpreter();
    };

} // namespace Sigil