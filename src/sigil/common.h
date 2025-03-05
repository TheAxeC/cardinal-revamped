#pragma once

// This header contains macros and defines used across the entire
// implementation. In particular, it contains "configuration" defines that
// control how everything works. Some of these are only used while hacking.
//
// This header is *not* intended to be included by code outside of this project
// itself.

/**********************************************************
 * TYPE DEFINITIONS
 **********************************************************/

 #define TYPE_FAST
 
 #if defined(__UINT32_MAX__) || defined(UINT32_MAX)
    #include <cstdint>
    #if defined(TYPE_FAST)
        // Unsigned int types.
        typedef uint_fast8_t u8;   /**< An unsigned 8-bit integer. */
        typedef uint_fast16_t u16; /**< An unsigned 16-bit integer. */
        typedef uint_fast32_t u32; /**< An unsigned 32-bit integer. */
        typedef uint_fast64_t u64; /**< An unsigned 64-bit integer. */

        // Signed int types.
        typedef int_fast8_t i8;   /**< A signed 8-bit integer. */
        typedef int_fast16_t i16; /**< A signed 16-bit integer. */
        typedef int_fast32_t i32; /**< A signed 32-bit integer. */
        typedef int_fast64_t i64; /**< A signed 64-bit integer. */
    #elif defined(TYPE_MEMORY)
        // Unsigned int types.
        typedef uint_least8_t u8;   /**< An unsigned 8-bit integer. */
        typedef uint_least16_t u16; /**< An unsigned 16-bit integer. */
        typedef uint_least32_t u32; /**< An unsigned 32-bit integer. */
        typedef uint_least64_t u64; /**< An unsigned 64-bit integer. */

        // Signed int types.
        typedef int_least8_t i8;   /**< A signed 8-bit integer. */
        typedef int_least16_t i16; /**< A signed 16-bit integer. */
        typedef int_least32_t i32; /**< A signed 32-bit integer. */
        typedef int_least64_t i64; /**< A signed 64-bit integer. */
    #elif defined(TYPE_EXACT)
        // Unsigned int types.
        typedef uint8_t u8;   /**< An unsigned 8-bit integer. */
        typedef uint16_t u16; /**< An unsigned 16-bit integer. */
        typedef uint32_t u32; /**< An unsigned 32-bit integer. */
        typedef uint64_t u64; /**< An unsigned 64-bit integer. */

        // Signed int types.
        typedef int8_t i8;   /**< A signed 8-bit integer. */
        typedef int16_t i16; /**< A signed 16-bit integer. */
        typedef int32_t i32; /**< A signed 32-bit integer. */
        typedef int64_t i64; /**< A signed 64-bit integer. */
    #else
        #error "Invalid type specification given!"
    #endif

    // Boolean types
    typedef i32 b32; /**< A 32-bit boolean. */
    typedef i8 b8;   /**< An 8-bit boolean. */

    // Floating point types
    typedef float f32;  /**< A 32-bit floating point number. */
    typedef double f64; /**< A 64-bit floating point number. */

    // static_assert(sizeof(f32) == 4, "Expected f32 to be 4 bytes."); /**< A static assert to ensure f32 is 4 bytes. */
    // static_assert(sizeof(f64) == 8, "Expected f64 to be 8 bytes."); /**< A static assert to ensure f64 is 8 bytes. */

    // Pointer types
    typedef uintptr_t uptr; /**< An unsigned pointer-sized integer. */
    typedef intptr_t iptr;  /**< A signed pointer-sized integer. */
#else
    // Unsigned int types.
    typedef unsigned char u8; /**< An unsigned 8-bit integer. */
    typedef unsigned short u16; /**< An unsigned 16-bit integer. */
    typedef unsigned int u32; /**< An unsigned 32-bit integer. */
    typedef unsigned long long u64; /**< An unsigned 64-bit integer. */

    // Signed int types.
    typedef signed char i8; /**< A signed 8-bit integer. */
    typedef signed short i16; /**< A signed 16-bit integer. */
    typedef signed int i32; /**< A signed 32-bit integer. */
    typedef signed long long i64; /**< A signed 64-bit integer. */

    // Boolean types
    typedef i32 b32; /**< A 32-bit boolean. */
    typedef i8 b8; /**< An 8-bit boolean. */

    // Floating point types
    typedef float f32; /**< A 32-bit floating point number. */
    typedef double f64; /**< A 64-bit floating point number. */

    // Pointer types
    typedef u64 uptr; /**< An unsigned pointer-sized integer. */
    typedef i64 iptr; /**< A signed pointer-sized integer. */

    #define UINT32_MAX  ((uint32_t)-1)
#endif