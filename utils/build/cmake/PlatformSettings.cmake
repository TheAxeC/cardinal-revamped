# PlatformSettings.cmake

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    add_compile_options(-Wall -Wno-deprecated-declarations -Wvarargs)
    message(STATUS "GCC/Clang: Added global warning options")
elseif(MSVC)
    add_compile_options(/W4)
    message(STATUS "MSVC: Added warning level /W4")
endif()
