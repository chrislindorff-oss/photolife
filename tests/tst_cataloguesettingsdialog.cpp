#include <QtTest>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPushButton>

#include "settings/SecretStore.h"
#include "ui/CatalogueSettingsDialog.h"

#include <QLabel>
#include <QSpinBox>

using namespace pl;

class TestCatalogueSettingsDialog : public QObject
{
    Q_OBJECT

private slots:
    void driveProfileRoundTrips()
    {
        Settings::CatalogueProfile p;
        p.id = QStringLiteral("club");
        p.server = true;
        p.name = QStringLiteral("Club");
        p.pg.pgHost = QStringLiteral("h");
        p.pg.pgDbName = QStringLiteral("db");
        p.pg.pgUser = QStringLiteral("u");
        p.userName = QStringLiteral("Bob");
        p.libraryRoot = QStringLiteral("/photos");
        p.photoStore = QString::fromLatin1(Settings::kPhotoStoreDrive);
        p.drive.clientId = QStringLiteral("cid");
        p.drive.clientSecret = QStringLiteral("sec");
        p.drive.folderId = QStringLiteral("FOLDER");
        p.drive.refreshToken = QStringLiteral("rt");
        p.drive.account = QStringLiteral("bob@example.com");

        CatalogueSettingsDialog dialog(p);
        auto *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(ok->isEnabled());
        const auto back = dialog.profile();
        QCOMPARE(back.photoStore, p.photoStore);
        QCOMPARE(back.drive.refreshToken, QStringLiteral("rt"));
        QCOMPARE(back.drive.folderId, QStringLiteral("FOLDER"));

        // Pasting the folder's link keeps just its ID.
        dialog.findChild<QLineEdit *>(QStringLiteral("driveFolder"))
            ->setText(QStringLiteral("https://drive.google.com/drive/folders/NEWID?usp=sharing"));
        QCOMPARE(dialog.profile().drive.folderId, QStringLiteral("NEWID"));

        // Another OAuth client needs another sign-in.
        auto *client = dialog.findChild<QLineEdit *>(QStringLiteral("driveClientId"));
        client->setFocus();
        QTest::keyClick(client, Qt::Key_X);
        QVERIFY(dialog.profile().drive.refreshToken.isEmpty());
        QVERIFY(!ok->isEnabled());
    }

    // A pasted connection string fills in the connection.
    void connectionStringFillsTheFields()
    {
        CatalogueSettingsDialog dialog(Settings::CatalogueProfile{});
        dialog.findChild<QLineEdit *>(QStringLiteral("connectionString"))
            ->setText(QStringLiteral("postgresql://club_owner:s3cret@ep-cool-lab-12345.ap-southeast-2.aws.neon.tech:6543/"
                                     "naturedb?sslmode=require&channel_binding=require"));
        const Settings::CatalogueProfile p = dialog.profile();
        QCOMPARE(p.pg.pgHost, QStringLiteral("ep-cool-lab-12345.ap-southeast-2.aws.neon.tech"));
        QCOMPARE(p.pg.pgPort, 6543);
        QCOMPARE(p.pg.pgDbName, QStringLiteral("naturedb"));
        QCOMPARE(p.pg.pgUser, QStringLiteral("club_owner"));
        QCOMPARE(p.pg.pgPassword, QStringLiteral("s3cret"));
        QCOMPARE(p.pg.pgSslMode, QStringLiteral("require"));
        QCOMPARE(p.name, QStringLiteral("naturedb"));   // until named
        auto *message = dialog.findChild<QLabel *>(QStringLiteral("dialogMessage"));
        QCOMPARE(message->property("tone").toString(), QStringLiteral("ok"));

        QVERIFY(!dialog.applyConnectionString(QStringLiteral("https://example.org/db")));
        dialog.findChild<QLineEdit *>(QStringLiteral("connectionString"))->setText(QStringLiteral("not one"));
        QCOMPARE(message->property("tone").toString(), QStringLiteral("error"));
        QCOMPARE(dialog.profile().pg.pgHost, p.pg.pgHost);   // left as it was
    }

    // Test Connection says how it went in the dialog, not in a message box.
    void testConnectionReportsInline()
    {
        Settings::CatalogueProfile p;
        p.pg.pgHost = QStringLiteral("127.0.0.1");
        p.pg.pgPort = 1;   // nothing listens there
        p.pg.pgDbName = QStringLiteral("db");
        p.pg.pgUser = QStringLiteral("u");
        CatalogueSettingsDialog dialog(p);
        QPushButton *test = nullptr;
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text() == QStringLiteral("Test Connection"))
                test = b;
        QVERIFY(test);
        test->click();   // returns at once: refused (or no Postgres driver)
        auto *message = dialog.findChild<QLabel *>(QStringLiteral("dialogMessage"));
        QCOMPARE(message->property("tone").toString(), QStringLiteral("error"));
        QVERIFY(message->text().startsWith(QStringLiteral("Couldn't connect")));
        QVERIFY(!message->isHidden());
    }

    // The note says where the password really goes.
    void notesWhereSecretsAreKept()
    {
        Settings::setSecretStore(nullptr);
        QVERIFY(CatalogueSettingsDialog::secretsNote().contains(QStringLiteral("settings file")));
        MemorySecretStore keychain;
        Settings::setSecretStore(&keychain);
        QVERIFY(CatalogueSettingsDialog::secretsNote().contains(QStringLiteral("system keychain")));
        MemorySecretStore none(false);
        Settings::setSecretStore(&none);
        QVERIFY(CatalogueSettingsDialog::secretsNote().contains(QStringLiteral("settings file")));
        Settings::setSecretStore(nullptr);
    }

    void plainProfileNeedsNoStorage()
    {
        Settings::CatalogueProfile p;
        p.server = true;
        p.pg.pgHost = QStringLiteral("h");
        p.pg.pgDbName = QStringLiteral("db");
        p.pg.pgUser = QStringLiteral("u");
        p.userName = QStringLiteral("Bob");
        p.libraryRoot = QStringLiteral("/photos");
        CatalogueSettingsDialog dialog(p);
        QVERIFY(dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());
        QCOMPARE(dialog.profile().photoStore, QString::fromLatin1(Settings::kPhotoStoreNone));
    }
};

QTEST_MAIN(TestCatalogueSettingsDialog)
#include "tst_cataloguesettingsdialog.moc"
