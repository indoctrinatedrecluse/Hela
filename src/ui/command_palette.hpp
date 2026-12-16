#pragma once

#include <Raven.h>

#include <functional>
#include <string>
#include <vector>

namespace hela::ui {

struct PaletteEntry {
    std::string label;
    std::string category;
    std::string detail;
    std::function<void()> action;
};

/// Unified Command Palette modal with live fuzzy filtering over commands & files.
class CommandPalette {
public:
    explicit CommandPalette(Rid window);

    void open(std::vector<PaletteEntry> entries);

private:
    static void onQueryChanged(Rid input, const char* text, void* userData);
    static void onQueryCommitted(Rid input, const char* text, void* userData);
    static void onCloseClicked(Rid button, void* userData);
    static void onDialogClosed(Rid dialog, int result, void* userData);

    void rebuildResults(const std::string& query);
    void close();

    Rid m_window = R_INVALID_ID;
    Rid m_dialogRoot = R_INVALID_ID;
    Rid m_input = R_INVALID_ID;
    Rid m_countLabel = R_INVALID_ID;
    Rid m_resultsBox = R_INVALID_ID;
    bool m_open = false;

    std::vector<PaletteEntry> m_entries;
    std::vector<size_t> m_filteredIndices;
    std::vector<std::function<void()>> m_rowActions;
};

} // namespace hela::ui
