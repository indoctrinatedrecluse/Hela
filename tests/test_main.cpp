#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "ai/chat_store.hpp"
#include "ai/chat_types.hpp"
#include "ai/ai_settings.hpp"
#include "ai/tool_executor.hpp"
#include "bridge/continuity_bridge.hpp"
#include "continuity/continuity_engine.hpp"
#include "continuity/continuity_store.hpp"
#include "continuity/text_diff.hpp"
#include "core/config.hpp"
#include "core/logger.hpp"
#include "core/notifications.hpp"
#include "editor/search_engine.hpp"
#include "editor/snippet_engine.hpp"
#include "extensions/compiler_detector.hpp"
#include "extensions/conflict_resolver.hpp"
#include "extensions/extension_manager.hpp"
#include "git/git_service.hpp"
#include "lsp/json_rpc.hpp"
#include "lsp/lsp_client.hpp"
#include "lsp/lsp_manager.hpp"
#include "lsp/lsp_transport.hpp"
#include "script/lua_host.hpp"
#include "search/fuzzy_matcher.hpp"
#include "search/project_search.hpp"
#include "search/workspace_index.hpp"
#include "syntax/syntax_profiles.hpp"
#include "syntax/tree_sitter_session.hpp"
#include "ui/pane_splitter.hpp"
#include "ui/pantheon_data.hpp"

#include <vterm.h>
#include <zep/buffer.h>
#include <zep/display.h>
#include <zep/editor.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <set>
#include <string>
#include <thread>
#include <vector>

extern "C" const TSLanguage* tree_sitter_cpp();

TEST_CASE("AI chat history trims old messages and bounds model context", "[ai]") {
    hela::ai::Chat chat;
    for (size_t i = 0; i < hela::ai::kMaxChatMessages + 2; ++i) {
        chat.messages.push_back({"user", std::to_string(i), {}, {}, {}, {}, {}, 0});
    }

    hela::ai::boundHistory(chat);
    REQUIRE(chat.messages.size() <= hela::ai::kMaxChatMessages);
    REQUIRE(chat.messages.front().content == std::to_string(hela::ai::kMaxChatMessages / 2 + 1));

    std::vector<hela::ai::Message> history;
    for (size_t i = 0; i < hela::ai::kContextMessages + 5; ++i) {
        history.push_back({"user", std::string(100, 'x'), {}, {}, {}, {}, {}, 0});
    }
    const auto context = hela::ai::contextWindow(history);
    REQUIRE(context.size() == hela::ai::kContextMessages);
    REQUIRE(context.front().content == history[5].content);
    std::vector<hela::ai::Message> orphanedTools = {
        {"tool", "orphan output", {}, {}, {}, "tool-id", "read_file", 0}
    };
    REQUIRE(hela::ai::contextWindow(orphanedTools).empty());
    REQUIRE(std::string(hela::ai::defaultEndpoint(hela::ai::Provider::OpenRouter)) ==
            "https://openrouter.ai/api/v1");
}

TEST_CASE("AI provider keys are protected and queried models persist", "[ai]") {
    const auto root = std::filesystem::temp_directory_path() /
                      ("hela-ai-settings-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    hela::ai::SettingsStore store(root.string());
    hela::ai::Settings settings;
    auto& openai = settings.providers[hela::ai::Provider::OpenAI];
    openai.apiKey = "ai-settings-test-key";
    openai.endpoint = "https://example.test/v1";
    openai.model = "dynamic-model";
    openai.queriedModels.push_back({"dynamic-model", "Dynamic Model", true});

    std::string error;
    REQUIRE(store.save(settings, error));
    std::ifstream plain(root / "ai" / "settings.json", std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(plain)),
                               std::istreambuf_iterator<char>());
    REQUIRE(contents.find("ai-settings-test-key") == std::string::npos);
    plain.close();

    hela::ai::Settings restored;
    REQUIRE(store.load(restored, error));
    const auto& loaded = restored.providers.at(hela::ai::Provider::OpenAI);
    REQUIRE(loaded.apiKey == "ai-settings-test-key");
    REQUIRE(loaded.queriedModels.size() == 1);
    REQUIRE(loaded.queriedModels.front().queried);

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    REQUIRE_FALSE(ec);
}

TEST_CASE("AI workspace history archives, reopens and deletes chats", "[ai]") {
    const auto root = std::filesystem::temp_directory_path() /
                      ("hela-ai-history-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::string workspace = (root / "workspace").string();
    hela::ai::ChatStore store(root, workspace, "AIChat");
    std::string error;
    REQUIRE(store.load(error));
    const std::string firstId = store.activeChat().id;
    store.activeChat().messages.push_back({"user", "Remember this", {}, {}, {}, {}, {}, 1});
    REQUIRE(store.save(error));
    REQUIRE(store.startNew(error));
    const std::string secondId = store.activeChat().id;
    REQUIRE(store.chats().size() == 2);
    REQUIRE(store.chats().front().archived);
    REQUIRE(store.reopen(firstId, error));
    REQUIRE(store.activeChat().id == firstId);
    REQUIRE(store.activeChat().messages.front().content == "Remember this");
    REQUIRE(store.erase(secondId, error));
    REQUIRE(store.chats().size() == 1);
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    REQUIRE_FALSE(ec);
}

TEST_CASE("AI tool writes stay inside workspace and produce review diffs", "[ai]") {
    const auto root = std::filesystem::temp_directory_path() /
                      ("hela-ai-tools-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);

    const auto blocked = hela::ai::ToolExecutor::execute(
        "write_file", {{"path", "../outside.txt"}, {"content", "no"}}, root);
    REQUIRE_FALSE(blocked.success);

    const auto written = hela::ai::ToolExecutor::execute(
        "write_file", {{"path", "src/example.txt"}, {"content", "safe\n"}}, root);
    REQUIRE(written.success);
    REQUIRE(written.wroteFile);
    REQUIRE(std::filesystem::exists(root / "src" / "example.txt"));
    REQUIRE(written.change.diff.find("--- a/src/example.txt") != std::string::npos);
    REQUIRE(hela::ai::ToolExecutor::combinedDiff({written.change}) == written.change.diff);

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    REQUIRE_FALSE(ec);
}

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

TEST_CASE("HelaConfig parses Continuity journal settings", "[config][continuity]") {
    const std::string toml = R"(
        [continuity]
        enabled = false
        checkpoint_interval_ms = 5000
        directory = ".hela/notes"
    )";
    const auto cfg = hela::HelaConfig::fromTomlString(toml);
    REQUIRE_FALSE(cfg.continuityEnabled);
    REQUIRE(cfg.continuityCheckpointMs == 5000);
    REQUIRE(cfg.continuityDirectory == ".hela/notes");

    const hela::HelaConfig defaults;
    REQUIRE(defaults.continuityEnabled);
    REQUIRE(defaults.continuityCheckpointMs == 2000);
    REQUIRE(defaults.continuityDirectory == ".hela/continuity");
}

TEST_CASE("Continuity text diff computes minimal UTF-8 patches", "[continuity][text]") {
    using namespace hela::continuity;

    REQUIRE(isValidUtf8("hello \xCE\xB1\xE4\xB8\x96\xF0\x9F\x8C\x8D"));
    REQUIRE(isValidUtf8(""));
    REQUIRE_FALSE(isValidUtf8(std::string("\xFF\xFE", 2)));
    REQUIRE_FALSE(isValidUtf8(std::string("\xC3\x28", 2)));
    REQUIRE_FALSE(isValidUtf8(std::string("\xE2\x82", 2)));
    REQUIRE_FALSE(isValidUtf8(std::string("\xED\xA0\x80", 3))); // surrogate half

    const auto insertion = computePatch("hello world", "hello brave world");
    REQUIRE(insertion.has_value());
    REQUIRE(insertion->offset == 6);
    REQUIRE(insertion->removedBytes == 0);
    REQUIRE(insertion->removedChars == 0);
    REQUIRE(insertion->inserted == "brave ");

    const auto replacement = computePatch("abc", "axc");
    REQUIRE(replacement.has_value());
    REQUIRE(replacement->offset == 1);
    REQUIRE(replacement->removedBytes == 1);
    REQUIRE(replacement->removedChars == 1);
    REQUIRE(replacement->inserted == "x");

    const auto deletion = computePatch("hello brave world", "hello world");
    REQUIRE(deletion.has_value());
    REQUIRE(deletion->offset == 6);
    REQUIRE(deletion->removedBytes == 6);
    REQUIRE(deletion->removedChars == 6);
    REQUIRE(deletion->inserted.empty());

    // Multi-byte scalars are never split: replacing beta touches only beta.
    const std::string greekBefore = "\xCE\xB1\xCE\xB2\xCE\xB3"; // alpha beta gamma
    const std::string greekAfter = "\xCE\xB1X\xCE\xB3";
    const auto unicodePatch = computePatch(greekBefore, greekAfter);
    REQUIRE(unicodePatch.has_value());
    REQUIRE(unicodePatch->offset == 2);
    REQUIRE(unicodePatch->removedBytes == 2);
    REQUIRE(unicodePatch->removedChars == 1);
    REQUIRE(unicodePatch->inserted == "X");

    // Emoji (4-byte scalar) deletion counts as one DeleteBack call.
    const std::string emojiBefore = "a\xF0\x9F\x98\x80" "b";
    const auto emojiPatch = computePatch(emojiBefore, "ab");
    REQUIRE(emojiPatch.has_value());
    REQUIRE(emojiPatch->offset == 1);
    REQUIRE(emojiPatch->removedBytes == 4);
    REQUIRE(emojiPatch->removedChars == 1);

    // Multi-line insertion and CRLF edits round-trip through applyPatch.
    std::string multiline = "line1\nline2";
    const auto newlinePatch = computePatch(multiline, "line1\nnew\nline2");
    REQUIRE(newlinePatch.has_value());
    REQUIRE(applyPatch(multiline, newlinePatch->offset, newlinePatch->removedBytes,
                       newlinePatch->inserted));
    REQUIRE(multiline == "line1\nnew\nline2");

    std::string crlf = "a\r\nb";
    const auto crlfPatch = computePatch(crlf, "a\r\nc");
    REQUIRE(crlfPatch.has_value());
    REQUIRE(crlfPatch->offset == 3);
    REQUIRE(crlfPatch->removedBytes == 1);
    REQUIRE(crlfPatch->inserted == "c");

    REQUIRE_FALSE(applyPatch(crlf, 10, 1, "x"));
    REQUIRE(crlf == "a\r\nb");
    REQUIRE_FALSE(computePatch("same", "same").has_value());
}

TEST_CASE("Continuity position mapping matches ropey-style line coordinates", "[continuity][text]") {
    using namespace hela::continuity;
    const std::string text = "abc\ndef\n";
    REQUIRE(positionForByteOffset(text, 0).line == 0);
    REQUIRE(positionForByteOffset(text, 0).byteInLine == 0);
    REQUIRE(positionForByteOffset(text, 3).line == 0);
    REQUIRE(positionForByteOffset(text, 3).byteInLine == 3);
    REQUIRE(positionForByteOffset(text, 4).line == 1);
    REQUIRE(positionForByteOffset(text, 4).byteInLine == 0);
    REQUIRE(positionForByteOffset(text, 8).line == 2); // trailing empty line
    REQUIRE(positionForByteOffset(text, 8).byteInLine == 0);

    for (size_t offset = 0; offset <= text.size(); ++offset) {
        const auto pos = positionForByteOffset(text, offset);
        REQUIRE(byteOffsetForPosition(text, pos) == offset);
    }

    const std::string crlf = "a\r\nb";
    REQUIRE(positionForByteOffset(crlf, 3).line == 1);
    REQUIRE(positionForByteOffset(crlf, 3).byteInLine == 0);
    REQUIRE(positionForByteOffset(crlf, 2).line == 0);
    REQUIRE(positionForByteOffset(crlf, 2).byteInLine == 2);
    REQUIRE(byteOffsetForPosition(crlf, {1, 0}) == 3);

    // Offsets inside a scalar back up to the preceding boundary.
    const std::string emoji = "a\xF0\x9F\x98\x80" "b";
    REQUIRE(positionForByteOffset(emoji, 3).byteInLine == 1);
    REQUIRE(byteOffsetForPosition(emoji, {0, 3}) == 1);
}

TEST_CASE("ContinuityStore persists snapshots and replays journal patches", "[continuity][store]") {
    using namespace hela::continuity;
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("hela-continuity-store-" + std::to_string(static_cast<long long>(stamp)));
    std::filesystem::remove_all(root);

    {
        ContinuityStore store(root / "journal");
        REQUIRE_FALSE(store.recover().has_value());

        REQUIRE(store.checkpoint(10, 1000, "Helheim.md", "Hello"));
        REQUIRE(store.appendPatch(11, 1100, "Helheim.md", 5, 0, " world"));
        REQUIRE(store.appendPatch(12, 1200, "Helheim.md", 11, 0, "!"));
        REQUIRE(store.journalEntryCount() == 2);

        const auto recovered = store.recover();
        REQUIRE(recovered.has_value());
        REQUIRE(recovered->note == "Helheim.md");
        REQUIRE(recovered->text == "Hello world!");
        REQUIRE(recovered->revision == 12);
        REQUIRE(recovered->journalEntries == 2);

        // Checkpoint consolidates the journal; recovery still yields the same note.
        REQUIRE(store.checkpoint(12, 2000, "Helheim.md", "Hello world!"));
        REQUIRE(store.journalEntryCount() == 0);
        const auto consolidated = store.recover();
        REQUIRE(consolidated.has_value());
        REQUIRE(consolidated->text == "Hello world!");
        REQUIRE(consolidated->journalEntries == 0);

        // A torn trailing journal line (crash mid-write) keeps the complete prior entries.
        REQUIRE(store.appendPatch(13, 2100, "Helheim.md", 12, 0, "\nMore"));
        {
            std::ofstream torn(store.journalPath(),
                               std::ios::out | std::ios::app | std::ios::binary);
            torn << "{\"format\":1,\"rev\":14,\"offset\":1";
        }
        const auto tornRecovered = store.recover();
        REQUIRE(tornRecovered.has_value());
        REQUIRE(tornRecovered->text == "Hello world!\nMore");
        REQUIRE(tornRecovered->revision == 13);
        REQUIRE(tornRecovered->journalEntries == 1);

        // Archiving preserves unclaimed notes under sanitized file names.
        const auto archived =
            store.archiveNote(RecoveredNote{"../evil note.md", "recovered text", 7, 0});
        REQUIRE(archived.has_value());
        REQUIRE(archived->filename().string() == "recovered-evil_note.md-rev7.md");
        REQUIRE(std::filesystem::exists(*archived));
    }
    std::filesystem::remove_all(root);
}

TEST_CASE("ContinuityEngine drives the C ABI when the SDK library is available",
          "[continuity][engine]") {
    using namespace hela::continuity;
    if (!ContinuityEngine::isAvailable()) {
        SKIP("Continuity engine DLL unavailable: " + ContinuityEngine::loadError());
    }

    const auto caps = ContinuityEngine::capabilities();
    REQUIRE(caps.has_value());
    REQUIRE(caps->abiMajor == CONTINUITY_ENGINE_ABI_MAJOR);
    REQUIRE((caps->flags & CONTINUITY_ENGINE_CAP_UTF16) != 0);
    REQUIRE((caps->flags & CONTINUITY_ENGINE_CAP_CALLBACK) != 0);
    REQUIRE(caps->versionString().find("ABI 1.") != std::string::npos);

    ContinuityEngine engine;
    std::vector<uint64_t> callbackRevisions;
    engine.setChangeCallback([&](uint64_t revision) { callbackRevisions.push_back(revision); });

    REQUIRE(engine.open("hello", 7));
    REQUIRE(engine.revision().has_value());
    REQUIRE(engine.revision().value() == 7);
    REQUIRE(engine.text().has_value());
    REQUIRE(engine.text().value() == "hello");

    REQUIRE(engine.setCarets({{0, 5}}));
    REQUIRE(engine.insertUtf8(" world", 1000));
    REQUIRE(engine.text().value() == "hello world");
    REQUIRE(engine.revision().value() == 8);
    REQUIRE(engine.callbackRevision() == 8);
    REQUIRE(engine.callbackCount() == 1);
    REQUIRE(callbackRevisions.size() == 1);
    REQUIRE(callbackRevisions.back() == 8);

    const auto afterInsertCarets = engine.carets();
    REQUIRE(afterInsertCarets.has_value());
    REQUIRE(afterInsertCarets->size() == 1);
    REQUIRE(afterInsertCarets->front().byteInLine == 11);

    const auto deltas = engine.deltasSince(7);
    REQUIRE(deltas.has_value());
    REQUIRE(deltas->size() == 1);
    REQUIRE(deltas->front().at == 5);
    REQUIRE(deltas->front().removedBytes == 0);
    REQUIRE(deltas->front().insertedBytes == 6);

    REQUIRE(engine.undo(2000));
    REQUIRE(engine.text().value() == "hello");
    REQUIRE(engine.redo(3000));
    REQUIRE(engine.text().value() == "hello world");

    // DeleteBack removes exactly one Unicode scalar per call.
    REQUIRE(engine.open("a\xCE\xB2" "c", 20)); // a, beta (2 bytes), c
    REQUIRE(engine.setCarets({{0, 4}}));
    REQUIRE(engine.deleteBackward(2100));
    REQUIRE(engine.text().value() == "a\xCE\xB2");
    REQUIRE(engine.deleteBackward(2200));
    REQUIRE(engine.text().value() == "a");

    // Invalid UTF-8 is rejected with a descriptive error.
    std::string error;
    REQUIRE_FALSE(engine.open(std::string("\xFF\xFE", 2), 0, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(engine.isOpen());
}

namespace {

std::filesystem::path makeContinuityTempWorkspace(const std::string& label) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir =
        std::filesystem::temp_directory_path() /
        ("hela-" + label + "-" + std::to_string(static_cast<long long>(stamp)));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST_CASE("ContinuityBridge mirrors Zep-style edits into the engine and journal",
          "[continuity][bridge]") {
    using namespace hela::continuity;
    if (!ContinuityEngine::isAvailable()) {
        SKIP("Continuity engine DLL unavailable: " + ContinuityEngine::loadError());
    }

    const auto workspace = makeContinuityTempWorkspace("bridge");
    hela::HelaConfig config;
    config.continuityCheckpointMs = 60000;

    {
        hela::ContinuityBridge bridge(config, workspace);
        REQUIRE(bridge.init());
        auto status = bridge.status();
        REQUIRE(status.engineAvailable);
        REQUIRE(status.enabled);

        const std::vector<std::string> edits = {
            "# Helheim\n\nFirst note.",
            "# Helheim\n\nFirst note. Typed!",
            "# Helheim\n\nFirst typed note!",
            "# Helheim\n\nFirst typed note!\n\n- item one\n- item two",
            "# Helheim\n\nFirst typed note!\n\n- item grown\n- item two",
            "Umlaut: h\xC3\xA9llo \xE2\x80\x94 \xE4\xB8\x96\xE7\x95\x8C \xF0\x9F\x8C\x8D\r\nCRLF line",
            "Umlaut: h\xC3\xA9llo \xE2\x80\x94 \xE4\xB8\x96\xE7\x95\x8C \xF0\x9F\x8C\x8D\r\nCRLF l",
        };

        std::string text = edits.front();
        bridge.sync("Helheim.md", text, 0);
        status = bridge.status();
        REQUIRE(status.noteActive);
        REQUIRE(status.noteName == "Helheim.md");
        REQUIRE(status.resetCount == 1);
        REQUIRE(status.patchCount == 0);

        for (size_t i = 1; i < edits.size(); ++i) {
            const std::string& next = edits[i];
            const size_t caretOffset = next.size() / 2;
            bridge.sync("Helheim.md", next, caretOffset);
            status = bridge.status();
            REQUIRE(status.lastMode == "patch");
            REQUIRE(status.resyncCount == 0);
            REQUIRE(status.patchCount == i);
            REQUIRE(status.lastError.empty());
            text = next;

            const auto expectedCaret = positionForByteOffset(text, caretOffset);
            REQUIRE(status.caretValid);
            REQUIRE(status.caretLine == expectedCaret.line);
            REQUIRE(status.caretByteInLine == expectedCaret.byteInLine);
        }

        // Caret-only updates stay in-sync and keep engine carets in tandem.
        bridge.sync("Helheim.md", text, 0);
        status = bridge.status();
        REQUIRE(status.lastMode == "in-sync");
        REQUIRE(status.caretValid);
        REQUIRE(status.caretLine == 0);
        REQUIRE(status.caretByteInLine == 0);

        // Journal entries since the last checkpoint replay to the exact buffer text.
        RecoveredNote recovered;
        {
            ContinuityStore reader(workspace / config.continuityDirectory);
            const auto rec = reader.recover();
            REQUIRE(rec.has_value());
            recovered = *rec;
        }
        REQUIRE(recovered.note == "Helheim.md");
        REQUIRE(recovered.text == text);
        REQUIRE(recovered.revision == status.revision);
        REQUIRE(recovered.journalEntries == edits.size() - 1);

        // Interval ticks only checkpoint once the cadence elapses and the note is dirty.
        const int64_t lastCheckpoint = bridge.status().lastCheckpointMs;
        REQUIRE_FALSE(bridge.tick(lastCheckpoint + 10));
        REQUIRE(bridge.tick(lastCheckpoint + config.continuityCheckpointMs + 1));
        REQUIRE(bridge.status().journalEntries == 0);
        REQUIRE_FALSE(bridge.tick(lastCheckpoint + config.continuityCheckpointMs + 2));

        // Non-UTF-8 buffers are skipped without corrupting the journal.
        bridge.sync("binary.bin", std::string("\xFF\xFE\x00", 3));
        status = bridge.status();
        REQUIRE(status.lastMode == "skipped");
        REQUIRE_FALSE(status.lastError.empty());
        REQUIRE(status.noteName == "Helheim.md");

        // Switching notes snapshots the new note and keeps revisions monotonic.
        bridge.sync("other.md", "Second note body");
        status = bridge.status();
        REQUIRE(status.noteName == "other.md");
        REQUIRE(status.resetCount == 2);
        REQUIRE(status.revision > recovered.revision);
        REQUIRE(bridge.checkpoint(hela::ContinuityBridge::nowMs()));
        REQUIRE(bridge.status().journalEntries == 0);
    }

    // A fresh bridge on the same workspace recovers the last snapshot and continues its journal.
    {
        hela::ContinuityBridge reopened(config, workspace);
        REQUIRE(reopened.init());
        REQUIRE(reopened.hasPendingRecovery());
        REQUIRE(reopened.pendingRecoveryNote() == "other.md");
        REQUIRE(reopened.pendingRecoveryText() == "Second note body");
        const uint64_t recoveredRevision = reopened.status().recoveredRevision;

        REQUIRE(reopened.acceptRecovery());
        REQUIRE_FALSE(reopened.hasPendingRecovery());
        reopened.sync("other.md", "Second note body", std::nullopt);
        REQUIRE(reopened.status().lastMode == "in-sync");
        REQUIRE(reopened.status().revision == recoveredRevision);

        reopened.sync("other.md", "Second note body, edited");
        REQUIRE(reopened.status().lastMode == "patch");
        REQUIRE(reopened.status().patchCount == 1);
        REQUIRE(reopened.checkpoint(hela::ContinuityBridge::nowMs()));

        ContinuityStore reader(workspace / config.continuityDirectory);
        const auto rec = reader.recover();
        REQUIRE(rec.has_value());
        REQUIRE(rec->text == "Second note body, edited");
        REQUIRE(rec->revision == recoveredRevision + 1);
    }
    std::filesystem::remove_all(workspace);
}

TEST_CASE("ContinuityBridge surfaces capabilities, multi-caret mirroring, deltas and branching undo",
          "[continuity][bridge]") {
    using namespace hela::continuity;
    if (!ContinuityEngine::isAvailable()) {
        SKIP("Continuity engine DLL unavailable: " + ContinuityEngine::loadError());
    }

    const auto workspace = makeContinuityTempWorkspace("caps");
    hela::HelaConfig config;
    config.continuityCheckpointMs = 60000;

    hela::ContinuityBridge bridge(config, workspace);
    REQUIRE(bridge.init());

    auto status = bridge.status();
    REQUIRE(status.engineAvailable);
    // The pinned SDK advertises UTF-16 + change-callback support at minimum.
    REQUIRE(status.capUtf16);
    REQUIRE(status.capCallback);

    // Seed the note, then edit it so the engine records deltas and a callback revision.
    bridge.sync("Helheim.md", "alpha", 0);
    REQUIRE(bridge.status().resetCount == 1);

    bridge.sync("Helheim.md", "alpha beta", 5);
    status = bridge.status();
    REQUIRE(status.lastMode == "patch");
    REQUIRE(status.patchCount == 1);
    REQUIRE(status.deltaCount >= 1);
    REQUIRE_FALSE(status.recentDeltas.empty());
    REQUIRE(status.callbackCount >= 1);
    // Hardening cross-check: no anomaly means the callback revision matched the engine.
    REQUIRE(status.callbackAnomalies == 0);
    const uint64_t undoDepthAfterEdit = status.undoSteps;
    REQUIRE(undoDepthAfterEdit >= 1);

    // Multi-cursor mirroring: several Zep cursor offsets collapse into engine carets.
    const std::string text = "alpha beta";
    bridge.sync("Helheim.md", text, std::vector<size_t>{0, 5, 10, 5});
    status = bridge.status();
    REQUIRE(status.lastMode == "in-sync");
    REQUIRE(status.caretValid);
    if (status.capMultiCursor) {
        REQUIRE(status.caretCount == 3); // 0, 5, 10 after clamping + dedupe
    } else {
        REQUIRE(status.caretCount == 1);
    }

    // Branching undo/redo timeline steps the engine and hands the note text back to Zep.
    if (status.capBranchingUndo) {
        const auto undone = bridge.undoNote();
        REQUIRE(undone.has_value());
        REQUIRE(*undone == "alpha");
        REQUIRE(bridge.status().redoSteps >= 1);

        const auto redone = bridge.redoNote();
        REQUIRE(redone.has_value());
        REQUIRE(*redone == text);

        // Stepping back again returns to the seed text.
        const auto undoneAgain = bridge.undoNote();
        REQUIRE(undoneAgain.has_value());
        REQUIRE(*undoneAgain == "alpha");
    }

    std::filesystem::remove_all(workspace);
}

TEST_CASE("ContinuityBridge archives an unclaimed recovered note and keeps it restorable",
          "[continuity][bridge]") {
    using namespace hela::continuity;
    if (!ContinuityEngine::isAvailable()) {
        SKIP("Continuity engine DLL unavailable: " + ContinuityEngine::loadError());
    }

    const auto workspace = makeContinuityTempWorkspace("archive");
    hela::HelaConfig config;
    {
        hela::ContinuityBridge first(config, workspace);
        REQUIRE(first.init());
        first.sync("Helheim.md", "Recover me", 0);
        REQUIRE(first.checkpoint(hela::ContinuityBridge::nowMs()));
    }
    {
        hela::ContinuityBridge second(config, workspace);
        REQUIRE(second.init());
        REQUIRE(second.hasPendingRecovery());
        REQUIRE(second.pendingRecoveryNote() == "Helheim.md");

        // Editor opens a different note while the recovered note is still unclaimed.
        second.sync("other.md", "Fresh note", 0);
        REQUIRE(second.status().noteName == "other.md");

        // The recovered bytes are archived to disk, but the note stays pending so
        // Raven's Restore Last Note action keeps working for the rest of the session.
        REQUIRE(second.hasPendingRecovery());
        REQUIRE(second.pendingRecoveryNote() == "Helheim.md");
        REQUIRE(second.pendingRecoveryText() == "Recover me");
        REQUIRE(second.statusBarSummary().find("recovered note pending") != std::string::npos);

        const auto archived =
            workspace / config.continuityDirectory / "recovered-Helheim.md-rev1.md";
        REQUIRE(std::filesystem::exists(archived));
        std::ifstream in(archived, std::ios::in | std::ios::binary);
        const std::string content((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
        REQUIRE(content == "Recover me");

        // Journaling continues for the active note without dropping the pending recovery.
        second.sync("other.md", "Fresh note, more", 0);
        REQUIRE(second.status().lastMode == "patch");
        REQUIRE(second.hasPendingRecovery());

        // Restoring adopts the recovered content and renames the journal to the active buffer.
        REQUIRE(second.acceptRecovery());
        REQUIRE_FALSE(second.hasPendingRecovery());
        second.sync("other.md", "Recover me", 0);
        REQUIRE(second.status().lastMode == "in-sync");
        REQUIRE(second.status().noteName == "other.md");
        REQUIRE(second.status().revision == 1);
        REQUIRE(second.checkpoint(hela::ContinuityBridge::nowMs()));

        ContinuityStore reader(workspace / config.continuityDirectory);
        const auto rec = reader.recover();
        REQUIRE(rec.has_value());
        REQUIRE(rec->note == "other.md");
        REQUIRE(rec->text == "Recover me");
        REQUIRE(rec->revision == 1);
    }
    std::filesystem::remove_all(workspace);
}

TEST_CASE("HelaConfig parses extension manager settings", "[config][extensions]") {
    const std::string toml = R"(
        [extensions]
        enabled = false
        directory = "langs"
        scan_compilers = false
    )";
    const auto cfg = hela::HelaConfig::fromTomlString(toml);
    REQUIRE_FALSE(cfg.extensionsEnabled);
    REQUIRE(cfg.extensionsDirectory == "langs");
    REQUIRE_FALSE(cfg.compilerScanEnabled);

    const auto defaults = hela::HelaConfig::fromTomlString("");
    REQUIRE(defaults.extensionsEnabled);
    REQUIRE(defaults.extensionsDirectory == "extensions");
    REQUIRE(defaults.compilerScanEnabled);
}

TEST_CASE("NotificationManager records severities, dedupes bursts and feeds the log sink",
          "[notifications]") {
    using hela::NotificationSeverity;
    auto& nm = hela::notifications();
    nm.clear();
    const uint64_t initialGeneration = nm.generation();
    REQUIRE(nm.snapshot().empty());

    nm.warning("Extensions", "Conflict on '{}'", ".cpp");
    nm.missing("LSP", "{} not found", "clangd");
    // Consecutive identical misses are folded into one entry with repeats++.
    nm.missing("LSP", "{} not found", "clangd");
    nm.post(NotificationSeverity::Error, "Git", "Commit failed", "nothing to commit");
    nm.post(NotificationSeverity::Crash, "Hela", "Fatal error");
    nm.info("Extensions", "8 extensions loaded");

    const auto entries = nm.snapshot();
    REQUIRE(entries.size() == 5);
    REQUIRE(nm.generation() > initialGeneration);
    REQUIRE(entries[1].severity == NotificationSeverity::Missing);
    REQUIRE(entries[1].repeats == 2);

    const auto counts = nm.counts();
    REQUIRE(counts.info == 1);
    REQUIRE(counts.warning == 1);
    REQUIRE(counts.missing == 1);
    REQUIRE(counts.error == 1);
    REQUIRE(counts.crash == 1);
    REQUIRE(counts.total == 5);
    REQUIRE(counts.unseen == 5);

    nm.markAllSeen();
    REQUIRE(nm.counts().unseen == 0);

    // The spdlog sink mirrors warn+ records into the journal.
    nm.clear();
    hela::logger()->warn("clangd not found in PATH");
    auto viaSink = nm.snapshot();
    REQUIRE(viaSink.size() == 1);
    REQUIRE(viaSink.front().source == "Runtime");
    REQUIRE(viaSink.front().severity == NotificationSeverity::Missing);

    nm.clear();
    hela::logger()->critical("fatal runtime failure");
    viaSink = nm.snapshot();
    REQUIRE(viaSink.size() == 1);
    REQUIRE(viaSink.front().severity == NotificationSeverity::Crash);

    // Plain info records stay out of the notification journal.
    nm.clear();
    hela::logger()->info("quiet info record");
    REQUIRE(nm.snapshot().empty());

    nm.clear();
    REQUIRE(nm.counts().total == 0);
}

TEST_CASE("ConflictResolver resolves overlapping language rules deterministically",
          "[extensions][conflicts]") {
    using namespace hela::ext;

    RuleClaim builtin;
    builtin.ownerId = "hela.cpp";
    builtin.languageId = "cpp";
    builtin.pattern = ".cpp";
    builtin.grammar = "cpp";
    builtin.lspLanguageId = "cpp";
    builtin.compilers = {"cl", "clang", "gcc"};
    builtin.priority = 10;
    builtin.specificity = 4;

    RuleClaim external = builtin;
    external.ownerId = "acme.cpp";
    external.priority = 5;
    external.grammar = "c";
    external.compilers = {"gcc"};

    // Same priority and specificity: the lexicographic owner id breaks the tie.
    RuleClaim alpha = builtin;
    alpha.ownerId = "alpha.lang";
    alpha.priority = 5;
    alpha.pattern = ".h";
    alpha.specificity = 2;
    RuleClaim beta = alpha;
    beta.ownerId = "beta.lang";

    const auto result = ConflictResolver::resolve({external, builtin, beta, alpha});

    const auto findPattern = [&result](const std::string& pattern) -> const RuleClaim* {
        for (const auto& entry : result.patterns) {
            if (entry.pattern == pattern) {
                return &entry.claim;
            }
        }
        return nullptr;
    };
    REQUIRE(findPattern(".cpp") != nullptr);
    REQUIRE(findPattern(".cpp")->ownerId == "hela.cpp");
    REQUIRE(findPattern(".h") != nullptr);
    REQUIRE(findPattern(".h")->ownerId == "alpha.lang");

    bool hasCppPatternConflict = false;
    bool hasLanguageConflict = false;
    for (const auto& record : result.conflicts) {
        if (record.scope == "pattern" && record.subject == ".cpp" &&
            record.winner == "hela.cpp" && record.loser == "acme.cpp") {
            hasCppPatternConflict = true;
        }
        if (record.scope == "language" && record.subject == "cpp" &&
            record.winner == "hela.cpp" && record.loser == "acme.cpp") {
            hasLanguageConflict = true;
        }
    }
    REQUIRE(hasCppPatternConflict);
    REQUIRE(hasLanguageConflict);
}

TEST_CASE("PaneSplitter clamps pane shares within 30 percent of baseline proportions",
          "[pane]") {
    using hela::ui::PaneSplitter;

    // Sidebar baseline 20% (+/-30% => 14%..26%); editor baseline 80% => 56%..100%.
    const std::vector<float> lo = {0.14f, 0.56f};
    const std::vector<float> hi = {0.26f, 1.0f};

    auto out = PaneSplitter::clampShares({0.75f, 0.25f}, lo, hi);
    REQUIRE(out[0] == Catch::Approx(0.26f).margin(1e-4f));
    REQUIRE(out[0] + out[1] == Catch::Approx(1.0f).margin(1e-4f));
    REQUIRE(out[1] >= 0.56f);

    out = PaneSplitter::clampShares({0.02f, 0.98f}, lo, hi);
    REQUIRE(out[0] == Catch::Approx(0.14f).margin(1e-4f));
    REQUIRE(out[1] == Catch::Approx(0.86f).margin(1e-4f));

    out = PaneSplitter::clampShares({0.20f, 0.80f}, lo, hi);
    REQUIRE(out[0] == Catch::Approx(0.20f).margin(1e-4f));
    REQUIRE(out[1] == Catch::Approx(0.80f).margin(1e-4f));

    // Three panes: a runaway share is clamped and the rest is redistributed.
    const std::vector<float> lo3 = {0.10f, 0.10f, 0.10f};
    const std::vector<float> hi3 = {0.50f, 0.50f, 0.80f};
    out = PaneSplitter::clampShares({0.80f, 0.10f, 0.10f}, lo3, hi3);
    REQUIRE(out[0] == Catch::Approx(0.50f).margin(1e-4f));
    REQUIRE(out[0] + out[1] + out[2] == Catch::Approx(1.0f).margin(1e-4f));
    REQUIRE(out[1] <= 0.50f + 1e-4f);
    REQUIRE(out[2] <= 0.80f + 1e-4f);

    // Envelopes that cannot all be satisfied are relaxed while keeping the unit sum.
    out = PaneSplitter::clampShares({0.9f, 0.1f}, {0.0f, 0.0f}, {0.2f, 0.2f});
    REQUIRE(out[0] + out[1] == Catch::Approx(1.0f).margin(1e-4f));

    out = PaneSplitter::clampShares({0.5f, 0.5f}, {0.9f, 0.9f}, {1.0f, 1.0f});
    REQUIRE(out[0] + out[1] == Catch::Approx(1.0f).margin(1e-4f));
}

TEST_CASE("GitService reports failing git commands through the exit code", "[git]") {
    const std::filesystem::path repoRoot(HELA_SOURCE_DIR);
    hela::git::GitService git;
    std::string output;
    REQUIRE(git.runGitCommand(repoRoot, "--version", &output));
    REQUIRE(output.find("git version") != std::string::npos);

    output.clear();
    REQUIRE_FALSE(git.runGitCommand(
        repoRoot, "rev-parse --verify refs/heads/hela-no-such-branch-xyz", &output));
    REQUIRE_FALSE(output.empty());
}

TEST_CASE("CompilerDetector scans toolchains and reports safe misses", "[extensions][compilers]") {
    using hela::ext::CompilerDetector;

    REQUIRE(CompilerDetector::findOnPath("hela_definitely_missing_tool_xyz").empty());

    CompilerDetector detector;
    detector.refresh(false); // path/location scan without spawning version probes
    const auto results = detector.results();
    REQUIRE(results.size() >= 8);
    for (const auto& info : results) {
        REQUIRE((info.available == !info.executable.empty()));
        if (info.available) {
            REQUIRE_FALSE(info.id.empty());
            REQUIRE_FALSE(info.language.empty());
        }
    }
    REQUIRE(detector.availableCount() <= results.size());
    REQUIRE_FALSE(detector.find("hela-no-such-compiler").has_value());
    if (auto found = detector.findForLanguage("rust"); found.has_value()) {
        REQUIRE(found->available);
        REQUIRE_FALSE(found->executable.empty());
    }
}

TEST_CASE("ExtensionManager resolves manifests, conflicts, duplicates and toggles",
          "[extensions][manager]") {
    namespace fs = std::filesystem;
    using namespace hela::ext;

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path root = fs::temp_directory_path() /
                          ("hela-ext-manager-" + std::to_string(static_cast<long long>(stamp)));
    fs::create_directories(root / "extensions" / "acme");

    {
        std::ofstream out(root / "extensions" / "acme" / "extension.json", std::ios::binary);
        out << R"JSON({
            "id": "acme.lang",
            "name": "Acme Language",
            "version": "1.0.0",
            "priority": 5,
            "languages": [
                { "id": "acme", "displayName": "Acme", "extensions": [".zz"],
                  "compilers": ["hela_missing_compiler"], "tools": ["hela_missing_tool"] },
                { "id": "cpp", "extensions": [".cpp"], "grammar": "c", "compilers": ["gcc"] }
            ]
        })JSON";
    }
    {
        // Same extension id, higher version at the same priority: replaces v1.0.0.
        // Loose JSON files directly inside the extensions directory are manifests too.
        std::ofstream out(root / "extensions" / "dup.json", std::ios::binary);
        out << R"JSON({
            "id": "acme.lang",
            "name": "Acme Language",
            "version": "2.1.0",
            "priority": 5,
            "languages": [
                { "id": "acme", "displayName": "Acme", "extensions": [".zz2"],
                  "filenames": ["AcmeFile"], "compilers": ["hela_missing_compiler"],
                  "tools": ["hela_missing_tool"] },
                { "id": "cpp", "extensions": [".cpp"], "grammar": "c", "compilers": ["gcc"] }
            ]
        })JSON";
    }
    {
        std::ofstream out(root / "extensions" / "broken.json", std::ios::binary);
        out << "{ this is not valid json";
    }

    hela::HelaConfig config;
    config.extensionsEnabled = true;
    config.compilerScanEnabled = false;
    hela::notifications().clear();

    ExtensionManager manager;
    manager.init(config, root);

    // Built-in language rules are available even before a compiler scan.
    {
        const auto rust = manager.languageForFilename("main.rs");
        REQUIRE(rust.has_value());
        REQUIRE(rust->languageId == "rust");
        REQUIRE(rust->extensionId == "hela.rust");
    }

    // The newer duplicate replaced the older manifest.
    const auto acmeRule = manager.languageForFilename("sample.zz2");
    REQUIRE(acmeRule.has_value());
    REQUIRE(acmeRule->languageId == "acme");
    REQUIRE(acmeRule->extensionId == "acme.lang");
    REQUIRE_FALSE(manager.languageForFilename("sample.zz").has_value());
    REQUIRE(manager.languageForFilename("AcmeFile").has_value());

    // The competing .cpp rule at lower priority lost to the built-in.
    const auto cppRule = manager.languageForFilename("main.cpp");
    REQUIRE(cppRule.has_value());
    REQUIRE(cppRule->extensionId == "hela.cpp");

    const auto conflicts = manager.conflicts();
    bool hasDuplicateIdConflict = false;
    bool hasPatternConflict = false;
    bool hasLanguageConflict = false;
    for (const auto& record : conflicts) {
        if (record.scope == "extension" && record.subject == "acme.lang" &&
            record.winner.find("2.1.0") != std::string::npos) {
            hasDuplicateIdConflict = true;
        }
        if (record.scope == "pattern" && record.subject == ".cpp" &&
            record.winner == "hela.cpp" && record.loser == "acme.lang") {
            hasPatternConflict = true;
        }
        if (record.scope == "language" && record.subject == "cpp" &&
            record.winner == "hela.cpp" && record.loser == "acme.lang") {
            hasLanguageConflict = true;
        }
    }
    REQUIRE(hasDuplicateIdConflict);
    REQUIRE(hasPatternConflict);
    REQUIRE(hasLanguageConflict);

    // Invalid manifests and conflicts are surfaced through notifications.
    bool hasManifestWarning = false;
    bool hasConflictWarning = false;
    for (const auto& entry : hela::notifications().snapshot()) {
        if (entry.severity == hela::NotificationSeverity::Warning &&
            entry.title.find("Extension manifest") != std::string::npos) {
            hasManifestWarning = true;
        }
        if (entry.severity == hela::NotificationSeverity::Warning &&
            entry.source == "Extensions" && entry.title.find("Conflict") != std::string::npos) {
            hasConflictWarning = true;
        }
    }
    REQUIRE(hasManifestWarning);
    REQUIRE(hasConflictWarning);

    // Disabling the extension removes its language rule; re-enabling restores it.
    REQUIRE(manager.setExtensionEnabled("acme.lang", false));
    manager.drainUi();
    REQUIRE_FALSE(manager.languageForFilename("sample.zz2").has_value());
    REQUIRE(manager.languageForFilename("main.cpp").has_value());
    REQUIRE_FALSE(manager.setExtensionEnabled("hela.no-such-ext", true));

    REQUIRE(manager.setExtensionEnabled("acme.lang", true));
    manager.drainUi();
    REQUIRE(manager.languageForFilename("sample.zz2").has_value());

    // Concurrent queries and reload requests keep the snapshot consistent.
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&manager, &failures]() {
            for (int k = 0; k < 60; ++k) {
                const auto rule = manager.languageForFilename("file.cpp");
                if (!rule || rule->extensionId != "hela.cpp") {
                    failures.fetch_add(1);
                }
                manager.requestReload();
            }
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }
    manager.drainUi();
    REQUIRE(failures.load() == 0);
    const auto afterRace = manager.languageForFilename("file.cpp");
    REQUIRE(afterRace.has_value());
    REQUIRE(afterRace->extensionId == "hela.cpp");

    // With compiler detection applied, the missing toolchain is reported.
    config.compilerScanEnabled = true;
    manager.init(config, root);
    manager.waitForCompilerScan();
    REQUIRE(manager.compilersScanned());
    const auto acmeLanguage = manager.languageById("acme");
    REQUIRE(acmeLanguage.has_value());
    REQUIRE_FALSE(acmeLanguage->compilerAvailable);
    REQUIRE(acmeLanguage->status.find("missing compiler") != std::string::npos);
    REQUIRE(acmeLanguage->status.find("hela_missing_compiler") != std::string::npos);
    REQUIRE_FALSE(manager.compilerForLanguage("acme").has_value());

    manager.shutdown();
    fs::remove_all(root);
}

TEST_CASE("Search engine handles literal, whole-word, regex and replacements", "[editor]") {
    using namespace hela::editor;

    const std::string text = "Alpha alpha alphabet ALPHA\nalpha_1\n";
    SearchOptions opts;
    REQUIRE(findMatches(text, "alpha", opts).size() == 5);

    SearchOptions caseSensitive;
    caseSensitive.caseSensitive = true;
    REQUIRE(findMatches(text, "alpha", caseSensitive).size() == 3);

    SearchOptions wholeWord;
    wholeWord.wholeWord = true;
    const auto wholeMatches = findMatches(text, "alpha", wholeWord);
    REQUIRE(wholeMatches.size() == 3);
    for (const auto& match : wholeMatches) {
        REQUIRE((match.start == 0 || match.start == 6 || match.start == 21));
    }

    caseSensitive.wholeWord = true;
    const auto exactWord = findMatches(text, "alpha", caseSensitive);
    REQUIRE(exactWord.size() == 1);
    REQUIRE(exactWord.front().start == 6);

    std::string replaced = text;
    size_t count = 0;
    REQUIRE(replaceAll(replaced, "alpha", "omega", wholeWord, &count) == 3);
    REQUIRE(count == 3);
    REQUIRE(replaced.find("Alpha") == std::string::npos);
    REQUIRE(replaced.find("omega omega alphabet omega\nalpha_1") != std::string::npos);

    const std::string emails = "a@b c@d";
    SearchOptions regexOpts;
    regexOpts.useRegex = true;
    const auto emailMatches = findMatches(emails, "(\\w+)@(\\w+)", regexOpts);
    REQUIRE(emailMatches.size() == 2);
    REQUIRE(emailMatches[0].start == 0);
    REQUIRE(emailMatches[0].length == 3);
    const auto replacedStrings = replacementStrings(emails, "(\\w+)@(\\w+)", "$2:$1", regexOpts);
    REQUIRE(replacedStrings.size() == 2);
    REQUIRE(replacedStrings[0] == "b:a");
    REQUIRE(replacedStrings[1] == "d:c");
    std::string regexOut = emails;
    REQUIRE(replaceAll(regexOut, "(\\w+)@(\\w+)", "$2:$1", regexOpts, &count) == 2);
    REQUIRE(regexOut == "b:a d:c");

    std::string invalidError;
    REQUIRE_FALSE(validateRegex("(unclosed", &invalidError));
    REQUIRE_FALSE(invalidError.empty());
    REQUIRE(findMatches("abc", "(unclosed", regexOpts).empty());

    const std::string lines = "one\ntwo\nthree";
    REQUIRE(offsetForLineColumn(lines, 2, 2) == 5);
    int line = 0;
    int column = 0;
    lineColumnForOffset(lines, 5, &line, &column);
    REQUIRE(line == 2);
    REQUIRE(column == 2);
    REQUIRE(offsetForLineColumn(lines, 99, 1) == 8); // clamps to the start of the last line
}

TEST_CASE("Pantheon data covers the nine realms, deities and timeline", "[pantheon]") {
    using namespace hela::ui::pantheon;

    const auto& realmList = realms();
    const auto& deityList = deities();
    const auto& events = timeline();

    REQUIRE(realmList.size() == 9);
    REQUIRE(deityList.size() >= 20);
    REQUIRE(events.size() >= 6);

    const char* expectedRealms[] = {
        "Asgard", "Alfheim", "Vanaheim", "Midgard", "Jotunheim",
        "Svartalfheim", "Niflheim", "Muspelheim", "Helheim"};
    for (const char* expected : expectedRealms) {
        bool found = false;
        for (const auto& realm : realmList) {
            if (realm.name == expected) {
                found = true;
                REQUIRE_FALSE(realm.ruler.empty());
                REQUIRE_FALSE(realm.description.empty());
                REQUIRE_FALSE(realm.deityIds.empty());
                for (const auto& id : realm.deityIds) {
                    REQUIRE(findDeity(id) != nullptr);
                }
                break;
            }
        }
        REQUIRE(found);
    }

    std::set<std::string> ids;
    for (const auto& deity : deityList) {
        REQUIRE_FALSE(deity.id.empty());
        REQUIRE_FALSE(deity.name.empty());
        REQUIRE_FALSE(deity.epithet.empty());
        REQUIRE_FALSE(deity.lore.empty());
        REQUIRE(findRealm(deity.realmId) != nullptr);
        REQUIRE(deity.portrait.rune >= 0);
        REQUIRE(deity.portrait.rune < 16);
        REQUIRE(ids.insert(deity.id).second);
    }

    const Deity* hela = findDeity("hela");
    REQUIRE(hela != nullptr);
    REQUIRE(hela->name == "Hela");
    REQUIRE(hela->lore.find("Loki") != std::string::npos);
    REQUIRE(hela->lore.find("Helheim") != std::string::npos);
    REQUIRE(hela->portrait.halfDead);

    const Realm* helheim = findRealm("helheim");
    REQUIRE(helheim != nullptr);
    REQUIRE(helheim->ruler == "Hela");
    REQUIRE(std::string(sourcesMarkdown()).find("Prose Edda") != std::string::npos);
}

TEST_CASE("Snippet engine expands placeholders, choices, variables and placement",
          "[editor][snippets]") {
    using namespace hela::editor;

    SnippetContext context;
    context.filename = "C:/work/project/main.rs";
    context.directory = "C:/work/project";
    context.clipboard = "clip";

    auto expanded = expandSnippet("if (${1:value}) {\n    ${2:body}\n}\n$0", context);
    REQUIRE(expanded.text == "if (value) {\n    body\n}\n");
    REQUIRE(expanded.placement.hasSelection);
    REQUIRE(expanded.placement.cursorStart == 4);
    REQUIRE(expanded.placement.cursorEnd == 9);
    REQUIRE(expanded.text.substr(expanded.placement.cursorStart,
                                 expanded.placement.cursorEnd - expanded.placement.cursorStart) ==
            "value");

    auto choice = expandSnippet("${1|public,private|}", context);
    REQUIRE(choice.text == "public");
    REQUIRE(choice.placement.hasSelection);

    auto vars = expandSnippet("${TM_FILENAME}|${TM_FILENAME_BASE}|${CLIPBOARD}", context);
    REQUIRE(vars.text == "main.rs|main|clip");

    auto escaped = expandSnippet(R"(VALUES (\$1, \$2))", context);
    REQUIRE(escaped.text == "VALUES ($1, $2)");

    auto dollar = expandSnippet("$${1:name}", context);
    REQUIRE(dollar.text == "$name");
    REQUIRE(dollar.placement.hasSelection);
    REQUIRE(dollar.placement.cursorStart == 1);
    REQUIRE(dollar.placement.cursorEnd == 5);

    auto final = expandSnippet("hello$0 world", context);
    REQUIRE(final.text == "hello world");
    REQUIRE_FALSE(final.placement.hasSelection);
    REQUIRE(final.placement.cursorStart == 5);

    auto nested = expandSnippet("${1:foo ${2:bar}}", context);
    REQUIRE(nested.text == "foo bar");
    REQUIRE(nested.placement.cursorStart == 0);
    REQUIRE(nested.placement.cursorEnd == 7);
}

TEST_CASE("Syntax profiles lex keywords, comments, strings and markup", "[syntax][profiles]") {
    using namespace hela::syntax;

    const auto spanFor = [](const std::vector<SyntaxSpan>& spans, std::string_view text,
                            std::string_view needle) -> const SyntaxSpan* {
        const size_t pos = text.find(needle);
        if (pos == std::string_view::npos) {
            return nullptr;
        }
        for (const auto& span : spans) {
            if (span.start <= pos && span.end >= pos + needle.size()) {
                return &span;
            }
        }
        return nullptr;
    };

    const SyntaxProfile* cpp = profileById("cpp");
    REQUIRE(cpp != nullptr);
    const std::string cppSource = "int main() { // hi\n\"str\" 0x1F return 0; }";
    const auto cppSpans = lexSource(*cpp, cppSource);
    REQUIRE(spanFor(cppSpans, cppSource, "int") != nullptr);
    REQUIRE(spanFor(cppSpans, cppSource, "int")->cls == SyntaxClass::Keyword);
    REQUIRE(spanFor(cppSpans, cppSource, "main")->cls == SyntaxClass::Function);
    REQUIRE(spanFor(cppSpans, cppSource, "// hi")->cls == SyntaxClass::Comment);
    REQUIRE(spanFor(cppSpans, cppSource, "\"str\"")->cls == SyntaxClass::String);
    REQUIRE(spanFor(cppSpans, cppSource, "0x1F")->cls == SyntaxClass::Number);
    REQUIRE(spanFor(cppSpans, cppSource, "return")->cls == SyntaxClass::Keyword);

    const SyntaxProfile* python = profileById("python");
    REQUIRE(python != nullptr);
    const std::string pySource = "# comment\n@decorator\ndef foo(x):\n    return \"hi\" 42";
    const auto pySpans = lexSource(*python, pySource);
    REQUIRE(spanFor(pySpans, pySource, "# comment")->cls == SyntaxClass::Comment);
    REQUIRE(spanFor(pySpans, pySource, "@decorator")->cls == SyntaxClass::Decorator);
    REQUIRE(spanFor(pySpans, pySource, "def")->cls == SyntaxClass::Keyword);
    REQUIRE(spanFor(pySpans, pySource, "foo")->cls == SyntaxClass::Function);
    REQUIRE(spanFor(pySpans, pySource, "\"hi\"")->cls == SyntaxClass::String);
    REQUIRE(spanFor(pySpans, pySource, "42")->cls == SyntaxClass::Number);

    const SyntaxProfile* rust = profileById("rust");
    REQUIRE(rust != nullptr);
    const std::string rustSource = "#[derive(Debug)]\nfn main() { let s = \"x\"; } // done";
    const auto rustSpans = lexSource(*rust, rustSource);
    REQUIRE(spanFor(rustSpans, rustSource, "#[derive(Debug)]")->cls == SyntaxClass::Decorator);
    REQUIRE(spanFor(rustSpans, rustSource, "fn")->cls == SyntaxClass::Keyword);
    REQUIRE(spanFor(rustSpans, rustSource, "\"x\"")->cls == SyntaxClass::String);
    REQUIRE(spanFor(rustSpans, rustSource, "// done")->cls == SyntaxClass::Comment);

    const SyntaxProfile* html = profileById("html");
    REQUIRE(html != nullptr);
    const std::string htmlSource = "<div class=\"gold\">Text</div>";
    const auto htmlSpans = lexSource(*html, htmlSource);
    REQUIRE(spanFor(htmlSpans, htmlSource, "div")->cls == SyntaxClass::Tag);
    REQUIRE(spanFor(htmlSpans, htmlSource, "class")->cls == SyntaxClass::Attribute);
    REQUIRE(spanFor(htmlSpans, htmlSource, "\"gold\"")->cls == SyntaxClass::String);

    const SyntaxProfile* markdown = profileById("markdown");
    REQUIRE(markdown != nullptr);
    const std::string mdSource = "# Title\n\n`code` and [link](url)\n";
    const auto mdSpans = lexSource(*markdown, mdSource);
    REQUIRE(spanFor(mdSpans, mdSource, "# Title")->cls == SyntaxClass::Keyword);
    REQUIRE(spanFor(mdSpans, mdSource, "`code`")->cls == SyntaxClass::String);

    const SyntaxProfile* yaml = profileById("yaml");
    REQUIRE(yaml != nullptr);
    const std::string yamlSource = "enabled: true\nname: \"hela\"\n";
    const auto yamlSpans = lexSource(*yaml, yamlSource);
    REQUIRE(spanFor(yamlSpans, yamlSource, "enabled")->cls == SyntaxClass::Attribute);
    REQUIRE(spanFor(yamlSpans, yamlSource, "true")->cls == SyntaxClass::Keyword);
    REQUIRE(spanFor(yamlSpans, yamlSource, "\"hela\"")->cls == SyntaxClass::String);

    const char* requiredProfiles[] = {
        "cpp", "csharp", "java", "javascript", "typescript", "python", "rust", "go", "elixir",
        "dart", "kotlin", "swift", "ruby", "php", "erlang", "scala", "fsharp", "vb", "objectivec",
        "lua", "r", "julia", "haskell", "clojure", "ocaml", "perl", "zig", "nim", "crystal",
        "pascal", "fortran", "cobol", "assembly", "groovy", "powershell", "batch", "sql", "shell",
        "html", "css", "json", "yaml", "toml", "xml", "markdown", "docker", "makefile", "cmake",
        "terraform", "graphql", "protobuf", "solidity", "nix", "gdscript", "prisma", "razor",
        "vue", "svelte", "astro", "qml"};
    for (const char* id : requiredProfiles) {
        REQUIRE(profileById(id) != nullptr);
    }
    REQUIRE(profileIds().size() >= 50);
}

TEST_CASE("LspManager parses completions and converts UTF-16 positions", "[lsp][manager]") {
    using namespace hela::lsp;

    nlohmann::json response = {
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"result", {
            {"isIncomplete", false},
            {"items", {
                {{"label", "print"}, {"kind", 3}, {"detail", "builtin"},
                 {"insertText", "print(${1:value})"}, {"insertTextFormat", 2}},
                {{"label", "println"}, {"insertText", "println!"}, {"insertTextFormat", 1}},
                {{"label", "sum"}, {"textEdit", {
                    {"range", {{"start", {{"line", 0}, {"character", 0}}},
                               {"end", {{"line", 0}, {"character", 3}}}}},
                    {"newText", "sum"}}}},
                {{"label", "print"}, {"insertText", "print(${1:value})"}, {"insertTextFormat", 2}}
            }}
        }}
    };
    const auto items = LspManager::parseCompletionResponse(response);
    REQUIRE(items.size() == 3);
    REQUIRE(items[0].label == "print");
    REQUIRE(items[0].isSnippet);
    REQUIRE(items[0].insertText == "print(${1:value})");
    REQUIRE_FALSE(items[1].isSnippet);
    REQUIRE(items[2].startLine == 0);
    REQUIRE(items[2].startCharacter == 0);
    REQUIRE(items[2].endLine == 0);
    REQUIRE(items[2].endCharacter == 3);
    REQUIRE(items[2].insertText == "sum");

    nlohmann::json arrayResponse;
    arrayResponse["result"] = nlohmann::json::array(
        {nlohmann::json{{"label", "alpha"}}, nlohmann::json{{"label", "beta"}}});
    REQUIRE(LspManager::parseCompletionResponse(arrayResponse).size() == 2);

    const std::string text = "ab\ncd\n";
    REQUIRE(LspManager::byteOffsetForPosition(text, 0, 0) == 0);
    REQUIRE(LspManager::byteOffsetForPosition(text, 0, 2) == 2);
    REQUIRE(LspManager::byteOffsetForPosition(text, 1, 0) == 3);
    REQUIRE(LspManager::byteOffsetForPosition(text, 1, 1) == 4);
    const std::string emoji = "\xF0\x9F\x98\x80x";
    REQUIRE(LspManager::byteOffsetForPosition(emoji, 0, 2) == 4);
    REQUIRE(LspManager::byteOffsetForPosition(emoji, 0, 3) == 5);
}

TEST_CASE("NotificationManager dismisses entries and clears severities", "[notifications]") {
    using hela::NotificationSeverity;
    auto& nm = hela::notifications();
    nm.clear();
    const uint64_t first = nm.post(NotificationSeverity::Info, "Extensions", "Loaded");
    const uint64_t second = nm.post(NotificationSeverity::Missing, "LSP", "clangd not found");
    nm.post(NotificationSeverity::Missing, "LSP", "gopls not found");
    nm.post(NotificationSeverity::Warning, "Extensions", "Conflict");
    REQUIRE(nm.counts().total == 4);

    REQUIRE(nm.dismiss(first));
    REQUIRE_FALSE(nm.dismiss(999999));
    REQUIRE(nm.counts().total == 3);
    REQUIRE(nm.snapshot().front().sequence == second);

    const size_t removed = nm.clearBySeverity(NotificationSeverity::Missing);
    REQUIRE(removed == 2);
    REQUIRE(nm.counts().total == 1);
    REQUIRE(nm.counts().missing == 0);
    REQUIRE(nm.counts().unseen <= 1);
    nm.clear();
}

TEST_CASE("CompilerDetector catalog exposes language servers, runtimes and tools",
          "[extensions][compilers]") {
    using namespace hela::ext;

    CompilerDetector detector;
    detector.refresh(false);
    const auto results = detector.results();
    REQUIRE(results.size() >= 100);

    const auto clangd = detector.find("clangd");
    REQUIRE(clangd.has_value());
    REQUIRE(clangd->kind == "lsp");
    REQUIRE(clangd->language == "cpp");

    const auto pyright = detector.find("pyright-langserver");
    REQUIRE(pyright.has_value());
    REQUIRE(pyright->kind == "lsp");
    REQUIRE(std::find(pyright->args.begin(), pyright->args.end(), "--stdio") !=
            pyright->args.end());

    const auto dotnet = detector.find("dotnet");
    REQUIRE(dotnet.has_value());
    REQUIRE(dotnet->kind == "compiler");
    for (const char* lang : {"csharp", "fsharp", "vb", "razor"}) {
        REQUIRE(std::find(dotnet->languages.begin(), dotnet->languages.end(), lang) !=
                dotnet->languages.end());
    }

    const auto docker = detector.find("docker");
    REQUIRE(docker.has_value());
    REQUIRE(docker->kind == "tool");

    const auto rails = detector.find("rails");
    REQUIRE(rails.has_value());
    REQUIRE(rails->kind == "build");

    for (const auto& info : results) {
        REQUIRE_FALSE(info.id.empty());
        REQUIRE_FALSE(info.language.empty());
        REQUIRE_FALSE(info.kind.empty());
        REQUIRE((info.available == !info.executable.empty()));
    }
}

TEST_CASE("Built-in extensions register languages, LSP servers and snippets",
          "[extensions][catalog]") {
    namespace fs = std::filesystem;
    using namespace hela::ext;

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path root = fs::temp_directory_path() /
                          ("hela-ext-catalog-" + std::to_string(static_cast<long long>(stamp)));
    fs::create_directories(root);
    {
        std::ofstream out(root / "package.json", std::ios::binary);
        out << R"({"dependencies":{"react":"^18.2.0","vue":"^3.4.0","@angular/core":"^17.0.0"}})";
    }

    hela::HelaConfig config;
    config.extensionsEnabled = true;
    config.compilerScanEnabled = false;
    ExtensionManager manager;
    manager.init(config, root);
    manager.drainUi();

    REQUIRE(manager.languages().size() >= 50);
    REQUIRE(manager.extensions().size() >= 100);
    REQUIRE(manager.allSnippets().size() >= 250);
    REQUIRE(manager.conflicts().empty());

    const auto expectLanguage = [&manager](const std::string& file, const std::string& language) {
        const auto rule = manager.languageForFilename(file);
        REQUIRE(rule.has_value());
        REQUIRE(rule->languageId == language);
    };
    expectLanguage("main.cpp", "cpp");
    expectLanguage("Program.cs", "csharp");
    expectLanguage("Main.java", "java");
    expectLanguage("app.jsx", "javascript");
    expectLanguage("app.tsx", "typescript");
    expectLanguage("main.py", "python");
    expectLanguage("main.rs", "rust");
    expectLanguage("main.go", "go");
    expectLanguage("app.ex", "elixir");
    expectLanguage("main.dart", "dart");
    expectLanguage("Main.kt", "kotlin");
    expectLanguage("App.swift", "swift");
    expectLanguage("app.rb", "ruby");
    expectLanguage("index.php", "php");
    expectLanguage("main.lua", "lua");
    expectLanguage("main.zig", "zig");
    expectLanguage("counter.sql", "sql");
    expectLanguage("run.sh", "shell");
    expectLanguage("index.html", "html");
    expectLanguage("style.scss", "css");
    expectLanguage("data.json", "json");
    expectLanguage("config.yaml", "yaml");
    expectLanguage("Cargo.toml", "toml");
    expectLanguage("notes.md", "markdown");
    expectLanguage("Dockerfile", "docker");
    expectLanguage("Makefile", "makefile");
    expectLanguage("CMakeLists.txt", "cmake");
    expectLanguage("main.tf", "terraform");
    expectLanguage("schema.proto", "protobuf");
    expectLanguage("query.graphql", "graphql");
    expectLanguage("Token.sol", "solidity");
    expectLanguage("flake.nix", "nix");
    expectLanguage("player.gd", "gdscript");
    expectLanguage("Page.razor", "razor");
    expectLanguage("View.qml", "qml");
    expectLanguage("schema.prisma", "prisma");
    expectLanguage("App.vue", "vue");
    expectLanguage("Widget.svelte", "svelte");
    expectLanguage("Page.astro", "astro");

    const auto hasSnippet = [&manager](const std::string& language, const std::string& prefix) {
        for (const auto& def : manager.snippetsForLanguage(language)) {
            if (def.prefix == prefix) {
                return true;
            }
        }
        return false;
    };
    REQUIRE(hasSnippet("cpp", "main"));
    REQUIRE(hasSnippet("python", "def"));
    REQUIRE(hasSnippet("rust", "test"));
    REQUIRE(hasSnippet("go", "http"));
    REQUIRE(hasSnippet("elixir", "defmodule"));
    REQUIRE(hasSnippet("dart", "stless"));
    REQUIRE(hasSnippet("csharp", "async"));
    REQUIRE(hasSnippet("javascript", "usestate"));
    REQUIRE(hasSnippet("typescript", "rfc"));
    REQUIRE(hasSnippet("vue", "sfc"));
    REQUIRE(hasSnippet("sql", "select"));

    const auto hasLsp = [&manager](const std::string& language, const std::string& id) {
        for (const auto& server : manager.lspServersForLanguage(language)) {
            if (server.id == id) {
                return true;
            }
        }
        return false;
    };
    REQUIRE(hasLsp("cpp", "clangd"));
    REQUIRE(hasLsp("python", "pylsp"));
    REQUIRE(hasLsp("typescript", "typescript-language-server"));
    REQUIRE(hasLsp("rust", "rust-analyzer"));
    REQUIRE(hasLsp("go", "gopls"));
    REQUIRE(hasLsp("csharp", "omnisharp"));
    REQUIRE(hasLsp("java", "jdtls"));
    REQUIRE(hasLsp("elixir", "elixir-ls"));
    REQUIRE(hasLsp("vue", "vue-language-server"));

    const auto mappings = manager.syntaxMappings();
    const auto hasMapping = [&mappings](const std::string& pattern, const std::string& grammar) {
        for (const auto& mapping : mappings) {
            if (mapping.pattern == pattern && mapping.grammar == grammar) {
                return true;
            }
        }
        return false;
    };
    REQUIRE(hasMapping(".cs", "csharp"));
    REQUIRE(hasMapping(".tsx", "typescript"));
    REQUIRE(hasMapping(".vue", "vue"));
    REQUIRE(hasMapping("dockerfile", "docker"));
    REQUIRE(hasMapping("cmakelists.txt", "cmake"));

    REQUIRE(manager.extensionDetected("hela.react"));
    REQUIRE(manager.extensionDetected("hela.angular"));
    REQUIRE(manager.extensionDetected("hela.vue"));

    REQUIRE(manager.setExtensionEnabled("hela.react", false));
    manager.drainUi();
    REQUIRE_FALSE(hasSnippet("javascript", "usestate"));
    REQUIRE(manager.setExtensionEnabled("hela.react", true));
    manager.drainUi();
    REQUIRE(hasSnippet("javascript", "usestate"));

    REQUIRE(manager.setExtensionEnabled("hela.rust", false));
    manager.drainUi();
    REQUIRE_FALSE(manager.languageForFilename("main.rs").has_value());
    REQUIRE(manager.setExtensionEnabled("hela.rust", true));
    manager.drainUi();
    REQUIRE(manager.languageForFilename("main.rs").has_value());

    manager.shutdown();
    fs::remove_all(root);
}

TEST_CASE("Framework packs detect project markers across ecosystems", "[extensions][frameworks]") {
    namespace fs = std::filesystem;
    using namespace hela::ext;

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path root = fs::temp_directory_path() /
                          ("hela-ext-frameworks-" + std::to_string(static_cast<long long>(stamp)));
    fs::create_directories(root / ".github" / "workflows");
    const auto write = [&root](const std::string& rel, const std::string& content) {
        std::ofstream out(root / rel, std::ios::binary);
        out << content;
    };
    write("package.json",
          R"({"dependencies":{"react":"18","vue":"3","@angular/core":"17","next":"14","express":"4",)"
          R"("fastify":"4","@nestjs/core":"10","tailwindcss":"3","bootstrap":"5","electron":"30","react-native":"0.74"}})");
    write("next.config.js", "module.exports = {};");
    write("nuxt.config.ts", "export default {};");
    write("svelte.config.js", "export default {};");
    write("astro.config.mjs", "export default {};");
    write("vite.config.ts", "export default {};");
    write("ionic.config.json", "{}");
    write("requirements.txt", "flask\nfastapi\ndjango\ncelery\nsqlalchemy\npytest\n");
    write("go.mod",
          "module app\nrequire github.com/gin-gonic/gin v1\nrequire github.com/labstack/echo/v4 v4\n"
          "require github.com/gofiber/fiber/v2 v2\nrequire github.com/go-chi/chi/v5 v5\n"
          "require google.golang.org/grpc v1\n");
    write("Cargo.toml",
          "[dependencies]\naxum = \"0.7\"\nactix-web = \"4\"\nrocket = \"0.5\"\n"
          "tokio = \"1\"\ntauri = \"1\"\n");
    write("pom.xml", "<project>spring-boot quarkus micronaut</project>");
    write("pubspec.yaml", "name: app\ndependencies:\n  flutter:\n    sdk: flutter\n");
    write("composer.json", R"({"require":{"laravel/framework":"11","symfony/framework-bundle":"7"}})");
    write("Gemfile", "gem \"rails\"");
    write("mix.exs", "defp deps do [:phoenix] end");
    write("Chart.yaml", "apiVersion: v2\nname: app");
    write("ansible.cfg", "[defaults]");
    write(".github/workflows/ci.yml", "name: CI");
    write("app.csproj", "<Project Sdk=\"Microsoft.NET.Sdk.Web\"><PropertyGroup><UseMaui>true</UseMaui></PropertyGroup></Project>");
    write("Counter.razor", "<div>@code { }</div>");
    write("AndroidManifest.xml", "<manifest />");
    write("service.proto", "syntax = \"proto3\";");
    write("foundry.toml", "[profile.default]");
    write("hardhat.config.ts", "export default {};");
    write("app.pro", "SOURCES += main.cpp");
    write("view.qml", "import QtQuick");
    write("Game.uproject", "{}");
    write("docker-compose.yml", "services:\n  db:\n    image: postgres:16\n");
    write("App.swift", "import SwiftUI");

    hela::HelaConfig config;
    config.extensionsEnabled = true;
    config.compilerScanEnabled = false;
    ExtensionManager manager;
    manager.init(config, root);
    manager.drainUi();

    const char* expected[] = {
        "hela.react", "hela.angular", "hela.vue", "hela.svelte", "hela.astro", "hela.nextjs",
        "hela.nuxt", "hela.vite", "hela.tailwind", "hela.bootstrap", "hela.electron",
        "hela.reactnative", "hela.ionic", "hela.node", "hela.express", "hela.fastify",
        "hela.nestjs", "hela.django", "hela.flask", "hela.fastapi", "hela.celery",
        "hela.sqlalchemy", "hela.pytest", "hela.gin", "hela.echo", "hela.fiber", "hela.chi",
        "hela.grpc", "hela.axum", "hela.actix", "hela.rocket", "hela.tokio", "hela.tauri",
        "hela.dotnet", "hela.aspnet", "hela.blazor", "hela.maui", "hela.spring", "hela.quarkus",
        "hela.micronaut", "hela.android", "hela.flutter", "hela.swiftui", "hela.rails",
        "hela.laravel", "hela.symfony", "hela.phoenix", "hela.kubernetes", "hela.ansible",
        "hela.githubactions", "hela.foundry", "hela.hardhat", "hela.qt", "hela.unreal",
        "hela.postgres"};
    for (const char* id : expected) {
        if (!manager.extensionDetected(id)) {
            FAIL("expected framework detection: " << id);
        }
    }

    // Detected framework snippets join their host language; absent ones stay out.
    const auto hasSnippet = [&manager](const std::string& language, const std::string& prefix) {
        for (const auto& def : manager.snippetsForLanguage(language)) {
            if (def.prefix == prefix) {
                return true;
            }
        }
        return false;
    };
    REQUIRE(hasSnippet("javascript", "usestate"));
    REQUIRE(hasSnippet("typescript", "controller"));
    REQUIRE(hasSnippet("python", "model"));
    REQUIRE(hasSnippet("python", "task"));
    REQUIRE(hasSnippet("go", "handler"));
    REQUIRE(hasSnippet("rust", "tonic"));
    REQUIRE(hasSnippet("csharp", "dbcontext"));
    REQUIRE(hasSnippet("elixir", "liveview"));
    REQUIRE(hasSnippet("yaml", "deployment"));
    REQUIRE(hasSnippet("solidity", "test"));

    manager.shutdown();
    fs::remove_all(root);
}









