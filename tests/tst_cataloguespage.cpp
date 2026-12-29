// Settings > Catalogues: a row per catalogue with its chips, the buttons
// that apply to the one selected, results on the page (Remove still asks),
// and what's kept on this computer with a bar each.

#include "app/Application.h"
#include "net/TileCache.h"
#include "settings/Settings.h"
#include "ui/CataloguesPage.h"
#include "ui/StoragePanel.h"

#include <QDialog>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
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

// Answers the next message box with the button whose text is `text`.
void answerNextBox(const QString &text)
{
    QTimer::singleShot(0, [text] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *box = qobject_cast<QMessageBox *>(w); box && box->isVisible())
                for (QAbstractButton *b : box->buttons())
                    if (b->text() == text) {
                        b->click();
                        return;
                    }
    });
}
} // namespace

class TestCataloguesPage : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;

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
    }

    void rowsAndButtons()
    {
        Settings &settings = m_app->settings();
        Settings::CatalogueProfile club;
        club.server = true;
        club.name = QStringLiteral("Nature Club");
        club.pg.pgHost = QStringLiteral("db.example.org");
        club.pg.pgDbName = QStringLiteral("club");
        const QString clubId = settings.saveServerProfile(club);

        CataloguesPage page(settings, nullptr);
        auto *list = page.findChild<QListWidget *>(QStringLiteral("catalogueList"));
        QCOMPARE(list->count(), 2);
        QListWidgetItem *local = list->item(0);
        QCOMPARE(local->text(), QStringLiteral("Local catalogue"));
        QVERIFY(local->data(CataloguesPage::ChipsRole).toStringList().join(',').contains(QStringLiteral("Open now")));
        QVERIFY(local->data(CataloguesPage::CountRole).toString().contains(QStringLiteral("reference tree")));
        QListWidgetItem *server = list->item(1);
        QVERIFY(server->data(CataloguesPage::ChipsRole).toStringList().first().startsWith(QStringLiteral("Server")));
        QVERIFY(server->data(CataloguesPage::DetailRole).toString().contains(QStringLiteral("club on db.example.org")));

        // The open one: nothing to open or remove; a server: all of them.
        QCOMPARE(page.selectedId(), QString::fromLatin1(Settings::kLocalProfileId));
        QVERIFY(!button(&page, QStringLiteral("Open"))->isEnabled());
        QVERIFY(!button(&page, QStringLiteral("Edit…"))->isEnabled());
        page.selectId(clubId);
        QVERIFY(button(&page, QStringLiteral("Open"))->isEnabled());
        QVERIFY(button(&page, QStringLiteral("Remove…"))->isEnabled());

        QSignalSpy open(&page, &CataloguesPage::openRequested);
        button(&page, QStringLiteral("Open"))->click();
        QCOMPARE(open.size(), 1);
        QCOMPARE(open.at(0).at(0).toString(), clubId);

        // Remove asks; Cancel leaves it, Remove takes it and says so.
        answerNextBox(QStringLiteral("Cancel"));
        button(&page, QStringLiteral("Remove…"))->click();
        QCOMPARE(list->count(), 2);
        answerNextBox(QStringLiteral("Remove"));
        button(&page, QStringLiteral("Remove…"))->click();
        QCOMPARE(list->count(), 1);
        auto *message = page.findChild<QLabel *>(QStringLiteral("dialogMessage"));
        QVERIFY(message->isVisibleTo(&page));
        QVERIFY(message->text().contains(QStringLiteral("Removed \u201cNature Club\u201d")));
        QCOMPARE(message->property("tone").toString(), QStringLiteral("ok"));
    }

    void storageRows()
    {
        // Something in the street tiles, so its bar shows.
        QDir().mkpath(m_app->tileCache().cacheDir());
        QFile tile(m_app->tileCache().cacheDir() + QStringLiteral("/1-1-1.png"));
        QVERIFY(tile.open(QIODevice::WriteOnly));
        tile.write(QByteArray(200000, 'x'));
        tile.close();

        CataloguesPage page(m_app->settings(), m_app.get());
        StoragePanel *storage = page.storage();
        QVERIFY(storage);
        QSignalSpy measured(storage, &StoragePanel::measured);
        QVERIFY(measured.wait(5000));
        const QList<QProgressBar *> bars = storage->findChildren<QProgressBar *>(QStringLiteral("storageBar"));
        QCOMPARE(bars.size(), 5);
        QVERIFY(bars.at(3)->value() > 0);   // the street map's tiles

        // Clearing asks, then says what went, on the panel.
        answerNextBox(QStringLiteral("&Yes"));
        QList<QPushButton *> clears;
        for (QPushButton *b : storage->findChildren<QPushButton *>())
            if (b->text() == QStringLiteral("Clear…"))
                clears << b;
        QCOMPARE(clears.size(), 3);
        clears.at(1)->click();   // street tiles
        QVERIFY(measured.wait(5000));
        auto *message = storage->findChild<QLabel *>(QStringLiteral("dialogMessage"));
        QTRY_VERIFY(message->text().contains(QStringLiteral("Removed 1 file")));
        QVERIFY(!QFile::exists(tile.fileName()));
    }

    void basicShowsOnlyThisComputer()
    {
        CataloguesPage page(m_app->settings(), m_app.get());
        page.show();
        page.setCataloguesShown(false);
        QVERIFY(!page.findChild<QListWidget *>(QStringLiteral("catalogueList"))->isVisible());
        QVERIFY(page.storage()->isVisible());
    }
};

QTEST_MAIN(TestCataloguesPage)
#include "tst_cataloguespage.moc"
