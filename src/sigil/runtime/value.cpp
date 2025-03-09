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

SIGIL_CODE const Value Value::Nil = Value();
SIGIL_CODE const Value Value::False = Value(false);
SIGIL_CODE const Value Value::True = Value(true);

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

static inline bool isLocalName(std::string_view name) {
    return name[0] >= 'a' && name[0] <= 'z';
}

/**********************************************************
 * OBJFOREIGNCLASS
 **********************************************************
*/

SIGIL_CODE ForeignMethodFn ObjForeignClass::getMethod(bool isStatic, int symbol) {
    std::pmr::vector<ForeignMethodFn>& buff = (isStatic) ? this->m_staticMethods : this->m_methods;
    if (symbol >= buff.size()) return nullptr;
    return buff[symbol];
}

SIGIL_CODE void ObjForeignClass::addMethod(bool isStatic, int symbol, ForeignMethodFn method) {
    if (isStatic && symbol >= this->m_staticMethods.size()) this->m_staticMethods.resize(symbol + 1);
    if (!isStatic && symbol >= this->m_methods.size()) this->m_methods.resize(symbol + 1);
    if (isStatic) this->m_staticMethods[symbol] = method;
    else this->m_methods[symbol] = method;
}

/**********************************************************
 * OBJMODULE
 **********************************************************
*/

SIGIL_CODE Value ObjModule::findVariable(std::string_view name) {
    auto it = std::find(this->m_variableNames.begin(), this->m_variableNames.end(), std::string(name));
    if (it != this->m_variableNames.end()) {
        return this->m_variables[std::distance(this->m_variableNames.begin(), it)];
    }
    return Value::Nil; // or handle the error appropriately
}

SIGIL_CODE int ObjModule::declareVariable(std::string_view name, int line) {
    if (this->m_variables.size() == ObjModule::s_MAX_MODULE_VARS) return -2;
    // Implicitly defined variables get a "value" that is the line where the
    // variable is first used. We'll use that later to report an error on the
    // right line.
    this->m_variables.push_back(Value((double) line));
    this->m_variableNames.emplace_back(name);
    return this->m_variables.size() - 1;
}

SIGIL_CODE int ObjModule::defineVariable(std::string_view name, Value value, int* line) {
    if (this->m_variables.size() == ObjModule::s_MAX_MODULE_VARS) return -2;
    // See if the variable is already explicitly or implicitly declared.
    auto it = std::find(this->m_variableNames.begin(), this->m_variableNames.end(), std::string(name));
    int symbol = -1;
    if (it == this->m_variableNames.end()) {
        // Brand new variable.
        this->m_variableNames.emplace_back(name);
        this->m_variables.push_back(value);
        symbol = this->m_variables.size() - 1;
    } else if (this->m_variables[symbol].isNum()) {
        // An implicitly declared variable's value will always be a number.
        // Now we have a real definition.
        if (line) *line = (int)(this->m_variables[symbol].asNum());
        this->m_variables[symbol] = value;
        // If this was a localname we want to error if it was
        // referenced before this definition.
        if (isLocalName(name)) symbol = -3;
    } else {
        // Already explicitly declared.
        symbol = -1;
    }
    return symbol;
}

SIGIL_CODE void ObjModule::defineForeignClass(std::string_view className, ForeignClassMethods methods) {
    ObjForeignClass* foreign = this->ensureForeignClass(className);
    foreign->setClassMethods(methods);

}

SIGIL_CODE void ObjModule::defineForeignMethod(std::string_view className, int symbol, bool isStatic, ForeignMethodFn method) {
    ObjForeignClass* foreign = this->ensureForeignClass(className);
    foreign->addMethod(isStatic, symbol, method);
}

SIGIL_CODE ObjForeignClass* ObjModule::ensureForeignClass(std::string_view className) {
    ObjForeignClass* foreign = this->getForeignClass(className);
    if (foreign != nullptr) return foreign;  
    foreign = new ObjForeignClass();
    this->m_foreignClasses[std::string(className)] = foreign;
    return foreign;
}

SIGIL_CODE ObjForeignClass* ObjModule::getForeignClass(std::string_view className) {
    auto it = this->m_foreignClasses.find(std::string(className));
    if (it != this->m_foreignClasses.end()) {
        return it->second;
    }
    return nullptr;
}

/**********************************************************
 * OBJFIBER
 **********************************************************
*/

SIGIL_CODE ObjFiber::ObjFiber(Environment& env, ObjClosure* closure) {
    this->m_frames.reserve(ObjFiber::s_INITIAL_CALL_FRAMES);
    // Add one slot for the unused implicit receiver slot that the compiler
    // assumes all functions have.
    int stackCapacity = closure == NULL ? 1 : closure->fn->getMaxSlots() + 1;
    this->m_stack.reserve(stackCapacity);
    this->m_stackCapacity = stackCapacity;
    this->type = ObjType::OBJ_FIBER;
    this->classObj = &env.getClass(ObjType::OBJ_FIBER);
    this->m_caller = nullptr;
    this->m_error = "";
    this->m_state = FiberState::FIBER_OTHER;
    if (closure != NULL) {
        // Initialize the first call frame.
        this->appendCallFrame(closure, this->m_stack.data());
        // The first slot always holds the closure.
        this->push(Value(closure));
    }
}

SIGIL_CODE void ObjFiber::ensureStack(int needed) {
    if (this->m_stackCapacity >= needed) return;
    Value* oldStack = this->m_stack.data();
    this->m_stack.reserve(needed);
    this->m_stackCapacity = needed;
    // If the reallocation moves the stack, then we need to recalculate every
    // pointer that points into the old stack to into the same relative distance
    // in the new stack. We have to be a little careful about how these are
    // calculated because pointer subtraction is only well-defined within a
    // single array, hence the slightly redundant-looking arithmetic below.
    if (this->m_stack.data() != oldStack) {
        // Stack pointer for each call frame.
        for(CallFrame& frame : this->m_frames) {
            frame.stackStart = this->m_stack.data() + (frame.stackStart - oldStack);
        }
        // Open upvalues.
        for(ObjUpvalue& upvalue : this->m_openUpvalues) {
            upvalue.value = this->m_stack.data() + (upvalue.value - oldStack);
        }
        // this->stackTop = this->stack + (this->stackTop - oldStack);
    }
}

SIGIL_CODE ObjUpvalue* ObjFiber::captureUpvalue(Value* local) {
    auto insert_pos = this->m_openUpvalues.begin();
    auto it = this->m_openUpvalues.begin();
    while (it != this->m_openUpvalues.end() && it->value > local) {
        insert_pos = it;
        ++it;
    }
    // Found an existing upvalue for this local.
    if (it != this->m_openUpvalues.end() && it->value == local) return &(*it);
    // We've walked past this local on the stack, so there must not be an
    // upvalue for it already. Make a new one and link it in in the right
    // place to keep the list sorted.
    ObjUpvalue* createdUpvalue = new ObjUpvalue(local);
    // The new one is the first one in the list.
    this->m_openUpvalues.insert(insert_pos, *createdUpvalue);
    return createdUpvalue;
}

SIGIL_CODE void ObjFiber::closeUpvalues(Value* last) {
    for (auto it = this->m_openUpvalues.begin(); it != this->m_openUpvalues.end(); ) {
        ObjUpvalue& upvalue = *it;
        // Move the value into the upvalue itself and point the upvalue to it.
        upvalue.closed = *upvalue.value;
        upvalue.value = &upvalue.closed;
        // Remove it from the open upvalue list.
        it = this->m_openUpvalues.erase(it);
        if (it->value >= last) break;
    }
}

/**********************************************************
 * OBJCLASS
 **********************************************************
*/

const int ObjClass::MAX_FIELDS = 255;

SIGIL_CODE ObjClass* ObjClass::createSingleClass(Environment& vm, int numFields, std::string_view name) {
    ObjClass* classObj = new ObjClass();
    classObj->type = ObjType::OBJ_CLASS;
    classObj->superclass = NULL;
    classObj->numFields = numFields;
    classObj->name = name;
    return classObj;
}

SIGIL_CODE void ObjClass::bindSuperclass(ObjClass* superclass) {
    ASSERT(superclass != NULL, "Must have superclass.");
    this->superclass = superclass;
    // Include the superclass in the total number of fields.
    if (this->numFields != -1) {
        this->numFields += superclass->numFields;
    } else {
        ASSERT(superclass->numFields == 0,
            "A foreign class cannot inherit from a class with fields.");
    }
    // Inherit methods from its superclass.
    for (int i = 0; i < superclass->methods.size(); i++) {
        this->bindMethod(i, superclass->methods[i]);
    }
}

SIGIL_CODE ObjClass* ObjClass::create(Environment& vm, ObjClass* superclass, int numFields, std::string_view name) {
    // Create the metaclass.
    std::string metaclassName = std::string(name) + " metaclass";
    ObjClass* metaclass = ObjClass::createSingleClass(vm, 0, metaclassName);
    metaclass->classObj = &vm.getClass(ObjType::OBJ_CLASS);
    // Metaclasses always inherit Class and do not parallel the non-metaclass
    // hierarchy.
    metaclass->bindSuperclass(metaclass->classObj);
    ObjClass* classObj = ObjClass::createSingleClass(vm, numFields, name);
    // Make sure the class isn't collected while the inherited methods are being
    // bound.
    classObj->classObj = metaclass;
    classObj->bindSuperclass(superclass);
    return classObj;
}

SIGIL_CODE void ObjClass::bindMethod(int symbol, Method method) {
    // Make sure the buffer is big enough to contain the symbol's index.
    if (symbol >= this->methods.size()) this->methods.resize(symbol + 1);
    this->methods[symbol] = method;
}

/**********************************************************
 * OBJFOREIGN
 **********************************************************
*/

SIGIL_CODE void ObjForeign::freeForeign(Environment& env) {
    int symbol = env.getMethodName("<finalize>");
    ASSERT(symbol != -1, "Should have defined <finalize> symbol.");
    // If there are no finalizers, don't finalize it.
    if (symbol == -1) return;
    // If the class doesn't have a finalizer, bail out.
    ObjClass* classObj = this->classObj;
    if (symbol >= classObj->methods.size()) return;
    Method& method = classObj->methods[symbol];
    if (method.type == MethodType::NONE) return;
    ASSERT(method.type == MethodType::FOREIGN, "Finalizer should be foreign.");
    FinalizerFn finalizer = (FinalizerFn)method.as.foreign;
    finalizer(this->data);
}


}