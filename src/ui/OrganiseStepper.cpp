#include "ui/OrganiseStepper.h"

#include "ui/ThemeManager.h"
#include "ui/ThemeTokens.h"

#include <QButtonGroup>
#include <QEnterEvent>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

namespace pl {

using organise::Stage;

namespace {

QString stageTip(Stage stage)
{
    switch (stage) {
    case Stage::BringIn:
        return OrganiseStepper::tr("Import photos from a camera card, or open a folder of them.");
    case Stage::NameCull:
        return OrganiseStepper::tr("Name the first photo of each taxon (the photos after it go with it), "
                                   "reject the poor ones and mark the best.");
    case Stage::Locate:
        return OrganiseStepper::tr("Optional: give the photos without a location one, from a map or the "
                                   "folder's GPS track.");
    case Stage::Organise:
        return OrganiseStepper::tr("Move each named run into a folder of its name, and rejects into "
                                   "\u201cRejects\u201d. It can be undone.");
    case Stage::Library:
        return OrganiseStepper::tr("Organised folders join the library, so their photos show in the "
                                   "Reference Tree.");
    }
    return {};
}

int padding()
{
    return std::max(4, ThemeManager::instance().colors().spacing);
}

} // namespace

QList<KeyHint> keysFor(Stage stage, bool advanced)
{
    const auto t = [](const char *s) { return OrganiseStepper::tr(s); };
    switch (stage) {
    case Stage::NameCull: {
        QList<KeyHint> keys{{QStringLiteral("N"), t("name")},
                            {QStringLiteral("E"), t("end of run")},
                            {QStringLiteral("R"), t("reject")},
                            {QStringLiteral("B"), t("best")},
                            {QStringLiteral("U"), t("not sure")},
                            {t("Shift+U"), t("next not sure")},
                            {QStringLiteral("C"), t("compare")},
                            {QStringLiteral("T"), t("notes")}};
        if (advanced)
            keys.append({QStringLiteral("I"), t("identify")});
        return keys;
    }
    case Stage::Locate:
        return {{QStringLiteral("G"), t("set location")},
                {t("Shift+G"), t("from the track")},
                {QStringLiteral("V"), t("full size")}};
    case Stage::BringIn:
    case Stage::Organise:
    case Stage::Library:
        break;
    }
    return {{QStringLiteral("V"), t("full size")}, {QStringLiteral("F11"), t("full screen")}};
}

// ---------------------------------------------------------------- StageButton

StageButton::StageButton(Stage stage, QWidget *parent) : QAbstractButton(parent), m_stage(stage)
{
    setCheckable(true);
    // Keys stay with the photos: the stages are clicked.
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setText(organise::stageName(stage));
    setToolTip(stageTip(stage));
    setAccessibleName(text());
}

void StageButton::setStatus(const organise::StageStatus &status)
{
    if (status.done == m_status.done && status.summary == m_status.summary)
        return;
    m_status = status;
    setAccessibleDescription((status.done ? tr("Done. ") : QString()) + status.summary);
    // The summary in full: it's cut short when the window is narrow.
    setToolTip(status.summary.isEmpty() ? stageTip(m_stage)
                                        : QStringLiteral("<b>%1</b><br>%2").arg(status.summary.toHtmlEscaped(),
                                                                                 stageTip(m_stage).toHtmlEscaped()));
    update();
}

QSize StageButton::minimumSizeHint() const
{
    const int pad = padding();
    const int d = fontMetrics().height() * 8 / 5;
    QFont bold = font();
    bold.setBold(true);
    const int nameW = QFontMetrics(bold).horizontalAdvance(text());
    return {pad * 2 + d + pad + std::max(nameW, 60), sizeHint().height()};
}

QSize StageButton::sizeHint() const
{
    const int pad = padding();
    const QFontMetrics fm = fontMetrics();
    const int d = fm.height() * 8 / 5;
    const int lines = 2 * fm.height() + 2;
    return {pad * 2 + d + pad + 150, pad + std::max(d, lines) + pad + 3};
}

void StageButton::enterEvent(QEnterEvent *event)
{
    m_hover = true;
    update();
    QAbstractButton::enterEvent(event);
}

void StageButton::leaveEvent(QEvent *event)
{
    m_hover = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void StageButton::paintEvent(QPaintEvent *)
{
    const ThemeColors &c = ThemeManager::instance().colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int pad = padding();
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = c.radius;

    // The chosen stage: filled, with an accent edge along its foot.
    if (isChecked()) {
        p.setPen(Qt::NoPen);
        p.setBrush(c.selectedRow);
        p.drawRoundedRect(box, radius, radius);
        QPainterPath clip;
        clip.addRoundedRect(box, radius, radius);
        p.save();
        p.setClipPath(clip);
        p.setBrush(c.accent);
        p.drawRect(QRectF(box.left(), box.bottom() - 3, box.width(), 3));
        p.restore();
    } else if (m_hover) {
        QColor tint = c.accent;
        tint.setAlphaF(ThemeManager::instance().isDark() ? 0.16 : 0.08);
        p.setPen(Qt::NoPen);
        p.setBrush(tint);
        p.drawRoundedRect(box, radius, radius);
    }

    // The number, or a tick once done.
    const QFontMetrics fm = fontMetrics();
    const int d = fm.height() * 8 / 5;
    const QRectF circle(pad, (height() - 3 - d) / 2.0, d, d);
    QColor fill, ink;
    if (m_status.done) {
        fill = c.statusOk;
        ink = theme::readableOn(fill);
    } else if (isChecked()) {
        fill = c.accent;
        ink = c.accentText;
    }
    if (fill.isValid()) {
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawEllipse(circle);
    } else {
        p.setPen(QPen(c.textMuted, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(circle.adjusted(0.75, 0.75, -0.75, -0.75));
        ink = c.textMuted;
    }
    if (m_status.done) {
        QPainterPath tick;
        const QPointF o = circle.topLeft();
        tick.moveTo(o + QPointF(d * 0.28, d * 0.52));
        tick.lineTo(o + QPointF(d * 0.44, d * 0.68));
        tick.lineTo(o + QPointF(d * 0.73, d * 0.36));
        p.setPen(QPen(ink, std::max(1.6, d / 10.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(tick);
    } else {
        QFont num = font();
        num.setBold(true);
        p.setFont(num);
        p.setPen(ink);
        p.drawText(circle, Qt::AlignCenter, QString::number(int(m_stage) + 1));
    }

    // The name (and "optional"), and how far it's got under it.
    const int x = int(circle.right()) + pad;
    const int w = width() - x - pad;
    const int top = (height() - 3 - (2 * fm.height() + 2)) / 2;
    QFont bold = font();
    bold.setBold(isChecked());
    p.setFont(bold);
    p.setPen(isChecked() || m_hover ? c.textPrimary : c.text);
    const QFontMetrics bm(bold);
    const QString name = bm.elidedText(text(), Qt::ElideRight, w);
    p.drawText(QRect(x, top, w, fm.height()), Qt::AlignLeft | Qt::AlignVCenter, name);
    if (organise::stageIsOptional(m_stage)) {
        const int used = bm.horizontalAdvance(name) + fm.horizontalAdvance(QLatin1Char(' '));
        p.setFont(font());
        p.setPen(c.textMuted);
        p.drawText(QRect(x + used, top, std::max(0, w - used), fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                   fm.elidedText(tr("optional"), Qt::ElideRight, std::max(0, w - used)));
    }
    p.setFont(font());
    p.setPen(c.textMuted);
    p.drawText(QRect(x, top + fm.height() + 2, w, fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
               fm.elidedText(m_status.summary, Qt::ElideRight, w));
}

// ------------------------------------------------------------ OrganiseStepper

OrganiseStepper::OrganiseStepper(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("organiseStepper"));
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    m_group = new QButtonGroup(this);
    m_group->setExclusive(true);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(18);   // room for the connectors
    for (int s = 0; s < organise::kStageCount; ++s) {
        auto *b = new StageButton(Stage(s), this);
        m_buttons << b;
        m_group->addButton(b, s);
        row->addWidget(b, 1);
    }
    m_buttons.first()->setChecked(true);
    connect(m_group, &QButtonGroup::idClicked, this, [this](int id) {
        m_stage = Stage(id);
        emit stageChosen(m_stage);
    });
    followTheme(this, [this] {
        for (StageButton *b : std::as_const(m_buttons)) {
            b->updateGeometry();
            b->update();
        }
        update();
    });
}

void OrganiseStepper::setReport(const organise::StageReport &report)
{
    for (int s = 0; s < organise::kStageCount; ++s)
        m_buttons.at(s)->setStatus(report.stages[size_t(s)]);
    update();   // the connectors
}

void OrganiseStepper::setStage(Stage stage)
{
    m_stage = stage;
    m_buttons.at(int(stage))->setChecked(true);
}

void OrganiseStepper::paintEvent(QPaintEvent *)
{
    // A line between each stage and the next: green once the first is done.
    const ThemeColors &c = ThemeManager::instance().colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i + 1 < m_buttons.size(); ++i) {
        const QRect a = m_buttons.at(i)->geometry(), b = m_buttons.at(i + 1)->geometry();
        const qreal y = a.top() + (a.height() - 3) / 2.0;
        p.setPen(QPen(m_buttons.at(i)->isDone() ? c.statusOk : c.borderSubtle, 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(a.right() + 5, y), QPointF(b.left() - 5, y));
    }
}

// ------------------------------------------------------------ Keys, by stage

QList<KeySection> organiseKeySections(bool advanced)
{
    const auto t = [](const char *s) { return OrganiseStepper::tr(s); };
    QList<KeyHint> naming{
        {t("N or Enter"), t("Name the photo. The photos after it go with it, up to the next name.")},
    };
    if (advanced)
        naming.append({QStringLiteral("I"), t("Identify it with iNaturalist.")});
    naming += QList<KeyHint>{
        {QStringLiteral("E"), t("Mark it the last photo of its taxon.")},
        {QStringLiteral("R"), t("Reject it (or keep it again), and on to the next.")},
        {t("Delete"), t("Reject the selected photos.")},
        {QStringLiteral("B"), t("Mark the selected photos best shots.")},
        {QStringLiteral("U"), t("Not sure of the run's name.")},
        {t("Shift+U"), t("Go to the next name not sure.")},
        {QStringLiteral("T"), t("Notes for the run: sex, life stage and more.")},
        {QStringLiteral("C"), t("Compare the selected photos, or a burst, side by side.")},
    };
    return {
        {t("Organise: Name & cull"), naming},
        {t("Organise: Locate"),
         {{QStringLiteral("G"), t("Set the selected photos' location on a map.")},
          {t("Shift+G"), t("Geotag them from the folder's GPX track.")}}},
        {t("Organise: looking"),
         {{t("V or Space"), t("Full size (a double-click or \u2922 too).")},
          {t("Wheel"), t("Scrolls the filmstrip.")},
          {t("Right-click"), t("Every action for the photo.")},
          {QStringLiteral("?"), t("This list.")}}},
    };
}

} // namespace pl
