#pragma once
#include "value.h"

namespace Cardinal {
struct CardinalInterpreter;

struct GarbageCollector {
    // The number of bytes that are known to be currently allocated. Includes all
    // memory that was proven live after the last GC, as well as any new bytes
    // that were allocated since then. Does *not* include bytes for objects that
    // were freed since the last GC.
    u64 bytesAllocated = 0;

    // The number of total allocated bytes that will trigger the next GC.
    u64 nextGC;

    // The first object in the linked list of all currently allocated objects.
    Obj* first = nullptr;

    // The "gray" set for the garbage collector. This is the stack of unprocessed
    // objects while a garbage collection pass is in process.
    Obj** gray;
    int grayCount = 0;
    int grayCapacity = 4;

    // After a collection occurs, the threshold for the next collection is
    // determined based on the number of bytes remaining in use. This allows us
    // to shrink its memory usage automatically after reclaiming a large amount
    // of memory.
    // This can be used to ensure that the heap does not get too small, which can
    // in turn lead to a large number of collections afterwards as the heap grows
    // back to a usable size.
    // If zero, defaults to 1MB.
    u64 minHeapSize;
    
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
    u64 heapGrowthPercent;

    void collectGarbage(CardinalInterpreter* vm);
    // Mark [obj] as reachable and still in use. This should only be called
    // during the sweep phase of a garbage collection.
    void grayObj(CardinalInterpreter* vm, Obj* obj);
    // Mark [value] as reachable and still in use. This should only be called
    // during the sweep phase of a garbage collection.
    void grayValue(CardinalInterpreter* vm, Value value);
    void freeAll(CardinalInterpreter* vm);
    // Reaches all of the heap-allocated objects in use by [compiler] (and all of
    // its parents) so that they are not collected by the GC.
    void markCompiler(CardinalInterpreter* vm);
private:
    void grayRootObjects(CardinalInterpreter* man);
    void whiteOrFreeObjects(CardinalInterpreter* man);

    // Mark the values in [buffer] as reachable and still in use. This should only
    // be called during the sweep phase of a garbage collection.
    void grayBuffer(CardinalInterpreter* vm, Buffer<Value>* buffer);
    // Processes every object in the gray stack until all reachable objects have
    // been marked. After that, all objects are either white (freeable) or black
    // (in use and fully traversed).
    void blackenObjects(CardinalInterpreter* vm);
    // Releases all memory owned by [obj], including [obj] itself.
    void freeObj(CardinalInterpreter* vm, Obj* obj);

    void blackenObject(CardinalInterpreter* vm, Obj* obj);
    void blackenUpvalue(CardinalInterpreter* vm, ObjUpvalue* upvalue);
    void blackenString(CardinalInterpreter* vm, ObjString* string);
    void blackenRange(CardinalInterpreter* vm, ObjRange* range);
    void blackenModule(CardinalInterpreter* vm, ObjModule* module);
    void blackenMap(CardinalInterpreter* vm, ObjMap* map);
    void blackenList(CardinalInterpreter* vm, ObjList* list);
    void blackenInstance(CardinalInterpreter* vm, ObjInstance* instance);
    void blackenForeign(CardinalInterpreter* vm, ObjForeign* foreign);
    void blackenFn(CardinalInterpreter* vm, ObjFn* fn);
    void blackenFiber(CardinalInterpreter* vm, ObjFiber* fiber);
    void blackenClosure(CardinalInterpreter* vm, ObjClosure* closure);
    void blackenClass(CardinalInterpreter* vm, ObjClass* classObj);
    void blackenForeignClass(CardinalInterpreter* vm, ObjForeignClass* classObj);
};
} // namespace Cardinal