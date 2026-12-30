#include <QtTest>

#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "catalogue/RejectStore.h"
#include "db/Database.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"

#include "PgTestDsn.h"

using namespace pl;
using namespace pl::catalogue;
using namespace pl::scan;

namespace {

void writeFile(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(bytes);
}

} // namespace

class TestRejectStore : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void rejectHidesAndKeepBringsBack();
    void renamedFilesGetTheirNamesBack();
    void renamedRejectsStayThroughARescan();
    void clauseOnPostgres();

private:
    int scalar(const QString &sql) const
    {
        QSqlQuery q(QSqlDatabase::database(m_db->connectionName(), false));
        return q.exec(sql) && q.next() ? q.value(0).toInt() : -1;
    }
    QString str(const QString &sql) const
    {
        QSqlQuery q(QSqlDatabase::database(m_db->connectionName(), false));
        return q.exec(sql) && q.next() ? q.value(0).toString() : QString();
    }
    int idOf(const QString &base) const
    {
        return scalar(QStringLiteral("SELECT id FROM capture WHERE base_name = '%1'").arg(base));
    }
    void sync()
    {
        CatalogueWriter writer(m_db->connectionName());
        const ScanSummary s = writer.sync(FileScanner().scan({m_root}), {m_root});
        QVERIFY2(s.ok(), qPrintable(s.error));
    }

    std::unique_ptr<QTemporaryDir> m_tmp;
    QString m_root;
    QString m_day;
    std::unique_ptr<Database> m_db;
};

void TestRejectStore::init()
{
    m_tmp = std::make_unique<QTemporaryDir>();
    m_root = m_tmp->filePath(QStringLiteral("Library"));
    m_day = m_root + QStringLiteral("/Day");
    writeFile(m_day + QStringLiteral("/Flame Robin - Anakie 18-10-2025.jpg"), "robin-jpeg");
    writeFile(m_day + QStringLiteral("/Flame Robin - Anakie 18-10-2025.nef"), "robin-raw");
    writeFile(m_day + QStringLiteral("/Flame Robin - Anakie 18-10-2025.nef.xmp"), "<x/>");
    writeFile(m_day + QStringLiteral("/DSC_0002.jpg"), "two");
    writeFile(m_day + QStringLiteral("/DSC_0003.jpg"), "three");
    m_db = std::make_unique<Database>();
    QVERIFY2(m_db->open(QStringLiteral(":memory:")), qPrintable(m_db->error()));
    sync();
    QCOMPARE(scalar(QStringLiteral("SELECT COUNT(*) FROM capture")), 3);
}

void TestRejectStore::cleanup()
{
    m_db.reset();
    m_tmp.reset();
}

// Marked, hidden from queries that ask, files untouched; keep() unmarks.
void TestRejectStore::rejectHidesAndKeepBringsBack()
{
    RejectStore store(m_db->connectionName());
    const int two = idOf(QStringLiteral("DSC_0002"));
    const int three = idOf(QStringLiteral("DSC_0003"));
    RejectStore::Outcome out = store.reject({two, three}, false);
    QCOMPARE(out.changed, 2);
    QCOMPARE(out.renamed, 0);
    QVERIFY(store.isRejected(two));
    QCOMPARE(store.rejectedAmong({two, three, idOf(QStringLiteral("Flame Robin - Anakie 18-10-2025"))}),
             (QSet<int>{two, three}));
    QVERIFY(store.renamedFrom(two).isEmpty());
    QVERIFY(QFile::exists(m_day + QStringLiteral("/DSC_0002.jpg")));
    QCOMPARE(scalar(QStringLiteral("SELECT COUNT(*) FROM capture c WHERE ")
                    + RejectStore::notRejectedClause(QStringLiteral("c.id"))),
             1);
    QCOMPARE(scalar(QStringLiteral("SELECT COUNT(*) FROM capture c WHERE ")
                    + RejectStore::rejectedClause(QStringLiteral("c.id"))),
             2);
    QCOMPARE(store.reject({two}, false).changed, 0);   // already one

    out = store.keep({two});
    QCOMPARE(out.changed, 1);
    QVERIFY(!store.isRejected(two));
    QVERIFY(store.isRejected(three));
    QCOMPARE(store.keep({two}).changed, 0);
}

// Renamed "REJECT - ...": RAW, JPEG and sidecar together, the catalogue
// following, the photo's own name kept; keep() names them back.
void TestRejectStore::renamedFilesGetTheirNamesBack()
{
    RejectStore store(m_db->connectionName());
    const QString base = QStringLiteral("Flame Robin - Anakie 18-10-2025");
    const int robin = idOf(base);
    const QString nameBefore = str(QStringLiteral("SELECT name_text FROM capture WHERE id = %1").arg(robin));
    QCOMPARE(nameBefore, QStringLiteral("Flame Robin"));

    RejectStore::Outcome out = store.reject({robin}, true);
    QCOMPARE(out.changed, 1);
    QCOMPARE(out.renamed, 1);
    QVERIFY(out.failures.isEmpty());
    const QString rejected = QStringLiteral("REJECT - ") + base;
    for (const QString &ext : {QStringLiteral(".jpg"), QStringLiteral(".nef"), QStringLiteral(".nef.xmp")}) {
        QVERIFY2(QFile::exists(m_day + QLatin1Char('/') + rejected + ext), qPrintable(ext));
        QVERIFY(!QFile::exists(m_day + QLatin1Char('/') + base + ext));
    }
    QCOMPARE(store.renamedFrom(robin), base);
    QCOMPARE(str(QStringLiteral("SELECT base_name FROM capture WHERE id = %1").arg(robin)), rejected);
    QCOMPARE(str(QStringLiteral("SELECT name_text FROM capture WHERE id = %1").arg(robin)), nameBefore);
    QCOMPARE(scalar(QStringLiteral("SELECT COUNT(*) FROM rendition WHERE capture_id = %1 AND path LIKE '%REJECT - %'")
                        .arg(robin)),
             2);

    // Meanwhile another photo took its old JPEG name: the next free "(n)".
    writeFile(m_day + QLatin1Char('/') + base + QStringLiteral(".jpg"), "someone-else");
    out = store.keep({robin});
    QCOMPARE(out.changed, 1);
    QCOMPARE(out.renamed, 1);
    QVERIFY(!store.isRejected(robin));
    QVERIFY(QFile::exists(m_day + QLatin1Char('/') + base + QStringLiteral(" (2).nef")));
    QVERIFY(QFile::exists(m_day + QLatin1Char('/') + base + QStringLiteral(" (2).nef.xmp")));
    QCOMPARE(str(QStringLiteral("SELECT name_text FROM capture WHERE id = %1").arg(robin)), nameBefore);

    // Without the clash it's the old name exactly.
    const int two = idOf(QStringLiteral("DSC_0002"));
    QCOMPARE(store.reject({two}, true).renamed, 1);
    QVERIFY(QFile::exists(m_day + QStringLiteral("/REJECT - DSC_0002.jpg")));
    QCOMPARE(store.keep({two}).renamed, 1);
    QVERIFY(QFile::exists(m_day + QStringLiteral("/DSC_0002.jpg")));
    QVERIFY(!QFile::exists(m_day + QStringLiteral("/REJECT - DSC_0002.jpg")));
}

// The scan leaves REJECT - files out and takes catalogued rejects out of the
// library -- but not photos rejected here: they stay, marked, to be kept.
void TestRejectStore::renamedRejectsStayThroughARescan()
{
    RejectStore store(m_db->connectionName());
    const int two = idOf(QStringLiteral("DSC_0002"));
    QCOMPARE(store.reject({two}, true).renamed, 1);
    // One renamed by hand isn't one of them: it goes.
    const int three = idOf(QStringLiteral("DSC_0003"));
    QVERIFY(QFile::rename(m_day + QStringLiteral("/DSC_0003.jpg"), m_day + QStringLiteral("/REJECT - DSC_0003.jpg")));
    QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
        .exec(QStringLiteral("UPDATE rendition SET path = '%1' WHERE capture_id = %2")
                  .arg(m_day + QStringLiteral("/REJECT - DSC_0003.jpg"))
                  .arg(three));

    CatalogueWriter writer(m_db->connectionName());
    const ScanSummary s = writer.sync(FileScanner().scan({m_root}), {m_root});
    QVERIFY2(s.ok(), qPrintable(s.error));
    QCOMPARE(s.rejectsLeftOut, 1);
    QVERIFY(store.isRejected(two));
    QCOMPARE(scalar(QStringLiteral("SELECT COUNT(*) FROM capture WHERE id = %1").arg(two)), 1);
    QCOMPARE(scalar(QStringLiteral("SELECT COUNT(*) FROM capture WHERE id = %1").arg(three)), 0);

    // Kept again, it's an ordinary photo for the next scan.
    QCOMPARE(store.keep({two}).changed, 1);
    sync();
    QCOMPARE(scalar(QStringLiteral("SELECT COUNT(*) FROM capture WHERE id = %1").arg(two)), 1);
}

void TestRejectStore::clauseOnPostgres()
{
    const auto descriptor = test::pgTestDescriptorFromEnv();
    if (!descriptor)
        QSKIP("set PHOTOLIFE_TEST_PG_DSN to run the Postgres case");
    Database pg;
    QVERIFY2(pg.open(*descriptor), qPrintable(pg.error()));
    QSqlQuery q(QSqlDatabase::database(pg.connectionName(), false));
    QVERIFY(q.exec(QStringLiteral("SELECT COUNT(*) FROM capture c WHERE ")
                   + RejectStore::notRejectedClause(QStringLiteral("c.id")) + QStringLiteral(" AND ")
                   + RejectStore::rejectedClause(QStringLiteral("c.id"))));
    QVERIFY(q.next());
    QCOMPARE(q.value(0).toInt(), 0);
}

QTEST_GUILESS_MAIN(TestRejectStore)
#include "tst_rejectstore.moc"
