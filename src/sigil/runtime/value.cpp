#include "value.h"

#include "sigil.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>

namespace Sigil {

    SIGIL_CODE extern void emptyErrorFn(LangResult type, std::string_view module, int line, std::string_view message) {}

    SIGIL_CODE extern void defaultErrorFn(LangResult type, std::string_view module, int line, std::string_view message) {
        switch (type) {
            case LangResult::COMPILE_ERROR:
                std::cerr << "[" << module << " line " << line << "] " << message << std::endl;
                break;
            case LangResult::RUNTIME_ERROR:
                std::cerr << message << std::endl;
                break;
            case LangResult::ERROR_STACK_TRACE:
                std::cerr << "[" << module << " line " << line << "] in " << message << std::endl;
                break;
            case LangResult::SUCCESS:
            default:
                break;
        }
    }

    const Value Value::Nil = Value();
    const Value Value::False = Value(false);
    const Value Value::True = Value(true);

    SIGIL_CODE std::string DefaultModuleLoader::resolveModule(const char* importer, const char* name) {
        // Logical import strings are used as-is and need no resolution.
        if (std::filesystem::path(name).is_relative()) return name;
        // Get the directory containing the importing module.
        std::filesystem::path importerPath(importer);
        std::filesystem::path resolvedPath = importerPath.parent_path() / name;
        resolvedPath = std::filesystem::absolute(resolvedPath);
        return resolvedPath.string();
    }
    
    SIGIL_CODE std::string DefaultModuleLoader::loadModule(const char* module) {
        std::filesystem::path filePath(module);
        filePath.replace_extension(FILE_EXTENSION);
        std::ifstream fileStream(filePath);
        if (fileStream) {
            std::stringstream buffer;
            buffer << fileStream.rdbuf();
            return buffer.str();
        } else {
            return "";
        }
    }

}