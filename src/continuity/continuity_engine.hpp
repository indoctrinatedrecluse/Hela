#pragma once

#include <continuity_engine.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace hela::continuity {

/// Negotiated capabilities of the loaded Continuity C ABI library.
struct EngineCapabilities {
    uint16_t abiMajor = 0;
    uint16_t abiMinor = 0;
    uint16_t sdkMajor = 0;
    uint16_t sdkMinor = 0;
    uint16_t sdkPatch = 0;
    uint64_t flags = 0;

    /// "0.2.41 (ABI 1.0)" style description for status surfaces.
    std::string versionString() const;
};

/// 0-based source caret: same shape as ContinuityEnginePosition.
struct EngineCaret {
    uint32_t line = 0;
    uint32_t byteInLine = 0;
};

/// Edit delta reported by continuity_engine_deltas_since.
struct EngineDelta {
    size_t at = 0;
    size_t removedBytes = 0;
    size_t insertedBytes = 0;
};

extern "C" void helaContinuityChangeTrampoline(void* userData, uint64_t revision);

/// Thin RAII wrapper around the Continuity notes engine C ABI (ABI major 1).
/// The library is resolved at runtime (continuity_engine.dll / libcontinuity_engine.so)
/// so Hela builds and runs without the SDK present; isAvailable() reports the outcome.
/// SDK ownership rules: the creating thread owns the handle, destroy runs exactly once
/// on that thread, and engine calls inside the change callback are rejected.
class ContinuityEngine {
public:
    static bool isAvailable();
    static std::string loadError();
    static std::string libraryPath();
    static std::optional<EngineCapabilities> capabilities();
    static std::string lastError();

    ContinuityEngine();
    ~ContinuityEngine();

    ContinuityEngine(const ContinuityEngine&) = delete;
    ContinuityEngine& operator=(const ContinuityEngine&) = delete;

    bool open(const std::string& initialText, uint64_t revision = 0, std::string* outError = nullptr);
    void close();
    bool isOpen() const { return m_handle != nullptr; }

    std::optional<std::string> text() const;

    /// UTF-16 mirroring path (CONTINUITY_ENGINE_CAP_UTF16). These ABI symbols are
    /// optional; utf16Supported() reports whether the loaded library exports them.
    static bool utf16Supported();
    bool openUtf16(const std::u16string& initialText, uint64_t revision = 0,
                   std::string* outError = nullptr);
    bool insertUtf16(const std::u16string& text, int64_t timestampMs);
    std::optional<std::u16string> snapshotUtf16() const;

    std::optional<uint64_t> revision() const;
    bool setCarets(const std::vector<EngineCaret>& carets);
    std::optional<std::vector<EngineCaret>> carets() const;

    bool insertUtf8(const std::string& text, int64_t timestampMs);
    bool deleteBackward(int64_t timestampMs);
    bool undo(int64_t timestampMs);
    bool redo(int64_t timestampMs);
    bool redoAlternate(int64_t timestampMs);
    std::optional<std::vector<EngineDelta>> deltasSince(uint64_t sinceRevision) const;

    /// Registers a post-mutation callback. The callback receives the accepted revision
    /// and must only record it: re-entering the engine from inside the callback is an error.
    void setChangeCallback(std::function<void(uint64_t)> callback);
    uint64_t callbackRevision() const { return m_callbackRevision; }
    uint64_t callbackCount() const { return m_callbackCount; }

private:
    friend void helaContinuityChangeTrampoline(void* userData, uint64_t revision);

    ContinuityEngineHandle* m_handle = nullptr;
    std::function<void(uint64_t)> m_callback;
    uint64_t m_callbackRevision = 0;
    uint64_t m_callbackCount = 0;
};

} // namespace hela::continuity
