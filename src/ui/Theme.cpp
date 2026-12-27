#include "ui/Theme.h"

#include "ui/ThemeManager.h"

#include <QApplication>

namespace pl {

// The colours, the palette and the style sheet are ThemeManager's (with the
// tokens from ThemeTokens): these are the names the rest of the app has
// always used.

const ThemeColors &themeColors(ThemeVariant variant)
{
    return ThemeManager::instance().colors(variant);
}

const ThemeColors &currentThemeColors()
{
    return ThemeManager::instance().colors();
}

ThemeVariant currentThemeVariant()
{
    return ThemeManager::instance().variant();
}

void applyTheme(QApplication &app, ThemeVariant variant)
{
    AppearancePrefs prefs = ThemeManager::instance().prefs();
    prefs.themeMode = variant == ThemeVariant::Dark ? ThemeMode::Dark : ThemeMode::Light;
    ThemeManager::instance().apply(app, prefs);
}

} // namespace pl
