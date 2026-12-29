#pragma once

#include "settings/Appearance.h"

#include <QWidget>

class QAbstractButton;
class QButtonGroup;
class QLabel;
class QToolButton;

namespace pl {

class Settings;

// Settings > Appearance (also View > Appearance): theme, accent colour,
// density, text size and the photo background. Every change is saved and
// shows at once.
class AppearancePage : public QWidget
{
    Q_OBJECT

public:
    explicit AppearancePage(Settings &settings, QWidget *parent = nullptr);

    // Saves `prefs` and shows them: what both this page and View > Theme do.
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
