#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstring>

#include "cardinal.h"
#include "value.h"
#include "vm/vm.h"

namespace Cardinal {
/**********************************************************
 * VALUE
 **********************************************************
*/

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
            return hashNumber(fn->arity) ^ hashNumber(fn->code.count);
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
static u32 hashValue(Value value) {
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

CRD_CODE void Obj::init(CardinalInterpreter* vm, ObjType type, ObjClass* classObj) {
    this->type = type;
    this->isDark = false;
    this->classObj = classObj;
    this->next = vm->gc.first;
    vm->gc.first = this;
}

/**********************************************************
 * OBJSTRING
 **********************************************************
*/

CRD_CODE ObjString* ObjString::allocate(CardinalInterpreter* vm, size_t length) {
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

CRD_CODE Value ObjString::create(CardinalInterpreter* vm, const char* text, int length) {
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

CRD_CODE Value ObjString::createFromRange(CardinalInterpreter* vm, int start, u32 count, int step) {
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

CRD_CODE Value ObjString::createNum(CardinalInterpreter* vm, double value) {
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

CRD_CODE Value ObjString::createFromCodePoint(CardinalInterpreter* vm, int value) {
    int length = UTF8Coder::encodeNumBytes(value);
    ASSERT(length != 0, "Value out of range.");
    ObjString* string = ObjString::allocate(vm, length);
    UTF8Coder::encode(value, (u8*)string->value);
    string->hashString();
    return OBJ_VAL(string);
}

CRD_CODE Value ObjString::createFromByte(CardinalInterpreter* vm, u8 value) {
    int length = 1;
    ObjString* string = ObjString::allocate(vm, length);
    string->value[0] = value;
    string->hashString();
    return OBJ_VAL(string);
}

CRD_CODE Value ObjString::format(CardinalInterpreter* vm, const char* format, ...) {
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

CRD_CODE Value ObjString::createCodePointAt(CardinalInterpreter* vm, u32 index) {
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

CRD_CODE ObjUpvalue* ObjUpvalue::create(CardinalInterpreter* vm, Value* value) {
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

CRD_CODE ObjForeignClass* ObjForeignClass::create(CardinalInterpreter* vm) {
    ObjForeignClass* cls = vm->allocate<ObjForeignClass>();
    // Upvalues are never used as first-class objects, so don't need a class.
    cls->obj.init(vm, ObjType::OBJ_FOREIGNCLASS, NULL);
    cls->classMethod = {nullptr, nullptr};
    cls->methods.init();
    cls->staticMethods.init();
    return cls;
}

CRD_CODE CardinalForeignMethodFn ObjForeignClass::getMethod(bool isStatic, int symbol) {
    Buffer<CardinalForeignMethodFn>* buff = (isStatic) ? &this->staticMethods : &this->methods;
    if (symbol >= buff->count) return nullptr;
    return buff->data[symbol];
}

CRD_CODE void ObjForeignClass::addMethod(CardinalInterpreter* vm, bool isStatic, int symbol, CardinalForeignMethodFn method) {
    if (isStatic && symbol >= this->staticMethods.count) 
        this->staticMethods.fill(vm, nullptr, symbol - this->staticMethods.count + 1);
    if (!isStatic && symbol >= this->methods.count) 
        this->methods.fill(vm, nullptr, symbol - this->methods.count + 1);
    if (isStatic) this->staticMethods.data[symbol] = method;
    else this->methods.data[symbol] = method;
}

/**********************************************************
 * OBJMODULE
 **********************************************************
*/

CRD_CODE ObjModule* ObjModule::create(CardinalInterpreter* vm, ObjString* name) {
    ObjModule* module = vm->allocate<ObjModule>();
    // Modules are never used as first-class objects, so don't need a class.
    module->obj.init(vm, ObjType::OBJ_MODULE, NULL);
    vm->pushRoot((Obj*)module);
    module->variables.init();
    module->variableNames.init();
    module->name = name;
    module->foreignCls = nullptr;
    vm->popRoot();
    return module;
}

CRD_CODE Value ObjModule::findVariable(CardinalInterpreter* vm, const char* name) {
    int symbol = this->variableNames.find(name, strlen(name));
    return this->variables.data[symbol];
}

CRD_CODE int ObjModule::declareVariable(CardinalInterpreter* vm, const char* name, size_t length, int line) {
    if (this->variables.count == ObjModule::MAX_MODULE_VARS) return -2;
    // Implicitly defined variables get a "value" that is the line where the
    // variable is first used. We'll use that later to report an error on the
    // right line.
    this->variables.write(vm, NUM_VAL(line));
    return this->variableNames.add(vm, name, length);
}

CRD_CODE int ObjModule::defineVariable(CardinalInterpreter* vm, const char* name, size_t length, Value value, int* line) {
    if (this->variables.count == ObjModule::MAX_MODULE_VARS) return -2;
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    // See if the variable is already explicitly or implicitly declared.
    int symbol = this->variableNames.find(name, length);
    if (symbol == -1) {
        // Brand new variable.
        symbol = this->variableNames.add(vm, name, length);
        this->variables.write(vm, value);
    } else if (IS_NUM(this->variables.data[symbol])) {
        // An implicitly declared variable's value will always be a number.
        // Now we have a real definition.
        if (line) *line = (int)AS_NUM(this->variables.data[symbol]);
        this->variables.data[symbol] = value;
        // If this was a localname we want to error if it was
        // referenced before this definition.
        if (Utils::isLocalName(name)) symbol = -3;
    } else {
        // Already explicitly declared.
        symbol = -1;
    }
    if (IS_OBJ(value)) vm->popRoot();
    return symbol;
}

CRD_CODE void ObjModule::defineForeignClass(CardinalInterpreter* vm, const char* className, 
            CardinalForeignClassMethods methods) {
    ObjForeignClass* foreign = this->ensureForeignClass(vm, className);
    foreign->classMethod = methods;
}

CRD_CODE void ObjModule::defineForeignMethod(CardinalInterpreter* vm, const char* className, 
            int symbol, bool isStatic, CardinalForeignMethodFn method) {
    ObjForeignClass* foreign = this->ensureForeignClass(vm, className);
    foreign->addMethod(vm, isStatic, symbol, method);
}

CRD_CODE ObjForeignClass* ObjModule::ensureForeignClass(CardinalInterpreter* vm, const char* className) {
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

CRD_CODE ObjForeignClass* ObjModule::getForeignClass(CardinalInterpreter* vm, ObjString* className) {
    if (this->foreignCls == nullptr) return nullptr;
    Value res = this->foreignCls->get(OBJ_VAL(className));
    if (!IS_UNDEFINED(res)) return AS_FOREIGNCLASS(res);
    return nullptr;
}

/**********************************************************
 * OBJFN
 **********************************************************
*/

CRD_CODE ObjFn* ObjFn::create(CardinalInterpreter* vm, ObjModule* module, int maxSlots) {
    FnDebug* debug = vm->allocate<FnDebug>();
    debug->name = NULL;
    debug->sourceLines.init();
    ObjFn* fn = vm->allocate<ObjFn>();
    fn->obj.init(vm, ObjType::OBJ_FN, vm->fnClass);
    fn->constants.init();
    fn->code.init();
    fn->module = module;
    fn->maxSlots = maxSlots;
    fn->numUpvalues = 0;
    fn->arity = 0;
    fn->debug = debug;
    return fn;
}

CRD_CODE void ObjFn::bindName(CardinalInterpreter* vm, const char* name, int length) {
    this->debug->name = vm->allocateArray<char>(length + 1);
    memcpy(this->debug->name, name, length);
    this->debug->name[length] = '\0';
}

/**********************************************************
 * OBJCLOSURE
 **********************************************************
*/

CRD_CODE ObjClosure* ObjClosure::create(CardinalInterpreter* vm, ObjFn* fn) {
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

CRD_CODE ObjFiber* ObjFiber::create(CardinalInterpreter* vm, ObjClosure* closure) {
    // Allocate the arrays before the fiber in case it triggers a GC.
    CallFrame* frames = vm->allocateArray<CallFrame>(ObjFiber::INITIAL_CALL_FRAMES);
    // Add one slot for the unused implicit receiver slot that the compiler
    // assumes all functions have.
    int stackCapacity = closure == NULL ? 1
                            : Utils::powerOf2Ceil(closure->fn->maxSlots + 1);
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

CRD_CODE void ObjFiber::ensureStack(CardinalInterpreter* vm, int needed) {
    if (this->stackCapacity >= needed) return;
    int capacity = Utils::powerOf2Ceil(needed);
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

CRD_CODE ObjUpvalue* ObjFiber::captureUpvalue(CardinalInterpreter* vm, Value* local) {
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

CRD_CODE ObjClass* ObjClass::createSingleClass(CardinalInterpreter* vm, int numFields, ObjString* name) {
    ObjClass* classObj = vm->allocate<ObjClass>();
    classObj->obj.init(vm, ObjType::OBJ_CLASS, NULL);
    classObj->superclass = NULL;
    classObj->numFields = numFields;
    classObj->name = name;
    classObj->attributes = NULL_VAL;
    vm->pushRoot((Obj*)classObj);
    classObj->methods.init();
    vm->popRoot();
    return classObj;
}

CRD_CODE void ObjClass::bindSuperclass(CardinalInterpreter* vm, ObjClass* superclass) {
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
    for (int i = 0; i < superclass->methods.count; i++) {
        this->bindMethod(vm, i, superclass->methods.data[i]);
    }
}

CRD_CODE ObjClass* ObjClass::create(CardinalInterpreter* vm, ObjClass* superclass, int numFields, ObjString* name) {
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

CRD_CODE void ObjClass::bindMethod(CardinalInterpreter* vm, int symbol, Method method) {
    // Make sure the buffer is big enough to contain the symbol's index.
    if (symbol >= this->methods.count) {
        this->methods.fill(vm, Method(), symbol - this->methods.count + 1);
    }
    this->methods.data[symbol] = method;
}

const int ObjClass::MAX_FIELDS = 255;

/**********************************************************
 * OBJFOREIGN
 **********************************************************
*/

CRD_CODE ObjForeign* ObjForeign::create(CardinalInterpreter* vm, ObjClass* classObj, size_t size) {
    ObjForeign* object = vm->allocateFlex<ObjForeign, u8>(size);
    object->obj.init(vm, ObjType::OBJ_FOREIGN, classObj);
    object->size = size;
    // Zero out the bytes.
    memset(object->data, 0, size);
    return object;
}

CRD_CODE void ObjForeign::freeForeign(CardinalInterpreter* vm) {
    int symbol = vm->methodNames.find("<finalize>", 10);
    ASSERT(symbol != -1, "Should have defined <finalize> symbol.");
    // If there are no finalizers, don't finalize it.
    if (symbol == -1) return;
    // If the class doesn't have a finalizer, bail out.
    ObjClass* classObj = this->obj.classObj;
    if (symbol >= classObj->methods.count) return;
    Method* method = &classObj->methods.data[symbol];
    if (method->type == MethodType::METHOD_NONE) return;
    ASSERT(method->type == MethodType::METHOD_FOREIGN, "Finalizer should be foreign.");
    CardinalFinalizerFn finalizer = (CardinalFinalizerFn)method->as.foreign;
    finalizer(this->data);
}

/**********************************************************
 * OBJINSTANCE
 **********************************************************
*/

CRD_CODE ObjInstance* ObjInstance::create(CardinalInterpreter* vm, ObjClass* classObj) {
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

CRD_CODE ObjList* ObjList::create(CardinalInterpreter* vm, u32 numElements) {
    // Allocate this before the list object in case it triggers a GC which would
    // free the list.
    Value* elements = NULL;
    if (numElements > 0) {
        elements = vm->allocateArray<Value>(numElements);
    }
    ObjList* list = vm->allocate<ObjList>();
    list->obj.init(vm, ObjType::OBJ_LIST, vm->listClass);
    list->elements.capacity = numElements;
    list->elements.count = numElements;
    list->elements.data = elements;
    return list;
}

CRD_CODE void ObjList::insert(CardinalInterpreter* vm, Value value, u32 index) {
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    // Add a slot at the end of the list.
    this->elements.write(vm, NULL_VAL);
    if (IS_OBJ(value)) vm->popRoot();
    // Shift the existing elements down.
    for (u32 i = this->elements.count - 1; i > index; i--) {
        this->elements.data[i] = this->elements.data[i - 1];
    }
    // Store the new element.
    this->elements.data[index] = value;
}

CRD_CODE int ObjList::indexOf(CardinalInterpreter* vm, Value value) {
    int count = this->elements.count;
    for (int i = 0; i < count; i++) {
        Value item = this->elements.data[i];
        if (ValueUtils::valuesEqual(item, value)) return i;
    }
    return -1;
}

CRD_CODE Value ObjList::removeAt(CardinalInterpreter* vm, u32 index) {
    Value removed = this->elements.data[index];
    if (IS_OBJ(removed)) vm->pushRoot(AS_OBJ(removed));
    // Shift items up.
    for (int i = index; i < this->elements.count - 1; i++) {
        this->elements.data[i] = this->elements.data[i + 1];
    }
    // If we have too much excess capacity, shrink it.
    if (this->elements.capacity / ObjList::GROW_FACTOR >= this->elements.count) {
        this->elements.data = (Value*)vm->reallocate(this->elements.data,
                                                    sizeof(Value) * this->elements.capacity,
                                                    sizeof(Value) * (this->elements.capacity / ObjList::GROW_FACTOR));
        this->elements.capacity /= ObjList::GROW_FACTOR;
    }
    if (IS_OBJ(removed)) vm->popRoot();
    this->elements.count--;
    return removed;
}

/**********************************************************
 * OBJMAP
 **********************************************************
*/

CRD_CODE ObjMap* ObjMap::create(CardinalInterpreter* vm) {
    ObjMap* map = vm->allocate<ObjMap>();
    map->obj.init(vm, ObjType::OBJ_MAP, vm->mapClass);
    map->capacity = 0;
    map->count = 0;
    map->entries = nullptr;
    return map;
}

CRD_CODE bool ObjMap::findEntry(Value key, MapEntry** result) {
    // If there is no entry array (an empty map), we definitely won't find it.
    if (this->capacity == 0) return false;
    // Figure out where to insert it in the table. Use open addressing and
    // basic linear probing.
    u32 startIndex = hashValue(key) % this->capacity;
    u32 index = startIndex;
    // If we pass a tombstone and don't end up finding the key, its entry will
    // be re-used for the insert.
    MapEntry* tombstone = NULL;
    // Walk the probe sequence until we've tried every slot.
    do {
        MapEntry* entry = &this->entries[index];
        if (IS_UNDEFINED(entry->key)) {
            // If we found an empty slot, the key is not in the table. If we found a
            // slot that contains a deleted key, we have to keep looking.
            if (IS_FALSE(entry->value)) {
                // We found an empty slot, so we've reached the end of the probe
                // sequence without finding the key. If we passed a tombstone, then
                // that's where we should insert the item, otherwise, put it here at
                // the end of the sequence.
                *result = tombstone != NULL ? tombstone : entry;
                return false;
            } else {
                // We found a tombstone. We need to keep looking in case the key is
                // after it, but we'll use this entry as the insertion point if the
                // key ends up not being found.
                if (tombstone == NULL) tombstone = entry;
            }
        } else if (ValueUtils::valuesEqual(entry->key, key)) {
            // We found the key.
            *result = entry;
            return true;
        }
        // Try the next slot.
        index = (index + 1) % this->capacity;
    } while (index != startIndex);
    // If we get here, the table is full of tombstones. Return the first one we
    // found.
    ASSERT(tombstone != NULL, "Map should have tombstones or empty entries.");
    *result = tombstone;
    return false;
}

CRD_CODE bool ObjMap::insertEntry(Value key, Value value) {
    ASSERT(this->entries != NULL, "Should ensure capacity before inserting.");
    MapEntry* entry;
    if (this->findEntry(key, &entry)) {
        // Already present, so just replace the value.
        entry->value = value;
        return false;
    } else {
        entry->key = key;
        entry->value = value;
        return true;
    }
}

CRD_CODE void ObjMap::resizeMap(CardinalInterpreter* vm, u32 capacity) {
    // Create the new empty hash table.
    MapEntry* entries = vm->allocateArray<MapEntry>(capacity);
    for (u32 i = 0; i < capacity; i++) {
        entries[i].key = UNDEFINED_VAL;
        entries[i].value = FALSE_VAL;
    }
    // Re-add the existing entries.
    MapEntry* oldentries = this->entries;
    u32 oldcapacity = this->capacity;
    this->entries = entries;
    this->capacity = capacity;
    if (oldcapacity > 0) {
        for (u32 i = 0; i < oldcapacity; i++) {
            MapEntry* entry = &oldentries[i];
            // Don't copy empty entries or tombstones.
            if (IS_UNDEFINED(entry->key)) continue;
            this->insertEntry(entry->key, entry->value);
        }
    }
    // Replace the array.
    vm->deallocate<MapEntry>(oldentries);
}

CRD_CODE Value ObjMap::get(Value key) {
    MapEntry* entry;
    if (this->findEntry(key, &entry)) return entry->value;
    return UNDEFINED_VAL;
}

CRD_CODE void ObjMap::set(CardinalInterpreter* vm, Value key, Value value) {
    // If the map is getting too full, make room first.
    if (this->count + 1 > this->capacity * ObjMap::MAP_LOAD_PERCENT / 100) {
        // Figure out the new hash table size.
        u32 capacity = this->capacity * ObjMap::GROW_FACTOR;
        if (capacity < ObjMap::MIN_CAPACITY) capacity = ObjMap::MIN_CAPACITY;
        this->resizeMap(vm, capacity);
    }
    // A new key was added.
    if (this->insertEntry(key, value)) this->count++;
}

CRD_CODE void ObjMap::clear(CardinalInterpreter* vm) {
    vm->deallocate<MapEntry>(this->entries);
    this->entries = NULL;
    this->capacity = 0;
    this->count = 0;
}

CRD_CODE Value ObjMap::removeKey(CardinalInterpreter* vm, Value key) {
    MapEntry* entry;
    if (!this->findEntry(key, &entry)) return NULL_VAL;
    // Remove the entry from the map. Set this value to true, which marks it as a
    // deleted slot. When searching for a key, we will stop on empty slots, but
    // continue past deleted slots.
    Value value = entry->value;
    entry->key = UNDEFINED_VAL;
    entry->value = TRUE_VAL;
    if (IS_OBJ(value)) vm->pushRoot(AS_OBJ(value));
    this->count--;
    // Removed the last item, so free the array.
    if (this->count == 0) this->clear(vm);
    else if (this->capacity > ObjMap::MIN_CAPACITY &&
            this->count < this->capacity / ObjMap::GROW_FACTOR * ObjMap::MAP_LOAD_PERCENT / 100) {
        u32 capacity = this->capacity / ObjMap::GROW_FACTOR;
        if (capacity < ObjMap::MIN_CAPACITY) capacity = ObjMap::MIN_CAPACITY;
        // The map is getting empty, so shrink the entry array back down.
        this->resizeMap(vm, capacity);
    }
    if (IS_OBJ(value)) vm->popRoot();
    return value;
}

/**********************************************************
 * OBJRANGE
 **********************************************************
*/

CRD_CODE ObjRange* ObjRange::create(CardinalInterpreter* vm, double from, double to, bool isInclusive) {
    ObjRange* range = vm->allocate<ObjRange>();
    range->obj.init(vm, ObjType::OBJ_RANGE, vm->rangeClass);
    range->from = from;
    range->to = to;
    range->isInclusive = isInclusive;
    return range;
}
} // namespace cardinal