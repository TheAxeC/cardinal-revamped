# CardinalLibrary.cmake

set(CARDINAL_SOURCES
    ${MAINDIR}/src/cardinal/compiler/codegen.cpp
    ${MAINDIR}/src/cardinal/compiler/compiler.cpp
    ${MAINDIR}/src/cardinal/compiler/grammar.cpp
    ${MAINDIR}/src/cardinal/compiler/parser.cpp

    ${MAINDIR}/src/cardinal/core/core.cpp
    ${MAINDIR}/src/cardinal/core/validation.cpp
    ${MAINDIR}/src/cardinal/core/core_source.inc

    ${MAINDIR}/src/cardinal/objects/default.cpp
    ${MAINDIR}/src/cardinal/objects/foreign.cpp
    ${MAINDIR}/src/cardinal/objects/garbage.cpp
    ${MAINDIR}/src/cardinal/objects/value.cpp
    ${MAINDIR}/src/cardinal/runtime/vm.cpp

    ${MAINDIR}/src/cardinal/utils/debug.cpp
)
list(LENGTH CARDINAL_SOURCES CARDINAL_SOURCE_COUNT)
message(STATUS "Configured static library 'cardinal' with ${CARDINAL_SOURCE_COUNT} source files.")
add_library(cardinal STATIC ${CARDINAL_SOURCES})

# Ensure .crd file is converted before build
add_dependencies(cardinal generate_core_header)

# Target properties
set_target_properties(cardinal PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

target_include_directories(cardinal PRIVATE
    ${MAINDIR}/src/cardinal
    ${MAINDIR}/src/include
)

set_target_output_properties(cardinal "cardinal")
set_platform_compile_flags(cardinal)
set_config_definitions_and_optimizations(cardinal "CRD")

unset(CARDINAL_SOURCES)
unset(CARDINAL_SOURCE_COUNT)
