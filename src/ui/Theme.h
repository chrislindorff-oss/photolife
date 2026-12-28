#pragma once

#include <QColor>
#include <QString>

class QApplication;

namespace pl {

// Which palette is showing: Light ("Field Daylight") or Dark ("Darkroom
// Slate"). The user picks System, Light or Dark (View > Theme, kept by
// Settings::appearance()); ThemeManager resolves System to one of these.
enum class ThemeVariant {
    Light,
    Dark,
};

// All named colors the app's styling (QSS + hand-painted widgets) draws
// from. Keeping every color as a named field here -- rather than scattered
// literal QColor/hex-string constants throughout MainWindow.cpp,
// ReviewPane.cpp, TaxonomyTreeModel.cpp, MapView.cpp -- is what makes the
// whole app re-themeable between Light and Dark from one place.
//
// Field groups:
//  - Chrome: background/panel/border/text/mutedText/selectedRow plus the two
//    accent colors, consumed by theme.qss token substitution.
//  - Semantic status colors: consumed directly by CaptureDelegate's
//    hand-painted status dot, TaxonomyTreeModel's coverage-column foreground,
//    the Postgres connection indicator, and the "Missing Taxa" warning color --
//    all places QSS cannot reach because the color is baked into a paint()
//    call or an inline rich-text HTML string rather than a QWidget property.
struct ThemeColors {
    // --- Semantic tokens (ThemeTokens::resolveTokens) ----------------------
    // New code should use these; the older names below are filled from them.
    QColor canvas;          // bg.canvas: window background
    QColor surface;         // bg.surface: lists, inputs, panels
    QColor elevated;        // bg.elevated: menus, popups, cards
    QColor borderSubtle;    // border.subtle
    QColor textPrimary;     // text.primary
    QColor textMuted;       // text.muted
    QColor accent;          // accent.primary
    QColor accentText;      // accent.text: text on the accent
    QColor statusOk;        // status.ok
    QColor statusWarn;      // status.warn
    QColor statusErr;       // status.err
    QColor viewerCanvas;    // viewer.canvas: behind a photo in the viewer and Compare
    QColor viewerText;      // ...and messages drawn on it
    QColor viewerChrome;    // the viewer's bars round the photo: the canvas, a shade lifted
    QColor viewerChromeText;   // ...their labels
    QColor viewerChromeMuted;  // ...their quieter text and idle icons
    QColor viewerAccent, viewerGold, viewerError, viewerOk, viewerWarn;   // ...marks and links on them
    QColor placeholder;     // a thumbnail not loaded yet
    QColor shadow;          // a hairline round a thumbnail
    int radiusSmall = 4;
    int radiusLarge = 10;
    int spacing = 8;        // the layout unit; smaller when compact
    double fontScale = 1.0;
    // Density: QSS padding values ("3px 4px") for the parts that grow or shrink.
    QString padItem, padHeader, padTab, padButton, padInput, padMenuItem, padMenuBar, padCombo;
    int buttonMinHeight = 20;
    // The rail, tool bars, dock titles and chips.
    QString padRail, padToolbar, padToolButton, padDockTitle, padChip;
    int iconRail = 24;      // the nav rail's icons
    int iconToolbar = 18;   // tool bars' icons

    // --- Older names, kept so existing call sites and QSS tokens work ------
    // Chrome
    QColor background;
    QColor panel;
    QColor border;
    QColor primaryAccent;
    QColor secondaryAccent;
    QColor text;
    QColor mutedText;
    QColor selectedRow;
    QColor indicatorBorder;          // checkbox / radio outline: white in dark mode, to stand out
    QColor indicatorCheckedBorder;   // ...when ticked
    QColor indicatorDisabledBorder;  // ...when it can't be changed
    int radius = 6;

    // Match-status semantics (CaptureDelegate status dot; same hues reused
    // for TaxonomyTreeModel's coverage tick / Postgres indicator where the
    // meaning lines up: "auto" and "positive/connected" share a color family,
    // "unmatched" and "disconnected" share another).
    QColor statusAuto;         // green - auto-matched
    QColor statusConfirmed;    // blue  - confirmed
    QColor statusPending;      // amber - needs review
    QColor statusUnmatched;    // red   - unmatched / disconnected

    QColor bestShotGold;
    QColor badgeBackground;    // file-type/GPS pill background
    QColor badgeText;          // file-type/GPS pill text

    QColor warning;            // Missing Taxa conservation-status rows
    QColor positive;           // Postgres connected / "has photos in subtree"
    QColor danger;             // Postgres disconnected / not photographed under a threatened filter
    QColor introduced;         // introduced species under the introduced filter
};

// The colours for a variant, as the current appearance (accent, density,
// text size, viewer background) resolves them -- see ThemeManager. The
// reference stays valid for the program's lifetime; its values change when
// the appearance does (ThemeManager::themeChanged()).
const ThemeColors &themeColors(ThemeVariant variant);
// The colours showing now: themeColors(currentThemeVariant()).
const ThemeColors &currentThemeColors();

// The variant most recently applied via applyTheme(), so call sites outside
// Theme.cpp (delegates, models, panes) can pick up the *current* theme's
// colors rather than being hardcoded to Light. Defaults to Light before
// applyTheme() has ever been called (e.g. in unit tests that construct
// widgets without a full app startup).
ThemeVariant currentThemeVariant();

// Shows `variant` (Light or Dark), keeping the rest of the appearance:
// ThemeManager::apply() with that theme mode. Safe before any window
// exists, again later to re-theme live, and in headless runs.
void applyTheme(QApplication &app, ThemeVariant variant);

} // namespace pl
