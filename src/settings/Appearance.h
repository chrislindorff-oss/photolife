#pragma once

#include <QList>
#include <QString>

namespace pl {

// How PhotoLife looks: chosen in View > Appearance, kept by Settings
// (Settings::appearance()) and applied by ThemeManager.

enum class ThemeMode { System, Light, Dark };
enum class AccentPreset { Forest, Slate, Ochre, Plum, Teal, Custom };
enum class Density { Comfortable, Compact };
// The background behind a photo in the viewer and Compare.
enum class ViewerCanvasTone { MatchTheme, NeutralGrey, Darkroom, LightMat };

struct AppearancePrefs
{
    ThemeMode themeMode = ThemeMode::System;
    AccentPreset accent = AccentPreset::Forest;
    QString customAccentHex;   // "#RRGGBB"; used when accent is Custom
    Density density = Density::Comfortable;
    double fontScale = 1.0;    // one of appearance::fontScales()
    ViewerCanvasTone viewerCanvas = ViewerCanvasTone::MatchTheme;

    bool operator==(const AppearancePrefs &other) const;
    bool operator!=(const AppearancePrefs &other) const { return !(*this == other); }
};

namespace appearance {

// The version of the stored ui/* appearance keys.
inline constexpr int kVersion = 1;

// As stored: "system", "forest", "compact", "match-theme"...; an unknown
// string reads as the default.
QString toString(ThemeMode mode);
QString toString(AccentPreset accent);
QString toString(Density density);
QString toString(ViewerCanvasTone tone);
ThemeMode themeModeFrom(const QString &text);
AccentPreset accentFrom(const QString &text);
Density densityFrom(const QString &text);
ViewerCanvasTone viewerCanvasFrom(const QString &text);

// The text sizes offered: 90%, 100%, 110%, 125%.
const QList<double> &fontScales();
// The nearest of fontScales() (1.0 for nonsense).
double snapFontScale(double scale);
// "#RRGGBB" (any case).
bool isValidHex(const QString &text);

} // namespace appearance
} // namespace pl
