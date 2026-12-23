# Secondary CMake build for the fxMation C++ tests (primary: run-tests.ps1).
# Tests live outside the plugin so the distributed plugin ships no test code.
cmake_minimum_required(VERSION 3.20)
project(fxMation_dev_tests LANGUAGES CXX)
# The plugin's CMakeLists sets these only for its own folder; the test targets below need them too.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_definitions(UNICODE _UNICODE)
if(MSVC)
    # Static C runtime for every target, matching the plugin libraries (mixing /MT and /MD fails to link).
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/W4 /utf-8 /permissive- /Zc:__cplusplus)
    add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra)
    add_link_options(-static)
endif()

set(FXMATION_SRC ${CMAKE_CURRENT_LIST_DIR}/../plugins/fxMation/src/mcp/fxMation)
add_subdirectory(${FXMATION_SRC} ${CMAKE_BINARY_DIR}/fxMation)

enable_testing()
foreach(test_name test_lcd test_jsonrpc test_direct test_capture test_stdio_e2e test_headless test_emulator_lock)
    add_executable(${test_name} tests/${test_name}.cpp)
    target_include_directories(${test_name} PRIVATE ${CMAKE_CURRENT_LIST_DIR})
    target_link_libraries(${test_name} PRIVATE fxMation_mcp_lib)
    # Tests read tests/fixtures/... relative to this folder.
    add_test(NAME ${test_name} COMMAND ${test_name} WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR})
endforeach()
# Face & icon generator (plugins/fxMation/src/render/src) for test_render.
set(FXMATION_RENDER ${CMAKE_CURRENT_LIST_DIR}/../plugins/fxMation/src/render/src)
add_library(fxMation_render STATIC
    ${FXMATION_RENDER}/face.cpp
    ${FXMATION_RENDER}/geometry.cpp
    ${FXMATION_RENDER}/header.cpp
    ${FXMATION_RENDER}/icons.cpp
    ${FXMATION_RENDER}/png_encode.cpp
    ${FXMATION_RENDER}/raster.cpp
    ${FXMATION_RENDER}/svg.cpp
    ${FXMATION_RENDER}/ttf.cpp)
target_include_directories(fxMation_render PUBLIC ${FXMATION_RENDER})
add_executable(test_render tests/test_render.cpp)
target_include_directories(test_render PRIVATE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(test_render PRIVATE fxMation_mcp_lib fxMation_render)
add_test(NAME test_render COMMAND test_render WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR})
set_tests_properties(test_stdio_e2e PROPERTIES ENVIRONMENT "FXMATION_BIN_DIR=$<TARGET_FILE_DIR:fxMation-mcp>")

# Dashboard (plugins/fxMation/src/dashboard: gallery builder, HTTP server, auth, state, routes) without
# its program, linked into test_dashboard*, test_http and the fxMation-dashboard exe itself.
set(FXMATION_PLUGIN ${CMAKE_CURRENT_LIST_DIR}/../plugins/fxMation)
set(FXMATION_DASHBOARD ${FXMATION_PLUGIN}/src/dashboard)
add_library(fxMation_dashboard STATIC
    ${FXMATION_DASHBOARD}/agents.cpp
    ${FXMATION_DASHBOARD}/app.cpp
    ${FXMATION_DASHBOARD}/auth.cpp
    ${FXMATION_DASHBOARD}/captures.cpp
    ${FXMATION_DASHBOARD}/dashboard.cpp
    ${FXMATION_DASHBOARD}/engine.cpp
    ${FXMATION_DASHBOARD}/http.cpp
    ${FXMATION_DASHBOARD}/sequences.cpp
    ${FXMATION_DASHBOARD}/settings_api.cpp
    ${FXMATION_DASHBOARD}/state.cpp
    ${FXMATION_DASHBOARD}/system.cpp)
target_include_directories(fxMation_dashboard PUBLIC ${FXMATION_DASHBOARD})
target_link_libraries(fxMation_dashboard PUBLIC fxMation_mcp_lib ws2_32 bcrypt shell32 ole32)
add_executable(fxMation-dashboard ${FXMATION_DASHBOARD}/main.cpp)
target_link_libraries(fxMation-dashboard PRIVATE fxMation_dashboard)
foreach(test_name test_dashboard test_dashboard_api test_dashboard_system test_http test_dashboard_e2e)
    add_executable(${test_name} tests/${test_name}.cpp)
    target_include_directories(${test_name} PRIVATE ${CMAKE_CURRENT_LIST_DIR})
    target_link_libraries(${test_name} PRIVATE fxMation_dashboard)
    add_test(NAME ${test_name} COMMAND ${test_name} WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR})
endforeach()
# The e2e test starts the CMake-built exe; it is not in <plugin>\bin, so it gets --plugin explicitly.
set_tests_properties(test_dashboard_e2e PROPERTIES ENVIRONMENT
    "FXMATION_BIN_DIR=$<TARGET_FILE_DIR:fxMation-dashboard>;FXMATION_PLUGIN_DIR=${FXMATION_PLUGIN}")
