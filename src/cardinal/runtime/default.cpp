#include "default.h"
#include "common.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>

namespace Cardinal {

// The behavior of realloc() when the size is 0 is implementation defined. It
// may return a non-NULL pointer which must not be dereferenced but nevertheless
// should be freed. To prevent that, we avoid calling realloc() with a zero
// size.
CRD_CODE extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _) {
    if (newSize == 0) {
        free(ptr);
        return NULL;
    } 
    if (ptr == nullptr) return malloc(newSize);
    return realloc(ptr, newSize);
}

CRD_CODE extern void defaultWriter(std::string& str) {
    std::cout << str.c_str();
}

CRD_CODE extern void defaultErrorFn(LangResult type, std::string module, int line, std::string message) {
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

CRD_CODE std::string DefaultModuleLoader::resolveModule(const char* importer, const char* name) {
    std::filesystem::path importerPath(importer);
    std::filesystem::path dir = importerPath.parent_path();
    // Add the relative import path.
    std::filesystem::path modulePath = dir / name;
    modulePath = modulePath.lexically_normal();
    return modulePath.string();
}

CRD_CODE std::string DefaultModuleLoader::loadModule(const char* module, bool& error) {
    std::filesystem::path filePath(module);
    filePath.replace_extension(FILE_EXTENSION);
    std::ifstream fileStream(filePath);
    if (fileStream) {
        std::stringstream buffer;
        buffer << fileStream.rdbuf();
        return buffer.str();
    } else {
        error = true;
        return "";
    }
}

CRD_CODE void* Memory::alloc(u64 p_bytes, MemoryTag tag, bool p_pad_align) {
	#if DEBUG_TRACE_MEMORY
		bool prepad = true;
	#else
		bool prepad = p_pad_align;
	#endif
		void* mem = this->m_reallocateFn(nullptr, p_bytes + (prepad ? DATA_OFFSET : 0), nullptr);
		this->m_allocCount++;
		this->m_totalAlloc++;
		if (prepad) {
			u8* s8 = (u8* )mem;
			u64 *s = (u64 *)(s8 + SIZE_OFFSET);
			*s = p_bytes;
	#if DEBUG_TRACE_MEMORY
			u64 new_mem_usage = this->m_memUsage += p_bytes;
			this->m_maxUsage = this->m_maxUsage >= new_mem_usage ? this->m_maxUsage : new_mem_usage;
			this->m_taggedAllocations[static_cast<u64>(tag)] += p_bytes;
	#endif
			return s8 + DATA_OFFSET;
		} else {
			return mem;
		}
}

CRD_CODE void* Memory::realloc(void* p_memory, u64 p_bytes, MemoryTag tag, bool p_pad_align) {
    if (p_memory == nullptr) return this->alloc(p_bytes, tag, p_pad_align);
    u8* mem = (u8* )p_memory;
#if DEBUG_TRACE_MEMORY
    bool prepad = true;
#else
    bool prepad = p_pad_align;
#endif
    this->m_totalRealloc++;
    if (prepad) {
        mem -= DATA_OFFSET;
        u64 *s = (u64 *)(mem + SIZE_OFFSET);
#if DEBUG_TRACE_MEMORY
        if (p_bytes > *s) {
            u64 new_mem_usage = this->m_memUsage += p_bytes - *s;
            this->m_taggedAllocations[static_cast<u64>(tag)] += p_bytes - *s;
            this->m_maxUsage = this->m_maxUsage >= new_mem_usage ? this->m_maxUsage : new_mem_usage;
        } else {
            this->m_memUsage -= *s - p_bytes;
            this->m_taggedAllocations[static_cast<u64>(tag)] -= *s - p_bytes;
        }
#endif
        if (p_bytes == 0) {
            this->m_reallocateFn(mem, 0, nullptr);
            return nullptr;
        } else {
            *s = p_bytes;
            mem = (u8*) this->m_reallocateFn(mem, p_bytes+ DATA_OFFSET, nullptr);
            s = (u64 *)(mem + SIZE_OFFSET);
            *s = p_bytes;
            return mem + DATA_OFFSET;
        }
    } else {
        mem = (u8*) this->m_reallocateFn(mem, p_bytes, nullptr);
        return mem;
    }
}

CRD_CODE void Memory::free(void* p_ptr, MemoryTag tag, bool p_pad_align) {
    u8* mem = (u8* )p_ptr;
#if DEBUG_TRACE_MEMORY
    bool prepad = true;
#else
    bool prepad = p_pad_align;
#endif
    this->m_allocCount--;
    this->m_totalFree++;
    if (prepad) {
        mem -= DATA_OFFSET;
#if DEBUG_TRACE_MEMORY
        u64 *s = (u64 *)(mem + SIZE_OFFSET);
        this->m_memUsage -= *s;
        this->m_taggedAllocations[static_cast<u64>(tag)] -= *s;
#endif
        this->m_reallocateFn(mem, 0, nullptr);
    } else {
        this->m_reallocateFn(mem, 0, nullptr);
    }
}

} // namespace Cardinal