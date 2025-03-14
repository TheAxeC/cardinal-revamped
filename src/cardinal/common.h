#pragma once

// This header contains macros and defines used across the entire
// implementation. In particular, it contains "configuration" defines that
// control how everything works. Some of these are only used while hacking.
//
// This header is *not* intended to be included by code outside of this project
// itself.

/**********************************************************
 * CONFIGURATION
 **********************************************************
 */

// These flags are useful for debugging and hacking on the language itself. They are not
// intended to be used for production code. They default to off.

// Set this to true to print Stacktraces during runtime errors.
#define DEBUG_RUNTIME_ERROR_STACK_TRACE 1

// Set this to true to stress test the GC. It will perform a collection before
// every allocation. This is useful to ensure that memory is always correctly
// reachable.
#define DEBUG_GC_STRESS 0

// Set this to true to log memory operations as they occur.
#define DEBUG_TRACE_MEMORY 0

// Set this to true to log garbage collections as they occur.
#define DEBUG_TRACE_GC 0

// Set this to true to print out the compiled bytecode of each function.
#define DEBUG_DUMP_COMPILED_CODE 0

// Set this to trace each instruction as it's executed.
#define DEBUG_TRACE_INSTRUCTIONS 0

// These flags let you control some details of the interpreter's implementation.
// Usually they trade-off a bit of portability for speed. They default to the
// most efficient behavior.

// File extension for source files.
#define FILE_EXTENSION ".crd"

// If true, then the language uses a NaN-tagged double for its core value
// representation. Otherwise, it uses a larger more conventional struct. The
// former is significantly faster and more compact. The latter is useful for
// debugging and may be more portable.
//
// Defaults to on.
#ifndef NAN_TAGGING
    #define NAN_TAGGING 1
#endif

// If true, the VM's interpreter loop uses computed gotos. See this for more:
// http://gcc.gnu.org/onlinedocs/gcc-3.1.1/gcc/Labels-as-Values.html
// Enabling this speeds up the main dispatch loop a bit, but requires compiler
// support.
// see https://bullno1.com/blog/switched-goto for alternative
// Defaults to true on supported compilers.
#ifndef COMPUTED_GOTO
    #if defined(_MSC_VER) && !defined(__clang__)
        // No computed gotos in Visual Studio.
        #define COMPUTED_GOTO 0
    #else
        #define COMPUTED_GOTO 1
    #endif
#endif

// This flag control the behavior of the language and VM. 
// They are intended to be set by the build system, not by hand.
// This define is used for the single header library.
#ifndef CRD_CODE
    #define CRD_CODE
#endif

/**********************************************************
 * DEFINITIONS
 **********************************************************
 */

// The Microsoft compiler does not support the "inline" modifier when compiling
// as plain C.
#if defined(_MSC_VER) && !defined(__cplusplus)
    #define inline _inline
#endif

// This is used to clearly mark flexible-sized arrays that appear at the end of
// some dynamically-allocated structs, known as the "struct hack".
#if __STDC_VERSION__ >= 199901L
    // In C99, a flexible array member is just "[]".
    #define FLEXIBLE_ARRAY
#else
    // Elsewhere, use a zero-sized array. It's technically undefined behavior,
    // but works reliably in most known compilers.
    #define FLEXIBLE_ARRAY 0
#endif

// Assertions are used to validate program invariants. They indicate things the
// program expects to be true about its internal state during execution. If an
// assertion fails, there is a bug.
//
// Assertions add significant overhead, so are only enabled in debug builds.
#ifdef CRD_DEBUG_BUILD
    #include <cstdlib>
    #include <cstdio>
    #define ASSERT(condition, message)                                 \
        do {                                                           \
            if (!(condition)) {                                        \
                fprintf(stderr, "[%s:%d] Assert failed in %s(): %s\n", \
                        __FILE__, __LINE__, __func__, message);        \
                abort();                                               \
            }                                                          \
        } while (false)

    // Indicates that we know execution should never reach this point in the
    // program. In debug mode, we assert this fact because it's a bug to get here.
    //
    // In release mode, we use compiler-specific built in functions to tell the
    // compiler the code can't be reached. This avoids "missing return" warnings
    // in some cases and also lets it perform some optimizations by assuming the
    // code is never reached.
    #define UNREACHABLE()                                                        \
        do {                                                                     \
            fprintf(stderr, "[%s:%d] This code should not be reached in %s()\n", \
                    __FILE__, __LINE__, __func__);                               \
            abort();                                                             \
        } while (false)
#else
#define ASSERT(condition, message) \
      do {                           \
      } while (false)
    // Tell the compiler that this part of the code will never be reached.
    #if defined(_MSC_VER)
        #define UNREACHABLE() __assume(0)
    #elif (__GNUC__ > 4 || (__GNUC__ == 4 && __GNUC_MINOR__ >= 5))
        #define UNREACHABLE() __builtin_unreachable()
    #else
        #define UNREACHABLE()
    #endif
#endif

/**********************************************************
 * TYPE DEFINITIONS
 **********************************************************/

// Allow for custom types to be defined
#ifndef CRD_CUSTOM_TYPES
    // Pointer
    typedef unsigned long long uptr;
    // Unsigned int types.
    typedef unsigned char u8;
    typedef unsigned short u16;
    typedef unsigned int u32;
    typedef unsigned long long u64;

    // Signed int types.
    typedef signed char i8;
    typedef signed short i16;
    typedef signed int i32;
    typedef signed long long i64;

    // Floating point types
    typedef float f32;
    typedef double f64;

    // Boolean types
    typedef int b32;
    typedef char b8;
#endif

const u32 u32_max = (0xffffffff);
const u8 u8_max = (0xff);

// #define TYPE_FAST
 
// #if defined(__UINT32_MAX__) || defined(UINT32_MAX)
//    #include <cstdint>
//    #if defined(TYPE_FAST)
//        // Unsigned int types.
//        typedef uint_fast8_t u8;   /**< An unsigned 8-bit integer. */
//        typedef uint_fast16_t u16; /**< An unsigned 16-bit integer. */
//        typedef uint_fast32_t u32; /**< An unsigned 32-bit integer. */
//        typedef uint_fast64_t u64; /**< An unsigned 64-bit integer. */

//        // Signed int types.
//        typedef int_fast8_t i8;   /**< A signed 8-bit integer. */
//        typedef int_fast16_t i16; /**< A signed 16-bit integer. */
//        typedef int_fast32_t i32; /**< A signed 32-bit integer. */
//        typedef int_fast64_t i64; /**< A signed 64-bit integer. */
//    #elif defined(TYPE_MEMORY)
//        // Unsigned int types.
//        typedef uint_least8_t u8;   /**< An unsigned 8-bit integer. */
//        typedef uint_least16_t u16; /**< An unsigned 16-bit integer. */
//        typedef uint_least32_t u32; /**< An unsigned 32-bit integer. */
//        typedef uint_least64_t u64; /**< An unsigned 64-bit integer. */

//        // Signed int types.
//        typedef int_least8_t i8;   /**< A signed 8-bit integer. */
//        typedef int_least16_t i16; /**< A signed 16-bit integer. */
//        typedef int_least32_t i32; /**< A signed 32-bit integer. */
//        typedef int_least64_t i64; /**< A signed 64-bit integer. */
//    #elif defined(TYPE_EXACT)
//        // Unsigned int types.
//        typedef uint8_t u8;   /**< An unsigned 8-bit integer. */
//        typedef uint16_t u16; /**< An unsigned 16-bit integer. */
//        typedef uint32_t u32; /**< An unsigned 32-bit integer. */
//        typedef uint64_t u64; /**< An unsigned 64-bit integer. */

//        // Signed int types.
//        typedef int8_t i8;   /**< A signed 8-bit integer. */
//        typedef int16_t i16; /**< A signed 16-bit integer. */
//        typedef int32_t i32; /**< A signed 32-bit integer. */
//        typedef int64_t i64; /**< A signed 64-bit integer. */
//    #else
//        #error "Invalid type specification given!"
//    #endif

//    // Boolean types
//    typedef i32 b32; /**< A 32-bit boolean. */
//    typedef i8 b8;   /**< An 8-bit boolean. */

//    // Floating point types
//    typedef float f32;  /**< A 32-bit floating point number. */
//    typedef double f64; /**< A 64-bit floating point number. */

//    // static_assert(sizeof(f32) == 4, "Expected f32 to be 4 bytes."); /**< A static assert to ensure f32 is 4 bytes. */
//    // static_assert(sizeof(f64) == 8, "Expected f64 to be 8 bytes."); /**< A static assert to ensure f64 is 8 bytes. */

//    // Pointer types
//    typedef uintptr_t uptr; /**< An unsigned pointer-sized integer. */
//    typedef intptr_t iptr;  /**< A signed pointer-sized integer. */
// #else
//    // Unsigned int types.
//    typedef unsigned char u8; /**< An unsigned 8-bit integer. */
//    typedef unsigned short u16; /**< An unsigned 16-bit integer. */
//    typedef unsigned int u32; /**< An unsigned 32-bit integer. */
//    typedef unsigned long long u64; /**< An unsigned 64-bit integer. */

//    // Signed int types.
//    typedef signed char i8; /**< A signed 8-bit integer. */
//    typedef signed short i16; /**< A signed 16-bit integer. */
//    typedef signed int i32; /**< A signed 32-bit integer. */
//    typedef signed long long i64; /**< A signed 64-bit integer. */

//    // Boolean types
//    typedef i32 b32; /**< A 32-bit boolean. */
//    typedef i8 b8; /**< An 8-bit boolean. */

//    // Floating point types
//    typedef float f32; /**< A 32-bit floating point number. */
//    typedef double f64; /**< A 64-bit floating point number. */

//    // Pointer types
//    typedef u64 uptr; /**< An unsigned pointer-sized integer. */
//    typedef i64 iptr; /**< A signed pointer-sized integer. */

//    #define UINT32_MAX  ((uint32_t)-1)
// #endif