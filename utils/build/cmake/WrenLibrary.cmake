# WrenLibrary.cmake

message(STATUS "Configuring static library 'wren' with explicitly listed source files")

add_library(wren STATIC
    # Core Wren source files
    ${MAINDIR}/src/wren/wren_compiler.c
    ${MAINDIR}/src/wren/wren_core.c
    ${MAINDIR}/src/wren/wren_debug.c
    ${MAINDIR}/src/wren/wren_primitive.c
    ${MAINDIR}/src/wren/wren_utils.c
    ${MAINDIR}/src/wren/wren_value.c
    ${MAINDIR}/src/wren/wren_vm.c

    # Optional features
    ${MAINDIR}/src/wren/optional/wren_opt_meta.c
    ${MAINDIR}/src/wren/optional/wren_opt_random.c
)

# Enforce C99
set_property(TARGET wren PROPERTY C_STANDARD 99)
set_property(TARGET wren PROPERTY C_STANDARD_REQUIRED ON)
set_target_properties(wren PROPERTIES LINKER_LANGUAGE C)

# Include directories
target_include_directories(wren PRIVATE
    ${MAINDIR}/src/wren/
    ${MAINDIR}/src/include/
    ${MAINDIR}/src/wren/optional/
)

# Set output name, location, suffixes (-d, -r, etc.)
set_target_output_properties(wren "wren")

# Compiler flags
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(wren PRIVATE -Wvarargs -Wall -Wno-deprecated-declarations)
elseif(MSVC)
    target_compile_options(wren PRIVATE /W4)
endif()

# Platform-specific compile flags and definitions
set_platform_compile_flags(wren)

# Config-specific flags and definitions
set_config_definitions_and_optimizations(wren "CRD")
