#pragma once

#include "cardinal.h"

namespace Cardinal {

/**********************************************************
 * DEFAULT
 **********************************************************
*/

extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _);

extern void defaultWriter(const char* str);

extern void defaultErrorFn(LangResult type, const char* module, int line, const char* message);

/**********************************************************
 * MODULELOADER
 **********************************************************
*/

struct CardinalPath;
struct CardinalSlice;

// Categorizes what form a path is.
enum class CardinalPathType {
    // An absolute path, starting with "/" on POSIX systems, a drive letter on
    // Windows, etc.
    PATH_TYPE_ABSOLUTE,

    // An explicitly relative path, starting with "./" or "../".
    PATH_TYPE_RELATIVE,

    // A path that has no leading prefix, like "foo/bar".
    PATH_TYPE_SIMPLE,
};

class DefaultModuleLoader: public CardinalModuleLoader {
public:
    // Gives the host a chance to canonicalize the imported module name,
    // potentially taking into account the (previously resolved) name of the module
    // that contains the import. Typically, this is used to implement relative
    // imports.
    // The callback we uses to resolve a module name.
    //
    // Some host applications may wish to support "relative" imports, where the
    // meaning of an import string depends on the module that contains it. To
    // support that without baking any policy into the language itself, the VM gives the
    // host a chance to resolve an import string.
    //
    // Before an import is loaded, it calls this, passing in the name of the
    // module that contains the import and the import string. The host app can
    // look at both of those and produce a new "canonical" string that uniquely
    // identifies the module. This string is then used as the name of the module
    // going forward. It is what is passed to [loadModuleFn], how duplicate
    // imports of the same module are detected, and how the module is reported in
    // stack traces.
    //
    // If you leave this function nullptr, then the original import string is
    // treated as the resolved string.
    //
    // If an import cannot be resolved by the embedder, it should return nullptr and
    // the language will report that as a runtime error.
    //
    // The VM will take ownership of the string you return and free it for you, so
    // it should be allocated using the same allocation function you provide
    // above.
    const char* resolveModule(const char* importer, const char* name);
    // The callback used to load a module.
    // Since the system does not talk directly to the file system, it relies on the
    // embedder to physically locate and read the source code for a module. The
    // first time an import appears, the language will call this and pass in the name of
    // the module being imported. The method will return a result, which contains
    // the source code for that module. Memory for the source is owned by the 
    // host application, and can be freed using the onComplete callback.
    //
    // This will only be called once for any given module name. We cache the
    // result internally so subsequent imports of the same module will use the
    // previous source and not call this.
    //
    // If a module with the given name could not be found by the embedder, it
    // should return nullptr and the language will report that as a runtime error.
    void loadModule(const char* name);
    // Called after loadModuleFn is called for module [name]. The original returned result
    // is handed back to you in this callback, so that you can free memory if appropriate.
    void onComplete(const char* name);
private:
    static char* readFile(const char* path);
    static char* pathToString(CardinalPath* path);
    static void pathNormalize(CardinalPath* path);
    static void pathJoin(CardinalPath* path, const char* string);
    static void pathAppendChar(CardinalPath* path, char c);
    static void pathRemoveExtension(CardinalPath* path);
    static void pathDirName(CardinalPath* path);
    static void pathFree(CardinalPath* path);
    static CardinalPath* pathNew(const char* string);
    static CardinalPathType pathType(const char* path);
    static void pathAppendString(CardinalPath* path, const char* string);
    static void appendSlice(CardinalPath* path, CardinalSlice slice);
    static void ensureCapacity(CardinalPath* path, unsigned int capacity);
};

} // namespace Cardinal