// Finding photos moved or renamed outside PhotoLife, and pointing the
// catalogue at them again: by content, keeping species and best shots; what
// can't be found stays missing, to be removed.

#include "TestHome.h"

#include "db/Database.h"
#include "scan/CatalogueMaintenance.h"
#include "scan/MissingPhotoFinder.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

using namespace pl;
using scan::CatalogueMaintenance;
using scan::MissingPhotoFinder;

class TestMissingPhotoFinder : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<Database> m_db;
    QString m_lib;     // the library folder
    QString m_away;    // a folder outside it

    QSqlDatabase db() const { return QSqlDatabase::database(m_db->connectionName(), false); }

    // A file with `content`, catalogued (folder, capture, rendition with its
    // hash and size) at `path`; returns the capture id.
    int catalogue(const QString &path, const QByteArray &content, const QString &kind = QStringLiteral("jpeg"),
                  int captureId = 0)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(content);
        f.close();
        QSqlQuery q(db());
        q.prepare(QStringLiteral("INSERT INTO folder (path, name, depth) VALUES (?, ?, 0) ON CONFLICT(path) DO NOTHING"));
        q.addBindValue(QFileInfo(path).absolutePath());
        q.addBindValue(QFileInfo(path).dir().dirName());
        q.exec();
        if (captureId == 0) {
            q.prepare(QStringLiteral("INSERT INTO capture (folder_id, base_name) "
                                     "VALUES ((SELECT id FROM folder WHERE path = ?), ?)"));
            q.addBindValue(QFileInfo(path).absolutePath());
            q.addBindValue(QFileInfo(path).completeBaseName());
            [&] { QVERIFY(q.exec()); }();
            captureId = q.lastInsertId().toInt();
        }
        q.prepare(QStringLiteral("INSERT INTO rendition (capture_id, path, kind, ext, content_hash, file_size) "
                                 "VALUES (?, ?, ?, ?, ?, ?)"));
        q.addBindValue(captureId);
        q.addBindValue(path);
        q.addBindValue(kind);
        q.addBindValue(QFileInfo(path).suffix().toLower());
        q.addBindValue(QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex()));
        q.addBindValue(content.size());
        [&] { QVERIFY(q.exec()); }();
        return captureId;
    }

    static void move(const QString &from, const QString &to)
    {
        QDir().mkpath(QFileInfo(to).absolutePath());
        QVERIFY(QFile::rename(from, to));
    }

    QString value(const QString &sql) const
    {
        QSqlQuery q(db());
        q.exec(sql);
        return q.next() ? q.value(0).toString() : QString();
    }

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        testhome::use(m_dir.filePath(QStringLiteral("home")));
        const QString root = m_dir.filePath(QStringLiteral("run%1").arg(QDateTime::currentMSecsSinceEpoch()));
        m_lib = root + QStringLiteral("/Library");
        m_away = root + QStringLiteral("/Elsewhere");
        m_db = std::make_unique<Database>();
        QVERIFY2(m_db->open(root + QStringLiteral("/catalogue.db")), qPrintable(m_db->error()));
    }
    void cleanup() { m_db.reset(); }

    void findsMovedAndRenamedByContent()
    {
        const int moved = catalogue(m_lib + QStringLiteral("/Riddells Creek/DSC_3388.NEF"), "raw bytes of 3388", "raw");
        const int renamed = catalogue(m_lib + QStringLiteral("/Jollys Road/DSC_0001.JPG"), "jpeg bytes of 0001");
        const int deleted = catalogue(m_lib + QStringLiteral("/Jollys Road/DSC_0002.JPG"), "jpeg bytes of 0002");
        const int kept = catalogue(m_lib + QStringLiteral("/Jollys Road/DSC_0003.JPG"), "jpeg bytes of 0003");
        // Its species and best shot, to keep.
        QSqlQuery(db()).exec(QStringLiteral("INSERT INTO taxon (inat_id, name, rank) VALUES (901, 'Corvus mellori', 'species')"));
        QSqlQuery(db()).exec(QStringLiteral("INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status, decided_by) "
                                            "VALUES (%1, (SELECT id FROM taxon WHERE inat_id = 901), 'manual', 1, 'confirmed', 'user')")
                                 .arg(moved));
        QSqlQuery(db()).exec(QStringLiteral("INSERT INTO best_shot (capture_id) VALUES (%1)").arg(moved));

        // Outside PhotoLife: the folder renamed and moved out of the library,
        // a file renamed (and moved), one deleted.
        move(m_lib + QStringLiteral("/Riddells Creek/DSC_3388.NEF"),
             m_away + QStringLiteral("/Riddells Creek - Pyrete Ranges/DSC_3388.NEF"));
        move(m_lib + QStringLiteral("/Jollys Road/DSC_0001.JPG"), m_away + QStringLiteral("/Sorted/Robin 1.jpg"));
        QVERIFY(QFile::remove(m_lib + QStringLiteral("/Jollys Road/DSC_0002.JPG")));
        // A look-alike of a different size, and a non-photo, are passed over.
        QFile other(m_away + QStringLiteral("/Sorted/notes.txt"));
        other.open(QIODevice::WriteOnly);
        other.write("jpeg bytes of 0002");
        other.close();

        CatalogueMaintenance maint(m_db->connectionName());
        const auto missing = maint.capturesWithMissingFiles();
        QCOMPARE(missing.size(), 3);
        QCOMPARE(missing.first().missingFiles.size(), 1);
        QVERIFY(missing.first().missingFiles.first().size > 0);
        QCOMPARE(MissingPhotoFinder::startFolder(missing), m_lib);

        // From where the library is, they aren't found; from above it, two are.
        QCOMPARE(MissingPhotoFinder::search(missing, m_lib).found.size(), 0);
        const auto result = MissingPhotoFinder::search(missing, QFileInfo(m_lib).path());
        QCOMPARE(result.found.size(), 2);
        QVERIFY(!result.cancelled);

        const auto relinked = MissingPhotoFinder::relink(m_db->connectionName(), missing, result.found, {m_lib});
        QVERIFY2(relinked.error.isEmpty(), qPrintable(relinked.error));
        QCOMPARE(relinked.photos, 2);
        QCOMPARE(relinked.files, 2);
        QCOMPARE(relinked.stillMissing, QList<int>{deleted});

        // The same photos, where they are now, with what they had.
        QCOMPARE(value(QStringLiteral("SELECT r.path FROM rendition r WHERE r.capture_id = %1").arg(moved)),
                 m_away + QStringLiteral("/Riddells Creek - Pyrete Ranges/DSC_3388.NEF"));
        QCOMPARE(value(QStringLiteral("SELECT f.path FROM capture c JOIN folder f ON f.id = c.folder_id WHERE c.id = %1").arg(moved)),
                 m_away + QStringLiteral("/Riddells Creek - Pyrete Ranges"));
        QCOMPARE(value(QStringLiteral("SELECT COUNT(*) FROM capture_match WHERE capture_id = %1").arg(moved)), QStringLiteral("1"));
        QCOMPARE(value(QStringLiteral("SELECT COUNT(*) FROM best_shot WHERE capture_id = %1").arg(moved)), QStringLiteral("1"));
        QCOMPARE(value(QStringLiteral("SELECT base_name FROM capture WHERE id = %1").arg(renamed)), QStringLiteral("Robin 1"));
        QVERIFY(!value(QStringLiteral("SELECT last_seen FROM capture WHERE id = %1").arg(renamed)).isEmpty());
        QCOMPARE(value(QStringLiteral("SELECT COUNT(*) FROM capture WHERE id = %1").arg(kept)), QStringLiteral("1"));

        // Only the deleted one is missing now.
        const auto after = maint.capturesWithMissingFiles();
        QCOMPARE(after.size(), 1);
        QCOMPARE(after.first().captureId, deleted);
    }

    // A RAW found without its JPEG: re-linked, and the JPEG row dropped so the
    // grid doesn't show the gone one.
    void rawFoundWithoutItsJpeg()
    {
        const int id = catalogue(m_lib + QStringLiteral("/Day/DSC_5.NEF"), "raw 5", "raw");
        catalogue(m_lib + QStringLiteral("/Day/DSC_5.JPG"), "jpeg 5", "jpeg", id);
        move(m_lib + QStringLiteral("/Day/DSC_5.NEF"), m_away + QStringLiteral("/Day 2/DSC_5.NEF"));
        QVERIFY(QFile::remove(m_lib + QStringLiteral("/Day/DSC_5.JPG")));
        CatalogueMaintenance maint(m_db->connectionName());
        const auto missing = maint.capturesWithMissingFiles();
        QCOMPARE(missing.size(), 1);
        QCOMPARE(missing.first().missingFiles.size(), 2);
        const auto result = MissingPhotoFinder::search(missing, m_away);
        const auto relinked = MissingPhotoFinder::relink(m_db->connectionName(), missing, result.found, {m_lib});
        QCOMPARE(relinked.photos, 1);
        QCOMPARE(value(QStringLiteral("SELECT COUNT(*) FROM rendition WHERE capture_id = %1").arg(id)), QStringLiteral("1"));
        QCOMPARE(value(QStringLiteral("SELECT kind FROM rendition WHERE capture_id = %1").arg(id)), QStringLiteral("raw"));
        QVERIFY(maint.capturesWithMissingFiles().isEmpty());
    }

    // A found file that's in the catalogue already, as another photo, isn't
    // re-linked: the missing one stays missing, to be removed.
    void alreadyCataloguedIsLeft()
    {
        const int old = catalogue(m_lib + QStringLiteral("/A/DSC_9.JPG"), "same bytes");
        move(m_lib + QStringLiteral("/A/DSC_9.JPG"), m_lib + QStringLiteral("/B/DSC_9.JPG"));
        // A rescan of B catalogued it again, as a new photo.
        QSqlQuery(db()).exec(QStringLiteral("INSERT INTO folder (path, name, depth) VALUES ('%1', 'B', 1)").arg(m_lib + QStringLiteral("/B")));
        QSqlQuery(db()).exec(QStringLiteral("INSERT INTO capture (folder_id, base_name) VALUES ((SELECT id FROM folder WHERE path = '%1'), 'DSC_9')").arg(m_lib + QStringLiteral("/B")));
        QSqlQuery(db()).exec(QStringLiteral("INSERT INTO rendition (capture_id, path, kind, ext) VALUES ((SELECT MAX(id) FROM capture), '%1', 'jpeg', 'jpg')").arg(m_lib + QStringLiteral("/B/DSC_9.JPG")));
        CatalogueMaintenance maint(m_db->connectionName());
        const auto missing = maint.capturesWithMissingFiles();
        QCOMPARE(missing.size(), 1);
        const auto result = MissingPhotoFinder::search(missing, m_lib);
        QCOMPARE(result.found.size(), 1);
        const auto relinked = MissingPhotoFinder::relink(m_db->connectionName(), missing, result.found, {m_lib});
        QCOMPARE(relinked.photos, 0);
        QCOMPARE(relinked.alreadyCatalogued, 1);
        QCOMPARE(relinked.stillMissing, QList<int>{old});
    }

    void cancelStopsTheSearch()
    {
        catalogue(m_lib + QStringLiteral("/C/DSC_1.JPG"), "c1");
        move(m_lib + QStringLiteral("/C/DSC_1.JPG"), m_away + QStringLiteral("/C/DSC_1.JPG"));
        CatalogueMaintenance maint(m_db->connectionName());
        const auto missing = maint.capturesWithMissingFiles();
        std::atomic_bool cancel{true};
        const auto result = MissingPhotoFinder::search(missing, m_away, &cancel);
        QVERIFY(result.cancelled);
        QCOMPARE(result.found.size(), 0);
        int calls = 0;
        const auto full = MissingPhotoFinder::search(missing, m_away, nullptr,
                                                     [&](int, int, int) { ++calls; });
        QCOMPARE(full.found.size(), 1);
        QVERIFY(calls > 0);
    }
};

QTEST_MAIN(TestMissingPhotoFinder)
#include "tst_missingphotofinder.moc"
