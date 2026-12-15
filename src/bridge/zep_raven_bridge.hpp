#pragma once

namespace hela {

/// Adapter bridging Zep's headless editor core with Raven's custom widget drawing,
/// font metrics, input routing, and clipboard.
class ZepRavenBridge {
public:
    ZepRavenBridge() = default;
    ~ZepRavenBridge() = default;

    ZepRavenBridge(const ZepRavenBridge&) = delete;
    ZepRavenBridge& operator=(const ZepRavenBridge&) = delete;
};

} // namespace hela
