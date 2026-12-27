#pragma once

#include "settings/Appearance.h"
#include "ui/Theme.h"

#include <QFont>
#include <QObject>
#include <QStringList>

class QApplication;

namespace pl {

// Applies how PhotoLife looks -- theme (System, Light or Dark), accent,
// density, text size, viewer background -- to the whole application: the
// Fusion style, a palette, the app font and the style sheet built from
// resources/styles/theme.qss with the theme's tokens filled in. One for the
// program (instance()); safe to apply again at any time to re-theme live.
// Painters that keep colours (viewers, maps, style sheets built in code)
// listen to themeChanged() and repaint.
class ThemeManager : public QObject
{
    Q_OBJECT

public:
    static ThemeManager &instance();

    // Shows `prefs`. Emits themeChanged() when what shows changes.
    void apply(QApplication &app, const AppearancePrefs &prefs);
    // Again with the same choices: after the system's light/dark changes.
    void reapply(QApplication &app);

    const AppearancePrefs &prefs() const { return m_prefs; }
    // The theme showing: System resolved to Light or Dark.
    ThemeVariant variant() const { return m_variant; }
    bool isDark() const { return m_variant == ThemeVariant::Dark; }
    const ThemeColors &colors() const { return colors(m_variant); }
    const ThemeColors &colors(ThemeVariant variant) const;
    // A custom accent had to be darkened or lightened to be readable.
    bool accentAdjusted() const { return m_accentAdjusted; }
    // The style sheet last applied.
    const QString &styleSheet() const { return m_styleSheet; }

    // Light or Dark, as the system prefers: Qt's colour scheme (Qt 6.5+),
    // else the desktop's (on Linux, GNOME and Cinnamon's settings) or the
    // platform palette. PHOTOLIFE_SYSTEM_THEME=light|dark overrides it.
    ThemeVariant systemVariant() const;

    // resources/styles/theme.qss with its "@include" parts in place and the
    // tokens filled in from `colors`. Tokens it doesn't know are left and
    // named in `unknown`.
    static QString buildStyleSheet(const ThemeColors &colors, QStringList *unknown = nullptr);

signals:
    void themeChanged();

private:
    ThemeManager();
    void resolve();

    AppearancePrefs m_prefs;
    ThemeVariant m_variant = ThemeVariant::Light;
    ThemeColors m_light;
    ThemeColors m_dark;
    bool m_accentAdjusted = false;
    QString m_styleSheet;
    bool m_applied = false;
    bool m_styleSet = false;
    QFont m_baseFont;
    QColor m_platformWindow, m_platformText;   // the palette before ours, for System
};

// Runs `restyle` now, and again each time the theme changes for as long as
// `context` lives: for colours put into style sheets or kept by a widget.
template <typename Restyle>
void followTheme(QObject *context, Restyle restyle)
{
    restyle();
    QObject::connect(&ThemeManager::instance(), &ThemeManager::themeChanged, context, restyle);
}

} // namespace pl
