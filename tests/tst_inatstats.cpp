// Your species against your iNaturalist observations, and how many of a
// region's you've photographed. No network: iNaturalist answers from a fake.

#include "FakeTransport.h"
#include "StatsFixture.h"
#include "TestHome.h"

#include "coverage/SpeciesIndex.h"
#include "db/Database.h"
#include "inat/InatPresence.h"
#include "inat/InatStats.h"
#include "inat/PresenceCheck.h"
#include "inat/RegionCounter.h"
#include "net/HttpClient.h"
#include "net/INatClient.h"

#include <QSignalSpy>
#include <QUrlQuery>

using namespace pl;
using namespace pl::inat;
using namespace statsfixture;

class TstInatStats : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_db;
    coverage::SpeciesIndex m_index;
    coverage::LibraryData m_library;
    ObservedSpecies m_observed;

    static QList<qint64> sorted(QList<qint64> ids)
    {
        std::sort(ids.begin(), ids.end());
        return ids;
    }
    // 200 species recorded, 50 of them birds; of those asked about, the
    // Flame Robin and the eastern Scarlet Robin.
    static net::Transport::Reply answer(const net::Transport::Request &req)
    {
        const QUrlQuery q(req.url);
        const QString taxa = q.queryItemValue(QStringLiteral("taxon_id"));
        if (taxa.contains(QLatin1Char(',')))
            return FakeTransport::ok(R"({"total_results": 2, "page": 1, "per_page": 500, "results": [
                {"count": 9, "taxon": {"id": 12936, "name": "Petroica phoenicea", "rank": "species", "rank_level": 10,
                                        "ancestry": "48460/1/2/3/7000"}},
                {"count": 2, "taxon": {"id": 129370, "name": "Petroica boodang boodang", "rank": "subspecies",
                                        "rank_level": 5, "ancestry": "48460/1/2/3/7000/12937"}}]})");
        const int total = taxa.isEmpty() ? 200 : taxa == QLatin1String("3") ? 50 : taxa == QLatin1String("47126") ? 100 : 0;
        return FakeTransport::ok(QStringLiteral(R"({"total_results": %1, "page": 1, "per_page": 1, "results": []})")
                                     .arg(total).toUtf8());
    }
    struct Net
    {
        explicit Net(std::function<net::Transport::Reply(const net::Transport::Request &, int)> respond)
        {
            auto fake = std::make_unique<FakeTransport>();
            fake->responder = std::move(respond);
            transport = fake.get();
            http = std::make_unique<net::HttpClient>(std::move(fake), nullptr);
            http->setMinRequestIntervalMs(0);
            http->setMaxRetries(0);
            client = std::make_unique<net::INatClient>(*http);
        }
        FakeTransport *transport = nullptr;
        std::unique_ptr<net::HttpClient> http;
        std::unique_ptr<net::INatClient> client;
    };

private slots:
    void initTestCase()
    {
        testhome::use();
        m_db = std::make_unique<Database>();
        QVERIFY(m_db->open(QStringLiteral(":memory:")));
        fill(m_db->connectionName());
        fillObservations(m_db->connectionName());
        QVERIFY(m_index.load(m_db->connectionName(), true));
        m_library = coverage::loadLibrary(m_db->connectionName(), m_index, QDate(2027, 1, 2));
        m_observed = loadObserved(m_db->connectionName(), QStringLiteral("someone"), m_index);
        QCOMPARE(m_observed.rows.size(), 6);
        QCOMPARE(m_observed.readAt.toUTC().date(), QDate(2026, 12, 28));
    }

    void splitsPhotosBothAndInat()
    {
        const LibraryVsInat v = compareWithObserved(m_library, m_observed, 0);
        QCOMPARE(v.all.onlyPhotos, (QList<qint64>{kOrchid}));
        QCOMPARE(sorted(v.all.both), (QList<qint64>{kFlame, kScarlet}));
        QCOMPARE(v.all.onlyInat, (QList<qint64>{kFern}));   // from its subspecies, which the catalogue doesn't know
        QCOMPARE(v.all.photographed(), 3);
        QCOMPARE(v.all.observed(), 3);
        QCOMPARE(v.observations.value(kFlame), 2);
        QCOMPARE(v.observationsAboveSpecies, 2);   // the genus, and the unnamed
        QCOMPARE(m_observed.species.value(kFern).name, QStringLiteral("Microsorum pustulatum"));
        // By group: birds both; plants one each way.
        QCOMPARE(v.groups.size(), 2);
        int total = 0;
        for (const SpeciesSplit &g : v.groups)
            total += g.photographed() + int(g.onlyInat.size());
        QCOMPARE(total, 4);
    }

    void aYearCountsItsPhotosAndObservations()
    {
        const LibraryVsInat v = compareWithObserved(m_library, m_observed, 2024);
        QCOMPARE(v.all.both, (QList<qint64>{kFlame}));
        QVERIFY(v.all.onlyPhotos.isEmpty() && v.all.onlyInat.isEmpty());
        QCOMPARE(v.observations.value(kFlame), 1);
    }

    void namesSayWhatTheCatalogueDoesnt()
    {
        QCOMPARE(observedSpeciesId(900, {1, 800}, QStringLiteral("Genus species"), m_index, 0), qint64(900));
        QCOMPARE(observedSpeciesId(900, {1, 800}, QStringLiteral("Genus species below"), m_index, 0), qint64(800));
        QCOMPARE(observedSpeciesId(900, {1, 800}, QStringLiteral("Genus × species"), m_index, 0), qint64(900));
        QCOMPARE(observedSpeciesId(900, {1, 800}, QStringLiteral("Genus"), m_index, 0), qint64(0));
        QCOMPARE(observedSpeciesId(900, {1, 800}, QStringLiteral("Genus species"), m_index, 11), qint64(0));   // a complex
    }

    void countsARegion()
    {
        Net n([](const net::Transport::Request &r, int) { return answer(r); });
        RegionCounter counter(*n.client);
        QSignalSpy done(&counter, &RegionCounter::finished), progress(&counter, &RegionCounter::progress);
        counter.start(7830, QStringLiteral("Victoria"), m_library.species.keys());
        QVERIFY(done.wait(5000));
        const auto c = done.first().first().value<RegionCounts>();
        QCOMPARE(c.recordedIn(3), 50);
        QCOMPARE(c.recorded.value(0), 200);
        QCOMPARE(c.recordedIn(0), 50);   // other: what birds and plants leave
        QCOMPARE(c.found, (QSet<qint64>{kFlame, kScarlet}));   // the subspecies counts for its species
        QCOMPARE(c.asked.size(), 3);
        QCOMPARE(n.transport->received.size(), 12);   // all, ten groups, one batch
        QCOMPARE(progress.last().at(0).toInt(), 12);
        for (const auto &r : std::as_const(n.transport->received)) {
            QCOMPARE(QUrlQuery(r.url).queryItemValue(QStringLiteral("place_id")), QStringLiteral("7830"));
            QVERIFY(!r.url.toString().contains(QLatin1String("someone")));
        }
        // Kept for next time.
        const auto kept = RegionCounts::load(7830);
        QVERIFY(kept);
        QCOMPARE(kept->found, c.found);
        QCOMPARE(kept->recorded, c.recorded);
        QVERIFY(!RegionCounts::load(1));
    }

    void manySpeciesGoInBatches()
    {
        Net n([](const net::Transport::Request &r, int) { return answer(r); });
        RegionCounter counter(*n.client);
        QSignalSpy done(&counter, &RegionCounter::finished);
        QList<qint64> many;
        for (int i = 0; i < 450; ++i)
            many << 500000 + i;
        counter.start(5, QStringLiteral("Somewhere"), many);
        QVERIFY(done.wait(5000));
        QCOMPARE(n.transport->received.size(), 11 + 3);
        QCOMPARE(done.first().first().value<RegionCounts>().asked.size(), 450);
    }

    void stoppedOrFailedKeepsNothing()
    {
        Net failing([](const net::Transport::Request &r, int i) {
            return i < 4 ? answer(r) : FakeTransport::httpStatus(404);
        });
        RegionCounter counter(*failing.client);
        QSignalSpy done(&counter, &RegionCounter::finished), failed(&counter, &RegionCounter::failed);
        counter.start(61, QStringLiteral("Nowhere"), {kFlame});
        QVERIFY(failed.wait(5000));
        QVERIFY(!RegionCounts::load(61));

        Net slow([](const net::Transport::Request &r, int) { return answer(r); });
        RegionCounter stopped(*slow.client);
        QSignalSpy never(&stopped, &RegionCounter::finished);
        stopped.start(62, QStringLiteral("Nowhere"), {kFlame});
        connect(&stopped, &RegionCounter::progress, &stopped, [&stopped](int n) {
            if (n == 2)
                stopped.stop();
        });
        QTRY_VERIFY(!stopped.isRunning());
        QTest::qWait(50);
        QCOMPARE(never.count(), 0);
        QVERIFY(!RegionCounts::load(62));
    }

    // Update reads observations, and leaves the photos' marks alone.
    void readingMarksNoPhotos()
    {
        Net n([](const net::Transport::Request &, int i) {
            return FakeTransport::ok(i > 0 ? QByteArray(R"({"total_results": 1, "results": []})")
                                           : QByteArray(R"({"total_results": 1, "results": [{"id": 900, "observed_on": "2024-06-01",
                "location": "-30.01,140.01", "taxon": {"id": 12936, "name": "Petroica phoenicea", "rank": "species",
                "rank_level": 10, "ancestor_ids": [48460, 1, 2, 3, 7000, 12936]}, "photos": []}]})"));
        });
        PresenceCheck reader(*n.client, m_db->connectionName());
        QSignalSpy done(&reader, &PresenceCheck::finished);
        reader.startReading(QStringLiteral("another"));
        QVERIFY(done.wait(5000));
        const auto r = done.first().first().value<PresenceCheck::Result>();
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.observationsRead, 1);
        QCOMPARE(PresenceStore::cachedCount(m_db->connectionName(), QStringLiteral("another")), 1);
        QSqlQuery q(QSqlDatabase::database(m_db->connectionName()));
        QVERIFY(q.exec(QStringLiteral("SELECT COUNT(*) FROM capture_inat_status")) && q.next());
        QCOMPARE(q.value(0).toInt(), 0);
    }
};

QTEST_MAIN(TstInatStats)
#include "tst_inatstats.moc"
