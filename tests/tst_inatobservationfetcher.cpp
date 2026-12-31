#include <QtTest>

#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>

#include "FakeTransport.h"
#include "db/Database.h"
#include "inat/InatObservationFetcher.h"
#include "net/HttpClient.h"
#include "net/INatClient.h"
#include "taxonomy/TaxonomyStore.h"

#include <QUrlQuery>

using namespace pl;
using namespace pl::net;
using namespace pl::taxonomy;
using namespace pl::inat;

class TestInatObservationFetcher : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void paginatesUntilTotalResultsIsReached();
    void fetchErrorFailsTheRun();
    void placeIdIsSentWhenProvidedAndOmittedWhenNot();

private:
    std::unique_ptr<Database> m_db;
    std::unique_ptr<TaxonomyStore> m_store;
    std::unique_ptr<HttpClient> m_http;
    std::unique_ptr<INatClient> m_inat;
    std::unique_ptr<InatObservationFetcher> m_fetcher;

    void wire(std::function<Transport::Reply(const Transport::Request &, int)> responder);
};

void TestInatObservationFetcher::init()
{
    m_db = std::make_unique<Database>();
    QVERIFY(m_db->open(QStringLiteral(":memory:")));
    m_store = std::make_unique<TaxonomyStore>(m_db->connectionName());

    Taxon t;
    t.inatId = 900;
    t.rank = QStringLiteral("species");
    t.name = QStringLiteral("Diuris sp900");
    QVERIFY(m_store->upsertTaxon(t) > 0);

    QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
        .exec(QStringLiteral("INSERT INTO folder (id, path, name, depth) "
                             "VALUES (1, '/lib', 'lib', 0)"));
}

void TestInatObservationFetcher::cleanup()
{
    m_fetcher.reset();
    m_inat.reset();
    m_http.reset();
    m_store.reset();
    m_db.reset();
}

void TestInatObservationFetcher::wire(
    std::function<Transport::Reply(const Transport::Request &, int)> responder)
{
    auto owned = std::make_unique<FakeTransport>();
    owned->responder = std::move(responder);
    m_http = std::make_unique<HttpClient>(std::move(owned), nullptr);
    m_http->setMinRequestIntervalMs(0);
    m_http->setRetryBaseDelayMs(1);
    m_inat = std::make_unique<INatClient>(*m_http);
    m_inat->setBaseUrl(QStringLiteral("https://api.test/v1"));
    m_fetcher = std::make_unique<InatObservationFetcher>(*m_inat);
}

void TestInatObservationFetcher::paginatesUntilTotalResultsIsReached()
{
    wire([](const Transport::Request &req, int call) {
        Q_UNUSED(req);
        const QString id = QString::number(call + 1);
        return FakeTransport::ok(QStringLiteral(R"({"total_results":2,"results":[
            {"id":%1,"observed_on":"2025-01-10","taxon":{"id":900},
             "photos":[{"id":%1,"url":"https://x/%1/square.jpg"}]}
        ]})").arg(id).toUtf8());
    });

    QSignalSpy spy(m_fetcher.get(), &InatObservationFetcher::finished);
    m_fetcher->start(QStringLiteral("someone"), {900});
    QVERIFY(spy.wait(5000));

    QCOMPARE(spy.at(0).at(0).toBool(), true);
    const auto candidates = spy.at(0).at(2).value<QList<Candidate>>();
    QCOMPARE(candidates.size(), 2);   // both pages' results collected
}

void TestInatObservationFetcher::fetchErrorFailsTheRun()
{
    wire([](const Transport::Request &, int) { return FakeTransport::httpStatus(500); });

    QSignalSpy spy(m_fetcher.get(), &InatObservationFetcher::finished);
    m_fetcher->start(QStringLiteral("someone"), {900});
    QVERIFY(spy.wait(5000));

    QCOMPARE(spy.at(0).at(0).toBool(), false);
}

void TestInatObservationFetcher::placeIdIsSentWhenProvidedAndOmittedWhenNot()
{
    QList<QUrl> capturedUrls;
    wire([&capturedUrls](const Transport::Request &req, int) {
        capturedUrls << req.url;
        return FakeTransport::ok(QByteArrayLiteral(R"({"total_results":0,"results":[]})"));
    });

    QSignalSpy spy(m_fetcher.get(), &InatObservationFetcher::finished);
    m_fetcher->start(QStringLiteral("someone"), {900}, 6744);
    QVERIFY(spy.wait(5000));
    QCOMPARE(capturedUrls.size(), 1);
    QCOMPARE(QUrlQuery(capturedUrls.first()).queryItemValue(QStringLiteral("place_id")),
             QStringLiteral("6744"));

    capturedUrls.clear();
    QSignalSpy spy2(m_fetcher.get(), &InatObservationFetcher::finished);
    m_fetcher->start(QStringLiteral("someone"), {900});   // no placeId -> defaults to 0 (worldwide)
    QVERIFY(spy2.wait(5000));
    QCOMPARE(capturedUrls.size(), 1);
    QVERIFY(!QUrlQuery(capturedUrls.first()).hasQueryItem(QStringLiteral("place_id")));
}

QTEST_MAIN(TestInatObservationFetcher)
#include "tst_inatobservationfetcher.moc"
