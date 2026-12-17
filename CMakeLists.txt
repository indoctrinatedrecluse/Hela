cmake_minimum_required(VERSION 3.20)

project(Hela
    VERSION 0.2.0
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
# Third-Party: Continuity (Embeddable crash-safe notes engine, C ABI v1)
# ---------------------------------------------------------------------------
option(HELA_ENABLE_CONTINUITY "Wire the Continuity notes engine bridge" ON)
option(HELA_FETCH_CONTINUITY_SDK "Download the Continuity C ABI SDK DLL when missing" ON)
set(HELA_CONTINUITY_SDK_VERSION "0.2.41" CACHE STRING "Continuity SDK release version")
set(HELA_CONTINUITY_SDK_SHA256 "311448bc1be133198e4741f02ab4190c8fb3f8601aed9b2da8da53cdd62b1708"
    CACHE STRING "SHA-256 of the Continuity Windows C archive")
set(HELA_CONTINUITY_DLL "" CACHE FILEPATH "Path to continuity_engine.dll (auto-detected or fetched)")
set(HELA_CONTINUITY_HEADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/continuity/include")

if(HELA_ENABLE_CONTINUITY)
    if(NOT HELA_CONTINUITY_DLL)
        foreach(_continuity_candidate
            "$ENV{HELA_CONTINUITY_DLL}"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/continuity/sdk/continuity_engine.dll"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/continuity/bin/continuity_engine.dll"
            "${CMAKE_CURRENT_SOURCE_DIR}/build/continuity-sdk/continuity_engine.dll"
        )
            if(_continuity_candidate)
                file(TO_CMAKE_PATH "${_continuity_candidate}" _continuity_candidate_cmake)
                if(EXISTS "${_continuity_candidate_cmake}")
                    set(HELA_CONTINUITY_DLL "${_continuity_candidate_cmake}" CACHE FILEPATH
                        "Path to continuity_engine.dll (auto-detected or fetched)" FORCE)
                    break()
                endif()
            endif()
        endforeach()
    endif()

    if(WIN32 AND NOT HELA_CONTINUITY_DLL AND HELA_FETCH_CONTINUITY_SDK)
        FetchContent_Declare(
            continuity_sdk
            URL https://github.com/jatoran/continuity/releases/download/sdk-v${HELA_CONTINUITY_SDK_VERSION}/continuity-engine-c-${HELA_CONTINUITY_SDK_VERSION}-windows-x86_64.zip
            URL_HASH SHA256=${HELA_CONTINUITY_SDK_SHA256}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(continuity_sdk)
        if(EXISTS "${continuity_sdk_SOURCE_DIR}/continuity_engine.dll")
            set(HELA_CONTINUITY_DLL "${continuity_sdk_SOURCE_DIR}/continuity_engine.dll" CACHE FILEPATH
                "Path to continuity_engine.dll (auto-detected or fetched)" FORCE)
        endif()
    endif()

    if(HELA_CONTINUITY_DLL AND EXISTS "${HELA_CONTINUITY_DLL}")
        message(STATUS "Continuity: engine DLL = ${HELA_CONTINUITY_DLL}")
    else()
        message(STATUS "Continuity: engine DLL not found; the bridge reports unavailable at runtime "
                       "(set HELA_CONTINUITY_DLL or place continuity_engine.dll next to the executable)")
    endif()
endif()

# ---------------------------------------------------------------------------
# Third-Party: Foundation & Feature Stack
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
)

FetchContent_Declare(
    tree_sitter_cpp
    GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter-cpp.git
    GIT_TAG v0.23.4
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG asio-1-32-0
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    libgit2
    GIT_REPOSITORY https://github.com/libgit2/libgit2.git
    GIT_TAG v1.8.4
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    efsw
    GIT_REPOSITORY https://github.com/SpartanJ/efsw.git
    GIT_TAG 1.4.1
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    libvterm
    GIT_REPOSITORY https://github.com/neovim/libvterm.git
    GIT_TAG nvim
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    lua
    GIT_REPOSITORY https://github.com/lua/lua.git
    GIT_TAG v5.4.7
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    sol2
    GIT_REPOSITORY https://github.com/ThePhD/sol2.git
    GIT_TAG v3.3.1
    GIT_SHALLOW TRUE
)

set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(JSON_BuildTests OFF CACHE INTERNAL "")

set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_CLI OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(USE_SSH OFF CACHE BOOL "" FORCE)
set(USE_HTTPS OFF CACHE BOOL "" FORCE)
set(USE_BUNDLED_ZLIB ON CACHE BOOL "" FORCE)

set(BUILD_TEST_APP OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(spdlog nlohmann_json tomlplusplus libgit2 efsw)

# Standalone Asio (header-only)
FetchContent_GetProperties(asio)
if(NOT asio_POPULATED)
    FetchContent_Populate(asio)
endif()
add_library(asio_standalone INTERFACE)
target_include_directories(asio_standalone INTERFACE ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(asio_standalone INTERFACE ASIO_STANDALONE)
if(WIN32)
    target_compile_definitions(asio_standalone INTERFACE _WIN32_WINNT=0x0A00)
endif()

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

# Tree-sitter C++ grammar
FetchContent_GetProperties(tree_sitter_cpp)
if(NOT tree_sitter_cpp_POPULATED)
    FetchContent_Populate(tree_sitter_cpp)
endif()
add_library(tree_sitter_cpp STATIC
    ${tree_sitter_cpp_SOURCE_DIR}/src/parser.c
    ${tree_sitter_cpp_SOURCE_DIR}/src/scanner.c
)
target_include_directories(tree_sitter_cpp
    PUBLIC
        ${tree_sitter_cpp_SOURCE_DIR}/src
    PRIVATE
        ${tree_sitter_SOURCE_DIR}/lib/include
)
target_link_libraries(tree_sitter_cpp PUBLIC tree_sitter)

# libvterm (C99 VT100/xterm terminal emulator)
FetchContent_GetProperties(libvterm)
if(NOT libvterm_POPULATED)
    FetchContent_Populate(libvterm)
endif()
file(GLOB VTERM_SOURCES "${libvterm_SOURCE_DIR}/src/*.c")
add_library(vterm STATIC ${VTERM_SOURCES})
target_include_directories(vterm
    PUBLIC
        ${libvterm_SOURCE_DIR}/include
    PRIVATE
        ${libvterm_SOURCE_DIR}/src
)
if(MSVC)
    target_compile_options(vterm PRIVATE /W0 /D_CRT_SECURE_NO_WARNINGS)
endif()

# Lua 5.4.7 (C library) + sol2 (C++20 bindings)
FetchContent_GetProperties(lua)
if(NOT lua_POPULATED)
    FetchContent_Populate(lua)
endif()
file(GLOB LUA_SOURCES "${lua_SOURCE_DIR}/*.c")
list(FILTER LUA_SOURCES EXCLUDE REGEX ".*/(lua|luac|onelua)\\.c$")
add_library(lua STATIC ${LUA_SOURCES})
target_include_directories(lua PUBLIC ${lua_SOURCE_DIR})
if(MSVC)
    target_compile_options(lua PRIVATE /W0 /D_CRT_SECURE_NO_WARNINGS)
endif()

FetchContent_GetProperties(sol2)
if(NOT sol2_POPULATED)
    FetchContent_Populate(sol2)
endif()
add_library(sol2_headers INTERFACE)
target_include_directories(sol2_headers INTERFACE ${sol2_SOURCE_DIR}/include)
target_link_libraries(sol2_headers INTERFACE lua)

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
    src/ai/ai_settings.cpp
    src/ai/antigravity_acp.cpp
    src/ai/chat_store.cpp
    src/ai/chat_types.cpp
    src/ai/provider_client.cpp
    src/ai/tool_executor.cpp
    src/app/hela_app.cpp
    src/bridge/continuity_bridge.cpp
    src/bridge/zep_raven_bridge.cpp
    src/continuity/continuity_engine.cpp
    src/continuity/continuity_store.cpp
    src/continuity/text_diff.cpp
    src/core/config.cpp
    src/core/logger.cpp
    src/core/notifications.cpp
    src/editor/search_engine.cpp
    src/editor/snippet_engine.cpp
    src/extensions/builtin_frameworks.cpp
    src/extensions/builtin_languages.cpp
    src/extensions/compiler_detector.cpp
    src/extensions/conflict_resolver.cpp
    src/extensions/extension_manager.cpp
    src/extensions/tool_catalog.cpp
    src/git/git_service.cpp
    src/lsp/json_rpc.cpp
    src/lsp/lsp_client.cpp
    src/lsp/lsp_manager.cpp
    src/lsp/lsp_transport.cpp
    src/script/lua_host.cpp
    src/script/raven_script_host.cpp
    src/search/fuzzy_matcher.cpp
    src/search/project_search.cpp
    src/search/workspace_index.cpp
    src/syntax/hela_syntax.cpp
    src/syntax/syntax_lexer.cpp
    src/syntax/syntax_profiles.cpp
    src/syntax/tree_sitter_session.cpp
    src/terminal/terminal_widget.cpp
    src/ui/about_dialog.cpp
    src/ui/ai_chat_panel.cpp
    src/ui/ai_settings_dialog.cpp
    src/ui/antigravity_panel.cpp
    src/ui/command_palette.cpp
    src/ui/completion_dialog.cpp
    src/ui/continuity_panel.cpp
    src/ui/deity_portrait.cpp
    src/ui/editor_dialogs.cpp
    src/ui/extensions_dialog.cpp
    src/ui/extensions_panel.cpp
    src/ui/git_studio_panel.cpp
    src/ui/notifications_panel.cpp
    src/ui/pane_splitter.cpp
    src/ui/pantheon_data.cpp
    src/ui/pantheon_dialog.cpp
    src/ui/backdrop_layer.cpp
    src/ui/particle_overlay.cpp
    src/ui/problems_panel.cpp
    src/ui/theme.cpp
    src/ui/update_dialog.cpp
    src/update/update_service.cpp
)

target_include_directories(hela_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/zep/include
        ${HELA_CONTINUITY_HEADER_DIR}
        ${libgit2_SOURCE_DIR}/include
)

target_link_libraries(hela_core
    PUBLIC
        Zep::Zep
        raven::raven
        spdlog::spdlog
        nlohmann_json::nlohmann_json
        tomlplusplus::tomlplusplus
        asio_standalone
        libgit2package
        efsw-static
        tree_sitter
        tree_sitter_cpp
        vterm
        lua
        sol2_headers
        ${CMAKE_DL_LIBS}
)
target_compile_definitions(hela_core PUBLIC HELA_VERSION_STRING="${PROJECT_VERSION}")

if(WIN32)
    target_link_libraries(hela_core PUBLIC winhttp crypt32 advapi32 shell32)
endif()

if(HELA_ENABLE_CONTINUITY AND HELA_CONTINUITY_DLL AND EXISTS "${HELA_CONTINUITY_DLL}")
    target_compile_definitions(hela_core PUBLIC HELA_CONTINUITY_DLL_PATH="${HELA_CONTINUITY_DLL}")
endif()

if(MSVC)
    target_compile_options(hela_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(hela_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Hela Executable
# ---------------------------------------------------------------------------
if(WIN32)
    add_executable(hela
        src/main.cpp
        assets/hela.rc
    )
    set_target_properties(hela PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
    # Keep the portable main() entry point while linking the GUI subsystem, so no
    # console/terminal window is allocated when Hela (or the updater it launches) starts.
    target_link_options(hela PRIVATE "/ENTRY:mainCRTStartup")
else()
    add_executable(hela
        src/main.cpp
    )
endif()

target_link_libraries(hela
    PRIVATE
        hela_core
)

if(HELA_ENABLE_CONTINUITY AND HELA_CONTINUITY_DLL AND EXISTS "${HELA_CONTINUITY_DLL}")
    add_custom_command(TARGET hela POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${HELA_CONTINUITY_DLL}" "$<TARGET_FILE_DIR:hela>"
        COMMENT "Copying continuity_engine.dll next to hela"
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
    target_compile_definitions(hela_tests
        PRIVATE
            HELA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    if(MSVC)
        target_compile_options(hela_tests PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME hela_unit_tests COMMAND hela_tests)

    if(HELA_ENABLE_CONTINUITY AND HELA_CONTINUITY_DLL AND EXISTS "${HELA_CONTINUITY_DLL}")
        add_custom_command(TARGET hela_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${HELA_CONTINUITY_DLL}" "$<TARGET_FILE_DIR:hela_tests>"
            COMMENT "Copying continuity_engine.dll next to hela_tests"
        )
    endif()
endif()
