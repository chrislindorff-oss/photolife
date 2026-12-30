#include <QtTest>

#include "catalogue/DuplicateFinder.h"

#include <QSignalSpy>
#include <QSqlError>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QFile>
#include <QTemporaryDir>

#include "catalogue/RejectStore.h"
#include "util/TaxonNames.h"
#include "db/Database.h"
#include "model/CaptureListModel.h"
#include "taxonomy/TaxonomyStore.h"
#include "taxonomy/TaxonomyTypes.h"
#include "thumb/ThumbnailCache.h"

using namespace pl;
using namespace pl::model;

// Focus: the taxon-scope filter, and its interaction with the project scope.
// A reference tree shows ancestor nodes (up to a synthetic "Life" root) purely
// for structure; selecting one must not pull in other trees' photos that share
// that ancestor in the global taxon cache.
class TestCaptureListModel : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void taxonScopeAloneSpansEveryTreeSharingTheAncestor();
    void projectScopeConfinesTaxonScopeToTheActiveTree();
    void projectScopeAloneConfinesToTheActiveTree();
    void setScopeCoalescesIntoOneReload();
    void rapidSetScopeCallsOnlyApplyTheLatest();
    void taxonSetScopeMatchesExactIdsNotASubtreeWalk();
    void taxonSetScopeCombinesWithProjectScope();
    void taxonSetScopeAndTaxonScopeAreMutuallyExclusive();
    void captionLocalityShownOnlyWhenEnabledAndCached();
    void applyGpsPatchesRowInPlaceWithoutReset();
    void gpsFilterKeepsOnlyPhotosWithOrWithoutALocation();
    void todoFilterShowsPhotosNeedingAnyOfTheTicked();
    void areaFilterKeepsPhotosInsideTheBox();
    void photoFilterKeepsPhotosTakenThenAndThere();
    void confirmedOrAutoStatusFilterIncludesBothStatuses();
    void searchMatchesEveryWordAnywhere();
    void duplicatesAreFilesWithTheSameContent();
    void sortsByDateOrSpecies();
    void changingTheSortKeepsTheSelection();
    void fileMissingWhenNoneOfItsFilesIsThere();
    void todoMissingShowsPhotosWhoseFilesAreGone();
    void rejectsShowOnlyWithTheRejectedFilter();
    void taxonCaptionHasBothNames();

private:
    std::unique_ptr<QTemporaryDir> m_dbDir;
    std::unique_ptr<Database> m_db;
    std::unique_ptr<QTemporaryDir> m_thumbDir;
    std::unique_ptr<thumb::ThumbnailCache> m_thumbs;
    int m_birdProject = 0;

    void seed();
    int addCaptureMatchedTo(const QString &baseName, qint64 taxonInatId);
    int addAutoMatchedCapture(const QString &baseName, qint64 taxonInatId);
    QStringList names(CaptureListModel &m) const;
    // Five photos for the sorts: two crows (dated) and one undated, an orchid
    // with a common name, and an unnamed photo. Returns base names by id.
    QHash<int, QString> seedForSort();
    static QStringList order(CaptureListModel &m, const QHash<int, QString> &byId);
};

void TestCaptureListModel::init()
{
    m_dbDir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_dbDir->isValid());
    m_db = std::make_unique<Database>();
    QVERIFY2(m_db->open(m_dbDir->filePath(QStringLiteral("catalogue.sqlite"))),
             qPrintable(m_db->error()));
    m_thumbDir = std::make_unique<QTemporaryDir>();
    m_thumbs = std::make_unique<thumb::ThumbnailCache>(m_thumbDir->path());
    seed();
}

void TestCaptureListModel::cleanup()
{
    m_thumbs.reset();
    m_thumbDir.reset();
    m_db.reset();
    m_dbDir.reset();
}

void TestCaptureListModel::seed()
{
    taxonomy::TaxonomyStore store(m_db->connectionName());
    auto add = [&](qint64 id, qint64 parent, const QString &rank, const QString &name) {
        taxonomy::Taxon t;
        t.inatId = id;
        if (parent > 0)
            t.parentInatId = parent;
        t.rank = rank;
        t.name = name;
        QVERIFY(store.upsertTaxon(t) > 0);
    };
    // Shared synthetic root, then two unrelated branches.
    add(48460, 0, QStringLiteral("stateofmatter"), QStringLiteral("Life"));
    add(3, 48460, QStringLiteral("class"), QStringLiteral("Aves"));
    add(900, 3, QStringLiteral("genus"), QStringLiteral("Corvus"));
    add(901, 900, QStringLiteral("species"), QStringLiteral("Corvus mellori"));
    add(47126, 48460, QStringLiteral("phylum"), QStringLiteral("Tracheophyta"));
    add(101, 47126, QStringLiteral("species"), QStringLiteral("Caladenia carnea"));

    // The bird tree carries the "Life" ancestor stub, but not the plant taxa.
    m_birdProject = store.ensureProject(QStringLiteral("Birds"), 3, std::nullopt,
                                        QStringLiteral("inat"));
    for (qint64 id : {qint64(48460), qint64(3), qint64(900), qint64(901)})
        QVERIFY(store.addProjectTaxon(m_birdProject, id, false, false));

    QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
        .exec(QStringLiteral("INSERT INTO folder (id, path, name, depth) "
                             "VALUES (1, '/lib', 'lib', 0)"));

    addCaptureMatchedTo(QStringLiteral("crow"), 901);      // in the bird tree
    addCaptureMatchedTo(QStringLiteral("orchid"), 101);    // shares only "Life"
}

int TestCaptureListModel::addCaptureMatchedTo(const QString &baseName, qint64 taxonInatId)
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    QSqlQuery cap(db);
    cap.prepare(QStringLiteral("INSERT INTO capture (folder_id, base_name) VALUES (1, ?)"));
    cap.addBindValue(baseName);
    cap.exec();
    const int captureId = cap.lastInsertId().toInt();

    QSqlQuery ren(db);
    ren.prepare(QStringLiteral(
        "INSERT INTO rendition (capture_id, path, kind, ext) VALUES (?, ?, 'jpeg', 'jpg')"));
    ren.addBindValue(captureId);
    ren.addBindValue(QStringLiteral("/lib/%1.jpg").arg(baseName));
    ren.exec();

    QSqlQuery m(db);
    m.prepare(QStringLiteral(
        "INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status, decided_by) "
        "VALUES (?, (SELECT id FROM taxon WHERE inat_id = ?), 'manual', 1.0, 'confirmed', 'user')"));
    m.addBindValue(captureId);
    m.addBindValue(taxonInatId);
    m.exec();
    return captureId;
}

int TestCaptureListModel::addAutoMatchedCapture(const QString &baseName, qint64 taxonInatId)
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    QSqlQuery cap(db);
    cap.prepare(QStringLiteral("INSERT INTO capture (folder_id, base_name) VALUES (1, ?)"));
    cap.addBindValue(baseName);
    cap.exec();
    const int captureId = cap.lastInsertId().toInt();

    QSqlQuery ren(db);
    ren.prepare(QStringLiteral(
        "INSERT INTO rendition (capture_id, path, kind, ext) VALUES (?, ?, 'jpeg', 'jpg')"));
    ren.addBindValue(captureId);
    ren.addBindValue(QStringLiteral("/lib/%1.jpg").arg(baseName));
    ren.exec();

    QSqlQuery m(db);
    m.prepare(QStringLiteral(
        "INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status, decided_by) "
        "VALUES (?, (SELECT id FROM taxon WHERE inat_id = ?), 'folder+file', 0.95, 'auto', "
        "'engine')"));
    m.addBindValue(captureId);
    m.addBindValue(taxonInatId);
    m.exec();
    return captureId;
}

QStringList TestCaptureListModel::names(CaptureListModel &m) const
{
    QStringList out;
    for (int r = 0; r < m.rowCount(); ++r)
        out << m.index(r, 0).data(CaptureListModel::MatchedNameRole).toString();
    out.sort();
    return out;
}

void TestCaptureListModel::searchMatchesEveryWordAnywhere()
{
    QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
        .exec(QStringLiteral("UPDATE capture SET captured_on = '2025-10-18T09:30:00' WHERE base_name = 'orchid'"));
    QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
        .exec(QStringLiteral("UPDATE taxon SET common_name = 'Pink Fingers' WHERE inat_id = 101"));
    CaptureListModel model(*m_db, *m_thumbs, this);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    auto search = [&](const QString &text) {
        spy.clear();
        model.setSearch(text);
        if (spy.isEmpty())
            spy.wait(2000);
        return names(model);
    };
    const QStringList both{QStringLiteral("Caladenia carnea"), QStringLiteral("Corvus mellori")};
    QCOMPARE(search(QStringLiteral("caladenia")), QStringList{QStringLiteral("Caladenia carnea")});   // scientific name
    QCOMPARE(search(QStringLiteral("PINK")), QStringList{QStringLiteral("Caladenia carnea")});      // common name, any case
    QCOMPARE(search(QStringLiteral("crow")), QStringList{QStringLiteral("Corvus mellori")});        // file name
    QCOMPARE(search(QStringLiteral("2025-10")), QStringList{QStringLiteral("Caladenia carnea")});   // date
    QCOMPARE(search(QStringLiteral("/lib")), both);                                                 // folder
    QCOMPARE(search(QStringLiteral("pink 2025")), QStringList{QStringLiteral("Caladenia carnea")}); // every word
    QVERIFY(search(QStringLiteral("pink corvus")).isEmpty());
    QVERIFY(search(QStringLiteral("100%")).isEmpty());   // % is just a character
    QCOMPARE(search(QString()), both);                    // no search
    // Combines with a scope: the bird tree has no orchid.
    spy.clear();
    model.setProjectScope(m_birdProject);
    spy.wait(2000);
    QVERIFY(search(QStringLiteral("caladenia")).isEmpty());

    QStringList binds;
    QVERIFY(CaptureListModel::searchClause(QStringLiteral("  "), &binds).isEmpty());
    const QString clause = CaptureListModel::searchClause(QStringLiteral("a_b"), &binds);
    QVERIFY(clause.contains(QStringLiteral("ESCAPE")));
    QCOMPARE(binds.first(), QStringLiteral("%a\\_b%"));
}

void TestCaptureListModel::duplicatesAreFilesWithTheSameContent()
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    QVERIFY(catalogue::findDuplicates(m_db->connectionName()).isEmpty());
    auto addFile = [&](int captureId, const QString &path, const QString &hash, qint64 size) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("INSERT INTO rendition (capture_id, path, kind, ext, content_hash, file_size) "
                                 "VALUES (?, ?, 'jpeg', 'jpg', ?, ?)"));
        q.addBindValue(captureId);
        q.addBindValue(path);
        q.addBindValue(hash);
        q.addBindValue(size);
        QVERIFY2(q.exec(), qPrintable(q.lastError().text()));
    };
    const int a = addCaptureMatchedTo(QStringLiteral("a"), 901);
    const int b = addCaptureMatchedTo(QStringLiteral("b"), 901);
    addFile(a, QStringLiteral("/lib/one/small.jpg"), QStringLiteral("h1"), 100);
    addFile(b, QStringLiteral("/lib/two/small.jpg"), QStringLiteral("h1"), 100);
    addFile(a, QStringLiteral("/lib/one/big.jpg"), QStringLiteral("h2"), 5000);
    addFile(b, QStringLiteral("/lib/two/big copy.jpg"), QStringLiteral("h2"), 5000);
    addFile(b, QStringLiteral("/lib/three/big.jpg"), QStringLiteral("h2"), 5000);
    addFile(a, QStringLiteral("/lib/one/only.jpg"), QStringLiteral("h3"), 700);
    const auto everywhere = [](const QString &) { return true; };
    const QList<catalogue::DuplicateGroup> groups = catalogue::findDuplicates(m_db->connectionName(), nullptr, everywhere);
    QCOMPARE(groups.size(), 2);
    QCOMPARE(groups.at(0).contentHash, QStringLiteral("h2"));   // the most to free, first
    QCOMPARE(groups.at(0).paths.size(), 3);
    QCOMPARE(groups.at(0).spareBytes(), qint64(10000));
    QCOMPARE(groups.at(1).paths, (QStringList{QStringLiteral("/lib/one/small.jpg"), QStringLiteral("/lib/two/small.jpg")}));
    QCOMPARE(groups.at(1).captureIds, (QList<int>{a, b}));
    // Copies no longer on disk aren't duplicates: one of big.jpg's three is gone,
    // and small.jpg's other copy, so small.jpg has none left.
    int stale = -1;
    const QList<catalogue::DuplicateGroup> onDisk = catalogue::findDuplicates(
        m_db->connectionName(), nullptr,
        [](const QString &path) { return path != QLatin1String("/lib/three/big.jpg") && path != QLatin1String("/lib/two/small.jpg"); },
        &stale);
    QCOMPARE(stale, 2);
    QCOMPARE(onDisk.size(), 1);
    QCOMPARE(onDisk.first().paths.size(), 2);
    // And by default it's the disk that says: none of these made-up paths exist.
    QVERIFY(catalogue::findDuplicates(m_db->connectionName()).isEmpty());
}

void TestCaptureListModel::taxonScopeAloneSpansEveryTreeSharingTheAncestor()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    model.setTaxonScope(48460);   // "Life" — no project scope
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model),
             (QStringList{QStringLiteral("Caladenia carnea"), QStringLiteral("Corvus mellori")}));
}

void TestCaptureListModel::projectScopeConfinesTaxonScopeToTheActiveTree()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    model.setProjectScope(m_birdProject);
    QVERIFY(spy.wait(2000));

    spy.clear();
    model.setTaxonScope(48460);   // selecting the "Life" stub in the bird tree
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));

    spy.clear();
    model.setTaxonScope(900);     // selecting the genus
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));

    spy.clear();
    model.setTaxonScope(101);     // a taxon not in this tree at all
    QVERIFY(spy.wait(2000));
    QCOMPARE(model.rowCount(), 0);
}

void TestCaptureListModel::projectScopeAloneConfinesToTheActiveTree()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    QCOMPARE(model.rowCount(), 2);          // no scope at all -> whole library

    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    model.setProjectScope(m_birdProject);   // a tree is active, nothing selected
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));

    spy.clear();
    model.setProjectScope(0);               // no tree -> back to the whole library
    QVERIFY(spy.wait(2000));
    QCOMPARE(model.rowCount(), 2);
}

void TestCaptureListModel::setScopeCoalescesIntoOneReload()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    model.setScope(m_birdProject, 900);   // one call, both project and taxon scope
    QVERIFY(spy.wait(2000));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));
}

void TestCaptureListModel::rapidSetScopeCallsOnlyApplyTheLatest()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    // Fired back-to-back, as rapid tree clicks/arrow-key moves would --
    // only the second (latest) request's rows must ever be applied.
    model.setScope(m_birdProject, 101);   // a taxon not in this tree: 0 rows
    model.setScope(m_birdProject, 900);   // the genus: 1 row

    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));

    // Give any (incorrectly superseding) stale reply a chance to land, then
    // confirm the result still reflects only the latest request.
    QTest::qWait(200);
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));
}

void TestCaptureListModel::taxonSetScopeMatchesExactIdsNotASubtreeWalk()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);

    // A set spanning two unrelated branches -- proves it's a literal id match,
    // not a subtree walk that happens to reach both leaves.
    model.setTaxonSetScope(0, {qint64(901), qint64(101)});
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model),
             (QStringList{QStringLiteral("Caladenia carnea"), QStringLiteral("Corvus mellori")}));

    // The genus (900) is an ancestor of the matched species (901) but no
    // capture is matched directly to it -- setTaxonScope(900) reaches 901 via
    // its recursive subtree walk (see taxonScopeAloneSpansEveryTreeSharingTheAncestor),
    // but setTaxonSetScope(900) must not, since it's a literal id set.
    spy.clear();
    model.setTaxonSetScope(0, {qint64(900)});
    QVERIFY(spy.wait(2000));
    QCOMPARE(model.rowCount(), 0);
}

void TestCaptureListModel::taxonSetScopeCombinesWithProjectScope()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);

    // 101 (orchid) isn't part of the bird project's tree, so the project
    // narrowing must exclude it even though it's in the requested id set --
    // this exercises the bind order of the combined project+set clause.
    model.setTaxonSetScope(m_birdProject, {qint64(901), qint64(101)});
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));
}

void TestCaptureListModel::taxonSetScopeAndTaxonScopeAreMutuallyExclusive()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);

    model.setTaxonSetScope(0, {qint64(101)});
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Caladenia carnea")}));

    // Falling back to a plain subtree scope must drop the stale set filter.
    spy.clear();
    model.setScope(0, 0);
    QVERIFY(spy.wait(2000));
    QCOMPARE(model.rowCount(), 2);   // whole library again, not still confined to {101}
}

void TestCaptureListModel::captionLocalityShownOnlyWhenEnabledAndCached()
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    const int captureId = addCaptureMatchedTo(QStringLiteral("crow2"), 901);

    QSqlQuery gps(db);
    gps.prepare(QStringLiteral("UPDATE capture SET latitude = ?, longitude = ? WHERE id = ?"));
    gps.addBindValue(-37.8136);
    gps.addBindValue(144.9631);
    gps.addBindValue(captureId);
    QVERIFY(gps.exec());

    QSqlQuery cache(db);
    cache.prepare(QStringLiteral(
        "INSERT INTO geocode_cache (lat_round, lon_round, locality) VALUES (?, ?, ?)"));
    cache.addBindValue(-37.814);   // ROUND(-37.8136, 3)
    cache.addBindValue(144.963);   // ROUND(144.9631, 3)
    cache.addBindValue(QStringLiteral("Melbourne, Victoria, Australia"));
    QVERIFY(cache.exec());

    CaptureListModel model(*m_db, *m_thumbs, this);
    model.setCaptionFields(CaptureListModel::CaptionName | CaptureListModel::CaptionLocality);
    model.reload();

    int row = -1;
    for (int r = 0; r < model.rowCount(); ++r) {
        if (model.index(r).data(CaptureListModel::IdRole).toInt() == captureId) {
            row = r;
            break;
        }
    }
    QVERIFY(row >= 0);
    const QModelIndex idx = model.index(row);
    QCOMPARE(idx.data(CaptureListModel::LocalityRole).toString(),
             QStringLiteral("Melbourne, Victoria, Australia"));
    QVERIFY(idx.data(Qt::DisplayRole).toString().contains(QStringLiteral("Melbourne")));

    model.setCaptionFields(CaptureListModel::CaptionName);   // Locality unchecked
    QVERIFY(!model.index(row).data(Qt::DisplayRole).toString().contains(QStringLiteral("Melbourne")));
}

void TestCaptureListModel::gpsFilterKeepsOnlyPhotosWithOrWithoutALocation()
{
    // The crow has a location; the orchid hasn't.
    QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
        .exec(QStringLiteral("UPDATE capture SET latitude = -37.8, longitude = 144.9 WHERE base_name = 'crow'"));
    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    QCOMPARE(model.rowCount(), 2);

    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    model.setGpsFilter(CaptureListModel::GpsFilter::With);
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));
    QVERIFY(model.index(0).data(CaptureListModel::HasGpsRole).toBool());

    spy.clear();
    model.setGpsFilter(CaptureListModel::GpsFilter::Without);
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Caladenia carnea")}));

    // Combines with the tree's scope.
    spy.clear();
    model.setProjectScope(m_birdProject);
    QVERIFY(spy.wait(2000));
    QCOMPARE(model.rowCount(), 0);

    spy.clear();
    model.setGpsFilter(CaptureListModel::GpsFilter::Any);
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));
}

void TestCaptureListModel::todoFilterShowsPhotosNeedingAnyOfTheTicked()
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    // crow: in the bird tree, located, not on iNat -> to upload.
    // orchid: named but in no tree, no location.
    // crow2: located and already on iNaturalist -> nothing to do.
    // mystery: never matched, no location.
    addCaptureMatchedTo(QStringLiteral("crow2"), 901);
    QSqlQuery(db).exec(QStringLiteral("UPDATE capture SET latitude = -37.8, longitude = 144.9 "
                                      "WHERE base_name IN ('crow', 'crow2')"));
    QSqlQuery(db).exec(QStringLiteral("UPDATE capture SET inat_observation_id = 555 WHERE base_name = 'crow2'"));
    QSqlQuery(db).exec(QStringLiteral("INSERT INTO capture (folder_id, base_name) VALUES (1, 'mystery')"));

    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    QCOMPARE(model.rowCount(), 4);

    auto shown = [&] {
        QStringList out;
        for (int r = 0; r < model.rowCount(); ++r)
            out << model.index(r, 0).data(CaptureListModel::DisplayNameRole).toString();
        out.sort();
        return out;
    };
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    auto apply = [&](int flags) {
        spy.clear();
        model.setTodoFilter(flags);
        return spy.wait(2000);
    };
    QVERIFY(apply(CaptureListModel::TodoUnnamed));
    QCOMPARE(shown(), (QStringList{QStringLiteral("mystery")}));
    QVERIFY(apply(CaptureListModel::TodoToUpload));
    QCOMPARE(shown(), (QStringList{QStringLiteral("crow")}));
    QVERIFY(apply(CaptureListModel::TodoNoLocation));
    QCOMPARE(shown(), (QStringList{QStringLiteral("mystery"), QStringLiteral("orchid")}));
    QVERIFY(apply(CaptureListModel::TodoNotInTree));
    QCOMPARE(shown(), (QStringList{QStringLiteral("orchid")}));
    // Several: any of them.
    QVERIFY(apply(CaptureListModel::TodoUnnamed | CaptureListModel::TodoToUpload));
    QCOMPARE(shown(), (QStringList{QStringLiteral("crow"), QStringLiteral("mystery")}));
    // With the tree's scope: only what's in it.
    spy.clear();
    model.setProjectScope(m_birdProject);
    QVERIFY(spy.wait(2000));
    QCOMPARE(shown(), (QStringList{QStringLiteral("crow")}));
    QVERIFY(apply(0));
    QCOMPARE(shown(), (QStringList{QStringLiteral("crow"), QStringLiteral("crow2")}));
}

void TestCaptureListModel::areaFilterKeepsPhotosInsideTheBox()
{
    QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
        .exec(QStringLiteral("UPDATE capture SET latitude = -37.88, longitude = 144.20 WHERE base_name = 'crow'"));
    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    QCOMPARE(model.rowCount(), 2);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    model.setAreaFilter(geo::GeoBox{-38.0, 144.0, -37.8, 144.4});
    QVERIFY(spy.wait(2000));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));   // the orchid has no location
    spy.clear();
    model.setAreaFilter(geo::GeoBox{-36.0, 145.0, -35.0, 146.0});
    QVERIFY(spy.wait(2000));
    QCOMPARE(model.rowCount(), 0);
    spy.clear();
    model.setAreaFilter(std::nullopt);
    QVERIFY(spy.wait(2000));
    QCOMPARE(model.rowCount(), 2);
}

void TestCaptureListModel::photoFilterKeepsPhotosTakenThenAndThere()
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    // The crow: 2025, in Melbourne (looked up); the orchid: 2024, typed "Anakie".
    QSqlQuery q(db);
    QVERIFY(q.exec(QStringLiteral("UPDATE capture SET captured_on = '2025-10-18T09:30:00', latitude = -37.8136, "
                                  "longitude = 144.9631 WHERE base_name = 'crow'")));
    QVERIFY(q.exec(QStringLiteral("UPDATE capture SET captured_on = '2024-03-01', locality_text = 'Anakie Gorge' "
                                  "WHERE base_name = 'orchid'")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO geocode_cache (lat_round, lon_round, locality) "
                                  "VALUES (-37.814, 144.963, 'Melbourne, Victoria, Australia')")));
    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    QCOMPARE(model.rowCount(), 2);
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    const auto apply = [&](const coverage::PhotoFilter &f) {
        spy.clear();
        model.setPhotoFilter(f);
        return spy.wait(2000);
    };
    coverage::PhotoFilter year;
    year.from = QDate(2025, 1, 1);
    year.to = QDate(2025, 12, 31);
    QVERIFY(apply(year));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));
    coverage::PhotoFilter victoria;
    victoria.place = QStringLiteral("Victoria, Australia");
    victoria.placeName = QStringLiteral("Victoria");
    QVERIFY(apply(victoria));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Corvus mellori")}));
    coverage::PhotoFilter anakie;   // no GPS: by the place typed in its name
    anakie.place = QStringLiteral("Anakie, Victoria, Australia");
    anakie.placeName = QStringLiteral("Anakie");
    QVERIFY(apply(anakie));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Caladenia carnea")}));
    QVERIFY(apply({}));
    QCOMPARE(model.rowCount(), 2);
}

void TestCaptureListModel::applyGpsPatchesRowInPlaceWithoutReset()
{
    const int captureId = addCaptureMatchedTo(QStringLiteral("crow3"), 901);

    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();

    int row = -1;
    for (int r = 0; r < model.rowCount(); ++r) {
        if (model.index(r).data(CaptureListModel::IdRole).toInt() == captureId) {
            row = r;
            break;
        }
    }
    QVERIFY(row >= 0);
    QVERIFY(!model.index(row).data(CaptureListModel::HasGpsRole).toBool());
    QCOMPARE(model.index(row).data(CaptureListModel::MatchedTaxonInatIdRole).toLongLong(),
             qint64(901));
    QVERIFY(!model.index(row).data(CaptureListModel::PreviewIsRawRole).toBool());

    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);

    model.applyGps(captureId, -37.8136, 144.9631);

    QCOMPARE(resetSpy.count(), 0);   // patched in place, not a full reload
    QCOMPARE(dataChangedSpy.count(), 1);

    const QModelIndex idx = model.index(row);
    QVERIFY(idx.data(CaptureListModel::HasGpsRole).toBool());
    QCOMPARE(idx.data(CaptureListModel::LatitudeRole).toDouble(), -37.8136);
    QCOMPARE(idx.data(CaptureListModel::LongitudeRole).toDouble(), 144.9631);

    // A capture id not currently loaded in this model is a harmless no-op.
    dataChangedSpy.clear();
    model.applyGps(999999, 1.0, 2.0);
    QCOMPARE(dataChangedSpy.count(), 0);
}

void TestCaptureListModel::confirmedOrAutoStatusFilterIncludesBothStatuses()
{
    addAutoMatchedCapture(QStringLiteral("crow-auto"), 901);   // another bird-tree capture

    CaptureListModel model(*m_db, *m_thumbs, this);

    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    model.setProjectScope(m_birdProject);
    QVERIFY(spy.wait(2000));

    // setStatusFilter() reloads synchronously (unlike setProjectScope()'s
    // background reloadAsync()), so its modelReset has already fired by the
    // time the call returns -- no spy.wait() needed or correct here.
    model.setStatusFilter(QStringLiteral("confirmed"));
    QCOMPARE(model.rowCount(), 1);   // just the original, manually confirmed "crow"

    model.setStatusFilter(QStringLiteral("confirmedOrAuto"));
    QCOMPARE(model.rowCount(), 2);   // "crow" (confirmed) and "crow-auto" (auto) both included
}

QHash<int, QString> TestCaptureListModel::seedForSort()
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    const int crowOld = addCaptureMatchedTo(QStringLiteral("crowOld"), 901);
    const int crowNew = addCaptureMatchedTo(QStringLiteral("crowNew"), 901);
    QSqlQuery plain(db);
    plain.exec(QStringLiteral("INSERT INTO capture (folder_id, base_name, captured_on) "
                              "VALUES (1, 'plain', '2025-07-01T08:00:00')"));
    const int plainId = plain.lastInsertId().toInt();
    QSqlQuery(db).exec(QStringLiteral("INSERT INTO rendition (capture_id, path, kind, ext) "
                                      "VALUES (%1, '/lib/plain.jpg', 'jpeg', 'jpg')").arg(plainId));
    QSqlQuery(db).exec(QStringLiteral("UPDATE capture SET captured_on = '2024-01-01T10:00:00' WHERE base_name = 'crowOld'"));
    QSqlQuery(db).exec(QStringLiteral("UPDATE capture SET captured_on = '2025-06-01T10:00:00' WHERE base_name = 'crowNew'"));
    QSqlQuery(db).exec(QStringLiteral("UPDATE capture SET captured_on = '2025-03-01T10:00:00' WHERE base_name = 'orchid'"));
    QSqlQuery(db).exec(QStringLiteral("UPDATE taxon SET common_name = 'Pink Fingers' WHERE inat_id = 101"));
    QHash<int, QString> byId;
    QSqlQuery q(db);
    q.exec(QStringLiteral("SELECT id, base_name FROM capture"));
    while (q.next())
        byId.insert(q.value(0).toInt(), q.value(1).toString());
    Q_UNUSED(crowOld);
    Q_UNUSED(crowNew);
    return byId;
}

QStringList TestCaptureListModel::order(CaptureListModel &m, const QHash<int, QString> &byId)
{
    QStringList out;
    for (int r = 0; r < m.rowCount(); ++r)
        out << byId.value(m.index(r).data(CaptureListModel::IdRole).toInt());
    return out;
}

// Newest or oldest first (no date: last), or by species -- scientific or
// common name, falling back to the scientific one; newest first within a
// species, no species last.
void TestCaptureListModel::sortsByDateOrSpecies()
{
    const QHash<int, QString> byId = seedForSort();
    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    QCOMPARE(model.sort(), CaptureListModel::Sort::Newest);
    QCOMPARE(order(model, byId), (QStringList{"plain", "crowNew", "orchid", "crowOld", "crow"}));
    model.setSort(CaptureListModel::Sort::Oldest);
    QCOMPARE(order(model, byId), (QStringList{"crowOld", "orchid", "crowNew", "plain", "crow"}));
    model.setSort(CaptureListModel::Sort::Scientific);
    QCOMPARE(order(model, byId), (QStringList{"orchid", "crowNew", "crowOld", "crow", "plain"}));
    model.setSort(CaptureListModel::Sort::Common);   // "Corvus mellori" (no common name) before "Pink Fingers"
    QCOMPARE(order(model, byId), (QStringList{"crowNew", "crowOld", "crow", "orchid", "plain"}));
    model.reload();   // a new load keeps the order
    QCOMPARE(order(model, byId), (QStringList{"crowNew", "crowOld", "crow", "orchid", "plain"}));
    model.setSort(CaptureListModel::Sort::Newest);
    QCOMPARE(order(model, byId), (QStringList{"plain", "crowNew", "orchid", "crowOld", "crow"}));
}

// Re-sorting moves the rows, not the selection: the same photo stays
// selected, and the model isn't reset (no reload, no flicker).
void TestCaptureListModel::changingTheSortKeepsTheSelection()
{
    const QHash<int, QString> byId = seedForSort();
    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    QItemSelectionModel selection(&model);
    const int orchidRow = int(order(model, byId).indexOf(QStringLiteral("orchid")));
    selection.setCurrentIndex(model.index(orchidRow), QItemSelectionModel::ClearAndSelect);
    QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
    QSignalSpy layout(&model, &QAbstractItemModel::layoutChanged);
    model.setSort(CaptureListModel::Sort::Scientific);
    QCOMPARE(reset.count(), 0);
    QCOMPARE(layout.count(), 1);
    QCOMPARE(selection.currentIndex().row(), 0);   // the orchid now comes first
    QCOMPARE(byId.value(selection.currentIndex().data(CaptureListModel::IdRole).toInt()), QStringLiteral("orchid"));
    QCOMPARE(selection.selectedIndexes().size(), 1);
    QCOMPARE(selection.selectedIndexes().first().row(), 0);
    model.setSort(CaptureListModel::Sort::Scientific);   // the same order: nothing happens
    QCOMPARE(layout.count(), 1);
}

// MISSING in the grids: none of the photo's files where the catalogue has
// them. The RAW of a pair still being there is enough; it's checked once
// per load.
void TestCaptureListModel::fileMissingWhenNoneOfItsFilesIsThere()
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    const QString crowFile = m_dbDir->filePath(QStringLiteral("crow.jpg"));
    QFile f(crowFile);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("crow");
    f.close();
    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE rendition SET path = ? WHERE path = '/lib/crow.jpg'"));
    q.addBindValue(crowFile);
    QVERIFY(q.exec());

    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    auto missing = [&model](const QString &species) {
        for (int r = 0; r < model.rowCount(); ++r)
            if (model.index(r).data(CaptureListModel::MatchedNameRole).toString() == species)
                return model.index(r).data(CaptureListModel::FileMissingRole).toBool();
        return false;
    };
    QVERIFY(!missing(QStringLiteral("Corvus mellori")));
    QVERIFY(missing(QStringLiteral("Caladenia carnea")));   // /lib/orchid.jpg isn't there

    // Its RAW is there: not missing, from the next load.
    const QString raw = m_dbDir->filePath(QStringLiteral("orchid.cr2"));
    QFile r(raw);
    QVERIFY(r.open(QIODevice::WriteOnly));
    r.write("raw");
    r.close();
    q.prepare(QStringLiteral("INSERT INTO rendition (capture_id, path, kind, ext) "
                             "VALUES ((SELECT id FROM capture WHERE base_name = 'orchid'), ?, 'raw', 'cr2')"));
    q.addBindValue(raw);
    QVERIFY(q.exec());
    QVERIFY(missing(QStringLiteral("Caladenia carnea")));   // as checked
    model.reload();
    QVERIFY(!missing(QStringLiteral("Caladenia carnea")));

    // Deleted: missing.
    QVERIFY(QFile::remove(crowFile));
    model.reload();
    QVERIFY(missing(QStringLiteral("Corvus mellori")));
}

// The Missing chip: photos none of whose files is there, looked for as the
// rows load; with another chip, those needing either; one kept online only
// isn't missing.
void TestCaptureListModel::todoMissingShowsPhotosWhoseFilesAreGone()
{
    QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
    const QString crowFile = m_dbDir->filePath(QStringLiteral("crow.jpg"));
    QFile f(crowFile);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("crow");
    f.close();
    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE rendition SET path = ? WHERE path = '/lib/crow.jpg'"));
    q.addBindValue(crowFile);
    QVERIFY(q.exec());
    // The crow's file is there; /lib/orchid.jpg isn't. The crow has no location.

    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    auto apply = [&](int flags) {
        spy.clear();
        model.setTodoFilter(flags);
        return spy.wait(2000);
    };
    QVERIFY(apply(CaptureListModel::TodoMissing));
    QCOMPARE(names(model), QStringList{QStringLiteral("Caladenia carnea")});
    QVERIFY(apply(CaptureListModel::TodoMissing | CaptureListModel::TodoNoLocation));
    QCOMPARE(names(model), (QStringList{QStringLiteral("Caladenia carnea"), QStringLiteral("Corvus mellori")}));

    // Kept online only: not missing.
    CaptureListModel::setOnlineOnly({QStringLiteral("/lib/orchid.jpg")});
    QVERIFY(apply(CaptureListModel::TodoMissing));
    QCOMPARE(model.rowCount(), 0);
    CaptureListModel::setOnlineOnly({});

    // Nothing missing: none, not all.
    const QString orchidFile = m_dbDir->filePath(QStringLiteral("orchid.jpg"));
    QVERIFY(QFile(crowFile).copy(orchidFile));
    q.prepare(QStringLiteral("UPDATE rendition SET path = ? WHERE path = '/lib/orchid.jpg'"));
    q.addBindValue(orchidFile);
    QVERIFY(q.exec());
    model.setTodoFilter(0);
    QVERIFY(apply(CaptureListModel::TodoMissing));
    QCOMPARE(model.rowCount(), 0);
    QVERIFY(CaptureListModel::todoClause(CaptureListModel::TodoMissing).contains(QStringLiteral("1 = 0")));
    QVERIFY(CaptureListModel::todoClause(CaptureListModel::TodoMissing, {3, 7}).contains(QStringLiteral("id IN (3,7)")));
}

// Rejected in the library: in no grid, until the Rejected filter -- then
// only they, marked, and the other to-do kinds narrow them down.
void TestCaptureListModel::rejectsShowOnlyWithTheRejectedFilter()
{
    CaptureListModel model(*m_db, *m_thumbs, this);
    model.reload();
    const QStringList all = names(model);
    QCOMPARE(all, (QStringList{QStringLiteral("Caladenia carnea"), QStringLiteral("Corvus mellori")}));
    int crow = 0;
    for (int r = 0; r < model.rowCount(); ++r)
        if (model.index(r, 0).data(CaptureListModel::MatchedNameRole).toString() == QLatin1String("Corvus mellori"))
            crow = model.index(r, 0).data(CaptureListModel::IdRole).toInt();
    QVERIFY(crow > 0);
    QVERIFY(!model.index(0, 0).data(CaptureListModel::RejectedRole).toBool());
    QCOMPARE(catalogue::RejectStore(m_db->connectionName()).reject({crow}, false).changed, 1);

    model.reload();
    QCOMPARE(names(model), QStringList{QStringLiteral("Caladenia carnea")});
    QSignalSpy spy(&model, &QAbstractItemModel::modelReset);
    auto apply = [&](int flags) {
        spy.clear();
        model.setTodoFilter(flags);
        return spy.wait(2000);
    };
    QVERIFY(apply(CaptureListModel::TodoRejected));
    QCOMPARE(names(model), QStringList{QStringLiteral("Corvus mellori")});
    QVERIFY(model.index(0, 0).data(CaptureListModel::RejectedRole).toBool());
    // The crow has no location; the orchid (not a reject) does or doesn't -- it isn't shown either way.
    QVERIFY(apply(CaptureListModel::TodoRejected | CaptureListModel::TodoNoLocation));
    QCOMPARE(names(model), QStringList{QStringLiteral("Corvus mellori")});
    QVERIFY(apply(CaptureListModel::TodoRejected | CaptureListModel::TodoToUpload));
    QCOMPARE(model.rowCount(), 0);
    QVERIFY(apply(CaptureListModel::TodoNone));
    QCOMPARE(names(model), QStringList{QStringLiteral("Caladenia carnea")});

    QCOMPARE(catalogue::RejectStore(m_db->connectionName()).keep({crow}).changed, 1);
    model.reload();
    QCOMPARE(names(model), all);
}

// The Matched Taxon caption: both names, in the order chosen.
void TestCaptureListModel::taxonCaptionHasBothNames()
{
    QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
        .exec(QStringLiteral("UPDATE taxon SET common_name = 'Pink Fingers' WHERE inat_id = 101"));
    CaptureListModel model(*m_db, *m_thumbs, this);
    model.setCaptionFields(CaptureListModel::CaptionTaxon);
    model.reload();
    QStringList captions;
    for (int r = 0; r < model.rowCount(); ++r)
        captions << model.index(r, 0).data(Qt::DisplayRole).toString();
    captions.sort();
    QCOMPARE(captions, (QStringList{QStringLiteral("Caladenia carnea \u00b7 Pink Fingers"), QStringLiteral("Corvus mellori")}));
    names::setCommonFirst(true);
    QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
    model.refreshCaptions();
    QCOMPARE(changed.size(), 1);
    captions.clear();
    for (int r = 0; r < model.rowCount(); ++r)
        captions << model.index(r, 0).data(Qt::DisplayRole).toString();
    QVERIFY(captions.contains(QStringLiteral("Pink Fingers \u00b7 Caladenia carnea")));
    names::setCommonFirst(false);
}

QTEST_MAIN(TestCaptureListModel)
#include "tst_capturelistmodel.moc"
