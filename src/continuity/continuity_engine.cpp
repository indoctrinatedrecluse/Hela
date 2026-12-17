#include "continuity/continuity_engine.hpp"

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <type_traits>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#endif

namespace hela::continuity {

extern "C" void helaContinuityChangeTrampoline(void* userData, uint64_t revision) {
    auto* engine = static_cast<ContinuityEngine*>(userData);
    if (!engine) {
        return;
    }
    engine->m_callbackRevision = revision;
    ++engine->m_callbackCount;
    if (engine->m_callback) {
        engine->m_callback(revision);
    }
}

namespace {

#if defined(_WIN32)
using LibraryHandle = HMODULE;
constexpr const char* kLibraryName = "continuity_engine.dll";
#else
using LibraryHandle = void*;
constexpr const char* kLibraryName = "libcontinuity_engine.so";
#endif

using FnCapabilities = ContinuityEngineStatus (*)(ContinuityEngineCapabilities*);
using FnCreateUtf8 =
    ContinuityEngineStatus (*)(uint16_t, const uint8_t*, size_t, uint64_t, ContinuityEngineHandle**);
using FnDestroy = ContinuityEngineStatus (*)(ContinuityEngineHandle*);
using FnSetChangeCallback =
    ContinuityEngineStatus (*)(ContinuityEngineHandle*, ContinuityEngineChangeCallback, void*);
using FnSetCarets =
    ContinuityEngineStatus (*)(ContinuityEngineHandle*, const ContinuityEnginePosition*, size_t);
using FnInsertUtf8 = ContinuityEngineStatus (*)(ContinuityEngineHandle*, const uint8_t*, size_t, int64_t);
using FnDeleteBackward = ContinuityEngineStatus (*)(ContinuityEngineHandle*, int64_t);
using FnUndo = ContinuityEngineStatus (*)(ContinuityEngineHandle*, int64_t);
using FnRedo = ContinuityEngineStatus (*)(ContinuityEngineHandle*, int64_t);
using FnRedoAlternate = ContinuityEngineStatus (*)(ContinuityEngineHandle*, int64_t);
using FnSnapshotUtf8 =
    ContinuityEngineStatus (*)(const ContinuityEngineHandle*, ContinuityEngineString*);
using FnCreateUtf16 =
    ContinuityEngineStatus (*)(uint16_t, const uint16_t*, size_t, uint64_t, ContinuityEngineHandle**);
using FnInsertUtf16 =
    ContinuityEngineStatus (*)(ContinuityEngineHandle*, const uint16_t*, size_t, int64_t);
using FnSnapshotUtf16 =
    ContinuityEngineStatus (*)(const ContinuityEngineHandle*, ContinuityEngineUtf16String*);
using FnUtf16StringFree = ContinuityEngineStatus (*)(ContinuityEngineUtf16String);
using FnRevision = ContinuityEngineStatus (*)(const ContinuityEngineHandle*, uint64_t*);
using FnCarets =
    ContinuityEngineStatus (*)(const ContinuityEngineHandle*, ContinuityEnginePosition**, size_t*);
using FnDeltasSince = ContinuityEngineStatus (*)(const ContinuityEngineHandle*, uint64_t,
                                                 ContinuityEngineDelta**, size_t*);
using FnStringFree = ContinuityEngineStatus (*)(ContinuityEngineString);
using FnCaretsFree = ContinuityEngineStatus (*)(ContinuityEnginePosition*, size_t);
using FnDeltasFree = ContinuityEngineStatus (*)(ContinuityEngineDelta*, size_t);
using FnLastErrorUtf8 = ContinuityEngineStatus (*)(uint8_t*, size_t, size_t*);

struct EngineLibrary {
    LibraryHandle handle = nullptr;
    std::string path;
    std::string error;
    bool available = false;

    FnCapabilities capabilities = nullptr;
    FnCreateUtf8 createUtf8 = nullptr;
    FnDestroy destroy = nullptr;
    FnSetChangeCallback setChangeCallback = nullptr;
    FnSetCarets setCarets = nullptr;
    FnInsertUtf8 insertUtf8 = nullptr;
    FnDeleteBackward deleteBackward = nullptr;
    FnUndo undo = nullptr;
    FnRedo redo = nullptr;
    FnRedoAlternate redoAlternate = nullptr;
    FnSnapshotUtf8 snapshotUtf8 = nullptr;
    FnCreateUtf16 createUtf16 = nullptr;
    FnInsertUtf16 insertUtf16 = nullptr;
    FnSnapshotUtf16 snapshotUtf16 = nullptr;
    FnUtf16StringFree utf16StringFree = nullptr;
    FnRevision revision = nullptr;
    FnCarets carets = nullptr;
    FnDeltasSince deltasSince = nullptr;
    FnStringFree stringFree = nullptr;
    FnCaretsFree caretsFree = nullptr;
    FnDeltasFree deltasFree = nullptr;
    FnLastErrorUtf8 lastErrorUtf8 = nullptr;
};

LibraryHandle openLibrary(const std::string& path) {
#if defined(_WIN32)
    std::string native = path;
    for (char& c : native) {
        if (c == '/') {
            c = '\\';
        }
    }
    return LoadLibraryA(native.c_str());
#else
    return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}

void closeLibrary(LibraryHandle handle) {
    if (!handle) {
        return;
    }
#if defined(_WIN32)
    FreeLibrary(handle);
#else
    dlclose(handle);
#endif
}

void* resolveSymbol(LibraryHandle handle, const char* name) {
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(handle, name));
#else
    return dlsym(handle, name);
#endif
}

std::string environmentVariable(const char* name) {
#if defined(_WIN32)
    char* value = nullptr;
    size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || !value) {
        return {};
    }
    std::string result(value);
    std::free(value);
    return result;
#else
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
#endif
}

std::vector<std::string> candidateLibraryPaths() {
    std::vector<std::string> candidates;
    if (const std::string env = environmentVariable("HELA_CONTINUITY_DLL"); !env.empty()) {
        candidates.emplace_back(env);
    }

#if defined(_WIN32)
    char modulePath[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, modulePath, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        std::string exePath(modulePath, length);
        const size_t slash = exePath.find_last_of("\\/");
        if (slash != std::string::npos) {
            candidates.push_back(exePath.substr(0, slash + 1) + kLibraryName);
        }
    }
#elif defined(__APPLE__)
    char exePath[4096] = {};
    uint32_t exeSize = sizeof(exePath);
    if (_NSGetExecutablePath(exePath, &exeSize) == 0) {
        std::string exe(exePath);
        const size_t slash = exe.find_last_of('/');
        if (slash != std::string::npos) {
            candidates.push_back(exe.substr(0, slash + 1) + kLibraryName);
        }
    }
#else
    char exePath[4096] = {};
    const ssize_t length = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
    if (length > 0) {
        std::string exe(exePath, static_cast<size_t>(length));
        const size_t slash = exe.find_last_of('/');
        if (slash != std::string::npos) {
            candidates.push_back(exe.substr(0, slash + 1) + kLibraryName);
        }
    }
#endif

#if defined(HELA_CONTINUITY_DLL_PATH)
    candidates.emplace_back(HELA_CONTINUITY_DLL_PATH);
#endif
    candidates.emplace_back(kLibraryName);
    return candidates;
}

EngineLibrary& engineLibrary() {
    static EngineLibrary library;
    static std::once_flag once;
    std::call_once(once, []() {
        for (const auto& candidate : candidateLibraryPaths()) {
            LibraryHandle handle = openLibrary(candidate);
            if (!handle) {
                continue;
            }

            EngineLibrary loaded;
            loaded.handle = handle;
            loaded.path = candidate;

            std::vector<std::string> missing;
            auto resolve = [&](const char* name) -> void* {
                void* symbol = resolveSymbol(handle, name);
                if (!symbol) {
                    missing.emplace_back(name);
                }
                return symbol;
            };
            auto assign = [&](const char* name, auto& target) {
                target = reinterpret_cast<std::remove_reference_t<decltype(target)>>(resolve(name));
            };

            assign("continuity_engine_capabilities", loaded.capabilities);
            assign("continuity_engine_create_utf8", loaded.createUtf8);
            assign("continuity_engine_destroy", loaded.destroy);
            assign("continuity_engine_set_change_callback", loaded.setChangeCallback);
            assign("continuity_engine_set_carets", loaded.setCarets);
            assign("continuity_engine_insert_utf8", loaded.insertUtf8);
            assign("continuity_engine_delete_backward", loaded.deleteBackward);
            assign("continuity_engine_undo", loaded.undo);
            assign("continuity_engine_redo", loaded.redo);
            assign("continuity_engine_redo_alternate", loaded.redoAlternate);
            assign("continuity_engine_snapshot_utf8", loaded.snapshotUtf8);
            assign("continuity_engine_revision", loaded.revision);
            assign("continuity_engine_carets", loaded.carets);
            assign("continuity_engine_deltas_since", loaded.deltasSince);
            assign("continuity_engine_string_free", loaded.stringFree);
            assign("continuity_engine_carets_free", loaded.caretsFree);
            assign("continuity_engine_deltas_free", loaded.deltasFree);
            assign("continuity_engine_last_error_utf8", loaded.lastErrorUtf8);

            // Optional CAP_UTF16 symbols: resolved directly (not via `resolve`) so an SDK
            // lacking them still loads; utf16Supported() gates the UTF-16 mirroring path.
            loaded.createUtf16 = reinterpret_cast<FnCreateUtf16>(
                resolveSymbol(handle, "continuity_engine_create_utf16"));
            loaded.insertUtf16 = reinterpret_cast<FnInsertUtf16>(
                resolveSymbol(handle, "continuity_engine_insert_utf16"));
            loaded.snapshotUtf16 = reinterpret_cast<FnSnapshotUtf16>(
                resolveSymbol(handle, "continuity_engine_snapshot_utf16"));
            loaded.utf16StringFree = reinterpret_cast<FnUtf16StringFree>(
                resolveSymbol(handle, "continuity_engine_utf16_string_free"));

            if (!missing.empty()) {
                std::string message = "library '" + candidate + "' is missing: ";
                for (size_t i = 0; i < missing.size(); ++i) {
                    if (i > 0) {
                        message += ", ";
                    }
                    message += missing[i];
                }
                if (library.error.empty()) {
                    library.error = message;
                }
                closeLibrary(handle);
                continue;
            }

            ContinuityEngineCapabilities caps{};
            if (loaded.capabilities(&caps) != CONTINUITY_ENGINE_OK ||
                caps.abi_major != CONTINUITY_ENGINE_ABI_MAJOR) {
                if (library.error.empty()) {
                    library.error = "library '" + candidate + "' reports unsupported ABI major " +
                                    std::to_string(caps.abi_major) + " (need " +
                                    std::to_string(CONTINUITY_ENGINE_ABI_MAJOR) + ")";
                }
                closeLibrary(handle);
                continue;
            }

            loaded.available = true;
            library = loaded;
            return;
        }

        if (library.error.empty()) {
            library.error = std::string("Continuity engine library not found (set HELA_CONTINUITY_DLL, "
                                        "place ") +
                            kLibraryName + " next to the executable, or let CMake fetch the SDK)";
        }
    });
    return library;
}

} // namespace

std::string EngineCapabilities::versionString() const {
    return std::to_string(sdkMajor) + "." + std::to_string(sdkMinor) + "." +
           std::to_string(sdkPatch) + " (ABI " + std::to_string(abiMajor) + "." +
           std::to_string(abiMinor) + ")";
}

bool ContinuityEngine::isAvailable() {
    return engineLibrary().available;
}

std::string ContinuityEngine::loadError() {
    return engineLibrary().error;
}

std::string ContinuityEngine::libraryPath() {
    return engineLibrary().path;
}

std::optional<EngineCapabilities> ContinuityEngine::capabilities() {
    auto& library = engineLibrary();
    if (!library.available) {
        return std::nullopt;
    }
    ContinuityEngineCapabilities raw{};
    if (library.capabilities(&raw) != CONTINUITY_ENGINE_OK) {
        return std::nullopt;
    }
    EngineCapabilities caps;
    caps.abiMajor = raw.abi_major;
    caps.abiMinor = raw.abi_minor;
    caps.sdkMajor = raw.sdk_major;
    caps.sdkMinor = raw.sdk_minor;
    caps.sdkPatch = raw.sdk_patch;
    caps.flags = raw.flags;
    return caps;
}

std::string ContinuityEngine::lastError() {
    auto& library = engineLibrary();
    if (!library.available || !library.lastErrorUtf8) {
        return {};
    }
    size_t required = 0;
    library.lastErrorUtf8(nullptr, 0, &required);
    if (required == 0) {
        return {};
    }
    std::string message(required, '\0');
    size_t written = 0;
    if (library.lastErrorUtf8(reinterpret_cast<uint8_t*>(message.data()), required, &written) !=
        CONTINUITY_ENGINE_OK) {
        return {};
    }
    message.resize(std::min(required, written));
    return message;
}

ContinuityEngine::ContinuityEngine() = default;

ContinuityEngine::~ContinuityEngine() {
    close();
}

bool ContinuityEngine::open(const std::string& initialText, uint64_t revision, std::string* outError) {
    close();
    auto& library = engineLibrary();
    if (!library.available) {
        if (outError) {
            *outError = library.error;
        }
        return false;
    }

    ContinuityEngineHandle* handle = nullptr;
    const auto status = library.createUtf8(
        CONTINUITY_ENGINE_ABI_MAJOR,
        reinterpret_cast<const uint8_t*>(initialText.data()),
        initialText.size(),
        revision,
        &handle);
    if (status != CONTINUITY_ENGINE_OK || !handle) {
        if (outError) {
            *outError = lastError();
        }
        return false;
    }

    m_handle = handle;
    if (m_callback) {
        library.setChangeCallback(m_handle, &helaContinuityChangeTrampoline, this);
    }
    return true;
}

void ContinuityEngine::close() {
    if (m_handle) {
        engineLibrary().destroy(m_handle);
        m_handle = nullptr;
    }
}

std::optional<std::string> ContinuityEngine::text() const {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return std::nullopt;
    }
    ContinuityEngineString snapshot{};
    if (library.snapshotUtf8(m_handle, &snapshot) != CONTINUITY_ENGINE_OK) {
        return std::nullopt;
    }
    std::string result;
    if (snapshot.data && snapshot.len > 0) {
        result.assign(reinterpret_cast<const char*>(snapshot.data), snapshot.len);
    }
    library.stringFree(snapshot);
    return result;
}

bool ContinuityEngine::utf16Supported() {
    auto& library = engineLibrary();
    return library.available && library.createUtf16 && library.insertUtf16 &&
           library.snapshotUtf16 && library.utf16StringFree;
}

std::optional<std::u16string> ContinuityEngine::snapshotUtf16() const {
    auto& library = engineLibrary();
    if (!m_handle || !library.available || !library.snapshotUtf16 || !library.utf16StringFree) {
        return std::nullopt;
    }
    ContinuityEngineUtf16String snapshot{};
    if (library.snapshotUtf16(m_handle, &snapshot) != CONTINUITY_ENGINE_OK) {
        return std::nullopt;
    }
    std::u16string result;
    if (snapshot.data && snapshot.len > 0) {
        result.assign(reinterpret_cast<const char16_t*>(snapshot.data), snapshot.len);
    }
    library.utf16StringFree(snapshot);
    return result;
}

bool ContinuityEngine::openUtf16(const std::u16string& initialText, uint64_t revision,
                                 std::string* outError) {
    close();
    auto& library = engineLibrary();
    if (!library.available || !library.createUtf16) {
        if (outError) {
            *outError = "continuity_engine_create_utf16 unavailable";
        }
        return false;
    }
    ContinuityEngineHandle* handle = nullptr;
    const auto status = library.createUtf16(
        CONTINUITY_ENGINE_ABI_MAJOR,
        reinterpret_cast<const uint16_t*>(initialText.data()),
        initialText.size(), revision, &handle);
    if (status != CONTINUITY_ENGINE_OK || !handle) {
        if (outError) {
            *outError = lastError();
        }
        return false;
    }
    m_handle = handle;
    if (m_callback) {
        library.setChangeCallback(m_handle, &helaContinuityChangeTrampoline, this);
    }
    return true;
}

bool ContinuityEngine::insertUtf16(const std::u16string& text, int64_t timestampMs) {
    auto& library = engineLibrary();
    if (!m_handle || !library.available || !library.insertUtf16) {
        return false;
    }
    return library.insertUtf16(m_handle, reinterpret_cast<const uint16_t*>(text.data()),
                               text.size(), timestampMs) == CONTINUITY_ENGINE_OK;
}

std::optional<uint64_t> ContinuityEngine::revision() const {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return std::nullopt;
    }
    uint64_t value = 0;
    if (library.revision(m_handle, &value) != CONTINUITY_ENGINE_OK) {
        return std::nullopt;
    }
    return value;
}

bool ContinuityEngine::setCarets(const std::vector<EngineCaret>& carets) {
    auto& library = engineLibrary();
    if (!m_handle || !library.available || carets.empty()) {
        return false;
    }
    std::vector<ContinuityEnginePosition> raw;
    raw.reserve(carets.size());
    for (const auto& caret : carets) {
        raw.push_back(ContinuityEnginePosition{caret.line, caret.byteInLine});
    }
    return library.setCarets(m_handle, raw.data(), raw.size()) == CONTINUITY_ENGINE_OK;
}

std::optional<std::vector<EngineCaret>> ContinuityEngine::carets() const {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return std::nullopt;
    }
    ContinuityEnginePosition* data = nullptr;
    size_t count = 0;
    if (library.carets(m_handle, &data, &count) != CONTINUITY_ENGINE_OK) {
        return std::nullopt;
    }
    std::vector<EngineCaret> result;
    result.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        result.push_back(EngineCaret{data[i].line, data[i].byte_in_line});
    }
    library.caretsFree(data, count);
    return result;
}

bool ContinuityEngine::insertUtf8(const std::string& text, int64_t timestampMs) {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return false;
    }
    return library.insertUtf8(m_handle, reinterpret_cast<const uint8_t*>(text.data()), text.size(),
                              timestampMs) == CONTINUITY_ENGINE_OK;
}

bool ContinuityEngine::deleteBackward(int64_t timestampMs) {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return false;
    }
    return library.deleteBackward(m_handle, timestampMs) == CONTINUITY_ENGINE_OK;
}

bool ContinuityEngine::undo(int64_t timestampMs) {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return false;
    }
    return library.undo(m_handle, timestampMs) == CONTINUITY_ENGINE_OK;
}

bool ContinuityEngine::redo(int64_t timestampMs) {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return false;
    }
    return library.redo(m_handle, timestampMs) == CONTINUITY_ENGINE_OK;
}

bool ContinuityEngine::redoAlternate(int64_t timestampMs) {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return false;
    }
    return library.redoAlternate(m_handle, timestampMs) == CONTINUITY_ENGINE_OK;
}

std::optional<std::vector<EngineDelta>> ContinuityEngine::deltasSince(uint64_t sinceRevision) const {
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return std::nullopt;
    }
    ContinuityEngineDelta* data = nullptr;
    size_t count = 0;
    if (library.deltasSince(m_handle, sinceRevision, &data, &count) != CONTINUITY_ENGINE_OK) {
        return std::nullopt;
    }
    std::vector<EngineDelta> result;
    result.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        result.push_back(EngineDelta{data[i].at, data[i].removed_bytes, data[i].inserted_bytes});
    }
    library.deltasFree(data, count);
    return result;
}

void ContinuityEngine::setChangeCallback(std::function<void(uint64_t)> callback) {
    m_callback = std::move(callback);
    auto& library = engineLibrary();
    if (!m_handle || !library.available) {
        return;
    }
    if (m_callback) {
        library.setChangeCallback(m_handle, &helaContinuityChangeTrampoline, this);
    } else {
        library.setChangeCallback(m_handle, nullptr, nullptr);
    }
}

} // namespace hela::continuity



