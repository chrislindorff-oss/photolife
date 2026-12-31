#include <QtTest>

#include <QSqlDatabase>
#include <QTimeZone>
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
    void relatedNames_data();
    void relatedNames();
    void fileNamesCountForPhotosNotMatched();
    void sameMinuteWhateverTheName();
    void timeAsEnteredCounts();
    void twelveHoursApartAtMost();
    void obscuredPlacesAreRough();
    void leavesOutKnownPhotos();
    void bestFirst();
    void speciesNewToTheLibrary();
    void sameAndUndo();
    void differentAndUndo();

private:
    std::unique_ptr<Database> m_db;

    QSqlQuery query() const { return QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false)); }
    void addTaxon(qint64 id, qint64 parent, const QString &rank, const QString &name);
    qint64 localId(qint64 inatId);
    int addCapture(const QString &nameText);
    void place(int captureId, const QString &on, double lat, double lon);
    // A matched photo taken then, at the observations' place.
    int taken(qint64 taxon, const QString &on, double lat = -37.8136, double lon = 144.9631);
    Candidate checked(Candidate c) const
    {
        QList<Candidate> list = {c};
        LibraryPresence::annotate(m_db->connectionName(), list);
        return list.first();
    }
    static void ranked(Candidate &c, const QString &rank, const QString &name, const QList<qint64> &ancestors)
    {
        c.observation.taxonRank = rank;
        c.observation.taxonName = name;
        c.observation.taxonAncestorIds = ancestors;
    }
    static QDateTime at(int hour, int minute, int second = 0)
    {
        return QDateTime(QDate(2025, 1, 10), QTime(hour, minute, second), QTimeZone::utc());
    }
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
        maybe << !c.matches.isEmpty();
    QCOMPARE(maybe, (QList<bool>{true, true, false, false, false, true}));
}

void TestLibraryPresence::exactPhotoIdNeedsNoMatch()
{
    // Downloaded, never matched to a taxon.
    QVERIFY(query().exec(QStringLiteral(
        "INSERT INTO capture (folder_id, base_name, inat_observation_id, inat_photo_id) VALUES (1, 'y', 5, 55)")));
    QList<Candidate> list = {observation(5, 201, QStringLiteral("2025-01-10"), {55, 56})};
    QVERIFY(LibraryPresence::annotate(m_db->connectionName(), list));
    QVERIFY(list.first().matches.isEmpty());
    QCOMPARE(list.first().alreadyDownloadedPhotoIds, QSet<qint64>{55});
    QVERIFY(list.first().inLibrary);   // so the species isn't new either
}

void TestLibraryPresence::summaryAddsUp()
{
    Candidate a = observation(1, 201, {}, {1, 2});
    a.matches = {{1, {LibraryMatch{}}}, {2, {LibraryMatch{}}}};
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
    after.matches.insert(2, {LibraryMatch{}});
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
    QCOMPARE(c.nowNotInLibrary, 1);
    QCOMPARE(c.noLongerMaybe, 1);
    QCOMPARE(c.newAgain, 1);
    QCOMPARE(c.nowInNoTree, 1);
    QCOMPARE(c.nowInLibrary + c.nowMaybe + c.noLongerNew + c.nowInTree, 0);
}

void TestLibraryPresence::failedReadKeepsWhatWasKnown()
{
    Candidate c = observation(1, 201, {}, {1});
    c.presenceChecked = true;
    c.inLibrary = true;
    c.matches.insert(1, {LibraryMatch{}});
    QList<Candidate> list = {c};
    QVERIFY(!LibraryPresence::annotate(QStringLiteral("no such catalogue"), list));
    QVERIFY(list.first().inLibrary);
    QVERIFY(list.first().maybeInLibrary(1));
}

int TestLibraryPresence::taken(qint64 taxon, const QString &on, double lat, double lon)
{
    static int number = 0;   // names are unique within a folder
    const int id = addCapture(QStringLiteral("shot_%1").arg(++number));
    if (taxon > 0)
        match(id, taxon, QStringLiteral("confirmed"));
    place(id, on, lat, lon);
    return id;
}

void TestLibraryPresence::relatedNames_data()
{
    QTest::addColumn<qint64>("mine");
    QTest::addColumn<qint64>("theirs");
    QTest::addColumn<QString>("rank");
    QTest::addColumn<QList<qint64>>("ancestors");
    QTest::addColumn<bool>("found");
    using L = QList<qint64>;
    QTest::newRow("the same") << 101LL << 101LL << "species" << L{1, 100} << true;
    QTest::newRow("a variety there") << 101LL << 102LL << "variety" << L{1, 100, 101} << true;
    QTest::newRow("...one not cached here") << 101LL << 109LL << "variety" << L{1, 100, 101} << true;
    QTest::newRow("the species there") << 102LL << 101LL << "species" << L{1, 100} << true;
    QTest::newRow("two varieties of one species") << 102LL << 109LL << "variety" << L{1, 100, 101} << true;
    QTest::newRow("only a genus there") << 101LL << 100LL << "genus" << L{1} << true;
    QTest::newRow("only a genus here") << 100LL << 101LL << "species" << L{1, 100} << true;
    QTest::newRow("only a family there") << 101LL << 1LL << "family" << L{} << false;
    QTest::newRow("only a family here") << 1LL << 101LL << "species" << L{1, 100} << false;
    QTest::newRow("another species of the genus") << 101LL << 108LL << "species" << L{1, 100} << false;
    QTest::newRow("another genus") << 101LL << 201LL << "species" << L{1, 200} << false;
}

void TestLibraryPresence::relatedNames()
{
    QFETCH(qint64, mine);
    QFETCH(qint64, theirs);
    QFETCH(QString, rank);
    QFETCH(QList<qint64>, ancestors);
    QFETCH(bool, found);
    taken(mine, QStringLiteral("2025-01-10T09:00:00"));
    Candidate c = observation(1, theirs, QStringLiteral("2025-01-10"), {11});
    ranked(c, rank, QStringLiteral("Something else"), ancestors);
    c.observation.timeObserved = at(9, 25);
    c = checked(c);
    QCOMPARE(c.maybeInLibrary(11), found);
    if (found) {
        const LibraryMatch m = c.matches.value(11).first();
        QCOMPARE(m.kind, LibraryMatch::SameSighting);
        QVERIFY2(m.reasons.startsWith(QLatin1String("25 min apart")), qPrintable(m.reasons));
        QCOMPARE(m.reasons.contains(QLatin1String("yours is named")), mine != theirs);
        QVERIFY(m.reasons.endsWith(QLatin1String("0 m apart")));
    }
}

void TestLibraryPresence::fileNamesCountForPhotosNotMatched()
{
    for (const char *name : {"Diuris alba", "Diuris alba var. minor", "Donkey Orchid", "Diuris", "IMG 1234"})
        place(addCapture(QString::fromLatin1(name)), QStringLiteral("2025-01-10T09:00:00"), -37.8136, 144.9631);
    Candidate c = observation(1, 900, QStringLiteral("2025-01-10"), {11});
    ranked(c, QStringLiteral("subspecies"), QStringLiteral("Diuris alba subsp. major"), {});
    c.observation.taxonCommonName = QStringLiteral("Donkey Orchid");
    c.observation.timeObserved = at(10, 0);
    QStringList names;
    for (const LibraryMatch &m : checked(c).matches.value(11))
        names << m.name;
    names.sort();
    QCOMPARE(names, (QStringList{QStringLiteral("Diuris alba"), QStringLiteral("Diuris alba var. minor"),
                                 QStringLiteral("Donkey Orchid")}));
}

void TestLibraryPresence::sameMinuteWhateverTheName()
{
    const int other = taken(201, QStringLiteral("2025-01-10T09:20:14"), -38.5, 145.5);   // far off, too
    const int unnamed = addCapture(QStringLiteral("IMG_0005"));
    place(unnamed, QStringLiteral("2025-01-10T09:20:50"), -37.8136, 144.9631);
    taken(201, QStringLiteral("2025-01-10T09:22:00"));   // two minutes later: another species
    Candidate c = observation(1, 101, QStringLiteral("2025-01-10"), {11});
    ranked(c, QStringLiteral("species"), QStringLiteral("Caladenia carnea"), {1, 100});
    c.observation.timeObserved = at(9, 20);
    const QList<LibraryMatch> found = checked(c).matches.value(11);
    QCOMPARE(found.size(), 2);
    QHash<int, QString> why;
    for (const LibraryMatch &m : found) {
        QCOMPARE(m.kind, LibraryMatch::SameMinute);
        why.insert(m.captureId, m.reasons);
    }
    QVERIFY2(why.value(other).startsWith(QLatin1String("same minute, yours is named Diuris pardina, ")), qPrintable(why.value(other)));
    QVERIFY2(why.value(unnamed).startsWith(QLatin1String("same minute, yours has no name yet")), qPrintable(why.value(unnamed)));
}

void TestLibraryPresence::timeAsEnteredCounts()
{
    taken(201, QStringLiteral("2025-01-10T09:20:14"));
    Candidate c = observation(1, 101, QStringLiteral("2025-01-10"), {11});
    c.observation.timeObserved = at(20, 20, 14);   // shifted into another zone
    QVERIFY(!checked(c).maybeInLibrary(11));
    c.observation.timeEntered = at(9, 20, 14);
    c = checked(c);
    QVERIFY(c.maybeInLibrary(11));
    QCOMPARE(c.matches.value(11).first().observed, at(9, 20, 14));
}

void TestLibraryPresence::twelveHoursApartAtMost()
{
    taken(201, QStringLiteral("2025-01-10T06:00:00"));
    Candidate c = observation(1, 201, QStringLiteral("2025-01-10"), {11});
    c.observation.timeObserved = at(17, 0);
    QVERIFY(checked(c).maybeInLibrary(11));
    c.observation.timeObserved = at(19, 0);
    QVERIFY(!checked(c).maybeInLibrary(11));
    c.observation.timeObserved = {};   // only the day
    c = checked(c);
    QVERIFY(c.maybeInLibrary(11));
    QVERIFY(c.matches.value(11).first().reasons.startsWith(QLatin1String("same day")));
}

void TestLibraryPresence::obscuredPlacesAreRough()
{
    taken(201, QStringLiteral("2025-01-10"), -37.95, 145.05);   // 17 km off
    Candidate c = observation(1, 201, QStringLiteral("2025-01-10"), {11});
    QVERIFY(!checked(c).maybeInLibrary(11));
    c.observation.locationObscured = true;
    QVERIFY(checked(c).maybeInLibrary(11));
    c.observation.latitude = -39;
    QVERIFY(!checked(c).maybeInLibrary(11));
}

void TestLibraryPresence::leavesOutKnownPhotos()
{
    // One is this observation's first photo; one is linked to another sighting.
    const int first = taken(201, QStringLiteral("2025-01-10T09:20:14"));
    const int elsewhere = taken(201, QStringLiteral("2025-01-10T09:20:20"));
    QVERIFY(LibraryPresence::markSame(m_db->connectionName(), 1, 11, first));
    QVERIFY(query().exec(QStringLiteral("UPDATE capture SET inat_observation_id = 7, inat_photo_id = -id WHERE id = %1").arg(elsewhere)));
    Candidate c = observation(1, 201, QStringLiteral("2025-01-10"), {11, 12});
    c.observation.timeObserved = at(9, 20);
    c = checked(c);
    QCOMPARE(c.alreadyDownloadedPhotoIds, QSet<qint64>{11});
    QVERIFY(c.matches.isEmpty());   // so 12 is a new image
}

void TestLibraryPresence::bestFirst()
{
    const int later = taken(201, QStringLiteral("2025-01-10T11:00:00"));
    const int near = taken(201, QStringLiteral("2025-01-10T09:30:00"));
    const int minute = taken(101, QStringLiteral("2025-01-10T09:20:30"));
    const int linked = taken(201, QStringLiteral("2025-01-10T15:00:00"));
    QVERIFY(query().exec(QStringLiteral("UPDATE capture SET inat_observation_id = 1, inat_photo_id = -id WHERE id = %1").arg(linked)));
    Candidate c = observation(1, 201, QStringLiteral("2025-01-10"), {11});
    c.observation.timeObserved = at(9, 20);
    QList<int> order;
    for (const LibraryMatch &m : checked(c).matches.value(11))
        order << m.captureId;
    QCOMPARE(order, (QList<int>{linked, minute, near, later}));
}

void TestLibraryPresence::speciesNewToTheLibrary()
{
    const int id = addCapture(QStringLiteral("x"));
    match(id, 101, QStringLiteral("confirmed"));
    Candidate variety = observation(1, 102, {}, {11});
    ranked(variety, QStringLiteral("variety"), QStringLiteral("Caladenia carnea gigantea"), {1, 100, 101});
    QVERIFY(checked(variety).inLibrary);   // you have the species
    Candidate other = observation(1, 201, {}, {11});
    ranked(other, QStringLiteral("species"), QStringLiteral("Diuris pardina"), {1, 200});
    QVERIFY(!checked(other).inLibrary);
}

void TestLibraryPresence::sameAndUndo()
{
    const QString conn = m_db->connectionName();
    const int id = taken(201, QStringLiteral("2025-01-10T09:20:14"));
    QVERIFY(query().exec(QStringLiteral("UPDATE capture SET inat_observation_id = 1, inat_photo_id = -id WHERE id = %1").arg(id)));
    QVERIFY(query().exec(QStringLiteral("INSERT INTO capture_inat_status (capture_id, status, confidence, decided_by, decided_at) "
                                        "VALUES (%1, 'maybe', 'low', 'check', 'now')").arg(id)));
    Candidate c = observation(1, 201, QStringLiteral("2025-01-10"), {11});
    LibraryPresence::LinkBefore before;
    QVERIFY(LibraryPresence::markSame(conn, 1, 11, id, &before));
    QCOMPARE(checked(c).alreadyDownloadedPhotoIds, QSet<qint64>{11});
    QSqlQuery left = query();
    QVERIFY(left.exec(QStringLiteral("SELECT COUNT(*) FROM capture_inat_status")) && left.next());
    QCOMPARE(left.value(0).toInt(), 0);
    QVERIFY(!LibraryPresence::markSame(conn, 2, 22, id));   // it's that one already
    const int second = taken(201, QStringLiteral("2025-01-10T09:20:20"));
    QVERIFY(!LibraryPresence::markSame(conn, 1, 11, second));   // ...and that one is taken

    QVERIFY(LibraryPresence::undoSame(conn, before));
    c = checked(c);
    QVERIFY(c.alreadyDownloadedPhotoIds.isEmpty());
    QCOMPARE(c.matches.value(11).first().captureId, id);
    QCOMPARE(c.matches.value(11).first().kind, LibraryMatch::Linked);   // as it was
}

void TestLibraryPresence::differentAndUndo()
{
    const QString conn = m_db->connectionName();
    const int id = taken(201, QStringLiteral("2025-01-10T09:20:14"));
    Candidate c = observation(1, 201, QStringLiteral("2025-01-10"), {11, 12});
    c.observation.timeObserved = at(9, 20);
    QVERIFY(LibraryPresence::markDifferent(conn, 11, {id}));
    QVERIFY(LibraryPresence::markDifferent(conn, 11, {id}));   // twice does no harm
    Candidate now = checked(c);
    QVERIFY(!now.maybeInLibrary(11));
    QVERIFY(now.maybeInLibrary(12));   // only that photo
    const int another = taken(201, QStringLiteral("2025-01-10T09:20:40"));
    now = checked(c);
    QCOMPARE(now.matches.value(11).size(), 1);   // one added since may be it
    QCOMPARE(now.matches.value(11).first().captureId, another);
    QVERIFY(LibraryPresence::undoDifferent(conn, 11, {id}));
    QCOMPARE(checked(c).matches.value(11).size(), 2);
}

QTEST_GUILESS_MAIN(TestLibraryPresence)
#include "tst_librarypresence.moc"
