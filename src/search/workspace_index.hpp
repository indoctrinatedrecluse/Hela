#pragma once

#include <efsw/efsw.hpp>

#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace hela::search {

struct IndexedFile {
    std::filesystem::path fullPath;
    std::string relativePath;
    std::string filename;
};

/// Live workspace file index backed by `efsw` filesystem watching and fuzzy scoring.
class WorkspaceIndex : public efsw::FileWatchListener {
public:
    WorkspaceIndex();
    ~WorkspaceIndex() override;

    WorkspaceIndex(const WorkspaceIndex&) = delete;
    WorkspaceIndex& operator=(const WorkspaceIndex&) = delete;

    void setRoot(const std::filesystem::path& root);
    std::vector<IndexedFile> query(std::string_view pattern, size_t maxResults = 50) const;
    size_t fileCount() const;

    void handleFileAction(efsw::WatchID watchid, const std::string& dir,
                          const std::string& filename, efsw::Action action,
                          std::string oldFilename) override;

private:
    void scanInitial();
    static bool shouldIgnore(const std::filesystem::path& path);

    mutable std::mutex m_mutex;
    std::filesystem::path m_root;
    std::vector<IndexedFile> m_files;
    efsw::FileWatcher m_watcher;
    efsw::WatchID m_watchId = -1;
};

} // namespace hela::search
