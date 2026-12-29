// Settings > iNaturalist: each choice saved at once, and read again when
// shown (the tools change them too); the account kept with the chip's.

#include "app/Application.h"
#include "settings/Settings.h"
#include "ui/InatSettingsPage.h"
#include "ui/InatToolsView.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QRadioButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>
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

class TestInatSettingsPage : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath(QStringLiteral("cache")).toUtf8());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
    }

    void choicesAreSaved()
    {
        Settings &s = m_app->settings();
        s.setInatMatchWindow(0);
        s.setInatUploadGeoprivacy(QStringLiteral("open"));
        s.setInatUploadSplitByDistance(false);
        InatSettingsPage page(*m_app);
        QVERIFY(withText<QRadioButton>(&page, QStringLiteral("Within 10 minutes"))->isChecked());

        withText<QRadioButton>(&page, QStringLiteral("Within a day"))->click();
        QCOMPARE(s.inatMatchWindow(), 2);

        auto *geo = page.findChild<QComboBox *>();
        geo->setCurrentIndex(1);
        QCOMPARE(s.inatUploadGeoprivacy(), QStringLiteral("obscured"));

        auto *distance = withText<QCheckBox>(&page, QStringLiteral("and within"));
        QVERIFY(distance && !distance->isChecked());
        distance->click();
        QVERIFY(s.inatUploadSplitByDistance());
        const QList<QSpinBox *> spins = page.findChildren<QSpinBox *>();
        QCOMPARE(spins.size(), 2);
        QVERIFY(spins.at(1)->isEnabled());
        spins.at(0)->setValue(45);
        QCOMPARE(s.inatUploadGapMinutes(), 45);

        auto *trees = withText<QCheckBox>(&page, QStringLiteral("Only suggest taxa in my trees"));
        trees->setChecked(!trees->isChecked());
        QCOMPARE(s.inatIdentifyTreesOnly(), trees->isChecked());
        auto *rename = withText<QCheckBox>(&page, QStringLiteral("Rename matched photos with the common name"));
        rename->setChecked(!rename->isChecked());
        QCOMPARE(s.inatRenameWithCommonName(), rename->isChecked());
    }

    // Changed by a tool meanwhile: shown as it is now.
    void readAgainWhenShown()
    {
        Settings &s = m_app->settings();
        InatSettingsPage page(*m_app);
        s.setInatUploadGeoprivacy(QStringLiteral("private"));
        s.setInatMatchWindow(1);
        s.setInatUsername(QStringLiteral("naturalist42"));
        page.show();
        QCOMPARE(page.findChild<QComboBox *>()->currentData().toString(), QStringLiteral("private"));
        QVERIFY(withText<QRadioButton>(&page, QStringLiteral("Within 2 hours"))->isChecked());
        bool shown = false;
        for (QLineEdit *e : page.findChildren<QLineEdit *>())
            shown = shown || e->text() == QStringLiteral("naturalist42");
        QVERIFY(shown);
    }

    // The username saved here: the chip's bar takes it up.
    void accountKeptInStep()
    {
        InatSettingsPage page(*m_app);
        InatAccountBar chipBar(*m_app);
        connect(&page, &InatSettingsPage::accountChanged, &chipBar, &InatAccountBar::reload);
        QSignalSpy changed(&page, &InatSettingsPage::accountChanged);
        auto *bar = page.findChild<InatAccountBar *>();
        QLineEdit *user = nullptr;
        for (QLineEdit *e : bar->findChildren<QLineEdit *>())
            if (e->echoMode() == QLineEdit::Normal)
                user = e;
        QVERIFY(user);
        user->setText(QStringLiteral("someone_else"));
        bar->commit();
        QCOMPARE(changed.size(), 1);
        QCOMPARE(m_app->settings().inatUsername(), QStringLiteral("someone_else"));
        QCOMPARE(chipBar.username(), QStringLiteral("someone_else"));
    }
};

QTEST_MAIN(TestInatSettingsPage)
#include "tst_inatsettingspage.moc"
