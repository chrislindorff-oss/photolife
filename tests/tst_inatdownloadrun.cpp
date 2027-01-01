// Download from iNaturalist from end to end: the window, the files, the
// library and their species. The photos come from file:// addresses.

#include "FakeTransport.h"
#include "TestHome.h"

#include "app/Application.h"
#include "inat/DownloadPlan.h"
#include "net/HttpClient.h"
#include "scan/Exif.h"
#include "ui/InatDownloadDialog.h"
#include "ui/InatDownloadPage.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QImage>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QTimer>
#include <QtTest>

using namespace pl;

class TstInatDownloadRun : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        testhome::use(m_home.path());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        m_app->settings().setGuideShowAtStartup(false);
        for (net::HttpClient *http : {&m_app->http(), &m_app->geocodeHttp()}) {
            auto fake = std::make_unique<FakeTransport>();
            fake->responder = [](const net::Transport::Request &, int) { return FakeTransport::httpStatus(404); };
            http->setTransportForTesting(std::move(fake));
        }
    }
    void cleanupTestCase() { m_app.reset(); }

    void intoALibraryFolder()
    {
        // The library has a folder with a RAW of the name the first will want.
        const QDir lib(m_lib.path());
        QVERIFY(lib.mkdir(QStringLiteral("June")));
        QFile raw(lib.filePath(QStringLiteral("June/14062025.NEF")));
        QVERIFY(raw.open(QIODevice::WriteOnly));
        raw.write("mine");
        raw.close();
        QImage image(60, 40, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        const QString source = QDir(m_home.path()).filePath(QStringLiteral("source.jpg"));
        QVERIFY(image.save(source, "JPG"));

        m_app->settings().setWatchedRoots({m_lib.path()});
        QSqlQuery q(QSqlDatabase::database(m_app->database().connectionName()));
        QVERIFY(q.exec(QStringLiteral("INSERT INTO taxon (inat_id, name, common_name, rank) "
                                      "VALUES (900, 'Petroica boodang', 'Scarlet Robin', 'species')")));

        inat::DownloadChoices choices;
        choices.newFolder = false;
        choices.folder = lib.filePath(QStringLiteral("June"));
        choices.pattern.parts = {{collection::NameToken::DateTaken, {}}};   // says no species
        choices.pattern.dateFormat = QStringLiteral("ddMMyyyy");
        m_app->settings().setInatDownloadChoices(choices);

        MainWindow window(*m_app);
        auto *page = window.findChild<InatDownloadPage *>();
        QVERIFY(page);
        QList<inat::ImportItem> items;
        for (int i = 0; i < 2; ++i) {
            inat::ImportItem item;
            item.observationId = 1;
            item.photoId = 11 + i;
            item.downloadUrl = QUrl::fromLocalFile(source).toString();
            item.observedOn = QStringLiteral("2025-06-14");
            item.observedAt = QDateTime(QDate(2025, 6, 14), QTime(10, 20, 14), QTimeZone::utc());
            item.taxonInatId = 900;
            item.taxonName = QStringLiteral("Petroica boodang");
            item.commonName = QStringLiteral("Scarlet Robin");
            items << item;
        }
        bool asked = false;
        QTimer::singleShot(0, this, [&asked] {
            if (auto *d = qobject_cast<InatDownloadDialog *>(QApplication::activeModalWidget())) {
                asked = true;
                d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
            }
        });
        emit page->downloadRequested(items);
        QVERIFY(asked);

        const auto count = [&](const QString &where) {
            QSqlQuery c(QSqlDatabase::database(m_app->database().connectionName()));
            return c.exec(QStringLiteral("SELECT COUNT(*) FROM capture c WHERE ") + where) && c.next() ? c.value(0).toInt() : -1;
        };
        const QString named = QStringLiteral(
            "c.inat_observation_id = 1 AND c.inat_photo_id IN (11, 12) AND EXISTS (SELECT 1 FROM capture_match m "
            "JOIN taxon t ON t.id = m.taxon_id WHERE m.capture_id = c.id AND m.status = 'confirmed' AND t.inat_id = 900)");
        QTRY_COMPARE_WITH_TIMEOUT(count(named), 2, 15000);
        QCOMPARE(count(QStringLiteral("1 = 1")), 3);   // the RAW is a photo of its own still

        const QDir june(lib.filePath(QStringLiteral("June")));
        QCOMPARE(june.entryList(QDir::Files, QDir::Name),
                 (QStringList{QStringLiteral("14062025 - 2.jpg"), QStringLiteral("14062025 - 3.jpg"), QStringLiteral("14062025.NEF")}));
        QVERIFY(raw.open(QIODevice::ReadOnly));
        QCOMPARE(raw.readAll(), QByteArrayLiteral("mine"));
        QCOMPARE(scan::readJpegExif(june.filePath(QStringLiteral("14062025 - 2.jpg"))).dateTimeOriginal.time(), QTime(10, 20, 14));
        QCOMPARE(m_app->settings().watchedRoots(), QStringList{m_lib.path()});   // not added a second time
        QTest::qWait(100);
    }

private:
    QTemporaryDir m_home;
    QTemporaryDir m_lib;
    std::unique_ptr<Application> m_app;
};

QTEST_MAIN(TstInatDownloadRun)
#include "tst_inatdownloadrun.moc"
