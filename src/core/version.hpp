#pragma once

namespace hela {

// Populated by CMake from the project() VERSION. Falls back to a sentinel so the
// header stays usable in translation units compiled without the definition.
#ifndef HELA_VERSION_STRING
#define HELA_VERSION_STRING "0.0.0"
#endif

/// Semantic version of the running Hela build (e.g. "0.2.1").
inline const char* appVersion() {
    return HELA_VERSION_STRING;
}

/// Inno Setup AppId GUID. Shared verbatim by the themed installer and the
/// auto-updater so an update run discerns (and targets) the existing install
/// folder through the Uninstall registry key "<AppId>_is1".
inline const char* installerAppId() {
    return "{D4E1A9C7-3B5F-4E8A-9C2D-7F1B6A0E5D33}";
}

/// GitHub "owner/repo" slug used to query the latest release for updates.
inline const char* updateFeedRepo() {
    return "indoctrinatedrecluse/Hela";
}

} // namespace hela
