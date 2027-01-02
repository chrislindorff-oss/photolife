// File > Settings: its pages, each change saved at once -- Basic/Advanced
// asked of MainWindow, the start-up boxes, the default ranks (and their
// Show All / Main Ranks Only) -- and sync() following changes made elsewhere.

#include "TestHome.h"

#include "settings/Settings.h"
#include "ui/FileNamingDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/ThemeManager.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QtTest>

using namespace pl;

namespace {

template <typename T>
T *withText(QWidget *in, const QString &text)
{
    for (T *w : in->findChildren<T *>())
        if (w->text() == text)
            return w;
    return nullptr;
}

} // namespace

class TestSettingsDialog : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("PhotoLifeTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_settingsdialog"));
        testhome::use();   // its own settings file: not the registry, nor the real one
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
    }

    void init()
    {
        QSettings().clear();
        ThemeManager::instance().apply(*qApp, AppearancePrefs{});
    }

    void pages()
    {
        Settings settings;
        SettingsDialog dialog(settings, false);
        auto *list = dialog.findChild<QListWidget *>(QStringLiteral("settingsPages"));
        QVERIFY(list);
        QCOMPARE(list->count(), 4);
        QCOMPARE(list->item(0)->text(), QStringLiteral("General"));
        QCOMPARE(list->item(3)->text(), QStringLiteral("Organise & Naming"));
        QCOMPARE(dialog.currentPage(), SettingsDialog::Page::General);
        auto *stack = dialog.findChild<QStackedWidget *>();
        dialog.showPage(SettingsDialog::Page::ReferenceTrees);
        QCOMPARE(list->currentRow(), 2);
        QCOMPARE(dialog.currentPage(), SettingsDialog::Page::ReferenceTrees);
        dialog.showPage(SettingsDialog::Page::Appearance);
        QCOMPARE(stack->currentIndex(), 1);
        QVERIFY(withText<QRadioButton>(&dialog, QStringLiteral("Darkroom")));   // the Appearance page

        // Pages added later go in their place; iNaturalist only in Advanced.
        dialog.addPage(SettingsDialog::Page::Catalogues, QStringLiteral("Catalogues"), new QWidget);
        dialog.addPage(SettingsDialog::Page::Inaturalist, QStringLiteral("iNaturalist"), new QWidget);
        QCOMPARE(list->count(), 6);
        QCOMPARE(list->item(4)->text(), QStringLiteral("iNaturalist"));
        QCOMPARE(list->item(5)->text(), QStringLiteral("Catalogues"));
        QVERIFY(!dialog.isPageShown(SettingsDialog::Page::Inaturalist));
        QVERIFY(dialog.isPageShown(SettingsDialog::Page::Catalogues));   // what's on this computer, at least
        dialog.showPage(SettingsDialog::Page::Inaturalist);   // hidden: stays put
        QCOMPARE(dialog.currentPage(), SettingsDialog::Page::Appearance);
        dialog.sync(true);
        QVERIFY(dialog.isPageShown(SettingsDialog::Page::Inaturalist));
        dialog.addPage(SettingsDialog::Page::Ebird, QStringLiteral("eBird"), new QWidget);
        QCOMPARE(list->item(5)->text(), QStringLiteral("eBird"));
        dialog.sync(false);
        QVERIFY(!dialog.isPageShown(SettingsDialog::Page::Ebird));   // Advanced only
        dialog.sync(true);
        QVERIFY(dialog.isPageShown(SettingsDialog::Page::Catalogues));
        dialog.showPage(SettingsDialog::Page::Inaturalist);
        QCOMPARE(dialog.currentPage(), SettingsDialog::Page::Inaturalist);
        dialog.sync(false);   // gone from under it: back to General
        QCOMPARE(dialog.currentPage(), SettingsDialog::Page::General);
    }

    void organisePage()
    {
        Settings settings;
        settings.setGpxTracksFolder(QStringLiteral("/tracks"));
        SettingsDialog dialog(settings, false);
        dialog.showPage(SettingsDialog::Page::OrganiseNaming);
        QSignalSpy changed(&dialog, &SettingsDialog::organiseSettingsChanged);

        auto *gpx = dialog.findChild<QLineEdit *>(QStringLiteral("settingsGpxFolder"));
        QCOMPARE(QDir::fromNativeSeparators(gpx->text()), QStringLiteral("/tracks"));
        withText<QPushButton>(&dialog, QStringLiteral("None"))->click();
        QVERIFY(Settings().gpxTracksFolder().isEmpty());
        QVERIFY(gpx->text().isEmpty());

        auto *rename = withText<QCheckBox>(&dialog, QStringLiteral("Organise into Folders also renames the photos"));
        rename->setChecked(!rename->isChecked());
        QCOMPARE(Settings().organiseRenameOnOrganise(), rename->isChecked());
        auto *places = withText<QCheckBox>(&dialog, QStringLiteral("Show each photo's place (looked up from its GPS)"));
        places->setChecked(!places->isChecked());
        QCOMPARE(Settings().organiseShowPlaces(), places->isChecked());
        QCOMPARE(changed.size(), 1);

        // The RAW location: the same three ways as Set Location.
        withText<QRadioButton>(&dialog, QStringLiteral("Inside the RAW only (no .xmp file)"))->click();
        QVERIFY(Settings().geotagWriteIntoRaw() && !Settings().geotagRawSidecar());
        withText<QRadioButton>(&dialog, QStringLiteral("In an .xmp sidecar and inside the RAW"))->click();
        QVERIFY(Settings().geotagWriteIntoRaw() && Settings().geotagRawSidecar());
        withText<QRadioButton>(&dialog, QStringLiteral("In an .xmp sidecar file only"))->click();
        QVERIFY(!Settings().geotagWriteIntoRaw());

        withText<QRadioButton>(&dialog, QStringLiteral("Aerial photos"))->click();
        QVERIFY(Settings().mapSatellite());
        QCOMPARE(changed.size(), 2);

        auto *author = dialog.findChild<QLineEdit *>(QStringLiteral("settingsAuthor"));
        author->setText(QStringLiteral("Chris"));
        emit author->editingFinished();
        QCOMPARE(Settings().exportAuthorName(), QStringLiteral("Chris"));

        // The patterns, described (the default until one is built).
        auto *pattern = dialog.findChild<QLabel *>(QStringLiteral("settingsExportPattern"));
        QCOMPARE(pattern->text(), FileNamingDialog::defaultPattern().describe());
        collection::FileNamePattern mine;
        mine.parts = {collection::NamePart{collection::NameToken::CommonName, {}}};
        settings.setLibraryRenamePattern(mine);
        dialog.sync(false);
        QCOMPARE(dialog.findChild<QLabel *>(QStringLiteral("settingsRenamePattern"))->text(), mine.describe());

        // Rejecting in the library: ask, just hide, or hide and rename.
        auto *reject = dialog.findChild<QComboBox *>(QStringLiteral("rejectMode"));
        QCOMPARE(reject->currentIndex(), 0);
        reject->setCurrentIndex(2);
        QVERIFY(!Settings().rejectAsk() && Settings().rejectRename());
        reject->setCurrentIndex(1);
        QVERIFY(!Settings().rejectAsk() && !Settings().rejectRename());
        reject->setCurrentIndex(0);
        QVERIFY(Settings().rejectAsk());
        settings.setRejectAsk(false);
        settings.setRejectRename(true);
        dialog.sync(false);
        QCOMPARE(reject->currentIndex(), 2);
    }

    void generalPage()
    {
        Settings settings;
        settings.setGuideShowAtStartup(true);
        settings.setPhotoOfDayAtStartup(true);
        SettingsDialog dialog(settings, false);
        QSignalSpy features(&dialog, &SettingsDialog::featureModeRequested);
        QSignalSpy guide(&dialog, &SettingsDialog::guideAtStartupChanged);

        auto *basic = withText<QRadioButton>(&dialog, QStringLiteral("Basic"));
        auto *advanced = withText<QRadioButton>(&dialog, QStringLiteral("Advanced"));
        QVERIFY(basic && advanced && basic->isChecked());
        advanced->click();
        QCOMPARE(features.size(), 1);
        QCOMPARE(features.at(0).at(0).toBool(), true);

        auto *guideBox = withText<QCheckBox>(&dialog, QStringLiteral("Open the Getting Started guide while the basics aren't done"));
        auto *photoBox = withText<QCheckBox>(&dialog, QStringLiteral("Show the Nature Photo of the Day"));
        QVERIFY(guideBox && photoBox && guideBox->isChecked() && photoBox->isChecked());
        guideBox->click();
        photoBox->click();
        QVERIFY(!Settings().guideShowAtStartup());
        QVERIFY(!Settings().photoOfDayAtStartup());
        QCOMPARE(guide.size(), 1);
        QCOMPARE(guide.at(0).at(0).toBool(), false);

        // Changed elsewhere: sync() shows it, and asks nothing.
        settings.setPhotoOfDayAtStartup(true);
        dialog.sync(false);
        QVERIFY(photoBox->isChecked());
        QVERIFY(basic->isChecked());
        QCOMPARE(features.size(), 1);
    }

    // The tree PhotoLife opens with: the one last used, or a chosen one. A
    // chosen tree since deleted shows as the one last used.
    void startupTree()
    {
        Settings settings;
        QCOMPARE(settings.startupTree(), 0);
        settings.setStartupTree(9);
        SettingsDialog dialog(settings, false);
        QCOMPARE(Settings().startupTree(), 9);   // the trees not given yet: left as it is
        settings.setStartupTree(0);
        auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("startupTree"));
        QVERIFY(combo);
        QVERIFY(!combo->isEnabled());   // no trees yet
        QCOMPARE(combo->currentText(), QStringLiteral("The one last used"));

        dialog.setTrees({{4, QStringLiteral("Birds of Victoria")}, {9, QStringLiteral("Orchids of Victoria")}});
        QVERIFY(combo->isEnabled());
        QCOMPARE(combo->count(), 3);
        combo->setCurrentIndex(combo->findText(QStringLiteral("Orchids of Victoria")));
        QCOMPARE(Settings().startupTree(), 9);

        dialog.setTrees({{4, QStringLiteral("Birds of Victoria")}});   // the orchids deleted
        QCOMPARE(combo->currentText(), QStringLiteral("The one last used"));
        QCOMPARE(Settings().startupTree(), 0);   // and so it is
        combo->setCurrentIndex(1);
        QCOMPARE(Settings().startupTree(), 4);
    }

    void defaultRanks()
    {
        Settings settings;
        SettingsDialog dialog(settings, true);
        QSignalSpy changed(&dialog, &SettingsDialog::defaultRanksChanged);

        auto *tribe = dialog.findChild<QCheckBox *>(QStringLiteral("rank_tribe"));
        auto *genus = dialog.findChild<QCheckBox *>(QStringLiteral("rank_genus"));
        QVERIFY(tribe && genus);
        QVERIFY(tribe->isChecked() && genus->isChecked());   // all shown to start with
        QVERIFY(genus->font().bold() && !tribe->font().bold());

        tribe->click();
        QCOMPARE(Settings().treeHiddenRanks(), QStringList{QStringLiteral("tribe")});
        QCOMPARE(changed.size(), 1);

        dialog.findChild<QPushButton *>(QStringLiteral("ranksMainOnly"))->click();
        const QStringList hidden = Settings().treeHiddenRanks();
        QVERIFY(hidden.contains(QStringLiteral("subfamily")) && hidden.contains(QStringLiteral("subspecies")));
        QVERIFY(hidden.contains(QStringLiteral("epifamily")));   // a rarer one, not listed
        for (const QStringList &band : SettingsDialog::rankBands())
            QVERIFY(!hidden.contains(band.first()));
        QVERIFY(!hidden.contains(QStringLiteral("hybrid")));
        QVERIFY(genus->isChecked() && !tribe->isChecked());
        QCOMPARE(changed.size(), 2);

        // Again: nothing new, so nothing to show.
        dialog.findChild<QPushButton *>(QStringLiteral("ranksMainOnly"))->click();
        QCOMPARE(changed.size(), 2);

        dialog.findChild<QPushButton *>(QStringLiteral("ranksShowAll"))->click();
        QVERIFY(Settings().treeHiddenRanks().isEmpty());
        QVERIFY(tribe->isChecked());
        QCOMPARE(changed.size(), 3);

        // Made the default from the tree's Ranks chip: sync() shows it.
        settings.setTreeHiddenRanks({QStringLiteral("genus")});
        dialog.sync(true);
        QVERIFY(!genus->isChecked() && tribe->isChecked());
        QCOMPARE(changed.size(), 3);
    }

    // SHOT_OUT=<dir>: each page in light and dark, to inspect.
    void picture()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        Settings settings;
        settings.setTreeHiddenRanks({QStringLiteral("tribe"), QStringLiteral("subtribe"), QStringLiteral("subfamily")});
        for (const ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
            AppearancePrefs p;
            p.themeMode = mode;
            ThemeManager::instance().apply(*qApp, p);
            SettingsDialog dialog(settings, true);
            dialog.setTrees({{4, QStringLiteral("Birds of Victoria")}, {9, QStringLiteral("Orchids of Victoria")}});
            dialog.show();
            for (int page = 0; page < 4; ++page) {
                dialog.showPage(SettingsDialog::Page(page));
                QCoreApplication::processEvents();
                QVERIFY(dialog.grab().save(QStringLiteral("%1/settings-%2-%3.png")
                                               .arg(out, mode == ThemeMode::Dark ? "dark" : "light")
                                               .arg(page)));
            }
        }
    }
};

QTEST_MAIN(TestSettingsDialog)
#include "tst_settingsdialog.moc"
