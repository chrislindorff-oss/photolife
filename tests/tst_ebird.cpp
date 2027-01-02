// eBird: what's asked (the key in a header, nowhere else), what's read from
// its answers, its bird names, and the key box. Every answer here is made up:
// eBird's data isn't ours to publish.

#include "FakeTransport.h"
#include "TestHome.h"

#include "app/Application.h"
#include "db/Database.h"
#include "net/EbirdClient.h"
#include "net/HttpClient.h"
#include "plan/EbirdNames.h"
#include "plan/EbirdSightings.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"
#include "settings/Settings.h"
#include "ui/EbirdKeyBox.h"

#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUrlQuery>
#include <QtTest>

using namespace pl;

namespace {
const QByteArray kNames = R"([
    {"speciesCode": "madeup1", "sciName": "Petroica fictus", "comName": "Made-up Robin", "category": "species"},
    {"speciesCode": "madeup2", "sciName": "Corvus inventus", "comName": "Grey-backed Crow", "category": "species"},
    {"speciesCode": "madeup3", "sciName": "Anas nova", "comName": "New Duck", "category": "species"},
    {"speciesCode": "", "sciName": "Nothing"}])";
}

class TestEbird : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_lib;
    std::unique_ptr<Application> m_app;
    FakeTransport *m_fake = nullptr;
    std::function<net::Transport::Reply(const net::Transport::Request &)> m_answer;

private slots:
    void initTestCase()
    {
        testhome::use();
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        auto fake = std::make_unique<FakeTransport>();
        m_fake = fake.get();
        m_fake->responder = [this](const net::Transport::Request &req, int) { return m_answer(req); };
        m_app->ebirdHttp().setTransportForTesting(std::move(fake));
        m_app->ebirdHttp().setMinRequestIntervalMs(0);
        m_app->ebirdHttp().setRetryBaseDelayMs(1);
    }
    void cleanupTestCase() { m_app.reset(); }

    void readsHotspots()
    {
        const auto spots = net::parseEbirdHotspots(R"([
            {"locId": "L1", "locName": " Small  Pond ", "lat": -37.5, "lng": 144.5, "numSpeciesAllTime": 12},
            {"locId": "L2", "locName": "Big Lake", "lat": -37.6, "lng": 144.6, "numSpeciesAllTime": 200},
            {"locId": "L3", "locName": "No Count", "lat": -37.6, "lng": 144.6},
            {"locId": "../x", "locName": "Bad id", "lat": 1, "lng": 1},
            {"locId": "L4", "locName": "Nowhere"}])");
        QVERIFY(spots);
        QCOMPARE(spots->size(), 3);
        QCOMPARE(spots->at(0).name, QStringLiteral("Big Lake"));   // the most birds first
        QCOMPARE(spots->at(1).name, QStringLiteral("Small Pond"));
        QCOMPARE(spots->at(2).species, 0);
        QVERIFY(!net::parseEbirdHotspots(R"({"errors": []})"));
        QVERIFY(!net::parseEbirdCodes("<html>"));
        QCOMPARE(net::parseEbirdCodes(R"(["a", 3, "b"])")->size(), 2);
        QVERIFY(net::isEbirdLocation(QStringLiteral("L123")));
        for (const char *bad : {"", "L", "123", "L12/3", "L1?x"})
            QVERIFY2(!net::isEbirdLocation(QString::fromLatin1(bad)), bad);
    }

    void asksWithTheKeyInAHeader()
    {
        m_answer = [](const net::Transport::Request &) { return FakeTransport::ok("[]"); };
        m_app->setEbirdApiKey(QStringLiteral("testkey1"));
        m_fake->received.clear();
        bool done = false;
        m_app->ebird().hotspotsNear(-37.56789, 144.51234, 120, [&](net::Outcome<QList<net::EbirdHotspot>> out) {
            QVERIFY(out.ok());
            done = true;
        });
        QTRY_VERIFY(done);
        const net::Transport::Request req = m_fake->received.last();
        QCOMPARE(req.headerName, QByteArray("x-ebirdapitoken"));
        QCOMPARE(req.headerValue, QByteArray("testkey1"));
        QVERIFY(!req.url.toString().contains(QStringLiteral("testkey1")));
        QVERIFY(req.bearerToken.isEmpty());
        const QUrlQuery q(req.url);
        QCOMPARE(q.queryItemValue(QStringLiteral("lat")), QStringLiteral("-37.57"));   // about 1 km
        QCOMPARE(q.queryItemValue(QStringLiteral("lng")), QStringLiteral("144.51"));
        QCOMPARE(q.queryItemValue(QStringLiteral("dist")), QStringLiteral("50"));
    }

    void problemsInWords_data()
    {
        QTest::addColumn<int>("status");
        QTest::addColumn<QString>("says");
        QTest::newRow("refused") << 403 << QStringLiteral("didn't accept the key");
        QTest::newRow("busy") << 429 << QStringLiteral("busy");
        QTest::newRow("gone") << 410 << QStringLiteral("410");
        QTest::newRow("not what's expected") << 200 << QStringLiteral("couldn't be read");
    }
    void problemsInWords()
    {
        QFETCH(int, status);
        QFETCH(QString, says);
        m_app->ebirdHttp().setMaxRetries(0);
        m_answer = [status](const net::Transport::Request &) { return FakeTransport::httpStatus(status, "nonsense"); };
        QString error;
        m_app->ebird().speciesAt(QStringLiteral("L1"), [&](net::Outcome<QStringList> out) { error = out.error; });
        QTRY_VERIFY(!error.isEmpty());
        QVERIFY2(error.contains(says), qPrintable(error));
        QVERIFY(!error.contains(QStringLiteral("testkey1")));
    }

    void namesKeptAndMatched()
    {
        plan::EbirdNames names;
        QVERIFY(!names.load());
        QVERIFY(!plan::EbirdNames::isFresh());
        QVERIFY(!names.take("[]"));
        QVERIFY(!names.take("not json"));
        QVERIFY(names.take(kNames));
        QVERIFY(plan::EbirdNames::isFresh());
        QCOMPARE(names.codeForScientific(QStringLiteral("petroica Fictus")), QStringLiteral("madeup1"));
        QCOMPARE(names.codeForCommon(QStringLiteral("gray backed crow")), QStringLiteral("madeup2"));
        QVERIFY(names.codeForCommon(QString()).isEmpty());
        // A bad answer later leaves the good copy.
        QVERIFY(!names.take("<html>"));
        plan::EbirdNames again;
        QVERIFY(again.load());
        QCOMPARE(again.codeForScientific(QStringLiteral("Anas nova")), QStringLiteral("madeup3"));
    }

    // Photographed birds by each kind of name; a plant sharing one doesn't count.
    void photographedByAnyName()
    {
        for (int i = 1; i <= 4; ++i) {
            QFile f(QDir(m_lib.path()).filePath(QStringLiteral("P_%1.JPG").arg(i)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray::number(i));
        }
        const QString connection = m_app->database().connectionName();
        QVERIFY(scan::CatalogueWriter(connection).sync(scan::FileScanner().scan({m_lib.path()}), {m_lib.path()}).ok());
        auto exec = [&](const QString &sql) {
            QSqlQuery q(QSqlDatabase::database(connection));
            QVERIFY2(q.exec(sql), qPrintable(q.lastError().text()));
        };
        exec(QStringLiteral("INSERT INTO taxon (inat_id, rank, rank_level, name, common_name, ancestry) VALUES "
                            "(11, 'species', 10, 'Petroica fictus', NULL, '48460/1/2/3/9'),"
                            "(12, 'species', 10, 'Corvus other', 'Gray-backed Crow', '48460/1/2/3/9'),"
                            "(13, 'species', 10, 'Plantus duckus', 'New Duck', '48460/47126/9')"));
        plan::EbirdNames names;
        QVERIFY(names.load());
        QVERIFY(plan::photographedEbirdCodes(connection, names).isEmpty());
        exec(QStringLiteral("INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status) "
                            "SELECT c.id, t.id, 'test', 1, 'confirmed' FROM capture c, taxon t WHERE "
                            "(c.base_name = 'P_1' AND t.inat_id = 11) OR (c.base_name = 'P_2' AND t.inat_id = 12) OR "
                            "(c.base_name = 'P_3' AND t.inat_id = 13)"));
        QCOMPARE(plan::photographedEbirdCodes(connection, names),
                 (QSet<QString>{QStringLiteral("madeup1"), QStringLiteral("madeup2")}));
        // By another name kept for it.
        exec(QStringLiteral("INSERT INTO taxon (inat_id, rank, rank_level, name, common_name, ancestry) VALUES "
                            "(14, 'species', 10, 'Anas vetus', 'Old Duck', '48460/1/2/3/9')"));
        exec(QStringLiteral("INSERT INTO taxon_name (taxon_id, name, name_folded, kind) "
                            "SELECT id, 'Anas nova', 'anas nova', 'synonym' FROM taxon WHERE inat_id = 14"));
        exec(QStringLiteral("INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status) "
                            "SELECT c.id, t.id, 'test', 1, 'confirmed' FROM capture c, taxon t "
                            "WHERE c.base_name = 'P_4' AND t.inat_id = 14"));
        QVERIFY(plan::photographedEbirdCodes(connection, names).contains(QStringLiteral("madeup3")));
    }

    void readsAndJoinsReports()
    {
        const auto recent = net::parseEbirdReports(R"([
            {"speciesCode":"madeup1","sciName":"Petroica fictus","locName":"A","lat":-37.5,"lng":144.5,"obsDt":"2027-01-01"},
            {"speciesCode":"sub9","sciName":"Corvus inventus minor","locName":"B","lat":-37.5,"lng":144.5,"howMany":3,"obsDt":"2027-01-02 09:30"},
            {"speciesCode":"x1","sciName":"Corvus sp.","locName":"C","lat":-37.5,"lng":144.5,"obsDt":"2027-01-02 09:30"},
            {"speciesCode":"x2","sciName":"Anas nova x Corvus inventus","locName":"C","lat":-37.5,"lng":144.5,"obsDt":"2027-01-02 09:30"},
            {"speciesCode":"madeup3","sciName":"Anas nova","lat":-37.5,"lng":144.5,"obsDt":"rubbish"},
            {"speciesCode":"madeup3","sciName":"Anas nova","obsDt":"2027-01-02"}])");
        QVERIFY(recent);
        QCOMPARE(recent->size(), 4);
        QCOMPARE(recent->first().count, 3);   // newest first
        QVERIFY(recent->first().timed);
        QVERIFY(!recent->last().timed);
        QCOMPARE(recent->last().count, 0);
        QVERIFY(!net::parseEbirdReports(R"({"errors":[]})"));
        const auto rare = net::parseEbirdReports(R"([
            {"speciesCode":"madeup1","sciName":"Petroica fictus","locName":"D","lat":-37.6,"lng":144.5,"obsDt":"2027-01-02","obsReviewed":true,"obsValid":true},
            {"speciesCode":"madeup1","sciName":"Petroica fictus","locName":"E","lat":-37.6,"lng":144.5,"obsDt":"2026-12-30","obsReviewed":false,"obsValid":false}])");
        plan::EbirdNames names;
        QVERIFY(names.load());
        const auto joined = plan::ebirdSightings(names, *recent, *rare, -37.5, 144.5);
        QCOMPARE(joined.size(), 2);   // not the "sp." or the hybrid
        QCOMPARE(joined.value(QStringLiteral("madeup2")).last.place, QStringLiteral("B"));   // a subspecies: its species
        const plan::EbirdSighting s = joined.value(QStringLiteral("madeup1"));
        QCOMPARE(s.last.place, QStringLiteral("D"));
        QVERIFY(s.rare && s.confirmed);
        QCOMPARE(qRound(s.km), 11);
    }

    void whenItChecksByItself_data()
    {
        QTest::addColumn<int>("from");
        QTest::addColumn<int>("to");
        QTest::addColumn<bool>("checks");
        QTest::newRow("under way") << -2 << 2 << true;
        QTest::newRow("last day") << -5 << 0 << true;
        QTest::newRow("over") << -5 << -1 << false;
        QTest::newRow("in 30 days") << 30 << 33 << true;
        QTest::newRow("in 31 days") << 31 << 33 << false;
    }
    void whenItChecksByItself()
    {
        QFETCH(int, from);
        QFETCH(int, to);
        const QDate today(2027, 1, 2);
        plan::TripPlan trip;
        QVERIFY(!plan::checksEbirdItself(trip, today));
        trip.from = today.addDays(from);
        trip.to = today.addDays(to);
        QTEST(plan::checksEbirdItself(trip, today), "checks");
    }

    // Both ways between iNaturalist's birds and eBird's codes (the taxa and
    // names photographedByAnyName() put in).
    void birdsAndCodes()
    {
        const QString connection = m_app->database().connectionName();
        plan::EbirdNames names;
        QVERIFY(names.load());
        auto bird = [](qint64 id, const QString &name, const QString &common = {}) {
            taxonomy::Taxon t;
            t.inatId = id;
            t.name = name;
            t.commonName = common;
            return t;
        };
        const auto codes = plan::ebirdCodes(connection, names,
                                            {bird(11, QStringLiteral("Petroica fictus")), bird(91, QStringLiteral("Petroica fictus minor")),
                                             bird(12, QStringLiteral("Corvus other"), QStringLiteral("Gray-backed Crow")),
                                             bird(14, QStringLiteral("Anas vetus"), QStringLiteral("Old Duck")),
                                             bird(99, QStringLiteral("Nobody knows"))});
        QCOMPARE(codes, (QHash<qint64, QString>{{11, QStringLiteral("madeup1")}, {91, QStringLiteral("madeup1")},
                                                {12, QStringLiteral("madeup2")}, {14, QStringLiteral("madeup3")}}));
        const auto known = plan::knownBirds(connection, names,
                                            {QStringLiteral("madeup1"), QStringLiteral("madeup3"), QStringLiteral("nope")});
        QCOMPARE(known.size(), 2);
        QCOMPARE(known.value(QStringLiteral("madeup1")).inatId, 11);
        QCOMPARE(known.value(QStringLiteral("madeup3")).inatId, 14);   // not the plant called New Duck
        QCOMPARE(plan::hasBirds(connection, 0), std::optional(true));
        QCOMPARE(plan::hasBirds(connection, 11), std::optional(true));
        QCOMPARE(plan::hasBirds(connection, 13), std::optional(false));
        QVERIFY(!plan::hasBirds(connection, 123456));
    }

    void keyCheckedThenSaved()
    {
        m_app->setEbirdApiKey(QString());
        EbirdKeyBox box(*m_app);
        auto *key = box.findChild<QLineEdit *>(QStringLiteral("ebirdKey"));
        auto *check = box.findChild<QPushButton *>(QStringLiteral("ebirdCheck"));
        auto *remove = box.findChild<QPushButton *>(QStringLiteral("ebirdRemove"));
        auto *message = box.findChild<QLabel *>(QStringLiteral("dialogMessage"));
        QCOMPARE(key->echoMode(), QLineEdit::Password);
        QVERIFY(!check->isEnabled());
        QVERIFY(remove->isHidden());

        // Not a key: eBird isn't asked.
        m_fake->received.clear();
        key->setText(QStringLiteral("https://ebird.org"));
        check->click();
        QVERIFY(message->text().contains(QStringLiteral("doesn't look like")));
        QVERIFY(m_fake->received.isEmpty());

        // With hyphens, and what's copied along with it.
        QCOMPARE(net::EbirdClient::tidyKey(QStringLiteral(" X-eBirdApiToken: \"made-up0-key_1\"\u200b\n")), QStringLiteral("made-up0-key_1"));
        QVERIFY(net::EbirdClient::looksLikeKey(QStringLiteral("0made0up-0000-1111-2222-notarealkey0")));
        QVERIFY(!net::EbirdClient::looksLikeKey(QStringLiteral("k\u00e9y")));

        // Refused: not saved.
        m_answer = [](const net::Transport::Request &) { return FakeTransport::httpStatus(403); };
        key->setText(QStringLiteral("  wrongkey "));
        check->click();
        QVERIFY(!check->isEnabled());
        QTRY_VERIFY(message->text().contains(QStringLiteral("hasn't been saved")));
        QCOMPARE(m_fake->received.last().headerValue, QByteArray("wrongkey"));
        QVERIFY(m_app->settings().ebirdApiKey().isEmpty());
        QVERIFY(!m_app->ebird().hasApiKey());

        // Taken: saved, and out of the box.
        m_answer = [](const net::Transport::Request &) { return FakeTransport::ok("{}"); };
        QSignalSpy saved(&box, &EbirdKeyBox::saved);
        key->setText(QStringLiteral("goodkey9"));
        check->click();
        QTRY_COMPARE(saved.size(), 1);
        QCOMPARE(m_app->settings().ebirdApiKey(), QStringLiteral("goodkey9"));
        QVERIFY(m_app->ebird().hasApiKey());
        QVERIFY(key->text().isEmpty());
        QVERIFY(!remove->isHidden());
        QVERIFY(m_app->settings().secretKeys().contains(QStringLiteral("ebird/apiKey")));   // to the keychain
        remove->click();
        QVERIFY(m_app->settings().ebirdApiKey().isEmpty());
        QVERIFY(!m_app->ebird().hasApiKey());
        // What's asked and agreed to.
        bool terms = false;
        for (const QLabel *l : box.findChildren<QLabel *>())
            terms = terms || (l->text().contains(QLatin1String(net::kEbirdDataTermsUrl))
                              && l->text().contains(QStringLiteral("non-commercial")) && l->openExternalLinks());
        QVERIFY(terms);
    }
};

QTEST_MAIN(TestEbird)
#include "tst_ebird.moc"
