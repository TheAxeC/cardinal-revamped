#pragma once
#include "value.h"

namespace Cardinal {
struct Interpreter;

struct GarbageCollector {
    // Configures the garbage collector with the given [minHeapSize], [heapGrowthPercent], and [initialHeapSize].
    void configure(ReallocateFn reallocate, u64 minHeapSize, u64 heapGrowthPercent, u64 initialHeapSize, void* userData);

    // Add [obj] to the list of objects managed by the garbage collector.
    void add(Obj* obj);
    void addBytes(u64 bytes);
    void checkCollect(Interpreter* vm);
    Obj* getFirst() { return this->m_first; }

    void collectGarbage(Interpreter* vm);
    // Mark [obj] as reachable and still in use. This should only be called
    // during the sweep phase of a garbage collection.
    void grayObj(Interpreter* vm, Obj* obj);
    void freeAll(Interpreter* vm);

private:
    // Reaches all of the heap-allocated objects in use by [compiler] (and all of
    // its parents) so that they are not collected by the GC.
    void markCompiler(Interpreter* vm);
    // Mark [value] as reachable and still in use. This should only be called
    // during the sweep phase of a garbage collection.
    void grayValue(Interpreter* vm, Value value);
    void grayRootObjects(Interpreter* man);
    void whiteOrFreeObjects(Interpreter* man);

    // Mark the values in [buffer] as reachable and still in use. This should only
    // be called during the sweep phase of a garbage collection.
    void grayBuffer(Interpreter* vm, Buffer<Value>* buffer);
    // Processes every object in the gray stack until all reachable objects have
    // been marked. After that, all objects are either white (freeable) or black
    // (in use and fully traversed).
    void blackenObjects(Interpreter* vm);
    // Releases all memory owned by [obj], including [obj] itself.
    void freeObj(Interpreter* vm, Obj* obj);

    void blackenObject(Interpreter* vm, Obj* obj);
    void blackenUpvalue(Interpreter* vm, ObjUpvalue* upvalue);
    void blackenString(Interpreter* vm, ObjString* string);
    void blackenRange(Interpreter* vm, ObjRange* range);
    void blackenModule(Interpreter* vm, ObjModule* module);
    void blackenMap(Interpreter* vm, ObjMap* map);
    void blackenList(Interpreter* vm, ObjList* list);
    void blackenInstance(Interpreter* vm, ObjInstance* instance);
    void blackenForeign(Interpreter* vm, ObjForeign* foreign);
    void blackenFn(Interpreter* vm, ObjFn* fn);
    void blackenFiber(Interpreter* vm, ObjFiber* fiber);
    void blackenClosure(Interpreter* vm, ObjClosure* closure);
    void blackenClass(Interpreter* vm, ObjClass* classObj);
    void blackenForeignClass(Interpreter* vm, ObjForeignClass* classObj);

    // The number of bytes that are known to be currently allocated. Includes all
    // memory that was proven live after the last GC, as well as any new bytes
    // that were allocated since then. Does *not* include bytes for objects that
    // were freed since the last GC.
    u64 m_bytesAllocated = 0;

    // The number of total allocated bytes that will trigger the next GC.
    u64 m_nextGC;

    // The first object in the linked list of all currently allocated objects.
    Obj* m_first = nullptr;

    // The "gray" set for the garbage collector. This is the stack of unprocessed
    // objects while a garbage collection pass is in process.
    Obj** m_gray;
    int m_grayCount = 0;
    int m_grayCapacity = 4;

    // After a collection occurs, the threshold for the next collection is
    // determined based on the number of bytes remaining in use. This allows us
    // to shrink its memory usage automatically after reclaiming a large amount
    // of memory.
    // This can be used to ensure that the heap does not get too small, which can
    // in turn lead to a large number of collections afterwards as the heap grows
    // back to a usable size.
    // If zero, defaults to 1MB.
    u64 m_minHeapSize;
    
    // We will resize the heap automatically as the number of bytes
    // remaining in use after a collection changes. This number determines the
    // amount of additional memory we will use after a collection, as a
    // percentage of the current heap size.
    // For example, say that this is 50. After a garbage collection, when there
    // are 400 bytes of memory still in use, the next collection will be triggered
    // after a total of 600 bytes are allocated (including the 400 already in
    // use.)
    // Setting this to a smaller number wastes less memory, but triggers more
    // frequent garbage collections.
    // If zero, defaults to 50.
    u64 m_heapGrowthPercent;
};
} // namespace Cardinal