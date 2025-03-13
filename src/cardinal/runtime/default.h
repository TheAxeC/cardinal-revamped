#pragma once

#include "cardinal.h"
#include <string>

namespace Cardinal {

extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _);

extern void defaultWriter(const char* str);

extern void defaultErrorFn(LangResult type, const char* module, int line, const char* message);

class DefaultModuleLoader: public ModuleLoader {
public:
    std::string resolveModule(const char* importer, const char* name);
    std::string loadModule(const char* name, bool& error);
};

} // namespace Cardinal