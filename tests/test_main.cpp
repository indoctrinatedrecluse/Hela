#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "core/logger.hpp"
#include "lsp/json_rpc.hpp"
#include "syntax/tree_sitter_session.hpp"

#include <zep/buffer.h>
#include <zep/display.h>
#include <zep/editor.h>

#include <filesystem>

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

TEST_CASE("TreeSitterSession initializes cleanly without a language", "[syntax]") {
    hela::syntax::TreeSitterSession session;
    REQUIRE_FALSE(session.hasLanguage());
    REQUIRE_FALSE(session.parse("int main() { return 0; }"));
    REQUIRE(session.tree() == nullptr);
}

TEST_CASE("Zep headless editor initializes buffer with ZepDisplayNull", "[zep]") {
    Zep::ZepEditor editor(new Zep::ZepDisplayNull(), std::filesystem::current_path(),
                          Zep::ZepEditorFlags::DisableThreads);
    auto* buf = editor.InitWithText("test.cpp", "int x = 1;\n");
    REQUIRE(buf != nullptr);
    REQUIRE(buf->GetName() == "test.cpp");
    REQUIRE(editor.GetActiveBuffer() == buf);
}
