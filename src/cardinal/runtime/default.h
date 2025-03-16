#pragma once

#include "cardinal.h"
#include "common.h"
#include <string>

namespace Cardinal {

extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _);

extern void defaultWriter(const char* str);

extern void defaultErrorFn(LangResult type, const char* module, int line, const char* message);

class DefaultModuleLoader: public ModuleLoader {
public:
    std::string resolveModule(const char* importer, const char* name);
    std::string loadModule(const char* name, bool& error);
};

enum class MemoryTag {
    UNKNOWN, ///< Unknown memory tag.
    PMR, ///< Memory tag for polymorphic memory resources.

    OBJ_CLASS,
    OBJ_FOREIGNCLASS,
    OBJ_CLOSURE,
    OBJ_FIBER,
    OBJ_FN,
    OBJ_FOREIGN,
    OBJ_INSTANCE,
    OBJ_LIST,
    OBJ_MAP,
    OBJ_MODULE,
    OBJ_RANGE,
    OBJ_STRING,
    OBJ_UPVALUE,

    MAX_TAGS ///< Maximum number of memory tags.
};

/**
 * @brief A class that provides functions for memory management.
 * 
 * Alignment:  ↓ max_align_t        ↓ u64               ↓ max_align_t
 *             ┌─────────────────┬──┬────────────────┬──┬───────────...
 *             │ u64             │░░│ u64            │░░│ T[]
 *             │ alloc size      │░░│ element count  │░░│ data
 *             └─────────────────┴──┴────────────────┴──┴───────────...
 * Offset:     ↑ SIZE_OFFSET        ↑ ELEMENT_OFFSET    ↑ DATA_OFFSET
 */
class Memory {
private:
    u64 m_memUsage = 0; ///< SafeNumeric object to track memory usage.
    u64 m_maxUsage = 0; ///< SafeNumeric object to track maximum memory usage.
    u64 m_taggedAllocations[static_cast<u64>(MemoryTag::MAX_TAGS)]; ///< Array to track tagged allocations.

    u64 m_allocCount = 0; ///< SafeNumeric object to track allocation count.
    u64 m_totalAlloc = 0; ///< SafeNumeric object to track allocation count.
    u64 m_totalRealloc = 0; ///< SafeNumeric object to track allocation count.
    u64 m_totalFree = 0; ///< SafeNumeric object to track allocation count.
    ReallocateFn m_reallocateFn; ///< The reallocate function.

    static constexpr u64 SIZE_OFFSET = 0; ///< The offset of the size.
    static constexpr u64 ELEMENT_OFFSET = ((SIZE_OFFSET + sizeof(u64)) % alignof(u64) == 0) ? (SIZE_OFFSET + sizeof(u64)) : ((SIZE_OFFSET + sizeof(u64)) + alignof(u64) - ((SIZE_OFFSET + sizeof(u64)) % alignof(u64))); ///< The offset of the element count.

    static constexpr u64 DATA_OFFSET = ((ELEMENT_OFFSET + sizeof(u64)) % alignof(max_align_t) == 0) ? (ELEMENT_OFFSET + sizeof(u64)) : ((ELEMENT_OFFSET + sizeof(u64)) + alignof(max_align_t) - ((ELEMENT_OFFSET + sizeof(u64)) % alignof(max_align_t))); ///< The offset of the data.
public:
    void setReallocateFn(ReallocateFn p_reallocate_fn) { this->m_reallocateFn = p_reallocate_fn; }

    void* alloc(u64 size, MemoryTag tag = MemoryTag::UNKNOWN, bool p_pad_align = false);

    void* realloc(void* memory, u64 newSize, MemoryTag tag = MemoryTag::UNKNOWN, bool p_pad_align = false);

    void free(void* memory, MemoryTag tag = MemoryTag::UNKNOWN, bool p_pad_align = false);

    template <class T>
    T* alloc(MemoryTag tag = MemoryTag::UNKNOWN, u32 cnt = 1) {
        return static_cast<T*>(this->alloc(sizeof(T)*cnt, tag, false));
    }

    template <class T, class A>
    T* allocateFlex(u32 count, MemoryTag tag = MemoryTag::UNKNOWN) { return (T*) this->alloc(sizeof(T) + sizeof(A) * count, tag); }

    template <class T, class... Args>
    T* create(MemoryTag tag, const Args&...p_args) { return new (this->alloc<T>(tag)) T(p_args...); }

    template <class T>
    void destroy(T *p_class, MemoryTag tag = MemoryTag::UNKNOWN) {
        p_class->~T();
        this->free(p_class, tag, false);
    }

    // class Memory : public std::pmr::memory_resource {
    // void* do_allocate(std::size_t bytes, std::size_t alignment) { return this->alloc(bytes, MemoryTag::PMR, false); }

    // void do_deallocate(void* p, std::size_t bytes, std::size_t alignment) { this->free(p, MemoryTag::PMR, false); }

    // bool do_is_equal(const std::pmr::memory_resource& other) const noexcept {
    //     if (auto* ptr = dynamic_cast<const Memory*>(&other); ptr != nullptr) return true;
    //     return false;
    // } 
};

} // namespace Cardinal