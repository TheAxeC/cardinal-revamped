#include "./test.h"

#include <stdio.h>
#include <string.h>

#include <ctime>

void method(Cardinal::CardinalMethodHandler* handle) {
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

void call(Cardinal::CardinalMethodHandler* handle) {
    int iterations = handle->getSlotNum(1);
    handle->interpret("main", testScript);
    Cardinal::CardinalFunction testMethod = handle->createCallHandle("method(_,_,_,_)");
    Cardinal::CardinalValue test = handle->getVariable("main", "Test");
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

int main(int argc, const char* argv[]) {
    int handled = handle_args(argc, argv);
    if (handled != 0) return handled;
    int exitCode = 0;
    const char* testName = argv[1];
    Cardinal::CardinalConfiguration config;
    // Since we're running in a standalone process, be generous with memory.
    config.initialHeapSize = 1024 * 1024 * 100;
    Cardinal::CardinalVM vm(config);

    vm.getForeignInterface().foreignMethod(nullptr, "Benchmark", true, "call(_)", call);
    vm.getForeignInterface().foreignMethod(nullptr, "Benchmark", true, "arguments(_,_,_,_)", method);

    Cardinal::LangResult result = runFile(&vm, testName);
    if (result == Cardinal::LangResult::COMPILE_ERROR) return CRD_EX_DATAERR;
    if (result == Cardinal::LangResult::RUNTIME_ERROR) return CRD_EX_SOFTWARE;
    return exitCode;
}
