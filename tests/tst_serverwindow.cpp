// The Server window: Server Status, Review Changes and Activity Log as the
// tabs of one window; opening at a tab; the status chips; the changes list;
// the activity rows with Problems only.

#include "TestHome.h"

#include "sync/SyncActivityLog.h"
#include "ui/ServerWindow.h"
#include "ui/CatalogueConnectDialog.h"
#include "ui/ThemeManager.h"

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QtTest>

using namespace pl;

namespace {
QPushButton *button(QWidget *in, const QString &text)
{
    for (QPushButton *b : in->findChildren<QPushButton *>())
        if (b->text() == text)
            return b;
    return nullptr;
}

QStringList chips(QWidget *in)
{
    QStringList out;
    for (QLabel *l : in->findChildren<QLabel *>(QStringLiteral("serverChip")))
        if (!l->isHidden())
            out << l->text() + QLatin1Char('|') + l->property("tone").toString();
    return out;
}
} // namespace

class TestServerWindow : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        testhome::use(m_home.path());
    }

    void opensAtTheTabAsked()
    {
        ServerWindow w(m_home.filePath(QStringLiteral("none.log")));
        auto *tabs = w.findChild<QTabWidget *>(QStringLiteral("serverTabs"));
        QVERIFY(tabs);
        QCOMPARE(tabs->count(), 3);
        QCOMPARE(tabs->tabText(0), QStringLiteral("Status"));
        QCOMPARE(tabs->tabText(1), QStringLiteral("Changes"));
        QCOMPARE(tabs->tabText(2), QStringLiteral("Activity"));
        QCOMPARE(w.currentTab(), ServerWindow::Tab::Status);

        QSignalSpy changes(&w, &ServerWindow::changesRequested);
        w.showTab(ServerWindow::Tab::Changes);
        QCOMPARE(w.currentTab(), ServerWindow::Tab::Changes);
        QCOMPARE(changes.count(), 1);   // opening Changes counts them
        w.showTab(ServerWindow::Tab::Changes);
        QCOMPARE(changes.count(), 2);   // and asking again counts again

        // Review Changes on the Status tab goes to the Changes tab.
        w.showTab(ServerWindow::Tab::Status);
        button(tabs->widget(0), QStringLiteral("Review Changes"))->click();
        QCOMPARE(w.currentTab(), ServerWindow::Tab::Changes);
        QCOMPARE(changes.count(), 3);

        w.showTab(ServerWindow::Tab::Activity);
        QCOMPARE(w.currentTab(), ServerWindow::Tab::Activity);
        QCOMPARE(w.findChild<QLabel *>(QStringLiteral("serverActivitySummary"))->text(),
                 QStringLiteral("Nothing yet: server actions on this computer show here."));
    }

    void statusChipsAndButtons()
    {
        ServerWindow w(QString{});
        QSignalSpy start(&w, &ServerWindow::startEditingRequested);
        ServerView v;
        v.checked = true;
        v.server = QStringLiteral("club on db.example.org");
        w.setView(v);
        QCOMPARE(chips(&w), QStringList{QStringLiteral("read-only|muted")});
        QVERIFY(!button(&w, QStringLiteral("Start Editing"))->isHidden());
        QVERIFY(button(&w, QStringLiteral("Sync"))->isHidden());
        button(&w, QStringLiteral("Start Editing"))->click();
        QCOMPARE(start.count(), 1);

        v.editing = true;
        sync::ChangeSummary summary;
        summary.totalRows = 4;
        v.changes = summary;
        v.photosEnabled = true;
        w.setView(v);
        // The heading says EDITING and the count: no chips for those.
        QCOMPARE(chips(&w), QStringList{QStringLiteral("photos synced|muted")});
        QVERIFY(button(&w, QStringLiteral("Start Editing"))->isHidden());
        QVERIFY(!button(&w, QStringLiteral("Sync"))->isHidden());
        QVERIFY(!button(&w, QStringLiteral("Sync Photos"))->isHidden());

        v.offline = true;
        w.setView(v);
        QVERIFY(chips(&w).contains(QStringLiteral("offline|warn")));
        QVERIFY(!button(&w, QStringLiteral("Sync"))->isEnabled());

        // Viewing with changes made here: they can't be sent.
        v.offline = false;
        v.editing = false;
        w.setView(v);
        QCOMPARE(chips(&w), (QStringList{QStringLiteral("read-only|muted"), QStringLiteral("4 change(s) not sent|warn"),
                                         QStringLiteral("photos synced|muted")}));
    }

    void changesList()
    {
        ServerWindow w(QString{});
        auto *headline = w.findChild<QLabel *>(QStringLiteral("serverChangesSummary"));
        auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("serverChanges"));
        QVERIFY(headline && tree);
        QCOMPARE(tree->property("rows").toBool(), true);
        QCOMPARE(headline->text(), QStringLiteral("Counting your changes\u2026"));

        sync::ChangeSummary s;
        sync::ChangeKind ids;
        ids.title = QStringLiteral("Photo identifications");
        ids.changed = 2;
        ids.items = {QStringLiteral("IMG_1.jpg"), QStringLiteral("IMG_2.jpg")};
        sync::ChangeKind covers;
        covers.title = QStringLiteral("Cover photos");
        covers.automatic = true;
        covers.changed = 5;
        s.kinds = {ids, covers};
        s.totalRows = 7;

        QSignalSpy send(&w, &ServerWindow::sendChangesRequested);
        w.setSummary(s, true);
        QVERIFY(headline->text().startsWith(QStringLiteral("Since your last sync:")));
        QCOMPARE(tree->topLevelItemCount(), 2);
        QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Photo identifications"));
        QVERIFY(tree->topLevelItem(0)->isExpanded());
        QVERIFY(tree->topLevelItem(1)->text(0).startsWith(QStringLiteral("Automatic updates")));
        QVERIFY(!tree->topLevelItem(1)->isExpanded());
        auto *sendButton = button(&w, QStringLiteral("Sync Now"));
        QVERIFY(sendButton->isEnabled());
        sendButton->click();
        QCOMPARE(send.count(), 1);

        w.setSummary(s, false);   // not editing: can't be sent
        QVERIFY(!sendButton->isEnabled());
        QVERIFY(headline->text().contains(QStringLiteral("You're not editing")));

        w.setSummary(sync::ChangeSummary{}, true);
        QCOMPARE(headline->text(), QStringLiteral("No changes: this computer matches the last sync."));
        QVERIFY(!button(&w, QStringLiteral("Discard All\u2026"))->isEnabled());
    }

    void activityRows()
    {
        const QString path = m_home.filePath(QStringLiteral("sync-activity.log"));
        sync::SyncActivityLog log(path);
        sync::SyncActivityEntry ok;
        ok.at = QDateTime::currentDateTime().addSecs(-60);
        ok.action = QStringLiteral("Sync");
        ok.detail = QStringLiteral("Sent 12 changes");
        QVERIFY(log.append(ok));
        sync::SyncActivityEntry failed;
        failed.at = QDateTime::currentDateTime();
        failed.action = QStringLiteral("Get Latest");
        failed.ok = false;
        failed.error = QStringLiteral("timed out");
        QVERIFY(log.append(failed));

        ServerWindow w(path);
        w.showTab(ServerWindow::Tab::Activity);
        auto *table = w.findChild<QTableWidget *>(QStringLiteral("serverActivity"));
        auto *summary = w.findChild<QLabel *>(QStringLiteral("serverActivitySummary"));
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("Get Latest"));   // newest first
        QCOMPARE(table->item(0, 2)->text(), QStringLiteral("Failed"));
        QCOMPARE(summary->text(), QStringLiteral("2 action(s), 1 with a problem"));
        QVERIFY(!table->showGrid());

        auto *problems = w.findChild<QCheckBox *>();
        QCOMPARE(problems->text(), QStringLiteral("Problems only"));
        problems->setChecked(true);
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 3)->text(), QStringLiteral("timed out"));
    }

    // SHOT_OUT=dir: the three tabs, for looking at.
    void screenshots()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        const QString path = m_home.filePath(QStringLiteral("sync-activity.log"));
        ServerWindow w(path);
        ServerView v;
        v.checked = true;
        v.editing = true;
        v.server = QStringLiteral("club on db.example.org");
        v.me.user = QStringLiteral("sam");
        v.me.machine = QStringLiteral("laptop");
        v.localVersion = 14;
        v.libraryRoot = QStringLiteral("/photos/club");
        v.lastContact = QDateTime::currentDateTime();
        sync::ServerState state;
        state.version = 14;
        state.lockedBy = QStringLiteral("sam");
        state.lockedMachine = QStringLiteral("laptop");
        state.lockedAt = QDateTime::currentDateTime().addSecs(-3600).toString(Qt::ISODate);
        v.state = state;
        sync::ChangeSummary s;
        sync::ChangeKind ids;
        ids.title = QStringLiteral("Photo identifications");
        ids.added = 3;
        ids.changed = 2;
        ids.items = {QStringLiteral("IMG_0142.jpg: Eastern Spinebill"), QStringLiteral("IMG_0150.jpg: Red Wattlebird")};
        sync::ChangeKind covers;
        covers.title = QStringLiteral("Cover photos");
        covers.automatic = true;
        covers.changed = 5;
        s.kinds = {ids, covers};
        s.totalRows = 10;
        v.changes = s;
        v.backups = 3;
        w.setView(v);
        w.setSummary(s, true);
        CatalogueConnectDialog connecting;
        connecting.setCatalogueName(QStringLiteral("Nature Club"));
        connecting.setStatus(QStringLiteral("Connecting to db.example.org…"));
        struct Look { const char *name; ThemeMode mode; Density density; double scale; };
        for (const Look &look : {Look{"light", ThemeMode::Light, Density::Comfortable, 1.0},
                                 Look{"dark", ThemeMode::Dark, Density::Comfortable, 1.0},
                                 Look{"dark-compact125", ThemeMode::Dark, Density::Compact, 1.25}}) {
            AppearancePrefs p;
            p.themeMode = look.mode;
            p.density = look.density;
            p.fontScale = look.scale;
            ThemeManager::instance().apply(*qApp, p);
            w.show();
            for (auto tab : {ServerWindow::Tab::Status, ServerWindow::Tab::Changes, ServerWindow::Tab::Activity}) {
                w.showTab(tab);
                QTest::qWait(30);
                w.grab().save(QDir(out).filePath(QStringLiteral("server%1-%2.png").arg(int(tab)).arg(QLatin1String(look.name))));
            }
            w.hide();
            connecting.show();
            QTest::qWait(30);
            connecting.grab().save(QDir(out).filePath(QStringLiteral("connect-%1.png").arg(QLatin1String(look.name))));
            connecting.hide();
        }
    }
};

QTEST_MAIN(TestServerWindow)
#include "tst_serverwindow.moc"
