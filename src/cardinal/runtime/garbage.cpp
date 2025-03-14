#include "garbage.h"

#include "vm.h"
#include "compiler/compiler.h"

#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
    #include "debug/debug.h"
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

    CRD_CODE void GarbageCollector::checkCollect(Interpreter* vm) {
        if (this->m_bytesAllocated > this->m_nextGC) this->collectGarbage(vm);
    }

    CRD_CODE void GarbageCollector::freeAll(Interpreter* vm) {
        Obj* obj = this->m_first;
        while (obj != nullptr) {
            Obj* next = obj->next;
            this->freeObj(vm, obj);
            obj = next;
        }
        // Free up the GC gray set.
        vm->config.reallocateFn(this->m_gray, 0, vm->config.userData);
    }

    CRD_CODE void GarbageCollector::collectGarbage(Interpreter* vm) {
    #if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
        std::cout << "-- gc --" << std::endl;
        size_t before = this->bytesAllocated;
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
        this->grayRootObjects(vm);
        // Now that we have grayed the roots, do a depth-first search over all of the
        // reachable objects.
        this->blackenObjects(vm);
        // Collect the white objects.
        this->whiteOrFreeObjects(vm);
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
            (unsigned long)this->bytesAllocated,
            (unsigned long)(before - this->bytesAllocated),
            (unsigned long)this->nextGC,
            elapsed * 1000.0
        );
    #endif
    }

    CRD_CODE void GarbageCollector::grayRootObjects(Interpreter* vm) {
        this->grayObj(vm, (Obj*)vm->modules);
        // Temporary roots.
        for (int i = 0; i < vm->numTempRoots; i++) {
            this->grayObj(vm, vm->tempRoots[i]);
        }
        // The current fiber.
        this->grayObj(vm, (Obj*)vm->fiber);
        // The handles.
        for (Handle* handle = vm->handles;
            handle != nullptr;
            handle = handle->next) {
            this->grayValue(vm, handle->value);
        }
        // Any object the compiler is using (if there is one).
        if (vm->compiler != nullptr) this->markCompiler(vm);
        // Method names.
        vm->methodNames.blacken(vm);
    }

    CRD_CODE void GarbageCollector::whiteOrFreeObjects(Interpreter* vm) {
        Obj** obj = &this->m_first;
        while (*obj != nullptr) {
            if (!((*obj)->isDark)) {
                // This object wasn't reached, so remove it from the list and free it.
                Obj* unreached = *obj;
                *obj = unreached->next;
                this->freeObj(vm, unreached);
            } else {
                // This object was reached, so unmark it (for the next GC) and move on to
                // the next.
                (*obj)->isDark = false;
                obj = &(*obj)->next;
            }
        }
    }

    CRD_CODE void GarbageCollector::grayObj(Interpreter* vm, Obj* obj) {
        if (obj == nullptr) return;
        // Stop if the object is already darkened so we don't get stuck in a cycle.
        if (obj->isDark) return;
        // It's been reached.
        obj->isDark = true;
        // Add it to the gray list so it can be recursively explored for
        // more marks later.
        if (this->m_grayCount >= this->m_grayCapacity) {
            this->m_grayCapacity = this->m_grayCount * 2;
            this->m_gray = (Obj**)vm->config.reallocateFn(this->m_gray,
                                                    this->m_grayCapacity * sizeof(Obj*),
                                                    vm->config.userData);
        }
        this->m_gray[this->m_grayCount++] = obj;
    }

    CRD_CODE void GarbageCollector::grayValue(Interpreter* vm, Value value) {
        if (!IS_OBJ(value)) return;
        this->grayObj(vm, AS_OBJ(value));
    }

    CRD_CODE void GarbageCollector::grayBuffer(Interpreter* vm, Buffer<Value>* buffer) {
        for (int i = 0; i < buffer->count; i++) this->grayValue(vm, buffer->data[i]);
    }

    CRD_CODE void GarbageCollector::blackenClass(Interpreter* vm, ObjClass* classObj) {
        // The metaclass.
        this->grayObj(vm, (Obj*)classObj->obj.classObj);
        // The superclass.
        this->grayObj(vm, (Obj*)classObj->superclass);
        // Method function objects.
        for (int i = 0; i < classObj->methods.count; i++) {
            if (classObj->methods.data[i].type == MethodType::METHOD_BLOCK) {
                this->grayObj(vm, (Obj*)classObj->methods.data[i].as.closure);
            }
        }
        this->grayObj(vm, (Obj*)classObj->name);
        if (!IS_NULL(classObj->attributes)) this->grayObj(vm, AS_OBJ(classObj->attributes));
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjClass);
        this->m_bytesAllocated += classObj->methods.capacity * sizeof(Method);
    }

    CRD_CODE void GarbageCollector::blackenClosure(Interpreter* vm, ObjClosure* closure) {
        // Mark the function.
        this->grayObj(vm, (Obj*)closure->fn);
        // Mark the upvalues.
        for (int i = 0; i < closure->fn->numUpvalues; i++) {
            this->grayObj(vm, (Obj*)closure->upvalues[i]);
        }
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjClosure);
        this->m_bytesAllocated += sizeof(ObjUpvalue*) * closure->fn->numUpvalues;
    }

    CRD_CODE void GarbageCollector::blackenFiber(Interpreter* vm, ObjFiber* fiber) {
        // Stack functions.
        for (int i = 0; i < fiber->numFrames; i++) {
            this->grayObj(vm, (Obj*)fiber->frames[i].closure);
        }
        // Stack variables.
        for (Value* slot = fiber->stack; slot < fiber->stackTop; slot++) {
            this->grayValue(vm, *slot);
        }
        // Open upvalues.
        ObjUpvalue* upvalue = fiber->openUpvalues;
        while (upvalue != nullptr) {
            this->grayObj(vm, (Obj*)upvalue);
            upvalue = upvalue->next;
        }
        // The caller.
        this->grayObj(vm, (Obj*)fiber->caller);
        this->grayValue(vm, fiber->error);
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjFiber);
        this->m_bytesAllocated += fiber->frameCapacity * sizeof(CallFrame);
        this->m_bytesAllocated += fiber->stackCapacity * sizeof(Value);
    }

    CRD_CODE void GarbageCollector::blackenFn(Interpreter* vm, ObjFn* fn) {
        // Mark the constants.
        this->grayBuffer(vm, &fn->constants);
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjFn);
        this->m_bytesAllocated += sizeof(u8) * fn->code.capacity;
        this->m_bytesAllocated += sizeof(Value) * fn->constants.capacity;
        // The debug line number buffer.
        this->m_bytesAllocated += sizeof(int) * fn->code.capacity;
    }

    CRD_CODE void GarbageCollector::blackenForeign(Interpreter* vm, ObjForeign* foreign) {
        // Keep track of how much memory the foreign object uses. We can store
        // this in each foreign object, but it will balloon the size. We may not want
        // that much overhead. One option would be to let the foreign class register
        // a C function that returns a size for the object. That way the VM doesn't
        // always have to explicitly store it.
        this->m_bytesAllocated += sizeof(ObjForeign);
        this->m_bytesAllocated += sizeof(u8) * foreign->size;
    }

    CRD_CODE void GarbageCollector::blackenInstance(Interpreter* vm, ObjInstance* instance) {
        this->grayObj(vm, (Obj*)instance->obj.classObj);
        // Mark the fields.
        for (int i = 0; i < instance->obj.classObj->numFields; i++) {
            this->grayValue(vm, instance->fields[i]);
        }
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjInstance);
        this->m_bytesAllocated += sizeof(Value) * instance->obj.classObj->numFields;
    }

    CRD_CODE void GarbageCollector::blackenList(Interpreter* vm, ObjList* list) {
        // Mark the elements.
        this->grayBuffer(vm, &list->elements);
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjList);
        this->m_bytesAllocated += sizeof(Value) * list->elements.capacity;
    }

    CRD_CODE void GarbageCollector::blackenMap(Interpreter* vm, ObjMap* map) {
        // Mark the entries.
        // for (u32 i = 0; i < map->capacity; i++) {
        //     MapEntry* entry = &map->entries[i];
        //     if (IS_UNDEFINED(entry->key)) continue;
        //     this->grayValue(vm, entry->key);
        //     this->grayValue(vm, entry->value);
        // }
        for (auto& pair : map->map) {
            this->grayValue(vm, pair.first);
            this->grayValue(vm, pair.second);
        }
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjMap);
        // this->m_bytesAllocated += sizeof(MapEntry) * map->capacity;
    }

    CRD_CODE void GarbageCollector::blackenModule(Interpreter* vm, ObjModule* module) {
        // Top-level variables.
        for (int i = 0; i < module->variables.count; i++) {
            this->grayValue(vm, module->variables.data[i]);
        }
        module->variableNames.blacken(vm);
        this->grayObj(vm, (Obj*)module->name);
        this->grayObj(vm, (Obj*)module->foreignCls);
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjModule);
    }

    CRD_CODE void GarbageCollector::blackenRange(Interpreter* vm, ObjRange* range) {
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjRange);
    }

    CRD_CODE void GarbageCollector::blackenString(Interpreter* vm, ObjString* string) {
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjString) + string->length + 1;
    }

    CRD_CODE void GarbageCollector::blackenUpvalue(Interpreter* vm, ObjUpvalue* upvalue) {
        // Mark the closed-over object (in case it is closed).
        this->grayValue(vm, upvalue->closed);
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjUpvalue);
    }

    CRD_CODE void GarbageCollector::blackenForeignClass(Interpreter* vm, ObjForeignClass* classObj) {
        // Keep track of how much memory is still in use.
        this->m_bytesAllocated += sizeof(ObjForeignClass);
        this->m_bytesAllocated += sizeof(ForeignMethodFn) * classObj->methods.capacity;
        this->m_bytesAllocated += sizeof(ForeignMethodFn) * classObj->staticMethods.capacity;
    }

    CRD_CODE void GarbageCollector::blackenObject(Interpreter* vm, Obj* obj) {
    #if DEBUG_TRACE_MEMORY
        std::cout << "mark ";
        Debug::dumpValue(OBJ_VAL(obj));
        std::cout << std::format(" @ {}\n", static_cast<void*>(obj));
    #endif
        // Traverse the object's fields.
        switch (obj->type) {
            case ObjType::OBJ_CLASS:
                this->blackenClass(vm, (ObjClass*)obj);
                break;
            case ObjType::OBJ_CLOSURE:
                this->blackenClosure(vm, (ObjClosure*)obj);
                break;
            case ObjType::OBJ_FIBER:
                this->blackenFiber(vm, (ObjFiber*)obj);
                break;
            case ObjType::OBJ_FN:
                this->blackenFn(vm, (ObjFn*)obj);
                break;
            case ObjType::OBJ_FOREIGN:
                this->blackenForeign(vm, (ObjForeign*)obj);
                break;
            case ObjType::OBJ_INSTANCE:
                this->blackenInstance(vm, (ObjInstance*)obj);
                break;
            case ObjType::OBJ_LIST:
                this->blackenList(vm, (ObjList*)obj);
                break;
            case ObjType::OBJ_MAP:
                this->blackenMap(vm, (ObjMap*)obj);
                break;
            case ObjType::OBJ_MODULE:
                this->blackenModule(vm, (ObjModule*)obj);
                break;
            case ObjType::OBJ_RANGE:
                this->blackenRange(vm, (ObjRange*)obj);
                break;
            case ObjType::OBJ_STRING:
                this->blackenString(vm, (ObjString*)obj);
                break;
            case ObjType::OBJ_UPVALUE:
                this->blackenUpvalue(vm, (ObjUpvalue*)obj);
                break;
            case ObjType::OBJ_FOREIGNCLASS:
                this->blackenForeignClass(vm, (ObjForeignClass*)obj);
                break;
        }
    }

    CRD_CODE void GarbageCollector::blackenObjects(Interpreter* vm) {
        while (this->m_grayCount > 0) {
            // Pop an item from the gray stack.
            Obj* obj = this->m_gray[--this->m_grayCount];
            this->blackenObject(vm, obj);
        }
    }

    CRD_CODE void GarbageCollector::freeObj(Interpreter* vm, Obj* obj) {
    #if DEBUG_TRACE_MEMORY
        std::cout << "free ";
        Debug::dumpValue(OBJ_VAL(obj));
        std::cout << std::format(" @ {}\n", static_cast<void*>(obj));
    #endif
        switch (obj->type) {
            case ObjType::OBJ_CLASS:
                ((ObjClass*)obj)->methods.clear(vm);
                break;
            case ObjType::OBJ_FIBER: {
                ObjFiber* fiber = (ObjFiber*)obj;
                vm->deallocate<CallFrame>(fiber->frames);
                vm->deallocate<Value>(fiber->stack);
                break;
            }
            case ObjType::OBJ_FN: {
                ObjFn* fn = (ObjFn*)obj;
                fn->constants.clear(vm);
                fn->code.clear(vm);
                fn->debug->sourceLines.clear(vm);
                vm->deallocate<char>(fn->debug->name);
                vm->deallocate<FnDebug>(fn->debug);
                break;
            }
            case ObjType::OBJ_FOREIGN:
                ((ObjForeign*) obj)->freeForeign(vm);
                break;
            case ObjType::OBJ_LIST:
                ((ObjList*)obj)->elements.clear(vm);
                break;
            case ObjType::OBJ_MAP:
                // vm->deallocate<MapEntry>(((ObjMap*)obj)->entries);
                ((ObjMap*)obj)->map.clear();
                break;
            case ObjType::OBJ_MODULE:
                ((ObjModule*)obj)->variables.clear(vm);
                ((ObjModule*)obj)->variableNames.clear(vm);
                break;
            case ObjType::OBJ_CLOSURE:
            case ObjType::OBJ_INSTANCE:
            case ObjType::OBJ_RANGE:
            case ObjType::OBJ_STRING:
            case ObjType::OBJ_UPVALUE:
            case ObjType::OBJ_FOREIGNCLASS:
                break;
        }
        vm->deallocate<Obj>(obj);
    }

    CRD_CODE void GarbageCollector::markCompiler(Interpreter* vm) {
        CodeGenerator* compiler = vm->compiler;
        // this->grayValue(vm, compiler->parser->current->value);
        // this->grayValue(vm, compiler->parser->previous->value);
        // this->grayValue(vm, compiler->parser->next->value);
        // Walk up the parent chain to mark the outer compilers too. The VM only
        // tracks the innermost one.
        do {
            this->grayObj(vm, (Obj*)compiler->m_fn);
            this->grayObj(vm, (Obj*)compiler->m_constants);
            if (compiler->getEnclosingClass() != NULL) {
                compiler->getEnclosingClass()->fields.blacken(vm);
            }
            compiler = compiler->m_parent;
        } while (compiler != NULL);
    }

} // namespace Cardinal