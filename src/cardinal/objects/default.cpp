#include "default.h"
#include "common.h"

#include <fstream>
#include <sstream>
#include <iostream>
#include <format>
#include <filesystem>

namespace Cardinal {

CRD_CODE extern void defaultWriter(std::string str) { std::cout << str.c_str(); }

CRD_CODE extern void defaultErrorFn(LangResult type, std::string module, int line, std::string message) {
    switch (type) {
        case LangResult::COMPILE_ERROR: std::cerr << std::format("[{} line {}] {}\n", module, line, message); break;
        case LangResult::RUNTIME_ERROR: std::cerr << std::format("{}\n", message); break;
        case LangResult::ERROR_STACK_TRACE: std::cerr << std::format("[{} line {}] in {}\n", module, line, message); break;
        case LangResult::EARLY_RETURN: std::cerr << std::format("[{} line {}] early return\n", module, line); break;
        case LangResult::SUCCESS: break;
        default: break;
    }
}

CRD_CODE std::string DefaultModuleLoader::resolveModule(const char* importer, const char* name) {
    return (std::filesystem::path(importer).parent_path() / name).lexically_normal().string();
}

CRD_CODE std::string DefaultModuleLoader::loadModule(const char* module, bool& error) {
    std::ifstream fileStream(std::filesystem::path(module).replace_extension(FILE_EXTENSION));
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