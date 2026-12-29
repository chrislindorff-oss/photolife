// Settings > Appearance: each choice is saved and shows at once, Dark Mode
// (read by builds without Appearance) keeps up, Reset goes back to the
// defaults, and an adjusted custom accent says so.

#include "TestHome.h"

#include "settings/Settings.h"
#include "ui/AppearancePage.h"
#include "ui/ThemeManager.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QStandardPaths>
#include <QToolButton>
#include <QtTest>

using namespace pl;

namespace {

QRadioButton *radio(QWidget *dialog, const QString &text)
{
    for (QRadioButton *b : dialog->findChildren<QRadioButton *>())
        if (b->text() == text)
            return b;
    return nullptr;
}

} // namespace

class TestAppearancePage : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("PhotoLifeTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_appearancepage"));
        testhome::use();   // its own settings file: not the registry, nor the real one
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
    }

    void init()
    {
        QSettings().clear();
        ThemeManager::instance().apply(*qApp, AppearancePrefs{});
    }

    void choicesSaveAndShow()
    {
        Settings settings;
        AppearancePage dialog(settings);

        QRadioButton *dark = radio(&dialog, QStringLiteral("Dark"));
        QVERIFY(dark);
        QVERIFY(radio(&dialog, QStringLiteral("Same as the system"))->isChecked());
        dark->click();
        QVERIFY(ThemeManager::instance().isDark());
        QCOMPARE(Settings().appearance().themeMode, ThemeMode::Dark);
        QVERIFY(Settings().darkModeEnabled());   // older builds follow

        radio(&dialog, QStringLiteral("Compact"))->click();
        radio(&dialog, QStringLiteral("125%"))->click();
        radio(&dialog, QStringLiteral("Darkroom"))->click();
        const AppearancePrefs saved = Settings().appearance();
        QCOMPARE(saved.density, Density::Compact);
        QCOMPARE(saved.fontScale, 1.25);
        QCOMPARE(saved.viewerCanvas, ViewerCanvasTone::Darkroom);
        QCOMPARE(saved.themeMode, ThemeMode::Dark);   // the earlier choice kept
        QCOMPARE(ThemeManager::instance().prefs(), saved);

        // An accent swatch.
        QToolButton *plum = nullptr;
        for (QToolButton *b : dialog.findChildren<QToolButton *>())
            if (b->toolTip() == QStringLiteral("Plum"))
                plum = b;
        QVERIFY(plum);
        plum->click();
        QCOMPARE(Settings().appearance().accent, AccentPreset::Plum);

        // Reset: the defaults, System included -- and the dialog shows them.
        auto *box = dialog.findChild<QDialogButtonBox *>();
        box->button(QDialogButtonBox::RestoreDefaults)->click();
        QCOMPARE(Settings().appearance(), AppearancePrefs{});
        QCOMPARE(ThemeManager::instance().prefs(), AppearancePrefs{});
        QVERIFY(!ThemeManager::instance().isDark());
        QVERIFY(!Settings().darkModeEnabled());
        QVERIFY(radio(&dialog, QStringLiteral("Same as the system"))->isChecked());
        QVERIFY(radio(&dialog, QStringLiteral("100%"))->isChecked());
    }

    // Changed elsewhere (View > Theme): the dialog follows.
    void followsOtherChanges()
    {
        Settings settings;
        AppearancePage dialog(settings);
        AppearancePrefs p = ThemeManager::instance().prefs();
        p.themeMode = ThemeMode::Light;
        AppearancePage::commit(settings, p);
        QVERIFY(radio(&dialog, QStringLiteral("Light"))->isChecked());
    }

    void adjustedAccentIsExplained()
    {
        Settings settings;
        AppearancePage dialog(settings);
        AppearancePrefs p;
        p.themeMode = ThemeMode::Light;
        p.accent = AccentPreset::Custom;
        p.customAccentHex = QStringLiteral("#FFFF00");
        AppearancePage::commit(settings, p);

        bool explained = false;
        for (QLabel *l : dialog.findChildren<QLabel *>())
            explained = explained || l->text().contains(QStringLiteral("Adjusted for readability"));
        QVERIFY(explained);

        p.themeMode = ThemeMode::Dark;   // yellow reads on dark as it is
        AppearancePage::commit(settings, p);
        for (QLabel *l : dialog.findChildren<QLabel *>())
            QVERIFY(!l->text().contains(QStringLiteral("Adjusted")));
    }

    // SHOT_OUT=<dir>: the dialog in light and dark, to inspect.
    void picture()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        Settings settings;
        for (const ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
            AppearancePrefs p;
            p.themeMode = mode;
            p.accent = AccentPreset::Custom;
            p.customAccentHex = QStringLiteral("#FFFF00");
            AppearancePage::commit(settings, p);
            AppearancePage dialog(settings);
            dialog.show();
            QCoreApplication::processEvents();
            QVERIFY(dialog.grab().save(out + (mode == ThemeMode::Dark ? "/appearance-dark.png" : "/appearance-light.png")));
        }
    }
};

QTEST_MAIN(TestAppearancePage)
#include "tst_appearancepage.moc"
