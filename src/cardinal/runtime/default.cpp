#include "default.h"
#include "common.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>

namespace Cardinal {

// The behavior of realloc() when the size is 0 is implementation defined. It
// may return a non-NULL pointer which must not be dereferenced but nevertheless
// should be freed. To prevent that, we avoid calling realloc() with a zero
// size.
CRD_CODE extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _) {
    if (newSize == 0) {
        free(ptr);
        return NULL;
    }
    return realloc(ptr, newSize);
}

CRD_CODE extern void defaultWriter(const char* str) {
    std::cout << str;
}

CRD_CODE extern void defaultErrorFn(LangResult type, const char* module, int line, const char* message) {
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
    // switch (type) {
    //     case LangResult::COMPILE_ERROR:
    //         fprintf(stderr, "[%s line %d] %s\n", module, line, message);
    //         break;

    //     case LangResult::RUNTIME_ERROR:
    //         fprintf(stderr, "%s\n", message);
    //         break;

    //     case LangResult::ERROR_STACK_TRACE:
    //         fprintf(stderr, "[%s line %d] in %s\n", module, line, message);
    //         break;
    //     case LangResult::SUCCESS:
    //     default:
    //         break;
    // }
}

CRD_CODE std::string DefaultModuleLoader::resolveModule(const char* importer, const char* name) {
    std::filesystem::path importerPath(importer);
    std::filesystem::path dir = importerPath.parent_path();
    // Add the relative import path.
    std::filesystem::path modulePath = dir / name;
    modulePath = modulePath.lexically_normal();
    return modulePath.string();
}

CRD_CODE std::string DefaultModuleLoader::loadModule(const char* module, bool& error) {
    std::filesystem::path filePath(module);
    filePath.replace_extension(FILE_EXTENSION);
    std::ifstream fileStream(filePath);
    if (fileStream) {
        std::stringstream buffer;
        buffer << fileStream.rdbuf();
        return buffer.str();
    } else {
        error = true;
        return "";
    }
}
} // namespace Cardinal