#pragma once

#include "settings/Appearance.h"
#include "ui/Theme.h"

#include <QColor>
#include <QList>

namespace pl::theme {

// The colours, sizes and spacing PhotoLife is drawn with, worked out from
// the appearance chosen. Pure functions: ThemeManager applies the result.

// WCAG relative luminance (0 black .. 1 white) and contrast ratio (1..21).
double relativeLuminance(const QColor &colour);
double contrastRatio(const QColor &a, const QColor &b);

// `colour` darkened (`darken`) or lightened in small steps until it has at
// least `minimum` contrast with every one of `against`; as close as it gets
// if it never does.
QColor ensureContrast(const QColor &colour, const QList<QColor> &against, double minimum, bool darken);

// `t` of the way from `a` to `b`.
QColor mix(const QColor &a, const QColor &b, double t);

// White or near-black, whichever reads better on `background`.
QColor readableOn(const QColor &background);

// A preset's accent for a variant (Custom: forest's).
QColor presetAccent(AccentPreset preset, ThemeVariant variant);

struct ResolvedAccent
{
    QColor colour;
    bool fellBack = false;   // Custom without a usable colour: forest instead
    bool adjusted = false;   // Custom, darkened or lightened to be readable
};
// The accent `prefs` asks for, readable (4.5:1) on `surface` and `canvas`.
ResolvedAccent resolveAccent(ThemeVariant variant, const AppearancePrefs &prefs, const QColor &surface,
                             const QColor &canvas);

// Everything for one variant.
ThemeColors resolveTokens(ThemeVariant variant, const AppearancePrefs &prefs);

} // namespace pl::theme
