#include "garbage.h"

#include "compiler/compiler.h"

#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
    #include "utils/debug.h"
    #include <iostream>
#endif

namespace Cardinal {

CRD_CODE void GarbageCollector::configure(ReallocateFn reallocate, u64 minHeapSize, u64 heapGrowthPercent, u64 initialHeapSize, void* userData) {
    this->m_gray = (Obj**)reallocate(NULL, this->m_grayCapacity * sizeof(Obj*), userData);
    this->m_minHeapSize = minHeapSize;
    this->m_heapGrowthPercent = heapGrowthPercent;
    this->m_nextGC = initialHeapSize;
}

CRD_CODE void GarbageCollector::add(Obj* obj) {
    // Add the object to the list of all objects.
    obj->next = this->m_first;
    this->m_first = obj;
}

CRD_CODE void GarbageCollector::addBytes(u64 bytes) {
    this->m_bytesAllocated += bytes;
}

CRD_CODE void GarbageCollector::checkCollect(Environment& env) {
    if (this->m_bytesAllocated > this->m_nextGC) this->collectGarbage(env);
}

CRD_CODE void GarbageCollector::freeAll(Environment& env) {
    Obj* obj = this->m_first;
    while (obj != nullptr) {
        Obj* next = obj->next;
        this->freeObj(env, obj);
        obj = next;
    }
    // Free up the GC gray set.
    env.m_config.reallocateFn(this->m_gray, 0, env.m_config.userData);
}

CRD_CODE void GarbageCollector::collectGarbage(Environment& env) {
#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
    std::cout << "-- gc --" << std::endl;
    size_t before = this->m_bytesAllocated;
    double startTime = (double)clock() / CLOCKS_PER_SEC;
#endif
    // Mark all reachable objects.
    // Reset this. As we mark objects, their size will be counted again so that
    // we can track how much memory is in use without needing to know the size
    // of each *freed* object.
    // This is important because when freeing an unmarked object, we don't always
    // know how much memory it is using. For example, when freeing an instance,
    // we need to know its class to know how big it is, but its class may have
    // already been freed.
    this->m_bytesAllocated = 0;
    this->grayRootObjects(env);
    // Now that we have grayed the roots, do a depth-first search over all of the
    // reachable objects.
    this->blackenObjects(env);
    // Collect the white objects.
    this->whiteOrFreeObjects(env);
    // Calculate the next gc point, this is the current allocation plus
    // a configured percentage of the current allocation.
    this->m_nextGC = this->m_bytesAllocated + ((this->m_bytesAllocated * this->m_heapGrowthPercent) / 100);
    if (this->m_nextGC < this->m_minHeapSize) this->m_nextGC = this->m_minHeapSize;

#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
    double elapsed = ((double)clock() / CLOCKS_PER_SEC) - startTime;
    // Explicit cast because size_t has different sizes on 32-bit and 64-bit and
    // we need a consistent type for the format string.
    std::cout << std::format(
        "GC {} before, {} after ({} collected), next at {}. Took {:.3f}ms.\n",
        (unsigned long)before,
        (unsigned long)this->m_bytesAllocated,
        (unsigned long)(before - this->m_bytesAllocated),
        (unsigned long)this->m_bytesAllocated,
        elapsed * 1000.0
    );
#endif
}

CRD_CODE void GarbageCollector::grayRootObjects(Environment& env) {
    this->grayObj(env, (Obj*)env.m_modules);
    // Temporary roots.
    for (int i = 0; i < env.m_numTempRoots; i++) {
        this->grayObj(env, env.m_tempRoots[i]);
    }
    // The current fiber.
    for(auto& fiber : env.m_fibers) {
        this->grayObj(env, (Obj*)fiber);
    }
    // The handles.
    for (Handle* handle = env.m_handles;
        handle != nullptr;
        handle = handle->next) {
        this->grayValue(env, handle->value);
    }
    // Any object the compiler is using (if there is one).
    if (env.m_compiler != nullptr) this->markCompiler(env);
}

CRD_CODE void GarbageCollector::whiteOrFreeObjects(Environment& env) {
    Obj** obj = &this->m_first;
    while (*obj != nullptr) {
        if (!((*obj)->isDark)) {
            // This object wasn't reached, so remove it from the list and free it.
            Obj* unreached = *obj;
            *obj = unreached->next;
            this->freeObj(env, unreached);
        } else {
            // This object was reached, so unmark it (for the next GC) and move on to
            // the next.
            (*obj)->isDark = false;
            obj = &(*obj)->next;
        }
    }
}

CRD_CODE void GarbageCollector::grayObj(Environment& env, Obj* obj) {
    if (obj == nullptr) return;
    // Stop if the object is already darkened so we don't get stuck in a cycle.
    if (obj->isDark) return;
    // It's been reached.
    obj->isDark = true;
    // Add it to the gray list so it can be recursively explored for
    // more marks later.
    if (this->m_grayCount >= this->m_grayCapacity) {
        this->m_grayCapacity = this->m_grayCount * 2;
        this->m_gray = (Obj**)env.m_config.reallocateFn(this->m_gray,
                                                this->m_grayCapacity * sizeof(Obj*),
                                                env.m_config.userData);
    }
    this->m_gray[this->m_grayCount++] = obj;
}

CRD_CODE void GarbageCollector::grayValue(Environment& env, Value value) {
    if (!IS_OBJ(value)) return;
    this->grayObj(env, AS_OBJ(value));
}

CRD_CODE void GarbageCollector::blackenClass(Environment& env, ObjClass* classObj) {
    // The metaclass.
    this->grayObj(env, (Obj*)classObj->classObj);
    // The superclass.
    this->grayObj(env, (Obj*)classObj->m_superclass);
    // Method function objects.
    for (auto& method : classObj->m_methods) {
        if (method.type == MethodType::METHOD_BLOCK) {
            this->grayObj(env, (Obj*)method.as.closure);
        }
    }
    this->m_bytesAllocated += sizeof(ObjClass);
}

CRD_CODE void GarbageCollector::blackenClosure(Environment& env, ObjClosure* closure) {
    this->grayObj(env, (Obj*)closure->m_fn);
    for (int i = 0; i < closure->m_fn->m_numUpvalues; i++) this->grayObj(env, (Obj*)closure->m_upvalues[i]);
    this->m_bytesAllocated += sizeof(ObjClosure);
}

CRD_CODE void GarbageCollector::blackenFiber(Environment& env, ObjFiber* fiber) {
    // Stack functions.
    for(CallFrame& frame : fiber->m_frames) {
        this->grayObj(env, (Obj*)frame.closure);
    }
    // Stack variables.
    for (Value* slot = fiber->getStack(); slot < fiber->getStackTop(); slot++) {
        this->grayValue(env, *slot);
    }
    // Open upvalues.
    ObjUpvalue* upvalue = fiber->m_openUpvalues;
    while (upvalue != nullptr) {
        this->grayObj(env, (Obj*)upvalue);
        upvalue = upvalue->next();
    }
    // The caller.
    this->grayObj(env, (Obj*)fiber->m_caller);
    // Keep track of how much memory is still in use.
    this->m_bytesAllocated += sizeof(ObjFiber);
    this->m_bytesAllocated += fiber->m_stackCapacity * sizeof(Value);
}

CRD_CODE void GarbageCollector::blackenFn(Environment& env, ObjFn* fn) {
    for(auto& constant : fn->m_constants) this->grayValue(env, constant);
    this->m_bytesAllocated += sizeof(ObjFn);
}

CRD_CODE void GarbageCollector::blackenForeign(Environment& env, ObjForeign* foreign) {
    this->m_bytesAllocated += sizeof(ObjForeign);
}

CRD_CODE void GarbageCollector::blackenInstance(Environment& env, ObjInstance* instance) {
    this->grayObj(env, (Obj*)instance->classObj);
    for(auto& value : instance->m_fields) this->grayValue(env, value);
    this->m_bytesAllocated += sizeof(ObjInstance);
}

CRD_CODE void GarbageCollector::blackenList(Environment& env, ObjList* list) {
    for (auto& element : list->m_elements) this->grayValue(env, element);
    this->m_bytesAllocated += sizeof(ObjList);
}

CRD_CODE void GarbageCollector::blackenMap(Environment& env, ObjMap* map) {
    for (auto& pair : map->m_map) {
        this->grayValue(env, pair.first);
        this->grayValue(env, pair.second);
    }
    this->m_bytesAllocated += sizeof(ObjMap);
}

CRD_CODE void GarbageCollector::blackenModule(Environment& env, ObjModule* module) {
    for(auto& name : module->m_variables) this->grayValue(env, name);
    this->m_bytesAllocated += sizeof(ObjModule);
}

CRD_CODE void GarbageCollector::blackenRange(Environment& env, ObjRange* range) {
    this->m_bytesAllocated += sizeof(ObjRange);
}

CRD_CODE void GarbageCollector::blackenString(Environment& env, ObjString* string) {
    this->m_bytesAllocated += sizeof(ObjString);
}

CRD_CODE void GarbageCollector::blackenUpvalue(Environment& env, ObjUpvalue* upvalue) {
    this->grayValue(env, upvalue->closed());
    this->m_bytesAllocated += sizeof(ObjUpvalue);
}

CRD_CODE void GarbageCollector::blackenObject(Environment& env, Obj* obj) {
    switch (obj->type) {
        case ObjType::OBJ_CLASS: this->blackenClass(env, (ObjClass*)obj); break;
        case ObjType::OBJ_CLOSURE: this->blackenClosure(env, (ObjClosure*)obj); break;
        case ObjType::OBJ_FIBER: this->blackenFiber(env, (ObjFiber*)obj); break;
        case ObjType::OBJ_FN: this->blackenFn(env, (ObjFn*)obj); break;
        case ObjType::OBJ_FOREIGN: this->blackenForeign(env, (ObjForeign*)obj); break;
        case ObjType::OBJ_INSTANCE: this->blackenInstance(env, (ObjInstance*)obj); break;
        case ObjType::OBJ_LIST: this->blackenList(env, (ObjList*)obj); break;
        case ObjType::OBJ_MAP: this->blackenMap(env, (ObjMap*)obj); break;
        case ObjType::OBJ_MODULE: this->blackenModule(env, (ObjModule*)obj); break;
        case ObjType::OBJ_RANGE: this->blackenRange(env, (ObjRange*)obj); break;
        case ObjType::OBJ_STRING: this->blackenString(env, (ObjString*)obj); break;
        case ObjType::OBJ_UPVALUE: this->blackenUpvalue(env, (ObjUpvalue*)obj); break;
        case ObjType::VAL_BOOL:
        case ObjType::VAL_NULL:
        case ObjType::VAL_NUM:
        case ObjType::VAL_OBJ:
        default:
            // This should never happen.
            UNREACHABLE();
            break;
    }
}

CRD_CODE void GarbageCollector::blackenObjects(Environment& env) {
    while (this->m_grayCount > 0) {
        // Pop an item from the gray stack.
        Obj* obj = this->m_gray[--this->m_grayCount];
        this->blackenObject(env, obj);
    }
}

CRD_CODE void GarbageCollector::freeObj(Environment& env, Obj* obj) {
#if DEBUG_TRACE_MEMORY
    std::cout << "free ";
    Debug::dumpValue(OBJ_VAL(obj));
    std::cout << std::format(" @ {}\n", static_cast<void*>(obj));
#endif
    switch (obj->type) {
        case ObjType::OBJ_CLASS: env.destroy<ObjClass>((ObjClass*)obj, MemoryTag::OBJ_CLASS); break;
        case ObjType::OBJ_FIBER: env.destroy<ObjFiber>((ObjFiber*)obj, MemoryTag::OBJ_FIBER); break;
        case ObjType::OBJ_FN: env.destroy<ObjFn>((ObjFn*)obj, MemoryTag::OBJ_FN); break;
        case ObjType::OBJ_FOREIGN: env.destroy<ObjForeign>((ObjForeign*)obj, MemoryTag::OBJ_FOREIGN); break;
        case ObjType::OBJ_LIST: env.destroy<ObjList>((ObjList*)obj, MemoryTag::OBJ_LIST); break;
        case ObjType::OBJ_MAP: env.destroy<ObjMap>((ObjMap*)obj, MemoryTag::OBJ_MAP); break;
        case ObjType::OBJ_MODULE: env.destroy<ObjModule>((ObjModule*)obj, MemoryTag::OBJ_MODULE); break;
        case ObjType::OBJ_CLOSURE: env.destroy<ObjClosure>((ObjClosure*)obj, MemoryTag::OBJ_CLOSURE); break;
        case ObjType::OBJ_INSTANCE: env.destroy<ObjInstance>((ObjInstance*)obj, MemoryTag::OBJ_INSTANCE); break;
        case ObjType::OBJ_RANGE: env.destroy<ObjRange>((ObjRange*)obj, MemoryTag::OBJ_RANGE); break;
        case ObjType::OBJ_STRING: env.destroy<ObjString>((ObjString*)obj, MemoryTag::OBJ_STRING); break;
        case ObjType::OBJ_UPVALUE: env.destroy<ObjUpvalue>((ObjUpvalue*)obj, MemoryTag::OBJ_UPVALUE); break;
        case ObjType::VAL_BOOL:
        case ObjType::VAL_NULL:
        case ObjType::VAL_NUM:
        case ObjType::VAL_OBJ:
        default:
            // This should never happen.
            UNREACHABLE();
            break;
    }
}

CRD_CODE void GarbageCollector::markCompiler(Environment& env) {
    CodeGenerator* compiler = env.m_compiler;
    do {
        this->grayObj(env, (Obj*)compiler->m_fn);
        this->grayObj(env, (Obj*)compiler->m_constants);
        compiler = compiler->m_parent;
    } while (compiler != NULL);
}

} // namespace Cardinal