#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace hela::continuity {

/// A single contiguous UTF-8 edit turning one text snapshot into another.
/// Mirrors what the Continuity C ABI can replay with caret edits:
/// DeleteBack removes exactly one Unicode scalar per call, InsertText inserts at the caret.
struct TextPatch {
    size_t offset = 0;       // byte offset in the previous text
    size_t removedBytes = 0; // bytes removed at `offset`
    size_t removedChars = 0; // Unicode scalars in the removed region (DeleteBack calls)
    std::string inserted;    // UTF-8 text inserted at `offset`
};

/// A 0-based source position: line number plus UTF-8 byte offset within the line.
/// Matches ContinuityEnginePosition and the engine's ropey line split (`\n` terminated lines).
struct TextPosition {
    uint32_t line = 0;
    uint32_t byteInLine = 0;
};

/// True when `text` is well-formed UTF-8 (required by continuity_engine_create/insert_utf8).
bool isValidUtf8(const std::string& text);

/// Number of Unicode scalar values in a UTF-8 string (continuation bytes skipped).
size_t countUtf8Chars(const std::string& text);

/// Compute the minimal single-region patch that turns `before` into `after`.
/// Returns std::nullopt when both strings are already equal.
std::optional<TextPatch> computePatch(const std::string& before, const std::string& after);

/// Apply a patch produced by computePatch or read from the journal.
/// Fails (leaving `text` untouched) when offset/removedBytes are out of range.
bool applyPatch(std::string& text, size_t offset, size_t removedBytes, const std::string& inserted);

/// Convert a byte offset into a {line, byteInLine} position (clamped to the text and
/// backed up to a UTF-8 boundary so the Continuity engine always accepts it).
TextPosition positionForByteOffset(const std::string& text, size_t byteOffset);

/// Convert a {line, byteInLine} position back into a byte offset (clamped; never splits a scalar).
size_t byteOffsetForPosition(const std::string& text, TextPosition position);

} // namespace hela::continuity
