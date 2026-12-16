#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "bridge/continuity_bridge.hpp"
#include "continuity/continuity_engine.hpp"
#include "continuity/continuity_store.hpp"
#include "continuity/text_diff.hpp"
#include "core/config.hpp"
#include "core/logger.hpp"
#include "core/notifications.hpp"
#include "extensions/compiler_detector.hpp"
#include "extensions/conflict_resolver.hpp"
#include "extensions/extension_manager.hpp"
#include "git/git_service.hpp"
#include "lsp/json_rpc.hpp"
#include "lsp/lsp_client.hpp"
#include "lsp/lsp_transport.hpp"
#include "script/lua_host.hpp"
#include "search/fuzzy_matcher.hpp"
#include "search/project_search.hpp"
#include "search/workspace_index.hpp"
#include "syntax/tree_sitter_session.hpp"
#include "ui/pane_splitter.hpp"

#include <vterm.h>
#include <zep/buffer.h>
#include <zep/display.h>
#include <zep/editor.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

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









