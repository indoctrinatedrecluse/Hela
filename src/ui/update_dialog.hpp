#pragma once

#include "update/update_service.hpp"

#include <Raven.h>

namespace hela::ui {

/// Norse-mythos "Rite of Renewal" modal that drives UpdateService: it checks the
/// release feed, streams the themed installer down with a progress bar, and hands
/// off to the silent updater. open() creates the dialog; tick() is called from the
/// frame loop to reflect background state changes.
class UpdateDialog {
public:
    explicit UpdateDialog(update::UpdateService& service);

    void open(Rid window);
    void tick();
    bool isOpen() const { return m_dialog != R_INVALID_ID; }

private:
    void refresh(const update::UpdateSnapshot& snapshot);
    void close();

    update::UpdateService& m_service;
    Rid m_window = R_INVALID_ID;
    Rid m_dialog = R_INVALID_ID;
    Rid m_statusLabel = R_INVALID_ID;
    Rid m_versionLabel = R_INVALID_ID;
    Rid m_progress = R_INVALID_ID;
    Rid m_notes = R_INVALID_ID;
    Rid m_downloadBtn = R_INVALID_ID;
    Rid m_installBtn = R_INVALID_ID;
    update::UpdateState m_lastState = update::UpdateState::Idle;
    float m_lastProgress = -1.0f;
    std::string m_lastNotes;
};

} // namespace hela::ui
