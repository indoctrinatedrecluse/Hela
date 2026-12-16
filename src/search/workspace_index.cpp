#include "search/workspace_index.hpp"
#include "search/fuzzy_matcher.hpp"

#include <algorithm>

namespace hela::search {

namespace {
std::string pathToUtf8(const std::filesystem::path& p) {
    const auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}
} // namespace

WorkspaceIndex::WorkspaceIndex() {
    m_watcher.watch();
}

WorkspaceIndex::~WorkspaceIndex() {
    if (m_watchId >= 0) {
        m_watcher.removeWatch(m_watchId);
        m_watchId = -1;
    }
}

bool WorkspaceIndex::shouldIgnore(const std::filesystem::path& path) {
    for (const auto& part : path) {
        const std::string s = pathToUtf8(part.filename());
        if (s == ".git" || s == "build" || s == "third_party" || s == "node_modules") {
            return true;
        }
    }
    return false;
}

void WorkspaceIndex::setRoot(const std::filesystem::path& root) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_watchId >= 0) {
            m_watcher.removeWatch(m_watchId);
            m_watchId = -1;
        }
        m_root = root;
        m_files.clear();
    }

    scanInitial();

    if (std::filesystem::exists(root) && std::filesystem::is_directory(root)) {
        m_watchId = m_watcher.addWatch(root.string(), this, true);
    }
}

void WorkspaceIndex::scanInitial() {
    std::error_code ec;
    std::vector<IndexedFile> scanned;

    for (auto it = std::filesystem::recursive_directory_iterator(
             m_root, std::filesystem::directory_options::skip_permission_denied, ec);
         it != std::filesystem::recursive_directory_iterator();
         it.increment(ec)) {
        const auto& p = it->path();
        if (it->is_directory(ec)) {
            if (shouldIgnore(p.filename())) {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (it->is_regular_file(ec)) {
            const std::string rel = pathToUtf8(std::filesystem::relative(p, m_root, ec).generic_u8string());
            scanned.push_back({p, rel, pathToUtf8(p.filename())});
        }
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    m_files = std::move(scanned);
}

void WorkspaceIndex::handleFileAction(efsw::WatchID /*watchid*/, const std::string& dir,
                                      const std::string& filename, efsw::Action action,
                                      std::string oldFilename) {
    const std::filesystem::path full = std::filesystem::path(dir) / filename;
    std::error_code ec;
    const std::filesystem::path relPath = std::filesystem::relative(full, m_root, ec);
    if (ec || shouldIgnore(relPath)) {
        return;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (action == efsw::Actions::Add || action == efsw::Actions::Moved) {
        if (action == efsw::Actions::Moved && !oldFilename.empty()) {
            const std::filesystem::path oldFull = std::filesystem::path(dir) / oldFilename;
            std::erase_if(m_files, [&](const IndexedFile& f) { return f.fullPath == oldFull; });
        }
        if (std::filesystem::is_regular_file(full, ec)) {
            const bool exists = std::any_of(m_files.begin(), m_files.end(),
                                            [&](const IndexedFile& f) { return f.fullPath == full; });
            if (!exists) {
                m_files.push_back({full, pathToUtf8(relPath.generic_u8string()), filename});
            }
        }
    } else if (action == efsw::Actions::Delete) {
        std::erase_if(m_files, [&](const IndexedFile& f) { return f.fullPath == full; });
    }
}

std::vector<IndexedFile> WorkspaceIndex::query(std::string_view pattern, size_t maxResults) const {
    std::lock_guard<std::mutex> lock(m_mutex);

    struct Scored {
        size_t idx;
        int score;
    };
    std::vector<Scored> matches;
    matches.reserve(m_files.size());

    for (size_t i = 0; i < m_files.size(); ++i) {
        if (auto s = fuzzyScore(pattern, m_files[i].relativePath)) {
            matches.push_back({i, *s});
        }
    }

    std::sort(matches.begin(), matches.end(), [](const Scored& a, const Scored& b) {
        return a.score > b.score;
    });

    std::vector<IndexedFile> out;
    const size_t n = std::min(maxResults, matches.size());
    out.reserve(n);
    for (size_t k = 0; k < n; ++k) {
        out.push_back(m_files[matches[k].idx]);
    }
    return out;
}

size_t WorkspaceIndex::fileCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_files.size();
}

} // namespace hela::search
