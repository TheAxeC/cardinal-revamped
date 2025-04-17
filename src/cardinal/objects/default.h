#pragma once

#include "cardinal.h"

namespace Cardinal {

extern void defaultWriter(std::string& str);

extern void defaultErrorFn(LangResult type, std::string module, int line, std::string message);

class DefaultModuleLoader: public ModuleLoader {
public:
    std::string resolveModule(const char* importer, const char* name);
    std::string loadModule(const char* name, bool& error);
};

} // namespace Cardinal