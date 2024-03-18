#pragma once

#include "cardinal.h"
#include "common.h"

namespace Cardinal {
// Reusable data structures and other utility functions.
struct ObjString;

class Utils {
public:
    // Returns the smallest power of two that is equal to or greater than [n].
    // From: http://graphics.stanford.edu/~seander/bithacks.html#RoundUpPowerOf2Float
    static int powerOf2Ceil(int n);
    // Validates that [value] is within `[0, count)`. Also allows
    // negative indices which map backwards from the end. Returns the valid positive
    // index value. If invalid, returns `UINT32_MAX`.
    static u32 validateIndex(u32 count, i64 value);
    // Returns `true` if [name] is a local variable name (starts with a lowercase
    // letter).
    static inline bool isLocalName(const char* name) {
        return name[0] >= 'a' && name[0] <= 'z';
    }
};

// We need buffers of a few different types. To avoid lots of casting between
// void* and back, we'll use the preprocessor as a poor man's generics and let
// it generate a few type-specific ones.
template <class T>
class Buffer {
public:
    T* data;
    int capacity;
    int count;

    void init() {
        this->data = nullptr;
        this->count = 0;
        this->capacity = 0;
    }

    void clear(CardinalInterpreter* vm) {
        cardinalRealloc(vm, this->data, 0, 0);
        this->init();
    }

    void fill(CardinalInterpreter* vm, T data, int count) {
        if (this->capacity < this->count + count) {
            int capacity = Utils::powerOf2Ceil(this->count + count);
            this->data = (T*) cardinalRealloc(vm, this->data, this->capacity * sizeof(T), capacity * sizeof(T));
            this->capacity = capacity;
        }
        for (int i = 0; i < count; i++) {
            this->data[this->count++] = data;
        }
    }

    void write(CardinalInterpreter* vm, T data) {
        this->fill(vm, data, 1);
    }
};

class SymbolTable : public Buffer<ObjString*> {
public:
    // Adds name to the symbol table. Returns the index of it in the table.
    int add(CardinalInterpreter* vm, const char* name, u32 length);
    // Adds name to the symbol table. Returns the index of it in the table. Will
    // use an existing symbol if already present.
    int ensure(CardinalInterpreter* vm, const char* name, u32 length);
    // Looks up name in the symbol table. Returns its index if found or -1 if not.
    int find(const char* name, u32 length) const;
    // blacken the elements in the symbol table.
    void blacken(CardinalInterpreter* vm);
};

class UTF8Coder {
public:
    // Returns the number of bytes needed to encode [value] in UTF-8.
    // Returns 0 if [value] is too large to encode.
    static int encodeNumBytes(int value);
    // Encodes value as a series of bytes in [bytes], which is assumed to be large
    // enough to hold the encoded result.
    // Returns the number of written bytes.
    static int encode(int value, u8* bytes);
    // Decodes the UTF-8 sequence starting at [bytes] (which has max [length]),
    // returning the code point.
    // Returns -1 if the bytes are not a valid UTF-8 sequence.
    static int decode(const u8* bytes, u32 length);
    // Returns the number of bytes in the UTF-8 sequence starting with [byte].
    // If the character at that index is not the beginning of a UTF-8 sequence,
    // returns 0.
    static int decodeNumBytes(u8 byte);
};
}  // namespace Cardinal