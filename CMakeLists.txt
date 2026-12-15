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

option(HELA_BUILD_TESTS "Build Hela unit and integration tests" OFF)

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
# Hela Core Library
# ---------------------------------------------------------------------------
add_library(hela_core STATIC
    src/app/hela_app.cpp
    src/bridge/zep_raven_bridge.cpp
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
