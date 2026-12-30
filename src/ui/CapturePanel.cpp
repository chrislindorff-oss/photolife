#include "ui/CapturePanel.h"

#include "ui/DialogParts.h"

#include "model/CaptureListModel.h"
#include "ui/CaptureDelegate.h"
#include "ui/DialogParts.h"
#include "ui/KeysDialog.h"
#include "ui/ThemeManager.h"
#include "util/TaxonNames.h"

#include <QDateTime>
#include <QDir>
#include <QGridLayout>
#include <QLocale>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {

namespace {

using model::CaptureListModel;

// "2026-12-20T07:42:28" (or a date alone), as this system writes a date and time.
QString takenText(const QString &capturedOn)
{
    if (capturedOn.isEmpty())
        return {};
    const QLocale locale;
    if (const QDateTime dt = QDateTime::fromString(capturedOn.left(19), Qt::ISODate); dt.isValid())
        return locale.toString(dt, QLocale::ShortFormat);
    if (const QDate d = QDate::fromString(capturedOn.left(10), Qt::ISODate); d.isValid())
        return locale.toString(d, QLocale::ShortFormat);
    return capturedOn;
}

QDate takenDate(const QModelIndex &i)
{
    return QDate::fromString(i.data(CaptureListModel::CapturedOnRole).toString().left(10), Qt::ISODate);
}

} // namespace

CapturePanel::CapturePanel(QWidget *parent) : PhotoPanel(parent)
{
    const auto add = [this](Action action, const QString &text, const QString &tip) {
        auto *b = new QPushButton(text, this);
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);   // the keys stay with the grid
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, [this, action] { emit actionRequested(action); });
        m_buttons.insert(action, b);
        return b;
    };
    add(Action::FullSize, tr("Full Size"), tr("View it full size, and go through the photos there. (V or Space)"));
    add(Action::BestShot, tr("Best Shot"), tr("Star the selected photos as best shots of their species, or take "
                                              "the star off. (B)"));
    add(Action::Reject, tr("Reject"), tr("Hide the selected photos everywhere (nothing is deleted), or bring "
                                         "rejects back. (R)"));
    add(Action::SetLocation, tr("Set Location…"), tr("Put a pin on a map where the selected photos were taken, "
                                                     "or move it. (L)"));
    add(Action::MatchInat, tr("Match with iNat…"), tr("Find your iNaturalist observation of these photos, by its "
                                                      "photo, and take its species and/or coordinates. (M)"));
    add(Action::Upload, tr("Upload to iNat…"), tr("Send these photos to your iNaturalist account as new "
                                                  "observations, from the Upload Observations tab."));
    add(Action::Reveal, tr("Open in File Manager"), tr("Show the photo's file in the file manager. (O)"));
    add(Action::LookForIt, tr("Look for It…"),
        tr("Its file was moved, renamed or deleted outside PhotoLife. Search a folder for it, by its content, "
           "and point PhotoLife at it again; it keeps its species, best shot and iNaturalist links."));
    add(Action::RemoveMissing, tr("Remove from PhotoLife…"),
        tr("Take it out of PhotoLife's catalogue, with what PhotoLife knows about it. No file is touched."));
    markRisky(m_buttons.value(Action::RemoveMissing));

    auto *actions = new QWidget(this);
    auto *grid = new QGridLayout(actions);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(4);
    // The long ones get a row of their own (half the panel's width cuts "Match
    // with iNat…" short); Basic hides the iNaturalist rows.
    const QList<QList<Action>> rows{{Action::LookForIt},
                                    {Action::RemoveMissing},
                                    {Action::FullSize, Action::SetLocation},
                                    {Action::BestShot, Action::Reject},
                                    {Action::MatchInat},
                                    {Action::Upload},
                                    {Action::Reveal}};
    for (int r = 0; r < rows.size(); ++r) {
        for (int c = 0; c < rows.at(r).size(); ++c)
            grid->addWidget(m_buttons.value(rows.at(r).at(c)), r, c, 1, rows.at(r).size() == 1 ? 2 : 1);
    }
    for (int r = 0; r < 3; ++r) {
        auto *chips = new KeyChips(actions);
        chips->setToolTip(tr("Single keys work while the photos have the keyboard. ? lists them all."));
        grid->addWidget(chips, int(rows.size()) + r, 0, 1, 2);
        m_chips << chips;
    }
    addSection(actions);
    setWidthChars(34);
    // "Not identified" and "No location" are in the theme's muted colour.
    followTheme(this, [this] { refresh(); });
}

void CapturePanel::setSelection(const QModelIndexList &selected, const QModelIndex &current)
{
    m_selected.clear();
    QSet<int> rows;
    for (const QModelIndex &i : selected) {
        if (i.isValid() && !rows.contains(i.row())) {
            rows.insert(i.row());
            m_selected << QPersistentModelIndex(i.siblingAtColumn(0));
        }
    }
    std::sort(m_selected.begin(), m_selected.end(),
              [](const QPersistentModelIndex &a, const QPersistentModelIndex &b) { return a.row() < b.row(); });
    m_current = current;
    refresh();
}

void CapturePanel::setAdvanced(bool advanced)
{
    m_advanced = advanced;
    refresh();
}

void CapturePanel::refresh()
{
    // Rows gone since (a reload): drop them.
    m_selected.erase(std::remove_if(m_selected.begin(), m_selected.end(),
                                    [](const QPersistentModelIndex &i) { return !i.isValid(); }),
                     m_selected.end());
    if (m_selected.size() > 1)
        showMany();
    else if (m_selected.size() == 1)
        showOne(m_selected.constFirst());
    else if (m_current.isValid())
        showOne(m_current);
    else
        showEmpty(tr("Select a photo"));
    updateButtons();

    // Three to a row: more don't fit the panel's width.
    QList<KeyHint> keys{{QStringLiteral("V"), tr("full size")},
                        {QStringLiteral("B"), tr("best shot")},
                        {QStringLiteral("R"), tr("reject")},
                        {QStringLiteral("L"), tr("location")}};
    if (m_advanced)
        keys.append({QStringLiteral("M"), tr("match")});
    keys.append({{QStringLiteral("O"), tr("open")}, {QStringLiteral("P"), tr("panel")}});
    for (int r = 0; r < m_chips.size(); ++r) {
        const QList<KeyHint> row = keys.mid(r * 3, 3);
        m_chips.at(r)->setKeys(row);
        m_chips.at(r)->setVisible(!row.isEmpty());
    }
}

void CapturePanel::showOne(const QModelIndex &i)
{
    const QString species = i.data(CaptureListModel::MatchedNameRole).toString();
    const QString common = i.data(CaptureListModel::MatchedCommonNameRole).toString();
    QString sub;
    if (species.isEmpty())
        sub = muted(tr("Not identified"));
    else
        sub = names::html(species, common);   // both names, as View > Display… orders them

    QList<Badge> badges;
    if (i.data(CaptureListModel::IsBestShotRole).toBool())
        badges.append({Tone::Gold, tr("Best shot")});
    const QString status = i.data(CaptureListModel::MatchStatusRole).toString();
    if (status == QLatin1String("confirmed"))
        badges.append({Tone::Ok, tr("Confirmed")});
    else if (status == QLatin1String("auto"))
        badges.append({Tone::Accent, tr("Matched automatically")});
    else if (status == QLatin1String("pending"))
        badges.append({Tone::Warn, tr("Waiting in Review")});
    else
        badges.append({Tone::Muted, tr("Not matched")});
    if (i.data(CaptureListModel::PreviewIsRawRole).toBool())
        badges.append({Tone::Muted, tr("RAW")});
    if (CaptureDelegate::isOnlineOnly(i.data(CaptureListModel::PreviewPathRole).toString()))
        badges.append({Tone::Muted, tr("Online only")});
    const bool missing = CaptureDelegate::isMissing(i);
    if (missing)
        badges.prepend({Tone::Error, tr("File not found")});
    setHeader(i.data(CaptureListModel::DisplayNameRole).toString(), sub, badges);

    const QLocale locale;
    QString taken = takenText(i.data(CaptureListModel::CapturedOnRole).toString()).toHtmlEscaped();
    if (!taken.isEmpty() && i.data(CaptureListModel::DateSourceRole).toString() == QLatin1String("filename"))
        taken += QStringLiteral(" ") + muted(tr("(from the file name)"));
    QString where = i.data(CaptureListModel::LocalityRole).toString().toHtmlEscaped();
    if (i.data(CaptureListModel::HasGpsRole).toBool()) {
        const QString coords =
            QStringLiteral("%1, %2").arg(locale.toString(i.data(CaptureListModel::LatitudeRole).toDouble(), 'f', 5),
                                         locale.toString(i.data(CaptureListModel::LongitudeRole).toDouble(), 'f', 5));
        where += (where.isEmpty() ? QString() : QStringLiteral("<br>")) + muted(coords);
    }
    const QString folder = QDir::toNativeSeparators(i.data(CaptureListModel::FolderPathRole).toString());
    const QString shortFolder = fontMetrics().elidedText(folder, Qt::ElideLeft, std::max(80, width() - 32));
    QList<Row> rows{{tr("Taken"), taken.isEmpty() ? muted(tr("Not known")) : taken, {}},
                    {tr("Where"), where.isEmpty() ? muted(tr("No location")) : where, {}},
                    {tr("Folder"), shortFolder.toHtmlEscaped(), folder}};
    if (missing) {
        // Where it was: moved, renamed or deleted outside PhotoLife since.
        const QString path = QDir::toNativeSeparators(i.data(CaptureListModel::PreviewPathRole).toString());
        const QString shortPath = fontMetrics().elidedText(path, Qt::ElideLeft, std::max(80, width() - 32));
        rows.prepend({tr("File not found"),
                      shortPath.toHtmlEscaped() + QStringLiteral("<br>")
                          + muted(tr("Moved, renamed or deleted outside PhotoLife.")),
                      path});
    }
    setRows(rows);
}

void CapturePanel::showMany()
{
    const int n = int(m_selected.size());
    QDate first, last;
    int best = 0, located = 0, missing = 0;
    QStringList species;
    QStringList commons;   // each one's common name, in step
    QSet<QString> folders;
    for (const QPersistentModelIndex &i : std::as_const(m_selected)) {
        if (const QDate d = takenDate(i); d.isValid()) {
            first = first.isValid() ? std::min(first, d) : d;
            last = last.isValid() ? std::max(last, d) : d;
        }
        best += i.data(CaptureListModel::IsBestShotRole).toBool() ? 1 : 0;
        located += i.data(CaptureListModel::HasGpsRole).toBool() ? 1 : 0;
        missing += CaptureDelegate::isMissing(i) ? 1 : 0;
        const QString name = i.data(CaptureListModel::MatchedNameRole).toString();
        if (!name.isEmpty() && !species.contains(name)) {
            species << name;
            commons << i.data(CaptureListModel::MatchedCommonNameRole).toString();
        }
        folders.insert(i.data(CaptureListModel::FolderPathRole).toString());
    }

    const QLocale locale;
    QString range;
    if (first.isValid())
        range = first == last ? locale.toString(first, QLocale::ShortFormat)
                              : QStringLiteral("%1 \u2013 %2").arg(locale.toString(first, QLocale::ShortFormat),
                                                                   locale.toString(last, QLocale::ShortFormat));
    QList<Badge> badges;
    if (missing > 0)
        badges.append({Tone::Error, tr("%n file(s) not found", nullptr, missing)});
    if (best > 0)
        badges.append({Tone::Gold, tr("%n best shot(s)", nullptr, best)});
    if (located < n)
        badges.append({Tone::Muted, tr("%n without a location", nullptr, n - located)});
    setHeader(tr("%n photos selected", nullptr, n), range.toHtmlEscaped(), badges);

    QString names;
    if (species.isEmpty())
        names = muted(tr("None identified"));
    else {
        QStringList shown;
        for (int k = 0; k < std::min<int>(3, int(species.size())); ++k)
            shown << names::html(species.at(k), commons.at(k));
        names = shown.join(QStringLiteral("<br>"));
        if (species.size() > 3)
            names += QStringLiteral("<br>") + muted(tr("+%n more", nullptr, int(species.size()) - 3));
    }
    QString folderText;
    QString folderTip;
    if (folders.size() == 1) {
        folderTip = QDir::toNativeSeparators(*folders.cbegin());
        folderText = fontMetrics().elidedText(folderTip, Qt::ElideLeft, std::max(80, width() - 32)).toHtmlEscaped();
    } else {
        folderText = tr("%n folders", nullptr, int(folders.size()));
    }
    setRows({{tr("Species"), names, {}},
             {tr("Where"),
              located == n   ? tr("All have a location")
              : located == 0 ? muted(tr("None has a location"))
                             : tr("%1 of %2 have a location").arg(located).arg(n),
              {}},
             {tr("Folders"), folderText, folderTip}});
}

void CapturePanel::updateButtons()
{
    QList<QPersistentModelIndex> on = m_selected;
    if (on.isEmpty() && m_current.isValid())
        on << m_current;
    int best = 0, matched = 0, dated = 0, missing = 0;
    for (const QPersistentModelIndex &i : std::as_const(on)) {
        missing += CaptureDelegate::isMissing(i) ? 1 : 0;
        best += i.data(CaptureListModel::IsBestShotRole).toBool() ? 1 : 0;
        matched += i.data(CaptureListModel::MatchedNameRole).toString().isEmpty() ? 0 : 1;
        dated += i.data(CaptureListModel::CapturedOnRole).toString().isEmpty() ? 0 : 1;
    }
    const bool any = !on.isEmpty();
    // As the right-click menu: add while some identified ones aren't starred.
    m_bestAdds = matched > best;
    QPushButton *bestButton = m_buttons.value(Action::BestShot);
    bestButton->setText(matched == 0 && best == 0 ? tr("Best Shot")   // nothing identified to star
                        : m_bestAdds              ? tr("Add Best Shot")
                                                  : tr("Remove Best Shot"));
    bestButton->setEnabled(m_bestAdds || best > 0);
    int rejected = 0;
    for (const QPersistentModelIndex &i : std::as_const(on))
        rejected += i.data(CaptureListModel::RejectedRole).toBool() ? 1 : 0;
    m_rejectAdds = on.isEmpty() || rejected < on.size();
    m_buttons.value(Action::Reject)->setText(m_rejectAdds ? tr("Reject") : tr("Keep"));
    m_buttons.value(Action::Reject)->setEnabled(any);
    m_buttons.value(Action::FullSize)->setEnabled(any);
    m_buttons.value(Action::SetLocation)->setEnabled(any);
    m_buttons.value(Action::MatchInat)->setEnabled(dated > 0);
    m_buttons.value(Action::Upload)->setEnabled(any);
    m_buttons.value(Action::Reveal)->setEnabled(any);
    m_buttons.value(Action::MatchInat)->setVisible(m_advanced);
    m_buttons.value(Action::Upload)->setVisible(m_advanced);
    // A photo whose file is gone: find it, or let it go.
    m_buttons.value(Action::LookForIt)->setText(missing > 1 ? tr("Look for Them…") : tr("Look for It…"));
    m_buttons.value(Action::LookForIt)->setVisible(missing > 0);
    m_buttons.value(Action::RemoveMissing)->setText(
        missing > 1 ? tr("Remove %n from PhotoLife…", nullptr, missing) : tr("Remove from PhotoLife…"));
    m_buttons.value(Action::RemoveMissing)->setVisible(missing > 0);
}

} // namespace pl
