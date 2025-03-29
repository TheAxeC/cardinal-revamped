# CustomTargets.cmake

# Ensure Python is available
find_package(Python3 REQUIRED)
set(PYTHON_EXECUTABLE ${Python3_EXECUTABLE})

# ------------------------------------------------------------------------------
# Target: generate_core_header
# Description: Converts .crd file into a C string header (.inc)
# ------------------------------------------------------------------------------
add_custom_command(
    OUTPUT ${MAINDIR}/src/cardinal/core/core_source.inc
    COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/crd_to_c_string.py
            ${MAINDIR}/src/cardinal/core/core_source.inc
            ${MAINDIR}/src/cardinal/core/core_source.crd
    DEPENDS ${MAINDIR}/src/cardinal/core/core_source.crd
    COMMENT "Generating C string header from .crd"
)

add_custom_target(generate_core_header
    DEPENDS ${MAINDIR}/src/cardinal/core/core_source.inc
)

# ------------------------------------------------------------------------------
# Target: generate_amalgamation
# Description: Generates a single-header version of the source code
# ------------------------------------------------------------------------------
add_custom_target(generate_amalgamation
    COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/generate_amalgamation.py
    COMMENT "Generating amalgamation version of the source code"
)

# ------------------------------------------------------------------------------
# Target: benchmark
# Description: Runs the benchmark executable
# ------------------------------------------------------------------------------
if(EXISTS "${MAINDIR}/src/wren/")
    add_custom_target(benchmark
        COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/benchmark.py
        DEPENDS cardinal_test wren_test
        COMMENT "Running benchmark executable"
    )
else()
    add_custom_target(benchmark
        COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/benchmark.py
        DEPENDS cardinal_test
        COMMENT "Running benchmark executable"
    )
endif()

if(EXISTS "${MAINDIR}/src/wren/")
    add_custom_target(benchmark_baseline
        COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/benchmark.py --generate-baseline
        DEPENDS cardinal_test wren_test
        COMMENT "Running benchmark executable"
    )
else()
    add_custom_target(benchmark_baseline
        COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/benchmark.py --generate-baseline
        DEPENDS cardinal_test
        COMMENT "Running benchmark executable"
    )
endif()

# ------------------------------------------------------------------------------
# Target: test
# Description: Runs the test suite
# ------------------------------------------------------------------------------
add_custom_target(test
    COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/test.py
    DEPENDS cardinal_test
    COMMENT "Running the test suite"
)

# ------------------------------------------------------------------------------
# Target: metrics
# Description: Prints metrics (e.g. CLOC)
# ------------------------------------------------------------------------------
add_custom_target(metrics
    COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/metrics.py --cloc
    COMMENT "Printing project metrics (CLOC, TODOs, etc.)"
)

# ------------------------------------------------------------------------------
# Target: todos
# Description: Prints TODO comments found in the source tree
# ------------------------------------------------------------------------------
add_custom_target(todos
    COMMAND ${PYTHON_EXECUTABLE} ${MAINDIR}/utils/scripts/metrics.py --todo
    COMMENT "Listing all TODOs in the source code"
)
