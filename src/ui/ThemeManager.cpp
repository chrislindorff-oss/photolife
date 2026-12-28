#include "ui/ThemeManager.h"

#include "ui/ThemeTokens.h"

#include <QApplication>
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QProcess>
#include <QProxyStyle>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStyleOption>
#include <QTextStream>

#include <algorithm>
#include <optional>

namespace pl {

namespace {

QPalette paletteFor(const ThemeColors &c)
{
    QPalette p;
    p.setColor(QPalette::Window, c.canvas);
    p.setColor(QPalette::WindowText, c.textPrimary);
    p.setColor(QPalette::Base, c.surface);
    p.setColor(QPalette::AlternateBase, c.canvas);
    p.setColor(QPalette::ToolTipBase, c.elevated);
    p.setColor(QPalette::ToolTipText, c.textPrimary);
    p.setColor(QPalette::PlaceholderText, c.textMuted);
    p.setColor(QPalette::Text, c.textPrimary);
    p.setColor(QPalette::Button, c.surface);
    p.setColor(QPalette::ButtonText, c.textPrimary);
    p.setColor(QPalette::BrightText, c.statusErr);
    p.setColor(QPalette::Link, c.accent);
    p.setColor(QPalette::LinkVisited, c.accent);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, c.accentText);
    // Fusion draws frames and bevels from these.
    p.setColor(QPalette::Light, c.elevated);
    p.setColor(QPalette::Midlight, theme::mix(c.surface, c.borderSubtle, 0.5));
    p.setColor(QPalette::Mid, c.borderSubtle);
    p.setColor(QPalette::Dark, theme::mix(c.borderSubtle, c.textPrimary, 0.3));
    p.setColor(QPalette::Shadow, c.shadow);

    p.setColor(QPalette::Disabled, QPalette::WindowText, c.textMuted);
    p.setColor(QPalette::Disabled, QPalette::Text, c.textMuted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, c.textMuted);
    p.setColor(QPalette::Disabled, QPalette::HighlightedText, c.textMuted);
    return p;
}

QString readResource(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QTextStream in(&file);
    return in.readAll();
}

// Checkboxes in lists and trees (and menus) are drawn by Fusion, whose
// outline is the window colour darkened -- next to invisible on a dark panel,
// where a style sheet can't reach it without losing the tick. In dark mode
// they're drawn here instead: a white outline, the tick on the accent, and
// grey when disabled (a tick that can't be changed).
class IndicatorStyle : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;

    void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p, const QWidget *w) const override
    {
        const ThemeManager &theme = ThemeManager::instance();
        if ((pe != PE_IndicatorItemViewItemCheck && pe != PE_IndicatorCheckBox) || !theme.isDark()) {
            QProxyStyle::drawPrimitive(pe, opt, p, w);
            return;
        }
        const ThemeColors &c = theme.colors();
        const bool enabled = opt->state & State_Enabled;
        const bool on = opt->state & State_On;
        const bool partly = opt->state & State_NoChange;
        const int side = std::min(opt->rect.width(), opt->rect.height()) - 1;
        const QRectF box(opt->rect.x() + (opt->rect.width() - side) / 2.0 + 0.5,
                         opt->rect.y() + (opt->rect.height() - side) / 2.0 + 0.5, side - 1, side - 1);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QColor outline = enabled ? c.indicatorBorder : c.indicatorDisabledBorder;
        const QColor fill = (on || partly) ? (enabled ? c.accent : c.borderSubtle) : c.surface;
        p->setPen(QPen(outline, 1.2));
        p->setBrush(fill);
        p->drawRoundedRect(box, 3, 3);
        p->setPen(QPen(enabled ? c.accentText : c.textMuted, std::max(1.5, side / 7.0), Qt::SolidLine,
                       Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        if (on) {
            QPainterPath tick;
            tick.moveTo(box.left() + box.width() * 0.22, box.top() + box.height() * 0.52);
            tick.lineTo(box.left() + box.width() * 0.42, box.top() + box.height() * 0.72);
            tick.lineTo(box.left() + box.width() * 0.78, box.top() + box.height() * 0.30);
            p->drawPath(tick);
        } else if (partly) {
            p->drawLine(QPointF(box.left() + box.width() * 0.25, box.center().y()),
                        QPointF(box.right() - box.width() * 0.25, box.center().y()));
        }
        p->restore();
    }
};

// The desktop's own say, on Linux: GNOME's colour scheme, else whether the
// GTK theme (GNOME's or Cinnamon's) is a dark one. Unknown: nullopt.
std::optional<ThemeVariant> desktopPreference()
{
#if defined(Q_OS_LINUX)
    const auto get = [](const QString &schema, const QString &key) {
        QProcess p;
        p.start(QStringLiteral("gsettings"), {QStringLiteral("get"), schema, key});
        if (!p.waitForFinished(500) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
            p.kill();
            return QString();
        }
        return QString::fromUtf8(p.readAllStandardOutput()).trimmed().toLower();
    };
    const QString scheme = get(QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("color-scheme"));
    if (scheme.contains(QLatin1String("prefer-dark")))
        return ThemeVariant::Dark;
    if (scheme.contains(QLatin1String("prefer-light")))
        return ThemeVariant::Light;
    QString gtk = get(QStringLiteral("org.cinnamon.desktop.interface"), QStringLiteral("gtk-theme"));
    if (gtk.isEmpty())
        gtk = get(QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("gtk-theme"));
    if (!gtk.isEmpty())
        return gtk.contains(QLatin1String("dark")) ? ThemeVariant::Dark : ThemeVariant::Light;
#endif
    return std::nullopt;
}

} // namespace

ThemeManager &ThemeManager::instance()
{
    // Never destroyed: painters may ask for colours while the program ends.
    static ThemeManager *manager = new ThemeManager;
    return *manager;
}

ThemeManager::ThemeManager()
{
    resolve();   // the defaults, Light, until apply() -- as unit tests see it
}

const ThemeColors &ThemeManager::colors(ThemeVariant variant) const
{
    return variant == ThemeVariant::Dark ? m_dark : m_light;
}

void ThemeManager::resolve()
{
    m_light = theme::resolveTokens(ThemeVariant::Light, m_prefs);
    m_dark = theme::resolveTokens(ThemeVariant::Dark, m_prefs);
    const ThemeColors &showing = colors(m_variant);
    m_accentAdjusted = theme::resolveAccent(m_variant, m_prefs, showing.surface, showing.canvas).adjusted;
}

ThemeVariant ThemeManager::systemVariant() const
{
    const QString forced = qEnvironmentVariable("PHOTOLIFE_SYSTEM_THEME").trimmed().toLower();
    if (forced == QLatin1String("dark"))
        return ThemeVariant::Dark;
    if (forced == QLatin1String("light"))
        return ThemeVariant::Light;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (QGuiApplication::instance()) {
        const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
        if (scheme == Qt::ColorScheme::Dark)
            return ThemeVariant::Dark;
        if (scheme == Qt::ColorScheme::Light)
            return ThemeVariant::Light;
    }
#endif
    if (const std::optional<ThemeVariant> desktop = desktopPreference())
        return *desktop;
    // The platform's own palette: light text on a dark window is a dark theme.
    if (m_platformWindow.isValid() && m_platformText.isValid()
        && m_platformWindow.lightnessF() < m_platformText.lightnessF())
        return ThemeVariant::Dark;
    return ThemeVariant::Light;
}

QString ThemeManager::buildStyleSheet(const ThemeColors &c, QStringList *unknown)
{
    // The entry file names its parts: /* @include base.qss */
    QString qss = readResource(QStringLiteral(":/styles/theme.qss"));
    static const QRegularExpression include(QStringLiteral(R"(/\*\s*@include\s+([\w.-]+)\s*\*/)"));
    QString expanded;
    qsizetype at = 0;
    for (auto it = include.globalMatch(qss); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        expanded += qss.mid(at, m.capturedStart() - at);
        const QString part = readResource(QStringLiteral(":/styles/") + m.captured(1));
        if (part.isEmpty())
            qWarning("Theme: the style sheet part %s is missing", qPrintable(m.captured(1)));
        expanded += part;
        at = m.capturedEnd();
    }
    expanded += qss.mid(at);

    const auto px = [](int n) { return QString::number(n); };
    // A colour at some opacity, as QSS reads it (alpha 0..255).
    const auto rgba = [](const QColor &col, int alpha) {
        return QStringLiteral("rgba(%1, %2, %3, %4)").arg(col.red()).arg(col.green()).arg(col.blue()).arg(alpha);
    };
    // A padding one pixel smaller all round: a focused widget's border is a
    // pixel thicker, and this keeps its contents from shifting.
    const auto lessOne = [](const QString &pad) {
        QStringList parts = pad.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (QString &part : parts) {
            QString n = part;
            n.remove(QStringLiteral("px"));
            part = QString::number(std::max(0, n.toInt() - 1)) + QStringLiteral("px");
        }
        return parts.join(QLatin1Char(' '));
    };
    // Hover and pressed shades of the accent move towards the text colour:
    // darker on light, lighter on dark.
    const QColor accentHover = theme::mix(c.accent, c.textPrimary, 0.12);
    const QColor accentPressed = theme::mix(c.accent, c.textPrimary, 0.24);
    // A progress bar's filled part: the ok colour softened until the
    // percentage, drawn over it in the text colour, stays readable.
    QColor progressChunk = c.secondaryAccent;
    for (double t = 0.6; t > 0.05 && theme::contrastRatio(c.textPrimary, progressChunk) < 4.5; t -= 0.05)
        progressChunk = theme::mix(c.surface, c.secondaryAccent, t);
    const QList<std::pair<QString, QString>> tokens = {
        // Worked out from the tokens.
        {QStringLiteral("progressChunk"), progressChunk.name()},
        {QStringLiteral("accentHover"), accentHover.name()},
        {QStringLiteral("accentPressed"), accentPressed.name()},
        {QStringLiteral("accentTintHover"), rgba(c.accent, 20)},
        {QStringLiteral("accentTintTool"), rgba(c.accent, 26)},
        {QStringLiteral("accentTintPressed"), rgba(c.accent, 46)},
        {QStringLiteral("padButtonFocus"), lessOne(c.padButton)},
        {QStringLiteral("padInputFocus"), lessOne(c.padInput)},
        // Semantic tokens.
        {QStringLiteral("canvas"), c.canvas.name()},
        {QStringLiteral("surface"), c.surface.name()},
        {QStringLiteral("elevated"), c.elevated.name()},
        {QStringLiteral("borderSubtle"), c.borderSubtle.name()},
        {QStringLiteral("textPrimary"), c.textPrimary.name()},
        {QStringLiteral("textMuted"), c.textMuted.name()},
        {QStringLiteral("accent"), c.accent.name()},
        {QStringLiteral("accentText"), c.accentText.name()},
        {QStringLiteral("statusOk"), c.statusOk.name()},
        {QStringLiteral("statusWarn"), c.statusWarn.name()},
        {QStringLiteral("statusErr"), c.statusErr.name()},
        {QStringLiteral("viewerCanvas"), c.viewerCanvas.name()},
        {QStringLiteral("viewerChrome"), c.viewerChrome.name()},
        {QStringLiteral("viewerChromeText"), c.viewerChromeText.name()},
        {QStringLiteral("viewerChromeMuted"), c.viewerChromeMuted.name()},
        {QStringLiteral("viewerAccent"), c.viewerAccent.name()},
        {QStringLiteral("viewerChromeHover"), theme::mix(c.viewerChrome, c.viewerText, 0.14).name()},
        {QStringLiteral("viewerChromeBorder"), theme::mix(c.viewerChrome, c.viewerText, 0.18).name()},
        {QStringLiteral("radiusSmall"), px(c.radiusSmall)},
        {QStringLiteral("radiusLarge"), px(c.radiusLarge)},
        {QStringLiteral("padItem"), c.padItem},
        {QStringLiteral("padHeader"), c.padHeader},
        {QStringLiteral("padTab"), c.padTab},
        {QStringLiteral("padButton"), c.padButton},
        {QStringLiteral("padInput"), c.padInput},
        {QStringLiteral("padMenuItem"), c.padMenuItem},
        {QStringLiteral("padMenuBar"), c.padMenuBar},
        {QStringLiteral("padCombo"), c.padCombo},
        {QStringLiteral("buttonMinHeight"), px(c.buttonMinHeight)},
        {QStringLiteral("padRail"), c.padRail},
        {QStringLiteral("padToolbar"), c.padToolbar},
        {QStringLiteral("padToolButton"), c.padToolButton},
        {QStringLiteral("padDockTitle"), c.padDockTitle},
        {QStringLiteral("padChip"), c.padChip},
        // Older names.
        {QStringLiteral("background"), c.background.name()},
        {QStringLiteral("panel"), c.panel.name()},
        {QStringLiteral("border"), c.border.name()},
        {QStringLiteral("primaryAccent"), c.primaryAccent.name()},
        {QStringLiteral("secondaryAccent"), c.secondaryAccent.name()},
        {QStringLiteral("text"), c.text.name()},
        {QStringLiteral("mutedText"), c.mutedText.name()},
        {QStringLiteral("selectedRow"), c.selectedRow.name()},
        {QStringLiteral("indicatorBorder"), c.indicatorBorder.name()},
        {QStringLiteral("indicatorCheckedBorder"), c.indicatorCheckedBorder.name()},
        {QStringLiteral("indicatorDisabledBorder"), c.indicatorDisabledBorder.name()},
        {QStringLiteral("radius"), px(c.radius)},
    };
    for (const auto &[name, value] : tokens)
        expanded.replace(QLatin1Char('@') + name + QLatin1Char('@'), value);

    static const QRegularExpression leftover(QStringLiteral(R"(@([A-Za-z][A-Za-z0-9]*)@)"));
    QStringList left;
    for (auto it = leftover.globalMatch(expanded); it.hasNext();) {
        const QString name = it.next().captured(1);
        if (!left.contains(name))
            left << name;
    }
    if (!left.isEmpty())
        qWarning("Theme: unknown style sheet tokens: %s", qPrintable(left.join(QStringLiteral(", "))));
    if (unknown)
        *unknown = left;
    return expanded;
}

void ThemeManager::apply(QApplication &app, const AppearancePrefs &prefs)
{
    if (!m_applied) {
        // What the platform gave, before ours: the text size to scale, and
        // its palette's say on light or dark.
        m_baseFont = app.font();
        const QPalette platform = app.palette();
        m_platformWindow = platform.color(QPalette::Window);
        m_platformText = platform.color(QPalette::WindowText);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
            if (m_prefs.themeMode == ThemeMode::System && qApp)
                reapply(*qApp);
        });
#endif
    }
    AppearancePrefs p = prefs;
    p.fontScale = appearance::snapFontScale(p.fontScale);
    const ThemeVariant variant = p.themeMode == ThemeMode::Dark    ? ThemeVariant::Dark
                                 : p.themeMode == ThemeMode::Light ? ThemeVariant::Light
                                                                   : systemVariant();
    const bool changed = !m_applied || p != m_prefs || variant != m_variant;
    m_prefs = p;
    m_variant = variant;
    resolve();

    if (!m_styleSet) {
        app.setStyle(new IndicatorStyle(QStyleFactory::create(QStringLiteral("Fusion"))));
        m_styleSet = true;
    }
    const ThemeColors &c = colors();
    app.setPalette(paletteFor(c));

    QFont font = m_baseFont;
    if (m_baseFont.pointSizeF() > 0)
        font.setPointSizeF(m_baseFont.pointSizeF() * c.fontScale);
    else if (m_baseFont.pixelSize() > 0)
        font.setPixelSize(qRound(m_baseFont.pixelSize() * c.fontScale));
    if (font != app.font())
        app.setFont(font);

    // Setting a style sheet re-polishes every widget: only when it differs.
    const QString qss = buildStyleSheet(c);
    if (qss != m_styleSheet || !m_applied) {
        m_styleSheet = qss;
        app.setStyleSheet(qss);
    }
    m_applied = true;
    if (changed)
        emit themeChanged();
}

void ThemeManager::reapply(QApplication &app)
{
    const AppearancePrefs prefs = m_prefs;
    apply(app, prefs);
}

} // namespace pl
