# WrenTestApp.cmake

message(STATUS "Configuring test executable 'wren_test' with explicitly listed source files")

add_executable(wren_test
    ${MAINDIR}/src/test-wren/main.c
    ${MAINDIR}/src/test-wren/test.c

    # API subdirectory
    ${MAINDIR}/src/test-wren/api/api_tests.c
    ${MAINDIR}/src/test-wren/api/benchmark.c
    ${MAINDIR}/src/test-wren/api/call.c
    ${MAINDIR}/src/test-wren/api/call_calls_foreign.c
    ${MAINDIR}/src/test-wren/api/call_wren_call_root.c
    ${MAINDIR}/src/test-wren/api/error.c
    ${MAINDIR}/src/test-wren/api/foreign_class.c
    ${MAINDIR}/src/test-wren/api/get_variable.c
    ${MAINDIR}/src/test-wren/api/handle.c
    ${MAINDIR}/src/test-wren/api/lists.c
    ${MAINDIR}/src/test-wren/api/maps.c
    ${MAINDIR}/src/test-wren/api/new_vm.c
    ${MAINDIR}/src/test-wren/api/reset_stack_after_call_abort.c
    ${MAINDIR}/src/test-wren/api/reset_stack_after_foreign_construct.c
    ${MAINDIR}/src/test-wren/api/resolution.c
    ${MAINDIR}/src/test-wren/api/slots.c
    ${MAINDIR}/src/test-wren/api/user_data.c
)

# Set C99 for this C project
set_property(TARGET wren_test PROPERTY C_STANDARD 99)
set_property(TARGET wren_test PROPERTY C_STANDARD_REQUIRED ON)
set_target_properties(wren_test PROPERTIES LINKER_LANGUAGE C)

# Includes
target_include_directories(wren_test PRIVATE
    ${MAINDIR}/src/test-wren/
    ${MAINDIR}/src/include/
)

# Link to the Wren static library
target_link_libraries(wren_test PRIVATE wren)

# Output name and path config
set_target_output_properties(wren_test "wren_test")

# Compiler warnings and common flags
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(wren_test PRIVATE -Wvarargs -Wall -Wno-deprecated-declarations)
elseif(MSVC)
    target_compile_options(wren_test PRIVATE /W4)
endif()

# Platform-specific and config-specific flags
set_platform_compile_flags(wren_test)
set_config_definitions_and_optimizations(wren_test "CRD")
