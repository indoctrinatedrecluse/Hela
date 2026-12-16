#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "core/logger.hpp"
#include "git/git_service.hpp"
#include "lsp/json_rpc.hpp"
#include "lsp/lsp_client.hpp"
#include "lsp/lsp_transport.hpp"
#include "script/lua_host.hpp"
#include "search/fuzzy_matcher.hpp"
#include "search/project_search.hpp"
#include "search/workspace_index.hpp"
#include "syntax/tree_sitter_session.hpp"

#include <vterm.h>
#include <zep/buffer.h>
#include <zep/display.h>
#include <zep/editor.h>

#include <filesystem>
#include <future>

extern "C" const TSLanguage* tree_sitter_cpp();

TEST_CASE("HelaConfig parses TOML overrides and preserves defaults", "[config]") {
    const std::string toml = R"(
        [window]
        width = 1600
        height = 900

        [editor]
        font_size = 18.5
        vim_mode = false
        theme = "asgard-light"
    )";

    const auto cfg = hela::HelaConfig::fromTomlString(toml);
    REQUIRE(cfg.windowWidth == 1600);
    REQUIRE(cfg.windowHeight == 900);
    REQUIRE(cfg.fontSize == 18.5f);
    REQUIRE(cfg.tabWidth == 4);
    REQUIRE(cfg.vimMode == false);
    REQUIRE(cfg.theme == "asgard-light");
}

TEST_CASE("LSP JSON-RPC framing round-trips multiple messages", "[lsp]") {
    const nlohmann::json req1 = {
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"method", "initialize"},
        {"params", {{"processId", 42}}}
    };
    const nlohmann::json req2 = {
        {"jsonrpc", "2.0"},
        {"method", "initialized"},
        {"params", nlohmann::json::object()}
    };

    std::string stream = hela::lsp::frameMessage(req1) + hela::lsp::frameMessage(req2);

    auto out1 = hela::lsp::tryPopMessage(stream);
    REQUIRE(out1.has_value());
    REQUIRE((*out1)["method"] == "initialize");
    REQUIRE((*out1)["id"] == 1);

    auto out2 = hela::lsp::tryPopMessage(stream);
    REQUIRE(out2.has_value());
    REQUIRE((*out2)["method"] == "initialized");

    REQUIRE(stream.empty());
    REQUIRE_FALSE(hela::lsp::tryPopMessage(stream).has_value());
}

TEST_CASE("LspTransport executes async tasks on Asio worker thread", "[lsp]") {
    hela::lsp::LspTransport transport;
    transport.start();
    REQUIRE(transport.isRunning());

    std::promise<int> done;
    auto fut = done.get_future();
    transport.post([&done]() {
        done.set_value(42);
    });

    REQUIRE(fut.get() == 42);
    transport.stop();
    REQUIRE_FALSE(transport.isRunning());
}

TEST_CASE("TreeSitterSession parses C++ source, fold ranges, and breadcrumbs", "[syntax]") {
    hela::syntax::TreeSitterSession session;
    REQUIRE(session.setLanguage(tree_sitter_cpp()));
    REQUIRE(session.hasLanguage());

    const std::string code =
        "namespace helheim {\n"
        "class Fenrir {\n"
        "public:\n"
        "    int howl() {\n"
        "        return 1;\n"
        "    }\n"
        "};\n"
        "}\n";

    REQUIRE(session.parse(code));
    REQUIRE(session.tree() != nullptr);

    TSNode root = ts_tree_root_node(session.tree());
    REQUIRE(std::string_view(ts_node_type(root)) == "translation_unit");
    REQUIRE_FALSE(ts_node_has_error(root));

    const auto folds = session.extractFoldRanges();
    REQUIRE(folds.size() >= 3);

    const auto crumbs = session.breadcrumbsAt(4, 10, code);
    REQUIRE(crumbs.size() == 3);
    REQUIRE(crumbs[0] == "helheim");
    REQUIRE(crumbs[1] == "Fenrir");
    REQUIRE(crumbs[2] == "howl");
}

TEST_CASE("GitService discovers branch, status, and blame on Hela repo", "[git]") {
    const std::filesystem::path repoRoot(HELA_SOURCE_DIR);
    hela::git::GitService git;
    const auto branch = git.currentBranch(repoRoot);
    REQUIRE(branch.has_value());
    REQUIRE_FALSE(branch->empty());

    const auto st = git.status(repoRoot);
    REQUIRE(st.has_value());

    const auto blame = git.blameLine(
        repoRoot,
        repoRoot / "README.md",
        1);
    REQUIRE(blame.has_value());
    REQUIRE_FALSE(blame->commitShort.empty());

    const auto commits = git.recentCommits(repoRoot, 5);
    REQUIRE_FALSE(commits.empty());
    REQUIRE_FALSE(commits.front().shortOid.empty());
}

TEST_CASE("WorkspaceIndex and ProjectSearch index and search workspace files", "[search]") {
    const std::filesystem::path repoRoot(HELA_SOURCE_DIR);
    hela::search::WorkspaceIndex index;
    index.setRoot(repoRoot);
    REQUIRE(index.fileCount() > 0);

    const auto hits = index.query("zep_raven_bridge", 5);
    REQUIRE_FALSE(hits.empty());
    REQUIRE(hits.front().filename.find("zep_raven_bridge") != std::string::npos);

    const auto matches = hela::search::searchProject(
        repoRoot / "src", "ZepRavenBridge", false, 20);
    REQUIRE_FALSE(matches.empty());
}

TEST_CASE("LspClient parses publishDiagnostics notifications", "[lsp]") {
    hela::lsp::LspClient client;
    const nlohmann::json diagNotif = {
        {"jsonrpc", "2.0"},
        {"method", "textDocument/publishDiagnostics"},
        {"params", {
            {"uri", "file:///D:/Projects/Hela/src/main.cpp"},
            {"diagnostics", nlohmann::json::array({
                {
                    {"range", {{"start", {{"line", 2}, {"character", 4}}}}},
                    {"severity", 1},
                    {"message", "expected ';'"}
                }
            })}
        }}
    };

    client.feedIncomingBytes(hela::lsp::frameMessage(diagNotif));
    const auto diags = client.diagnosticsForUri("file:///D:/Projects/Hela/src/main.cpp");
    REQUIRE(diags.size() == 1);
    REQUIRE(diags[0].line == 2);
    REQUIRE(diags[0].character == 4);
    REQUIRE(diags[0].message == "expected ';'");
}

TEST_CASE("FuzzyMatcher scores boundary matches higher than scattered matches", "[search]") {
    const auto exactBoundary = hela::search::fuzzyScore("zrb", "zep_raven_bridge.cpp");
    const auto scattered = hela::search::fuzzyScore("zrb", "z_something_r_other_b.txt");
    const auto miss = hela::search::fuzzyScore("xyz", "src/main.cpp");

    REQUIRE(exactBoundary.has_value());
    REQUIRE(scattered.has_value());
    REQUIRE(*exactBoundary > *scattered);
    REQUIRE_FALSE(miss.has_value());
}

TEST_CASE("Zep headless editor initializes buffer with ZepDisplayNull", "[zep]") {
    Zep::ZepEditor editor(new Zep::ZepDisplayNull(), std::filesystem::current_path(),
                          Zep::ZepEditorFlags::DisableThreads);
    auto* buf = editor.InitWithText("test.cpp", "int x = 1;\n");
    REQUIRE(buf != nullptr);
    REQUIRE(buf->GetName() == "test.cpp");
    REQUIRE(editor.GetActiveBuffer() == buf);
}

TEST_CASE("libvterm processes ANSI CSI cursor and SGR color sequences", "[terminal]") {
    VTerm* vt = vterm_new(10, 40);
    vterm_set_utf8(vt, 1);
    VTermScreen* screen = vterm_obtain_screen(vt);
    vterm_screen_reset(screen, 1);

    const std::string seq = "\x1b[2;4H\x1b[36mHelheim\x1b[0m";
    vterm_input_write(vt, seq.data(), seq.size());

    VTermScreenCell cell{};
    REQUIRE(vterm_screen_get_cell(screen, VTermPos{1, 3}, &cell) != 0);
    REQUIRE(cell.chars[0] == static_cast<uint32_t>('H'));
    REQUIRE(vterm_screen_get_cell(screen, VTermPos{1, 9}, &cell) != 0);
    REQUIRE(cell.chars[0] == static_cast<uint32_t>('m'));

    vterm_free(vt);
}

TEST_CASE("LuaHost registers and invokes editor commands via sol2", "[script]") {
    hela::script::LuaHost lua;
    std::string buffer = "hello";
    std::string opened;

    lua.setEditorHooks({
        [&](const std::string& p) { opened = p; },
        [&]() { return buffer; },
        [&](const std::string& t) { buffer = t; },
        []() { return std::string("VIM"); }
    });

    const bool ok = lua.runString(R"lua(
        hela.register_command("shout", "Uppercase buffer", function()
            local txt = hela.buffer_text()
            hela.set_buffer_text(string.upper(txt))
            hela.open_file("helheim.txt")
        end)
    )lua");
    REQUIRE(ok);
    REQUIRE(lua.commands().size() == 1);
    REQUIRE(lua.invokeCommand("shout"));
    REQUIRE(buffer == "HELLO");
    REQUIRE(opened == "helheim.txt");
}
