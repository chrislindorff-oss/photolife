#include "ui/OrganiseInspector.h"

#include "ui/ThemeManager.h"

#include <QGridLayout>
#include <QLocale>
#include <QPushButton>

namespace pl {

OrganiseInspector::OrganiseInspector(QWidget *parent) : PhotoPanel(parent)
{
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

    auto *actions = new QWidget(this);
    auto *grid = new QGridLayout(actions);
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
    addSection(actions);
    setWidthChars(32);
    // "None" and "Not named yet" are in the theme's muted colour.
    followTheme(this, [this] { refresh(); });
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
    m_buttons.value(Action::Identify)->setVisible(m_advanced);
    for (QPushButton *b : std::as_const(m_buttons))
        b->setEnabled(p.valid);
    if (!p.valid) {
        showEmpty(tr("Select a photo"));
        return;
    }

    const QLocale locale;
    QString sub = p.kinds;
    if (p.taken.isValid())
        sub += QStringLiteral(" · ") + locale.toString(p.taken, QLocale::ShortFormat).toHtmlEscaped();
    if (!p.takenFromExif)
        sub += QStringLiteral(" ") + tr("(file date)");
    if (p.selected > 1)
        sub += QStringLiteral("<br>") + tr("%n photo(s) selected", nullptr, p.selected);

    QList<Badge> badges;
    if (p.rejected)
        badges.append({Tone::Error, tr("Reject")});
    if (p.best)
        badges.append({Tone::Gold, tr("Best shot")});
    if (p.inBurst)
        badges.append({Tone::Accent, p.sharpest ? tr("Burst, the sharpest") : tr("Burst")});
    if (p.namingEnd)
        badges.append({Tone::Muted, tr("Last of its taxon")});
    setHeader(p.fileName, sub, badges);

    QString where;
    if (!p.place.isEmpty())
        where = p.place.toHtmlEscaped();
    if (p.latitude && p.longitude) {
        const QString coords = QStringLiteral("%1, %2").arg(locale.toString(*p.latitude, 'f', 5),
                                                            locale.toString(*p.longitude, 'f', 5));
        where += (where.isEmpty() ? QString() : QStringLiteral("<br>")) + muted(coords);
    }
    setRows({{tr("Name"),
              p.runName.isEmpty() ? muted(tr("Not named yet"))
                                  : QStringLiteral("<b>%1</b>").arg(p.runName.toHtmlEscaped())
                                        + (p.unsure ? QStringLiteral(" ") + muted(tr("(not sure)")) : QString())},
             {tr("Notes"), p.notes.isEmpty() ? muted(tr("None")) : p.notes.toHtmlEscaped()},
             {tr("Where"), where.isEmpty() ? muted(tr("No location")) : where}});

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
