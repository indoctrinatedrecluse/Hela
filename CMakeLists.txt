cmake_minimum_required(VERSION 3.20)

project(Hela
    VERSION 0.1.0
    DESCRIPTION "Hela - Norse-mythos-themed feature-heavy native text editor"
    LANGUAGES C CXX
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(HELA_BUILD_TESTS "Build Hela unit and integration tests" ON)

include(FetchContent)

# ---------------------------------------------------------------------------
# Third-Party: Zep (Headless C++ Editor Core)
# ---------------------------------------------------------------------------
set(BUILD_QT OFF CACHE BOOL "" FORCE)
set(BUILD_IMGUI OFF CACHE BOOL "" FORCE)
set(BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ZEP_FEATURE_CPP_FILE_SYSTEM ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/zep)

# ---------------------------------------------------------------------------
# Third-Party: Raven (Native Multithreaded GPU GUI)
# ---------------------------------------------------------------------------
set(RAVEN_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(RAVEN_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(RAVEN_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(RAVEN_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(RAVEN_BACKEND_VULKAN ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/raven)

# ---------------------------------------------------------------------------
# Third-Party: Foundation Stack (spdlog, nlohmann/json, toml++, tree-sitter, Catch2)
# ---------------------------------------------------------------------------
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.15.0
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG v3.4.0
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    tree_sitter
    GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter.git
    GIT_TAG v0.24.7
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR lib
)

set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(JSON_BuildTests OFF CACHE INTERNAL "")

FetchContent_MakeAvailable(spdlog nlohmann_json tomlplusplus)

# Tree-sitter C library
FetchContent_GetProperties(tree_sitter)
if(NOT tree_sitter_POPULATED)
    FetchContent_Populate(tree_sitter)
endif()

add_library(tree_sitter STATIC
    ${tree_sitter_SOURCE_DIR}/lib/src/lib.c
)
target_include_directories(tree_sitter
    PUBLIC
        ${tree_sitter_SOURCE_DIR}/lib/include
    PRIVATE
        ${tree_sitter_SOURCE_DIR}/lib/src
)

if(HELA_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.7.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(Catch2)
    enable_testing()
endif()

# ---------------------------------------------------------------------------
# Hela Core Library
# ---------------------------------------------------------------------------
add_library(hela_core STATIC
    src/app/hela_app.cpp
    src/bridge/zep_raven_bridge.cpp
    src/core/config.cpp
    src/core/logger.cpp
    src/lsp/json_rpc.cpp
    src/syntax/tree_sitter_session.cpp
)

target_include_directories(hela_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/zep/include
)

target_link_libraries(hela_core
    PUBLIC
        Zep::Zep
        raven::raven
        spdlog::spdlog
        nlohmann_json::nlohmann_json
        tomlplusplus::tomlplusplus
        tree_sitter
)

if(MSVC)
    target_compile_options(hela_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(hela_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Hela Executable
# ---------------------------------------------------------------------------
add_executable(hela
    src/main.cpp
)

target_link_libraries(hela
    PRIVATE
        hela_core
)

if(WIN32)
    set_target_properties(hela PROPERTIES
        WIN32_EXECUTABLE FALSE
    )
endif()

# ---------------------------------------------------------------------------
# Hela Tests
# ---------------------------------------------------------------------------
if(HELA_BUILD_TESTS)
    add_executable(hela_tests
        tests/test_main.cpp
    )
    target_link_libraries(hela_tests
        PRIVATE
            hela_core
            Catch2::Catch2WithMain
    )
    if(MSVC)
        target_compile_options(hela_tests PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME hela_unit_tests COMMAND hela_tests)
endif()
