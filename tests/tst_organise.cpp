#include <QtTest>

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QImage>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "db/Database.h"
#include "geo/LocalityStore.h"
#include "inat/ExifWriter.h"
#include "organise/OrganiseMover.h"
#include "scan/CatalogueWriter.h"
#include "scan/Exif.h"
#include "scan/FileScanner.h"
#include "organise/OrganiseSession.h"
#include "organise/Sharpness.h"

using namespace pl;
using namespace pl::organise;

namespace {

// A tiny real JPEG (so it's recognised and has a size), dated by mtime.
void writeShot(const QDir &dir, const QString &name, qint64 secs)
{
    const QString path = dir.filePath(name);
    if (name.endsWith(QLatin1String(".jpg"), Qt::CaseInsensitive)) {
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::green);
        QVERIFY(image.save(path, "JPG"));
    } else {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("raw-or-sidecar " + name.toUtf8());
    }
    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadWrite));
    QVERIFY(f.setFileTime(QDateTime::fromSecsSinceEpoch(secs), QFileDevice::FileModificationTime));
}

QStringList baseNames(const QList<Item> &items)
{
    QStringList out;
    for (const Item &i : items)
        out << i.baseName;
    return out;
}

QList<ShotMove> movesFor(const OrganiseSession &s)
{
    QList<ShotMove> moves;
    const OrganisePlan plan = s.plan();
    for (const FolderMove &f : plan.folders) {
        for (int i : f.items)
            moves.append({s.items().at(i).baseName, s.items().at(i).files, f.folderName});
    }
    for (int i : plan.rejects)
        moves.append({s.items().at(i).baseName, s.items().at(i).files,
                      QLatin1String(OrganiseSession::kRejectsFolder)});
    return moves;
}

} // namespace

class TestOrganise : public QObject
{
    Q_OBJECT

private slots:
    void scanGroupsPairsAndSidecarsInShootingOrder();
    void scanReportsPhotoProgress();
    void scanReadsGps();
    void bigFoldersLoadAPageAtATime();
    void localityLookupUsesTheSameRounding();
    void runsRejectsAndMergedNames();
    void namingCanEndAndResume();
    void runStartsAreProposedAtGaps();
    void progressIsKeptAndRecognisesTheShots();
    void organiseAndUndo();
    void renamedBaseNames();
    void bestShotsAreKeptAndExcludeRejects();
    void bestShotsAreRatedFiveStars();
    void fiveStarPhotosArriveAsBestShots();
    void locationIsWrittenAndKeptWithTheShot();
    void locationCanBeRemovedAgain();
    void burstsAreShotsInQuickSuccession();
    void unsureAndNotesAreKeptOnTheRun();
    void unsureRunsCanGoIntoCfFolders();
    void sharperScoresHigher();
    void notesAreWrittenIntoThePhotos();
    void gpxTrackChoiceIsKeptWithTheFolder();
    void organiseRenamesShotsTogetherAndUndoPutsNamesBack();
    void renamingOnlyLeavesThePhotosWhereTheyAre();
    void rejectsRenamedWhereTheyAreOrInRejects();
    void neverOverwrites();
    void undoTakesBackOneWholeOrganiseAtATime();
};

void TestOrganise::scanGroupsPairsAndSidecarsInShootingOrder()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    // The camera's counter rolled over: DSC_0001 was taken after DSC_9999.
    writeShot(dir, QStringLiteral("DSC_9999.NEF"), 1000);
    writeShot(dir, QStringLiteral("DSC_9999.JPG"), 1000);
    writeShot(dir, QStringLiteral("DSC_9999.NEF.xmp"), 1000);
    writeShot(dir, QStringLiteral("DSC_0001.NEF"), 2000);
    writeShot(dir, QStringLiteral("DSC_0001.xmp"), 2000);
    writeShot(dir, QStringLiteral("DSC_0002.JPG"), 2000);   // same time: name decides
    writeShot(dir, QStringLiteral("notes.txt"), 500);
    QDir().mkpath(dir.filePath(QStringLiteral("Flame Robin")));
    writeShot(QDir(dir.filePath(QStringLiteral("Flame Robin"))), QStringLiteral("DSC_0100.JPG"), 10);

    const QList<Item> items = OrganiseSession::scanFolder(tmp.path());
    QCOMPARE(baseNames(items), (QStringList{QStringLiteral("DSC_9999"), QStringLiteral("DSC_0001"),
                                            QStringLiteral("DSC_0002")}));
    const Item &first = items.first();
    QCOMPARE(first.files.size(), 3);
    QVERIFY(first.files.first().endsWith(QLatin1String("DSC_9999.NEF")));   // RAW first
    QVERIFY(first.files.last().endsWith(QLatin1String("DSC_9999.NEF.xmp")));
    QVERIFY(first.previewPath.endsWith(QLatin1String("DSC_9999.JPG")));
    QCOMPARE(first.kinds, (QStringList{QStringLiteral("NEF"), QStringLiteral("JPG")}));
    QCOMPARE(items.at(1).files.size(), 2);   // NEF + its xmp
    QVERIFY(items.at(1).previewPath.endsWith(QLatin1String("DSC_0001.NEF")));
}

void TestOrganise::scanReportsPhotoProgress()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("A.JPG"), 1000);
    writeShot(dir, QStringLiteral("B.NEF"), 2000);
    QDir().mkpath(dir.filePath(QStringLiteral("Already Organised")));
    writeShot(QDir(dir.filePath(QStringLiteral("Already Organised"))), QStringLiteral("C.JPG"), 3000);

    QList<QPair<int, int>> progress;
    const QList<Item> items = OrganiseSession::scanFolder(
        tmp.path(), [&progress](int done, int total) { progress.append({done, total}); });

    QCOMPARE(items.size(), 2);
    QCOMPARE(progress, (QList<QPair<int, int>>{{0, 0}, {0, 2}, {1, 2}, {2, 2}}));
}

void TestOrganise::scanReadsGps()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.jpg"), 1000);
    writeShot(dir, QStringLiteral("DSC_0002.jpg"), 2000);
    pl::inat::ExifFields fields;
    fields.latitude = -35.27512;
    fields.longitude = 149.12843;
    QString error;
    QVERIFY2(pl::inat::writeExif(dir.filePath(QStringLiteral("DSC_0001.jpg")), fields, &error),
             qPrintable(error));

    QList<Item> items = OrganiseSession::scanFolder(tmp.path());
    QCOMPARE(items.size(), 2);
    // (Writing the EXIF changed its file time, so sort by name.)
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.baseName < b.baseName; });
    QVERIFY(items.at(0).hasGps());
    QVERIFY(std::abs(*items.at(0).latitude - -35.27512) < 1e-4);
    QVERIFY(std::abs(*items.at(0).longitude - 149.12843) < 1e-4);
    QVERIFY(!items.at(1).hasGps());
}

void TestOrganise::bigFoldersLoadAPageAtATime()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    const int total = OrganiseSession::kPageSize + 60;
    for (int i = 0; i < total; ++i)
        writeShot(dir, QStringLiteral("DSC_%1.NEF").arg(i, 4, 10, QLatin1Char('0')), 1000 + i);

    // Listed in file-time order, quickly: nothing read yet.
    QList<Item> listed = OrganiseSession::listFolder(tmp.path());
    QCOMPARE(listed.size(), total);
    QCOMPARE(listed.first().baseName, QStringLiteral("DSC_0000"));
    QCOMPARE(listed.last().baseName, QStringLiteral("DSC_%1").arg(total - 1, 4, 10, QLatin1Char('0')));
    QCOMPARE(listed.at(5).taken, QDateTime::fromSecsSinceEpoch(1005));
    // No progress: one page first.
    QCOMPARE(OrganiseSession::firstPageSize(tmp.path(), listed), OrganiseSession::kPageSize);

    // Name a photo beyond the first page, and one in it.
    const int beyond = OrganiseSession::kPageSize + 20;
    {
        OrganiseSession all;
        all.setItems(tmp.path(), listed);
        all.setName(3, QStringLiteral("Flame Robin"));
        all.setName(beyond, QStringLiteral("Scarlet Robin"));
        QVERIFY(all.saveProgress());
    }
    // Carrying on reads far enough to reach it (and a page past, here the lot).
    QCOMPARE(OrganiseSession::firstPageSize(tmp.path(), listed), total);

    // A page at a time: the second page arrives with its saved names.
    OrganiseSession s;
    QList<Item> first = listed.mid(0, OrganiseSession::kPageSize);
    s.setItems(tmp.path(), first, listed.mid(OrganiseSession::kPageSize));
    s.loadProgress();
    QCOMPARE(s.count(), OrganiseSession::kPageSize);
    QCOMPARE(s.pendingCount(), 60);
    QCOMPARE(s.nameAt(3), QStringLiteral("Flame Robin"));
    // Flame Robin runs to the end of what's loaded.
    QCOMPARE(s.runName(OrganiseSession::kPageSize - 1), QStringLiteral("Flame Robin"));

    // Saving with only the first page loaded keeps the later photo's name.
    s.setRejected(10, true);
    QVERIFY(s.saveProgress());

    QList<Item> next = s.pending().mid(0, 30);
    for (Item &item : next)
        OrganiseSession::readMetadata(item);
    QCOMPARE(s.appendItems(next), 30);
    QCOMPARE(s.count(), OrganiseSession::kPageSize + 30);
    QCOMPARE(s.pendingCount(), 30);
    QCOMPARE(s.items().at(beyond).baseName, listed.at(beyond).baseName);
    QCOMPARE(s.nameAt(beyond), QStringLiteral("Scarlet Robin"));
    QCOMPARE(s.runName(beyond - 1), QStringLiteral("Flame Robin"));
    QVERIFY(s.isRejected(10));
}

void TestOrganise::localityLookupUsesTheSameRounding()
{
    QTemporaryDir tmp;
    pl::Database db;
    QVERIFY(db.open(QDir(tmp.path()).filePath(QStringLiteral("catalogue.sqlite"))));
    pl::geo::LocalityStore store(db.connectionName());
    QVERIFY(!store.lookup(-35.275, 149.128).has_value());
    QVERIFY(store.upsertLocality(-35.27512, 149.12843, QStringLiteral("Canberra, ACT, Australia")));
    // Within the same ~100 m square: found; further away: not.
    QCOMPARE(store.lookup(-35.2749, 149.1281).value_or(QString()), QStringLiteral("Canberra, ACT, Australia"));
    QVERIFY(!store.lookup(-35.29, 149.13).has_value());
    // "Nothing there" is a result too.
    QVERIFY(store.upsertLocality(-40.0, 150.0, QString()));
    QCOMPARE(store.lookup(-40.0, 150.0).value_or(QStringLiteral("missing")), QString());

    // A place cached with no town before the locality keys were read is
    // looked up once more; one cached since is kept.
    QVERIFY(store.upsertLocality(-25.954, 153.105, QStringLiteral("Queensland, Australia")));
    QCOMPARE(store.lookup(-25.954, 153.105).value_or(QString()), QStringLiteral("Queensland, Australia"));
    QSqlQuery q(QSqlDatabase::database(db.connectionName()));
    QVERIFY(q.exec(QStringLiteral("UPDATE geocode_cache SET fetched_at = '2026-10-20T08:00:00.000Z'")));
    QVERIFY(!store.lookup(-25.954, 153.105).has_value());
    QCOMPARE(store.lookup(-35.2749, 149.1281).value_or(QString()), QStringLiteral("Canberra, ACT, Australia"));
    QCOMPARE(store.lookup(-40.0, 150.0).value_or(QStringLiteral("missing")), QString());
    QVERIFY(store.upsertLocality(-25.954, 153.105, QStringLiteral("Cooloola, Queensland, Australia")));
    QCOMPARE(store.lookup(-25.954, 153.105).value_or(QString()), QStringLiteral("Cooloola, Queensland, Australia"));
}

void TestOrganise::runsRejectsAndMergedNames()
{
    OrganiseSession s;
    QList<Item> items;
    for (int i = 0; i < 8; ++i)
        items << Item{QStringLiteral("P%1").arg(i), {}, {}, {}, {}, false, 0, 0};
    s.setItems(QStringLiteral("/tmp/day"), items);
    s.setName(2, QStringLiteral("Flame Robin"));
    s.setName(4, QStringLiteral("Superb Fairywren"));
    s.setName(6, QStringLiteral("flame robin"));   // same taxon again later
    s.setRejected(3, true);
    s.setRejected(0, true);

    QCOMPARE(s.runStart(1), -1);
    QCOMPARE(s.runName(3), QStringLiteral("Flame Robin"));
    QCOMPARE(s.runName(7), QStringLiteral("flame robin"));
    QCOMPARE(s.runNumber(5), 1);

    const OrganisePlan plan = s.plan();
    QCOMPARE(plan.unnamed, 1);   // P1 (P0 is rejected)
    QCOMPARE(plan.rejects, (QList<int>{0, 3}));
    QCOMPARE(plan.folders.size(), 2);
    QCOMPARE(plan.folders.at(0).folderName, QStringLiteral("Flame Robin"));
    QCOMPARE(plan.folders.at(0).items, (QList<int>{2, 6, 7}));
    QCOMPARE(plan.folders.at(1).items, (QList<int>{4, 5}));
    QCOMPARE(plan.photos(), 5);
    QCOMPARE(s.recentNames().first(), QStringLiteral("flame robin"));

    s.setName(4, QString());   // cleared: its photos join the run before
    QCOMPARE(s.runName(5), QStringLiteral("Flame Robin"));
    QCOMPARE(OrganiseSession::folderNameFor(QStringLiteral("Robin: Flame?.")), QStringLiteral("Robin Flame"));
}

void TestOrganise::namingCanEndAndResume()
{
    OrganiseSession s;
    QList<Item> items;
    for (int i = 0; i < 5; ++i)
        items << Item{QStringLiteral("P%1").arg(i), {}, {}, {}, {}, false, 0, 0};
    s.setItems(QStringLiteral("/tmp/day"), items);
    s.setName(0, QStringLiteral("Flame Robin"));
    s.setName(4, QStringLiteral("Superb Fairywren"));
    s.setNamingEndAt(2, true);

    QCOMPARE(s.runName(1), QStringLiteral("Flame Robin"));
    QCOMPARE(s.runName(2), QStringLiteral("Flame Robin"));
    QVERIFY(s.runName(3).isEmpty());
    QCOMPARE(s.runName(4), QStringLiteral("Superb Fairywren"));
    QCOMPARE(s.plan().folders.at(0).items, (QList<int>{0, 1, 2}));
    QCOMPARE(s.plan().unnamed, 1);

    s.setNamingEndAt(2, false);
    QCOMPARE(s.runName(3), QStringLiteral("Flame Robin"));
}

// Identify Runs: a run probably starts at the first of each unnamed stretch,
// and wherever the shots pause for longer than the gap; rejects don't count,
// and named runs are never split.
void TestOrganise::runStartsAreProposedAtGaps()
{
    OrganiseSession s;
    const QDateTime t0(QDate(2025, 10, 18), QTime(9, 0));
    QList<Item> items;
    for (int seconds : {0, 10, 20, 100, 110, 300, 310, 320, 330, 400}) {
        Item item;
        item.baseName = QStringLiteral("P%1").arg(items.size());
        item.taken = t0.addSecs(seconds);
        item.takenFromExif = true;
        items << item;
    }
    s.setItems(QStringLiteral("/tmp/day"), items);
    s.setRejected(5, true);
    s.setName(7, QStringLiteral("Flame Robin"));
    s.setNamingEndAt(8, true);

    QCOMPARE(s.proposedRunStarts(30), (QList<int>{0, 3, 6, 9}));
    QCOMPARE(s.proposedRunStarts(300), (QList<int>{0, 9}));
    s.setName(0, QStringLiteral("Scarlet Robin"));   // now all but P9 are named
    QCOMPARE(s.proposedRunStarts(30), (QList<int>{9}));
}

void TestOrganise::progressIsKeptAndRecognisesTheShots()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("A.JPG"), 1000);
    writeShot(dir, QStringLiteral("B.JPG"), 2000);
    {
        OrganiseSession s;
        s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
        s.setName(0, QStringLiteral("Flame Robin"));
        s.setRejected(1, true);
        s.setNamingEndAt(1, true);
        QVERIFY(s.saveProgress());
    }
    OrganiseSession again;
    again.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    again.loadProgress();
    QCOMPARE(again.nameAt(0), QStringLiteral("Flame Robin"));
    QVERIFY(again.isRejected(1));
    QVERIFY(again.isNamingEndAt(1));

    // A file replaced since isn't taken for the same shot.
    writeShot(dir, QStringLiteral("A.JPG"), 5000);
    OrganiseSession changed;
    changed.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    changed.loadProgress();
    QVERIFY(changed.nameAt(1).isEmpty() && changed.nameAt(0).isEmpty());
}

void TestOrganise::organiseAndUndo()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.NEF"), 1000);
    writeShot(dir, QStringLiteral("DSC_0001.JPG"), 1000);
    writeShot(dir, QStringLiteral("DSC_0001.NEF.xmp"), 1000);
    writeShot(dir, QStringLiteral("DSC_0002.NEF"), 2000);
    writeShot(dir, QStringLiteral("DSC_0003.NEF"), 3000);
    writeShot(dir, QStringLiteral("DSC_0004.NEF"), 4000);

    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    s.setName(1, QStringLiteral("Flame Robin"));
    s.setRejected(3, true);
    const OrganiseMover::Result r = OrganiseMover::execute(tmp.path(), movesFor(s));
    QVERIFY2(r.failures.isEmpty(), qPrintable(r.failures.join(QLatin1Char('\n'))));
    QCOMPARE(r.moved, 3);
    QVERIFY(dir.exists(QStringLiteral("DSC_0001.NEF")) && dir.exists(QStringLiteral("DSC_0001.NEF.xmp")));   // unnamed: stays
    QVERIFY(dir.exists(QStringLiteral("Flame Robin/DSC_0002.NEF")));
    QVERIFY(dir.exists(QStringLiteral("Flame Robin/DSC_0003.NEF")));
    QVERIFY(dir.exists(QStringLiteral("Rejects/DSC_0004.NEF")));
    QVERIFY(OrganiseMover::canUndo(tmp.path()));

    const OrganiseMover::Result back = OrganiseMover::undo(tmp.path());
    QVERIFY(back.failures.isEmpty());
    QCOMPARE(back.moved, 3);
    for (const char *f : {"DSC_0002.NEF", "DSC_0003.NEF", "DSC_0004.NEF"})
        QVERIFY(dir.exists(QLatin1String(f)));
    QVERIFY(!dir.exists(QStringLiteral("Flame Robin")));   // made by it, empty again
    QVERIFY(!dir.exists(QStringLiteral("Rejects")));
    QVERIFY(!OrganiseMover::canUndo(tmp.path()));
}

void TestOrganise::bestShotsAreKeptAndExcludeRejects()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.jpg"), 1000);
    writeShot(dir, QStringLiteral("DSC_0002.jpg"), 2000);
    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    s.setRejected(0, true);
    s.setBest(0, true);   // a best shot isn't a reject
    QVERIFY(s.isBest(0) && !s.isRejected(0));
    s.setBest(1, true);
    s.setRejected(1, true);   // ...and a reject isn't a best shot
    QVERIFY(!s.isBest(1) && s.isRejected(1));
    QCOMPARE(s.bestShots(), (QList<int>{0}));
    QVERIFY(s.saveProgress());

    OrganiseSession again;
    again.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    again.loadProgress();
    QVERIFY(again.isBest(0));
    QVERIFY(!again.isBest(1));
}

void TestOrganise::bestShotsAreRatedFiveStars()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.jpg"), 1000);   // JPEG only
    writeShot(dir, QStringLiteral("DSC_0002.NEF"), 2000);   // RAW + JPEG
    writeShot(dir, QStringLiteral("DSC_0002.jpg"), 2000);
    writeShot(dir, QStringLiteral("DSC_0003.NEF"), 3000);   // RAW with darktable's sidecar
    QVERIFY(inat::writeSidecarRating(dir.filePath(QStringLiteral("DSC_0003.NEF.xmp")), 1));
    const QByteArray raw = [&] {
        QFile f(dir.filePath(QStringLiteral("DSC_0002.NEF")));
        f.open(QIODevice::ReadOnly);
        return f.readAll();
    }();

    const QList<Item> items = OrganiseSession::scanFolder(tmp.path());
    QCOMPARE(items.size(), 3);
    QString created, error;
    QVERIFY2(OrganiseSession::rateFiveStars(items.at(0), &created, &error), qPrintable(error));
    QVERIFY(created.isEmpty());   // the JPEG holds it
    QCOMPARE(scan::readXmpRating(dir.filePath(QStringLiteral("DSC_0001.jpg"))).value_or(0), 5);
    QCOMPARE(QFileInfo(dir.filePath(QStringLiteral("DSC_0001.jpg"))).lastModified().toSecsSinceEpoch(), 1000);

    QVERIFY2(OrganiseSession::rateFiveStars(items.at(1), &created, &error), qPrintable(error));
    QCOMPARE(QFileInfo(created).fileName(), QStringLiteral("DSC_0002.xmp"));
    QCOMPARE(scan::readXmpRating(created).value_or(0), 5);
    QCOMPARE(scan::readXmpRating(dir.filePath(QStringLiteral("DSC_0002.jpg"))).value_or(0), 5);
    QFile f(dir.filePath(QStringLiteral("DSC_0002.NEF")));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), raw);   // the RAW untouched

    created.clear();
    QVERIFY2(OrganiseSession::rateFiveStars(items.at(2), &created, &error), qPrintable(error));
    QVERIFY(created.isEmpty());   // its own sidecar, updated
    QCOMPARE(scan::readXmpRating(dir.filePath(QStringLiteral("DSC_0003.NEF.xmp"))).value_or(0), 5);
}

void TestOrganise::fiveStarPhotosArriveAsBestShots()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("Robin 1.jpg"), 1000);
    writeShot(dir, QStringLiteral("Robin 2.jpg"), 2000);
    writeShot(dir, QStringLiteral("Robin 3.NEF"), 3000);
    inat::ExifFields five;
    five.rating = 5;
    QVERIFY(inat::writeExif(dir.filePath(QStringLiteral("Robin 1.jpg")), five));
    inat::ExifFields three;
    three.rating = 3;
    QVERIFY(inat::writeExif(dir.filePath(QStringLiteral("Robin 2.jpg")), three));
    QVERIFY(inat::writeSidecarRating(dir.filePath(QStringLiteral("Robin 3.xmp")), 5));

    Database db;
    QVERIFY(db.open(dir.filePath(QStringLiteral("catalogue.sqlite"))));
    scan::CatalogueWriter writer(db.connectionName());
    scan::FileScanner scanner;
    QVERIFY(writer.sync(scanner.scan({tmp.path()}), {tmp.path()}).ok());
    QSqlQuery q(QSqlDatabase::database(db.connectionName(), false));
    QVERIFY(q.exec(QStringLiteral("SELECT c.base_name FROM best_shot b JOIN capture c ON c.id = b.capture_id "
                                  "ORDER BY c.base_name")));
    QStringList best;
    while (q.next())
        best << q.value(0).toString();
    QCOMPARE(best, (QStringList{QStringLiteral("Robin 1"), QStringLiteral("Robin 3")}));
}

void TestOrganise::locationIsWrittenAndKeptWithTheShot()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.jpg"), 1000);   // a JPEG
    writeShot(dir, QStringLiteral("DSC_0002.NEF"), 2000);   // RAW + JPEG
    writeShot(dir, QStringLiteral("DSC_0002.jpg"), 2000);
    writeShot(dir, QStringLiteral("DSC_0003.NEF"), 3000);   // a RAW alone
    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    QCOMPARE(s.count(), 3);
    s.setName(0, QStringLiteral("Bar-shouldered Dove"));
    s.setRejected(2, true);
    QVERIFY(s.saveProgress());
    for (int i = 0; i < 3; ++i) {
        QVERIFY(!s.items().at(i).hasGps());
        QVERIFY(s.setLocation(i, -25.954, 153.105, geo::GeotagWriter::RawMode::Sidecar).ok());
        QVERIFY(s.items().at(i).hasGps());
        QVERIFY(std::abs(*s.items().at(i).latitude - -25.954) < 1e-5);
    }
    // The JPEGs carry it themselves; the lone RAW in a new sidecar, which
    // now goes with the shot.
    QVERIFY(scan::readJpegExif(dir.filePath(QStringLiteral("DSC_0002.jpg"))).hasGps());
    QVERIFY(s.items().at(2).files.contains(dir.filePath(QStringLiteral("DSC_0003.xmp"))));
    QCOMPARE(s.items().at(1).files.size(), 3);   // NEF, JPEG and its new sidecar

    // Opened again: every shot has its location, and is still recognised.
    OrganiseSession again;
    again.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    again.loadProgress();
    QCOMPARE(again.count(), 3);
    for (int i = 0; i < 3; ++i)
        QVERIFY2(again.items().at(i).hasGps(), qPrintable(again.items().at(i).baseName));
    QCOMPARE(again.nameAt(0), QStringLiteral("Bar-shouldered Dove"));
    QVERIFY(again.isRejected(2));

    // Added to the library, the lone RAW brings its sidecar's location.
    Database db;
    QVERIFY(db.open(dir.filePath(QStringLiteral("catalogue.sqlite"))));
    scan::CatalogueWriter writer(db.connectionName());
    scan::FileScanner scanner;
    QVERIFY(writer.sync(scanner.scan({tmp.path()}), {tmp.path()}).ok());
    QSqlQuery q(QSqlDatabase::database(db.connectionName(), false));
    QVERIFY(q.exec(QStringLiteral("SELECT latitude, longitude FROM capture WHERE base_name = 'DSC_0003'")));
    QVERIFY(q.next());
    QVERIFY(std::abs(q.value(0).toDouble() - -25.954) < 1e-5);
    QVERIFY(std::abs(q.value(1).toDouble() - 153.105) < 1e-5);
}

void TestOrganise::renamedBaseNames()
{
    const QDateTime taken(QDate(2025, 10, 18), QTime(9, 30));
    QCOMPARE(OrganiseSession::renamedBase(QStringLiteral("Scarlet Robin"), QStringLiteral("Anakie, Victoria"), taken),
             QStringLiteral("Scarlet Robin - Anakie, Victoria, 2025-10-18"));
    QCOMPARE(OrganiseSession::renamedBase(QStringLiteral("Scarlet Robin"), QString(), taken),
             QStringLiteral("Scarlet Robin - 2025-10-18"));
    // Nothing a file system can't take.
    QCOMPARE(OrganiseSession::renamedBase(QStringLiteral("Robin?"), QStringLiteral("Mt. A/B: \"C\""), taken),
             QStringLiteral("Robin - Mt. A B C, 2025-10-18"));
    // Long names are cut to fit, keeping the place and date.
    const QString longName = OrganiseSession::renamedBase(QString(300, QLatin1Char('x')), QStringLiteral("Anakie"), taken);
    QVERIFY(longName.size() <= 200);
    QVERIFY(longName.endsWith(QStringLiteral(" - Anakie, 2025-10-18")));
}

void TestOrganise::burstsAreShotsInQuickSuccession()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    // 1000, 1001, 1002 (a burst), 1010 (alone), 1020, 1022 (a burst), 1030.
    int n = 0;
    for (qint64 t : {1000, 1001, 1002, 1010, 1020, 1022, 1030})
        writeShot(dir, QStringLiteral("DSC_%1.jpg").arg(n++, 4, 10, QLatin1Char('0')), t);
    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    const QList<Burst> b = s.bursts();
    QCOMPARE(b.size(), 2);
    QCOMPARE(b.at(0).first, 0);
    QCOMPARE(b.at(0).last, 2);
    QCOMPARE(b.at(0).size(), 3);
    QCOMPARE(b.at(1).first, 4);
    QCOMPARE(b.at(1).last, 5);
    QVERIFY(b.at(1).contains(5) && !b.at(1).contains(6));
    QCOMPARE(s.bursts(0).size(), 0);    // nothing in the same second
    QCOMPARE(s.bursts(10).size(), 1);   // everything within 10 s: one long burst
}

void TestOrganise::unsureAndNotesAreKeptOnTheRun()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    for (int i = 0; i < 6; ++i)
        writeShot(dir, QStringLiteral("DSC_%1.jpg").arg(i), 1000 + i * 100);
    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    s.setUnsure(0, true);                     // before any name: nothing to mark
    QCOMPARE(s.unsureCount(), 0);
    s.setName(1, QStringLiteral("Pterostylis nana"));
    s.setName(4, QStringLiteral("Scarlet Robin"));
    s.setUnsure(3, true);                     // photo 3 is in photo 1's run
    QVERIFY(s.isUnsure(1) && s.isUnsure(2) && s.isUnsure(3));
    QVERIFY(!s.isUnsure(4));
    QCOMPARE(s.nextUnsure(1), 1);             // wraps round to the only one
    RunNotes notes;
    notes.sex = QStringLiteral("Male");
    notes.lifeStage = QStringLiteral("Adult");
    notes.text = QStringLiteral("  on a fence post ");
    s.setNotes(5, notes);                     // photo 5 is in photo 4's run
    QCOMPARE(s.notesAt(4), notes);
    QCOMPARE(s.notesAt(4).summary(), QStringLiteral("Male · Adult · on a fence post"));
    QVERIFY(s.notesAt(2).isEmpty());
    QVERIFY(s.saveProgress());

    OrganiseSession again;
    again.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    again.loadProgress();
    QVERIFY(again.isUnsure(2));
    QVERIFY(!again.isUnsure(5));
    QCOMPARE(again.notesAt(5), notes);
    // Taking the name away takes its mark and notes too.
    again.setName(4, QString());
    QVERIFY(again.notesAt(4).isEmpty());
    again.setNotes(1, RunNotes{});            // empty notes are none
    again.setUnsure(1, false);
    QCOMPARE(again.unsureCount(), 0);
    QCOMPARE(again.nextUnsure(0), -1);
}

void TestOrganise::unsureRunsCanGoIntoCfFolders()
{
    QCOMPARE(OrganiseSession::uncertainName(QStringLiteral("Pterostylis nana")), QStringLiteral("Pterostylis cf. nana"));
    QCOMPARE(OrganiseSession::uncertainName(QStringLiteral("Caladenia carnea var. minor")),
             QStringLiteral("Caladenia cf. carnea var. minor"));
    QCOMPARE(OrganiseSession::uncertainName(QStringLiteral("Scarlet Robin")), QStringLiteral("cf. Scarlet Robin"));
    QCOMPARE(OrganiseSession::uncertainName(QStringLiteral("Pterostylis")), QStringLiteral("cf. Pterostylis"));

    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    for (int i = 0; i < 4; ++i)
        writeShot(dir, QStringLiteral("DSC_%1.jpg").arg(i), 1000 + i * 100);
    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    s.setName(0, QStringLiteral("Pterostylis nana"));
    s.setName(2, QStringLiteral("Pterostylis nana"));
    s.setUnsure(2, true);
    // Off: one folder, as before.
    QCOMPARE(s.plan().folders.size(), 1);
    // On: the sure run and the unsure one go apart.
    const OrganisePlan plan = s.plan(true);
    QCOMPARE(plan.folders.size(), 2);
    QCOMPARE(plan.folders.at(0).folderName, QStringLiteral("Pterostylis nana"));
    QCOMPARE(plan.folders.at(1).folderName, QStringLiteral("Pterostylis cf. nana"));
    QCOMPARE(plan.folders.at(1).items, (QList<int>{2, 3}));
}

void TestOrganise::sharperScoresHigher()
{
    // Fine detail, and the same blurred.
    QImage sharp(600, 400, QImage::Format_RGB32);
    for (int y = 0; y < sharp.height(); ++y)
        for (int x = 0; x < sharp.width(); ++x)
            sharp.setPixel(x, y, ((x / 3 + y / 3) % 2) ? qRgb(230, 220, 200) : qRgb(30, 40, 20));
    const QImage soft = sharp.scaled(150, 100, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                            .scaled(600, 400, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QVERIFY(sharpness(sharp) > sharpness(soft) * 5);
    QImage flat(600, 400, QImage::Format_RGB32);
    flat.fill(Qt::gray);
    QCOMPARE(sharpness(flat), 0.0);
    QCOMPARE(sharpness(QImage()), 0.0);
    // From a file.
    QTemporaryDir tmp;
    const QString path = QDir(tmp.path()).filePath(QStringLiteral("sharp.png"));
    QVERIFY(sharp.save(path));
    const std::optional<double> fromFile = sharpnessOfFile(path);
    QVERIFY(fromFile.has_value());
    QVERIFY(*fromFile > sharpness(soft));
    QVERIFY(!sharpnessOfFile(QDir(tmp.path()).filePath(QStringLiteral("missing.jpg"))).has_value());
}

void TestOrganise::notesAreWrittenIntoThePhotos()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.jpg"), 1000);   // a JPEG
    writeShot(dir, QStringLiteral("DSC_0002.NEF"), 2000);   // a RAW alone
    writeShot(dir, QStringLiteral("DSC_0003.NEF"), 3000);   // a RAW with a rated sidecar
    QVERIFY(inat::writeSidecarRating(dir.filePath(QStringLiteral("DSC_0003.xmp")), 3));
    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    QCOMPARE(s.count(), 3);
    RunNotes notes;
    notes.sex = QStringLiteral("Female");
    notes.alive = QStringLiteral("Alive");
    notes.text = QStringLiteral("feeding on <Banksia> & calling");
    QFile raw(dir.filePath(QStringLiteral("DSC_0002.NEF")));
    QVERIFY(raw.open(QIODevice::ReadOnly));
    const QByteArray rawBefore = raw.readAll();
    raw.close();
    const QDateTime jpegDate = QFileInfo(dir.filePath(QStringLiteral("DSC_0001.jpg"))).lastModified();

    for (int i = 0; i < 3; ++i) {
        QString created, error;
        QVERIFY2(OrganiseSession::writeNotes(s.items().at(i), notes, &created, &error), qPrintable(error));
        QCOMPARE(created.isEmpty(), i != 1);   // only the lone RAW needed a new sidecar
    }
    const QHash<QString, QString> expected{{QStringLiteral("sex"), QStringLiteral("Female")},
                                           {QStringLiteral("alive"), QStringLiteral("Alive")},
                                           {QStringLiteral("notes"), QStringLiteral("feeding on <Banksia> & calling")}};
    QCOMPARE(scan::readXmpNotes(dir.filePath(QStringLiteral("DSC_0001.jpg"))), expected);
    QCOMPARE(scan::readXmpNotes(dir.filePath(QStringLiteral("DSC_0002.xmp"))), expected);
    QCOMPARE(scan::readXmpNotes(dir.filePath(QStringLiteral("DSC_0003.xmp"))), expected);
    QCOMPARE(scan::readXmpRating(dir.filePath(QStringLiteral("DSC_0003.xmp"))).value_or(-1), 3);   // kept
    QCOMPARE(QFileInfo(dir.filePath(QStringLiteral("DSC_0001.jpg"))).lastModified(), jpegDate);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    QCOMPARE(raw.readAll(), rawBefore);   // the RAW untouched
    QVERIFY(scan::readXmpNotes(dir.filePath(QStringLiteral("nothing.xmp"))).isEmpty());
}

void TestOrganise::locationCanBeRemovedAgain()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.jpg"), 1000);   // a JPEG
    writeShot(dir, QStringLiteral("DSC_0002.NEF"), 2000);   // RAW + JPEG
    writeShot(dir, QStringLiteral("DSC_0002.jpg"), 2000);
    writeShot(dir, QStringLiteral("DSC_0003.NEF"), 3000);   // a RAW alone
    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    s.setName(0, QStringLiteral("Bar-shouldered Dove"));
    QFile raw(dir.filePath(QStringLiteral("DSC_0003.NEF")));
    QVERIFY(raw.open(QIODevice::ReadOnly));
    const QByteArray rawBefore = raw.readAll();
    raw.close();
    for (int i = 0; i < 3; ++i)
        QVERIFY(s.setLocation(i, -25.954, 153.105, geo::GeotagWriter::RawMode::Sidecar).ok());
    const QDateTime taken = s.items().at(0).taken;
    for (int i = 0; i < 3; ++i) {
        QVERIFY(s.items().at(i).hasGps());
        const geo::GeotagWriter::Result r = s.clearLocation(i, false);
        QVERIFY2(r.ok(), qPrintable(r.failures.join(QLatin1Char(';'))));
        QVERIFY(!s.items().at(i).hasGps());
    }
    // Out of the JPEGs and the sidecars -- which stay, as do the photos' dates.
    QVERIFY(!scan::readJpegExif(dir.filePath(QStringLiteral("DSC_0001.jpg"))).hasGps());
    QVERIFY(!scan::readJpegExif(dir.filePath(QStringLiteral("DSC_0002.jpg"))).hasGps());
    QVERIFY(QFile::exists(dir.filePath(QStringLiteral("DSC_0003.xmp"))));
    QVERIFY(!scan::readXmpGps(dir.filePath(QStringLiteral("DSC_0003.xmp"))).hasGps());
    QCOMPARE(s.items().at(0).taken, taken);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    QCOMPARE(raw.readAll(), rawBefore);   // the RAW untouched
    raw.close();
    // Removing what isn't there is nothing, not a failure.
    QVERIFY(s.clearLocation(0, false).ok());

    // Opened again: no locations, and the shots are still recognised.
    OrganiseSession again;
    again.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    again.loadProgress();
    for (int i = 0; i < 3; ++i)
        QVERIFY(!again.items().at(i).hasGps());
    QCOMPARE(again.nameAt(0), QStringLiteral("Bar-shouldered Dove"));
    // ...and one can be set again.
    QVERIFY(again.setLocation(0, 51.5, -0.1278, geo::GeotagWriter::RawMode::Sidecar).ok());
    QVERIFY(std::abs(*again.items().at(0).latitude - 51.5) < 1e-5);
}

void TestOrganise::gpxTrackChoiceIsKeptWithTheFolder()
{
    QTemporaryDir tmp, elsewhere;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.JPG"), 1000);
    const QString progress = dir.filePath(QLatin1String(OrganiseSession::kProgressFile));
    auto open = [&](OrganiseSession &s) {
        s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
        s.loadProgress();
    };
    {
        OrganiseSession s;
        open(s);
        QVERIFY(s.gpxPath().isEmpty());   // none in the folder
        QVERIFY(OrganiseSession::gpxFilesIn(tmp.path()).isEmpty());
    }
    // The folder's only .gpx file is taken without asking -- and isn't a photo.
    writeShot(dir, QStringLiteral("2015-09-19_17-43-20.gpx"), 900);
    const QString inFolder = dir.absoluteFilePath(QStringLiteral("2015-09-19_17-43-20.gpx"));
    {
        OrganiseSession s;
        open(s);
        QCOMPARE(s.count(), 1);
        QCOMPARE(s.gpxPath(), inFolder);
        QCOMPARE(s.gpxOffsetSeconds(), 0);
        QVERIFY(!QFile::exists(progress));   // found, not chosen: nothing to keep
        // A clock correction is the user's choice: kept, though no photo is named.
        s.setGpx(inFolder, -3600);
        QVERIFY(QFile::exists(progress));
    }
    {
        OrganiseSession s;
        open(s);
        QCOMPARE(s.gpxPath(), inFolder);
        QCOMPARE(s.gpxOffsetSeconds(), -3600);
        // Starting the naming again leaves the track.
        s.setName(0, QStringLiteral("Scarlet Robin"));
        s.saveProgress();
        s.clearProgress();
        QVERIFY(s.nameAt(0).isEmpty());
        QCOMPARE(s.gpxPath(), inFolder);
    }
    // A track kept somewhere else, and a second one in the folder: the choice holds.
    const QString outside = QDir(elsewhere.path()).absoluteFilePath(QStringLiteral("trip.gpx"));
    writeShot(QDir(elsewhere.path()), QStringLiteral("trip.gpx"), 900);
    writeShot(dir, QStringLiteral("another.gpx"), 900);
    {
        OrganiseSession s;
        open(s);
        QCOMPARE(s.gpxPath(), inFolder);
        QCOMPARE(s.gpxOffsetSeconds(), -3600);
        s.setGpx(outside, 7200);
    }
    {
        OrganiseSession s;
        open(s);
        QCOMPARE(s.gpxPath(), outside);
        QCOMPARE(s.gpxOffsetSeconds(), 7200);
        s.setGpx(QString(), 7200);   // removed
        QVERIFY(s.gpxPath().isEmpty());
        QCOMPARE(s.gpxOffsetSeconds(), 0);
    }
    {
        // Removed stays removed, though the folder has tracks in it.
        OrganiseSession s;
        open(s);
        QVERIFY(s.gpxPath().isEmpty());
        QCOMPARE(OrganiseSession::gpxFilesIn(tmp.path()).size(), 2);
    }
    // The files themselves were never touched.
    QVERIFY(QFile::exists(inFolder));
    QVERIFY(QFile::exists(outside));
}

void TestOrganise::organiseRenamesShotsTogetherAndUndoPutsNamesBack()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.NEF"), 1000);
    writeShot(dir, QStringLiteral("DSC_0001.JPG"), 1000);
    writeShot(dir, QStringLiteral("DSC_0001.NEF.xmp"), 1000);
    writeShot(dir, QStringLiteral("DSC_0002.NEF"), 2000);   // RAW only
    writeShot(dir, QStringLiteral("DSC_0003.JPG"), 3000);   // JPEG only
    writeShot(dir, QStringLiteral("DSC_0004.NEF"), 4000);

    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    QCOMPARE(s.count(), 4);
    s.setName(0, QStringLiteral("Scarlet Robin"));
    s.setRejected(3, true);
    QList<ShotMove> moves = movesFor(s);
    const QString base = QStringLiteral("Scarlet Robin - Anakie, Victoria, 2025-10-18");
    for (ShotMove &m : moves) {
        if (m.folderName == QLatin1String("Scarlet Robin"))
            m.newBaseName = base;
    }
    const OrganiseMover::Result r = OrganiseMover::execute(tmp.path(), moves);
    QVERIFY2(r.failures.isEmpty(), qPrintable(r.failures.join(QLatin1Char('\n'))));
    QCOMPARE(r.moved, 4);
    // One shot's files share one name; the next shots are numbered in order,
    // never sharing a number though their extensions differ.
    const QDir robin(dir.filePath(QStringLiteral("Scarlet Robin")));
    QVERIFY(robin.exists(base + QStringLiteral(".NEF")));
    QVERIFY(robin.exists(base + QStringLiteral(".JPG")));
    QVERIFY(robin.exists(base + QStringLiteral(".NEF.xmp")));
    QVERIFY(robin.exists(base + QStringLiteral(" (2).NEF")));
    QVERIFY(robin.exists(base + QStringLiteral(" (3).JPG")));
    QVERIFY(!robin.exists(base + QStringLiteral(" (2).JPG")));
    QVERIFY(dir.exists(QStringLiteral("Rejects/DSC_0004.NEF")));   // rejects keep their names

    const OrganiseMover::Result back = OrganiseMover::undo(tmp.path());
    QVERIFY(back.failures.isEmpty());
    for (const char *f : {"DSC_0001.NEF", "DSC_0001.JPG", "DSC_0001.NEF.xmp", "DSC_0002.NEF", "DSC_0003.JPG",
                          "DSC_0004.NEF"})
        QVERIFY2(dir.exists(QLatin1String(f)), f);
    QVERIFY(!dir.exists(QStringLiteral("Scarlet Robin")));
}

void TestOrganise::renamingOnlyLeavesThePhotosWhereTheyAre()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    writeShot(dir, QStringLiteral("DSC_0001.NEF"), 1000);
    writeShot(dir, QStringLiteral("DSC_0001.JPG"), 1000);
    writeShot(dir, QStringLiteral("DSC_0001.NEF.xmp"), 1000);
    writeShot(dir, QStringLiteral("DSC_0002.NEF"), 2000);
    writeShot(dir, QStringLiteral("DSC_0003.JPG"), 3000);   // a reject: left alone
    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    s.setName(0, QStringLiteral("Scarlet Robin"));
    s.setBest(1, true);
    s.setRejected(2, true);
    QVERIFY(s.saveProgress());
    // As Organise does it: the named runs' shots into no folder, with new names; rejects not moved.
    const QString base = QStringLiteral("Scarlet Robin - Anakie, Victoria, 2025-10-18");
    QList<ShotMove> moves;
    for (const FolderMove &f : s.plan().folders)
        for (int i : f.items)
            moves.append({s.items().at(i).baseName, s.items().at(i).files, QString(), base});
    QHash<QString, QString> renamed;
    const OrganiseMover::Result r = OrganiseMover::execute(tmp.path(), moves, &renamed);
    QVERIFY2(r.failures.isEmpty(), qPrintable(r.failures.join(QLatin1Char('\n'))));
    QCOMPARE(r.moved, 2);
    // Still here, renamed, the shot's files together; the second numbered.
    for (const QString &n : {base + QStringLiteral(".NEF"), base + QStringLiteral(".JPG"), base + QStringLiteral(".NEF.xmp"),
                             base + QStringLiteral(" (2).NEF"), QStringLiteral("DSC_0003.JPG")})
        QVERIFY2(dir.exists(n), qPrintable(n));
    QVERIFY(!dir.exists(QStringLiteral("DSC_0001.NEF")));
    QCOMPARE(dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot), QStringList());   // no folders made
    QCOMPARE(renamed.value(QStringLiteral("DSC_0001")), base);
    QCOMPARE(renamed.value(QStringLiteral("DSC_0002")), base + QStringLiteral(" (2)"));

    // Opened again, the photos keep their names, best shot and reject.
    QVERIFY(s.carryProgressTo(renamed));
    OrganiseSession again;
    again.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    again.loadProgress();
    QCOMPARE(again.count(), 3);
    int robin = -1, second = -1;
    for (int i = 0; i < again.count(); ++i) {
        if (again.items().at(i).baseName == base)
            robin = i;
        if (again.items().at(i).baseName == base + QStringLiteral(" (2)"))
            second = i;
    }
    QVERIFY(robin >= 0 && second >= 0);
    QCOMPARE(again.nameAt(robin), QStringLiteral("Scarlet Robin"));
    QVERIFY(again.isBest(second));
    QCOMPARE(again.runName(second), QStringLiteral("Scarlet Robin"));

    // Undo: the old names back, and with them the progress.
    const OrganiseMover::UndoPreview preview = OrganiseMover::previewUndo(tmp.path());
    QCOMPARE(preview.shots, 2);
    QCOMPARE(preview.folders.size(), 1);
    const OrganiseMover::Result back = OrganiseMover::undo(tmp.path());
    QVERIFY(back.failures.isEmpty());
    for (const char *f : {"DSC_0001.NEF", "DSC_0001.JPG", "DSC_0001.NEF.xmp", "DSC_0002.NEF", "DSC_0003.JPG"})
        QVERIFY2(dir.exists(QLatin1String(f)), f);
    OrganiseSession undone;
    undone.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    undone.loadProgress();
    QCOMPARE(undone.nameAt(0), QStringLiteral("Scarlet Robin"));
    QVERIFY(undone.isRejected(2));
}

void TestOrganise::neverOverwrites()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    QDir().mkpath(dir.filePath(QStringLiteral("Flame Robin")));
    writeShot(QDir(dir.filePath(QStringLiteral("Flame Robin"))), QStringLiteral("DSC_0001.JPG"), 10);
    writeShot(dir, QStringLiteral("DSC_0001.NEF"), 1000);
    writeShot(dir, QStringLiteral("DSC_0001.JPG"), 1000);

    OrganiseSession s;
    s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    s.setName(0, QStringLiteral("Flame Robin"));
    const OrganiseMover::Result r = OrganiseMover::execute(tmp.path(), movesFor(s));
    QVERIFY(r.failures.isEmpty());
    // The JPEG's name was taken, so the whole shot became "DSC_0001 (2)".
    QVERIFY(dir.exists(QStringLiteral("Flame Robin/DSC_0001 (2).NEF")));
    QVERIFY(dir.exists(QStringLiteral("Flame Robin/DSC_0001 (2).JPG")));
    QFile kept(dir.filePath(QStringLiteral("Flame Robin/DSC_0001.JPG")));
    QVERIFY(kept.open(QIODevice::ReadOnly));
    QCOMPARE(QDateTime(kept.fileTime(QFileDevice::FileModificationTime)).toSecsSinceEpoch(), qint64(10));
    QVERIFY(OrganiseMover::undo(tmp.path()).failures.isEmpty());
    QVERIFY(dir.exists(QStringLiteral("DSC_0001.NEF")));
    QVERIFY(dir.exists(QStringLiteral("Flame Robin/DSC_0001.JPG")));   // the folder wasn't ours: kept
}

// Undo is a whole organise -- every folder of it -- and each one in turn,
// most recent first; the preview says exactly what goes back.
void TestOrganise::undoTakesBackOneWholeOrganiseAtATime()
{
    QTemporaryDir tmp;
    const QDir dir(tmp.path());
    for (int i = 1; i <= 6; ++i)
        writeShot(dir, QStringLiteral("DSC_000%1.NEF").arg(i), 1000 * i);
    writeShot(dir, QStringLiteral("DSC_0002.JPG"), 2000);   // a pair: one photo

    OrganiseSession first;
    first.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    first.setName(0, QStringLiteral("Flame Robin"));
    first.setName(2, QStringLiteral("Willie Wagtail"));
    first.setName(4, QString());   // nothing more named: 0-3 move, 4-5 stay
    QList<ShotMove> moves = movesFor(first);
    moves.erase(std::remove_if(moves.begin(), moves.end(), [](const ShotMove &m) {
                    return m.baseName == QLatin1String("DSC_0005") || m.baseName == QLatin1String("DSC_0006");
                }),
                moves.end());
    QCOMPARE(OrganiseMover::execute(tmp.path(), moves).moved, 4);

    OrganiseSession second;
    second.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
    QCOMPARE(second.count(), 2);
    second.setName(0, QStringLiteral("Superb Fairywren"));
    QCOMPARE(OrganiseMover::execute(tmp.path(), movesFor(second)).moved, 2);

    // Most recent first: just the fairywrens.
    OrganiseMover::UndoPreview preview = OrganiseMover::previewUndo(tmp.path());
    QCOMPARE(preview.folders.size(), 1);
    QCOMPARE(preview.folders.first().name, QStringLiteral("Superb Fairywren"));
    QCOMPARE(preview.shots, 2);
    QCOMPARE(preview.earlier, 1);
    QVERIFY(preview.when.isValid());
    QCOMPARE(OrganiseMover::undo(tmp.path()).moved, 2);
    QVERIFY(dir.exists(QStringLiteral("DSC_0005.NEF")));
    QVERIFY(dir.exists(QStringLiteral("Flame Robin/DSC_0001.NEF")));   // the first organise stands

    // Then the first one, both folders of it.
    preview = OrganiseMover::previewUndo(tmp.path());
    QCOMPARE(preview.folders.size(), 2);
    QCOMPARE(preview.folders.at(0).name, QStringLiteral("Flame Robin"));
    QCOMPARE(preview.folders.at(0).shots, 2);
    QCOMPARE(preview.folders.at(0).files, 3);   // DSC_0002 is NEF + JPG
    QCOMPARE(preview.folders.at(1).name, QStringLiteral("Willie Wagtail"));
    QCOMPARE(preview.earlier, 0);

    // A file moved away since is counted, and left alone.
    QVERIFY(QFile::rename(dir.filePath(QStringLiteral("Willie Wagtail/DSC_0004.NEF")),
                          dir.filePath(QStringLiteral("elsewhere.NEF"))));
    QCOMPARE(OrganiseMover::previewUndo(tmp.path()).missing, 1);
    const OrganiseMover::Result r = OrganiseMover::undo(tmp.path());
    QCOMPARE(r.moved, 3);
    QCOMPARE(r.failures.size(), 1);
    QVERIFY(dir.exists(QStringLiteral("DSC_0002.JPG")));
    QVERIFY(dir.exists(QStringLiteral("elsewhere.NEF")));
    QVERIFY(!dir.exists(QStringLiteral("Flame Robin")));
    QVERIFY(!OrganiseMover::canUndo(tmp.path()));
}

// Rename the rejects: "REJECT - " names (never twice), where they are or in
// Rejects, the shot's files together; still rejects; Undo puts names back.
void TestOrganise::rejectsRenamedWhereTheyAreOrInRejects()
{
    QCOMPARE(OrganiseSession::rejectBase(QStringLiteral("DSC_1240")), QStringLiteral("REJECT - DSC_1240"));
    QCOMPARE(OrganiseSession::rejectBase(QStringLiteral("REJECT - DSC_1240")), QStringLiteral("REJECT - DSC_1240"));
    QCOMPARE(OrganiseSession::rejectBase(QStringLiteral("reject - DSC_1240")), QStringLiteral("reject - DSC_1240"));

    for (const bool inPlace : {true, false}) {
        QTemporaryDir tmp;
        const QDir dir(tmp.path());
        writeShot(dir, QStringLiteral("DSC_0001.NEF"), 1000);
        writeShot(dir, QStringLiteral("DSC_0002.NEF"), 2000);
        writeShot(dir, QStringLiteral("DSC_0002.JPG"), 2000);
        OrganiseSession s;
        s.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
        s.setName(0, QStringLiteral("Scarlet Robin"));
        s.setRejected(1, true);
        QVERIFY(s.saveProgress());
        const Item &reject = s.items().at(1);
        const QList<ShotMove> moves{{reject.baseName, reject.files,
                                     inPlace ? QString() : QLatin1String(OrganiseSession::kRejectsFolder),
                                     OrganiseSession::rejectBase(reject.baseName)}};
        QHash<QString, QString> renamed;
        const OrganiseMover::Result r = OrganiseMover::execute(tmp.path(), moves, &renamed);
        QVERIFY2(r.failures.isEmpty(), qPrintable(r.failures.join(QLatin1Char('\n'))));
        const QDir where(inPlace ? tmp.path() : dir.filePath(QStringLiteral("Rejects")));
        QVERIFY(where.exists(QStringLiteral("REJECT - DSC_0002.NEF")));
        QVERIFY(where.exists(QStringLiteral("REJECT - DSC_0002.JPG")));
        QVERIFY(!dir.exists(QStringLiteral("DSC_0002.NEF")));
        if (inPlace) {
            QVERIFY(s.carryProgressTo(renamed));
            OrganiseSession again;
            again.setItems(tmp.path(), OrganiseSession::scanFolder(tmp.path()));
            again.loadProgress();
            int at = -1;
            for (int i = 0; i < again.count(); ++i)
                if (again.items().at(i).baseName == QLatin1String("REJECT - DSC_0002"))
                    at = i;
            QVERIFY2(at >= 0, qPrintable(baseNames(again.items()).join(QLatin1Char(','))));
            QVERIFY(again.isRejected(at));   // still a reject here
        }
        const OrganiseMover::Result back = OrganiseMover::undo(tmp.path());
        QVERIFY(back.failures.isEmpty());
        QVERIFY(dir.exists(QStringLiteral("DSC_0002.NEF")));
        QVERIFY(dir.exists(QStringLiteral("DSC_0002.JPG")));
        QVERIFY(!dir.exists(QStringLiteral("REJECT - DSC_0002.NEF")));
    }
}

QTEST_GUILESS_MAIN(TestOrganise)
#include "tst_organise.moc"
