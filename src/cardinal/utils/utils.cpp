#include "utils.h"
#include "vm/vm.h"

namespace Cardinal {
CRD_CODE int SymbolTable::add(CardinalInterpreter* vm, const char* name, u32 length) {
    ObjString* symbol = AS_STRING(ObjString::create(vm, name, length));
    vm->pushRoot(&symbol->obj);
    this->write(vm, symbol);
    vm->popRoot();
    return this->count - 1;
}

CRD_CODE int SymbolTable::ensure(CardinalInterpreter* vm, const char* name, u32 length) {
    // See if the symbol is already defined.
    int existing = this->find(name, length);
    if (existing != -1) return existing;
    // New symbol, so add it.
    return this->add(vm, name, length);
}

CRD_CODE int SymbolTable::find(const char* name, u32 length) const {
    for (int i = 0; i < this->count; i++) {
        if (this->data[i]->equalsCString(name, length)) return i;
    }
    return -1;
}

CRD_CODE void SymbolTable::blacken(CardinalInterpreter* vm) {
    for (int i = 0; i < this->count; i++) {
        vm->gc.grayObj(vm, &this->data[i]->obj);
    }
    // Keep track of how much memory is still in use.
    vm->gc.bytesAllocated += this->capacity * sizeof(*this->data);
}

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

CRD_CODE int Utils::powerOf2Ceil(int n) {
    n--;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    n++;
    return n;
}

CRD_CODE u32 Utils::validateIndex(u32 count, i64 value) {
    // Negative indices count from the end.
    if (value < 0) value = count + value;
    // Check bounds.
    if (value >= 0 && value < count) return (u32)value;
    return u32_max;
}
} // namespace Cardinal