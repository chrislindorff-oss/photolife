#include "settings/Appearance.h"

#include <QRegularExpression>

#include <cmath>

namespace pl {

bool AppearancePrefs::operator==(const AppearancePrefs &o) const
{
    return themeMode == o.themeMode && accent == o.accent && customAccentHex == o.customAccentHex
           && density == o.density && std::abs(fontScale - o.fontScale) < 1e-6 && viewerCanvas == o.viewerCanvas;
}

namespace appearance {
namespace {

template <typename E>
struct Name
{
    E value;
    const char *text;
};

const Name<ThemeMode> kModes[] = {{ThemeMode::System, "system"}, {ThemeMode::Light, "light"}, {ThemeMode::Dark, "dark"}};
const Name<AccentPreset> kAccents[] = {{AccentPreset::Forest, "forest"}, {AccentPreset::Slate, "slate"},
                                       {AccentPreset::Ochre, "ochre"},   {AccentPreset::Plum, "plum"},
                                       {AccentPreset::Teal, "teal"},     {AccentPreset::Custom, "custom"}};
const Name<Density> kDensities[] = {{Density::Comfortable, "comfortable"}, {Density::Compact, "compact"}};
const Name<ViewerCanvasTone> kTones[] = {{ViewerCanvasTone::MatchTheme, "match-theme"},
                                         {ViewerCanvasTone::NeutralGrey, "neutral-grey"},
                                         {ViewerCanvasTone::Darkroom, "darkroom"},
                                         {ViewerCanvasTone::LightMat, "light-mat"}};

template <typename E, std::size_t N>
QString nameOf(const Name<E> (&names)[N], E value)
{
    for (const Name<E> &n : names)
        if (n.value == value)
            return QString::fromLatin1(n.text);
    return QString::fromLatin1(names[0].text);
}

template <typename E, std::size_t N>
E valueOf(const Name<E> (&names)[N], const QString &text)
{
    const QString key = text.trimmed().toLower();
    for (const Name<E> &n : names)
        if (key == QLatin1String(n.text))
            return n.value;
    return names[0].value;   // the default comes first
}

} // namespace

QString toString(ThemeMode mode) { return nameOf(kModes, mode); }
QString toString(AccentPreset accent) { return nameOf(kAccents, accent); }
QString toString(Density density) { return nameOf(kDensities, density); }
QString toString(ViewerCanvasTone tone) { return nameOf(kTones, tone); }
ThemeMode themeModeFrom(const QString &text) { return valueOf(kModes, text); }
AccentPreset accentFrom(const QString &text) { return valueOf(kAccents, text); }
Density densityFrom(const QString &text) { return valueOf(kDensities, text); }
ViewerCanvasTone viewerCanvasFrom(const QString &text) { return valueOf(kTones, text); }

const QList<double> &fontScales()
{
    static const QList<double> scales = {0.9, 1.0, 1.1, 1.25};
    return scales;
}

double snapFontScale(double scale)
{
    if (!std::isfinite(scale) || scale <= 0)
        return 1.0;
    double best = 1.0;
    for (double s : fontScales())
        if (std::abs(s - scale) < std::abs(best - scale))
            best = s;
    return best;
}

bool isValidHex(const QString &text)
{
    static const QRegularExpression hex(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    return hex.match(text.trimmed()).hasMatch();
}

} // namespace appearance
} // namespace pl
