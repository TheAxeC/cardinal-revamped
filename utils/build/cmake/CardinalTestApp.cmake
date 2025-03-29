message(STATUS "Configured test executable 'cardinal_test' using single source file: main.cpp")
add_executable(cardinal_test ${MAINDIR}/src/test-cardinal/main.cpp)
target_include_directories(cardinal_test PRIVATE
    ${MAINDIR}/src/test-cardinal/
    ${MAINDIR}/src/include/
)

# Target properties
set_target_properties(cardinal PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

target_link_libraries(cardinal_test PRIVATE cardinal)

set_target_output_properties(cardinal_test "cardinal_test")
set_platform_compile_flags(cardinal_test)
set_config_definitions_and_optimizations(cardinal_test "CRD")
