// The theme's colours: every theme and accent readable, a custom accent
// that isn't made readable, a bad one replaced, text sizes kept to the steps.

#include "settings/Appearance.h"
#include "ui/ThemeTokens.h"

#include <QtTest>

using namespace pl;
using namespace pl::theme;

namespace {

const QList<AccentPreset> kPresets = {AccentPreset::Forest, AccentPreset::Slate, AccentPreset::Ochre,
                                      AccentPreset::Plum, AccentPreset::Teal};
const QList<ThemeVariant> kVariants = {ThemeVariant::Light, ThemeVariant::Dark};

QString label(ThemeVariant v, AccentPreset a)
{
    return (v == ThemeVariant::Dark ? QStringLiteral("dark/") : QStringLiteral("light/"))
           + appearance::toString(a);
}

} // namespace

class TestThemeTokens : public QObject
{
    Q_OBJECT

private slots:
    void contrastMaths()
    {
        QCOMPARE(qRound(contrastRatio(Qt::black, Qt::white)), 21);
        QCOMPARE(contrastRatio(Qt::white, Qt::white), 1.0);
        QCOMPARE(contrastRatio(Qt::black, Qt::white), contrastRatio(Qt::white, Qt::black));
        QVERIFY(qAbs(relativeLuminance(Qt::white) - 1.0) < 1e-9);
        QVERIFY(relativeLuminance(Qt::black) < 1e-9);

        const QColor fixed = ensureContrast(QColor("#B0B0B0"), {Qt::white}, 4.5, true);
        QVERIFY(contrastRatio(fixed, Qt::white) >= 4.5);
        QCOMPARE(readableOn(Qt::white), QColor("#141618"));
        QCOMPARE(readableOn(Qt::black), QColor(Qt::white));
    }

    // Every theme, with every accent and density: text, muted text, the
    // accent and its text all at least 4.5:1, status colours 4.5:1 on panels.
    void everyPresetIsReadable()
    {
        for (const ThemeVariant v : kVariants) {
            for (const AccentPreset a : kPresets) {
                for (const Density d : {Density::Comfortable, Density::Compact}) {
                    AppearancePrefs p;
                    p.accent = a;
                    p.density = d;
                    const ThemeColors c = resolveTokens(v, p);
                    const QString what = label(v, a);
                    for (const QColor &bg : {c.canvas, c.surface, c.elevated}) {
                        QVERIFY2(contrastRatio(c.textPrimary, bg) >= 4.5, qPrintable(what + " text"));
                        QVERIFY2(contrastRatio(c.textMuted, bg) >= 4.5, qPrintable(what + " muted"));
                    }
                    QVERIFY2(contrastRatio(c.accent, c.surface) >= 4.5, qPrintable(what + " accent/surface"));
                    QVERIFY2(contrastRatio(c.accent, c.canvas) >= 4.5, qPrintable(what + " accent/canvas"));
                    QVERIFY2(contrastRatio(c.accentText, c.accent) >= 4.5, qPrintable(what + " accentText"));
                    QVERIFY2(contrastRatio(c.textPrimary, c.selectedRow) >= 4.5, qPrintable(what + " selected"));
                    for (const QColor &s : {c.statusOk, c.statusWarn, c.statusErr})
                        QVERIFY2(contrastRatio(s, c.surface) >= 3.0, qPrintable(what + " status"));
                    QVERIFY2(contrastRatio(c.viewerText, c.viewerCanvas) >= 4.5, qPrintable(what + " viewer"));
                    // The older names follow the tokens.
                    QCOMPARE(c.background, c.canvas);
                    QCOMPARE(c.panel, c.surface);
                    QCOMPARE(c.primaryAccent, c.accent);
                    QCOMPARE(c.text, c.textPrimary);
                    QCOMPARE(c.mutedText, c.textMuted);
                }
            }
        }
    }

    void viewerTonesAreReadable()
    {
        for (const ThemeVariant v : kVariants) {
            for (const ViewerCanvasTone t : {ViewerCanvasTone::MatchTheme, ViewerCanvasTone::NeutralGrey,
                                             ViewerCanvasTone::Darkroom, ViewerCanvasTone::LightMat}) {
                AppearancePrefs p;
                p.viewerCanvas = t;
                const ThemeColors c = resolveTokens(v, p);
                QVERIFY2(contrastRatio(c.viewerText, c.viewerCanvas) >= 4.5,
                         qPrintable(appearance::toString(t)));
                // The bars round it: labels readable, quieter text still legible.
                QVERIFY2(contrastRatio(c.viewerChromeText, c.viewerChrome) >= 4.5,
                         qPrintable(appearance::toString(t)));
                QVERIFY2(contrastRatio(c.viewerChromeMuted, c.viewerChrome) >= 3.0,
                         qPrintable(appearance::toString(t)));
                // Its marks and links (the details panel's, on that chrome).
                for (const QColor &text : {c.viewerAccent, c.viewerError, c.viewerOk, c.viewerWarn})
                    QVERIFY2(contrastRatio(text, c.viewerChrome) >= 4.5, qPrintable(appearance::toString(t)));
                QVERIFY2(contrastRatio(c.viewerGold, c.viewerChrome) >= 3.0, qPrintable(appearance::toString(t)));
            }
        }
        AppearancePrefs p;
        p.viewerCanvas = ViewerCanvasTone::Darkroom;
        QCOMPARE(resolveTokens(ThemeVariant::Light, p).viewerCanvas, QColor("#0E0F10"));
        // The default is dark in either theme; Light mat is the light one.
        p.viewerCanvas = ViewerCanvasTone::MatchTheme;
        QVERIFY(resolveTokens(ThemeVariant::Dark, p).viewerCanvas.lightnessF() < 0.2);
        QVERIFY(resolveTokens(ThemeVariant::Light, p).viewerCanvas.lightnessF() < 0.2);
        p.viewerCanvas = ViewerCanvasTone::LightMat;
        QVERIFY(resolveTokens(ThemeVariant::Light, p).viewerCanvas.lightnessF() > 0.8);
    }

    void customAccent()
    {
        AppearancePrefs p;
        p.accent = AccentPreset::Custom;

        // Bad or missing: forest, and said so.
        for (const QString &bad : {QString(), QStringLiteral("green"), QStringLiteral("#12345"),
                                   QStringLiteral("#GGGGGG")}) {
            p.customAccentHex = bad;
            const ResolvedAccent r = resolveAccent(ThemeVariant::Light, p, Qt::white, QColor("#F4F3EE"));
            QVERIFY2(r.fellBack, qPrintable(bad));
            QCOMPARE(r.colour, presetAccent(AccentPreset::Forest, ThemeVariant::Light));
        }

        // Yellow on a light theme can't be read: darkened until it can.
        p.customAccentHex = QStringLiteral("#FFFF00");
        const ThemeColors light = resolveTokens(ThemeVariant::Light, p);
        QVERIFY(contrastRatio(light.accent, light.surface) >= 4.5);
        QVERIFY(contrastRatio(light.accent, light.canvas) >= 4.5);
        QVERIFY(contrastRatio(light.accentText, light.accent) >= 4.5);
        QVERIFY(resolveAccent(ThemeVariant::Light, p, light.surface, light.canvas).adjusted);
        // ...and it's still a yellow, not grey.
        QVERIFY(light.accent.hsvSaturationF() > 0.5);

        // On dark it reads as it is.
        const ResolvedAccent dark = resolveAccent(ThemeVariant::Dark, p, QColor("#1F2328"), QColor("#16191D"));
        QVERIFY(!dark.adjusted);
        QCOMPARE(dark.colour, QColor("#FFFF00"));

        // Lower case is fine.
        p.customAccentHex = QStringLiteral("#2e6b4f");
        QVERIFY(!resolveAccent(ThemeVariant::Light, p, Qt::white, QColor("#F4F3EE")).fellBack);
    }

    void densityAndTextSize()
    {
        AppearancePrefs p;
        const ThemeColors comfy = resolveTokens(ThemeVariant::Light, p);
        p.density = Density::Compact;
        const ThemeColors compact = resolveTokens(ThemeVariant::Light, p);
        QVERIFY(compact.spacing < comfy.spacing);
        QVERIFY(compact.buttonMinHeight < comfy.buttonMinHeight);
        QVERIFY(compact.padButton != comfy.padButton);
        QVERIFY(compact.iconRail < comfy.iconRail);
        QVERIFY(compact.iconToolbar < comfy.iconToolbar);
        for (const ThemeColors *c : {&comfy, &compact})
            for (const QString &pad : {c->padRail, c->padToolbar, c->padToolButton, c->padDockTitle, c->padChip})
                QVERIFY(!pad.isEmpty());
        QVERIFY(compact.padToolButton != comfy.padToolButton);
        QCOMPARE(comfy.padButton, QStringLiteral("6px 14px"));   // as before the redesign

        p.fontScale = 1.25;
        QCOMPARE(resolveTokens(ThemeVariant::Dark, p).fontScale, 1.25);

        QCOMPARE(appearance::snapFontScale(1.0), 1.0);
        QCOMPARE(appearance::snapFontScale(1.3), 1.25);
        QCOMPARE(appearance::snapFontScale(0.5), 0.9);
        QCOMPARE(appearance::snapFontScale(1.06), 1.1);
        QCOMPARE(appearance::snapFontScale(qQNaN()), 1.0);
        QCOMPARE(appearance::snapFontScale(-3), 1.0);
    }
};

QTEST_GUILESS_MAIN(TestThemeTokens)
#include "tst_themetokens.moc"
