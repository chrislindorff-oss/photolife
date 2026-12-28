// The iNaturalist account at the tools' tabs' right: what it says, and its
// pop-up's fields saved when it closes.

#include "app/Application.h"
#include "settings/Settings.h"
#include "ui/InatAccountChip.h"
#include "ui/InatToolsView.h"

#include <QFrame>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QtTest>

using namespace pl;

namespace {
QString jwtExpiring(const QDateTime &when)
{
    const QByteArray payload =
        QJsonDocument(QJsonObject{{QStringLiteral("exp"), double(when.toSecsSinceEpoch())}}).toJson(QJsonDocument::Compact);
    const auto b64 = [](const QByteArray &b) {
        return QString::fromLatin1(b.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    };
    return b64("{\"alg\":\"HS512\"}") + QLatin1Char('.') + b64(payload) + QStringLiteral(".sig");
}
} // namespace

class TestInatAccountChip : public QObject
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

    void whatItSays()
    {
        QCOMPARE(InatAccountChip::textFor({}, {}), QStringLiteral("Set Up Account"));
        QCOMPARE(InatAccountChip::textFor(QStringLiteral("chrisl"), {}), QStringLiteral("chrisl \u00B7 no token"));
        QCOMPARE(InatAccountChip::textFor(QStringLiteral("chrisl"), jwtExpiring(QDateTime::currentDateTimeUtc().addSecs(-60))),
                 QStringLiteral("chrisl \u00B7 token expired"));
        QCOMPARE(InatAccountChip::textFor(QStringLiteral("chrisl"), jwtExpiring(QDateTime::currentDateTimeUtc().addSecs(3600))),
                 QStringLiteral("chrisl \u00B7 signed in"));
    }

    void thePopupSavesWhenItCloses()
    {
        m_app->settings().setInatUsername({});
        auto *bar = new InatAccountBar(*m_app);
        InatAccountChip chip(bar);
        chip.show();
        QVERIFY(QTest::qWaitForWindowExposed(&chip));
        QCOMPARE(chip.text(), QStringLiteral("Set Up Account"));
        QVERIFY(chip.property("needsSetup").toBool());

        bar->focusUsername();   // "enter your username" elsewhere: the pop-up opens
        QVERIFY(chip.popup()->isVisible());
        auto *username = chip.popup()->findChildren<QLineEdit *>().first();
        username->setText(QStringLiteral("naturalist42"));
        QCOMPARE(chip.text(), QStringLiteral("naturalist42 \u00B7 no token"));   // as you type
        QVERIFY(m_app->settings().inatUsername().isEmpty());                     // not saved yet
        chip.popup()->hide();
        QCOMPARE(m_app->settings().inatUsername(), QStringLiteral("naturalist42"));
        QVERIFY(!chip.property("needsSetup").toBool());
    }
};

QTEST_MAIN(TestInatAccountChip)
#include "tst_inataccountchip.moc"
