#pragma once

#include "bridge/zep_raven_bridge.hpp"
#include "editor/search_engine.hpp"

#include <Raven.h>

#include <string>
#include <vector>

namespace hela::ui {

/// Robust Find & Replace modal for the active Zep buffer. Supports literal and
/// regular-expression searches, case sensitivity, whole-word matching, wrap-around
/// navigation, live match highlighting, current-match replace and replace-all in
/// one undo group.
class FindReplaceDialog {
public:
    explicit FindReplaceDialog(ZepRavenBridge& bridge);

    void open(Rid window, bool replaceMode = true);
    bool isOpen() const { return m_open; }

private:
    static void onFindChanged(Rid input, const char* text, void* userData);
    static void onFindCommitted(Rid input, const char* text, void* userData);
    static void onReplaceCommitted(Rid input, const char* text, void* userData);
    static void onOptionChanged(Rid checkbox, int checked, void* userData);
    static void onFindNextClicked(Rid button, void* userData);
    static void onFindPrevClicked(Rid button, void* userData);
    static void onReplaceClicked(Rid button, void* userData);
    static void onReplaceAllClicked(Rid button, void* userData);
    static void onCloseClicked(Rid button, void* userData);
    static void onDialogClosed(Rid dialog, int result, void* userData);

    editor::SearchOptions options() const;
    std::string query() const;
    std::string replacement() const;
    void recompute(bool resetCurrent);
    void updateStatus();
    void focusMatch(bool moveCursor);
    void findStep(bool forward);
    void replaceCurrent();
    void replaceAll();
    void close();

    ZepRavenBridge& m_bridge;
    Rid m_window = R_INVALID_ID;
    Rid m_root = R_INVALID_ID;
    Rid m_findInput = R_INVALID_ID;
    Rid m_replaceInput = R_INVALID_ID;
    Rid m_caseCheck = R_INVALID_ID;
    Rid m_wordCheck = R_INVALID_ID;
    Rid m_regexCheck = R_INVALID_ID;
    Rid m_wrapCheck = R_INVALID_ID;
    Rid m_status = R_INVALID_ID;
    bool m_open = false;
    bool m_replaceMode = false;
    bool m_regexValid = true;
    std::vector<editor::SearchMatch> m_matches;
    int m_current = -1;
};

/// Go to Line (Ctrl+G) modal: accepts `line` or `line:column` (1-based).
class GotoLineDialog {
public:
    explicit GotoLineDialog(ZepRavenBridge& bridge);

    void open(Rid window);
    bool isOpen() const { return m_open; }

private:
    static void onCommitted(Rid input, const char* text, void* userData);
    static void onGoClicked(Rid button, void* userData);
    static void onCloseClicked(Rid button, void* userData);
    static void onDialogClosed(Rid dialog, int result, void* userData);

    void submit();
    void close();

    ZepRavenBridge& m_bridge;
    Rid m_window = R_INVALID_ID;
    Rid m_root = R_INVALID_ID;
    Rid m_input = R_INVALID_ID;
    Rid m_error = R_INVALID_ID;
    bool m_open = false;
};

} // namespace hela::ui