#pragma once

#include "settings/Appearance.h"

#include <QDialog>

class QAbstractButton;
class QButtonGroup;
class QLabel;
class QToolButton;

namespace pl {

class Settings;

// View > Appearance: theme, accent colour, density, text size and the photo
// background. Every change is saved and shows at once; Close just closes.
class AppearanceDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AppearanceDialog(Settings &settings, QWidget *parent = nullptr);

    // Saves `prefs` and shows them: what both this dialog and View > Theme do.
    static void commit(Settings &settings, const AppearancePrefs &prefs);

private:
    void change(const AppearancePrefs &prefs);
    void chooseCustomColour();
    // The controls, from what's showing (also after View > Theme changes it).
    void sync();

    Settings &m_settings;
    QButtonGroup *m_mode;
    QButtonGroup *m_accent;
    QButtonGroup *m_density;
    QButtonGroup *m_scale;
    QButtonGroup *m_canvas;
    QToolButton *m_customSwatch;
    QLabel *m_accentNote;
    bool m_syncing = false;
};

} // namespace pl
