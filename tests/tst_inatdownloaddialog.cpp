#include <QtTest>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QTreeView>

#include "TestHome.h"
#include "scan/FileScanner.h"
#include "settings/Settings.h"
#include "ui/DialogParts.h"
#include "ui/InatDownloadDialog.h"
#include "ui/ThemeManager.h"

using namespace pl;
using inat::DownloadPlan;
using inat::ImportItem;

// Everything in folders of the test's own.
class TestInatDownloadDialog : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { testhome::use(); }
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QSettings().clear();
        m_settings = std::make_unique<Settings>();
        m_settings->setInatDownloadChoices({});
        for (const char *d : {"Library", "Library/Birds", "Library/Birds/Scarlet Robin", "Other"})
            QVERIFY(QDir(m_dir->path()).mkpath(QString::fromLatin1(d)));
        m_settings->setWatchedRoots({at("Library")});
    }

    void startsWithANewFolder()
    {
        InatDownloadDialog d(items(), *m_settings, nullptr);
        QVERIFY(ok(d)->isEnabled());
        QCOMPARE(ok(d)->text(), QStringLiteral("Download 3 Photos"));
        QCOMPARE(QFileInfo(d.folder()).path(), at("Library"));
        QCOMPARE(library(d), QStringLiteral("It will be inside your library."));
        QCOMPARE(name(d, 0), QStringLiteral("Petroica boodang - Woodend - 14062025.jpg"));
        QCOMPARE(name(d, 1), QStringLiteral("Petroica boodang - Woodend - 14062025 - 2.jpg"));
        QVERIFY(!QDir(d.folder()).exists());   // made only as photos arrive
    }

    void choicesAreRemembered()
    {
        {
            InatDownloadDialog d(items(), *m_settings, nullptr);
            useFolder(d, at("Library/Birds"));
            d.findChild<QCheckBox *>()->setChecked(true);
            auto *names = d.findChild<QComboBox *>(QStringLiteral("downloadNames"));
            names->setCurrentIndex(1);
            emit names->activated(1);
            QCOMPARE(name(d, 0), QStringLiteral("Scarlet Robin - Woodend - 14062025.jpg"));
            QCOMPARE(cell(d, 0, 1), QStringLiteral("Scarlet Robin"));
            QCOMPARE(cell(d, 2, 1), QStringLiteral("Rose Robin (new)"));
            QCOMPARE(library(d), QStringLiteral("It's in your library already."));
            ok(d)->click();
            QCOMPARE(d.result(), int(QDialog::Accepted));
            const QList<ImportItem> out = d.items();
            QCOMPARE(out.at(0).destPath, at("Library/Birds/Scarlet Robin/Scarlet Robin - Woodend - 14062025.jpg"));
            QCOMPARE(out.at(2).destPath, at("Library/Birds/Rose Robin/Rose Robin - Macedon - 16062025.jpg"));
        }
        InatDownloadDialog again(items(), *m_settings, nullptr);
        QCOMPARE(again.folder(), at("Library/Birds"));
        QCOMPARE(name(again, 0), QStringLiteral("Scarlet Robin - Woodend - 14062025.jpg"));
        QCOMPARE(cell(again, 0, 1), QStringLiteral("Scarlet Robin"));
    }

    // Species folders in the folder chosen, with no new folder in between.
    void speciesFoldersStraightIntoAFolder()
    {
        InatDownloadDialog d(items(), *m_settings, nullptr);
        auto *where = d.findChild<QLabel *>(QStringLiteral("downloadSpeciesWhere"));
        auto *straight = d.findChild<QPushButton *>(QStringLiteral("downloadStraight"));
        d.findChild<QLineEdit *>(QStringLiteral("downloadParent"))->setText(at("Library/Birds"));
        d.findChild<QLineEdit *>(QStringLiteral("downloadName"))->setText(QStringLiteral("June"));
        QVERIFY(where->isHidden());
        QVERIFY(straight->isHidden());
        d.findChild<QCheckBox *>()->setChecked(true);
        QVERIFY(!where->isHidden());
        QCOMPARE(where->text(), QStringLiteral("In “June”, a new folder inside “Birds”: Scarlet Robin, Rose Robin"));
        QCOMPARE(straight->text(), QStringLiteral("Put Them Straight into “Birds”"));
        QVERIFY(!straight->isHidden());

        straight->click();
        QVERIFY(straight->isHidden());
        QCOMPARE(d.folder(), at("Library/Birds"));
        QCOMPARE(where->text(), QStringLiteral("Straight into “Birds”: Scarlet Robin, Rose Robin"));
        const QList<ImportItem> out = d.items();
        QCOMPARE(QFileInfo(out.at(0).destPath).path(), at("Library/Birds/Scarlet Robin"));
        QCOMPARE(QFileInfo(out.at(2).destPath).path(), at("Library/Birds/Rose Robin"));
        ok(d)->click();
        QVERIFY(!m_settings->inatDownloadChoices().newFolder);   // and next time
        QCOMPARE(m_settings->inatDownloadChoices().folder, at("Library/Birds"));
    }

    void tryingAgainUsesTheSameFolder()
    {
        InatDownloadDialog d(items(), *m_settings, nullptr, at("Other"));
        QCOMPARE(d.folder(), at("Other"));
        ok(d)->click();
        QVERIFY(m_settings->inatDownloadChoices().newFolder);   // still what the user chose
    }

    void saysWhyItCant()
    {
        InatDownloadDialog d(items(), *m_settings, nullptr);
        auto *folderName = d.findChild<QLineEdit *>(QStringLiteral("downloadName"));
        const auto blocked = [&](const QString &text) {
            const QString said = d.findChild<DialogMessage *>()->text();
            return !ok(d)->isEnabled() && said.contains(text);
        };
        folderName->clear();
        QVERIFY(blocked(QStringLiteral("Type a name")));
        folderName->setText(QStringLiteral("a/b"));
        QVERIFY(blocked(QStringLiteral("can't have any of")));
        folderName->setText(QStringLiteral("birds"));
        QVERIFY(blocked(QStringLiteral("already a folder")));
        folderName->setText(QStringLiteral("Rejects"));
        QVERIFY(blocked(QStringLiteral("out of the library")));
        folderName->setText(QStringLiteral("June"));
        QVERIFY(ok(d)->isEnabled());

        useFolder(d, QString());
        QVERIFY(blocked(QStringLiteral("Choose the folder")));
        useFolder(d, at("Nowhere"));
        QVERIFY(blocked(QStringLiteral("isn't there")));
        QFile marker(at("Library/Birds/") + QLatin1String(scan::FileScanner::kAwaitingOrganiseMarker));
        QVERIFY(marker.open(QIODevice::WriteOnly));
        useFolder(d, at("Library/Birds/Scarlet Robin"));   // inside one that's waiting
        QVERIFY(blocked(QStringLiteral("waiting to be organised")));
    }

    void saysWhatElseJoinsTheLibrary()
    {
        InatDownloadDialog d(items(), *m_settings, nullptr);
        useFolder(d, at("Other"));
        QTRY_COMPARE(library(d), QStringLiteral("It will be added to your library."));
        QVERIFY(QDir(at("Other")).mkdir(QStringLiteral("Sub")));
        for (const char *f : {"Other/a.JPG", "Other/Sub/b.nef", "Other/notes.txt"}) {
            QFile file(at(f));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        InatDownloadDialog d2(items(), *m_settings, nullptr);
        useFolder(d2, at("Other"));
        QTRY_COMPARE(library(d2), QStringLiteral("It will be added to your library, with the 2 other photo files in it."));
    }

    void quickWithManyPhotos()
    {
        QList<ImportItem> many;
        for (int i = 0; i < 1000; ++i) {
            many << items().at(i % 3);
            many.last().photoId = i;
        }
        InatDownloadDialog d(many, *m_settings, nullptr);
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 10; ++i)
            d.findChild<QLineEdit *>(QStringLiteral("downloadName"))->setText(QStringLiteral("n%1").arg(i));
        qInfo() << "each change took" << t.elapsed() / 10 << "ms";
        QVERIFY(t.elapsed() < 5000);
    }

    // SHOT_OUT=<dir>: the window in each theme and state.
    void picture()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT isn't set");
        const auto shoot = [&](const QString &file, ThemeMode mode, qreal scale, const std::function<void(InatDownloadDialog &)> &set) {
            AppearancePrefs a;
            a.themeMode = mode;
            a.fontScale = scale;
            ThemeManager::instance().apply(*qApp, a);
            InatDownloadDialog d(items(), *m_settings, nullptr);
            set(d);
            d.show();
            QTest::qWait(600);
            QVERIFY(d.grab().save(QDir(out).filePath(file)));
        };
        const auto nothing = [](InatDownloadDialog &) {};
        const auto species = [this](InatDownloadDialog &d) {
            useFolder(d, at("Library/Birds"));
            d.findChild<QCheckBox *>()->setChecked(true);
        };
        shoot(QStringLiteral("names-new-light.png"), ThemeMode::Light, 1, nothing);
        shoot(QStringLiteral("names-species-new-dark.png"), ThemeMode::Dark, 1,
              [](InatDownloadDialog &d) { d.findChild<QCheckBox *>()->setChecked(true); });
        shoot(QStringLiteral("names-species-dark.png"), ThemeMode::Dark, 1, species);
        shoot(QStringLiteral("names-species-large.png"), ThemeMode::Light, 1.35, species);
        shoot(QStringLiteral("names-error-light.png"), ThemeMode::Light, 1,
              [this](InatDownloadDialog &d) { useFolder(d, at("Nowhere")); });
    }

private:
    QString at(const char *name) const { return QDir(m_dir->path()).filePath(QString::fromLatin1(name)); }
    static QPushButton *ok(InatDownloadDialog &d) { return d.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok); }
    static QString library(InatDownloadDialog &d) { return d.findChild<QLabel *>(QStringLiteral("downloadLibrary"))->text(); }
    static QString cell(InatDownloadDialog &d, int row, int column)
    {
        return d.findChild<QTreeView *>()->model()->index(row, column).data().toString();
    }
    static QString name(InatDownloadDialog &d, int row) { return cell(d, row, 0); }
    static void useFolder(InatDownloadDialog &d, const QString &path)
    {
        for (QRadioButton *b : d.findChildren<QRadioButton *>())
            if (b->text().contains(QLatin1String("already")))
                b->setChecked(true);
        d.findChild<QLineEdit *>(QStringLiteral("downloadFolder"))->setText(path);
    }
    static QList<ImportItem> items()
    {
        QList<ImportItem> out;
        for (int i = 0; i < 3; ++i) {
            ImportItem item;
            item.observationId = i < 2 ? 1 : 2;
            item.photoId = 11 + i;
            item.observedOn = i < 2 ? QStringLiteral("2025-06-14") : QStringLiteral("2025-06-16");
            item.taxonName = i < 2 ? QStringLiteral("Petroica boodang") : QStringLiteral("Petroica rosea");
            item.commonName = i < 2 ? QStringLiteral("Scarlet Robin") : QStringLiteral("Rose Robin");
            item.placeGuess = i < 2 ? QStringLiteral("Woodend") : QStringLiteral("Macedon");
            out << item;
        }
        return out;
    }

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<Settings> m_settings;
};

QTEST_MAIN(TestInatDownloadDialog)
#include "tst_inatdownloaddialog.moc"
