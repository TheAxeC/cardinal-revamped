#include "cardinal.h"
#include "opcodes.h"
#include "value.h"

#include "garbage.h"
#include "default.h"

#include "core/core.h"
#include "compiler/compiler.h"
#include "runtime/vm.h"

#include <format>
#include <cstring>

namespace Cardinal {

static inline int powerOf2Ceil(int n) {
    n--;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    n++;
    return n;
}

// The behavior of realloc() when the size is 0 is implementation defined. It
// may return a non-nullptr pointer which must not be dereferenced but nevertheless
// should be freed. To prevent that, we avoid calling realloc() with a zero
// size.
CRD_CODE extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _) {
    if (newSize == 0) {
        free(ptr);
        return nullptr;
    } 
    if (ptr == nullptr) return malloc(newSize);
    return realloc(ptr, newSize);
}


/**********************************************************
 * VALUE
 **********************************************************
*/

CRD_CODE bool Value::operator==(const Value& other) const {
    if (this->same(other)) return true;
    // If we get here, it's only possible for two heap-allocated immutable objects
    // to be equal.
    if (!this->isObj() || !other.isObj()) return false;
    Obj* aObj = this->asObj();
    Obj* bObj = other.asObj();
    // Must be the same type.
    if (aObj->type != bObj->type) return false;
    switch (aObj->type) {
        case ObjType::RANGE: return *(ObjRange*)aObj == *(ObjRange*)bObj;
        case ObjType::STRING: {
            ObjString* aString = (ObjString*)aObj;
            ObjString* bString = (ObjString*)bObj;
            if (aString->hash() != bString->hash()) return false;
            if (aString->length() != bString->length()) return false;
            return aString->value() == bString->value();
        }
        default: return false;
    }
}

static inline u32 hashBits(u64 hash) {
    // From v8's ComputeLongHash() which in turn cites:
    // Thomas Wang, Integer Hash Functions.
    // http://www.concentric.net/~Ttwang/tech/inthash.htm
    hash = ~hash + (hash << 18);  // hash = (hash << 18) - hash - 1;
    hash = hash ^ (hash >> 31);
    hash = hash * 21;  // hash = (hash + (hash << 2)) + (hash << 4);
    hash = hash ^ (hash >> 11);
    hash = hash + (hash << 6);
    hash = hash ^ (hash >> 22);
    return (u32)(hash & 0x3fffffff);
}

// Generates a hash code for [num].
static inline u32 hashNumber(double num) {
    // Hash the raw bits of the value.
    return hashBits(*(u64*)&num);
}

// Generates a hash code for [object].
static u32 hashObject(Obj* object) {
    switch (object->type) {
        case ObjType::CLASS:
            // Classes just use their name.
            return ObjString::hashString(((ObjClass*)object)->getName());
            // Allow bare (non-closure) functions so that we can use a map to find
            // existing constants in a function's constant table. This is only used
            // internally. Since user code never sees a non-closure function, they
            // cannot use them as map keys.
        case ObjType::FN: {
            ObjFn* fn = (ObjFn*)object;
            return hashNumber(fn->getArity()) ^ hashNumber(fn->getCodeCount());
        }
        case ObjType::RANGE: {
            ObjRange* range = (ObjRange*)object;
            return hashNumber(range->getFrom()) ^ hashNumber(range->getTo());
        }
        case ObjType::STRING: return ((ObjString*)object)->hash();
        default:
            ASSERT(false, "Only immutable objects can be hashed.");
            return 0;
    }
}

// Generates a hash code for [value], which must be one of the built-in
// immutable types: null, bool, class, num, range, or string.
u32 hashValue(Value value) {
    #if NAN_TAGGING
        if (value.isObj()) return hashObject(value.asObj());
        return hashBits(value.asBits());
    #else
    switch (value.getType()) {
        case ValueType::TAG_FALSE: return 0;
        case ValueType::TAG_NIL: return 1;
        case ValueType::TAG_NUM: return hashNumber(value.asNum());
        case ValueType::TAG_TRUE: return 2;
        case ValueType::TAG_OBJ: return hashObject(value.asObj());
        case ValueType::TAG_UNDEFINED:
        case ValueType::TAG_MASK:
        case ValueType::TAG_NAN:
            UNREACHABLE(); return 0;
    }
    #endif
}

/**********************************************************
 * OBJ
 **********************************************************
*/

CRD_CODE void Obj::init(Environment& env, ObjType type, ObjClass* classObj) {
    this->type = type;
    this->isDark = false;
    this->classObj = classObj;
    env.addObject(this);
}

/**********************************************************
 * OBJSTRING
 **********************************************************
*/

CRD_CODE int UTF8Coder::encodeNumBytes(int value) {
    ASSERT(value >= 0, "Cannot encode a negative value.");
    if (value <= 0x7f) return 1;
    if (value <= 0x7ff) return 2;
    if (value <= 0xffff) return 3;
    if (value <= 0x10ffff) return 4;
    return 0;
}

CRD_CODE int UTF8Coder::encode(int value, u8* bytes) {
    if (value <= 0x7f) {
        // Single byte (i.e. fits in ASCII).
        *bytes = value & 0x7f;
        return 1;
    } else if (value <= 0x7ff) {
        // Two byte sequence: 110xxxxx 10xxxxxx.
        *bytes = 0xc0 | ((value & 0x7c0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 2;
    } else if (value <= 0xffff) {
        // Three byte sequence: 1110xxxx 10xxxxxx 10xxxxxx.
        *bytes = 0xe0 | ((value & 0xf000) >> 12);
        bytes++;
        *bytes = 0x80 | ((value & 0xfc0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 3;
    } else if (value <= 0x10ffff) {
        // Four byte sequence: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx.
        *bytes = 0xf0 | ((value & 0x1c0000) >> 18);
        bytes++;
        *bytes = 0x80 | ((value & 0x3f000) >> 12);
        bytes++;
        *bytes = 0x80 | ((value & 0xfc0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 4;
    }
    // Invalid Unicode value. See: http://tools.ietf.org/html/rfc3629
    UNREACHABLE();
    return 0;
}

CRD_CODE int UTF8Coder::decode(const u8* bytes, u32 length) {
    // Single byte (i.e. fits in ASCII).
    if (*bytes <= 0x7f) return *bytes;
    int value;
    u32 remainingBytes;
    if ((*bytes & 0xe0) == 0xc0) {
        // Two byte sequence: 110xxxxx 10xxxxxx.
        value = *bytes & 0x1f;
        remainingBytes = 1;
    } else if ((*bytes & 0xf0) == 0xe0) {
        // Three byte sequence: 1110xxxx	 10xxxxxx 10xxxxxx.
        value = *bytes & 0x0f;
        remainingBytes = 2;
    } else if ((*bytes & 0xf8) == 0xf0) {
        // Four byte sequence: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx.
        value = *bytes & 0x07;
        remainingBytes = 3;
    } else {
        // Invalid UTF-8 sequence.
        return -1;
    }
    // Don't read past the end of the buffer on truncated UTF-8.
    if (remainingBytes > length - 1) return -1;
    while (remainingBytes > 0) {
        bytes++;
        remainingBytes--;
        // Remaining bytes must be of form 10xxxxxx.
        if ((*bytes & 0xc0) != 0x80) return -1;
        value = value << 6 | (*bytes & 0x3f);
    }
    return value;
}

CRD_CODE int UTF8Coder::decodeNumBytes(u8 byte) {
    // If the byte starts with 10xxxxx, it's the middle of a UTF-8 sequence, so
    // don't count it at all.
    if ((byte & 0xc0) == 0x80) return 0;
    // The first byte's high bits tell us how many bytes are in the UTF-8
    // sequence.
    if ((byte & 0xf8) == 0xf0) return 4;
    if ((byte & 0xf0) == 0xe0) return 3;
    if ((byte & 0xe0) == 0xc0) return 2;
    return 1;
}

ObjString::ObjString(Environment& env, const char* text, size_t length) : m_value(text, length), m_hash(ObjString::hashString(m_value)) { this->init(env, ObjType::STRING, env.getBaseClass(ObjType::STRING)); }

ObjString::ObjString(Environment& env, std::string text) : m_value(text), m_hash(ObjString::hashString(m_value)) { this->init(env, ObjType::STRING, env.getBaseClass(ObjType::STRING)); }

ObjString::ObjString(Environment& env, size_t length) : m_value(length, ' '), m_hash(ObjString::hashString(m_value)) { this->init(env, ObjType::STRING, env.getBaseClass(ObjType::STRING)); }

u32 ObjString::hashString(std::string_view val) {
    // FNV-1a hash. See: http://www.isthe.com/chongo/tech/comp/fnv/
    u32 hash = 2166136261u;
    // This is O(n) on the length of the string, but we only call this when a new
    // string is created. Since the creation is also O(n) (to copy/initialize all
    // the bytes), we allow this here.
    for (u32 i = 0; i < val.length(); i++) {
        hash ^= val[i];
        hash *= 16777619;
    }
    return hash;
}

/**********************************************************
 * OBJUPVALUE
 **********************************************************
*/

CRD_CODE ObjUpvalue::ObjUpvalue(Environment& env, Value* value): m_value(value), m_closed(Value::Nil()), m_next(nullptr) {
    this->init(env, ObjType::UPVALUE, nullptr);
}

/**********************************************************
 * ForeignClassData
 **********************************************************
*/


/**********************************************************
 * OBJMODULE
 **********************************************************
*/


CRD_CODE int SymbolTable::add(Environment& env, const char* name, u32 length) {
    this->m_data.push_back(std::string(name, length));
    return this->m_data.size() - 1;
}

CRD_CODE int SymbolTable::ensure(Environment& env, const char* name, u32 length) {
    // See if the symbol is already defined.
    int existing = this->find(name, length);
    if (existing != -1) return existing;
    // New symbol, so add it.
    return this->add(env, name, length);
}

CRD_CODE int SymbolTable::find(const char* name, u32 length) const {
    std::string_view sv(name, length);
    for (int i = 0; i < this->m_data.size(); i++) {
        if (this->m_data[i] == sv) return i;
    }
    return -1;
}

CRD_CODE ForeignMethodFn ForeignClassData::getMethod(bool isStatic, int symbol) {
    std::vector<ForeignMethodFn>& buff = (isStatic) ? this->m_staticMethods : this->m_methods;
    if (symbol >= buff.size()) return nullptr;
    return buff[symbol];
}

CRD_CODE void ForeignClassData::addMethod(bool isStatic, int symbol, ForeignMethodFn method) {
    if (isStatic && symbol >= this->m_staticMethods.size()) 
        for (int i = this->m_staticMethods.size(); i < symbol+1; i++) this->m_staticMethods.emplace_back();
    if (!isStatic && symbol >= this->m_methods.size()) 
        for (int i = this->m_methods.size(); i < symbol+1; i++) this->m_methods.emplace_back();
    if (isStatic) this->m_staticMethods[symbol] = method;
    else this->m_methods[symbol] = method;
}

CRD_CODE void ForeignClassData::bindForeignClass(Environment& env, ObjClass* classObj) {
    Method method;
    method.type = MethodType::FOREIGN;
    // Add the symbol even if there is no allocator so we can ensure that the
    // symbol itself is always in the symbol table.
    int symbol = env.ensureMethodName("<allocate>");
    if (this->m_classMethod.allocate != nullptr) {
        method.as.foreign = this->m_classMethod.allocate;
        classObj->bindMethod(env, symbol, method);
    } 
    // Add the symbol even if there is no finalizer so we can ensure that the
    // symbol itself is always in the symbol table.
    symbol = env.ensureMethodName("<finalize>");
    if (this->m_classMethod.finalize != nullptr) {
        method.as.foreign = (ForeignMethodFn) this->m_classMethod.finalize;
        classObj->bindMethod(env, symbol, method);
    }
}

CRD_CODE ObjModule::ObjModule(Environment& env, std::string name) {
    this->init(env, ObjType::MODULE, nullptr);
    this->m_name = name;
}

CRD_CODE Value ObjModule::findVariable(Environment& env, const char* name) {
    int symbol = this->m_variableNames.find(name, strlen(name));
    return this->m_variables[symbol];
}

CRD_CODE int ObjModule::declareVariable(Environment& env, const char* name, size_t length, int line) {
    if (this->m_variables.size() == ObjModule::s_MAX_MODULE_VARS) return -2;
    // Implicitly defined variables get a "value" that is the line where the
    // variable is first used. We'll use that later to report an error on the
    // right line.
    this->m_variables.push_back(Value((double) line));
    return this->m_variableNames.add(env, name, length);
}

CRD_CODE int ObjModule::defineVariable(Environment& env, const char* name, size_t length, Value value, int* line) {
    if (this->m_variables.size() == ObjModule::s_MAX_MODULE_VARS) return -2;
    // See if the variable is already explicitly or implicitly declared.
    int symbol = this->m_variableNames.find(name, length);
    if (symbol == -1) {
        // Brand new variable.
        symbol = this->m_variableNames.add(env, name, length);
        this->m_variables.push_back(value);
    } else if (this->m_variables[symbol].isNum()) {
        // An implicitly declared variable's value will always be a number.
        // Now we have a real definition.
        if (line) *line = (int) this->m_variables[symbol].asNum();
        this->m_variables[symbol] = value;
        // If this was a localname we want to error if it was
        // referenced before this definition.
        if (name[0] >= 'a' && name[0] <= 'z') symbol = -3;
    } else {
        // Already explicitly declared.
        symbol = -1;
    }
    return symbol;
}

CRD_CODE void ObjModule::defineForeignClass(Environment& env, std::string& className, ForeignClassMethods methods) {
    ForeignClassData& foreign = this->ensureForeignClass(env, className);
    foreign.addClassMethods(methods);
}

CRD_CODE void ObjModule::defineForeignMethod(Environment& env, std::string& className, int symbol, bool isStatic, ForeignMethodFn method) {
    ForeignClassData& foreign = this->ensureForeignClass(env, className);
    foreign.addMethod(isStatic, symbol, method);
}

CRD_CODE ForeignClassData& ObjModule::ensureForeignClass(Environment& env, std::string& className) {
    ForeignClassData* foreign = this->getForeignClass(env, className);
    if (foreign != nullptr) return *foreign;
    this->m_foreignCls[className] = ForeignClassData();
    return this->m_foreignCls[className];
}

CRD_CODE ForeignClassData* ObjModule::getForeignClass(Environment& env, std::string& className) {
    auto it = this->m_foreignCls.find(className);
    if (it == this->m_foreignCls.end()) return nullptr;
    return &it->second;
}

/**********************************************************
 * OBJFN
 **********************************************************
*/

CRD_CODE ObjFn::ObjFn(Environment& env, ObjModule* module, int maxSlots): m_module(module), m_maxSlots(maxSlots) {
    this->init(env, ObjType::FN, env.getBaseClass(ObjType::FN));
}

// Returns the number of bytes for the arguments to the instruction 
// at [ip] in [fn]'s bytecode.
CRD_CODE int ObjFn::getByteCountForArguments(int ip) {
    int byteCnt = opcodeInfos[this->m_code[ip]].argCount;
    if (byteCnt < 0) {
        int constant = (this->m_code[ip + 1] << 8) | this->m_code[ip + 2];
        ObjFn* loadedFn = this->m_constants[constant].as<ObjFn>();
        // There are two bytes for the constant, then two for each upvalue.
        byteCnt = 2 + (loadedFn->getNumUpvalues() * 2);
    }
    return byteCnt;
};

CRD_CODE void ObjFn::bindMethodCode(ObjClass* classObj) {
    int ip = 0;
    int constant = 0;
    for (;;) {
        Opcode instruction = (Opcode)this->getByte(ip);
        switch (instruction) {
            case Opcode::LOAD_FIELD:
            case Opcode::STORE_FIELD:
            case Opcode::LOAD_FIELD_THIS:
            case Opcode::STORE_FIELD_THIS:
                // Shift this class's fields down past the inherited ones. We don't
                // check for overflow here because we'll see if the number of fields
                // overflows when the subclass is created.
                this->addByte(ip + 1, classObj->getSuperclass()->getNumFields());
                break;
            case Opcode::SUPER_0:
            case Opcode::SUPER_1:
            case Opcode::SUPER_2:
            case Opcode::SUPER_3:
            case Opcode::SUPER_4:
            case Opcode::SUPER_5:
            case Opcode::SUPER_6:
            case Opcode::SUPER_7:
            case Opcode::SUPER_8:
            case Opcode::SUPER_9:
            case Opcode::SUPER_10:
            case Opcode::SUPER_11:
            case Opcode::SUPER_12:
            case Opcode::SUPER_13:
            case Opcode::SUPER_14:
            case Opcode::SUPER_15:
            case Opcode::SUPER_16:
                // Fill in the constant slot with a reference to the superclass.
                constant = (this->getByte(ip + 3) << 8) | this->getByte(ip + 4);
                this->getConstant(constant) = Value(classObj->getSuperclass());
                break;
            case Opcode::CLOSURE:
                // Bind the nested closure too.
                constant = (this->getByte(ip + 1) << 8) | this->getByte(ip + 2);
                this->getConstant(constant).as<ObjFn>()->bindMethodCode(classObj);
                break;
            case Opcode::END:
                return;
            default:
                // Other instructions are unaffected, so just skip over them.
                break;
        }
        ip += 1 + this->getByteCountForArguments(ip);
    }
}

/**********************************************************
 * OBJCLOSURE
 **********************************************************
*/

CRD_CODE ObjClosure::ObjClosure(Environment& env, ObjFn* fn): m_fn(fn) {
    this->init(env, ObjType::CLOSURE, env.getBaseClass(ObjType::FN));
    // Clear the upvalue array. We need to do this in case a GC is triggered
    // after the closure is created but before the upvalue array is populated.
    this->m_upvalues.resize(fn->getNumUpvalues(), nullptr);
}

/**********************************************************
 * OBJFIBER
 **********************************************************
*/

CRD_CODE ObjFiber::ObjFiber(Environment& env, ObjClosure* closure) {
    // Allocate the arrays before the fiber in case it triggers a GC.
    // CallFrame* frames = vm->allocateArray<CallFrame>(ObjFiber::INITIAL_CALL_FRAMES);
    // Add one slot for the unused implicit receiver slot that the compiler
    // assumes all functions have.
    int stackCapacity = closure == nullptr ? ObjFiber::s_INITIAL_STACK_SIZE : powerOf2Ceil(closure->getMaxSlots() + 1);
    this->init(env, ObjType::FIBER, env.getBaseClass(ObjType::FIBER));
    this->m_stack.resize(stackCapacity, Value::Nil());
    this->m_stackTop = this->m_stack.data();
    this->m_stackCapacity = stackCapacity;
    // fiber->frames = frames;
    // fiber->frameCapacity = ObjFiber::INITIAL_CALL_FRAMES;
    // fiber->numFrames = 0;
    this->m_openUpvalues = nullptr;
    this->m_caller = nullptr;
    this->m_error = "";
    this->m_state = FiberState::OTHER;
    if (closure != nullptr) {
        // Initialize the first call frame.
        this->appendCallFrame(closure, this->m_stack.data());
        // The first slot always holds the closure.
        this->m_stackTop[0] = Value(closure);
        this->m_stackTop++;
    }
}

CRD_CODE void ObjFiber::ensureStack(int needed) {
    if (this->m_stackCapacity >= needed) return;
    int capacity = powerOf2Ceil(needed);
    Value* oldStack = this->m_stack.data();
    this->m_stack.resize(capacity, Value::Nil());
    this->m_stackCapacity = capacity;
    // If the reallocation moves the stack, then we need to recalculate every
    // pointer that points into the old stack to into the same relative distance
    // in the new stack. We have to be a little careful about how these are
    // calculated because pointer subtraction is only well-defined within a
    // single array, hence the slightly redundant-looking arithmetic below.
    if (this->m_stack.data() != oldStack) {
        // Stack pointer for each call frame.
        for (CallFrame& frame : this->m_frames) {
            frame.setStack(this->m_stack.data() + (frame.getStack() - oldStack));
        }
        // Open upvalues.
        for (ObjUpvalue* upvalue = this->m_openUpvalues;
            upvalue != nullptr;
            upvalue = upvalue->next()) {
            upvalue->updateValue(this->m_stack.data() + (upvalue->value() - oldStack));
        }
        this->m_stackTop = this->m_stack.data() + (this->m_stackTop - oldStack);
    }
}

CRD_CODE ObjUpvalue* ObjFiber::captureUpvalue(Environment& env, Value* local) {
    // If there are no open upvalues at all, we must need a new one.
    if (this->m_openUpvalues == nullptr) {
        this->m_openUpvalues = env.create<ObjUpvalue>(MemoryTag::OBJ_UPVALUE, env, local);
        return this->m_openUpvalues;
    }
    ObjUpvalue* prevUpvalue = nullptr;
    ObjUpvalue* upvalue = this->m_openUpvalues;
    // Walk towards the bottom of the stack until we find a previously existing
    // upvalue or pass where it should be.
    while (upvalue != nullptr && upvalue->value() > local) {
        prevUpvalue = upvalue;
        upvalue = upvalue->next();
    }
    // Found an existing upvalue for this local.
    if (upvalue != nullptr && upvalue->value() == local) return upvalue;
    // We've walked past this local on the stack, so there must not be an
    // upvalue for it already. Make a new one and link it in in the right
    // place to keep the list sorted.
    ObjUpvalue* createdUpvalue = env.create<ObjUpvalue>(MemoryTag::OBJ_UPVALUE, env, local);
    // The new one is the first one in the list.
    if (prevUpvalue == nullptr) this->m_openUpvalues = createdUpvalue;
    else prevUpvalue->setNext(createdUpvalue);
    createdUpvalue->setNext(upvalue);
    return createdUpvalue;
}

CRD_CODE void ObjFiber::closeUpvalues(Value* last) {
    while (this->m_openUpvalues != nullptr && this->m_openUpvalues->value() >= last) {
        ObjUpvalue* upvalue = this->m_openUpvalues;
        upvalue->close();
        // Remove it from the open upvalue list.
        this->m_openUpvalues = upvalue->next();
    }
}

/**********************************************************
 * OBJCLASS
 **********************************************************
*/

CRD_CODE ObjClass* ObjClass::createSingleClass(Environment& env, int numFields, std::string& name) {
    ObjClass* classObj = env.create<ObjClass>(MemoryTag::OBJ_CLASS);
    classObj->init(env, ObjType::CLASS, nullptr);
    classObj->m_superclass = nullptr;
    classObj->m_numFields = numFields;
    classObj->m_name = name;
    return classObj;
}

CRD_CODE void ObjClass::bindSuperclass(Environment& env, ObjClass* superclass) {
    ASSERT(superclass != nullptr, "Must have superclass.");
    this->m_superclass = superclass;
    // Include the superclass in the total number of fields.
    if (this->m_numFields != -1) {
        this->m_numFields += superclass->m_numFields;
    } else {
        ASSERT(superclass->m_numFields == 0,
            "A foreign class cannot inherit from a class with fields.");
    }
    // Inherit methods from its superclass.
    for (int i = 0; i < superclass->m_methods.size(); i++) {
        this->bindMethod(env, i, superclass->m_methods[i]);
    }
}

CRD_CODE ObjClass* ObjClass::create(Environment& env, ObjClass* superclass, int numFields, std::string& name) {
    // Create the metaclass.
    std::string metaclassName = name + " metaclass";
    ObjClass* metaclass = ObjClass::createSingleClass(env, 0, metaclassName);
    metaclass->classObj = env.getBaseClass(ObjType::CLASS);
    // Make sure the metaclass isn't collected when we allocate the class.
    env.pushRoot((Obj*)metaclass);
    // Metaclasses always inherit Class and do not parallel the non-metaclass
    // hierarchy.
    metaclass->bindSuperclass(env, env.getBaseClass(ObjType::CLASS));
    ObjClass* classObj = ObjClass::createSingleClass(env, numFields, name);
    // Make sure the class isn't collected while the inherited methods are being
    // bound.
    env.pushRoot((Obj*)classObj);
    classObj->classObj = metaclass;
    classObj->bindSuperclass(env, superclass);
    env.popRoot(2);
    return classObj;
}

CRD_CODE void ObjClass::bindMethod(Environment& env, int symbol, Method method) {
    // Make sure the buffer is big enough to contain the symbol's index.
    if (symbol >= this->m_methods.size()) {
        for (int i = this->m_methods.size(); i < symbol+1; i++) this->m_methods.emplace_back();
    }
    this->m_methods[symbol] = method;
}

const int ObjClass::MAX_FIELDS = 255;

/**********************************************************
 * OBJFOREIGN
 **********************************************************
*/

CRD_CODE ObjForeign::ObjForeign(Environment& env, ObjClass* classObj, size_t size) {
    this->init(env, ObjType::FOREIGN, classObj);
    this->m_data.resize(size, 0);
    this->m_destructor = env.findMethodName("<finalize>");
    ASSERT(m_destructor != -1, "Should have defined <finalize> symbol.");
}

CRD_CODE ObjForeign::~ObjForeign() {
    if (m_destructor == -1) return;
    if (m_destructor >= this->classObj->getMethodCount()) return;
    Method& method = this->classObj->getMethod(m_destructor);
    if (method.type == MethodType::NONE) return;
    ASSERT(method.type == MethodType::FOREIGN, "Finalizer should be foreign.");
    FinalizerFn finalizer = (FinalizerFn)method.as.foreign;
    finalizer(this->m_data.data());
}

/**********************************************************
 * OBJINSTANCE
 **********************************************************
*/

CRD_CODE ObjInstance::ObjInstance(Environment& env, ObjClass* classObj) {
    this->init(env, ObjType::INSTANCE, classObj);
    this->m_fields.resize(classObj->getNumFields(), Value::Nil());
}

/**********************************************************
 * OBJLIST
 **********************************************************
*/

CRD_CODE ObjList::ObjList(Environment& env, u32 numElements) {
    this->init(env, ObjType::LIST, env.getBaseClass(ObjType::LIST));
    this->m_elements.reserve(numElements);
}

CRD_CODE void ObjList::insert(Value value, u32 index) {
    this->m_elements.insert(this->m_elements.begin() + index, value);
}

CRD_CODE int ObjList::indexOf(Value value) {
    auto it = std::ranges::find(this->m_elements.begin(), this->m_elements.end(), value);
    if (it != this->m_elements.end()) return std::distance(this->m_elements.begin(), it);
    return -1;
}

CRD_CODE Value ObjList::removeAt(u32 index) {
    Value res = this->m_elements[index];
    this->m_elements.erase(this->m_elements.begin() + index);
    return res;
}

/**********************************************************
 * OBJMAP
 **********************************************************
*/

CRD_CODE ObjMap::ObjMap(Environment& env) {
    this->init(env, ObjType::MAP, env.getBaseClass(ObjType::MAP));
}

static bool findEntry(std::pair<Value, Value>* entries, u32 capacity, Value key, std::pair<Value, Value>** result) {
    if (capacity == 0) return false;
    u32 startIndex = hashValue(key) % capacity;
    u32 index = startIndex;
    // If we pass a tombstone and don't end up finding the key, its entry will
    // be re-used for the insert.
    std::pair<Value, Value>* tombstone = NULL;

    do {
        std::pair<Value, Value>* entry = &entries[index];
        if (entry->first.isUndefined()) {
            // If we found an empty slot, the key is not in the table. If we found a
            // slot that contains a deleted key, we have to keep looking.
            if (entry->second.isFalse()) {
                // We found an empty slot, so we've reached the end of the probe
                // sequence without finding the key. If we passed a tombstone, then
                // that's where we should insert the item, otherwise, put it here at
                // the end of the sequence.
                *result = tombstone != NULL ? tombstone : entry;
                return false;
            }
            else {
                // We found a tombstone. We need to keep looking in case the key is
                // after it, but we'll use this entry as the insertion point if the
                // key ends up not being found.
                if (tombstone == NULL) tombstone = entry;
            }
        }
        else if (entry->first == key) {
            // We found the key.
            *result = entry;
            return true;
        }

        // Try the next slot.
        index = (index + 1) % capacity;
    }
    while (index != startIndex);
    *result = tombstone;
    return false;
}

// Inserts [key] and [value] in the array of [entries] with the given
// [capacity].
// Returns `true` if this is the first time [key] was added to the map.
static bool insertEntry(std::pair<Value, Value>* entries, u32 capacity, Value key, Value value) {
    // Find the entry for this key.
    std::pair<Value, Value>* entry;
    if (findEntry(entries, capacity, key, &entry)) {
        // Already present, so just replace the value.
        entry->second = value;
        return false;
    }
    // Not present, so add it.
    entry->first = key;
    entry->second = value;
    return true;
}

// Updates [map]'s entry array to [capacity].
CRD_CODE void ObjMap::resizeMap(u32 capacity) {
    std::vector<std::pair<Value, Value>> new_map(capacity, std::pair<Value, Value>(Value::Undefined(), Value::False()));
    if (capacity > 0) {
        for(uint32_t i = 0; i < this->m_map.size(); i++) {
            std::pair<Value, Value>* entry = &this->m_map.data()[i];
            // Don't copy empty entries or tombstones.
            if (entry->first.isUndefined()) continue;
            insertEntry(new_map.data(), capacity, entry->first, entry->second);
        }
    }
    this->m_map = new_map;
}

CRD_CODE Value ObjMap::get(Value key) {
    // auto it = this->m_map.find(key);
    // if (it != this->m_map.end()) return it->second;
    // return Value::Undefined();
    std::pair<Value, Value>* entry;
    if (findEntry(this->m_map.data(), this->m_map.size(), key, &entry)) return entry->second;
    return Value::Undefined();
}

CRD_CODE void ObjMap::set(Value key, Value value) {
    // this->m_map[key] = value;
    // If the map is getting too full, make room first.
    if (this->m_count + 1 > this->m_map.size() * ObjMap::s_MAP_LOAD_PERCENT / 100) {
        // Figure out the new hash table size.
        u32 capacity = this->m_map.size() * ObjMap::s_GROW_FACTOR;
        if (capacity < ObjMap::s_MIN_CAPACITY) capacity = ObjMap::s_MIN_CAPACITY;
        this->resizeMap(capacity);
    }
    if (insertEntry(this->m_map.data(), this->m_map.size(), key, value)) this->m_count++;
}

CRD_CODE Value ObjMap::getElementKey(u32 index) const {
    // auto it = this->m_map.begin();
    // for(u32 i = 0; i < index; i++) it++;
    // return it->first;
    return this->m_map[index].first;
}

CRD_CODE Value ObjMap::getElementValue(u32 index) const {
    // auto it = this->m_map.begin();
    // for(u32 i = 0; i < index; i++) it++;
    // return it->second;
    return this->m_map[index].second;
}

CRD_CODE void ObjMap::clear() {
    this->m_map.clear();
    this->m_count = 0;
}

CRD_CODE Value ObjMap::removeKey(Value key) {
    // Value res = this->get(key);
    // if (res.isUndefined()) return Value::Nil();
    // this->m_map.erase(key);
    // return res;
    std::pair<Value, Value>* entry;
    if (!findEntry(this->m_map.data(), this->m_map.size(), key, &entry)) return Value::Nil();
    // Remove the entry from the map. Set this value to true, which marks it as a
    // deleted slot. When searching for a key, we will stop on empty slots, but
    // continue past deleted slots.
    Value value = entry->second;
    entry->first = Value::Undefined();
    entry->second = Value::True();
    this->m_count--;
    // Removed the last item, so free the array.
    if (this->m_count == 0) this->clear();
    else if (this->m_map.size() > ObjMap::s_MIN_CAPACITY && this->m_count < this->m_map.size() / ObjMap::s_GROW_FACTOR * ObjMap::s_MAP_LOAD_PERCENT / 100) {
        u32 capacity = this->m_map.size() / ObjMap::s_GROW_FACTOR;
        if (capacity < ObjMap::s_MIN_CAPACITY) capacity = ObjMap::s_MIN_CAPACITY;
        this->resizeMap(capacity);
    }
    return value;
}

CRD_CODE Value ObjMap::getIterIndex(u32 index) const {
    // return Value((double) index);
    for (; index < this->capacity(); index++) {
        if (!this->getElementKey(index).isUndefined()) return Value((double) index);
    }
    return Value::False();
}

/**********************************************************
 * OBJRANGE
 **********************************************************
*/

CRD_CODE ObjRange::ObjRange(Environment& env, double from, double to, bool isInclusive): m_from(from), m_to(to), m_isInclusive(isInclusive) {
    this->init(env, ObjType::RANGE, env.getBaseClass(ObjType::RANGE));
}

/**********************************************************
 * ENVIRONMENT
 **********************************************************
*/

CRD_CODE Environment::Environment(Configuration& config): m_allocator(config.reallocateFn, config.userData), m_config(config) {
    this->m_reallocateFn = config.reallocateFn;
    this->m_gc = new (static_cast<GarbageCollector*>(this->m_reallocateFn(nullptr, sizeof(GarbageCollector), this->m_config.userData))) GarbageCollector();
    this->m_gc->configure(config.reallocateFn, config.minHeapSize, config.heapGrowthPercent, config.initialHeapSize, config.userData);
    this->m_config.writeFn = config.writeFn ? config.writeFn : defaultWriter;
    this->m_config.errorFn = config.errorFn ? config.errorFn : defaultErrorFn;
    if (config.moduleLoader == nullptr) {
        this->m_config.moduleLoader = this->create<DefaultModuleLoader>(MemoryTag::MODULE_LOADER);
        this->m_allocModuleLoader = true;
    }
    this->m_modules = this->create<ObjMap>(MemoryTag::OBJ_MAP, *this);
    CoreFunctionality core(this);
}

CRD_CODE Environment::~Environment() {
    ASSERT(this->m_methodNames.size() > 0, "VM appears to have already been freed.");
    ASSERT(this->m_tmpRoots.size() == 0, "There are still temporary roots in the VM.");
    // Free all of the GC objects.
    this->m_gc->freeAll(*this);
    this->m_gc->~GarbageCollector();
    this->m_reallocateFn(this->m_gc, 0, this->m_config.userData);
    // Tell the user if they didn't free any handles. We don't want to just free
    // them here because the host app may still have pointers to them that they
    // may try to use. Better to tell them about the bug early.
    ASSERT(this->m_handles == nullptr, "All handles have not been released.");
    if (this->m_allocModuleLoader) this->destroy<DefaultModuleLoader>((DefaultModuleLoader*) this->m_config.moduleLoader, MemoryTag::MODULE_LOADER);
    this->m_methodNames.clear();
    this->m_fibers.clear();
    this->m_modules->clear();
    this->m_allocModuleLoader = false;
    this->m_compiler = nullptr;
    this->m_boolClass = nullptr;
    this->m_classClass = nullptr;
    this->m_fiberClass = nullptr;
    this->m_fnClass = nullptr;
    this->m_listClass = nullptr;
    this->m_mapClass = nullptr;
    this->m_nullClass = nullptr;
    this->m_numClass = nullptr;
    this->m_objectClass = nullptr;
    this->m_rangeClass = nullptr;
    this->m_stringClass = nullptr;
    // this->m_numTempRoots = 0;
    this->m_modules = nullptr;
    this->m_tmpRoots.clear();
}

CRD_CODE void Environment::addObject(Obj* obj) {
    this->m_gc->add(obj);
}

CRD_CODE Obj* Environment::getFirstObject() {
    return this->m_gc->getFirst();
}

CRD_CODE Handle* Environment::makeHandle(Value value) {
    if (value.isObj()) this->pushRoot(value.asObj());
    // Make a handle for it.
    Handle* handle = this->create<Handle>(MemoryTag::HANDLE);
    handle->value = value;
    if (value.isObj()) this->popRoot();
    // Add it to the front of the linked list of handles.
    if (this->m_handles != nullptr) this->m_handles->prev = handle;
    handle->prev = nullptr;
    handle->next = this->m_handles;
    this->m_handles = handle;
    return handle;
}

CRD_CODE void Environment::freeHandle(Handle* handle) {
    // Update the VM's head pointer if we're releasing the first handle.
    if (this->m_handles == handle) this->m_handles = handle->next;
    // Unlink it from the list.
    if (handle->prev != nullptr) handle->prev->next = handle->next;
    if (handle->next != nullptr) handle->next->prev = handle->prev;
    // Clear it out. This isn't strictly necessary since we're going to free it,
    // but it makes for easier debugging.
    handle->prev = nullptr;
    handle->next = nullptr;
    handle->value = Value::Nil();
    this->destroy<Handle>(handle);
}

CRD_CODE LangResult Environment::runSource(std::string module, std::string& source) {
    ObjClosure* closure = this->compileSource(module, source, false, true);
    if (closure == nullptr) return LangResult::COMPILE_ERROR;
    this->pushRoot((Obj*)closure);
    ObjFiber* fiber = this->create<ObjFiber>(MemoryTag::OBJ_FIBER, *this, closure);
    fiber->setState(FiberState::ROOT);
    this->popRoot();  // closure.
    return this->runFiber(fiber);
}

CRD_CODE ObjClosure* Environment::compileSource(std::string module, std::string& source, bool isExpression, bool printErrors) {
    Value nameValue = Value::Nil();
    if (module != "") {
        nameValue = Value(this->create<ObjString>(MemoryTag::OBJ_STRING, *this, module));
        this->pushRoot(nameValue.asObj());
    }
    ObjClosure* closure = this->compileInModule(nameValue, source, isExpression, printErrors);
    if (module != "") this->popRoot();  // nameValue.
    return closure;
}

CRD_CODE LangResult Environment::runFiber(ObjFiber* fiber) {
    Interpreter interpreter(this);
    this->m_fibers.emplace_back(fiber);
    LangResult result = interpreter.runInterpreter(fiber);
    this->m_fibers.pop_back();
    return result;
}

CRD_CODE Value Environment::runFiberReentrant(ObjFiber*& fiber, bool& status, int numArgs) {
    Interpreter interpreter(this);
    fiber->getTopFrame().setEarlyReturn();
    switch (interpreter.runInterpreter(fiber)) {
        case LangResult::EARLY_RETURN: {
            Value returnValue = fiber->popStack();
            fiber->dropStack(numArgs);
            fiber->popFrame();
            return returnValue;
        }
        case LangResult::SUCCESS: {
            // Fiber has been paused or suspended and didn't return.
            fiber = nullptr;
            status = false;
            return Value::Nil();
        }
        case LangResult::RUNTIME_ERROR: {
            status = false;
            return Value::Nil();
        }
        case LangResult::COMPILE_ERROR: UNREACHABLE(); break;
        case LangResult::ERROR_STACK_TRACE: UNREACHABLE(); break;
    }
    UNREACHABLE();
    return Value::Nil();
}

CRD_CODE Value Environment::runMethod(ObjFiber*& fiber, int symbol, bool& status, int numArgs) {
    // The receiver is the first argument.
    Value* args = fiber->getStackTop() - numArgs;
    ObjClass* classObj = this->getClass(args[0]);
    Method* method = nullptr;
    if (symbol >= classObj->getMethodCount() ||
        (method = &classObj->getMethod(symbol))->type == MethodType::NONE) {
        fiber->setError(std::format("{} does not implement '{}'.", classObj->getName(), this->getMethodName(symbol)));
        status = false;
        return Value::Nil();
    }
    Value returnValue = Value::Nil();
    switch (method->type) {
        case MethodType::PRIMITIVE: {
            PrimitiveInterface res(this, fiber);
            res.writeFn = this->getWriter();
            returnValue = method->as.primitive(&res, args);
            if (res.status) {
                fiber->dropStack(numArgs);
                return returnValue;
            }
            else {
                status = false;
                return Value::Nil();
            }
        }
        case MethodType::FUNCTION_CALL: {
            ASSERT(args[0].is<ObjType::CLOSURE>(), "Receiver must be a closure.");
            // We only care about missing arguments, not extras. The "- 1" is because
            // numArgs includes the receiver, the function itself, which we don't want to
            // count.
            if (numArgs - 1 < args[0].as<ObjClosure>()->getArity()) {
                fiber->setError(std::format("Function expects {} argument(s).", args[0].as<ObjClosure>()->getArity()));
                status = false;
                return Value::Nil();
            }
            PrimitiveInterface res(this, fiber);
            res.writeFn = this->getWriter();
            method->as.primitive(&res, args);
            return runFiberReentrant(fiber, status, numArgs);
        }
        case MethodType::FOREIGN: {
            Arguments args = {nullptr, 0};
            MethodHandler handle = {this, &args};
            handle.args->args = fiber->getStackTop() - numArgs;
            method->as.foreign(&handle);
            // Discard the stack slots for the arguments and temporaries but leave one for the result.
            fiber->dropStack(numArgs - 1);
            return fiber->popStack();
        }
        case MethodType::BLOCK:
            fiber->callFunction((ObjClosure*)method->as.closure, numArgs);
            return runFiberReentrant(fiber, status, numArgs);
        case MethodType::NONE: UNREACHABLE(); break;
    }
    UNREACHABLE();
    return Value::Nil();
}

CRD_CODE ObjClosure* Environment::compileInModule(Value name, std::string& source, bool isExpression, bool printErrors) {
    // See if the module has already been loaded.
    ObjModule* module = this->makeModule(name);
    std::string str_name = module->getName() != "" ? module->getName() : "<unknown>";
    Parser p(source.c_str(), printErrors, str_name, this->m_config.errorFn);
    Compiler comp(*this, p);
    ObjFn* fn = comp.compile(module, isExpression);
    if (fn == nullptr) return nullptr;
    // Functions are always wrapped in closures.
    this->pushRoot((Obj*)fn);
    ObjClosure* closure = this->create<ObjClosure>(MemoryTag::OBJ_CLOSURE, *this, fn);
    this->popRoot();  // fn.
    return closure;
}

CRD_CODE ObjModule* Environment::makeModule(Value name) {
    ObjModule* module = this->getModule(name);
    if (module == nullptr) {
        module = this->create<ObjModule>(MemoryTag::OBJ_MODULE, *this, name.as<ObjString>()->value());
        // It's possible for the set below to resize the modules map,
        // and trigger a GC while doing so. When this happens it will collect
        // the module we've just created. Once in the map it is safe.
        this->pushRoot((Obj*)module);
        // Store it in the VM's module registry so we don't load the same module
        // multiple times.
        this->m_modules->set(name, Value(module));
        this->popRoot();
        // Implicitly import the core module.
        ObjModule* coreModule = this->getModule(Value::Nil());
        for (int i = 0; i < coreModule->getVariableCount(); i++) {
            module->defineVariable(*this,
                            coreModule->getVariableName(i).c_str(),
                            coreModule->getVariableName(i).length(),
                            coreModule->getVariable(i), nullptr);
        }
        // Implicitly copy the foreign methods defined in the code module
        module->copyForeignMethods(coreModule);
    }
    return module;
}

CRD_CODE ObjFiber* Environment::createFunctionCall(const char* signature) {
    int signatureLength = (int)strlen(signature);
    int numParams = 0;
    if (signature[signatureLength - 1] == ')') {
        for (int i = signatureLength - 1; i > 0 && signature[i] != '('; i--) {
            if (signature[i] == '_') numParams++;
        }
    }
    // Count subscript arguments.
    if (signature[0] == '[') {
        for (int i = 0; i < signatureLength && signature[i] != ']'; i++) {
            if (signature[i] == '_') numParams++;
        }
    }
    // Add the signatue to the method table.
    int method = this->ensureMethodName(std::string_view(signature, signatureLength));
    // Create a little stub function that assumes the arguments are on the stack
    // and calls the method.
    ObjFn* fn = this->create<ObjFn>(MemoryTag::OBJ_FN, *this, nullptr, numParams + 1);
    // Wrap the function in a closure and then in a handle. Do this here so it
    // doesn't get collected as we fill it in.
    this->pushRoot((Obj*) fn);
    ObjClosure* closure = this->create<ObjClosure>(MemoryTag::OBJ_CLOSURE, *this, fn);
    this->pushRoot((Obj*) closure);
    fn->pushInstruction((u8)Opcode::CALL_0+numParams, 0);
    fn->pushInstruction((u8)(method >> 8) & 0xff, 0);
    fn->pushInstruction((u8)method & 0xff, 0);
    fn->pushInstruction((u8)Opcode::RETURN, 0);
    fn->pushInstruction((u8)Opcode::END, 0);
    fn->setName(std::string(signature, signatureLength));
    ObjFiber* fiber = this->create<ObjFiber>(MemoryTag::OBJ_FIBER, *this, closure);
    this->popRoot(2);
    return fiber;
}

CRD_CODE ObjClass* Environment::setClass(ObjClass* classObj, ObjType type) {
    switch (type) {
        case ObjType::VAL_BOOL: this->m_boolClass = classObj; break;
        case ObjType::CLASS: this->m_classClass = classObj; break;
        case ObjType::FIBER: this->m_fiberClass = classObj; break;
        case ObjType::FN: this->m_fnClass = classObj; break;
        case ObjType::LIST: this->m_listClass = classObj; break;
        case ObjType::MAP: this->m_mapClass = classObj; break;
        case ObjType::VAL_NIL: this->m_nullClass = classObj; break;
        case ObjType::VAL_NUM: this->m_numClass = classObj; break;
        case ObjType::VAL_OBJ: this->m_objectClass = classObj; break;
        case ObjType::RANGE: this->m_rangeClass = classObj; break;
        case ObjType::STRING: this->m_stringClass = classObj; break;
        case ObjType::CLOSURE: UNREACHABLE();
        case ObjType::UPVALUE: UNREACHABLE();
        case ObjType::FOREIGN: UNREACHABLE();
        case ObjType::INSTANCE: UNREACHABLE();
        case ObjType::MODULE: UNREACHABLE();
        default: UNREACHABLE();
    }
    return classObj;
}

CRD_CODE double Environment::collectGarbage() {
    return this->m_gc->collectGarbage(*this);
}

CRD_CODE void Environment::checkCollect(u32 size) {
    this->m_gc->checkCollect(*this);
    this->m_gc->addBytes(size);
}

CRD_CODE void Environment::checkMemoryUsage() {
    this->m_config.writeFn(std::format("Memory usage:\n"));
    for (int i = 0; i < (int) MemoryTag::MAX_TAGS; i++) {
        if (this->m_allocatedObjects[i] > 0) {
            this->m_config.writeFn(std::format("{} objects of type {} allocated.\n", this->m_allocatedObjects[i], MemoryTagNames[i]));
        }
    }
}

} // namespace cardinal

