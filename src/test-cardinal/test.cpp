#include "./test.h"

#include <cstdlib>
// path helpers

void ensureCapacity(Path* path, size_t capacity) {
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

void appendSlice(Path* path, Slice slice) {
    size_t length = slice.end - slice.start;
    ensureCapacity(path, path->length + length);
    memcpy(path->chars + path->length, slice.start, length);
    path->length += length;
    path->chars[path->length] = '\0';
}

void pathAppendString(Path* path, const char* string) {
    Slice slice;
    slice.start = string;
    slice.end = string + strlen(string);
    appendSlice(path, slice);
}

inline static bool isSeparator(char c) {
    // Slash is a separator on POSIX and Windows.
    if (c == '/') return true;
// Backslash is only a separator on Windows.
#ifdef _WIN32
    if (c == '\\') return true;
#endif
    return false;
}

#ifdef _WIN32
inline static bool isDriveLetter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
#endif

// Gets the length of the prefix of [path] that defines its absolute root.
//
// Returns 1 the leading "/". On Windows, also handles drive letters ("C:" or
// "C:\").
//
// If the path is not absolute, returns 0.
inline static size_t absolutePrefixLength(const char* path) {
#ifdef _WIN32
    // Drive letter.
    if (isDriveLetter(path[0]) && path[1] == ':') {
        if (isSeparator(path[2])) {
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
    if (isSeparator(path[0])) return 1;
    // Not absolute.
    return 0;
}

PathType pathType(const char* path) {
    if (absolutePrefixLength(path) > 0) return PATH_TYPE_ABSOLUTE;
    // See if it must be relative.
    if ((path[0] == '.' && isSeparator(path[1])) ||
        (path[0] == '.' && path[1] == '.' && isSeparator(path[2]))) {
        return PATH_TYPE_RELATIVE;
    }
    // Otherwise, we don't know.
    return PATH_TYPE_SIMPLE;
}

Path* pathNew(const char* string) {
    Path* path = (Path*)malloc(sizeof(Path));
    path->chars = (char*)malloc(1);
    path->chars[0] = '\0';
    path->length = 0;
    path->capacity = 0;
    pathAppendString(path, string);
    return path;
}

void pathFree(Path* path) {
    if (path->chars) free(path->chars);
    free(path);
}

void pathRemoveExtension(Path* path) {
    for (size_t i = path->length - 1; i < path->length; i--) {
        // If we hit a path separator before finding the extension, then the last
        // component doesn't have one.
        if (isSeparator(path->chars[i])) return;
        if (path->chars[i] == '.') {
            path->length = i;
            path->chars[path->length] = '\0';
        }
    }
}

void pathAppendChar(Path* path, char c) {
    ensureCapacity(path, path->length + 1);
    path->chars[path->length++] = c;
    path->chars[path->length] = '\0';
}

void pathJoin(Path* path, const char* string) {
    if (path->length > 0 && !isSeparator(path->chars[path->length - 1])) {
        pathAppendChar(path, '/');
    }
    pathAppendString(path, string);
}

// file helpers

// Reads the contents of the file at [path] and returns it as a heap allocated
// string.
//
// Returns `NULL` if the path could not be found. Exits if it was found but
// could not be read.
char* readFile(const char* path) {
    FILE* file = fopen(path, "rb");
    if (file == NULL) return NULL;
    // Find out how big the file is.
    fseek(file, 0L, SEEK_END);
    size_t fileSize = ftell(file);
    rewind(file);
    // Allocate a buffer for it.
    char* buffer = (char*)malloc(fileSize + 1);
    if (buffer == NULL) {
        fprintf(stderr, "Could not read file \"%s\".\n", path);
        exit(CRD_EX_IOERR);
    }
    // Read the entire file.
    size_t bytesRead = fread(buffer, 1, fileSize, file);
    if (bytesRead < fileSize) {
        fprintf(stderr, "Could not read file \"%s\".\n", path);
        exit(CRD_EX_IOERR);
    }
    // Terminate the string.
    buffer[bytesRead] = '\0';
    fclose(file);
    return buffer;
}

Cardinal::LangResult runFile(Cardinal::CardinalVM* vm, const char* path) {
    char* source = readFile(path);
    if (source == NULL) {
        fprintf(stderr, "Could not find file \"%s\".\n", path);
        exit(CRD_EX_NOINPUT);
    }
    // If it looks like a relative path, make it explicitly relative so that we
    // can distinguish it from logical paths.
    Path* module = pathNew(path);
    if (pathType(module->chars) == PATH_TYPE_SIMPLE) {
        Path* relative = pathNew(".");
        pathJoin(relative, path);
        pathFree(module);
        module = relative;
    }
    pathRemoveExtension(module);
    Cardinal::LangResult result = vm->interpret(module->chars, source);
    pathFree(module);
    free(source);
    return result;
}

int handle_args(int argc, const char* argv[]) {
    if (argc < 2) {
        printf("This is a Cardinal test runner.\nUsage: cardinal_test [file]\n");
        return CRD_EX_USAGE;
    }
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("cardinal_test is running on Cardinal version %d\n", Cardinal::CardinalVM::getVersion());
        return 1;
    }
    return 0;
}
