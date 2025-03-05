#include "vm.h"

#include "common.h"

#include "opcode.h"

namespace Sigil {

/**********************************************************
 * VIRTUALMACHINE
 **********************************************************
*/

SIGIL_CODE VM::VM(): VM(Configuration()) {}

SIGIL_CODE VM::VM(Configuration config) {
    // void* userData = config.userData;
    // ReallocateFn reallocate = config.reallocateFn ? config.reallocateFn : defaultReallocate;
    // this->vm = new (reallocate(NULL, sizeof(*vm), userData)) Interpreter();
    // // Copy the configuration if given one.
    // this->vm->config = config;
    // // We choose to set this after copying,
    // // rather than modifying the user config pointer
    // this->vm->config.reallocateFn = reallocate;
    // this->vm->gc.gray = (Obj**)reallocate(NULL, this->vm->gc.grayCapacity * sizeof(Obj*), userData);
    // this->vm->gc.nextGC = config.initialHeapSize;
    // this->vm->gc.minHeapSize = config.minHeapSize;
    // this->vm->gc.heapGrowthPercent = config.heapGrowthPercent;
    // this->vm->config.writeFn = config.writeFn ? config.writeFn : defaultWriter;
    // this->vm->config.errorFn = config.errorFn ? config.errorFn : defaultErrorFn;
    // if (config.moduleLoader == nullptr) {
    //     this->vm->config.moduleLoader = new (reallocate(NULL, sizeof(DefaultModuleLoader), userData)) DefaultModuleLoader(); ;
    //     this->vm->allocModuleLoader = true;
    // }
    // this->vm->methodNames.init();
    // this->vm->modules = ObjMap::create(vm);
    // CoreFunctionality core(this->vm);
}

SIGIL_CODE VM::~VM() {
    // ASSERT(this->vm->methodNames.count > 0, "VM appears to have already been freed.");
    // // Free all of the GC objects.
    // this->vm->gc.freeAll(this->vm);
    // // Tell the user if they didn't free any handles. We don't want to just free
    // // them here because the host app may still have pointers to them that they
    // // may try to use. Better to tell them about the bug early.
    // ASSERT(this->vm->handles == NULL, "All handles have not been released.");
    // if (this->vm->allocModuleLoader) 
    //     this->vm->deallocate<DefaultModuleLoader>((DefaultModuleLoader*) this->vm->config.moduleLoader);
    // this->vm->methodNames.clear(this->vm);
    // this->vm->config.reallocateFn(this->vm, 0, this->vm->config.userData);
}

SIGIL_CODE LangResult VM::interpret(const char* module, const char* source) {
    return vm->interpret(module, source);
}

SIGIL_CODE void VM::collectGarbage() {
    // this->vm->gc.collectGarbage(this->vm);
}

SIGIL_CODE int VM::getVersion() {
    return Interpreter::VERSION;
}

// SIGIL_CODE ForeignInterface VM::getForeignInterface() {
//     return {this->vm};
// }

/**********************************************************
 * INTERPRETER
 **********************************************************
*/

SIGIL_CODE LangResult Interpreter::interpret(const char* module, const char* source) {
    // ObjClosure* closure = this->compileSource(module, source, false, true);
    // if (closure == NULL) return LangResult::COMPILE_ERROR;
    // ObjFiber* fiber = ObjFiber::create(this, closure);
    return this->runInterpreter();
}

SIGIL_CODE LangResult Interpreter::runInterpreter() {
    // while (true) {
    //     if (this->vm->config.errorFn) {
    //         this->vm->config.errorFn(this->vm, "Not implemented.");
    //     }
    //     return LangResult::RUNTIME_ERROR;
    // }
    u8* ip = nullptr;

    auto readByte = [&ip]() -> u8 { return *ip++; };

    for (;;) {
        u8 instruction;
        switch (static_cast<Opcode>(instruction = readByte())) {
            case Opcode::RETURN: {
                return LangResult::SUCCESS;
            }
        }
    }

    return LangResult::RUNTIME_ERROR;
}

} // namespace 