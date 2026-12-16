#include "continuity/text_diff.hpp"

#include <algorithm>

namespace hela::continuity {

namespace {

bool isContinuationByte(unsigned char value) {
    return (value & 0xC0) == 0x80;
}

size_t countCharsInRange(const std::string& text, size_t begin, size_t end) {
    size_t count = 0;
    for (size_t i = begin; i < end; ++i) {
        if (!isContinuationByte(static_cast<unsigned char>(text[i]))) {
            ++count;
        }
    }
    return count;
}

} // namespace

bool isValidUtf8(const std::string& text) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
    const size_t size = text.size();
    size_t i = 0;
    while (i < size) {
        const unsigned char lead = bytes[i];
        if (lead < 0x80) {
            ++i;
            continue;
        }

        size_t extra = 0;
        if ((lead & 0xE0) == 0xC0) {
            if (lead < 0xC2) {
                return false; // overlong two-byte form
            }
            extra = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            extra = 2;
        } else if ((lead & 0xF8) == 0xF0) {
            if (lead > 0xF4) {
                return false; // beyond U+10FFFF
            }
            extra = 3;
        } else {
            return false;
        }

        if (size - i <= extra) {
            return false; // truncated sequence
        }
        for (size_t k = 1; k <= extra; ++k) {
            if (!isContinuationByte(bytes[i + k])) {
                return false;
            }
        }
        if (extra == 2) {
            const unsigned char second = bytes[i + 1];
            if (lead == 0xE0 && second < 0xA0) {
                return false; // overlong three-byte form
            }
            if (lead == 0xED && second >= 0xA0) {
                return false; // UTF-16 surrogate half
            }
        } else if (extra == 3) {
            const unsigned char second = bytes[i + 1];
            if (lead == 0xF0 && second < 0x90) {
                return false; // overlong four-byte form
            }
            if (lead == 0xF4 && second >= 0x90) {
                return false; // beyond U+10FFFF
            }
        }
        i += extra + 1;
    }
    return true;
}

size_t countUtf8Chars(const std::string& text) {
    return countCharsInRange(text, 0, text.size());
}

std::optional<TextPatch> computePatch(const std::string& before, const std::string& after) {
    if (before == after) {
        return std::nullopt;
    }

    const size_t beforeSize = before.size();
    const size_t afterSize = after.size();

    // Longest common prefix, backed up to a UTF-8 boundary in both texts.
    const size_t maxPrefix = std::min(beforeSize, afterSize);
    size_t prefix = 0;
    while (prefix < maxPrefix && before[prefix] == after[prefix]) {
        ++prefix;
    }
    while (prefix > 0 && prefix < beforeSize &&
           isContinuationByte(static_cast<unsigned char>(before[prefix]))) {
        --prefix;
    }

    // Longest common suffix that does not overlap the prefix, aligned to a boundary.
    const size_t maxSuffix = std::min(beforeSize - prefix, afterSize - prefix);
    size_t suffix = 0;
    while (suffix < maxSuffix &&
           before[beforeSize - 1 - suffix] == after[afterSize - 1 - suffix]) {
        ++suffix;
    }
    while (suffix > 0 &&
           isContinuationByte(static_cast<unsigned char>(before[beforeSize - suffix]))) {
        --suffix;
    }

    TextPatch patch;
    patch.offset = prefix;
    patch.removedBytes = beforeSize - prefix - suffix;
    patch.removedChars = countCharsInRange(before, prefix, beforeSize - suffix);
    patch.inserted = after.substr(prefix, afterSize - prefix - suffix);
    return patch;
}

bool applyPatch(std::string& text, size_t offset, size_t removedBytes, const std::string& inserted) {
    if (offset > text.size() || removedBytes > text.size() - offset) {
        return false;
    }
    text.replace(offset, removedBytes, inserted);
    return true;
}

TextPosition positionForByteOffset(const std::string& text, size_t byteOffset) {
    if (byteOffset > text.size()) {
        byteOffset = text.size();
    }
    while (byteOffset > 0 && byteOffset < text.size() &&
           isContinuationByte(static_cast<unsigned char>(text[byteOffset]))) {
        --byteOffset;
    }

    uint32_t line = 0;
    size_t lineStart = 0;
    for (size_t i = 0; i < byteOffset; ++i) {
        if (text[i] == '\n') {
            ++line;
            lineStart = i + 1;
        }
    }
    return TextPosition{line, static_cast<uint32_t>(byteOffset - lineStart)};
}

size_t byteOffsetForPosition(const std::string& text, TextPosition position) {
    size_t lineStart = 0;
    if (position.line > 0) {
        size_t searchFrom = 0;
        for (uint32_t line = 0; line < position.line; ++line) {
            const size_t newline = text.find('\n', searchFrom);
            if (newline == std::string::npos) {
                return text.size();
            }
            lineStart = newline + 1;
            searchFrom = newline + 1;
        }
    }

    size_t offset = lineStart + position.byteInLine;
    if (offset > text.size()) {
        offset = text.size();
    }
    while (offset > lineStart && offset < text.size() &&
           isContinuationByte(static_cast<unsigned char>(text[offset]))) {
        --offset;
    }
    return offset;
}

} // namespace hela::continuity
