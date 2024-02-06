#include "base.h"

#include "validation.h"

primitiveMap listMetaMethods[] = {
    // Creates a new list of size args[1], with all elements initialized to args[2].
    {"filled(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         if (!Validation::validateInt(meth, args[1], "Size")) return NULL_VAL;
         if (AS_NUM(args[1]) < 0) return meth->setError("Size cannot be negative.");
         u32 size = (u32)AS_NUM(args[1]);
         ObjList* list = ObjList::create(meth->vm, size);
         for (u32 i = 0; i < size; i++) {
             list->elements.data[i] = args[2];
         }
         return OBJ_VAL(list);
     }},
    {"new()", [](PrimitiveInterface* meth, Value* args) -> Value {
         return OBJ_VAL(ObjList::create(meth->vm, 0));
     }}};

primitiveMap listMethods[] = {
    {"add(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         AS_LIST(args[0])->elements.write(meth->vm, args[1]);
         return (args[1]);
     }},
    // Adds an element to the list and then returns the list itself. This is called
    // by the compiler when compiling list literals instead of using add() to
    // minimize stack churn.
    {"addCore_(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         AS_LIST(args[0])->elements.write(meth->vm, args[1]);
         // Return the list.
         return (args[0]);
     }},
    {"clear()", [](PrimitiveInterface* meth, Value* args) -> Value {
         AS_LIST(args[0])->elements.clear(meth->vm);
         return NULL_VAL;
     }},
    {"count", [](PrimitiveInterface* meth, Value* args) -> Value {
         return NUM_VAL(AS_LIST(args[0])->elements.count);
     }},
    {"insert(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         // count + 1 here so you can "insert" at the very end.
         u32 index = Validation::validateIndex(meth, args[1], list->elements.count + 1,
                                               "Index");
         if (index == u32_max) return NULL_VAL;
         list->insert(meth->vm, args[2], index);
         return (args[2]);
     }},
    {"iterate(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         // If we're starting the iteration, return the first index.
         if (IS_NULL(args[1])) {
             if (list->elements.count == 0) return FALSE_VAL;
             return NUM_VAL(0);
         }
         if (!Validation::validateInt(meth, args[1], "Iterator")) return NULL_VAL;
         // Stop if we're out of bounds.
         double index = AS_NUM(args[1]);
         if (index < 0 || index >= list->elements.count - 1) return FALSE_VAL;
         // Otherwise, move to the next index.
         return NUM_VAL(index + 1);
     }},
    {"iteratorValue(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         u32 index = Validation::validateIndex(meth, args[1], list->elements.count, "Iterator");
         if (index == u32_max) return NULL_VAL;
         return (list->elements.data[index]);
     }},
    {"removeAt(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         u32 index = Validation::validateIndex(meth, args[1], list->elements.count, "Index");
         if (index == u32_max) return NULL_VAL;
         return (list->removeAt(meth->vm, index));
     }},
    {"remove(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         int index = list->indexOf(meth->vm, args[1]);
         if (index == -1) return NULL_VAL;
         return (list->removeAt(meth->vm, index));
     }},
    {"indexOf(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         return NUM_VAL(list->indexOf(meth->vm, args[1]));
     }},
    {"swap(_,_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         u32 indexA = Validation::validateIndex(meth, args[1], list->elements.count, "Index 0");
         if (indexA == u32_max) return NULL_VAL;
         u32 indexB = Validation::validateIndex(meth, args[2], list->elements.count, "Index 1");
         if (indexB == u32_max) return NULL_VAL;
         Value a = list->elements.data[indexA];
         list->elements.data[indexA] = list->elements.data[indexB];
         list->elements.data[indexB] = a;
         return NULL_VAL;
     }},
    {"[_]", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         if (IS_NUM(args[1])) {
             u32 index = Validation::validateIndex(meth, args[1], list->elements.count,
                                                   "Subscript");
             if (index == u32_max) return NULL_VAL;
             return (list->elements.data[index]);
         }
         if (!IS_RANGE(args[1])) {
             return meth->setError("Subscript must be a number or a range.");
         }
         int step;
         u32 count = list->elements.count;
         u32 start = Validation::calculateRange(meth, AS_RANGE(args[1]), &count, &step);
         if (start == u32_max) return NULL_VAL;
         ObjList* result = ObjList::create(meth->vm, count);
         for (u32 i = 0; i < count; i++) {
             result->elements.data[i] = list->elements.data[start + i * step];
         }
         return OBJ_VAL(result);
     }},
    {"[_]=(_)", [](PrimitiveInterface* meth, Value* args) -> Value {
         ObjList* list = AS_LIST(args[0]);
         u32 index = Validation::validateIndex(meth, args[1], list->elements.count,
                                               "Subscript");
         if (index == u32_max) return NULL_VAL;
         list->elements.data[index] = args[2];
         return (args[2]);
     }}};

primitiveFuncList listFuncs = {
    sizeof(listMethods) / sizeof(listMethods[0]),
    listMethods};

primitiveFuncList listMetaFuncs = {
    sizeof(listMetaMethods) / sizeof(listMetaMethods[0]),
    listMetaMethods};

inline void initialize_core_list(CoreInterface* core) {
    core->vm->listClass =  core->setupBaseClass("List", listFuncs, listMetaFuncs, core->empty);
}