#include "ui/ServerWindow.h"

#include "sync/SyncActivityLog.h"
#include "ui/DialogParts.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

QString describeTime(const QDateTime &time)
{
    if (!time.isValid())
        return QObject::tr("never");
    const QDateTime local = time.toLocalTime();
    return local.date() == QDate::currentDate() ? QLocale().toString(local.time(), QLocale::ShortFormat)
                                                : QLocale().toString(local, QLocale::ShortFormat);
}

namespace {

QDateTime fromIso(const QString &iso)
{
    QDateTime t = QDateTime::fromString(iso, Qt::ISODateWithMs);
    if (!t.isValid())
        t = QDateTime::fromString(iso, Qt::ISODate);
    return t;
}

} // namespace

ServerWindow::ServerWindow(QString activityLogPath, QWidget *parent)
    : QDialog(parent), m_logPath(std::move(activityLogPath))
{
    setWindowTitle(tr("Server"));
    setObjectName(QStringLiteral("serverWindow"));
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("serverTabs"));
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(buildStatus(), tr("Status"));
    m_tabs->addTab(buildChanges(), tr("Changes"));
    m_tabs->addTab(buildActivity(), tr("Activity"));
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int index) {
        if (Tab(index) == Tab::Changes)
            emit changesRequested();
        else if (Tab(index) == Tab::Activity)
            reloadActivity();
    });

    auto *close = new QPushButton(tr("Close"), this);
    close->setAutoDefault(false);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    auto *foot = new QHBoxLayout;
    foot->addStretch(1);
    foot->addWidget(close);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(m_tabs, 1);
    layout->addLayout(foot);
    resize(780, 640);
}

void ServerWindow::showTab(Tab tab)
{
    if (currentTab() == tab) {   // shown again: freshen it as opening it would
        if (tab == Tab::Changes)
            emit changesRequested();
        else if (tab == Tab::Activity)
            reloadActivity();
        return;
    }
    m_tabs->setCurrentIndex(int(tab));
}

ServerWindow::Tab ServerWindow::currentTab() const
{
    return Tab(m_tabs->currentIndex());
}

// --- Status ---------------------------------------------------------------------

QLabel *ServerWindow::card(QWidget *parent, const QString &title, QWidget **cardOut)
{
    auto *frame = new QFrame(parent);
    frame->setObjectName(QStringLiteral("serverCard"));
    auto *heading = new QLabel(title, frame);
    heading->setObjectName(QStringLiteral("serverCardTitle"));
    auto *value = new QLabel(frame);
    value->setObjectName(QStringLiteral("serverCardValue"));
    value->setWordWrap(true);
    value->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(4);
    layout->addWidget(heading);
    layout->addWidget(value);
    layout->addStretch(1);
    if (cardOut)
        *cardOut = frame;
    return value;
}

void ServerWindow::setChip(QLabel *chip, const QString &text, const QString &tone)
{
    chip->setText(text);
    chip->setProperty("tone", tone);
    chip->style()->unpolish(chip);
    chip->style()->polish(chip);
    chip->setVisible(!text.isEmpty());
}

QWidget *ServerWindow::buildStatus()
{
    auto *page = new QWidget;
    m_mode = new QLabel(page);
    m_mode->setObjectName(QStringLiteral("serverMode"));
    QFont big = m_mode->font();
    big.setPointSizeF(big.pointSizeF() * 1.25);
    big.setBold(true);
    m_mode->setFont(big);
    auto newChip = [page] {
        auto *chip = new QLabel(page);
        chip->setObjectName(QStringLiteral("serverChip"));
        return chip;
    };
    m_modeChip = newChip();
    m_changesChip = newChip();
    m_photosChip = newChip();
    auto *chips = new QHBoxLayout;
    chips->setSpacing(8);
    chips->addWidget(m_mode);
    chips->addSpacing(6);
    chips->addWidget(m_modeChip);
    chips->addWidget(m_changesChip);
    chips->addWidget(m_photosChip);
    chips->addStretch(1);

    auto *cards = new QWidget(page);
    auto *grid = new QGridLayout(cards);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(10);
    QWidget *frame = nullptr;
    m_server = card(cards, tr("Server"));
    grid->addWidget(m_server->parentWidget(), 0, 0);
    m_connection = card(cards, tr("Connection"));
    grid->addWidget(m_connection->parentWidget(), 0, 1);
    m_you = card(cards, tr("You"));
    grid->addWidget(m_you->parentWidget(), 1, 0);
    m_lock = card(cards, tr("Edit lock"));
    grid->addWidget(m_lock->parentWidget(), 1, 1);
    m_versions = card(cards, tr("Versions"));
    grid->addWidget(m_versions->parentWidget(), 2, 0);
    m_changes = card(cards, tr("Your unsent changes"), &frame);
    auto *review = new QPushButton(tr("Review Changes"), frame);
    review->setAutoDefault(false);
    connect(review, &QPushButton::clicked, this, [this] { showTab(Tab::Changes); });
    frame->layout()->addWidget(review);
    grid->addWidget(frame, 2, 1);
    m_library = card(cards, tr("Photo library folder"));
    grid->addWidget(m_library->parentWidget(), 3, 0);
    m_photos = card(cards, tr("Photos online"), &frame);
    m_syncPhotos = new QPushButton(tr("Sync Photos"), frame);
    m_syncPhotos->setAutoDefault(false);
    connect(m_syncPhotos, &QPushButton::clicked, this, &ServerWindow::syncPhotosRequested);
    frame->layout()->addWidget(m_syncPhotos);
    grid->addWidget(frame, 3, 1);
    m_backups = card(cards, tr("Backups"), &frame);
    auto *restore = new QPushButton(tr("Restore a Backup\u2026"), frame);
    restore->setAutoDefault(false);
    connect(restore, &QPushButton::clicked, this, &ServerWindow::restoreBackupRequested);
    frame->layout()->addWidget(restore);
    grid->addWidget(frame, 4, 0);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    for (QPushButton *b : cards->findChildren<QPushButton *>())
        b->parentWidget()->layout()->setAlignment(b, Qt::AlignLeft);

    auto *scroll = new QScrollArea(page);
    scroll->setWidget(cards);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    m_startEditing = new QPushButton(tr("Start Editing"), page);
    m_getLatest = new QPushButton(tr("Get Latest"), page);
    m_sync = new QPushButton(tr("Sync"), page);
    m_finish = new QPushButton(tr("Finish Editing"), page);
    auto *test = new QPushButton(tr("Test Connection"), page);
    connect(m_startEditing, &QPushButton::clicked, this, &ServerWindow::startEditingRequested);
    connect(m_getLatest, &QPushButton::clicked, this, &ServerWindow::getLatestRequested);
    connect(m_sync, &QPushButton::clicked, this, &ServerWindow::syncRequested);
    connect(m_finish, &QPushButton::clicked, this, &ServerWindow::finishEditingRequested);
    connect(test, &QPushButton::clicked, this, &ServerWindow::testConnectionRequested);
    auto *actions = new QHBoxLayout;
    for (QPushButton *b : {m_startEditing, m_getLatest, m_sync, m_finish, test}) {
        b->setAutoDefault(false);
        if (b == test)
            actions->addStretch(1);
        actions->addWidget(b);
    }

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 10, 0, 0);
    layout->setSpacing(10);
    layout->addLayout(chips);
    layout->addWidget(scroll, 1);
    layout->addLayout(actions);
    return page;
}

void ServerWindow::setView(const ServerView &v)
{
    m_mode->setText(ServerBar::modeText(v));
    m_mode->setStyleSheet(QStringLiteral("color: %1;").arg(ServerBar::modeColor(v).name()));
    // Chips only for what the heading doesn't already say.
    setChip(m_modeChip,
            v.offline ? tr("offline") : v.editing || v.running ? QString() : tr("read-only"),
            v.offline ? QStringLiteral("warn") : QStringLiteral("muted"));
    const int pending = v.changes ? v.pending() : 0;
    setChip(m_changesChip,
            !v.editing && pending > 0 ? tr("%n change(s) not sent", nullptr, pending) : QString(),
            QStringLiteral("warn"));
    setChip(m_photosChip, v.photosEnabled ? tr("photos synced") : QString(), QStringLiteral("muted"));

    m_server->setText(v.server);

    QString connection;
    if (v.running)
        connection = tr("Working: %1").arg(v.runningPhase.isEmpty() ? tr("talking to the server\u2026") : v.runningPhase);
    else if (v.offline)
        connection = tr("Can't reach the server (last tried just now).") + QLatin1Char('\n') + v.lastError;
    else if (v.checked)
        connection = tr("Reachable. Last contact %1.").arg(describeTime(v.lastContact));
    else
        connection = tr("Not checked yet.");
    if (v.lastTest)
        connection += QLatin1Char('\n')
                      + tr("Last test: connect %1 ms, round trip %2 ms.")
                            .arg(v.lastTest->connectMs)
                            .arg(QString::number(v.lastTest->roundTripMs, 'f', 0));
    m_connection->setText(connection);

    QString you = tr("%1 on %2.").arg(v.me.user, v.me.machine) + QLatin1Char('\n');
    if (v.editing) {
        const QDateTime since = v.state && v.state->heldBy(v.me) ? fromIso(v.state->lockedAt) : QDateTime();
        you += since.isValid() ? tr("Editing since %1: your changes go to the server when you Sync.")
                                     .arg(describeTime(since))
                               : tr("Editing: your changes go to the server when you Sync.");
    } else {
        you += tr("Viewing: the catalogue is read-only on this computer. Start Editing to change it.");
    }
    m_you->setText(you);

    if (!v.state)
        m_lock->setText(tr("Unknown until the server answers."));
    else if (!v.state->isLocked())
        m_lock->setText(tr("Free: nobody is editing."));
    else
        m_lock->setText(tr("Held by %1 on %2 since %3.%4")
                            .arg(v.state->heldBy(v.me) ? tr("you") : v.state->lockedBy, v.state->lockedMachine,
                                 describeTime(fromIso(v.state->lockedAt)),
                                 v.state->heldBy(v.me)
                                     ? QString()
                                     : QLatin1Char(' ') + tr("You can view, not edit, until they Finish Editing.")));

    if (!v.state) {
        m_versions->setText(tr("Your copy: version %1. Server: unknown.").arg(v.localVersion));
    } else {
        QString text = tr("Server: version %1").arg(v.state->version);
        if (!v.state->pushedBy.isEmpty())
            text += tr(", last updated by %1 at %2").arg(v.state->pushedBy, describeTime(fromIso(v.state->pushedAt)));
        text += QStringLiteral(".\n")
                + tr("Your copy: version %1, %2.")
                      .arg(v.localVersion)
                      .arg(v.newerAvailable() ? tr("a newer version is on the server") : tr("up to date"));
        if (v.lastSync.isValid())
            text += QLatin1Char('\n') + tr("Your last sync: %1.").arg(describeTime(v.lastSync));
        m_versions->setText(text);
    }

    if (!v.changes)
        m_changes->setText(tr("Not counted yet."));
    else if (v.changes->isEmpty())
        m_changes->setText(tr("None: this computer matches the last sync."));
    else
        m_changes->setText(v.changes->headline()
                           + (v.editing ? QString()
                                        : QStringLiteral("\n")
                                              + tr("You're not editing, so these can't be sent; they'll be "
                                                   "replaced by the next Get Latest.")));

    m_library->setText(v.libraryRoot.isEmpty() ? tr("Not set: set it in Server Settings.")
                                                : QDir::toNativeSeparators(v.libraryRoot));
    if (v.photosEnabled) {
        QString photos = ServerBar::photosText(v);
        if (!v.photosKept.isEmpty())
            photos += QLatin1Char('\n') + tr("Kept on this computer: %1.").arg(v.photosKept);
        if (v.photosLastSync.isValid())
            photos += QLatin1Char('\n') + tr("Last photo sync: %1.").arg(describeTime(v.photosLastSync));
        m_photos->setText(photos);
    } else {
        m_photos->setText(tr("Not synced by PhotoLife: the photo library folder is shared some other way. Set "
                             "up photo storage in Server Settings to have PhotoLife sync the photos itself."));
    }
    m_syncPhotos->setVisible(v.photosEnabled);
    m_syncPhotos->setText(v.photosRunning ? tr("Stop Photo Sync") : tr("Sync Photos"));
    m_backups->setText(v.backups > 0 ? tr("%n backup(s) of earlier catalogues kept beside it.", nullptr, v.backups)
                                     : tr("None yet."));

    const bool idle = !v.running;
    m_startEditing->setVisible(!v.editing);
    m_getLatest->setVisible(!v.editing);
    m_sync->setVisible(v.editing);
    m_finish->setVisible(v.editing);
    for (QPushButton *b : {m_startEditing, m_getLatest, m_sync, m_finish})
        b->setEnabled(idle && !v.offline);
}

// --- Changes --------------------------------------------------------------------

QWidget *ServerWindow::buildChanges()
{
    auto *page = new QWidget;
    m_headline = dialogSummary(page);
    m_headline->setObjectName(QStringLiteral("serverChangesSummary"));
    m_tree = new QTreeWidget(page);
    m_tree->setObjectName(QStringLiteral("serverChanges"));
    m_tree->setProperty("rows", true);
    m_tree->setHeaderLabels({tr("Change"), tr("Added"), tr("Changed"), tr("Removed")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c <= 3; ++c)
        m_tree->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    m_tree->header()->setStretchLastSection(false);

    auto *refresh = new QPushButton(tr("Refresh"), page);
    m_sendChanges = new QPushButton(tr("Sync Now"), page);
    m_discard = new QPushButton(tr("Discard All\u2026"), page);
    for (QPushButton *b : {refresh, m_sendChanges, m_discard})
        b->setAutoDefault(false);
    connect(refresh, &QPushButton::clicked, this, &ServerWindow::changesRequested);
    connect(m_sendChanges, &QPushButton::clicked, this, &ServerWindow::sendChangesRequested);
    connect(m_discard, &QPushButton::clicked, this, &ServerWindow::discardRequested);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(refresh);
    buttons->addStretch(1);
    buttons->addWidget(m_discard);
    buttons->addWidget(m_sendChanges);

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 10, 0, 0);
    layout->setSpacing(10);
    layout->addWidget(m_headline);
    layout->addWidget(m_tree, 1);
    layout->addLayout(buttons);
    setSummary(std::nullopt, false);
    return page;
}

void ServerWindow::setSummary(const std::optional<sync::ChangeSummary> &summary, bool editing, const QString &error)
{
    m_tree->clear();
    if (!summary) {
        m_headline->setText(error.isEmpty() ? tr("Counting your changes\u2026") : error);
        m_sendChanges->setEnabled(false);
        m_discard->setEnabled(false);
        return;
    }
    m_headline->setText(summary->isEmpty() ? tr("No changes: this computer matches the last sync.")
                                           : tr("Since your last sync: %1.").arg(summary->headline())
                                                 + (editing ? QString()
                                                            : QLatin1Char(' ')
                                                                  + tr("You're not editing, so these can't be sent.")));
    auto number = [](int n) { return n > 0 ? QLocale().toString(n) : QString(); };
    auto addKind = [&](QTreeWidgetItem *parentItem, const sync::ChangeKind &k) {
        auto *item = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_tree);
        item->setText(0, k.title);
        item->setText(1, number(k.added));
        item->setText(2, number(k.changed));
        item->setText(3, number(k.removed));
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        for (const QString &line : k.items) {
            auto *child = new QTreeWidgetItem(item);
            child->setText(0, line);
            child->setToolTip(0, line);   // long lines are cut off in the column
        }
        if (k.moreItems > 0)
            (new QTreeWidgetItem(item))->setText(0, tr("\u2026and %L1 more").arg(k.moreItems));
    };
    QTreeWidgetItem *automatic = nullptr;
    for (const sync::ChangeKind &k : summary->kinds) {
        if (k.automatic && !automatic) {
            automatic = new QTreeWidgetItem(m_tree);
            automatic->setText(0, tr("Automatic updates (%L1)").arg(summary->automaticRows()));
            automatic->setToolTip(0, tr("Derived or background data PhotoLife keeps current by itself: cover "
                                        "photos, localities, place details, downloaded statuses\u2026"));
        }
        addKind(k.automatic ? automatic : nullptr, k);
    }
    // Yours expanded one level; automatic ones collapsed.
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = m_tree->topLevelItem(i);
        if (top != automatic && top->childCount() <= 20)
            top->setExpanded(true);
    }
    m_sendChanges->setEnabled(editing && !summary->isEmpty());
    m_sendChanges->setToolTip(editing ? QString() : tr("Start Editing first: only the person editing can send."));
    m_discard->setEnabled(!summary->isEmpty());
}

// --- Activity -------------------------------------------------------------------

QWidget *ServerWindow::buildActivity()
{
    auto *page = new QWidget;
    m_activitySummary = dialogSummary(page);
    m_activitySummary->setObjectName(QStringLiteral("serverActivitySummary"));
    m_table = new QTableWidget(page);
    m_table->setObjectName(QStringLiteral("serverActivity"));
    m_table->setProperty("rows", true);
    m_table->setShowGrid(false);
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels({tr("When"), tr("Action"), tr("Result"), tr("Details")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setWordWrap(true);

    m_problemsOnly = new QCheckBox(tr("Problems only"), page);
    m_problemsOnly->setProperty("chip", true);
    connect(m_problemsOnly, &QCheckBox::toggled, this, &ServerWindow::reloadActivity);
    auto *open = new QPushButton(tr("Open Log File"), page);
    connect(open, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_logPath)); });
    auto *refresh = new QPushButton(tr("Refresh"), page);
    connect(refresh, &QPushButton::clicked, this, &ServerWindow::reloadActivity);
    for (QPushButton *b : {open, refresh})
        b->setAutoDefault(false);

    auto *top = new QHBoxLayout;
    top->addWidget(m_activitySummary, 1);
    top->addWidget(m_problemsOnly);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(open);
    buttons->addWidget(refresh);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 10, 0, 0);
    layout->setSpacing(10);
    layout->addLayout(top);
    layout->addWidget(m_table, 1);
    layout->addLayout(buttons);
    return page;
}

void ServerWindow::reloadActivity()
{
    const ThemeColors &theme = themeColors(currentThemeVariant());
    QList<sync::SyncActivityEntry> entries = sync::SyncActivityLog(m_logPath).read();
    const int all = int(entries.size());
    const int problems = int(std::count_if(entries.cbegin(), entries.cend(),
                                           [](const sync::SyncActivityEntry &e) { return !e.ok; }));
    if (m_problemsOnly->isChecked())
        entries.erase(std::remove_if(entries.begin(), entries.end(), [](const sync::SyncActivityEntry &e) { return e.ok; }),
                      entries.end());
    m_activitySummary->setText(all == 0 ? tr("Nothing yet: server actions on this computer show here.")
                               : problems == 0
                                   ? tr("%n action(s), all fine", nullptr, all)
                                   : tr("%n action(s), %1 with a problem", nullptr, all).arg(problems));
    m_table->setRowCount(int(entries.size()));
    for (int r = 0; r < entries.size(); ++r) {
        const auto &e = entries.at(r);
        auto *result = new QTableWidgetItem(e.ok ? tr("OK") : tr("Failed"));
        result->setForeground(e.ok ? theme.positive : theme.danger);
        QString details = e.ok ? e.detail : e.error;
        if (e.durationMs >= 1000)
            details += tr(" (%1 s)").arg(QString::number(e.durationMs / 1000.0, 'f', 1));
        m_table->setItem(r, 0, new QTableWidgetItem(describeTime(e.at)));
        m_table->setItem(r, 1, new QTableWidgetItem(e.action));
        m_table->setItem(r, 2, result);
        m_table->setItem(r, 3, new QTableWidgetItem(details));
    }
    m_table->resizeColumnsToContents();
    m_table->horizontalHeader()->setStretchLastSection(true);
}

} // namespace pl
