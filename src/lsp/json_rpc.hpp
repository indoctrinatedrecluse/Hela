#pragma once

#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace hela::lsp {

/// Encode a JSON-RPC 2.0 payload using LSP's `Content-Length` header framing.
std::string frameMessage(const nlohmann::json& payload);

/// Attempt to extract one complete LSP-framed JSON message from `buffer`.
/// On success, removes the consumed bytes from `buffer` and returns the parsed JSON.
std::optional<nlohmann::json> tryPopMessage(std::string& buffer);

} // namespace hela::lsp
