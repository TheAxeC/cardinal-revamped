#include "garbage.h"

#include "vm/vm.h"
#include "compiler/compiler.h"

#if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
    #include "utils/debug.h"
    #include <cstdio>
    #include <ctime>
#endif

namespace Cardinal {

    CRD_CODE void GarbageCollector::freeAll(CardinalInterpreter* vm) {
        Obj* obj = this->first;
        while (obj != nullptr) {
            Obj* next = obj->next;
            this->freeObj(vm, obj);
            obj = next;
        }
        // Free up the GC gray set.
        vm->config.reallocateFn(this->gray, 0, vm->config.userData);
    }

    CRD_CODE void GarbageCollector::collectGarbage(CardinalInterpreter* vm) {
    #if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
        printf("-- gc --\n");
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
        this->bytesAllocated = 0;
        this->grayRootObjects(vm);
        // Now that we have grayed the roots, do a depth-first search over all of the
        // reachable objects.
        this->blackenObjects(vm);
        // Collect the white objects.
        this->whiteOrFreeObjects(vm);
        // Calculate the next gc point, this is the current allocation plus
        // a configured percentage of the current allocation.
        this->nextGC = this->bytesAllocated + ((this->bytesAllocated * this->heapGrowthPercent) / 100);
        if (this->nextGC < this->minHeapSize) this->nextGC = this->minHeapSize;

    #if DEBUG_TRACE_MEMORY || DEBUG_TRACE_GC
        double elapsed = ((double)clock() / CLOCKS_PER_SEC) - startTime;
        // Explicit cast because size_t has different sizes on 32-bit and 64-bit and
        // we need a consistent type for the format string.
        printf("GC %lu before, %lu after (%lu collected), next at %lu. Took %.3fms.\n",
            (unsigned long)before,
            (unsigned long)this->bytesAllocated,
            (unsigned long)(before - this->bytesAllocated),
            (unsigned long)this->nextGC,
            elapsed * 1000.0);
    #endif
    }

    CRD_CODE void GarbageCollector::grayRootObjects(CardinalInterpreter* vm) {
        this->grayObj(vm, (Obj*)vm->modules);
        // Temporary roots.
        for (int i = 0; i < vm->numTempRoots; i++) {
            this->grayObj(vm, vm->tempRoots[i]);
        }
        // The current fiber.
        this->grayObj(vm, (Obj*)vm->fiber);
        // The handles.
        for (CardinalHandle* handle = vm->handles;
            handle != nullptr;
            handle = handle->next) {
            this->grayValue(vm, handle->value);
        }
        // Any object the compiler is using (if there is one).
        if (vm->compiler != nullptr) this->markCompiler(vm);
        // Method names.
        vm->methodNames.blacken(vm);
    }

    CRD_CODE void GarbageCollector::whiteOrFreeObjects(CardinalInterpreter* vm) {
        Obj** obj = &this->first;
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

    CRD_CODE void GarbageCollector::grayObj(CardinalInterpreter* vm, Obj* obj) {
        if (obj == nullptr) return;
        // Stop if the object is already darkened so we don't get stuck in a cycle.
        if (obj->isDark) return;
        // It's been reached.
        obj->isDark = true;
        // Add it to the gray list so it can be recursively explored for
        // more marks later.
        if (this->grayCount >= this->grayCapacity) {
            this->grayCapacity = this->grayCount * 2;
            this->gray = (Obj**)vm->config.reallocateFn(this->gray,
                                                    this->grayCapacity * sizeof(Obj*),
                                                    vm->config.userData);
        }
        this->gray[this->grayCount++] = obj;
    }

    CRD_CODE void GarbageCollector::grayValue(CardinalInterpreter* vm, Value value) {
        if (!IS_OBJ(value)) return;
        this->grayObj(vm, AS_OBJ(value));
    }

    CRD_CODE void GarbageCollector::grayBuffer(CardinalInterpreter* vm, Buffer<Value>* buffer) {
        for (int i = 0; i < buffer->count; i++) this->grayValue(vm, buffer->data[i]);
    }

    CRD_CODE void GarbageCollector::blackenClass(CardinalInterpreter* vm, ObjClass* classObj) {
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
        this->bytesAllocated += sizeof(ObjClass);
        this->bytesAllocated += classObj->methods.capacity * sizeof(Method);
    }

    CRD_CODE void GarbageCollector::blackenClosure(CardinalInterpreter* vm, ObjClosure* closure) {
        // Mark the function.
        this->grayObj(vm, (Obj*)closure->fn);
        // Mark the upvalues.
        for (int i = 0; i < closure->fn->numUpvalues; i++) {
            this->grayObj(vm, (Obj*)closure->upvalues[i]);
        }
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjClosure);
        this->bytesAllocated += sizeof(ObjUpvalue*) * closure->fn->numUpvalues;
    }

    CRD_CODE void GarbageCollector::blackenFiber(CardinalInterpreter* vm, ObjFiber* fiber) {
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
        this->bytesAllocated += sizeof(ObjFiber);
        this->bytesAllocated += fiber->frameCapacity * sizeof(CallFrame);
        this->bytesAllocated += fiber->stackCapacity * sizeof(Value);
    }

    CRD_CODE void GarbageCollector::blackenFn(CardinalInterpreter* vm, ObjFn* fn) {
        // Mark the constants.
        this->grayBuffer(vm, &fn->constants);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjFn);
        this->bytesAllocated += sizeof(u8) * fn->code.capacity;
        this->bytesAllocated += sizeof(Value) * fn->constants.capacity;
        // The debug line number buffer.
        this->bytesAllocated += sizeof(int) * fn->code.capacity;
    }

    CRD_CODE void GarbageCollector::blackenForeign(CardinalInterpreter* vm, ObjForeign* foreign) {
        // Keep track of how much memory the foreign object uses. We can store
        // this in each foreign object, but it will balloon the size. We may not want
        // that much overhead. One option would be to let the foreign class register
        // a C function that returns a size for the object. That way the VM doesn't
        // always have to explicitly store it.
        this->bytesAllocated += sizeof(ObjForeign);
        this->bytesAllocated += sizeof(u8) * foreign->size;
    }

    CRD_CODE void GarbageCollector::blackenInstance(CardinalInterpreter* vm, ObjInstance* instance) {
        this->grayObj(vm, (Obj*)instance->obj.classObj);
        // Mark the fields.
        for (int i = 0; i < instance->obj.classObj->numFields; i++) {
            this->grayValue(vm, instance->fields[i]);
        }
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjInstance);
        this->bytesAllocated += sizeof(Value) * instance->obj.classObj->numFields;
    }

    CRD_CODE void GarbageCollector::blackenList(CardinalInterpreter* vm, ObjList* list) {
        // Mark the elements.
        this->grayBuffer(vm, &list->elements);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjList);
        this->bytesAllocated += sizeof(Value) * list->elements.capacity;
    }

    CRD_CODE void GarbageCollector::blackenMap(CardinalInterpreter* vm, ObjMap* map) {
        // Mark the entries.
        for (u32 i = 0; i < map->capacity; i++) {
            MapEntry* entry = &map->entries[i];
            if (IS_UNDEFINED(entry->key)) continue;
            this->grayValue(vm, entry->key);
            this->grayValue(vm, entry->value);
        }
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjMap);
        this->bytesAllocated += sizeof(MapEntry) * map->capacity;
    }

    CRD_CODE void GarbageCollector::blackenModule(CardinalInterpreter* vm, ObjModule* module) {
        // Top-level variables.
        for (int i = 0; i < module->variables.count; i++) {
            this->grayValue(vm, module->variables.data[i]);
        }
        module->variableNames.blacken(vm);
        this->grayObj(vm, (Obj*)module->name);
        this->grayObj(vm, (Obj*)module->foreignCls);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjModule);
    }

    CRD_CODE void GarbageCollector::blackenRange(CardinalInterpreter* vm, ObjRange* range) {
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjRange);
    }

    CRD_CODE void GarbageCollector::blackenString(CardinalInterpreter* vm, ObjString* string) {
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjString) + string->length + 1;
    }

    CRD_CODE void GarbageCollector::blackenUpvalue(CardinalInterpreter* vm, ObjUpvalue* upvalue) {
        // Mark the closed-over object (in case it is closed).
        this->grayValue(vm, upvalue->closed);
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjUpvalue);
    }

    CRD_CODE void GarbageCollector::blackenForeignClass(CardinalInterpreter* vm, ObjForeignClass* classObj) {
        // Keep track of how much memory is still in use.
        this->bytesAllocated += sizeof(ObjForeignClass);
        this->bytesAllocated += sizeof(CardinalForeignMethodFn) * classObj->methods.capacity;
        this->bytesAllocated += sizeof(CardinalForeignMethodFn) * classObj->staticMethods.capacity;
    }

    CRD_CODE void GarbageCollector::blackenObject(CardinalInterpreter* vm, Obj* obj) {
    #if DEBUG_TRACE_MEMORY
        printf("mark ");
        Debug::dumpValue(OBJ_VAL(obj));
        printf(" @ %p\n", obj);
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

    CRD_CODE void GarbageCollector::blackenObjects(CardinalInterpreter* vm) {
        while (this->grayCount > 0) {
            // Pop an item from the gray stack.
            Obj* obj = this->gray[--this->grayCount];
            this->blackenObject(vm, obj);
        }
    }

    CRD_CODE void GarbageCollector::freeObj(CardinalInterpreter* vm, Obj* obj) {
    #if DEBUG_TRACE_MEMORY
        printf("free ");
        Debug::dumpValue(OBJ_VAL(obj));
        printf(" @ %p\n", obj);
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
                vm->deallocate<FnDebug>(fn->debug);
                vm->deallocate<char>(fn->debug->name);
                break;
            }
            case ObjType::OBJ_FOREIGN:
                ((ObjForeign*) obj)->freeForeign(vm);
                break;
            case ObjType::OBJ_LIST:
                ((ObjList*)obj)->elements.clear(vm);
                break;
            case ObjType::OBJ_MAP:
                vm->deallocate<MapEntry>(((ObjMap*)obj)->entries);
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

    CRD_CODE void GarbageCollector::markCompiler(CardinalInterpreter* vm) {
        Compiler* compiler = vm->compiler;
        this->grayValue(vm, compiler->parser->current->value);
        this->grayValue(vm, compiler->parser->previous->value);
        this->grayValue(vm, compiler->parser->next->value);
        // Walk up the parent chain to mark the outer compilers too. The VM only
        // tracks the innermost one.
        do {
            this->grayObj(vm, (Obj*)compiler->emit.fn);
            this->grayObj(vm, (Obj*)compiler->emit.constants);
            this->grayObj(vm, (Obj*)compiler->attributes);
            if (compiler->enclosingClass != NULL) {
                compiler->enclosingClass->fields.blacken(vm);
                if (compiler->enclosingClass->methodAttributes != NULL) {
                    this->grayObj(vm, (Obj*)compiler->enclosingClass->methodAttributes);
                }
                if (compiler->enclosingClass->classAttributes != NULL) {
                    this->grayObj(vm, (Obj*)compiler->enclosingClass->classAttributes);
                }
            }
            compiler = compiler->parent;
        } while (compiler != NULL);
    }

} // namespace Cardinal