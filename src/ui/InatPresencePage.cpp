#include "ui/InatPresencePage.h"

#include "ui/ConfirmDialog.h"

#include "app/Application.h"
#include "db/Database.h"
#include "inat/InatPresence.h"
#include "inat/PresenceCheck.h"
#include "net/INatClient.h"
#include "net/PhotoCache.h"
#include "settings/Settings.h"
#include "thumb/ThumbnailCache.h"
#include "ui/EmptyCard.h"
#include "ui/InatObservationPanel.h"
#include "ui/InatToolsView.h"
#include "ui/RunStrip.h"
#include "ui/TabHeader.h"
#include "ui/InatTokenGetter.h"

#include <QButtonGroup>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {
namespace {

enum Column { PhotoColumn, TakenColumn, WhyColumn, ColumnCount };
enum Role { CaptureRole = Qt::UserRole, ObservationRole, HashRole, PathRole, PreviewUrlRole };
constexpr int kIconPx = 72;

QString confidenceTitle(inat::PresenceConfidence c)
{
    switch (c) {
    case inat::PresenceConfidence::High:
        return InatPresencePage::tr("High — marked on iNaturalist");
    case inat::PresenceConfidence::Medium:
        return InatPresencePage::tr("Medium — probably on iNaturalist");
    case inat::PresenceConfidence::Low:
        return InatPresencePage::tr("Low — possibly on iNaturalist");
    case inat::PresenceConfidence::None:
        break;
    }
    return InatPresencePage::tr("Marked by hand");
}

} // namespace

InatPresencePage::InatPresencePage(Application &app, InatAccountBar &account, QWidget *parent)
    : InatTabPage(tr("Filter by species or photo…"), parent), m_app(app), m_account(account)
{
    // ---- The query strip: what it does, Check Now, Read all again.
    auto *intro = new QLabel(
        tr("Finds your photos that are already on iNaturalist — posted from the iNaturalist app or website, or before "
           "PhotoLife — so they leave the To upload list. It compares your named photos with your observations' "
           "species, date, time and place (not their photos): close matches (same species, within an hour and "
           "200 m) are marked on iNaturalist; the others wait here for a yes or no. Nothing is changed on "
           "iNaturalist."),
        this);
    intro->setWordWrap(true);
    intro->setMinimumWidth(1);

    m_check = new inat::PresenceCheck(m_app.inat(), m_app.database().connectionName(), this);
    connect(m_check, &inat::PresenceCheck::progress, this,
            [this](const QString &stage, int done, int) {
                runStrip()->progress(done, 0, done > 0 ? tr("%1 %2 read.").arg(stage).arg(done) : stage);
            });
    connect(m_check, &inat::PresenceCheck::finished, this, [this](const inat::PresenceCheck::Result &r) {
        m_checkButton->setEnabled(true);
        if (r.cancelled) {
            runStrip()->finish(tr("Stopped. The observations read so far are kept; Check Now carries on."));
        } else if (!r.ok) {
            runStrip()->finish(r.status == 401 ? tr("iNaturalist didn't accept your token (it lasts a day). Get a "
                                                    "fresh one with Get Token…, or clear it to check without one.")
                                               : tr("Couldn't check: %1").arg(r.error));
        } else {
            runStrip()->finish(tr("%1 observations of yours known (%2 new). Of %3 photos checked: %4 marked on "
                                  "iNaturalist, %5 to check (%6 medium, %7 low).")
                                   .arg(r.observationsKnown)
                                   .arg(r.observationsRead)
                                   .arg(r.photosChecked)
                                   .arg(r.marked)
                                   .arg(r.medium + r.low)
                                   .arg(r.medium)
                                   .arg(r.low));
            if (r.marked > 0)
                emit changed();
        }
        reload();
    });
    connect(runStrip(), &RunStrip::stopRequested, this, [this] { m_check->cancel(); });

    m_checkButton = new QPushButton(tr("Check Now"), this);
    m_checkButton->setDefault(true);
    connect(m_checkButton, &QPushButton::clicked, this, &InatPresencePage::check);
    auto *reread = new QToolButton(this);
    reread->setText(tr("Read all again"));
    reread->setCheckable(true);
    reread->setProperty("toggle", true);
    reread->setToolTip(tr("Normally only observations added since the last check are read. Turn this on after "
                          "changing or deleting observations on iNaturalist."));
    m_rereadAll = reread;
    QHBoxLayout *top = addQueryRow();
    top->addWidget(intro, 1);
    top->addWidget(m_rereadAll);
    top->addWidget(m_checkButton);

    // ---- The header: which decisions, as two chips (one on at a time).
    m_toCheck = header()->addToggle(tr("To check"), tr("Matches you haven't decided on yet, most likely first."), true);
    m_autoMarked = header()->addToggle(
        tr("Marked automatically"),
        tr("Photos the check marked on iNaturalist itself (High). Say No to any that aren't."), false);
    auto *chips = new QButtonGroup(this);
    chips->addButton(m_toCheck);
    chips->addButton(m_autoMarked);
    connect(chips, &QButtonGroup::buttonClicked, this, &InatPresencePage::fill);
    connect(header()->filter(), &QLineEdit::textChanged, this, &InatPresencePage::applyFilter);

    // ---- The list.
    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(ColumnCount);
    m_tree->setHeaderLabels({tr("Your photo / the observation"), tr("Taken / seen"), tr("Why")});
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setIconSize(QSize(kIconPx, kIconPx));
    m_tree->setUniformRowHeights(false);
    m_tree->header()->setSectionResizeMode(PhotoColumn, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(WhyColumn, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(TakenColumn, QHeaderView::ResizeToContents);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &InatPresencePage::updateButtons);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this] { openSelected(); });
    setList(m_tree, m_tree);

    // ---- The panel.
    m_yes = new QPushButton(tr("Yes, It's on iNaturalist"), this);
    m_yes->setToolTip(tr("Mark the selected photos (or every photo under a selected heading) as on iNaturalist, "
                         "linked to the observation: they leave To upload. (Y)"));
    connect(m_yes, &QPushButton::clicked, this, &InatPresencePage::yes);
    m_no = new QPushButton(tr("No, Not on iNaturalist"), this);
    m_no->setToolTip(tr("Not that observation: remembered, so later checks don't suggest it again. The photos stay "
                        "in To upload. (N)"));
    connect(m_no, &QPushButton::clicked, this, &InatPresencePage::no);
    m_open = new QPushButton(tr("Open on iNaturalist"), this);
    m_open->setToolTip(tr("The observation's page, in your browser. (O)"));
    connect(m_open, &QPushButton::clicked, this, &InatPresencePage::openSelected);
    m_undo = new QPushButton(tr("Undo Last Check"), this);
    m_undo->setToolTip(tr("Forget everything the last check decided (photos you've said yes or no to since keep "
                          "your decision). (U)"));
    connect(m_undo, &QPushButton::clicked, this, &InatPresencePage::undoLastCheck);
    m_panel = new InatObservationPanel(&m_app.photoCache(), &m_app.thumbnails(), this);
    m_panel->addActions({{m_yes}, {m_no}, {m_open}, {m_undo}},
                        {{{QStringLiteral("Y"), tr("yes")}, {QStringLiteral("N"), tr("no")}},
                         {{QStringLiteral("O"), tr("iNaturalist")}, {QStringLiteral("U"), tr("undo check")}},
                         {{QStringLiteral("/"), tr("filter")}, {QStringLiteral("P"), tr("panel")}}},
                        tr("Single keys work while the list has the keyboard. ? lists them all."));
    setPanel(m_panel);
    const auto click = [](QPushButton *b) {
        return [b] {
            if (b->isEnabled() && b->isVisibleTo(b->parentWidget()))
                b->click();
        };
    };
    setKeys({
        {Qt::Key_Y, QStringLiteral("Y"), tr("Yes: the selected photos are on iNaturalist."), click(m_yes)},
        {Qt::Key_N, QStringLiteral("N"), tr("No: not that observation."), click(m_no)},
        {Qt::Key_O, QStringLiteral("O"), tr("Open the observation on iNaturalist."), click(m_open)},
        {Qt::Key_U, QStringLiteral("U"), tr("Undo the last check."), click(m_undo)},
    });

    // ---- The card.
    m_cardAccount = card()->addButton(tr("Set Up Account…"));
    connect(m_cardAccount, &QPushButton::clicked, this, [this] { m_account.focusUsername(); });
    m_cardCheck = card()->addButton(tr("Check Now"));
    connect(m_cardCheck, &QPushButton::clicked, this, &InatPresencePage::check);
    m_cardClear = card()->addButton(tr("Clear Filter"));
    connect(m_cardClear, &QPushButton::clicked, this, [this] { header()->filter()->clear(); });
    connect(&m_account, &InatAccountBar::fieldsChanged, this, &InatPresencePage::updateCard);

    // Thumbnails and observation previews as they arrive.
    connect(&m_app.thumbnails(), &thumb::ThumbnailCache::ready, this, [this](const QString &key, int px) {
        if (px != thumb::ThumbnailCache::kGridPx)
            return;
        for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
            if ((*it)->data(PhotoColumn, HashRole).toString() == key)
                (*it)->setIcon(PhotoColumn, QIcon(m_app.thumbnails().thumbnail(
                                                key, (*it)->data(PhotoColumn, PathRole).toString(), px)));
    });
    connect(&m_app.photoCache(), &net::PhotoCache::ready, this, [this](const QString &url) {
        for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
            if ((*it)->data(PhotoColumn, PreviewUrlRole).toString() == url) {
                const QPixmap pm = m_app.photoCache().photo(url);
                if (!pm.isNull())
                    (*it)->setIcon(PhotoColumn, QIcon(pm));
            }
    });
    reload();
}

bool InatPresencePage::canEdit()
{
    return !m_canEdit || m_canEdit();
}

void InatPresencePage::check()
{
    if (!canEdit())
        return;
    m_account.commit();
    const QString login = m_app.settings().inatUsername().trimmed();
    if (login.isEmpty()) {
        m_account.focusUsername();
        return;
    }
    if (m_check->isRunning())
        return;
    // With the token, observations whose location you've hidden come with
    // their true place; without it, only their rough one.
    const QString token = m_app.settings().inatApiToken();
    m_app.inat().setAccessToken(InatTokenGetter::isUsable(token) ? token : QString());
    m_checkButton->setEnabled(false);
    runStrip()->start(tr("Reading your observations from iNaturalist…"));
    m_check->start(login, m_rereadAll->isChecked());
    m_rereadAll->setChecked(false);
    updateCard();   // reading them now
}

void InatPresencePage::reload()
{
    const QString conn = m_app.database().connectionName();
    const int toCheck = int(inat::PresenceStore::items(conn, QStringLiteral("maybe")).size());
    const int autoMarked = int(inat::PresenceStore::items(conn, QStringLiteral("auto")).size());
    m_toCheck->setText(tr("To check (%1)").arg(toCheck));
    m_autoMarked->setText(tr("Marked automatically (%1)").arg(autoMarked));
    m_toCheckCount = toCheck;
    emit toCheckChanged(toCheck);
    fill();
}

void InatPresencePage::fill()
{
    m_tree->clear();
    const bool automatic = m_autoMarked->isChecked();
    const QList<inat::PresenceStore::Item> items =
        inat::PresenceStore::items(m_app.database().connectionName(),
                                   automatic ? QStringLiteral("auto") : QStringLiteral("maybe"));
    // By confidence, then by observation, then the photos.
    QTreeWidgetItem *group = nullptr;
    QTreeWidgetItem *observation = nullptr;
    inat::PresenceConfidence groupKey = inat::PresenceConfidence::None;
    qint64 observationKey = -1;
    int groupCount = 0;
    const auto closeGroup = [&] {
        if (group)
            group->setText(PhotoColumn, QStringLiteral("%1  (%2)").arg(confidenceTitle(groupKey)).arg(groupCount));
    };
    for (const inat::PresenceStore::Item &it : items) {
        if (!group || it.confidence != groupKey) {
            closeGroup();
            group = new QTreeWidgetItem(m_tree);
            QFont bold = group->font(PhotoColumn);
            bold.setBold(true);
            group->setFont(PhotoColumn, bold);
            group->setFirstColumnSpanned(true);
            groupKey = it.confidence;
            groupCount = 0;
            observationKey = -1;
        }
        if (it.observationId != observationKey) {
            observation = new QTreeWidgetItem(group);
            observation->setText(PhotoColumn, it.observationTaxon.isEmpty()
                                                  ? tr("Observation %1").arg(it.observationId)
                                                  : tr("%1 — observation %2").arg(it.observationTaxon).arg(it.observationId));
            observation->setText(TakenColumn, QString(it.observationOn).replace(QLatin1Char('T'), QLatin1Char(' ')));
            observation->setText(WhyColumn, it.observationPlace);
            observation->setData(PhotoColumn, ObservationRole, it.observationId);
            observation->setData(PhotoColumn, PreviewUrlRole, it.observationPreviewUrl);
            observation->setToolTip(PhotoColumn, tr("On iNaturalist. Double-click to open it."));
            if (!it.observationPreviewUrl.isEmpty()) {
                const QPixmap pm = m_app.photoCache().photo(it.observationPreviewUrl);
                if (!pm.isNull())
                    observation->setIcon(PhotoColumn, QIcon(pm));
            }
            observationKey = it.observationId;
        }
        auto *photo = new QTreeWidgetItem(observation);
        photo->setText(PhotoColumn, it.photoName);
        photo->setText(TakenColumn, it.photoTaken.isEmpty() ? tr("no date")
                                                            : QString(it.photoTaken).replace(QLatin1Char('T'), QLatin1Char(' ')));
        photo->setText(WhyColumn, it.reasons);
        photo->setToolTip(WhyColumn, it.reasons);
        photo->setData(PhotoColumn, CaptureRole, it.captureId);
        photo->setData(PhotoColumn, ObservationRole, it.observationId);
        photo->setData(PhotoColumn, HashRole, it.photoHash);
        photo->setData(PhotoColumn, PathRole, it.photoPath);
        if (!it.photoPath.isEmpty()) {
            const QPixmap pm = m_app.thumbnails().thumbnail(it.photoHash, it.photoPath, thumb::ThumbnailCache::kGridPx);
            if (!pm.isNull())
                photo->setIcon(PhotoColumn, QIcon(pm));
        }
        ++groupCount;
    }
    closeGroup();
    m_tree->expandAll();
    m_itemCount = int(items.size());
    m_undo->setEnabled(!inat::PresenceStore::lastRun(m_app.database().connectionName()).isEmpty());
    applyFilter();
}

void InatPresencePage::applyFilter()
{
    // An observation shows when its species or any of its photos' names
    // match; a heading when any of its observations does.
    const QString text = header()->filter()->text().trimmed();
    int shownPhotos = 0;
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = m_tree->topLevelItem(g);
        bool anyObservation = false;
        for (int o = 0; o < group->childCount(); ++o) {
            QTreeWidgetItem *obs = group->child(o);
            const bool obsMatch = text.isEmpty() || obs->text(PhotoColumn).contains(text, Qt::CaseInsensitive);
            bool anyPhoto = false;
            for (int p = 0; p < obs->childCount(); ++p) {
                QTreeWidgetItem *photo = obs->child(p);
                const bool match = obsMatch || photo->text(PhotoColumn).contains(text, Qt::CaseInsensitive);
                photo->setHidden(!match);
                anyPhoto = anyPhoto || match;
                shownPhotos += match ? 1 : 0;
            }
            obs->setHidden(!anyPhoto);
            anyObservation = anyObservation || anyPhoto;
        }
        group->setHidden(!anyObservation);
    }
    const bool automatic = m_autoMarked->isChecked();
    if (m_itemCount == 0)
        header()->setCount(QString());
    else
        header()->setCount(automatic ? tr("%n photo(s) marked automatically", nullptr, m_itemCount)
                                     : tr("%n photo(s) to check", nullptr, m_itemCount),
                           shownPhotos < m_itemCount
                               ? QStringLiteral("\u00B7 ") + tr("%n hidden", nullptr, m_itemCount - shownPhotos)
                               : QString());
    updateCard();
    updateButtons();
}

void InatPresencePage::updateCard()
{
    m_cardCheck->setEnabled(!m_check->isRunning());
    bool anyShown = false;
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g)
        anyShown = anyShown || !m_tree->topLevelItem(g)->isHidden();
    const bool automatic = m_autoMarked->isChecked();
    if (anyShown)
        showList();
    else if (m_itemCount > 0)
        showCard(tr("Nothing shown"), tr("No species or photo name matches the filter."), {m_cardClear});
    else if (m_app.settings().inatUsername().trimmed().isEmpty() && m_account.username().isEmpty())
        showCard(tr("Who are you on iNaturalist?"),
                 tr("Enter your iNaturalist username, and Check Now finds your photos that are on iNaturalist "
                    "already, so they leave the To upload list."),
                 {m_cardAccount});
    else if (m_check->isRunning())
        showCard(tr("Reading your observations…"), tr("Matches to check show here when it's done."));
    else if (automatic)
        showCard(tr("None marked yet"), tr("Check Now marks the close matches it finds."), {m_cardCheck});
    else
        showCard(tr("Nothing to check"),
                 tr("Every match has a yes or a no. Check Now looks for your photos on iNaturalist again — it reads "
                    "only the observations added since last time."),
                 {m_cardCheck});
}

QList<QTreeWidgetItem *> InatPresencePage::selectedPhotoRows() const
{
    // A heading stands for every photo under it.
    QList<QTreeWidgetItem *> rows;
    QSet<QTreeWidgetItem *> seen;
    std::function<void(QTreeWidgetItem *)> add = [&](QTreeWidgetItem *item) {
        if (item->data(PhotoColumn, CaptureRole).toInt() > 0) {
            if (!seen.contains(item)) {
                seen.insert(item);
                rows << item;
            }
            return;
        }
        for (int i = 0; i < item->childCount(); ++i)
            add(item->child(i));
    };
    for (QTreeWidgetItem *item : m_tree->selectedItems())
        add(item);
    return rows;
}

QList<int> InatPresencePage::selectedCaptures() const
{
    QList<int> ids;
    for (QTreeWidgetItem *row : selectedPhotoRows())
        ids << row->data(PhotoColumn, CaptureRole).toInt();
    return ids;
}

void InatPresencePage::updateButtons()
{
    const bool automatic = m_autoMarked->isChecked();
    const bool any = !selectedPhotoRows().isEmpty();
    m_yes->setVisible(!automatic);
    m_yes->setEnabled(any);
    m_no->setEnabled(any);
    bool observation = false;
    for (QTreeWidgetItem *item : m_tree->selectedItems())
        observation = observation || item->data(PhotoColumn, ObservationRole).toLongLong() > 0;
    m_open->setEnabled(observation);
    updatePanel();
}

void InatPresencePage::updatePanel()
{
    const QList<QTreeWidgetItem *> selected = m_tree->selectedItems();
    if (selected.isEmpty()) {
        m_panel->clear(tr("Select a photo"));
        return;
    }
    const QList<QTreeWidgetItem *> photos = selectedPhotoRows();
    QTreeWidgetItem *item = selected.size() == 1 ? selected.first() : nullptr;
    // A photo, or an observation: one observation's details.
    QTreeWidgetItem *obs = item && item->data(PhotoColumn, CaptureRole).toInt() > 0 ? item->parent()
                           : item && item->data(PhotoColumn, ObservationRole).toLongLong() > 0 ? item
                                                                                               : nullptr;
    if (!obs) {
        m_panel->setPhotos({});
        m_panel->setHeader(tr("%n photo(s) selected", nullptr, int(photos.size())), {});
        m_panel->setRows({});
        return;
    }
    const QString title = obs->text(PhotoColumn);
    const QString confidence = obs->parent() ? obs->parent()->text(PhotoColumn).section(QStringLiteral("  ("), 0, 0)
                                             : QString();
    const QString tier = confidence.section(QStringLiteral(" — "), 0, 0);
    const PhotoPanel::Tone tone = tier == tr("High")     ? PhotoPanel::Tone::Ok
                                  : tier == tr("Medium") ? PhotoPanel::Tone::Accent
                                  : tier == tr("Low")    ? PhotoPanel::Tone::Warn
                                                         : PhotoPanel::Tone::Muted;
    m_panel->setHeader(title.section(QStringLiteral(" — "), 0, 0),
                       PhotoPanel::muted(tr("Observation %1").arg(obs->data(PhotoColumn, ObservationRole).toLongLong())),
                       confidence.isEmpty() ? QList<PhotoPanel::Badge>{}
                                            : QList<PhotoPanel::Badge>{{tone, tr("%1 match").arg(tier)}});
    QList<PhotoPanel::Row> rows;
    rows.append({tr("Seen"), obs->text(TakenColumn).toHtmlEscaped(), {}});
    if (!obs->text(WhyColumn).isEmpty())
        rows.append({tr("Where"), obs->text(WhyColumn).toHtmlEscaped(), {}});
    QList<InatObservationPanel::Photo> pics;
    if (item != obs) {   // a photo: yours beside theirs
        rows.append({tr("Your photo"), item->text(PhotoColumn).toHtmlEscaped(), {}});
        rows.append({tr("Taken"), item->text(TakenColumn).toHtmlEscaped(), {}});
        rows.append({tr("Why"), item->text(WhyColumn).toHtmlEscaped(), {}});
        pics.append({{}, item->data(PhotoColumn, HashRole).toString(), item->data(PhotoColumn, PathRole).toString()});
    }
    else
        rows.append({tr("Your photos"), QString::number(obs->childCount()), {}});
    if (const QString url = obs->data(PhotoColumn, PreviewUrlRole).toString(); !url.isEmpty())
        pics.append({url, {}, {}});
    m_panel->setRows(rows);
    m_panel->setPhotos(pics);
}

void InatPresencePage::yes()
{
    if (!canEdit())
        return;
    // Each photo linked to its own observation.
    QHash<qint64, QList<int>> byObservation;
    for (QTreeWidgetItem *row : selectedPhotoRows())
        byObservation[row->data(PhotoColumn, ObservationRole).toLongLong()] << row->data(PhotoColumn, CaptureRole).toInt();
    const QString conn = m_app.database().connectionName();
    for (auto it = byObservation.cbegin(); it != byObservation.cend(); ++it) {
        // Kept as the check judged it, now decided by you.
        QString reasons;
        inat::PresenceConfidence confidence = inat::PresenceConfidence::None;
        for (const inat::PresenceStore::Item &i : inat::PresenceStore::items(conn, QStringLiteral("maybe")))
            if (it.value().contains(i.captureId)) {
                reasons = i.reasons;
                confidence = i.confidence;
                break;
            }
        inat::PresenceStore::markOnInat(conn, it.value(), it.key(), confidence, reasons, QStringLiteral("user"));
    }
    reload();
    emit changed();
}

void InatPresencePage::no()
{
    if (!canEdit())
        return;
    const QList<int> ids = selectedCaptures();
    if (ids.isEmpty())
        return;
    inat::PresenceStore::markNotOnInat(m_app.database().connectionName(), ids);
    reload();
    emit changed();
}

void InatPresencePage::openSelected()
{
    QSet<qint64> opened;
    for (QTreeWidgetItem *item : m_tree->selectedItems()) {
        const qint64 id = item->data(PhotoColumn, ObservationRole).toLongLong();
        if (id > 0 && !opened.contains(id) && opened.size() < 5) {
            opened.insert(id);
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/observations/%1").arg(id)));
        }
    }
}

void InatPresencePage::undoLastCheck()
{
    if (!canEdit())
        return;
    const QString conn = m_app.database().connectionName();
    const QString run = inat::PresenceStore::lastRun(conn);
    if (run.isEmpty())
        return;
    Confirm c;
    c.title = tr("Undo Last Check");
    c.text = tr("Forget what the last check decided?");
    c.detail = tr("The photos it marked on iNaturalist go back to To upload, and its matches to check are removed. "
                  "Photos you've decided on since keep your decision.");
    c.accept = tr("Undo Last Check");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;
    const int undone = inat::PresenceStore::undoRun(conn, run);
    runStrip()->say(tr("Undone: %n photo(s).", nullptr, std::max(0, undone)));
    reload();
    emit changed();
}

} // namespace pl
