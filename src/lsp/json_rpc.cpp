#include "lsp/json_rpc.hpp"

#include <charconv>
#include <string_view>

namespace hela::lsp {

std::string frameMessage(const nlohmann::json& payload) {
    const std::string body = payload.dump();
    return "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
}

std::optional<nlohmann::json> tryPopMessage(std::string& buffer) {
    constexpr std::string_view kHeaderSep = "\r\n\r\n";
    constexpr std::string_view kContentLen = "Content-Length:";

    const size_t headerEnd = buffer.find(kHeaderSep);
    if (headerEnd == std::string::npos) {
        return std::nullopt;
    }

    const std::string_view headers(buffer.data(), headerEnd);
    const size_t clPos = headers.find(kContentLen);
    if (clPos == std::string_view::npos) {
        return std::nullopt;
    }

    size_t valStart = clPos + kContentLen.size();
    while (valStart < headers.size() && (headers[valStart] == ' ' || headers[valStart] == '\t')) {
        ++valStart;
    }

    size_t contentLength = 0;
    const auto [ptr, ec] = std::from_chars(
        headers.data() + valStart, headers.data() + headers.size(), contentLength);
    if (ec != std::errc{}) {
        return std::nullopt;
    }

    const size_t bodyStart = headerEnd + kHeaderSep.size();
    if (buffer.size() < bodyStart + contentLength) {
        return std::nullopt;
    }

    const std::string body = buffer.substr(bodyStart, contentLength);
    buffer.erase(0, bodyStart + contentLength);

    try {
        return nlohmann::json::parse(body);
    } catch (const nlohmann::json::parse_error&) {
        return std::nullopt;
    }
}

} // namespace hela::lsp
