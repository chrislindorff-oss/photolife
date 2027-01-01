#include <QtTest>

#include <QTemporaryDir>
#include <QTimeZone>

#include "inat/DownloadPlan.h"

using namespace pl;
using namespace pl::inat;
using collection::FileNamePattern;
using collection::NameToken;
using NameForm = scan::LibraryRenamer::NameForm;

class TestDownloadPlan : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        m_folders.forget();
        m_options = {};
        m_options.folder = m_dir->path();
    }

    void readyMadeNames()
    {
        const QStringList expected{
            QStringLiteral("Petroica boodang - Woodend, VIC - 14062025.jpg"),
            QStringLiteral("Scarlet Robin - Woodend, VIC - 14062025.jpg"),
            QStringLiteral("Scarlet Robin (Petroica boodang) - Woodend, VIC - 14062025.jpg"),
            QStringLiteral("14062025 - Scarlet Robin.jpg")};
        for (int i = 0; i < expected.size(); ++i) {
            m_options.pattern = DownloadPlan::presets().at(i);
            QCOMPARE(names({robin()}), QStringList{expected.at(i)});
        }
        m_options.pattern = {};   // never chosen: as downloads were always called
        QCOMPARE(names({robin()}), QStringList{expected.first()});
    }

    void missingParts()
    {
        ImportItem i = robin();
        i.commonName.clear();
        i.placeGuess.clear();
        m_options.pattern = DownloadPlan::presets().at(1);
        QCOMPARE(names({i}), QStringList{QStringLiteral("Petroica boodang - 14062025.jpg")});   // stands in
        i.observedOn.clear();
        m_options.pattern = DownloadPlan::presets().at(2);
        QCOMPARE(names({i}), QStringList{QStringLiteral("Petroica boodang.jpg")});
        i.taxonName.clear();
        QCOMPARE(names({i}), QStringList{QStringLiteral("inat-1-11.jpg")});
        // The time, only when it's known.
        m_options.pattern = FileNamePattern{{{NameToken::TimeTaken, {}}, {NameToken::Text, QStringLiteral("x")}}};
        ImportItem timed = robin();
        QCOMPARE(names({timed}), QStringList{QStringLiteral("x.jpg")});
        timed.observedAt = QDateTime(QDate(2025, 6, 14), QTime(10, 20, 14), QTimeZone::utc());
        QCOMPARE(names({timed}), QStringList{QStringLiteral("102014_x.jpg")});
    }

    void takenNamesAreNumbered()
    {
        // Another extension and other capitals count: a RAW and a JPEG of one
        // name are one photo.
        touch(QStringLiteral("petroica boodang - Woodend, VIC - 14062025.NEF"));
        const auto files = DownloadPlan::plan({robin(), robin(12)}, m_options, m_folders);
        QCOMPARE(files.at(0).fileName, QStringLiteral("Petroica boodang - Woodend, VIC - 14062025 - 2.jpg"));
        QCOMPARE(files.at(1).fileName, QStringLiteral("Petroica boodang - Woodend, VIC - 14062025 - 3.jpg"));
        QVERIFY(files.at(0).numbered && files.at(1).numbered);
        const QString path = QDir(m_dir->path()).filePath(QStringLiteral("Petroica boodang - Woodend, VIC - 14062025.jpg"));
        QCOMPARE(QFileInfo(DownloadPlan::nextFree(path)).fileName(), files.at(0).fileName);
    }

    void sequenceGoesOnFromWhatsThere()
    {
        touch(QStringLiteral("Scarlet Robin_001.jpg"));
        m_options.pattern = FileNamePattern{{{NameToken::CommonName, {}}, {NameToken::Sequence, {}}}};
        ImportItem rose = robin(13);
        rose.commonName = QStringLiteral("Rose Robin");
        QCOMPARE(names({robin(), robin(12), rose}),
                 (QStringList{QStringLiteral("Scarlet Robin_002.jpg"), QStringLiteral("Scarlet Robin_003.jpg"),
                              QStringLiteral("Rose Robin_001.jpg")}));
    }

    void speciesFolders()
    {
        m_options.speciesFolders = true;
        // New, by the form chosen; the same one for both photos.
        auto files = DownloadPlan::plan({robin(), robin(12)}, m_options, m_folders);
        QCOMPARE(files.at(0).subfolder, QStringLiteral("Scarlet Robin"));
        QVERIFY(files.at(0).newSubfolder && files.at(1).newSubfolder);
        QCOMPARE(files.at(1).fileName, QStringLiteral("Petroica boodang - Woodend, VIC - 14062025 - 2.jpg"));
        m_options.folderForm = NameForm::ScientificCommon;
        files = DownloadPlan::plan({robin()}, m_options, m_folders);
        QCOMPARE(files.at(0).subfolder, QStringLiteral("Petroica boodang (Scarlet Robin)"));
        // One there already, whichever way it's named.
        for (const QString &there : {QStringLiteral("scarlet robin"), QStringLiteral("Petroica boodang"),
                                     QStringLiteral("Scarlet Robin (Petroica boodang)")}) {
            QVERIFY(QDir(m_dir->path()).mkdir(there));
            m_folders.forget();
            m_options.folderForm = NameForm::ScientificCommon;
            files = DownloadPlan::plan({robin()}, m_options, m_folders);
            QCOMPARE(files.at(0).subfolder, there);
            QVERIFY(!files.at(0).newSubfolder);
            QVERIFY(QDir(m_dir->path()).rmdir(there));
        }
        // No identification: straight in the folder.
        ImportItem unknown = robin();
        unknown.taxonName.clear();
        unknown.commonName.clear();
        QCOMPARE(DownloadPlan::plan({unknown}, m_options, m_folders).at(0).subfolder, QString());
    }

    void namesTakenInASpeciesFolder()
    {
        m_options.speciesFolders = true;
        QVERIFY(QDir(m_dir->path()).mkdir(QStringLiteral("Scarlet Robin")));
        touch(QStringLiteral("Scarlet Robin/Petroica boodang - Woodend, VIC - 14062025.jpg"));
        const auto f = DownloadPlan::plan({robin()}, m_options, m_folders).at(0);
        QVERIFY(f.numbered);
        QCOMPARE(f.path(m_dir->path()), QDir(m_dir->path()).filePath(
                     QStringLiteral("Scarlet Robin/Petroica boodang - Woodend, VIC - 14062025 - 2.jpg")));
    }

    void subspeciesGoWithTheirSpecies()
    {
        m_options.speciesFolders = true;
        ImportItem i = robin();
        i.taxonName = QStringLiteral("Petroica boodang campbelli");
        i.commonName = QStringLiteral("Western Scarlet Robin");
        i.speciesName = QStringLiteral("Petroica boodang");
        i.speciesCommonName = QStringLiteral("Scarlet Robin");
        const auto folder = [&] {
            m_folders.forget();
            return DownloadPlan::plan({i}, m_options, m_folders).at(0).subfolder;
        };
        QCOMPARE(folder(), QStringLiteral("Western Scarlet Robin"));   // neither there: its own
        QVERIFY(QDir(m_dir->path()).mkdir(QStringLiteral("Scarlet Robin")));
        QCOMPARE(folder(), QStringLiteral("Scarlet Robin"));
        QVERIFY(QDir(m_dir->path()).mkdir(QStringLiteral("Petroica boodang campbelli")));
        QCOMPARE(folder(), QStringLiteral("Petroica boodang campbelli"));
    }

    void folderNames()
    {
        QCOMPARE(DownloadPlan::freeFolderName(m_dir->path(), QStringLiteral("New")), QStringLiteral("New"));
        QVERIFY(QDir(m_dir->path()).mkdir(QStringLiteral("NEW")));
        QCOMPARE(DownloadPlan::freeFolderName(m_dir->path(), QStringLiteral("New")), QStringLiteral("New (2)"));
    }

    void choicesRoundTrip()
    {
        DownloadChoices c;
        c.newFolder = false;
        c.folder = QStringLiteral("/a");
        c.parent = QStringLiteral("/b");
        c.speciesFolders = true;
        c.folderForm = NameForm::CommonScientific;
        c.pattern = DownloadPlan::presets().at(2);
        QCOMPARE(DownloadChoices::fromJson(c.toJson()), c);
        QCOMPARE(DownloadChoices::fromJson({}), DownloadChoices{});
    }

private:
    static ImportItem robin(qint64 photo = 11)
    {
        ImportItem i;
        i.observationId = 1;
        i.photoId = photo;
        i.observedOn = QStringLiteral("2025-06-14");
        i.taxonName = QStringLiteral("Petroica boodang");
        i.commonName = QStringLiteral("Scarlet Robin");
        i.placeGuess = QStringLiteral("Woodend, VIC");
        return i;
    }
    QStringList names(const QList<ImportItem> &items)
    {
        QStringList out;
        for (const auto &f : DownloadPlan::plan(items, m_options, m_folders))
            out << f.fileName;
        return out;
    }
    void touch(const QString &name)
    {
        QFile f(QDir(m_dir->path()).filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
    }

    std::unique_ptr<QTemporaryDir> m_dir;
    DownloadPlan::Folders m_folders;
    DownloadPlan::Options m_options;
};

QTEST_GUILESS_MAIN(TestDownloadPlan)
#include "tst_downloadplan.moc"
