// Download My Observations: what's in the library already is said in a line
// above the photos and on each one, by itself when the library changes and
// on Check Again.
#include "FakeTransport.h"
#include "TestHome.h"

#include "app/Application.h"
#include "db/Database.h"
#include "inat/InatDownloadModel.h"
#include "net/HttpClient.h"
#include "net/PhotoCache.h"
#include "settings/Settings.h"
#include "inat/InatImportService.h"
#include "ui/ConfirmDialog.h"
#include "ui/EmptyCard.h"
#include "ui/InatDownloadPage.h"
#include "ui/InatToolsView.h"
#include "ui/LibraryMatchView.h"
#include "ui/RunStrip.h"
#include "ui/ThemeManager.h"

#include <QAbstractButton>
#include <QApplication>
#include <QTimer>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QListView>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QtTest>

using namespace pl;
using M = inat::InatDownloadModel;

class TestInatDownloadPage : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;
    std::unique_ptr<InatAccountBar> m_account;
    std::unique_ptr<InatDownloadPage> m_page;
    int m_searches = 0;
    int m_failWith = 0;   // an HTTP status instead of an answer
    std::function<void()> m_onSearch;   // when a page of a search is asked for

    void exec(const QString &sql)
    {
        QSqlQuery q(QSqlDatabase::database(m_app->database().connectionName()));
        QVERIFY2(q.exec(sql), qPrintable(q.lastError().text() + QStringLiteral(": ") + sql));
    }
    // A photo in the library with this iNaturalist photo id.
    void addDownloaded(qint64 observation, qint64 photo)
    {
        exec(QStringLiteral("INSERT INTO capture (folder_id, base_name, inat_observation_id, inat_photo_id) "
                            "VALUES (1, 'p%2', %1, %2)").arg(observation).arg(photo));
    }
    QLabel *totals() const { return m_page->findChild<QLabel *>(QStringLiteral("inatPresenceTotals")); }
    QString news() const { return m_page->findChild<QLabel *>(QStringLiteral("inatPresenceNews"))->text(); }
    QPushButton *checkAgain() const { return m_page->findChild<QPushButton *>(QStringLiteral("inatCheckAgain")); }
    QListView *grid() const
    {
        for (QListView *v : m_page->findChildren<QListView *>())
            if (v->viewMode() == QListView::IconMode)
                return v;
        return nullptr;
    }
    QModelIndex photo(qint64 id) const
    {
        const QAbstractItemModel *model = grid()->model();
        for (int r = 0; r < model->rowCount(); ++r)
            if (model->index(r, 0).data(M::PhotoIdRole).toLongLong() == id)
                return model->index(r, 0);
        return {};
    }
    void select(qint64 id) { grid()->selectionModel()->select(photo(id), QItemSelectionModel::Select); }
    QSet<qint64> selected() const
    {
        QSet<qint64> ids;
        for (const QModelIndex &i : grid()->selectionModel()->selectedIndexes())
            ids.insert(i.data(M::PhotoIdRole).toLongLong());
        return ids;
    }
    // The robin's library photo, named as the species: iNaturalist has both
    // of observation 1's photos at that minute.
    int addMaybe(const QString &when = QStringLiteral("2025-06-14T10:20:14"))
    {
        QSqlQuery q(QSqlDatabase::database(m_app->database().connectionName()));
        static int number = 1233;   // names are unique within a folder
        if (!q.exec(QStringLiteral("INSERT INTO capture (folder_id, base_name, captured_on) VALUES (1, 'DSC_%1', '%2')").arg(++number).arg(when)))
            qWarning() << q.lastError().text();
        const int id = q.lastInsertId().toInt();
        exec(QStringLiteral("INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status) "
                            "SELECT %1, id, 'file', 0.9, 'confirmed' FROM taxon WHERE inat_id = 900").arg(id));
        return id;
    }

    QPushButton *button(const QString &text) const
    {
        for (QPushButton *b : m_page->findChildren<QPushButton *>())
            if (b->text() == text && b->isVisible())
                return b;
        return nullptr;
    }
    void startSearch()
    {
        for (QComboBox *c : m_page->findChildren<QComboBox *>())
            if (const int all = c->findText(QStringLiteral("All my observations")); all >= 0)
                c->setCurrentIndex(all);
        button(QStringLiteral("Search iNaturalist"))->click();
    }
    void search()
    {
        const int before = m_searches;
        startSearch();
        QTRY_COMPARE(grid()->model()->rowCount(), 4);
        QVERIFY(m_searches > before);
    }

private slots:
    void initTestCase()
    {
        testhome::use(m_home.path());
        m_app = std::make_unique<Application>();
        QVERIFY(m_app->initialize());
        m_app->settings().setInatUsername(QStringLiteral("someone"));
        exec(QStringLiteral("INSERT INTO folder (id, path, name, depth) VALUES (1, '/lib', 'lib', 0)"));
        exec(QStringLiteral("INSERT INTO taxon (inat_id, parent_inat_id, rank, rank_level, name, common_name) VALUES "
                            "(900, 1, 'species', 10, 'Petroica boodang', 'Scarlet Robin'),"
                            "(901, 1, 'species', 10, 'Petroica rosea', 'Rose Robin')"));
    }

    void init()
    {
        exec(QStringLiteral("DELETE FROM capture"));
        auto fake = std::make_unique<FakeTransport>();
        fake->responder = [this](const net::Transport::Request &req, int) {
            if (!req.url.path().endsWith(QLatin1String("/observations")))
                return FakeTransport::httpStatus(404);
            ++m_searches;
            if (m_onSearch)
                m_onSearch();
            if (m_failWith)
                return FakeTransport::httpStatus(m_failWith);
            if (QUrlQuery(req.url).queryItemValue(QStringLiteral("id_above")).toLongLong() >= 3)
                return FakeTransport::ok(R"({"total_results": 3, "results": []})");
            // (http:\/\/: moc takes // in a raw string for a comment.)
            return FakeTransport::ok(R"({"total_results": 3, "results": [
                {"id": 1, "observed_on": "2025-06-14", "taxon": {"id": 900, "name": "Petroica boodang"},
                 "photos": [{"id": 11, "url": "http:\/\/127.0.0.1:9/11/square.jpg"},
                            {"id": 12, "url": "http:\/\/127.0.0.1:9/12/square.jpg"}]},
                {"id": 2, "observed_on": "2025-06-15", "taxon": {"id": 901, "name": "Petroica rosea"},
                 "photos": [{"id": 21, "url": "http:\/\/127.0.0.1:9/21/square.jpg"}]},
                {"id": 3, "observed_on": "2025-06-16",
                 "photos": [{"id": 31, "url": "http:\/\/127.0.0.1:9/31/square.jpg"}]}]})");
        };
        m_app->http().setTransportForTesting(std::move(fake));
        m_app->http().setMinRequestIntervalMs(0);
        m_account = std::make_unique<InatAccountBar>(*m_app);
        m_page = std::make_unique<InatDownloadPage>(*m_app, *m_account);
        m_page->resize(900, 700);
        m_page->show();
    }
    void cleanup()
    {
        m_onSearch = {};
        m_failWith = 0;
        m_page.reset();
        m_account.reset();
    }

    void cardShowsTheSearch()
    {
        QStringList texts;
        QList<int> values;
        auto *bar = m_page->card()->findChild<QProgressBar *>();
        QVERIFY(!bar->isVisible());
        m_onSearch = [&] {
            texts << m_page->card()->text();
            values << (bar->isVisible() ? bar->value() : -1);
            QCOMPARE(m_page->card()->title(), QStringLiteral("Getting your photos from iNaturalist…"));
        };
        startSearch();
        QVERIFY(m_page->isCardShown());   // at once, not only when the first answer comes
        QCOMPARE(m_page->card()->title(), QStringLiteral("Getting your photos from iNaturalist…"));
        QVERIFY(bar->isVisible());
        QCOMPARE(bar->maximum(), 0);      // busy: how many isn't known yet
        QVERIFY(button(QStringLiteral("Stop")));
        QVERIFY(!m_page->runStrip()->isVisible());   // said in one place
        for (QLabel *l : m_page->findChildren<QLabel *>())
            QVERIFY(!l->text().contains(QLatin1String("No photos")));
        QTRY_VERIFY(!m_page->isCardShown());
        QCOMPARE(values, (QList<int>{0, 3}));
        QVERIFY2(texts.last().contains(QLatin1String("<b>3 of 3</b> observations read")), qPrintable(texts.last()));
        QCOMPARE(m_page->runStrip()->text(), QStringLiteral("Found 4 photos."));
    }

    void stoppedAndFailedSearchesSaySo()
    {
        startSearch();
        button(QStringLiteral("Stop"))->click();
        QVERIFY(!button(QStringLiteral("Stopping…"))->isEnabled());
        QTRY_COMPARE(m_page->card()->title(), QStringLiteral("Search stopped"));
        QVERIFY(!m_page->card()->findChild<QProgressBar *>()->isVisible());

        m_failWith = 404;
        startSearch();
        QTRY_COMPARE(m_page->card()->title(), QStringLiteral("The search didn't finish"));

        m_failWith = 0;
        search();   // and it can be done again
        QVERIFY(!m_page->isCardShown());
    }

    void searchSaysWhatsInTheLibrary()
    {
        QVERIFY(checkAgain());
        QVERIFY(!checkAgain()->isVisible());   // nothing to check yet
        addDownloaded(1, 11);
        search();
        QVERIFY(checkAgain()->isVisible());
        QCOMPARE(totals()->text(), QStringLiteral("<b>1</b> already in your library \u00B7 <b>0</b> may be in your "
                                                  "library \u00B7 <b>3</b> new images"));
        QVERIFY(news().startsWith(QLatin1String("Checked at ")));
        QVERIFY(!news().contains(QLatin1String("changed")));
        QVERIFY(photo(11).data(M::AlreadyDownloadedRole).toBool());
        QVERIFY(!photo(12).data(M::LikelyDuplicateRole).toBool());
    }

    void checkAgainAlwaysAnswers()
    {
        search();
        QTest::qWait(20);
        checkAgain()->click();
        QVERIFY2(news().endsWith(QLatin1String("Nothing has changed.")), qPrintable(news()));

        select(11);
        select(21);
        const int searches = m_searches;
        addDownloaded(1, 11);
        checkAgain()->click();
        QVERIFY2(news().contains(QLatin1String("1 photo is now in your library.")), qPrintable(news()));
        QVERIFY(news().contains(QLatin1String("1 species is no longer new to you.")));   // though not matched yet
        QVERIFY(photo(11).data(M::LikelyDuplicateRole).toBool());   // drawn faded
        QCOMPARE(selected(), (QSet<qint64>{11, 21}));
        QCOMPARE(m_searches, searches);   // iNaturalist wasn't asked
    }

    void libraryChangesAreNoticed()
    {
        search();
        QTest::qWait(20);
        QSignalSpy changed(grid()->model(), &QAbstractItemModel::dataChanged);
        addDownloaded(1, 11);
        m_page->libraryChanged();
        addDownloaded(1, 12);
        m_page->libraryChanged();
        QCOMPARE(changed.count(), 0);   // once it settles
        QTRY_VERIFY(news().contains(QLatin1String("2 photos are now in your library.")));

        // A later one with nothing to say leaves that up.
        m_page->libraryChanged();
        QTest::qWait(700);
        QVERIFY(news().contains(QLatin1String("2 photos are now in your library.")));

        // Not on show: when it's next looked at.
        m_page->hide();
        addDownloaded(2, 21);
        m_page->libraryChanged();
        QTest::qWait(700);
        QVERIFY(!photo(21).data(M::AlreadyDownloadedRole).toBool());
        m_page->show();
        QTRY_VERIFY(news().contains(QLatin1String("1 photo is now in your library.")));

        // ...and showing it doesn't make later changes checked at once.
        exec(QStringLiteral("DELETE FROM capture WHERE inat_photo_id = 21"));
        m_page->libraryChanged();
        QTest::qWait(50);
        QVERIFY(photo(21).data(M::AlreadyDownloadedRole).toBool());
        QTRY_VERIFY(news().contains(QLatin1String("1 photo is no longer in your library.")));
    }

    void oneCheckWhenADownloadIsDone()
    {
        search();
        QTest::qWait(20);
        m_page->setChecksHeld(true);
        QVERIFY(!checkAgain()->isEnabled());
        addDownloaded(1, 11);
        m_page->libraryChanged();
        QTest::qWait(700);
        QVERIFY(!photo(11).data(M::AlreadyDownloadedRole).toBool());
        m_page->setChecksHeld(false);
        QVERIFY(checkAgain()->isEnabled());
        QVERIFY(news().contains(QLatin1String("1 photo is now in your library.")));
    }

    void hidesWhatBecomesFaded()
    {
        search();
        QTest::qWait(20);
        for (QAbstractButton *b : m_page->findChildren<QAbstractButton *>())
            if (b->text() == QLatin1String("Hide faded"))
                b->setChecked(true);
        QCOMPARE(grid()->model()->rowCount(), 4);
        select(11);
        select(21);
        addDownloaded(1, 11);
        checkAgain()->click();
        QCOMPARE(grid()->model()->rowCount(), 3);
        QCOMPARE(selected(), QSet<qint64>{21});
    }

    void samePhotoLinksYours()
    {
        const int id = addMaybe();
        search();
        QTest::qWait(20);
        QVERIFY(photo(11).data(M::LikelyDuplicateRole).toBool());
        QVERIFY(photo(12).data(M::LikelyDuplicateRole).toBool());
        select(11);
        auto *match = m_page->findChild<LibraryMatchView *>();
        QVERIFY(match->isVisible());
        QCOMPARE(match->captureId(), id);
        QVERIFY2(match->reasons().startsWith(QLatin1String("Same day")), qPrintable(match->reasons()));

        // A catalogue that can't be changed: nothing happens.
        m_page->setEditGuard([] { return false; });
        button(QStringLiteral("Same Photo"))->click();
        QVERIFY(!photo(11).data(M::AlreadyDownloadedRole).toBool());
        m_page->setEditGuard({});

        QSignalSpy links(m_page.get(), &InatDownloadPage::linksChanged);
        button(QStringLiteral("Same Photo"))->click();
        QCOMPARE(links.count(), 1);
        QVERIFY(photo(11).data(M::AlreadyDownloadedRole).toBool());
        QVERIFY(!photo(12).data(M::LikelyDuplicateRole).toBool());   // yours is the other one
        QVERIFY(news().contains(QLatin1String("Marked as the same photo")));
        QVERIFY(!match->isVisible());
        QCOMPARE(selected(), QSet<qint64>{11});

        button(QStringLiteral("Undo"))->click();
        QCOMPARE(links.count(), 2);
        QVERIFY(!photo(11).data(M::AlreadyDownloadedRole).toBool());
        QVERIFY(match->isVisible());
        QVERIFY(!button(QStringLiteral("Undo")));
    }

    void differentIsRemembered()
    {
        for (int i = 0; i < 20; ++i)   // more than are shown
            addMaybe();
        search();
        QTest::qWait(20);
        select(11);
        select(12);
        QVERIFY(!button(QStringLiteral("Same Photo")));   // one at a time
        button(QStringLiteral("Different"))->click();
        QVERIFY(!photo(11).data(M::LikelyDuplicateRole).toBool());
        QVERIFY(!photo(12).data(M::LikelyDuplicateRole).toBool());
        QVERIFY(news().contains(QLatin1String("2 photos marked as different")));
        checkAgain()->click();
        QVERIFY(!photo(11).data(M::LikelyDuplicateRole).toBool());
        button(QStringLiteral("Undo"))->click();
        QVERIFY(photo(11).data(M::LikelyDuplicateRole).toBool());
        QVERIFY(photo(12).data(M::LikelyDuplicateRole).toBool());
    }

    void warnsBeforeDownloadingAgain()
    {
        addMaybe();
        search();
        QTest::qWait(20);
        QSignalSpy asked(m_page.get(), &InatDownloadPage::downloadRequested);
        const auto download = [&](const QString &press) {
            QString text;
            bool shown = false;
            QTimer::singleShot(0, this, [&] {
                if (auto *dialog = qobject_cast<ConfirmDialog *>(QApplication::activeModalWidget())) {
                    shown = true;
                    if (const QString out = qEnvironmentVariable("SHOT_OUT"); !out.isEmpty())
                        dialog->grab().save(QDir(out).filePath(QStringLiteral("warning.png")));
                    for (QLabel *l : dialog->findChildren<QLabel *>())
                        text += l->text() + QLatin1Char(' ');
                    for (QPushButton *b : dialog->findChildren<QPushButton *>())
                        if (b->text() == press) {
                            b->click();
                            return;
                        }
                    dialog->reject();
                }
            });
            button(QStringLiteral("Download Selected…"))->click();
            QTest::qWait(1);
            return shown ? text : QString();
        };
        select(21);
        QCOMPARE(download({}), QString());   // new: no question
        QCOMPARE(asked.count(), 1);

        select(11);
        select(12);
        QVERIFY(download(QStringLiteral("Cancel")).contains(QLatin1String("2 of these 3 photos may already be in your library.")));
        QCOMPARE(asked.count(), 1);
        download(QStringLiteral("Leave Those Out"));
        QCOMPARE(asked.count(), 2);
        QCOMPARE(asked.last().first().value<QList<inat::ImportItem>>().size(), 1);
        download(QStringLiteral("Download All 3"));
        QCOMPARE(asked.last().first().value<QList<inat::ImportItem>>().size(), 3);

        grid()->clearSelection();
        select(11);
        QVERIFY(download(QStringLiteral("Download Anyway")).contains(QLatin1String("This photo may already be")));
        QCOMPARE(asked.last().first().value<QList<inat::ImportItem>>().size(), 1);
    }

    // SHOT_OUT=<dir>: the tab, light and dark, and with large text.
    void picture()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        const QColor skies[] = {QColor(0x9d, 0xc3, 0xe0), QColor(0x5b, 0x7a, 0x4a), QColor(0xe8, 0xe4, 0xd8),
                                QColor(0x30, 0x34, 0x3c)};
        int i = 0;
        for (int id : {11, 12, 21, 31}) {
            QImage image(id == 12 ? QSize(200, 320) : QSize(320, 213), QImage::Format_RGB32);
            image.fill(skies[i++]);
            const QString path = m_app->photoCache().cacheDir() + QLatin1Char('/');
            for (const char *size : {"square", "small", "medium"}) {
                const QString url = QStringLiteral("http://127.0.0.1:9/%1/%2.jpg").arg(id).arg(QLatin1String(size));
                const QString file = path + shotFile(url);
                QDir().mkpath(QFileInfo(file).absolutePath());
                image.save(file, "JPG");
            }
        }
        addDownloaded(1, 11);
        for (int i = 0; i < 3; ++i) {
            const int id = addMaybe(QStringLiteral("2025-06-14T10:2%1:14").arg(i));
            QImage image(1500, 1000, QImage::Format_RGB32);
            image.fill(QColor(0x5b, 0x7a, 0x4a).lighter(100 + 20 * i));
            const QString file = m_home.filePath(QStringLiteral("mine%1.jpg").arg(i));
            image.save(file, "JPG");
            exec(QStringLiteral("INSERT INTO rendition (capture_id, kind, path, ext) VALUES (%1, 'jpeg', '%2', 'jpg')").arg(id).arg(file));
        }
        ThemeManager::instance().apply(*qApp, {});
        m_onSearch = [&] {
            m_page->grab().save(QDir(out).filePath(QStringLiteral("searching-%1.png").arg(m_searches)));
        };
        search();
        m_onSearch = {};
        const auto shoot = [&](const QString &name, ThemeMode mode, bool large) {
            AppearancePrefs p;
            p.themeMode = mode;
            if (large)
                p.fontScale = 1.25;
            ThemeManager::instance().apply(*qApp, p);
            QTest::qWait(300);
            m_page->grab().save(QDir(out).filePath(name + QStringLiteral(".png")));
        };
        shoot(QStringLiteral("download-light"), ThemeMode::Light, false);
        select(12);
        QTimer::singleShot(900, this, [&] {
            if (QWidget *w = QApplication::activeModalWidget()) {
                w->grab().save(QDir(out).filePath(QStringLiteral("compare-large.png")));
                w->close();
            }
        });
        button(QStringLiteral("View Larger"))->click();
        shoot(QStringLiteral("compare-light"), ThemeMode::Light, false);
        addDownloaded(2, 21);
        checkAgain()->click();
        shoot(QStringLiteral("download-dark"), ThemeMode::Dark, false);
        checkAgain()->click();
        shoot(QStringLiteral("download-large"), ThemeMode::Light, true);
    }

private:
    static QString shotFile(const QString &url);
};

QString TestInatDownloadPage::shotFile(const QString &url)
{
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex());
    return hash.left(2) + QLatin1Char('/') + hash + QStringLiteral(".jpg");
}

QTEST_MAIN(TestInatDownloadPage)
#include "tst_inatdownloadpage.moc"
