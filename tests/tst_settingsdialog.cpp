// File > Settings: its pages, each change saved at once -- Basic/Advanced
// asked of MainWindow, the start-up boxes, the default ranks (and their
// Show All / Main Ranks Only) -- and sync() following changes made elsewhere.

#include "settings/Settings.h"
#include "ui/SettingsDialog.h"
#include "ui/ThemeManager.h"

#include <QApplication>
#include <QCheckBox>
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
        QCOMPARE(list->count(), 3);
        QCOMPARE(list->item(0)->text(), QStringLiteral("General"));
        QCOMPARE(dialog.currentPage(), SettingsDialog::Page::General);
        auto *stack = dialog.findChild<QStackedWidget *>();
        dialog.showPage(SettingsDialog::Page::ReferenceTrees);
        QCOMPARE(list->currentRow(), 2);
        QCOMPARE(stack->currentIndex(), 2);
        dialog.showPage(SettingsDialog::Page::Appearance);
        QCOMPARE(stack->currentIndex(), 1);
        QVERIFY(withText<QRadioButton>(&dialog, QStringLiteral("Darkroom")));   // the Appearance page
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
            dialog.show();
            for (int page = 0; page < 3; ++page) {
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
