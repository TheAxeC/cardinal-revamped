#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "default.h"
#include "common.h"

namespace Cardinal {
/************************************************************************
 * DEFAULT
 ************************************************************************
*/

// The behavior of realloc() when the size is 0 is implementation defined. It
// may return a non-NULL pointer which must not be dereferenced but nevertheless
// should be freed. To prevent that, we avoid calling realloc() with a zero
// size.
CRD_CODE extern void* defaultReallocate(void* ptr, unsigned int newSize, void* _) {
    if (newSize == 0) {
        free(ptr);
        return NULL;
    }
    return realloc(ptr, newSize);
}

CRD_CODE extern void defaultWriter(const char* str) {
    printf("%s", str);
}

CRD_CODE extern void defaultErrorFn(LangResult type, const char* module, int line, const char* message) {
    switch (type) {
        case LangResult::COMPILE_ERROR:
            fprintf(stderr, "[%s line %d] %s\n", module, line, message);
            break;

        case LangResult::RUNTIME_ERROR:
            fprintf(stderr, "%s\n", message);
            break;

        case LangResult::ERROR_STACK_TRACE:
            fprintf(stderr, "[%s line %d] in %s\n", module, line, message);
            break;
        case LangResult::SUCCESS:
        default:
            break;
    }
}

/**********************************************************
 * MODULELOADER
 **********************************************************
*/

struct CardinalSlice {
    const char* start;
    const char* end;
};

struct CardinalPath {
    // Dynamically allocated array of characters.
    char* chars;
    // The number of characters currently in use in [chars], not including the
    // null terminator.
    size_t length;
    // Size of the allocated [chars] buffer.
    size_t capacity;
    // The maximum number of components in a path. We can't normalize a path that
    // contains more than this number of parts. The number here assumes a max path
    // length of 4096, which is common on Linux, and then assumes each component is
    // at least two characters, "/", and a single-letter directory name.
    static const int MAX_COMPONENTS = 2048;
};

CRD_CODE void DefaultModuleLoader::ensureCapacity(CardinalPath* path, unsigned int capacity) {
    // Capacity always needs to be one greater than the actual length to have
    // room for the null byte, which is stored in the buffer, but not counted in
    // the length. A zero-character path still needs a one-character array to
    // store the '\0'.
    capacity++;
    if (path->capacity >= capacity) return;
    // Grow by doubling in size.
    size_t newCapacity = 16;
    while (newCapacity < capacity) newCapacity *= 2;
    path->chars = (char*)realloc(path->chars, newCapacity);
    path->capacity = newCapacity;
}

CRD_CODE void DefaultModuleLoader::appendSlice(CardinalPath* path, CardinalSlice slice) {
    size_t length = slice.end - slice.start;
    DefaultModuleLoader::ensureCapacity(path, path->length + length);
    memcpy(path->chars + path->length, slice.start, length);
    path->length += length;
    path->chars[path->length] = '\0';
}

CRD_CODE void DefaultModuleLoader::pathAppendString(CardinalPath* path, const char* string) {
    CardinalSlice slice;
    slice.start = string;
    slice.end = string + strlen(string);
    DefaultModuleLoader::appendSlice(path, slice);
}

inline static bool isCardinalSeparator(char c) {
    // Slash is a separator on POSIX and Windows.
    if (c == '/') return true;
// Backslash is only a separator on Windows.
#ifdef _WIN32
    if (c == '\\') return true;
#endif
    return false;
}
#ifdef _WIN32
inline static bool isCardinalDriveLetter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
#endif

// Gets the length of the prefix of [path] that defines its absolute root.
// Returns 1 the leading "/". On Windows, also handles drive letters ("C:" or
// "C:\").
// If the path is not absolute, returns 0.
inline static size_t absoluteCardinalPrefixLength(const char* path) {
#ifdef _WIN32
    // Drive letter.
    if (isCardinalDriveLetter(path[0]) && path[1] == ':') {
        if (isCardinalSeparator(path[2])) {
            // Fully absolute path.
            return 3;
        } else {
            // "Half-absolute" path like "C:", which is relative to the current
            // working directory on drive. It's absolute for our purposes.
            return 2;
        }
    }
#endif
    // POSIX-style absolute path or absolute path in the current drive on Windows.
    if (isCardinalSeparator(path[0])) return 1;
    // Not absolute.
    return 0;
}

CRD_CODE CardinalPathType DefaultModuleLoader::pathType(const char* path) {
    if (absoluteCardinalPrefixLength(path) > 0) return CardinalPathType::PATH_TYPE_ABSOLUTE;
    // See if it must be relative.
    if ((path[0] == '.' && isCardinalSeparator(path[1])) ||
        (path[0] == '.' && path[1] == '.' && isCardinalSeparator(path[2]))) {
        return CardinalPathType::PATH_TYPE_RELATIVE;
    }
    // Otherwise, we don't know.
    return CardinalPathType::PATH_TYPE_SIMPLE;
}

CRD_CODE CardinalPath* DefaultModuleLoader::pathNew(const char* string) {
    CardinalPath* path = (CardinalPath*)malloc(sizeof(CardinalPath));
    path->chars = (char*)malloc(1);
    path->chars[0] = '\0';
    path->length = 0;
    path->capacity = 0;
    DefaultModuleLoader::pathAppendString(path, string);
    return path;
}

CRD_CODE void DefaultModuleLoader::pathFree(CardinalPath* path) {
    if (path->chars) free(path->chars);
    free(path);
}

CRD_CODE void DefaultModuleLoader::pathDirName(CardinalPath* path) {
    // Find the last path separator.
    for (size_t i = path->length - 1; i < path->length; i--) {
        if (isCardinalSeparator(path->chars[i])) {
            path->length = i;
            path->chars[i] = '\0';
            return;
        }
    }
    // If we got here, there was no separator so it must be a single component.
    path->length = 0;
    path->chars[0] = '\0';
}

CRD_CODE void DefaultModuleLoader::pathRemoveExtension(CardinalPath* path) {
    for (size_t i = path->length - 1; i < path->length; i--) {
        // If we hit a path separator before finding the extension, then the last
        // component doesn't have one.
        if (isCardinalSeparator(path->chars[i])) return;
        if (path->chars[i] == '.') {
            path->length = i;
            path->chars[path->length] = '\0';
        }
    }
}

CRD_CODE void DefaultModuleLoader::pathAppendChar(CardinalPath* path, char c) {
    DefaultModuleLoader::ensureCapacity(path, path->length + 1);
    path->chars[path->length++] = c;
    path->chars[path->length] = '\0';
}

CRD_CODE void DefaultModuleLoader::pathJoin(CardinalPath* path, const char* string) {
    if (path->length > 0 && !isCardinalSeparator(path->chars[path->length - 1])) {
        DefaultModuleLoader::pathAppendChar(path, '/');
    }
    DefaultModuleLoader::pathAppendString(path, string);
}

CRD_CODE void DefaultModuleLoader::pathNormalize(CardinalPath* path) {
    // Split the path into components.
    CardinalSlice components[CardinalPath::MAX_COMPONENTS];
    int numComponents = 0;
    char* start = path->chars;
    char* end = path->chars;
    // Split into parts and handle "." and "..".
    int leadingDoubles = 0;
    for (;;) {
        if (*end == '\0' || isCardinalSeparator(*end)) {
            // Add the current component.
            if (start != end) {
                size_t length = end - start;
                if (length == 1 && start[0] == '.') {
                    // Skip "." components.
                } else if (length == 2 && start[0] == '.' && start[1] == '.') {
                    // Walk out of directories on "..".
                    if (numComponents > 0) {
                        // Discard the previous component.
                        numComponents--;
                    } else {
                        // Can't back out any further, so preserve the "..".
                        leadingDoubles++;
                    }
                } else {
                    if (numComponents >= CardinalPath::MAX_COMPONENTS) {
                        fprintf(stderr, "Path cannot have more than %d path components.\n",
                                CardinalPath::MAX_COMPONENTS);
                        exit(1);
                    }
                    components[numComponents].start = start;
                    components[numComponents].end = end;
                    numComponents++;
                }
            }
            // Skip over separators.
            while (*end != '\0' && isCardinalSeparator(*end)) end++;
            start = end;
            if (*end == '\0') break;
        }
        end++;
    }
    // Preserve the path type. We don't want to turn, say, "./foo" into "foo"
    // because that changes the semantics of how that path is handled when used
    // as an import string.
    bool needsSeparator = false;
    CardinalPath* result = DefaultModuleLoader::pathNew("");
    size_t prefixLength = absoluteCardinalPrefixLength(path->chars);
    if (prefixLength > 0) {
        // It's an absolute path, so preserve the absolute prefix.
        CardinalSlice slice;
        slice.start = path->chars;
        slice.end = path->chars + prefixLength;
        DefaultModuleLoader::appendSlice(result, slice);
    } else if (leadingDoubles > 0) {
        // Add any leading "..".
        for (int i = 0; i < leadingDoubles; i++) {
            if (needsSeparator) DefaultModuleLoader::pathAppendChar(result, '/');
            DefaultModuleLoader::pathAppendString(result, "..");
            needsSeparator = true;
        }
    } else if (path->chars[0] == '.' && isCardinalSeparator(path->chars[1])) {
        // Preserve a leading "./", since we use that to distinguish relative from
        // logical imports.
        DefaultModuleLoader::pathAppendChar(result, '.');
        needsSeparator = true;
    }
    for (int i = 0; i < numComponents; i++) {
        if (needsSeparator) DefaultModuleLoader::pathAppendChar(result, '/');
        DefaultModuleLoader::appendSlice(result, components[i]);
        needsSeparator = true;
    }
    if (result->length == 0) DefaultModuleLoader::pathAppendChar(result, '.');
    // Copy back into the original path.
    free(path->chars);
    path->capacity = result->capacity;
    path->chars = result->chars;
    path->length = result->length;
    free(result);
}

CRD_CODE char* DefaultModuleLoader::pathToString(CardinalPath* path) {
    char* string = (char*)malloc(path->length + 1);
    memcpy(string, path->chars, path->length);
    string[path->length] = '\0';
    return string;
}

// Reads the contents of the file at [path] and returns it as a heap allocated
// string.
// Returns `NULL` if the path could not be found. Exits if it was found but
// could not be read.
CRD_CODE char* DefaultModuleLoader::readFile(const char* path) {
    FILE* file = fopen(path, "rb");
    if (file == NULL) return NULL;
    // Find out how big the file is.
    fseek(file, 0L, SEEK_END);
    size_t fileSize = ftell(file);
    rewind(file);
    // Allocate a buffer for it.
    char* buffer = (char*)malloc(fileSize + 1);
    if (buffer == NULL) return nullptr;
    // Read the entire file.
    size_t bytesRead = fread(buffer, 1, fileSize, file);
    if (bytesRead < fileSize) return nullptr;
    // Terminate the string.
    buffer[bytesRead] = '\0';
    fclose(file);
    return buffer;
}

CRD_CODE const char* DefaultModuleLoader::resolveModule(const char* importer, const char* name) {
    // Logical import strings are used as-is and need no resolution.
    if (DefaultModuleLoader::pathType(name) == CardinalPathType::PATH_TYPE_SIMPLE) return name;
    // Get the directory containing the importing module.
    CardinalPath* path = DefaultModuleLoader::pathNew(importer);
    DefaultModuleLoader::pathDirName(path);
    // Add the relative import path.
    DefaultModuleLoader::pathJoin(path, name);
    DefaultModuleLoader::pathNormalize(path);
    char* resolved = DefaultModuleLoader::pathToString(path);
    DefaultModuleLoader::pathFree(path);
    return resolved;
}

CRD_CODE void DefaultModuleLoader::loadModule(const char* module) {
    CardinalPath* filePath = DefaultModuleLoader::pathNew(module);
    // Add a file extension.
    DefaultModuleLoader::pathAppendString(filePath, FILE_EXTENSION);
    this->source = DefaultModuleLoader::readFile(filePath->chars);
    DefaultModuleLoader::pathFree(filePath);
}

CRD_CODE void DefaultModuleLoader::onComplete(const char* name) {
    if (this->source) {
        free((void*)this->source);
        this->source = nullptr;
    }
}
} // namespace Cardinal