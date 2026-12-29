#include <QtTest>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>

#include "collection/CollectionManifest.h"
#include "db/Database.h"
#include "taxonomy/TaxonomyStore.h"
#include "thumb/ThumbnailCache.h"
#include "ui/ExportDialog.h"
#include "ui/ExportResultDialog.h"
#include "ui/FileNamingDialog.h"
#include "match/MatchEngine.h"
#include "match/MatchReviewer.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"

#include <QGroupBox>
#include <QListView>
#include <QToolButton>
#include <QLabel>
#include <QSqlDatabase>
#include <QSqlQuery>

using namespace pl;

// The "Update an existing collection" folder check: which folders are
// accepted outright, which need the user's confirmation, and which are refused.
class TestExportDialog : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void acceptsAFolderMarkedForThisTreeEvenIfRenamed();
    void refusesAFolderMarkedForAnotherTree();
    void acceptsAnUnmarkedFolderNamedAfterTheTree();
    void offersTheCollectionWhenItsParentIsChosen();
    void requiresConfirmationForAnUnrecognisedFolder();
    void refusesAMissingFolder();
    void includeRawFollowsTheCheckbox();
    void thumbnailsOnlyDisablesRawAndSetsTheSize();
    void updateLocksThumbnailsToTheCollection();
    void newCollectionUsesTheUsersNamingPattern();
    void updateLocksNamingToTheCollection();
    void namingDialogRoundTripsAPattern();
    void summarisesPhotosFoldersAndSize();
    void resultWindowShowsFailuresAndStrayFiles();

private:
    std::unique_ptr<Database> m_db;
    std::unique_ptr<QTemporaryDir> m_thumbDir;
    std::unique_ptr<thumb::ThumbnailCache> m_thumbs;
    QTemporaryDir m_tmp;
    int m_projectId = 0;

    // A dialog already switched to update mode, pointed at `folder`.
    std::unique_ptr<ExportDialog> openUpdate(const QString &folder);
    static bool okEnabled(ExportDialog &d);
    static QCheckBox *checkBox(ExportDialog &d, const QString &textStart);
    static QRadioButton *radio(ExportDialog &d, const QString &textStart);
    QString makeDir(const QString &relative);
};

void TestExportDialog::init()
{
    m_db = std::make_unique<Database>();
    QVERIFY(m_db->open(QStringLiteral(":memory:")));
    m_thumbDir = std::make_unique<QTemporaryDir>();
    m_thumbs = std::make_unique<thumb::ThumbnailCache>(m_thumbDir->path());

    taxonomy::TaxonomyStore store(m_db->connectionName());
    m_projectId = store.ensureProject(QStringLiteral("Test Tree"), std::nullopt, std::nullopt,
                                      QStringLiteral("inat"));
    QVERIFY(m_projectId > 0);
}

void TestExportDialog::cleanup()
{
    m_thumbs.reset();
    m_db.reset();
}

std::unique_ptr<ExportDialog> TestExportDialog::openUpdate(const QString &folder)
{
    auto d = std::make_unique<ExportDialog>(*m_db, *m_thumbs, m_projectId,
                                            QStringLiteral("Test Tree (customized)"),
                                            QList<qint64>{1}, false, QString(), folder);
    for (QRadioButton *r : d->findChildren<QRadioButton *>()) {
        if (r->text().contains(QStringLiteral("Update")))
            r->click();
    }
    return d;
}

bool TestExportDialog::okEnabled(ExportDialog &d)
{
    return d.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled();
}

QCheckBox *TestExportDialog::checkBox(ExportDialog &d, const QString &textStart)
{
    for (QCheckBox *c : d.findChildren<QCheckBox *>()) {
        if (c->text().startsWith(textStart))
            return c;
    }
    return nullptr;
}

QRadioButton *TestExportDialog::radio(ExportDialog &d, const QString &textStart)
{
    for (QRadioButton *r : d.findChildren<QRadioButton *>()) {
        if (r->text().startsWith(textStart))
            return r;
    }
    return nullptr;
}

QString TestExportDialog::makeDir(const QString &relative)
{
    const QString path = m_tmp.filePath(relative);
    QDir().mkpath(path);
    return path;
}

void TestExportDialog::acceptsAFolderMarkedForThisTreeEvenIfRenamed()
{
    const QString folder = makeDir(QStringLiteral("marked/My Orchids"));
    collection::CollectionManifest m;
    m.projectId = m_projectId;
    m.projectName = QStringLiteral("Test Tree");
    m.includeCommonName = true;
    m.updatedAt = QDateTime::currentDateTimeUtc();
    QVERIFY(m.write(folder));

    auto d = openUpdate(folder);
    QVERIFY(d->updatesExistingCollection());
    QCOMPARE(d->destRoot(), folder);
    QVERIFY(okEnabled(*d));
    QVERIFY(!checkBox(*d, QStringLiteral("I'm sure"))->isVisibleTo(d.get()));

    // The collection's own naming style, locked.
    QCheckBox *common = checkBox(*d, QStringLiteral("Include common name"));
    QVERIFY(common->isChecked());
    QVERIFY(!common->isEnabled());
    QVERIFY(d->options().updateExisting);
    QVERIFY(d->options().includeCommonName);
}

void TestExportDialog::refusesAFolderMarkedForAnotherTree()
{
    const QString folder = makeDir(QStringLiteral("other/Test Tree"));
    collection::CollectionManifest m;
    m.projectId = m_projectId + 1;
    m.projectName = QStringLiteral("Birds");
    QVERIFY(m.write(folder));

    auto d = openUpdate(folder);
    QVERIFY(!okEnabled(*d));
    QVERIFY(!checkBox(*d, QStringLiteral("I'm sure"))->isVisibleTo(d.get()));
}

void TestExportDialog::acceptsAnUnmarkedFolderNamedAfterTheTree()
{
    const QString folder = makeDir(QStringLiteral("legacy/Test Tree"));
    makeDir(QStringLiteral("legacy/Test Tree/Orchidaceae  ·  Orchids"));

    auto d = openUpdate(folder);
    QVERIFY(okEnabled(*d));
    // Naming style inferred from the folders already there.
    QVERIFY(checkBox(*d, QStringLiteral("Include common name"))->isChecked());
}

void TestExportDialog::offersTheCollectionWhenItsParentIsChosen()
{
    const QString parent = makeDir(QStringLiteral("parent"));
    makeDir(QStringLiteral("parent/Test Tree"));

    auto d = openUpdate(parent);
    QVERIFY(!okEnabled(*d));
    QCheckBox *confirm = checkBox(*d, QStringLiteral("I'm sure"));
    QVERIFY(confirm->isVisibleTo(d.get()));

    QPushButton *use = nullptr;
    for (QPushButton *b : d->findChildren<QPushButton *>()) {
        if (b->text() == QStringLiteral("Use \"Test Tree\""))
            use = b;
    }
    QVERIFY(use && use->isVisibleTo(d.get()));
    use->click();
    QCOMPARE(d->destRoot(), QDir(parent).filePath(QStringLiteral("Test Tree")));
    QVERIFY(okEnabled(*d));
}

void TestExportDialog::requiresConfirmationForAnUnrecognisedFolder()
{
    const QString folder = makeDir(QStringLiteral("somewhere/Holiday Snaps"));

    auto d = openUpdate(folder);
    QVERIFY(!okEnabled(*d));
    QCheckBox *confirm = checkBox(*d, QStringLiteral("I'm sure"));
    QVERIFY(confirm->isVisibleTo(d.get()));
    confirm->setChecked(true);
    QVERIFY(okEnabled(*d));

    // A confirmation covers that one folder only.
    d->findChild<QLineEdit *>()->setText(makeDir(QStringLiteral("somewhere/Other")));
    QVERIFY(!confirm->isChecked());
    QVERIFY(!okEnabled(*d));
}

void TestExportDialog::refusesAMissingFolder()
{
    auto d = openUpdate(m_tmp.filePath(QStringLiteral("does-not-exist")));
    QVERIFY(!okEnabled(*d));
}

void TestExportDialog::includeRawFollowsTheCheckbox()
{
    // Starts from the remembered choice passed in...
    ExportDialog off(*m_db, *m_thumbs, m_projectId, QStringLiteral("Test Tree"),
                     QList<qint64>{1}, false, QString(), QString(), false);
    QCheckBox *offBox = checkBox(off, QStringLiteral("Include RAW files"));
    QVERIFY(offBox);
    QVERIFY(!offBox->isChecked());
    QVERIFY(!off.options().includeRaw);

    // ...and the checkbox decides what's exported.
    offBox->setChecked(true);
    QVERIFY(off.options().includeRaw);

    ExportDialog on(*m_db, *m_thumbs, m_projectId, QStringLiteral("Test Tree"),
                    QList<qint64>{1}, false, QString(), QString());
    QVERIFY(checkBox(on, QStringLiteral("Include RAW files"))->isChecked());
    QVERIFY(on.options().includeRaw);
}

void TestExportDialog::thumbnailsOnlyDisablesRawAndSetsTheSize()
{
    ExportDialog d(*m_db, *m_thumbs, m_projectId, QStringLiteral("Test Tree"), QList<qint64>{1},
                   false, QString(), QString());
    QVERIFY(radio(d, QStringLiteral("Original files"))->isChecked());
    QCOMPARE(d.options().thumbnailPx, 0);

    radio(d, QStringLiteral("Thumbnails only"))->click();
    QVERIFY(!checkBox(d, QStringLiteral("Include RAW files"))->isEnabled());
    QCOMPARE(d.options().thumbnailPx, thumb::ThumbnailCache::kGridPx);

    // The remembered choice is where it starts.
    ExportDialog remembered(*m_db, *m_thumbs, m_projectId, QStringLiteral("Test Tree"),
                            QList<qint64>{1}, false, QString(), QString(), true, true);
    QVERIFY(radio(remembered, QStringLiteral("Thumbnails only"))->isChecked());
    QCOMPARE(remembered.options().thumbnailPx, thumb::ThumbnailCache::kGridPx);
}

void TestExportDialog::updateLocksThumbnailsToTheCollection()
{
    const QString folder = makeDir(QStringLiteral("thumbs/Test Tree"));
    collection::CollectionManifest m;
    m.projectId = m_projectId;
    m.projectName = QStringLiteral("Test Tree");
    m.thumbnailPx = thumb::ThumbnailCache::kGridPx;
    m.updatedAt = QDateTime::currentDateTimeUtc();
    QVERIFY(m.write(folder));

    auto d = openUpdate(folder);
    QRadioButton *thumbnails = radio(*d, QStringLiteral("Thumbnails only"));
    QVERIFY(thumbnails->isChecked());
    QVERIFY(!thumbnails->isEnabled());
    QVERIFY(!radio(*d, QStringLiteral("Original files"))->isEnabled());
    QCOMPARE(d->options().thumbnailPx, thumb::ThumbnailCache::kGridPx);
}

void TestExportDialog::newCollectionUsesTheUsersNamingPattern()
{
    collection::FileNamePattern pattern;
    pattern.parts = {{collection::NameToken::ScientificName, {}},
                     {collection::NameToken::Author, {}}};

    ExportDialog d(*m_db, *m_thumbs, m_projectId, QStringLiteral("Test Tree"), QList<qint64>{1},
                   false, m_tmp.path(), QString());
    d.setFileNaming(true, pattern, QStringLiteral("C Lee"));
    QCheckBox *rename = checkBox(d, QStringLiteral("&Rename"));
    QVERIFY(rename->isChecked());
    QVERIFY(rename->isEnabled());
    QCOMPARE(d.options().fileNamePattern, pattern);
    QCOMPARE(d.options().authorName, QStringLiteral("C Lee"));

    // Unticked: original names, but the pattern is kept for next time.
    rename->setChecked(false);
    QVERIFY(d.options().fileNamePattern.isEmpty());
    QCOMPARE(d.fileNamePattern(), pattern);
    QVERIFY(!d.renamesFiles());
}

void TestExportDialog::updateLocksNamingToTheCollection()
{
    collection::FileNamePattern collectionPattern;
    collectionPattern.parts = {{collection::NameToken::ScientificName, {}},
                               {collection::NameToken::Sequence, {}}};
    const QString folder = makeDir(QStringLiteral("named/Test Tree"));
    collection::CollectionManifest m;
    m.projectId = m_projectId;
    m.projectName = QStringLiteral("Test Tree");
    m.fileNamePattern = collectionPattern;
    m.authorName = QStringLiteral("A Author");
    m.updatedAt = QDateTime::currentDateTimeUtc();
    QVERIFY(m.write(folder));

    collection::FileNamePattern userPattern;
    userPattern.parts = {{collection::NameToken::DateTaken, {}}};
    auto d = openUpdate(folder);
    d->setFileNaming(true, userPattern, QStringLiteral("Someone Else"));

    QCheckBox *rename = checkBox(*d, QStringLiteral("&Rename"));
    QVERIFY(rename->isChecked());
    QVERIFY(!rename->isEnabled());
    QCOMPARE(d->options().fileNamePattern, collectionPattern);
    QCOMPARE(d->options().authorName, QStringLiteral("A Author"));
    QCOMPARE(d->fileNamePattern(), userPattern);   // the user's own choice is untouched

    // A collection from before naming patterns kept the original names.
    const QString older = makeDir(QStringLiteral("older/Test Tree"));
    m.fileNamePattern = {};
    QVERIFY(m.write(older));
    d->findChild<QLineEdit *>()->setText(older);
    QVERIFY(!rename->isChecked());
    QVERIFY(d->options().fileNamePattern.isEmpty());
}

void TestExportDialog::namingDialogRoundTripsAPattern()
{
    // No pattern yet: starts from the default.
    FileNamingDialog fresh(*m_db, m_projectId, {}, QString());
    QCOMPARE(fresh.pattern(), FileNamingDialog::defaultPattern());

    collection::FileNamePattern pattern;
    pattern.parts = {{collection::NameToken::Text, QStringLiteral("ref")},
                     {collection::NameToken::Country, {}},
                     {collection::NameToken::TimeTaken, {}}};
    pattern.separator = QStringLiteral("~");   // not one of the dialog's choices
    pattern.dateFormat = QStringLiteral("yy.MM.dd");
    pattern.spacesToSeparator = true;
    FileNamingDialog d(*m_db, m_projectId, pattern, QStringLiteral("  C Lee "));
    QCOMPARE(d.pattern(), pattern);
    QCOMPARE(d.authorName(), QStringLiteral("C Lee"));
}

void TestExportDialog::summarisesPhotosFoldersAndSize()
{
    // Three photos of two species, 4 + 8 + 12 bytes.
    const QString root = makeDir(QStringLiteral("Library"));
    auto write = [](const QString &path, const QByteArray &bytes) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(bytes);
    };
    write(root + QStringLiteral("/Caladenia carnea/a.jpg"), "AAAA");
    write(root + QStringLiteral("/Caladenia carnea/b.jpg"), "BBBBBBBB");
    write(root + QStringLiteral("/Diuris pardina/c.jpg"), "CCCCCCCCCCCC");
    scan::CatalogueWriter writer(m_db->connectionName());
    scan::FileScanner scanner;
    QVERIFY(writer.sync(scanner.scan({root}), {root}).ok());
    taxonomy::TaxonomyStore store(m_db->connectionName());
    auto add = [&](qint64 id, qint64 parent, int level, const QString &rank, const QString &name) {
        taxonomy::Taxon t;
        t.inatId = id;
        if (parent > 0)
            t.parentInatId = parent;
        t.rank = rank;
        t.rankLevel = level;
        t.name = name;
        store.upsertTaxon(t);
        QVERIFY(store.addProjectTaxon(m_projectId, id, true, false));
    };
    add(1, 0, 30, QStringLiteral("family"), QStringLiteral("Orchidaceae"));
    add(101, 1, 10, QStringLiteral("species"), QStringLiteral("Caladenia carnea"));
    add(201, 1, 10, QStringLiteral("species"), QStringLiteral("Diuris pardina"));
    match::MatchEngine(m_db->connectionName()).matchAll();
    match::MatchReviewer reviewer(m_db->connectionName());
    QSqlQuery q(QSqlDatabase::database(m_db->connectionName(), false));
    QVERIFY(q.exec(QStringLiteral("SELECT c.id, f.path FROM capture c JOIN folder f ON f.id = c.folder_id")));
    int captures = 0;
    while (q.next()) {
        ++captures;
        QVERIFY(reviewer.confirm(q.value(0).toLongLong(), q.value(1).toString().contains(QLatin1String("Diuris")) ? 201 : 101,
                                 false));
    }
    QCOMPARE(captures, 3);

    ExportDialog d(*m_db, *m_thumbs, m_projectId, QStringLiteral("Test Tree"), {}, false, m_tmp.path(), QString());
    checkBox(d, QStringLiteral("Match what's shown"))->setChecked(false);
    auto *summary = d.findChild<QLabel *>(QStringLiteral("exportSummary"));
    QVERIFY(summary);
    QTRY_COMPARE(summary->text(), QStringLiteral("3 photo(s) in 2 folder(s) \u00B7 about %1")
                                      .arg(QLocale().formattedDataSize(24, 1)));
    radio(d, QStringLiteral("Thumbnails only"))->click();
    QCOMPARE(summary->text(), QStringLiteral("3 photo(s) in 2 folder(s) \u00B7 small JPEGs"));

    // The four groups, and the photos folded away until asked for.
    QStringList groups;
    for (QGroupBox *g : d.findChildren<QGroupBox *>())
        groups << g->title();
    QCOMPARE(groups, (QStringList{QStringLiteral("Collection"), QStringLiteral("Photos"), QStringLiteral("Copies"),
                                  QStringLiteral("File Names")}));
    auto *fold = d.findChild<QToolButton *>(QStringLiteral("exportShowPhotos"));
    QVERIFY(fold);
    QVERIFY(!d.findChild<QListView *>()->isVisibleTo(&d));
    fold->click();
    QVERIFY(d.findChild<QListView *>()->isVisibleTo(&d));
}

void TestExportDialog::resultWindowShowsFailuresAndStrayFiles()
{
    collection::ExportSummary clean;
    clean.photosCopied = 12;
    clean.foldersCreated = 3;
    QVERIFY(!ExportResultDialog::worthShowing(clean));
    QCOMPARE(ExportResultDialog::counts(clean), QStringLiteral("12 copied \u00B7 3 new folder(s)"));

    collection::ExportSummary s = clean;
    s.photosFailed = 1;
    s.failures = {QStringLiteral("Caladenia/a.jpg: disk full")};
    s.unexpectedFiles = {QStringLiteral("Diuris/old.jpg"), QStringLiteral("notes.txt")};
    s.collectionRoot = m_tmp.path();
    QVERIFY(ExportResultDialog::worthShowing(s));
    ExportResultDialog d(s);
    auto *failures = d.findChild<QGroupBox *>(QStringLiteral("exportFailures"));
    auto *stray = d.findChild<QGroupBox *>(QStringLiteral("exportUnexpected"));
    QVERIFY(failures && stray);
    QCOMPARE(stray->title(), QStringLiteral("Not Part of This Export (2)"));
    auto *headline = d.findChild<QLabel *>(QStringLiteral("dialogMessage"));
    QCOMPARE(headline->property("tone").toString(), QStringLiteral("warn"));
    bool open = false;
    for (QPushButton *b : d.findChildren<QPushButton *>())
        open |= b->text() == QStringLiteral("Open Folder");
    QVERIFY(open);

    collection::ExportSummary stopped;
    stopped.error = QStringLiteral("The destination is read-only");
    ExportResultDialog failed(stopped);
    QCOMPARE(failed.findChild<QLabel *>(QStringLiteral("dialogMessage"))->property("tone").toString(),
             QStringLiteral("error"));
}

QTEST_MAIN(TestExportDialog)
#include "tst_exportdialog.moc"
