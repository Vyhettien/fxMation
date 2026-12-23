# CMake build for fxMation standard (direct-only, open-source) MCP server.
cmake_minimum_required(VERSION 3.20)
project(fxMation LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "fxMation-mcp targets Windows only.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_definitions(UNICODE _UNICODE)

if(MSVC)
    # Same as setup/toolchain.ps1: static C runtime (/MT, like -static), UTF-8 sources, no min/max macros.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/W4 /utf-8 /permissive- /Zc:__cplusplus)
    add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra)
    add_link_options(-static)
endif()

add_library(fxMation_common STATIC
    src/common/keys.cpp
    src/common/lcd.cpp
    src/common/png.cpp)
target_include_directories(fxMation_common PUBLIC src ${CMAKE_SOURCE_DIR} third_party)

add_library(fxMation_capture STATIC
    src/capture/art.cpp
    src/capture/gif.cpp
    src/capture/jpeg.cpp
    src/capture/keylog.cpp
    src/capture/mp4.cpp
    src/capture/recorder.cpp
    src/capture/render.cpp)
target_link_libraries(fxMation_capture PUBLIC fxMation_common ole32 windowscodecs)

add_library(fxMation_mcp_lib STATIC
    src/mcp/backend_direct.cpp
    src/mcp/config.cpp
    src/mcp/emulator_lock.cpp
    src/mcp/guide.cpp
    src/mcp/headless.cpp
    src/mcp/server.cpp
    src/mcp/tools.cpp)
target_link_libraries(fxMation_mcp_lib PUBLIC fxMation_capture fxMation_common user32 gdi32 psapi winmm)

add_executable(fxMation-mcp src/mcp/main.cpp)
target_link_libraries(fxMation-mcp PRIVATE fxMation_mcp_lib)

add_executable(fxMation-capture src/capture/cli.cpp)
target_link_libraries(fxMation-capture PRIVATE fxMation_mcp_lib shell32)

# Tests live in <repo>/dev-tests (not shipped with the plugin).
