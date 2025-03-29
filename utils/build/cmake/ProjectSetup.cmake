# ProjectSetup.cmake

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
message(STATUS "C++ standard set to C++${CMAKE_CXX_STANDARD}")

# Detect generator type and set configuration types
if(CMAKE_GENERATOR MATCHES "Visual Studio" OR CMAKE_GENERATOR MATCHES "Xcode")
    set(CMAKE_CONFIGURATION_TYPES "Debug;Release;Dist" CACHE STRING "" FORCE)
    message(STATUS "Using multi-config generator: ${CMAKE_GENERATOR}")
else()
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type (Debug, Release, Dist)" FORCE)
    endif()
    message(STATUS "Single-config generator. Build type: ${CMAKE_BUILD_TYPE}")
endif()

# Detect architecture
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(ARCH_LABEL x64)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(ARCH_LABEL x86)
else()
    set(ARCH_LABEL unknown)
endif()
message(STATUS "Architecture: ${ARCH_LABEL}")
message(STATUS "System: ${CMAKE_SYSTEM_NAME}")

# Output directories
set(MAINDIR ${CMAKE_SOURCE_DIR}/../../..)
set(BINDIR ${MAINDIR}/bin)
# Fallback if CMAKE_BUILD_TYPE is not defined (e.g. multi-config generators)
if(NOT CMAKE_BUILD_TYPE)
    set(BUILD_TYPE_PLACEHOLDER "AllConfigs")
else()
    set(BUILD_TYPE_PLACEHOLDER ${CMAKE_BUILD_TYPE})
endif()

set(OBJDIR ${MAINDIR}/bin/build/${BUILD_TYPE_PLACEHOLDER}-${CMAKE_SYSTEM_NAME}-${ARCH_LABEL})
message(STATUS "Binary output: ${BINDIR}")
message(STATUS "Object output: ${OBJDIR}")

# Use folders in IDEs
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

