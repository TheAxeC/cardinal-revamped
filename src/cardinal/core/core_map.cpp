#include "base.h"

#include "validation.h"

namespace Cardinal {

CRD_CODE primitiveMap mapMetaMethods[] = {
    {"new()", [](PrimitiveInterface* meth, Value* args) -> Value {
        return OBJ_VAL(ObjMap::create(meth->vm));
    }}};

CRD_CODE primitiveMap mapMethods[] = {
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        ObjMap* map = AS_MAP(args[0]);
        Value value = map->get(args[1]);
        if (IS_UNDEFINED(value)) return NULL_VAL;
        return (value);
    }},
    {"[_]=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        AS_MAP(args[0])->set(meth->vm, args[1], args[2]);
        return (args[2]);
    }},
    // Adds an entry to the map and then returns the map itself. This is called by
    // the compiler when compiling map literals instead of using [_]=(_) to
    // minimize stack churn.
    {"addCore_(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        AS_MAP(args[0])->set(meth->vm, args[1], args[2]);
        // Return the map itself.
        return (args[0]);
    }},
    {"clear()", [](PrimitiveInterface* meth, Value* args) -> Value {
        AS_MAP(args[0])->clear(meth->vm);
        return NULL_VAL;
    }},
    {"containsKey(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        return BOOL_VAL(!IS_UNDEFINED(AS_MAP(args[0])->get(args[1])));
    }},
    {"count", [](PrimitiveInterface* meth, Value* args) -> Value {
        return NUM_VAL(AS_MAP(args[0])->map.size());
    }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        if (map->map.size() == 0) return FALSE_VAL;
        // If we're starting the iteration, start at the first used entry.
        u32 index = 0;
        // Otherwise, start one past the last entry we stopped at.
        if (!IS_NULL(args[1])) {
            if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
            if (AS_NUM(args[1]) < 0) return FALSE_VAL;
            index = (u32)AS_NUM(args[1]);
            if (index >= map->map.size()-1) return FALSE_VAL;
            // Advance the iterator.
            index++;
        }
        // auto it = map->map.begin();
        // for(u32 i = 0; i < index; i++) {
        //     it++;
        // }
        // if (it == map->map.end()) return FALSE_VAL;
        return NUM_VAL(index);
        // Find a used entry, if any.
        // for (; index < map->map.size(); index++) {
        //     if (!IS_UNDEFINED(map->map[index].key)) return NUM_VAL(index);
        // }
        // If we get here, walked all of the entries.
        // return FALSE_VAL;
    }},
    {"remove(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        if (!Validation::validateKey(meth, args[1])) return NULL_VAL;
        return (AS_MAP(args[0])->removeKey(meth->vm, args[1]));
    }},
    {"keyIteratorValue_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], map->map.size(), "Iterator");
        if (index == u32_max) return NULL_VAL;
        auto it = map->map.begin();
        for(u32 i = 0; i < index; i++) {
            it++;
        }
        if (IS_UNDEFINED(it->first)) return meth->setError("Invalid map iterator.");
        return it->first;
        // MapEntry* entry = &map->entries[index];
        // if (IS_UNDEFINED(entry->key)) {
        //     return meth->setError("Invalid map iterator.");
        // }
        // return (entry->key);
    }},
    {"valueIteratorValue_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
        ObjMap* map = AS_MAP(args[0]);
        u32 index = Validation::validateIndex(meth, args[1], map->map.size(), "Iterator");
        if (index == u32_max) return NULL_VAL;
        auto it = map->map.begin();
        for(u32 i = 0; i < index; i++) {
            it++;
        }
        if (IS_UNDEFINED(it->first)) return meth->setError("Invalid map iterator.");
        return it->second;
    }}};

CRD_CODE primitiveFuncList mapFuncs = {
    sizeof(mapMethods) / sizeof(mapMethods[0]),
    mapMethods};

CRD_CODE primitiveFuncList mapMetaFuncs = {
    sizeof(mapMetaMethods) / sizeof(mapMetaMethods[0]),
    mapMetaMethods};

CRD_CODE extern void initialize_core_map(CoreInterface* core) {
    core->vm->mapClass = core->setupBaseClass("Map", mapFuncs, mapMetaFuncs, core->empty);
}

} // namespace Cardinal