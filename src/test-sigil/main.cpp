#include "debug/debug.h"
#include "value.h"

#include "runtime/vm.h"

#include <filesystem>
#include <fstream>
#include <sstream>

// void method(Sigil::CardinalMethodHandler* handle) {
//     double result = 0;
//     result += handle->getSlotNum(1);
//     result += handle->getSlotNum(2);
//     result += handle->getSlotNum(3);
//     result += handle->getSlotNum(4);
//     handle->setReturn(result);
// }

// const char* testScript =
//     "class Test {\n"
//     "  static method(a, b, c, d) { a + b + c + d }\n"
//     "}\n";

// void call(Sigil::CardinalMethodHandler* handle) {
//     int iterations = handle->getSlotNum(1);
//     handle->interpret("main", testScript);
//     Sigil::CardinalFunction testMethod = handle->createCallHandle("method(_,_,_,_)");
//     Sigil::CardinalValue test = handle->getVariable("main", "Test");
//     double startTime = (double)clock() / CLOCKS_PER_SEC;
//     double result = 0;
//     for (int i = 0; i < iterations; i++) {
//         testMethod.pushSlot(&test);
//         testMethod.pushSlot(1.0);
//         testMethod.pushSlot(2.0);
//         testMethod.pushSlot(3.0);
//         testMethod.pushSlot(4.0);
//         testMethod.call();
//         result += testMethod.getResultNum();
//     }
//     double elapsed = (double)clock() / CLOCKS_PER_SEC - startTime;
//     testMethod.release();
//     test.release();
//     if (result == (1.0 + 2.0 + 3.0 + 4.0) * iterations) {
//         handle->setReturn(elapsed);
//     } else handle->setReturn(false);
// }

// Exit codes used by the Sigil binaries, following the BSD standard
// The interpreter was used with an incorrect number of arguments
#define SIGIL_EX_USAGE 64

// Compilation error
#define SIGIL_EX_DATAERR 65

// Runtime error
#define SIGIL_EX_SOFTWARE 70

// Cannot open input file
#define SIGIL_EX_NOINPUT 66

// I/O Error
#define SIGIL_EX_IOERR 74

int handle_args(int argc, const char* argv[]) {
    if (argc < 2) {
        printf("This is a Sigil test runner.\nUsage: sigil_test [file]\n");
        return SIGIL_EX_USAGE;
    }
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("sigil_test is running on Sigil version %d\n", Sigil::VM::getVersion());
        return 1;
    }
    return 0;
}

std::string readFile(const std::string& path) {
    std::filesystem::path filePath(path);
    std::ifstream fileStream(filePath);
    if (fileStream) {
        std::stringstream buffer;
        buffer << fileStream.rdbuf();
        return buffer.str();
    } else return "";
}

Sigil::LangResult runFile(Sigil::VM* vm, const char* path) {
    std::string source = readFile(path);
    if (source == "") {
        fprintf(stderr, "Could not find file \"%s\".\n", path);
        exit(SIGIL_EX_NOINPUT);
    }
    // If it looks like a relative path, make it explicitly relative so that we
    // can distinguish it from logical paths.
    std::filesystem::path module(path);
    if (module.is_relative()) module = std::filesystem::current_path() / module;
    Sigil::LangResult result = vm->interpret(module.stem().c_str(), source.c_str());
    return result;
}

int main(int argc, const char* argv[]) {
    int handled = handle_args(argc, argv);
    if (handled != 0) return handled;
    int exitCode = 0;
    const char* testName = argv[1];
    Sigil::Configuration config;
    // Since we're running in a standalone process, be generous with memory.
    config.initialHeapSize = 1024 * 1024 * 100;
    Sigil::VM vm(config);

    // vm.getForeignInterface().foreignMethod(nullptr, "Benchmark", true, "call(_)", call);
    // vm.getForeignInterface().foreignMethod(nullptr, "Benchmark", true, "arguments(_,_,_,_)", method);

    Sigil::LangResult result = runFile(&vm, testName);
    if (result == Sigil::LangResult::COMPILE_ERROR) return SIGIL_EX_DATAERR;
    if (result == Sigil::LangResult::RUNTIME_ERROR) return SIGIL_EX_SOFTWARE;
    return exitCode;
}
