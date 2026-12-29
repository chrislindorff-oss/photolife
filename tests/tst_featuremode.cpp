#include "TestHome.h"

#include <QtTest>

#include <QCoreApplication>
#include <QSettings>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "db/Database.h"
#include "pl/Version.h"
#include "settings/Settings.h"
#include "ui/FeatureMode.h"

#include <memory>

using namespace pl;

// The first time PhotoLife decides Basic or Advanced: Basic for a fresh
// start, Advanced for an install already in use.
class TestFeatureMode : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void freshStartIsBasic();
    void photosMeanAdvanced();
    void aReferenceTreeMeansAdvanced();
    void aServerCatalogueMeansAdvanced();
    void anInatUsernameMeansAdvanced();
    void theChoiceIsRemembered();

private:
    bool run(const QString &sql);

    QTemporaryDir m_tmp;
    std::unique_ptr<Database> m_db;
};

void TestFeatureMode::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QString::fromLatin1(kOrgName));
    QCoreApplication::setOrganizationDomain(QString::fromLatin1(kOrgDomain));
    // Its own settings file: tst_settings, run alongside it (ctest -j), uses
    // PhotoLife's and writes server profiles, an iNat username and the
    // Basic/Advanced choice into it -- which a fresh start must not see.
    QCoreApplication::setApplicationName(QString::fromLatin1(kAppName) + QStringLiteral("-tst_featuremode"));
    testhome::use();   // its own settings file: not the registry, nor the real one
}

void TestFeatureMode::init()
{
    QSettings().clear();
    QVERIFY(m_tmp.isValid());
    m_db = std::make_unique<Database>();
    QVERIFY(m_db->open(m_tmp.filePath(QStringLiteral("catalogue.db"))));
}

void TestFeatureMode::cleanup()
{
    m_db.reset();
    QFile::remove(m_tmp.filePath(QStringLiteral("catalogue.db")));
    QSettings().clear();
}

bool TestFeatureMode::run(const QString &sql)
{
    QSqlQuery q(QSqlDatabase::database(m_db->connectionName()));
    return q.exec(sql);
}

void TestFeatureMode::freshStartIsBasic()
{
    Settings s;
    QVERIFY(!s.hasAdvancedFeaturesChoice());
    QVERIFY(!defaultAdvancedFeatures(m_db->connectionName(), s));
}

void TestFeatureMode::photosMeanAdvanced()
{
    QVERIFY(run(QStringLiteral("INSERT INTO folder (id, path, name, depth) VALUES (1, '/p', 'p', 0)")));
    QVERIFY(run(QStringLiteral("INSERT INTO capture (folder_id, base_name) VALUES (1, 'Flame Robin')")));
    Settings s;
    QVERIFY(defaultAdvancedFeatures(m_db->connectionName(), s));
}

void TestFeatureMode::aReferenceTreeMeansAdvanced()
{
    QVERIFY(run(QStringLiteral("INSERT INTO project (name) VALUES ('Orchids of Victoria')")));
    Settings s;
    QVERIFY(defaultAdvancedFeatures(m_db->connectionName(), s));
}

void TestFeatureMode::aServerCatalogueMeansAdvanced()
{
    Settings s;
    Settings::CatalogueProfile club;
    club.server = true;
    club.name = QStringLiteral("Nature Photo Club");
    s.saveServerProfile(club);
    QVERIFY(defaultAdvancedFeatures(m_db->connectionName(), s));
}

void TestFeatureMode::anInatUsernameMeansAdvanced()
{
    Settings s;
    s.setInatUsername(QStringLiteral("someone"));
    QVERIFY(defaultAdvancedFeatures(m_db->connectionName(), s));
}

void TestFeatureMode::theChoiceIsRemembered()
{
    {
        Settings s;
        s.setAdvancedFeatures(false);
    }
    Settings s;
    QVERIFY(s.hasAdvancedFeaturesChoice());
    QVERIFY(!s.advancedFeatures());
}

QTEST_GUILESS_MAIN(TestFeatureMode)
#include "tst_featuremode.moc"
