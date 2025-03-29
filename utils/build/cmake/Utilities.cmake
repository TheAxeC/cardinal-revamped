function(set_target_output_properties target base_name)
    foreach(OUTPUTCONFIG IN ITEMS Debug Release Dist)
        string(TOUPPER ${OUTPUTCONFIG} UPPERCONFIG)

        if(OUTPUTCONFIG STREQUAL "Debug")
            set(SUFFIX "-d")
        elseif(OUTPUTCONFIG STREQUAL "Release")
            set(SUFFIX "-r")
        else()
            set(SUFFIX "")
        endif()

        set_target_properties(${target} PROPERTIES
            OUTPUT_NAME_${UPPERCONFIG} "${base_name}${SUFFIX}"
            ARCHIVE_OUTPUT_DIRECTORY_${UPPERCONFIG} ${BINDIR}
            LIBRARY_OUTPUT_DIRECTORY_${UPPERCONFIG} ${BINDIR}
            RUNTIME_OUTPUT_DIRECTORY_${UPPERCONFIG} ${BINDIR}
        )
    endforeach()

    # Set global object output dir
    set_target_properties(${target} PROPERTIES
        OBJECT_OUTPUT_DIRECTORY ${OBJDIR}/${base_name}
    )
endfunction()


function(set_platform_compile_flags target)
    if(WIN32)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        message(STATUS "${target}: Windows-specific compile definitions")
    elseif(APPLE OR UNIX)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
            target_compile_options(${target} PRIVATE -fPIC -Wno-format-security)
            if(APPLE)
                target_compile_options(${target} PRIVATE -fdeclspec)
            endif()
        endif()
        message(STATUS "${target}: Unix/Apple-specific compile options")
    endif()
endfunction()


function(set_config_definitions_and_optimizations target base_macro)
    target_compile_definitions(${target} PRIVATE
        $<$<CONFIG:Debug>:${base_macro}_DEBUG_BUILD>
        $<$<CONFIG:Release>:${base_macro}_RELEASE_BUILD>
        $<$<CONFIG:Dist>:${base_macro}_DIST_BUILD>
    )

    target_compile_options(${target} PRIVATE
        $<$<CONFIG:Debug>:$<$<CXX_COMPILER_ID:GNU>:-O0 -g>>
        $<$<CONFIG:Release>:-O2>
        $<$<CONFIG:Dist>:-O3>
    )
endfunction()
