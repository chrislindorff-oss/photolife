#include <QtTest>

#include "organise/OrganiseSession.h"
#include "organise/OrganiseStages.h"

using namespace pl::organise;

namespace {

QList<Item> shots(int n, int withGps = 0)
{
    QList<Item> items;
    const QDateTime start(QDate(2026, 12, 1), QTime(9, 0));
    for (int i = 0; i < n; ++i) {
        Item it;
        it.baseName = QStringLiteral("DSC_%1").arg(1000 + i);
        it.files = {QStringLiteral("/tmp/day/%1.JPG").arg(it.baseName)};
        it.kinds = {QStringLiteral("JPG")};
        it.previewPath = it.files.first();
        it.taken = start.addSecs(60 * i);
        if (i < withGps) {
            it.latitude = -37.8;
            it.longitude = 144.9;
        }
        items << it;
    }
    return items;
}

} // namespace

class TestOrganiseStages : public QObject
{
    Q_OBJECT

private slots:
    void nothingOpen()
    {
        OrganiseSession s;
        const StageReport r = stagesFor(s, {});
        QCOMPARE(r.firstUnfinished, Stage::BringIn);
        QVERIFY(!r.at(Stage::BringIn).done);
        QCOMPARE(r.at(Stage::BringIn).summary, QStringLiteral("No folder open"));
        for (int i = 1; i < kStageCount; ++i)
            QVERIFY(!r.stages[size_t(i)].done);
    }

    void emptyFolder()
    {
        OrganiseSession s;
        s.setItems(QStringLiteral("/tmp/day"), {});
        const StageReport r = stagesFor(s, {});
        QVERIFY(!r.at(Stage::BringIn).done);
        QCOMPARE(r.at(Stage::BringIn).summary, QStringLiteral("No photos in this folder"));
        QCOMPARE(r.firstUnfinished, Stage::BringIn);
    }

    void freshFolderStartsNaming()
    {
        OrganiseSession s;
        s.setItems(QStringLiteral("/tmp/day"), shots(5));
        const StageReport r = stagesFor(s, {});
        QVERIFY(r.at(Stage::BringIn).done);
        QCOMPARE(r.at(Stage::BringIn).summary, QStringLiteral("5 photo(s)"));
        QVERIFY(!r.at(Stage::NameCull).done);
        QCOMPARE(r.at(Stage::NameCull).summary, QStringLiteral("Nothing named yet"));
        QCOMPARE(r.at(Stage::Locate).summary, QStringLiteral("5 without a location"));
        QCOMPARE(r.at(Stage::Organise).summary, QStringLiteral("Nothing to organise yet"));
        QCOMPARE(r.firstUnfinished, Stage::NameCull);
    }

    void pendingPhotosAreMentioned()
    {
        OrganiseSession s;
        const QList<Item> all = shots(8);
        s.setItems(QStringLiteral("/tmp/day"), all.mid(0, 3), all.mid(3));
        QCOMPARE(stagesFor(s, {}).at(Stage::BringIn).summary, QStringLiteral("3 of 8 photo(s) read"));
    }

    void namingAndCulling()
    {
        OrganiseSession s;
        s.setItems(QStringLiteral("/tmp/day"), shots(6));
        s.setName(1, QStringLiteral("Scarlet Robin"));
        s.setRejected(3, true);
        StageReport r = stagesFor(s, {});
        // Photo 0 comes before the first name.
        QVERIFY(!r.at(Stage::NameCull).done);
        QCOMPARE(r.at(Stage::NameCull).summary, QStringLiteral("4 named · 1 reject(s) · 1 unnamed"));
        QCOMPARE(r.at(Stage::Organise).summary, QStringLiteral("Ready: 1 taxa, 1 reject(s)"));

        s.setRejected(0, true);
        r = stagesFor(s, {});
        QVERIFY(r.at(Stage::NameCull).done);
        // Locate is optional and nothing's on a track: on to Organise.
        QCOMPARE(r.firstUnfinished, Stage::Organise);

        s.setUnsure(2, true);
        r = stagesFor(s, {});
        QVERIFY(!r.at(Stage::NameCull).done);
        QVERIFY(r.at(Stage::NameCull).summary.endsWith(QStringLiteral("1 not sure")));
        QCOMPARE(r.firstUnfinished, Stage::NameCull);
    }

    void locateCountsKeptPhotosOnly()
    {
        OrganiseSession s;
        s.setItems(QStringLiteral("/tmp/day"), shots(4, 3));
        s.setName(0, QStringLiteral("Grey Fantail"));
        StageReport r = stagesFor(s, {});
        QVERIFY(!r.at(Stage::Locate).done);
        QCOMPARE(r.at(Stage::Locate).summary, QStringLiteral("1 without a location"));
        QCOMPARE(r.firstUnfinished, Stage::Organise);

        // The track could place it: Locate comes first.
        StageFacts facts;
        facts.onTrackWithoutLocation = 1;
        r = stagesFor(s, facts);
        QCOMPARE(r.at(Stage::Locate).summary, QStringLiteral("1 without a location · 1 on the track"));
        QCOMPARE(r.firstUnfinished, Stage::Locate);

        // A reject doesn't need a location.
        s.setRejected(3, true);
        r = stagesFor(s, {});
        QVERIFY(r.at(Stage::Locate).done);
        QCOMPARE(r.at(Stage::Locate).summary, QStringLiteral("All have a location"));
    }

    void organisedAndLibrary()
    {
        OrganiseSession s;
        s.setItems(QStringLiteral("/tmp/day"), {});
        StageFacts facts;
        facts.organisedHere = true;
        facts.inLibrary = true;
        facts.awaiting = true;
        StageReport r = stagesFor(s, facts);
        QVERIFY(r.at(Stage::BringIn).done);
        QCOMPARE(r.at(Stage::BringIn).summary, QStringLiteral("All sorted"));
        QVERIFY(r.at(Stage::NameCull).done);
        QVERIFY(r.at(Stage::Organise).done);
        QCOMPARE(r.at(Stage::Organise).summary, QStringLiteral("Organised"));
        QVERIFY(!r.at(Stage::Library).done);
        QCOMPARE(r.at(Stage::Library).summary, QStringLiteral("Waiting to join the library"));
        QCOMPARE(r.firstUnfinished, Stage::Library);

        facts.awaiting = false;
        r = stagesFor(s, facts);
        QVERIFY(r.at(Stage::Library).done);
        QCOMPARE(r.at(Stage::Library).summary, QStringLiteral("In the library"));
        // Everything done: the last stage.
        QCOMPARE(r.firstUnfinished, Stage::Library);

        facts.inLibrary = false;
        QCOMPARE(stagesFor(s, facts).at(Stage::Library).summary, QStringLiteral("Outside the library folders"));
    }

    void organisedButMoreNamedSince()
    {
        OrganiseSession s;
        s.setItems(QStringLiteral("/tmp/day"), shots(2));
        s.setName(0, QStringLiteral("Superb Fairywren"));
        StageFacts facts;
        facts.organisedHere = true;
        const StageReport r = stagesFor(s, facts);
        QVERIFY(!r.at(Stage::Organise).done);
        QCOMPARE(r.at(Stage::Organise).summary, QStringLiteral("Ready: 1 taxa"));
    }

    void names()
    {
        QCOMPARE(stageName(Stage::NameCull), QStringLiteral("Name & cull"));
        QVERIFY(stageIsOptional(Stage::Locate));
        QVERIFY(!stageIsOptional(Stage::Organise));
    }
};

QTEST_GUILESS_MAIN(TestOrganiseStages)
#include "tst_organisestages.moc"
