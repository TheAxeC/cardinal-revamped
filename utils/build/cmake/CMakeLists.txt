cmake_minimum_required(VERSION 3.20)
project(CardinalWorkspace LANGUAGES C CXX)

# Include custom modules
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}")

include(ProjectSetup)
include(PlatformSettings)
include(Utilities)
include(CustomTargets)
include(CardinalLibrary)
include(CardinalTestApp)
if(EXISTS "${MAINDIR}/src/wren/")
    include(WrenLibrary)
    include(WrenTestApp)
endif()
