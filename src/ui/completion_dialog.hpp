#pragma once

#include <Raven.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace hela::ui {

/// One row in the Mimir snippets & completions modal.
struct CompletionEntry {
    std::string label;
    std::string detail;
    std::string insertText;
    std::string source; // Snippet, LSP, or the contributing extension name
    std::string languageId;
    bool isSnippet = false;
    bool snippetFormat = false; // LSP insertTextFormat == 2 (snippet syntax)
    int startLine = -1;
    int startCharacter = -1;
    int endLine = -1;
    int endCharacter = -1;
};

/// Mimir — modal snippet palette and LSP completion picker. Snippets for the
/// active language appear immediately; language-server items are merged in
/// asynchronously when they arrive.
class CompletionDialog {
public:
    using AcceptCallback = std::function<void(const CompletionEntry&)>;

    explicit CompletionDialog(Rid window);

    void open(std::vector<CompletionEntry> entries, std::string languageLabel,
              std::string lspNote, uint64_t requestId, AcceptCallback onAccept);
    void mergeLspEntries(uint64_t requestId, std::vector<CompletionEntry> entries,
                         std::string lspNote);
    bool isOpen() const { return m_open; }
    uint64_t activeRequestId() const { return m_requestId; }
    void close();

private:
    struct Scored {
        size_t index;
        int score;
    };

    static void onQueryChanged(Rid input, const char* text, void* userData);
    static void onQueryCommitted(Rid input, const char* text, void* userData);
    static void onCloseClicked(Rid button, void* userData);
    static void onDialogClosed(Rid dialog, int result, void* userData);

    void rebuildResults(const std::string& query);
    void updateStatus();
    void accept(size_t entryIndex);

    Rid m_window = R_INVALID_ID;
    Rid m_root = R_INVALID_ID;
    Rid m_input = R_INVALID_ID;
    Rid m_status = R_INVALID_ID;
    Rid m_results = R_INVALID_ID;
    bool m_open = false;
    uint64_t m_requestId = 0;
    std::string m_languageLabel;
    std::string m_lspNote;
    std::vector<CompletionEntry> m_entries;
    std::vector<size_t> m_filtered;
    std::vector<std::function<void()>> m_rowActions;
    AcceptCallback m_onAccept;
};

} // namespace hela::ui
