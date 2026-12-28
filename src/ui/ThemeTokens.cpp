#include "ui/ThemeTokens.h"

#include <algorithm>
#include <cmath>

namespace pl::theme {

namespace {

double channel(double c)
{
    return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

constexpr double kText = 4.5;   // WCAG AA, body text
constexpr double kUi = 3.0;     // WCAG AA, graphics and large text

} // namespace

double relativeLuminance(const QColor &colour)
{
    const QColor c = colour.toRgb();
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

double contrastRatio(const QColor &a, const QColor &b)
{
    const double la = relativeLuminance(a), lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

QColor ensureContrast(const QColor &colour, const QList<QColor> &against, double minimum, bool darken)
{
    const auto worst = [&against](const QColor &c) {
        double low = 21.0;
        for (const QColor &bg : against)
            low = std::min(low, contrastRatio(c, bg));
        return low;
    };
    QColor c = colour.toHsl();
    for (int step = 0; step < 60 && worst(c) < minimum; ++step) {
        const double l = c.lightnessF();
        const double next = darken ? std::max(0.0, l - 0.02) : std::min(1.0, l + 0.02);
        if (next == l)
            break;
        c.setHslF(c.hslHueF() < 0 ? 0 : c.hslHueF(), c.hslSaturationF(), next, c.alphaF());
    }
    // Back to plain 8-bit RGB, so a colour left as it was compares equal.
    return QColor::fromRgba(c.toRgb().rgba());
}

QColor mix(const QColor &a, const QColor &b, double t)
{
    const QColor x = a.toRgb(), y = b.toRgb();
    const auto lerp = [t](double p, double q) { return p + (q - p) * t; };
    QColor out;
    out.setRgbF(float(lerp(x.redF(), y.redF())), float(lerp(x.greenF(), y.greenF())),
                float(lerp(x.blueF(), y.blueF())), float(lerp(x.alphaF(), y.alphaF())));
    return QColor::fromRgba(out.rgba());
}

QColor readableOn(const QColor &background)
{
    const QColor white(Qt::white), ink(0x14, 0x16, 0x18);
    return contrastRatio(white, background) >= contrastRatio(ink, background) ? white : ink;
}

QColor presetAccent(AccentPreset preset, ThemeVariant variant)
{
    const bool dark = variant == ThemeVariant::Dark;
    switch (preset) {
    case AccentPreset::Slate:
        return dark ? QColor(0x8F, 0xB0, 0xCE) : QColor(0x44, 0x60, 0x7A);
    case AccentPreset::Ochre:
        return dark ? QColor(0xE0, 0xA8, 0x4A) : QColor(0x8A, 0x5A, 0x00);
    case AccentPreset::Plum:
        return dark ? QColor(0xD1, 0x95, 0xC4) : QColor(0x7A, 0x3E, 0x6E);
    case AccentPreset::Teal:
        return dark ? QColor(0x5C, 0xC4, 0xC0) : QColor(0x0F, 0x6E, 0x6E);
    case AccentPreset::Forest:
    case AccentPreset::Custom:
        break;
    }
    return dark ? QColor(0x6F, 0xBF, 0x94) : QColor(0x2E, 0x6B, 0x4F);
}

ResolvedAccent resolveAccent(ThemeVariant variant, const AppearancePrefs &prefs, const QColor &surface,
                             const QColor &canvas)
{
    ResolvedAccent out;
    const bool dark = variant == ThemeVariant::Dark;
    if (prefs.accent != AccentPreset::Custom) {
        out.colour = ensureContrast(presetAccent(prefs.accent, variant), {surface, canvas}, kText, !dark);
        return out;
    }
    if (!appearance::isValidHex(prefs.customAccentHex)) {
        out.fellBack = true;
        out.colour = ensureContrast(presetAccent(AccentPreset::Forest, variant), {surface, canvas}, kText, !dark);
        return out;
    }
    const QColor wanted(prefs.customAccentHex.trimmed());
    out.colour = ensureContrast(wanted, {surface, canvas}, kText, !dark);
    out.adjusted = out.colour.rgb() != wanted.rgb();
    return out;
}

ThemeColors resolveTokens(ThemeVariant variant, const AppearancePrefs &prefs)
{
    const bool dark = variant == ThemeVariant::Dark;
    ThemeColors c;

    // Surfaces and text: Field Daylight (a warm paper white) and Darkroom
    // Slate (blue-grey slate, never pure black).
    if (dark) {
        c.canvas = QColor(0x16, 0x19, 0x1D);
        c.surface = QColor(0x1F, 0x23, 0x28);
        c.elevated = QColor(0x27, 0x2C, 0x33);
        c.borderSubtle = QColor(0x34, 0x3B, 0x44);
        c.textPrimary = QColor(0xE7, 0xEA, 0xEE);
        c.textMuted = QColor(0x9A, 0xA3, 0xAE);
    } else {
        c.canvas = QColor(0xF4, 0xF3, 0xEE);
        c.surface = QColor(0xFF, 0xFF, 0xFF);
        c.elevated = QColor(0xFF, 0xFF, 0xFF);
        c.borderSubtle = QColor(0xDA, 0xD7, 0xCE);
        c.textPrimary = QColor(0x1E, 0x24, 0x20);
        c.textMuted = QColor(0x5A, 0x61, 0x5B);
    }
    const QList<QColor> grounds = {c.surface, c.canvas, c.elevated};
    // Muted text is still body text: readable everywhere it sits.
    c.textMuted = ensureContrast(c.textMuted, grounds, kText, !dark);

    c.accent = resolveAccent(variant, prefs, c.surface, c.canvas).colour;
    c.accentText = readableOn(c.accent);

    // Status hues, as readable as text (they colour words as well as dots).
    c.statusOk = ensureContrast(dark ? QColor(0x66, 0xBB, 0x6A) : QColor(0x2E, 0x7D, 0x32), grounds, kText, !dark);
    c.statusWarn = ensureContrast(dark ? QColor(0xFF, 0xB7, 0x4D) : QColor(0xA1, 0x5C, 0x00), grounds, kText, !dark);
    c.statusErr = ensureContrast(dark ? QColor(0xEF, 0x53, 0x50) : QColor(0xC6, 0x28, 0x28), grounds, kText, !dark);

    // Behind a photo.
    switch (prefs.viewerCanvas) {
    case ViewerCanvasTone::NeutralGrey:
        c.viewerCanvas = QColor(0x6E, 0x6E, 0x6E);
        break;
    case ViewerCanvasTone::Darkroom:
        c.viewerCanvas = QColor(0x0E, 0x0F, 0x10);
        break;
    case ViewerCanvasTone::LightMat:
        c.viewerCanvas = QColor(0xED, 0xEB, 0xE6);
        break;
    case ViewerCanvasTone::MatchTheme:
        // The default: dark in either theme, so photos are judged against
        // the same ground (Light mat is there for a light one).
        c.viewerCanvas = QColor(0x12, 0x14, 0x17);
        break;
    }
    c.viewerText = readableOn(c.viewerCanvas);
    // The bars round it: the canvas lifted a shade towards its text.
    // Its labels are as readable as body text; the quieter ones as a control.
    c.viewerChrome = mix(c.viewerCanvas, c.viewerText, 0.07);
    if (contrastRatio(readableOn(c.viewerChrome), c.viewerChrome) < kText + 0.3) {
        // A mid tone (neutral grey): lifting it would leave its labels too
        // faint, so the bars go the other way, away from the text.
        const QColor away = c.viewerText.lightnessF() > 0.5 ? QColor(Qt::black) : QColor(Qt::white);
        c.viewerChrome = mix(c.viewerCanvas, away, 0.12);
    }
    const QColor chromeInk = readableOn(c.viewerChrome);
    const bool lightChrome = chromeInk.lightnessF() < 0.5;   // dark ink: darken to gain contrast
    c.viewerChromeText = ensureContrast(mix(c.viewerChrome, chromeInk, 0.88), {c.viewerChrome}, kText, lightChrome);
    c.viewerChromeMuted = ensureContrast(mix(c.viewerChrome, chromeInk, 0.62), {c.viewerChrome}, kUi, lightChrome);
    c.placeholder = dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 28);
    c.shadow = dark ? QColor(0, 0, 0, 160) : QColor(0, 0, 0, 90);

    // Shapes, spacing and text size.
    c.radius = 6;
    c.radiusSmall = 4;
    c.radiusLarge = 10;
    c.fontScale = appearance::snapFontScale(prefs.fontScale);
    if (prefs.density == Density::Compact) {
        c.spacing = 6;
        c.padItem = QStringLiteral("1px 4px");
        c.padHeader = QStringLiteral("3px 6px");
        c.padTab = QStringLiteral("4px 10px");
        c.padButton = QStringLiteral("3px 10px");
        c.padInput = QStringLiteral("2px 6px");
        c.padMenuItem = QStringLiteral("3px 22px 3px 10px");
        c.padMenuBar = QStringLiteral("3px 8px");
        c.padCombo = QStringLiteral("3px 6px");
        c.buttonMinHeight = 16;
        c.padRail = QStringLiteral("4px 2px 3px 2px");
        c.padToolbar = QStringLiteral("2px 4px");
        c.padToolButton = QStringLiteral("2px 6px");
        c.padDockTitle = QStringLiteral("4px 6px");
        c.padChip = QStringLiteral("1px 8px");
        c.iconRail = 20;
        c.iconToolbar = 16;
    } else {
        c.spacing = 8;
        c.padItem = QStringLiteral("3px 4px");
        c.padHeader = QStringLiteral("5px 6px");
        c.padTab = QStringLiteral("7px 14px");
        c.padButton = QStringLiteral("6px 14px");
        c.padInput = QStringLiteral("4px 8px");
        c.padMenuItem = QStringLiteral("5px 22px 5px 10px");
        c.padMenuBar = QStringLiteral("5px 10px");
        c.padCombo = QStringLiteral("5px 8px");
        c.buttonMinHeight = 20;
        c.padRail = QStringLiteral("7px 2px 6px 2px");
        c.padToolbar = QStringLiteral("4px 6px");
        c.padToolButton = QStringLiteral("4px 8px");
        c.padDockTitle = QStringLiteral("6px 8px");
        c.padChip = QStringLiteral("2px 10px");
        c.iconRail = 24;
        c.iconToolbar = 18;
    }

    // The older names, from the tokens.
    c.background = c.canvas;
    c.panel = c.surface;
    c.border = c.borderSubtle;
    c.primaryAccent = c.accent;
    c.secondaryAccent = c.statusOk;
    c.text = c.textPrimary;
    c.mutedText = c.textMuted;
    // A selected row: the accent's tint, with the text still readable on it.
    c.selectedRow = mix(c.surface, c.accent, dark ? 0.28 : 0.16);
    if (contrastRatio(c.textPrimary, c.selectedRow) < kText)
        c.selectedRow = mix(c.surface, c.accent, dark ? 0.18 : 0.10);
    // Checkbox and radio outlines: they must stand out from what they sit on.
    c.indicatorBorder = dark ? QColor(Qt::white) : ensureContrast(c.borderSubtle, {c.surface, c.canvas}, kUi, true);
    c.indicatorCheckedBorder = dark ? c.indicatorBorder : c.accent;
    c.indicatorDisabledBorder = dark ? c.textMuted : c.borderSubtle;

    // Match-status dots and badges: graphics on photos and lists, as before.
    c.statusAuto = c.statusOk;
    c.statusConfirmed = dark ? QColor(0x42, 0xA5, 0xF5) : QColor(0x15, 0x65, 0xC0);
    c.statusPending = dark ? QColor(0xFF, 0xB7, 0x4D) : QColor(0xE6, 0x9A, 0x00);
    c.statusUnmatched = c.statusErr;
    c.bestShotGold = dark ? QColor(0xFF, 0xCA, 0x28) : QColor(0xFF, 0xC1, 0x07);
    c.badgeBackground = QColor(0, 0, 0, 200);
    c.badgeText = Qt::white;

    c.warning = c.statusWarn;
    c.positive = c.statusOk;
    c.danger = c.statusErr;
    c.introduced = ensureContrast(dark ? QColor(0x64, 0xB5, 0xF6) : QColor(0x1E, 0x63, 0xC8), grounds, kText, !dark);
    // The viewer's marks and links, on its chrome (a dark ground in either
    // theme, by default): the same hues, as readable there as body text.
    {
        const bool lightChrome = readableOn(c.viewerChrome).lightnessF() < 0.5;
        c.viewerAccent = ensureContrast(c.accent, {c.viewerChrome}, kText, lightChrome);
        c.viewerGold = ensureContrast(c.bestShotGold, {c.viewerChrome}, kUi, lightChrome);
        c.viewerError = ensureContrast(c.statusErr, {c.viewerChrome}, kText, lightChrome);
        c.viewerOk = ensureContrast(c.statusOk, {c.viewerChrome}, kText, lightChrome);
        c.viewerWarn = ensureContrast(c.statusWarn, {c.viewerChrome}, kText, lightChrome);
    }
    return c;
}

} // namespace pl::theme
