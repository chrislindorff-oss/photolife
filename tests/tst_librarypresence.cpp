#include <QtTest>

#include <QSqlDatabase>
#include <QSqlQuery>

#include "db/Database.h"
#include "inat/LibraryPresence.h"
#include "taxonomy/TaxonomyStore.h"

using namespace pl;
using namespace pl::inat;

class TestLibraryPresence : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void treeMembershipIsExact();
    void matchedTaxonAndItsAncestorsAreInLibrary();
    void unmatchedFilenameCountsByScientificOrCommonName();
    void pendingAndRejectedMatchesDontCount();
    void annotateFillsCandidates();
    void samePlaceAndDayMayBeInLibrary();
    void exactPhotoIdNeedsNoMatch();
    void summaryAddsUp();
    void changesBetweenChecks();
    void failedReadKeepsWhatWasKnown();

private:
    std::unique_ptr<Database> m_db;

    QSqlQuery query() const { return QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false)); }
    void addTaxon(qint64 id, qint64 parent, const QString &rank, const QString &name);
    qint64 localId(qint64 inatId);
    int addCapture(const QString &nameText);
    void place(int captureId, const QString &on, double lat, double lon);
    static Candidate observation(qint64 id, qint64 taxon, const QString &on, const QList<qint64> &photos);
    void match(int captureId, qint64 inatId, const QString &status);
};

void TestLibraryPresence::init()
{
    m_db = std::make_unique<Database>();
    QVERIFY(m_db->open(QStringLiteral(":memory:")));
    QVERIFY(query().exec(QStringLiteral(
        "INSERT INTO folder (id, path, name, depth) VALUES (1, '/lib', 'lib', 0)")));

    addTaxon(1, 0, QStringLiteral("family"), QStringLiteral("Orchidaceae"));
    addTaxon(100, 1, QStringLiteral("genus"), QStringLiteral("Caladenia"));
    addTaxon(101, 100, QStringLiteral("species"), QStringLiteral("Caladenia carnea"));
    addTaxon(102, 101, QStringLiteral("variety"), QStringLiteral("Caladenia carnea gigantea"));
    addTaxon(200, 1, QStringLiteral("genus"), QStringLiteral("Diuris"));
    addTaxon(201, 200, QStringLiteral("species"), QStringLiteral("Diuris pardina"));

    taxonomy::TaxonomyStore store(m_db->connectionName());
    const int pid = store.ensureProject(QStringLiteral("Orchids"), 1, std::nullopt,
                                        QStringLiteral("inat"));
    QVERIFY(store.addProjectTaxon(pid, 201, true, false));
}

void TestLibraryPresence::cleanup()
{
    m_db.reset();
}

void TestLibraryPresence::addTaxon(qint64 id, qint64 parent, const QString &rank,
                                   const QString &name)
{
    taxonomy::TaxonomyStore store(m_db->connectionName());
    taxonomy::Taxon t;
    t.inatId = id;
    if (parent > 0)
        t.parentInatId = parent;
    t.rank = rank;
    t.name = name;
    store.upsertTaxon(t);
}

qint64 TestLibraryPresence::localId(qint64 inatId)
{
    QSqlQuery q = query();
    q.prepare(QStringLiteral("SELECT id FROM taxon WHERE inat_id = ?"));
    q.addBindValue(inatId);
    q.exec();
    q.next();
    return q.value(0).toLongLong();
}

int TestLibraryPresence::addCapture(const QString &nameText)
{
    QSqlQuery q = query();
    q.prepare(QStringLiteral(
        "INSERT INTO capture (folder_id, base_name, name_text) VALUES (1, ?, ?)"));
    q.addBindValue(nameText);
    q.addBindValue(nameText);
    q.exec();
    return q.lastInsertId().toInt();
}

void TestLibraryPresence::match(int captureId, qint64 inatId, const QString &status)
{
    QSqlQuery q = query();
    q.prepare(QStringLiteral(
        "INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status) "
        "VALUES (?, ?, 'file', 0.95, ?)"));
    q.addBindValue(captureId);
    q.addBindValue(localId(inatId));
    q.addBindValue(status);
    QVERIFY(q.exec());
}

void TestLibraryPresence::treeMembershipIsExact()
{
    LibraryPresence p(m_db->connectionName());
    p.load();
    QVERIFY(p.inAnyTree(201));
    QVERIFY(!p.inAnyTree(101));
    QVERIFY(!p.inAnyTree(999));   // not even in the taxonomy cache
}

void TestLibraryPresence::matchedTaxonAndItsAncestorsAreInLibrary()
{
    match(addCapture(QStringLiteral("Caladenia carnea gigantea")), 102, QStringLiteral("confirmed"));

    LibraryPresence p(m_db->connectionName());
    p.load();
    QVERIFY(p.inLibrary(102, {}, {}));   // the variety itself
    QVERIFY(p.inLibrary(101, {}, {}));   // its species
    QVERIFY(p.inLibrary(100, {}, {}));   // and genus
    QVERIFY(!p.inLibrary(201, {}, {}));  // an unrelated species
}

void TestLibraryPresence::unmatchedFilenameCountsByScientificOrCommonName()
{
    addCapture(QStringLiteral("Diuris pardina"));
    addCapture(QStringLiteral("Pacific Black Duck"));

    LibraryPresence p(m_db->connectionName());
    p.load();
    QVERIFY(p.inLibrary(201, QStringLiteral("Diuris pardina"), {}));
    QVERIFY(p.inLibrary(555, QStringLiteral("Anas superciliosa"),
                        QStringLiteral("Pacific Black Duck")));
    QVERIFY(!p.inLibrary(556, QStringLiteral("Anas gracilis"), QStringLiteral("Grey Teal")));
}

void TestLibraryPresence::pendingAndRejectedMatchesDontCount()
{
    match(addCapture(QStringLiteral("mystery orchid")), 101, QStringLiteral("pending"));
    match(addCapture(QStringLiteral("another")), 201, QStringLiteral("rejected"));

    LibraryPresence p(m_db->connectionName());
    p.load();
    QVERIFY(!p.inLibrary(101, {}, {}));
    QVERIFY(!p.inLibrary(201, {}, {}));
}

void TestLibraryPresence::annotateFillsCandidates()
{
    match(addCapture(QStringLiteral("Caladenia carnea")), 101, QStringLiteral("auto"));

    Candidate have;
    have.observation.taxonInatId = 101;
    have.observation.taxonName = QStringLiteral("Caladenia carnea");
    Candidate fresh;
    fresh.observation.taxonInatId = 201;
    fresh.observation.taxonName = QStringLiteral("Diuris pardina");
    QList<Candidate> list = {have, fresh};

    LibraryPresence::annotate(m_db->connectionName(), list);
    QVERIFY(list[0].presenceChecked);
    QVERIFY(list[0].inLibrary);
    QVERIFY(!list[0].inAnyTree);
    QVERIFY(!list[1].inLibrary);
    QVERIFY(list[1].inAnyTree);
}

void TestLibraryPresence::place(int captureId, const QString &on, double lat, double lon)
{
    QSqlQuery q = query();
    q.prepare(QStringLiteral("UPDATE capture SET captured_on = ?, latitude = ?, longitude = ? WHERE id = ?"));
    q.addBindValue(on);
    q.addBindValue(lat);
    q.addBindValue(lon);
    q.addBindValue(captureId);
    QVERIFY(q.exec());
}

Candidate TestLibraryPresence::observation(qint64 id, qint64 taxon, const QString &on, const QList<qint64> &photos)
{
    Candidate c;
    c.observation.id = id;
    c.observation.taxonInatId = taxon;
    c.observation.observedOn = on;
    c.observation.latitude = -37.8136;
    c.observation.longitude = 144.9631;
    for (qint64 p : photos) {
        taxonomy::ObservationPhoto photo;
        photo.id = p;
        c.observation.photos.append(photo);
    }
    return c;
}

void TestLibraryPresence::samePlaceAndDayMayBeInLibrary()
{
    const int id = addCapture(QStringLiteral("x"));
    match(id, 201, QStringLiteral("confirmed"));
    place(id, QStringLiteral("2025-01-10 09:00:00"), -37.8136, 144.9631);

    QList<Candidate> list = {observation(1, 201, QStringLiteral("2025-01-10"), {11}),
                             observation(2, 201, QStringLiteral("2025-01-11"), {12}),   // a day off
                             observation(3, 201, QStringLiteral("2025-01-13"), {13}),   // three
                             observation(4, 101, QStringLiteral("2025-01-10"), {14}),   // another species
                             observation(5, 201, QStringLiteral("2025-01-10"), {15}),   // 11 km off
                             observation(6, 201, QStringLiteral("2025-01-10"), {16})};  // no location
    list[4].observation.latitude = -37.9136;
    list[5].observation.latitude.reset();
    list[5].observation.longitude.reset();
    QVERIFY(LibraryPresence::annotate(m_db->connectionName(), list));
    QList<bool> maybe;
    for (const Candidate &c : list)
        maybe << c.likelyDuplicate;
    QCOMPARE(maybe, (QList<bool>{true, true, false, false, false, true}));
}

void TestLibraryPresence::exactPhotoIdNeedsNoMatch()
{
    // Downloaded, never matched to a taxon.
    QVERIFY(query().exec(QStringLiteral(
        "INSERT INTO capture (folder_id, base_name, inat_observation_id, inat_photo_id) VALUES (1, 'y', 5, 55)")));
    QList<Candidate> list = {observation(5, 201, QStringLiteral("2025-01-10"), {55, 56})};
    QVERIFY(LibraryPresence::annotate(m_db->connectionName(), list));
    QVERIFY(!list.first().likelyDuplicate);
    QCOMPARE(list.first().alreadyDownloadedPhotoIds, QSet<qint64>{55});
    QVERIFY(list.first().inLibrary);   // so the species isn't new either
}

void TestLibraryPresence::summaryAddsUp()
{
    Candidate a = observation(1, 201, {}, {1, 2});
    a.likelyDuplicate = true;
    a.alreadyDownloadedPhotoIds = {1};   // known, so not also "may be"
    a.inLibrary = true;
    const Candidate b = observation(2, 101, {}, {3});
    const Candidate unidentified = observation(3, 0, {}, {4});
    const PresenceSummary s = summarise({a, b, unidentified});
    QCOMPARE(s.inLibrary, QSet<qint64>{1});
    QCOMPARE(s.maybeInLibrary, QSet<qint64>{2});
    QCOMPARE(s.notInLibrary, (QSet<qint64>{3, 4}));
    QCOMPARE(s.taxa, (QSet<qint64>{101, 201}));
    QCOMPARE(s.newTaxa, QSet<qint64>{101});
    QCOMPARE(s.noTreeTaxa, (QSet<qint64>{101, 201}));
}

void TestLibraryPresence::changesBetweenChecks()
{
    const Candidate before = observation(1, 201, {}, {1, 2});
    QVERIFY(!changesBetween(summarise({before}), summarise({before})).any());

    Candidate after = before;
    after.alreadyDownloadedPhotoIds = {1};
    after.likelyDuplicate = true;
    after.inLibrary = true;
    after.inAnyTree = true;
    PresenceChanges c = changesBetween(summarise({before}), summarise({after}));
    QVERIFY(c.any());
    QCOMPARE(c.nowInLibrary, 1);
    QCOMPARE(c.nowMaybe, 1);
    QCOMPARE(c.nowNotInLibrary, 0);
    QCOMPARE(c.noLongerNew, 1);
    QCOMPARE(c.nowInTree, 1);

    c = changesBetween(summarise({after}), summarise({before}));
    QCOMPARE(c.nowNotInLibrary, 2);
    QCOMPARE(c.newAgain, 1);
    QCOMPARE(c.nowInNoTree, 1);
    QCOMPARE(c.nowInLibrary + c.nowMaybe + c.noLongerNew + c.nowInTree, 0);
}

void TestLibraryPresence::failedReadKeepsWhatWasKnown()
{
    Candidate c = observation(1, 201, {}, {1});
    c.presenceChecked = true;
    c.inLibrary = true;
    c.likelyDuplicate = true;
    QList<Candidate> list = {c};
    QVERIFY(!LibraryPresence::annotate(QStringLiteral("no such catalogue"), list));
    QVERIFY(list.first().inLibrary);
    QVERIFY(list.first().likelyDuplicate);
}

QTEST_GUILESS_MAIN(TestLibraryPresence)
#include "tst_librarypresence.moc"
