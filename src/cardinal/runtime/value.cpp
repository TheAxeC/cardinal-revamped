#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstring>

#include "cardinal.h"
#include "value.h"
#include "vm.h"

namespace Cardinal {

static inline bool isLocalName(const char* name) {
    return name[0] >= 'a' && name[0] <= 'z';
}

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

/**********************************************************
 * VALUE
 **********************************************************
*/

#if not NAN_TAGGING

bool Value::operator==(const Value& other) const {
    return ValueUtils::valuesEqual(*this, other);
}

#endif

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
    return hashBits(ValueUtils::doubleToBits(num));
}

// Generates a hash code for [object].
static u32 hashObject(Obj* object) {
    switch (object->type) {
        case ObjType::OBJ_CLASS:
            // Classes just use their name.
            return hashObject((Obj*)((ObjClass*)object)->name);
            // Allow bare (non-closure) functions so that we can use a map to find
            // existing constants in a function's constant table. This is only used
            // internally. Since user code never sees a non-closure function, they
            // cannot use them as map keys.
        case ObjType::OBJ_FN: {
            ObjFn* fn = (ObjFn*)object;
            return hashNumber(fn->arity) ^ hashNumber(fn->code.size());
        }
        case ObjType::OBJ_RANGE: {
            ObjRange* range = (ObjRange*)object;
            return hashNumber(range->from) ^ hashNumber(range->to);
        }
        case ObjType::OBJ_STRING: return ((ObjString*)object)->hash;
        default:
            ASSERT(false, "Only immutable objects can be hashed.");
            return 0;
    }
}

// Generates a hash code for [value], which must be one of the built-in
// immutable types: null, bool, class, num, range, or string.
u32 hashValue(Value value) {
#if NAN_TAGGING
    if (IS_OBJ(value)) return hashObject(AS_OBJ(value));
    // Hash the raw bits of the unboxed value.
    return hashBits(value);
#else
    switch (value.type) {
        case VAL_FALSE: return 0;
        case VAL_NULL: return 1;
        case VAL_NUM: return hashNumber(AS_NUM(value));
        case VAL_TRUE: return 2;
        case VAL_OBJ: return hashObject(AS_OBJ(value));
        default: UNREACHABLE();
    }
    return 0;
#endif
}

CRD_CODE bool ValueUtils::valuesEqual(Value a, Value b) {
    if (ValueUtils::valuesSame(a, b)) return true;
    // If we get here, it's only possible for two heap-allocated immutable objects
    // to be equal.
    if (!IS_OBJ(a) || !IS_OBJ(b)) return false;
    Obj* aObj = AS_OBJ(a);
    Obj* bObj = AS_OBJ(b);
    // Must be the same type.
    if (aObj->type != bObj->type) return false;
    switch (aObj->type) {
        case ObjType::OBJ_RANGE: {
            ObjRange* aRange = (ObjRange*)aObj;
            ObjRange* bRange = (ObjRange*)bObj;
            return aRange->from == bRange->from &&
                aRange->to == bRange->to &&
                aRange->isInclusive == bRange->isInclusive;
        }
        case ObjType::OBJ_STRING: {
            ObjString* aString = (ObjString*)aObj;
            ObjString* bString = (ObjString*)bObj;
            return aString->hash == bString->hash &&
                aString->equalsCString(bString->value, bString->length);
        }
        default:
            // All other types are only equal if they are same, which they aren't if
            // we get here.
            return false;
    }
}

/**********************************************************
 * OBJ
 **********************************************************
*/

CRD_CODE void Obj::init(Interpreter* vm, ObjType type, ObjClass* classObj) {
    this->type = type;
    this->isDark = false;
    this->classObj = classObj;
    vm->gc.add(this);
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

CRD_CODE ObjString* ObjString::allocate(Interpreter* vm, size_t length) {
    ObjString* string = vm->allocateFlex<ObjString, char>(length + 1);
    string->obj.init(vm, ObjType::OBJ_STRING, vm->stringClass);
    string->length = (int)length;
    string->value[length] = '\0';
    return string;
}

// Calculates and stores the hash code for [string].
CRD_CODE void ObjString::hashString() {
    // FNV-1a hash. See: http://www.isthe.com/chongo/tech/comp/fnv/
    u32 hash = 2166136261u;
    // This is O(n) on the length of the string, but we only call this when a new
    // string is created. Since the creation is also O(n) (to copy/initialize all
    // the bytes), we allow this here.
    for (u32 i = 0; i < this->length; i++) {
        hash ^= this->value[i];
        hash *= 16777619;
    }
    this->hash = hash;
}

CRD_CODE Value ObjString::create(Interpreter* vm, const char* text, int length) {
    if (length < 0) length = strlen(text);
    // Allow NULL if the string is empty since byte buffers don't allocate any
    // characters for a zero-length string.
    ASSERT(length == 0 || text != NULL, "Unexpected NULL string.");
    ObjString* string = ObjString::allocate(vm, length);
    // Copy the string (if given one).
    if (length > 0 && text != NULL) memcpy(string->value, text, length);
    string->hashString();
    return OBJ_VAL(string);
}

CRD_CODE Value ObjString::createFromRange(Interpreter* vm, int start, u32 count, int step) {
    u8* from = (u8*)this->value;
    int length = 0;
    for (u32 i = 0; i < count; i++) {
        length += UTF8Coder::decodeNumBytes(from[start + i * step]);
    }
    ObjString* result = ObjString::allocate(vm, length);
    result->value[length] = '\0';
    u8* to = (u8*)result->value;
    for (u32 i = 0; i < count; i++) {
        int index = start + i * step;
        int codePoint = UTF8Coder::decode(from + index, this->length - index);
        if (codePoint != -1) {
            to += UTF8Coder::encode(codePoint, to);
        }
    }
    result->hashString();
    return OBJ_VAL(result);
}

CRD_CODE Value ObjString::createNum(Interpreter* vm, double value) {
    // Edge case: If the value is NaN or infinity, different versions of libc
    // produce different outputs (some will format it signed and some won't). To
    // get reliable output, handle it ourselves.
    if (std::isnan(value)) return CONST_STRING(vm, "nan");
    if (std::isinf(value)) {
        if (value > 0.0) return CONST_STRING(vm, "infinity");
        else return CONST_STRING(vm, "-infinity");
    }
    // This is large enough to hold any double converted to a string using
    // "%.14g". Example:
    //     -1.12345678901234e-1022
    // So we have:
    //  + 1 char for sign
    //  + 1 char for digit
    //  + 1 char for "."
    //  + 14 chars for decimal digits
    //  + 1 char for "e"
    //  + 1 char for "-" or "+"
    //  + 4 chars for exponent
    //  + 1 char for "\0"
    //  = 24
    char buffer[24];
    int length = sprintf(buffer, "%.14g", value);
    return ObjString::create(vm, buffer, length);
}

CRD_CODE Value ObjString::createFromCodePoint(Interpreter* vm, int value) {
    int length = UTF8Coder::encodeNumBytes(value);
    ASSERT(length != 0, "Value out of range.");
    ObjString* string = ObjString::allocate(vm, length);
    UTF8Coder::encode(value, (u8*)string->value);
    string->hashString();
    return OBJ_VAL(string);
}

CRD_CODE Value ObjString::createFromByte(Interpreter* vm, u8 value) {
    int length = 1;
    ObjString* string = ObjString::allocate(vm, length);
    string->value[0] = value;
    string->hashString();
    return OBJ_VAL(string);
}

CRD_CODE Value ObjString::format(Interpreter* vm, const char* format, ...) {
    va_list argList;
    // Calculate the length of the result string. Do this up front so we can
    // create the final string with a single allocation.
    va_start(argList, format);
    size_t totalLength = 0;
    for (const char* c = format; *c != '\0'; c++) {
        switch (*c) {
            case '$':
                totalLength += strlen(va_arg(argList, const char*));
                break;
            case '@':
                totalLength += AS_STRING(va_arg(argList, Value))->length;
                break;
            default:
                // Any other character is interpreted literally.
                totalLength++;
        }
    }
    va_end(argList);
    // Concatenate the string.
    ObjString* result = ObjString::allocate(vm, totalLength);
    va_start(argList, format);
    char* start = result->value;
    for (const char* c = format; *c != '\0'; c++) {
        switch (*c) {
            case '$': {
                const char* string = va_arg(argList, const char*);
                size_t length = strlen(string);
                memcpy(start, string, length);
                start += length;
                break;
            }
            case '@': {
                ObjString* string = AS_STRING(va_arg(argList, Value));
                memcpy(start, string->value, string->length);
                start += string->length;
                break;
            }
            default:
                // Any other character is interpreted literally.
                *start++ = *c;
        }
    }
    va_end(argList);
    result->hashString();
    return OBJ_VAL(result);
}

CRD_CODE Value ObjString::createCodePointAt(Interpreter* vm, u32 index) {
    ASSERT(index < this->length, "Index out of bounds.");
    int codePoint = UTF8Coder::decode((u8*)this->value + index,
                                    this->length - index);
    if (codePoint == -1) {
        // If it isn't a valid UTF-8 sequence, treat it as a single raw byte.
        char bytes[2];
        bytes[0] = this->value[index];
        bytes[1] = '\0';
        return ObjString::create(vm, bytes, 1);
    }
    return ObjString::createFromCodePoint(vm, codePoint);
}

CRD_CODE u32 ObjString::find(ObjString* needle, u32 start) {
    // Edge case: An empty needle is always found.
    if (needle->length == 0) return start;
    // If the needle goes past the haystack it won't be found.
    if (start + needle->length > this->length) return u32_max;
    // If the startIndex is too far it also won't be found.
    if (start >= this->length) return u32_max;
    // Pre-calculate the shift table. For each character (8-bit value), we
    // determine how far the search window can be advanced if that character is
    // the last character in the haystack where we are searching for the needle
    // and the needle doesn't match there.
    u32 shift[u8_max];
    u32 needleEnd = needle->length - 1;
    // By default, we assume the character is not the needle at all. In that case
    // case, if a match fails on that character, we can advance one whole needle
    // width since.
    for (u32 index = 0; index < u8_max; index++) {
        shift[index] = needle->length;
    }
    // Then, for every character in the needle, determine how far it is from the
    // end. If a match fails on that character, we can advance the window such
    // that it the last character in it lines up with the last place we could
    // find it in the needle.
    for (u32 index = 0; index < needleEnd; index++) {
        char c = needle->value[index];
        shift[(u8)c] = needleEnd - index;
    }
    // Slide the needle across the haystack, looking for the first match or
    // stopping if the needle goes off the end.
    char lastChar = needle->value[needleEnd];
    u32 range = this->length - needle->length;
    for (u32 index = start; index <= range;) {
        // Compare the last character in the haystack's window to the last character
        // in the needle. If it matches, see if the whole needle matches.
        char c = this->value[index + needleEnd];
        if (lastChar == c &&
            memcmp(this->value + index, needle->value, needleEnd) == 0) {
            // Found a match.
            return index;
        }
        // Otherwise, slide the needle forward.
        index += shift[(u8)c];
    }
    // Not found.
    return u32_max;
}

/**********************************************************
 * OBJUPVALUE
 **********************************************************
*/

CRD_CODE ObjUpvalue* ObjUpvalue::create(Interpreter* vm, Value* value) {
    ObjUpvalue* upvalue = vm->allocate<ObjUpvalue>();
    // Upvalues are never used as first-class objects, so don't need a class.
    upvalue->obj.init(vm, ObjType::OBJ_UPVALUE, NULL);
    upvalue->value = value;
    upvalue->closed = NULL_VAL;
    upvalue->next = NULL;
    return upvalue;
}

/**********************************************************
 * OBJFOREIGNCLASS
 **********************************************************
*/

CRD_CODE ObjForeignClass* ObjForeignClass::create(Interpreter* vm) {
    ObjForeignClass* cls = new (vm->allocate<ObjForeignClass>()) ObjForeignClass();
    // Upvalues are never used as first-class objects, so don't need a class.
    cls->obj.init(vm, ObjType::OBJ_FOREIGNCLASS, NULL);
    cls->classMethod = {nullptr, nullptr};
    return cls;
}

CRD_CODE ForeignMethodFn ObjForeignClass::getMethod(bool isStatic, int symbol) {
    std::vector<ForeignMethodFn>& buff = (isStatic) ? this->staticMethods : this->methods;
    if (symbol >= buff.size()) return nullptr;
    return buff[symbol];
}

CRD_CODE void ObjForeignClass::addMethod(Interpreter* vm, bool isStatic, int symbol, ForeignMethodFn method) {
    if (isStatic && symbol >= this->staticMethods.size()) 
        for (int i = this->staticMethods.size(); i < symbol+1; i++) this->staticMethods.emplace_back();
    if (!isStatic && symbol >= this->methods.size()) 
        for (int i = this->methods.size(); i < symbol+1; i++) this->methods.emplace_back();
    if (isStatic) this->staticMethods[symbol] = method;
    else this->methods[symbol] = method;
}

/**********************************************************
 * OBJMODULE
 **********************************************************
*/


CRD_CODE int SymbolTable::add(Interpreter* vm, const char* name, u32 length) {
    // ObjString* symbol = AS_STRING(ObjString::create(vm, name, length));
    // vm->pushRoot(&symbol->obj);
    // this->write(vm, symbol);
    this->m_data.push_back(std::string(name, length));
    // vm->popRoot();
    return this->m_data.size() - 1;
}

CRD_CODE int SymbolTable::ensure(Interpreter* vm, const char* name, u32 length) {
    // See if the symbol is already defined.
    int existing = this->find(name, length);
    if (existing != -1) return existing;
    // New symbol, so add it.
    return this->add(vm, name, length);
}

CRD_CODE int SymbolTable::find(const char* name, u32 length) const {
    std::string_view sv(name, length);
    for (int i = 0; i < this->m_data.size(); i++) {
        if (this->m_data[i] == sv) return i;
    }
    return -1;
}

CRD_CODE void SymbolTable::blacken(Interpreter* vm) {
    // for (int i = 0; i < this->m_data.size(); i++) {
    //     vm->gc.grayObj(vm, &this->m_data[i]->obj);
    // }
    // Keep track of how much memory is still in use.
    // vm->gc.addBytes(this->capacity * sizeof(*this->m_data));
}

CRD_CODE ObjModule* ObjModule::create(Interpreter* vm, ObjString* name) {
    ObjModule* module = new (vm->allocate<ObjModule>()) ObjModule();
    // Modules are never used as first-class objects, so don't need a class.
    module->obj.init(vm, ObjType::OBJ_MODULE, NULL);
    vm->pushRoot((Obj*)module);
    module->name = name;
    module->foreignCls = nullptr;
    vm->popRoot();
    return module;
}

CRD_CODE Value ObjModule::findVariable(Interpreter* vm, const char* name) {
    int symbol = this->variableNames.find(name, strlen(name));
    return this->variables[symbol];
}

CRD_CODE int ObjModule::declareVariable(Interpreter* vm, const char* name, size_t length, int line) {
    if (this->variables.size() == ObjModule::MAX_MODULE_VARS) return -2;
    // Implicitly defined variables get a "value" that is the line where the
    // variable is first used. We'll use that later to report an error on the
    // right line.
    this->variables.push_back(NUM_VAL(line));
    return this->variableNames.add(vm, name, length);
}

CRD_CODE int ObjModule::defineVariable(Interpreter* vm, const char* name, size_t length, Value value, int* line) {
    if (this->variables.size() == ObjModule::MAX_MODULE_VARS) return -2;
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    // See if the variable is already explicitly or implicitly declared.
    int symbol = this->variableNames.find(name, length);
    if (symbol == -1) {
        // Brand new variable.
        symbol = this->variableNames.add(vm, name, length);
        this->variables.push_back(value);
    } else if (IS_NUM(this->variables[symbol])) {
        // An implicitly declared variable's value will always be a number.
        // Now we have a real definition.
        if (line) *line = (int)AS_NUM(this->variables[symbol]);
        this->variables[symbol] = value;
        // If this was a localname we want to error if it was
        // referenced before this definition.
        if (isLocalName(name)) symbol = -3;
    } else {
        // Already explicitly declared.
        symbol = -1;
    }
    if (IS_OBJ(value)) vm->popRoot();
    return symbol;
}

CRD_CODE void ObjModule::defineForeignClass(Interpreter* vm, const char* className, 
            ForeignClassMethods methods) {
    ObjForeignClass* foreign = this->ensureForeignClass(vm, className);
    foreign->classMethod = methods;
}

CRD_CODE void ObjModule::defineForeignMethod(Interpreter* vm, const char* className, 
            int symbol, bool isStatic, ForeignMethodFn method) {
    ObjForeignClass* foreign = this->ensureForeignClass(vm, className);
    foreign->addMethod(vm, isStatic, symbol, method);
}

CRD_CODE ObjForeignClass* ObjModule::ensureForeignClass(Interpreter* vm, const char* className) {
    if (this->foreignCls == nullptr) this->foreignCls = ObjMap::create(vm);
    Value name = ObjString::create(vm, className);
    vm->pushRoot(AS_OBJ(name));
    ObjForeignClass* foreign = this->getForeignClass(vm, AS_STRING(name));
    if (foreign != nullptr) return foreign;    
    Value key = OBJ_VAL(ObjForeignClass::create(vm)); 
    vm->pushRoot(AS_OBJ(key));
    this->foreignCls->set(vm, name, key);
    vm->popRoot();
    vm->popRoot();
    return AS_FOREIGNCLASS(key);
}

CRD_CODE ObjForeignClass* ObjModule::getForeignClass(Interpreter* vm, ObjString* className) {
    if (this->foreignCls == nullptr) return nullptr;
    Value res = this->foreignCls->get(OBJ_VAL(className));
    if (!IS_UNDEFINED(res)) return AS_FOREIGNCLASS(res);
    return nullptr;
}

/**********************************************************
 * OBJFN
 **********************************************************
*/

CRD_CODE ObjFn* ObjFn::create(Interpreter* vm, ObjModule* module, int maxSlots) {
    ObjFn* fn = new (vm->allocate<ObjFn>()) ObjFn();
    fn->obj.init(vm, ObjType::OBJ_FN, vm->fnClass);
    fn->module = module;
    fn->maxSlots = maxSlots;
    return fn;
}

CRD_CODE void ObjFn::bindName(Interpreter* vm, const char* name, int length) {
    this->name = std::string(name, length);
}

/**********************************************************
 * OBJCLOSURE
 **********************************************************
*/

CRD_CODE ObjClosure* ObjClosure::create(Interpreter* vm, ObjFn* fn) {
    ObjClosure* closure = vm->allocateFlex<ObjClosure, ObjUpvalue>(fn->numUpvalues);
    closure->obj.init(vm, ObjType::OBJ_CLOSURE, vm->fnClass);
    closure->fn = fn;
    // Clear the upvalue array. We need to do this in case a GC is triggered
    // after the closure is created but before the upvalue array is populated.
    for (int i = 0; i < fn->numUpvalues; i++) closure->upvalues[i] = NULL;
    return closure;
}

/**********************************************************
 * OBJFIBER
 **********************************************************
*/

CRD_CODE ObjFiber* ObjFiber::create(Interpreter* vm, ObjClosure* closure) {
    // Allocate the arrays before the fiber in case it triggers a GC.
    CallFrame* frames = vm->allocateArray<CallFrame>(ObjFiber::INITIAL_CALL_FRAMES);
    // Add one slot for the unused implicit receiver slot that the compiler
    // assumes all functions have.
    int stackCapacity = closure == NULL ? 1
                            : powerOf2Ceil(closure->fn->maxSlots + 1);
    Value* stack = vm->allocateArray<Value>(stackCapacity);
    ObjFiber* fiber = vm->allocate<ObjFiber>();
    fiber->obj.init(vm, ObjType::OBJ_FIBER, vm->fiberClass);
    fiber->stack = stack;
    fiber->stackTop = fiber->stack;
    fiber->stackCapacity = stackCapacity;
    fiber->frames = frames;
    fiber->frameCapacity = ObjFiber::INITIAL_CALL_FRAMES;
    fiber->numFrames = 0;
    fiber->openUpvalues = NULL;
    fiber->caller = NULL;
    fiber->error = NULL_VAL;
    fiber->state = FiberState::FIBER_OTHER;
    if (closure != NULL) {
        // Initialize the first call frame.
        fiber->appendCallFrame(vm, closure, fiber->stack);
        // The first slot always holds the closure.
        fiber->stackTop[0] = OBJ_VAL(closure);
        fiber->stackTop++;
    }
    return fiber;
}

CRD_CODE void ObjFiber::ensureStack(Interpreter* vm, int needed) {
    if (this->stackCapacity >= needed) return;
    int capacity = powerOf2Ceil(needed);
    Value* oldStack = this->stack;
    this->stack = (Value*)vm->reallocate(this->stack,
                                        sizeof(Value) * this->stackCapacity,
                                        sizeof(Value) * capacity);
    this->stackCapacity = capacity;
    // If the reallocation moves the stack, then we need to recalculate every
    // pointer that points into the old stack to into the same relative distance
    // in the new stack. We have to be a little careful about how these are
    // calculated because pointer subtraction is only well-defined within a
    // single array, hence the slightly redundant-looking arithmetic below.
    if (this->stack != oldStack) {
        // Stack pointer for each call frame.
        for (int i = 0; i < this->numFrames; i++) {
            CallFrame* frame = &this->frames[i];
            frame->stackStart = this->stack + (frame->stackStart - oldStack);
        }
        // Open upvalues.
        for (ObjUpvalue* upvalue = this->openUpvalues;
            upvalue != NULL;
            upvalue = upvalue->next) {
            upvalue->value = this->stack + (upvalue->value - oldStack);
        }
        this->stackTop = this->stack + (this->stackTop - oldStack);
    }
}

CRD_CODE ObjUpvalue* ObjFiber::captureUpvalue(Interpreter* vm, Value* local) {
    // If there are no open upvalues at all, we must need a new one.
    if (this->openUpvalues == NULL) {
        this->openUpvalues = ObjUpvalue::create(vm, local);
        return this->openUpvalues;
    }
    ObjUpvalue* prevUpvalue = NULL;
    ObjUpvalue* upvalue = this->openUpvalues;
    // Walk towards the bottom of the stack until we find a previously existing
    // upvalue or pass where it should be.
    while (upvalue != NULL && upvalue->value > local) {
        prevUpvalue = upvalue;
        upvalue = upvalue->next;
    }
    // Found an existing upvalue for this local.
    if (upvalue != NULL && upvalue->value == local) return upvalue;
    // We've walked past this local on the stack, so there must not be an
    // upvalue for it already. Make a new one and link it in in the right
    // place to keep the list sorted.
    ObjUpvalue* createdUpvalue = ObjUpvalue::create(vm, local);
    // The new one is the first one in the list.
    if (prevUpvalue == NULL) this->openUpvalues = createdUpvalue;
    else prevUpvalue->next = createdUpvalue;
    createdUpvalue->next = upvalue;
    return createdUpvalue;
}

CRD_CODE void ObjFiber::closeUpvalues(Value* last) {
    while (this->openUpvalues != NULL && this->openUpvalues->value >= last) {
        ObjUpvalue* upvalue = this->openUpvalues;
        // Move the value into the upvalue itself and point the upvalue to it.
        upvalue->closed = *upvalue->value;
        upvalue->value = &upvalue->closed;
        // Remove it from the open upvalue list.
        this->openUpvalues = upvalue->next;
    }
}

/**********************************************************
 * OBJCLASS
 **********************************************************
*/

CRD_CODE ObjClass* ObjClass::createSingleClass(Interpreter* vm, int numFields, ObjString* name) {
    ObjClass* classObj = vm->allocate<ObjClass>();
    classObj->obj.init(vm, ObjType::OBJ_CLASS, NULL);
    classObj->superclass = NULL;
    classObj->numFields = numFields;
    classObj->name = name;
    vm->pushRoot((Obj*)classObj);
    // classObj->methods.init();
    vm->popRoot();
    return classObj;
}

CRD_CODE void ObjClass::bindSuperclass(Interpreter* vm, ObjClass* superclass) {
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
        this->bindMethod(vm, i, superclass->methods[i]);
    }
}

CRD_CODE ObjClass* ObjClass::create(Interpreter* vm, ObjClass* superclass, int numFields, ObjString* name) {
    // Create the metaclass.
    Value metaclassName = ObjString::format(vm, "@ metaclass", OBJ_VAL(name));
    vm->pushRoot(AS_OBJ(metaclassName));
    ObjClass* metaclass = ObjClass::createSingleClass(vm, 0, AS_STRING(metaclassName));
    metaclass->obj.classObj = vm->classClass;
    vm->popRoot();
    // Make sure the metaclass isn't collected when we allocate the class.
    vm->pushRoot((Obj*)metaclass);
    // Metaclasses always inherit Class and do not parallel the non-metaclass
    // hierarchy.
    metaclass->bindSuperclass(vm, vm->classClass);
    ObjClass* classObj = ObjClass::createSingleClass(vm, numFields, name);
    // Make sure the class isn't collected while the inherited methods are being
    // bound.
    vm->pushRoot((Obj*)classObj);
    classObj->obj.classObj = metaclass;
    classObj->bindSuperclass(vm, superclass);
    vm->popRoot();
    vm->popRoot();
    return classObj;
}

CRD_CODE void ObjClass::bindMethod(Interpreter* vm, int symbol, Method method) {
    // Make sure the buffer is big enough to contain the symbol's index.
    if (symbol >= this->methods.size()) {
        for (int i = this->methods.size(); i < symbol+1; i++) this->methods.emplace_back();
    }
    this->methods[symbol] = method;
}

const int ObjClass::MAX_FIELDS = 255;

/**********************************************************
 * OBJFOREIGN
 **********************************************************
*/

CRD_CODE ObjForeign* ObjForeign::create(Interpreter* vm, ObjClass* classObj, size_t size) {
    ObjForeign* object = vm->allocateFlex<ObjForeign, u8>(size);
    object->obj.init(vm, ObjType::OBJ_FOREIGN, classObj);
    object->size = size;
    // Zero out the bytes.
    memset(object->data, 0, size);
    return object;
}

CRD_CODE void ObjForeign::freeForeign(Interpreter* vm) {
    int symbol = vm->findMethodName("<finalize>");
    ASSERT(symbol != -1, "Should have defined <finalize> symbol.");
    // If there are no finalizers, don't finalize it.
    if (symbol == -1) return;
    // If the class doesn't have a finalizer, bail out.
    ObjClass* classObj = this->obj.classObj;
    if (symbol >= classObj->methods.size()) return;
    Method* method = &classObj->methods[symbol];
    if (method->type == MethodType::METHOD_NONE) return;
    ASSERT(method->type == MethodType::METHOD_FOREIGN, "Finalizer should be foreign.");
    FinalizerFn finalizer = (FinalizerFn)method->as.foreign;
    finalizer(this->data);
}

/**********************************************************
 * OBJINSTANCE
 **********************************************************
*/

CRD_CODE ObjInstance* ObjInstance::create(Interpreter* vm, ObjClass* classObj) {
    ObjInstance* instance = vm->allocateFlex<ObjInstance, Value>(classObj->numFields);
    instance->obj.init(vm, ObjType::OBJ_INSTANCE, classObj);
    // Initialize fields to null.
    for (int i = 0; i < classObj->numFields; i++) instance->fields[i] = NULL_VAL;
    return instance;
}

/**********************************************************
 * OBJLIST
 **********************************************************
*/

CRD_CODE ObjList* ObjList::create(Interpreter* vm, u32 numElements) {
    ObjList* list = new (vm->allocate<ObjList>()) ObjList();
    list->obj.init(vm, ObjType::OBJ_LIST, vm->listClass);
    list->elements.reserve(numElements);
    return list;
}

CRD_CODE void ObjList::insert(Interpreter* vm, Value value, u32 index) {
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    this->elements.insert(this->elements.begin() + index, value);
    if (IS_OBJ(value)) vm->popRoot();
}

CRD_CODE int ObjList::indexOf(Interpreter* vm, Value value) {
    auto it = std::find(this->elements.begin(), this->elements.end(), value);
    if (it != this->elements.end()) {
        return std::distance(this->elements.begin(), it);
    }
    return -1;
}

CRD_CODE Value ObjList::removeAt(Interpreter* vm, u32 index) {
    Value res = this->elements[index];
    this->elements.erase(this->elements.begin() + index);
    return res;
}

/**********************************************************
 * OBJMAP
 **********************************************************
*/

CRD_CODE ObjMap* ObjMap::create(Interpreter* vm) {
    ObjMap* map = new (vm->allocate<ObjMap>()) ObjMap();
    map->obj.init(vm, ObjType::OBJ_MAP, vm->mapClass);
    return map;
}

CRD_CODE Value ObjMap::get(Value key) {
    auto it = this->map.find(key);
    if (it != this->map.end()) {
        return it->second;
    }
    return UNDEFINED_VAL;
}

CRD_CODE void ObjMap::set(Interpreter* vm, Value key, Value value) {
    // this->map.insert_or_assign(key, value);
    this->map[key] = value;
}

CRD_CODE void ObjMap::clear(Interpreter* vm) {
    this->map.clear();
}

CRD_CODE Value ObjMap::removeKey(Interpreter* vm, Value key) {
    Value res = this->get(key);
    if (IS_UNDEFINED(res)) return NULL_VAL;
    this->map.erase(key);
    return res;
}

/**********************************************************
 * OBJRANGE
 **********************************************************
*/

CRD_CODE ObjRange* ObjRange::create(Interpreter* vm, double from, double to, bool isInclusive) {
    ObjRange* range = vm->allocate<ObjRange>();
    range->obj.init(vm, ObjType::OBJ_RANGE, vm->rangeClass);
    range->from = from;
    range->to = to;
    range->isInclusive = isInclusive;
    return range;
}
} // namespace cardinal