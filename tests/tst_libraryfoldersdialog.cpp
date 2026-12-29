// Manage Library Folders: one list of the library's folders, with their
// Unsorted folders under them; Rescan and Add are asked of the window, a scan
// is shown on its folder, and results show in the dialog.

#include "app/Application.h"
#include "db/Database.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"
#include "scan/UnsortedFolders.h"
#include "settings/Settings.h"
#include "ui/LibraryFoldersDialog.h"
#include "ui/ThemeManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace pl;

class TestLibraryFoldersDialog : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;
    QString m_lib, m_runs, m_gone;

    static QPushButton *button(QDialog &d, const QString &text)
    {
        for (QPushButton *b : d.findChildren<QPushButton *>())
            if (b->text().remove(QLatin1Char('&')) == text)
                return b;
        return nullptr;
    }

    static int rowOf(QListWidget *list, const QString &path)
    {
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->data(LibraryFoldersDialog::PathRole).toString() == path)
                return i;
        return -1;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath(QStringLiteral("cache")).toUtf8());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());

        m_lib = QDir::cleanPath(m_home.filePath(QStringLiteral("Lib")));
        m_runs = m_lib + QStringLiteral("/Runs");
        m_gone = QDir::cleanPath(m_home.filePath(QStringLiteral("Gone")));
        auto touch = [](const QString &p) {
            QDir().mkpath(QFileInfo(p).absolutePath());
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        };
        for (int i = 1; i <= 3; ++i)
            touch(m_lib + QStringLiteral("/Caladenia carnea/Caladenia carnea %1.jpg").arg(i));
        for (int i = 1; i <= 2; ++i)
            touch(m_runs + QStringLiteral("/DSC_%1.jpg").arg(i));
        const QString conn = m_app->database().connectionName();
        scan::CatalogueWriter writer(conn);
        scan::FileScanner scanner;
        writer.sync(scanner.scan({m_lib}), {m_lib});
        m_app->settings().setWatchedRoots({m_lib, m_gone});
        QVERIFY(scan::Unsorted::mark(conn, m_runs).ok);
    }

    // The library folders, each with its count and whether it's there, and the
    // Unsorted folder under the one it's in.
    void listsTheFolders()
    {
        LibraryFoldersDialog d(*m_app);
        auto *list = d.findChild<QListWidget *>(QStringLiteral("libraryFolders"));
        QVERIFY(list);
        QCOMPARE(list->count(), 3);
        const int lib = rowOf(list, m_lib), runs = rowOf(list, m_runs), gone = rowOf(list, m_gone);
        QCOMPARE(lib, 0);
        QCOMPARE(runs, 1);   // under its library folder
        QCOMPARE(gone, 2);
        QCOMPARE(list->item(lib)->text(), QStringLiteral("Lib"));
        QCOMPARE(list->item(lib)->data(LibraryFoldersDialog::StatusRole).toString(), QStringLiteral("ok"));
        QVERIFY(list->item(lib)->data(LibraryFoldersDialog::CountRole).toString().endsWith(QStringLiteral("photos")));
        QCOMPARE(list->item(runs)->data(LibraryFoldersDialog::StatusRole).toString(), QStringLiteral("unsorted"));
        QCOMPARE(list->item(runs)->data(LibraryFoldersDialog::IndentRole).toInt(), 1);
        QCOMPARE(list->item(gone)->data(LibraryFoldersDialog::StatusRole).toString(), QStringLiteral("missing"));
    }

    // Each button only where it applies; Rescan and Add are asked of the window.
    void buttonsFollowTheSelection()
    {
        LibraryFoldersDialog d(*m_app);
        auto *list = d.findChild<QListWidget *>(QStringLiteral("libraryFolders"));
        QPushButton *rescan = button(d, QStringLiteral("Rescan"));
        QPushButton *remove = button(d, QStringLiteral("Remove…"));
        QPushButton *sorted = button(d, QStringLiteral("Mark as Sorted"));
        QPushButton *add = button(d, QStringLiteral("Add Folder…"));
        QVERIFY(rescan && remove && sorted && add);

        list->setCurrentRow(rowOf(list, m_lib));
        QVERIFY(rescan->isEnabled() && remove->isEnabled() && !sorted->isEnabled());
        QSignalSpy rescans(&d, &LibraryFoldersDialog::rescanRequested);
        rescan->click();
        QCOMPARE(rescans.size(), 1);
        QCOMPARE(rescans.at(0).at(0).toString(), m_lib);

        list->setCurrentRow(rowOf(list, m_gone));   // can't rescan what isn't there
        QVERIFY(!rescan->isEnabled() && remove->isEnabled());
        list->setCurrentRow(rowOf(list, m_runs));
        QVERIFY(!rescan->isEnabled() && !remove->isEnabled() && sorted->isEnabled());

        QSignalSpy adds(&d, &LibraryFoldersDialog::addFolderRequested);
        add->click();
        QCOMPARE(adds.size(), 1);
    }

    // While a scan runs, its folder says so and nothing changes the library.
    void aScanIsShown()
    {
        LibraryFoldersDialog d(*m_app);
        auto *list = d.findChild<QListWidget *>(QStringLiteral("libraryFolders"));
        list->setCurrentRow(rowOf(list, m_lib));
        d.setScanning({m_lib});
        QCOMPARE(list->item(rowOf(list, m_lib))->data(LibraryFoldersDialog::StatusRole).toString(),
                 QStringLiteral("scanning"));
        QVERIFY(d.message().startsWith(QStringLiteral("Scanning")));
        for (const QString &b : {QStringLiteral("Add Folder…"), QStringLiteral("Rescan"), QStringLiteral("Remove…"),
                                 QStringLiteral("Mark Unsorted…")})
            QVERIFY2(!button(d, b)->isEnabled(), qPrintable(b));
        d.setScanning({});
        QCOMPARE(list->item(rowOf(list, m_lib))->data(LibraryFoldersDialog::StatusRole).toString(),
                 QStringLiteral("ok"));
        QCOMPARE(d.message(), QStringLiteral("Scan finished."));
        QVERIFY(button(d, QStringLiteral("Rescan"))->isEnabled());
    }

    // Pictures for checking by eye: SHOT_OUT=dir.
    void screenshots()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        struct Look { const char *name; ThemeMode mode; Density density; double scale; };
        for (const Look &look : {Look{"light", ThemeMode::Light, Density::Comfortable, 1.0},
                                 Look{"dark", ThemeMode::Dark, Density::Comfortable, 1.0},
                                 Look{"dark-compact125", ThemeMode::Dark, Density::Compact, 1.25}}) {
            AppearancePrefs p;
            p.themeMode = look.mode;
            p.density = look.density;
            p.fontScale = look.scale;
            ThemeManager::instance().apply(*qApp, p);
            LibraryFoldersDialog d(*m_app);
            d.show();
            auto *list = d.findChild<QListWidget *>(QStringLiteral("libraryFolders"));
            list->setCurrentRow(rowOf(list, m_runs));
            d.setScanning({m_lib});
            d.setScanning({});
            QTest::qWait(50);
            d.grab().save(QStringLiteral("%1/folders-%2.png").arg(out, QLatin1String(look.name)));
        }
    }

    // Mark as Sorted reports in the dialog, not in a message box. Last: it
    // changes the catalogue.
    void sortedReportsInline()
    {
        LibraryFoldersDialog d(*m_app);
        auto *list = d.findChild<QListWidget *>(QStringLiteral("libraryFolders"));
        QSignalSpy sortedSpy(&d, &LibraryFoldersDialog::folderSorted);
        list->setCurrentRow(rowOf(list, m_runs));
        button(d, QStringLiteral("Mark as Sorted"))->click();
        QCOMPARE(sortedSpy.size(), 1);
        QVERIFY(d.message().contains(QStringLiteral("is Sorted")));
        QCOMPARE(rowOf(list, m_runs), -1);
        QCOMPARE(list->count(), 2);
    }
};

QTEST_MAIN(TestLibraryFoldersDialog)
#include "tst_libraryfoldersdialog.moc"
