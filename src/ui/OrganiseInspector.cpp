#include "ui/OrganiseInspector.h"

#include "ui/ThemeManager.h"

#include <QGridLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

namespace {

QLabel *heading(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setProperty("inspectorHeading", true);   // views.qss: small and muted
    return label;
}

QLabel *value(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::RichText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setFocusPolicy(Qt::NoFocus);
    return label;
}

} // namespace

OrganiseInspector::OrganiseInspector(QWidget *parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("organiseInspector"));
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);

    m_empty = new QLabel(tr("Select a photo"), this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setProperty("keyHint", true);   // muted

    m_details = new QWidget(this);
    m_title = new QLabel(m_details);
    {
        QFont f = m_title->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() * 1.15);
        m_title->setFont(f);
    }
    m_title->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_subtitle = value(m_details);
    m_subtitle->setProperty("keyHint", true);
    m_badges = value(m_details);
    m_name = value(m_details);
    m_notes = value(m_details);
    m_where = value(m_details);

    const auto add = [this](Action action, const QString &text, const QString &tip) {
        auto *b = new QPushButton(text, this);
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);   // the keys stay with the photos
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, [this, action] { emit actionRequested(action); });
        m_buttons.insert(action, b);
        return b;
    };
    add(Action::Name, tr("Name…"), tr("Name this photo; the photos after it go with it, up to the next name. (N)"));
    add(Action::Identify, tr("Identify…"), tr("Name it from iNaturalist's computer vision suggestions. (I)"));
    add(Action::Reject, tr("Reject"), tr("Mark it a reject, and on to the next. Rejects go into \u201cRejects\u201d. (R)"));
    add(Action::Best, tr("Best"), tr("A best shot: rated 5 stars when organised, so the library takes it as one. (B)"));
    add(Action::EndOfRun, tr("End of Run"), tr("The last photo of its taxon: the photos after it are unnamed until the "
                                               "next name. (E)"));
    add(Action::NotSure, tr("Not Sure"), tr("Not sure of the run's name: to come back to, and it can go into a "
                                            "\u201ccf.\u201d folder. (U)"));
    add(Action::SetLocation, tr("Set Location…"), tr("Put a pin on a map where the selected photos were taken. (G)"));
    add(Action::Notes, tr("Notes…"), tr("Sex, life stage and more, for every photo of the run. (T)"));
    add(Action::FullSize, tr("Full Size"), tr("View it full size. (V)"));

    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(4);
    const QList<QList<Action>> rows{{Action::Name, Action::Identify},
                                    {Action::Reject, Action::Best},
                                    {Action::EndOfRun, Action::NotSure},
                                    {Action::SetLocation, Action::Notes},
                                    {Action::FullSize}};
    for (int r = 0; r < rows.size(); ++r) {
        for (int c = 0; c < rows.at(r).size(); ++c)
            grid->addWidget(m_buttons.value(rows.at(r).at(c)), r, c);
    }

    auto *details = new QVBoxLayout(m_details);
    details->setContentsMargins(0, 0, 0, 0);
    details->setSpacing(4);
    details->addWidget(m_title);
    details->addWidget(m_subtitle);
    details->addWidget(m_badges);
    for (const auto &[title, label] : {std::pair{tr("Name"), m_name}, {tr("Notes"), m_notes}, {tr("Where"), m_where}}) {
        details->addSpacing(6);
        details->addWidget(heading(title, m_details));
        details->addWidget(label);
    }

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_empty, 1);
    layout->addWidget(m_details);
    layout->addSpacing(8);
    layout->addLayout(grid);
    layout->addStretch(1);

    // About 30 characters wide: it grows with the text size.
    followTheme(this, [this] {
        setFixedWidth(std::max(220, fontMetrics().averageCharWidth() * 32));
        refresh();
    });
}

void OrganiseInspector::setPhoto(const InspectorPhoto &photo)
{
    m_photo = photo;
    refresh();
}

void OrganiseInspector::setAdvanced(bool advanced)
{
    m_advanced = advanced;
    refresh();
}

void OrganiseInspector::refresh()
{
    const InspectorPhoto &p = m_photo;
    m_empty->setVisible(!p.valid);
    m_details->setVisible(p.valid);
    m_buttons.value(Action::Identify)->setVisible(m_advanced);
    for (QPushButton *b : std::as_const(m_buttons))
        b->setEnabled(p.valid);
    if (!p.valid)
        return;

    const ThemeColors &c = ThemeManager::instance().colors();
    const QLocale locale;
    m_title->setText(m_title->fontMetrics().elidedText(p.fileName, Qt::ElideMiddle, width() - 24));
    m_title->setToolTip(p.fileName);
    QString sub = p.kinds;
    if (p.taken.isValid())
        sub += QStringLiteral(" · ") + locale.toString(p.taken, QLocale::ShortFormat).toHtmlEscaped();
    if (!p.takenFromExif)
        sub += QStringLiteral(" ") + tr("(file date)");
    if (p.selected > 1)
        sub += QStringLiteral("<br>") + tr("%n photo(s) selected", nullptr, p.selected);
    m_subtitle->setText(sub);

    QStringList badges;
    const auto badge = [](const QColor &colour, const QString &text) {
        return QStringLiteral("<span style='color:%1'>\u25CF</span>&nbsp;%2").arg(colour.name(), text.toHtmlEscaped());
    };
    if (p.rejected)
        badges << badge(c.statusErr, tr("Reject"));
    if (p.best)
        badges << badge(c.bestShotGold, tr("Best shot"));
    if (p.inBurst)
        badges << badge(c.accent, p.sharpest ? tr("Burst, the sharpest") : tr("Burst"));
    if (p.namingEnd)
        badges << badge(c.textMuted, tr("Last of its taxon"));
    m_badges->setText(badges.join(QStringLiteral("&nbsp;&nbsp; ")));
    m_badges->setVisible(!badges.isEmpty());

    const QString muted = QStringLiteral("<span style='color:%1'>%2</span>").arg(c.textMuted.name());
    m_name->setText(p.runName.isEmpty()
                        ? muted.arg(tr("Not named yet"))
                        : QStringLiteral("<b>%1</b>").arg(p.runName.toHtmlEscaped())
                              + (p.unsure ? QStringLiteral(" ") + muted.arg(tr("(not sure)")) : QString()));
    m_notes->setText(p.notes.isEmpty() ? muted.arg(tr("None")) : p.notes.toHtmlEscaped());
    QString where;
    if (!p.place.isEmpty())
        where = p.place.toHtmlEscaped();
    if (p.latitude && p.longitude) {
        const QString coords = QStringLiteral("%1, %2").arg(locale.toString(*p.latitude, 'f', 5),
                                                            locale.toString(*p.longitude, 'f', 5));
        where += (where.isEmpty() ? QString() : QStringLiteral("<br>")) + muted.arg(coords);
    }
    m_where->setText(where.isEmpty() ? muted.arg(tr("No location")) : where);

    // The buttons say what they'd do now.
    const bool named = !p.runName.isEmpty();
    m_buttons.value(Action::Name)->setText(p.namedHere ? tr("Rename…") : tr("Name…"));
    m_buttons.value(Action::Reject)->setText(p.rejected ? tr("Keep") : tr("Reject"));
    m_buttons.value(Action::Best)->setText(p.best ? tr("Not Best") : tr("Best"));
    m_buttons.value(Action::EndOfRun)->setText(p.namingEnd ? tr("Not the End") : tr("End of Run"));
    m_buttons.value(Action::EndOfRun)->setEnabled(named || p.namingEnd);
    m_buttons.value(Action::NotSure)->setText(p.unsure ? tr("Sure Now") : tr("Not Sure"));
    m_buttons.value(Action::NotSure)->setEnabled(named);
    m_buttons.value(Action::Notes)->setEnabled(named);
}

} // namespace pl
