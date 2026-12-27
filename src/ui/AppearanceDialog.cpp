#include "ui/AppearanceDialog.h"

#include "settings/Settings.h"
#include "ui/ThemeManager.h"
#include "ui/ThemeTokens.h"

#include <QApplication>
#include <QButtonGroup>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace pl {

namespace {

// A round swatch of `colour`; an outlined empty one when there's no colour.
QIcon swatch(const QColor &colour, const QColor &outline)
{
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    QPixmap pm(QSize(22, 22) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(outline, 1));
    p.setBrush(colour.isValid() ? QBrush(colour) : QBrush(Qt::NoBrush));
    p.drawEllipse(QRectF(2.5, 2.5, 17, 17));
    if (!colour.isValid()) {   // a "+": pick a colour
        p.drawLine(QPointF(11, 7), QPointF(11, 15));
        p.drawLine(QPointF(7, 11), QPointF(15, 11));
    }
    return QIcon(pm);
}

QString accentName(AccentPreset accent)
{
    switch (accent) {
    case AccentPreset::Forest: return AppearanceDialog::tr("Forest");
    case AccentPreset::Slate: return AppearanceDialog::tr("Slate");
    case AccentPreset::Ochre: return AppearanceDialog::tr("Ochre");
    case AccentPreset::Plum: return AppearanceDialog::tr("Plum");
    case AccentPreset::Teal: return AppearanceDialog::tr("Teal");
    case AccentPreset::Custom: return AppearanceDialog::tr("Your own colour");
    }
    return {};
}

// A row of radio buttons in `group`, ids as given.
QHBoxLayout *radioRow(QButtonGroup *group, const QList<std::pair<int, QString>> &choices, QWidget *parent)
{
    auto *row = new QHBoxLayout;
    for (const auto &[id, text] : choices) {
        auto *b = new QRadioButton(text, parent);
        group->addButton(b, id);
        row->addWidget(b);
    }
    row->addStretch(1);
    return row;
}

} // namespace

void AppearanceDialog::commit(Settings &settings, const AppearancePrefs &prefs)
{
    settings.setAppearance(prefs);
    ThemeManager::instance().apply(*qApp, prefs);
    // Builds without Appearance read only Dark Mode: keep it saying what shows.
    settings.setDarkModeEnabled(ThemeManager::instance().isDark());
}

AppearanceDialog::AppearanceDialog(Settings &settings, QWidget *parent)
    : QDialog(parent), m_settings(settings)
{
    setWindowTitle(tr("Appearance"));
    setModal(false);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    m_mode = new QButtonGroup(this);
    form->addRow(tr("Theme:"), radioRow(m_mode,
                                        {{int(ThemeMode::System), tr("Same as the system")},
                                         {int(ThemeMode::Light), tr("Light")},
                                         {int(ThemeMode::Dark), tr("Dark")}},
                                        this));

    m_accent = new QButtonGroup(this);
    auto *swatches = new QHBoxLayout;
    swatches->setSpacing(4);
    for (const AccentPreset a : {AccentPreset::Forest, AccentPreset::Slate, AccentPreset::Ochre,
                                 AccentPreset::Plum, AccentPreset::Teal, AccentPreset::Custom}) {
        auto *b = new QToolButton(this);
        b->setCheckable(true);
        b->setProperty("toggle", true);   // marked when chosen (views.qss)
        b->setIconSize(QSize(22, 22));
        b->setToolTip(accentName(a));
        b->setAccessibleName(accentName(a));
        m_accent->addButton(b, int(a));
        swatches->addWidget(b);
        if (a == AccentPreset::Custom)
            m_customSwatch = b;
    }
    auto *choose = new QPushButton(tr("Choose…"), this);
    choose->setToolTip(tr("Pick your own accent colour"));
    choose->setAutoDefault(false);   // not filled as the dialog's default button
    swatches->addWidget(choose);
    swatches->addStretch(1);
    form->addRow(tr("Accent colour:"), swatches);
    m_accentNote = new QLabel(this);
    m_accentNote->setWordWrap(true);
    form->addRow(QString(), m_accentNote);

    m_density = new QButtonGroup(this);
    form->addRow(tr("Spacing:"), radioRow(m_density,
                                          {{int(Density::Comfortable), tr("Comfortable")},
                                           {int(Density::Compact), tr("Compact")}},
                                          this));

    m_scale = new QButtonGroup(this);
    QList<std::pair<int, QString>> scales;
    for (int i = 0; i < appearance::fontScales().size(); ++i)
        scales.append({i, tr("%1%").arg(qRound(appearance::fontScales().at(i) * 100))});
    form->addRow(tr("Text size:"), radioRow(m_scale, scales, this));

    m_canvas = new QButtonGroup(this);
    form->addRow(tr("Photo background:"),
                 radioRow(m_canvas,
                          {{int(ViewerCanvasTone::MatchTheme), tr("Match the theme")},
                           {int(ViewerCanvasTone::NeutralGrey), tr("Neutral grey")},
                           {int(ViewerCanvasTone::Darkroom), tr("Darkroom")},
                           {int(ViewerCanvasTone::LightMat), tr("Light mat")}},
                          this));
    auto *canvasNote = new QLabel(tr("Behind a photo in the photo viewer and Compare."), this);
    canvasNote->setWordWrap(true);
    form->addRow(QString(), canvasNote);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close | QDialogButtonBox::RestoreDefaults, this);
    buttons->button(QDialogButtonBox::RestoreDefaults)->setText(tr("Reset to Defaults"));
    for (QAbstractButton *b : buttons->buttons())
        if (auto *push = qobject_cast<QPushButton *>(b))
            push->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this,
            [this] { change(AppearancePrefs{}); });

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addStretch(1);
    layout->addWidget(buttons);

    // Any choice: saved and shown straight away.
    const auto changed = [this](auto edit) {
        return [this, edit](QAbstractButton *, bool on) {
            if (!on || m_syncing)
                return;
            AppearancePrefs p = ThemeManager::instance().prefs();
            edit(p);
            change(p);
        };
    };
    connect(m_mode, &QButtonGroup::buttonToggled, this,
            changed([this](AppearancePrefs &p) { p.themeMode = ThemeMode(m_mode->checkedId()); }));
    connect(m_accent, &QButtonGroup::buttonToggled, this, [this](QAbstractButton *b, bool on) {
        if (!on || m_syncing)
            return;
        AppearancePrefs p = ThemeManager::instance().prefs();
        const auto accent = AccentPreset(m_accent->id(b));
        if (accent == AccentPreset::Custom && !appearance::isValidHex(p.customAccentHex)) {
            chooseCustomColour();   // nothing chosen yet: choose one
            return;
        }
        p.accent = accent;
        change(p);
    });
    connect(choose, &QPushButton::clicked, this, &AppearanceDialog::chooseCustomColour);
    connect(m_density, &QButtonGroup::buttonToggled, this,
            changed([this](AppearancePrefs &p) { p.density = Density(m_density->checkedId()); }));
    connect(m_scale, &QButtonGroup::buttonToggled, this, changed([this](AppearancePrefs &p) {
                p.fontScale = appearance::fontScales().value(m_scale->checkedId(), 1.0);
            }));
    connect(m_canvas, &QButtonGroup::buttonToggled, this, changed([this](AppearancePrefs &p) {
                p.viewerCanvas = ViewerCanvasTone(m_canvas->checkedId());
            }));

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &AppearanceDialog::sync);
    sync();
}

void AppearanceDialog::change(const AppearancePrefs &prefs)
{
    commit(m_settings, prefs);
    sync();   // in case nothing changed, and to show a fallback or adjustment
}

void AppearanceDialog::chooseCustomColour()
{
    AppearancePrefs p = ThemeManager::instance().prefs();
    const QColor start = appearance::isValidHex(p.customAccentHex) ? QColor(p.customAccentHex)
                                                                    : ThemeManager::instance().colors().accent;
    const QColor picked = QColorDialog::getColor(start, this, tr("Accent Colour"));
    if (picked.isValid()) {
        p.accent = AccentPreset::Custom;
        p.customAccentHex = picked.name().toUpper();
        change(p);
    } else {
        sync();   // back to what was chosen
    }
}

void AppearanceDialog::sync()
{
    m_syncing = true;
    const ThemeManager &tm = ThemeManager::instance();
    const AppearancePrefs &p = tm.prefs();
    const ThemeColors &c = tm.colors();

    const auto check = [](QButtonGroup *group, int id) {
        if (QAbstractButton *b = group->button(id))
            b->setChecked(true);
    };
    check(m_mode, int(p.themeMode));
    check(m_accent, int(p.accent));
    check(m_density, int(p.density));
    check(m_scale, int(appearance::fontScales().indexOf(appearance::snapFontScale(p.fontScale))));
    check(m_canvas, int(p.viewerCanvas));

    // Each swatch as it shows in this theme.
    for (QAbstractButton *b : m_accent->buttons()) {
        const auto accent = AccentPreset(m_accent->id(b));
        QColor colour = theme::presetAccent(accent, tm.variant());
        if (accent == AccentPreset::Custom)
            colour = appearance::isValidHex(p.customAccentHex) ? QColor(p.customAccentHex) : QColor();
        b->setIcon(swatch(colour, c.borderSubtle));
    }
    if (p.accent == AccentPreset::Custom && tm.accentAdjusted())
        m_accentNote->setText(tr("Adjusted for readability: %1 shows as %2 in this theme.")
                                  .arg(p.customAccentHex, c.accent.name().toUpper()));
    else
        m_accentNote->clear();
    m_accentNote->setVisible(!m_accentNote->text().isEmpty());
    m_syncing = false;
}

} // namespace pl
