cmake_minimum_required(VERSION 4.0)

set(CLOVER_RUNTIME_MODE "desktop" CACHE STRING "Target CloverCore runtime mode (desktop or headless)")
set_property(CACHE CLOVER_RUNTIME_MODE PROPERTY STRINGS desktop headless)

if (CLOVER_RUNTIME_MODE STREQUAL "headless" AND WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif ()

if (NOT DEFINED CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif ()

set(CLOVER_MANIFEST_IN "${CMAKE_CURRENT_SOURCE_DIR}/clover.json.in")
file(READ "${CLOVER_MANIFEST_IN}" CLOVER_MANIFEST)
string(JSON PLUGIN_NAME GET "${CLOVER_MANIFEST}" name)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CLOVER_MANIFEST_IN}")

project(${PLUGIN_NAME} LANGUAGES C CXX)

if (NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "This plugin must be compiled with Clang (clang-cl on Windows, AppleClang on macOS). Current compiler: ${CMAKE_CXX_COMPILER_ID}")
endif ()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    add_compile_options(
            $<$<COMPILE_LANGUAGE:CXX>:/EHsc>
            $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
            $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
    add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)
endif ()

include(FetchContent)
set(CLOVERNT_GENERATE_DTS OFF CACHE BOOL "" FORCE)
set(CLOVERNT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(CloverCore
        GIT_REPOSITORY https://github.com/CloverNT/CloverCore.git
        GIT_TAG main
        GIT_SHALLOW TRUE
        EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(CloverCore)

add_library(${PROJECT_NAME} SHARED
        src/main.cpp # add your source files here
)
set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX "" # libfoo.so -> foo.so
        C_VISIBILITY_PRESET hidden
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        BUILD_WITH_INSTALL_RPATH ON
)

if (WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE CloverCore CloverNT::Runtime)
else ()
    target_link_libraries(${PROJECT_NAME} PRIVATE CloverNT::CompileOptions CloverNT::Runtime)
    target_include_directories(${PROJECT_NAME} PRIVATE
            $<TARGET_PROPERTY:CloverCore,INTERFACE_INCLUDE_DIRECTORIES>
    )
    if (APPLE)
        set_target_properties(${PROJECT_NAME} PROPERTIES
                BUILD_RPATH "@loader_path"
                INSTALL_RPATH "@loader_path"
        )
        target_link_options(${PROJECT_NAME} PRIVATE
                "LINKER:-undefined,dynamic_lookup"
                $<$<NOT:$<CONFIG:Debug>>:LINKER:-dead_strip>
        )
    else ()
        target_link_options(${PROJECT_NAME} PRIVATE "LINKER:--exclude-libs,ALL")
    endif ()
endif ()

set(LIBCXX_GITHUB_REPO "CloverNT/libcxx-build")
set(LIBCXX_ABI_NAMESPACE "__Cr")
include("${clovercore_SOURCE_DIR}/cmake/Libc++.cmake")
target_use_libcxx(${PROJECT_NAME})

# Uncomment if your plugin directly calls QQNT's exported Node.js / V8 C++ symbols in desktop mode:
# if (CLOVER_RUNTIME_MODE STREQUAL "desktop")
#     include("${clovercore_SOURCE_DIR}/cmake/Shim.cmake")
#     clovernt_target_enable_shim(${PROJECT_NAME})
# endif ()

set(PLUGIN_DIST "${CMAKE_CURRENT_BINARY_DIR}/dist/${PROJECT_NAME}")
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PLUGIN_DIST}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${PROJECT_NAME}>" "${PLUGIN_DIST}/"
        VERBATIM)

if (WIN32)
    set(PLUGIN_PLATFORM "windows")
elseif (APPLE)
    set(PLUGIN_PLATFORM "macos")
else ()
    set(PLUGIN_PLATFORM "linux")
endif ()
set(PLUGIN_ENTRY "${PROJECT_NAME}${CMAKE_SHARED_LIBRARY_SUFFIX}")
configure_file("${CLOVER_MANIFEST_IN}" "${PLUGIN_DIST}/clover.json" @ONLY)

if (APPLE)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND /usr/bin/codesign --force --sign - --timestamp=none "${PLUGIN_DIST}/${PLUGIN_ENTRY}"
            VERBATIM)
endif ()
