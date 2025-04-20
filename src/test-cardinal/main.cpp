#include "cardinal.h"

#include <filesystem>
#include <fstream>
#include <sstream>

void method(Cardinal::MethodHandler* handle) {
    double result = 0;
    result += handle->getSlotNum(1);
    result += handle->getSlotNum(2);
    result += handle->getSlotNum(3);
    result += handle->getSlotNum(4);
    handle->setReturn(result);
}

const char* testScript =
    "class Test {\n"
    "  static method(a, b, c, d) { a + b + c + d }\n"
    "}\n";

void call(Cardinal::MethodHandler* handle) {
    int iterations = handle->getSlotNum(1);
    handle->interpret("main", testScript);
    Cardinal::Function testMethod = handle->createCallHandle("method(_,_,_,_)");
    Cardinal::ExternalValue test = handle->getVariable("main", "Test");
    double startTime = (double)clock() / CLOCKS_PER_SEC;
    double result = 0;
    for (int i = 0; i < iterations; i++) {
        testMethod.pushSlot(&test);
        testMethod.pushSlot(1.0);
        testMethod.pushSlot(2.0);
        testMethod.pushSlot(3.0);
        testMethod.pushSlot(4.0);
        testMethod.call();
        result += testMethod.getResultNum();
    }
    double elapsed = (double)clock() / CLOCKS_PER_SEC - startTime;
    testMethod.release();
    test.release();
    if (result == (1.0 + 2.0 + 3.0 + 4.0) * iterations) {
        handle->setReturn(elapsed);
    } else handle->setReturn(false);
}

// Exit codes used by the Cardinal binaries, following the BSD standard
// The interpreter was used with an incorrect number of arguments
constexpr int CRD_EX_USAGE = 64;

// Compilation error
constexpr int CRD_EX_DATAERR = 65;

// Runtime error
constexpr int CRD_EX_SOFTWARE = 70;

// Cannot open input file
constexpr int CRD_EX_NOINPUT = 66;

// I/O Error
// constexpr int CRD_EX_IOERR = 74;

int handle_args(int argc, const char* argv[]) {
    if (argc < 2) {
        printf("This is a Cardinal test runner.\nUsage: cardinal_test [file]\n");
        return CRD_EX_USAGE;
    }
    if (argc == 2 && std::string(argv[1]).compare("--version") == 0) {
        printf("cardinal_test is running on Cardinal version %d\n", Cardinal::VirtualMachine::getVersion());
        return 1;
    }
    return 0;
}

std::string readFile(const std::string& path, bool& error) {
    std::filesystem::path filePath(path);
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

Cardinal::LangResult runFile(Cardinal::VirtualMachine* vm, const char* path) {
    bool error = false;
    std::string source = readFile(path, error);
    if (error) {
        fprintf(stderr, "Could not find file \"%s\".\n", path);
        exit(CRD_EX_NOINPUT);
    }
    // If it looks like a relative path, make it explicitly relative so that we
    // can distinguish it from logical paths.
    std::filesystem::path module(path);
    module.replace_extension();
    std::string path_string{module.string()};
    Cardinal::LangResult result = vm->interpret(path_string.c_str(), source.c_str());
    return result;
}

int main(int argc, const char* argv[]) {
    int handled = handle_args(argc, argv);
    if (handled != 0) return handled;
    int exitCode = 0;
    const char* testName = argv[1];
    Cardinal::Configuration config;
    // Since we're running in a standalone process, be generous with memory.
    config.initialHeapSize = 1024 * 1024 * 100;
    Cardinal::VirtualMachine vm(config);

    vm.getForeignInterface().foreignMethod("", "Benchmark", true, "call(_)", call);
    vm.getForeignInterface().foreignMethod("", "Benchmark", true, "arguments(_,_,_,_)", method);

    Cardinal::LangResult result = runFile(&vm, testName);
    if (result == Cardinal::LangResult::COMPILE_ERROR) return CRD_EX_DATAERR;
    if (result == Cardinal::LangResult::RUNTIME_ERROR) return CRD_EX_SOFTWARE;
    return exitCode;
}