cmake_minimum_required(VERSION 3.20)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

project(sysinfo VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_TESTING "Build tests" OFF)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(SYSINFO_GIT_HASH "unknown")
execute_process(
    COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE _sysinfo_git_hash
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
    RESULT_VARIABLE _sysinfo_git_res
)
if(_sysinfo_git_res EQUAL 0 AND NOT _sysinfo_git_hash STREQUAL "")
    set(SYSINFO_GIT_HASH "${_sysinfo_git_hash}")
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_info.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/build_info.h"
    @ONLY
)

set(SYSINFO_CORE_SOURCES
    src/cli.cpp
    src/collect/collect.cpp
    src/collect/cpuid.cpp
    src/model/diagnostics.cpp
    src/output/save.cpp
    src/render/text_report.cpp
    src/smbios/parser.cpp
    src/smbios/decode.cpp
    src/platform/linux/parsers.cpp
    src/util/strings.cpp
    src/util/format.cpp
    src/vendor/dynlib.cpp
    src/vendor/eapi.cpp
    src/vendor/cgos.cpp
    src/vendor/vendor.cpp
    src/ui/viewer.cpp
    src/ui/interactive.cpp
)

if(WIN32)
    list(APPEND SYSINFO_CORE_SOURCES
        src/platform/windows/sources_win.cpp
        src/platform/windows/smbios_win.cpp
        src/platform/windows/cpu_win.cpp
        src/platform/windows/os_win.cpp
        src/platform/windows/storage_win.cpp
        src/platform/windows/net_win.cpp
        src/platform/windows/misc_win.cpp
        src/util/win_utf8.cpp
        src/ui/terminal_win.cpp
    )
else()
    list(APPEND SYSINFO_CORE_SOURCES
        src/platform/linux/sources_linux.cpp
        src/platform/linux/system_linux.cpp
        src/platform/linux/storage_linux.cpp
        src/platform/linux/net_linux.cpp
        src/ui/terminal_posix.cpp
    )
endif()

find_package(Threads REQUIRED)

add_library(sysinfo_core STATIC ${SYSINFO_CORE_SOURCES})
target_link_libraries(sysinfo_core PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(sysinfo_core PUBLIC advapi32 iphlpapi ws2_32 setupapi user32)
else()
    target_link_libraries(sysinfo_core PUBLIC ${CMAKE_DL_LIBS})
endif()
target_include_directories(sysinfo_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

if(WIN32)
    target_compile_definitions(sysinfo_core PUBLIC
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _WIN32_WINNT=0x0A00
    )
endif()

if(MSVC)
    target_compile_options(sysinfo_core PRIVATE /W4 /utf-8 /EHsc)
else()
    target_compile_options(sysinfo_core PRIVATE -Wall -Wextra)
endif()

add_executable(sysinfo
    src/main.cpp
)
target_link_libraries(sysinfo PRIVATE sysinfo_core)
if(WIN32)
    target_sources(sysinfo PRIVATE src/app.rc)
    target_link_libraries(sysinfo PRIVATE shell32)
endif()
if(MSVC)
    target_compile_options(sysinfo PRIVATE /W4 /utf-8 /EHsc)
else()
    target_compile_options(sysinfo PRIVATE -Wall -Wextra)
endif()
if(MINGW)
    target_link_options(sysinfo PRIVATE -static)
elseif(UNIX AND NOT APPLE)
    target_link_options(sysinfo PRIVATE -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL)
endif()

if(ENABLE_TESTING)
    enable_testing()
    include(FetchContent)
    set(gtest_force_shared_crt OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    )
    FetchContent_MakeAvailable(googletest)
    include(GoogleTest)

    set(SYSINFO_TEST_SOURCES
        tests/test_cli.cpp
        tests/test_collect.cpp
        tests/test_cpuid.cpp
        tests/test_strings.cpp
        tests/test_format.cpp
        tests/test_diagnostics.cpp
        tests/test_render.cpp
        tests/test_save.cpp
        tests/test_smbios.cpp
        tests/test_linux_parsers.cpp
        tests/test_eapi.cpp
        tests/test_cgos.cpp
        tests/test_vendor.cpp
        tests/test_viewer.cpp
    )
    if(WIN32)
        list(APPEND SYSINFO_TEST_SOURCES
            tests/test_win_sources.cpp
        )
    else()
        list(APPEND SYSINFO_TEST_SOURCES
            tests/test_linux_sources.cpp
        )
    endif()
    add_executable(sysinfo_tests ${SYSINFO_TEST_SOURCES})
    target_link_libraries(sysinfo_tests PRIVATE sysinfo_core GTest::gtest_main)
    target_compile_definitions(sysinfo_tests PRIVATE
        SYSINFO_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
    )
    if(MSVC)
        target_compile_options(sysinfo_tests PRIVATE /W4 /utf-8 /EHsc)
    else()
        target_compile_options(sysinfo_tests PRIVATE -Wall -Wextra)
    endif()
    if(MINGW)
        target_link_options(sysinfo_tests PRIVATE -static)
    elseif(UNIX AND NOT APPLE)
        target_link_options(sysinfo_tests PRIVATE -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL)
    endif()
    gtest_discover_tests(sysinfo_tests)
endif()
