// New Reference Tree: the group and region are picked from iNaturalist's
// matches as you type (scripted here), the name is filled in, the tree's size
// is shown, and what's built is exactly what was picked.

#include "ui/NewProjectDialog.h"
#include "ui/RegionMap.h"

#include "FakeTransport.h"
#include "net/HttpClient.h"
#include "net/INatClient.h"
#include "net/TileCache.h"
#include "ui/ThemeManager.h"

#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QUrlQuery>
#include <QtTest>

using namespace pl;

class TestNewProjectDialog : public QObject
{
    Q_OBJECT

private:
    struct Fixture {
        FakeTransport *transport = nullptr;
        std::unique_ptr<net::HttpClient> http;
        std::unique_ptr<net::INatClient> inat;
        std::unique_ptr<NewProjectDialog> dialog;
        QLineEdit *taxon = nullptr;
        QLineEdit *place = nullptr;
        QLineEdit *name = nullptr;
        QListWidget *taxa = nullptr;
        QListWidget *places = nullptr;
        QPushButton *build = nullptr;
        QLabel *size = nullptr;
        RegionMap *map = nullptr;

        explicit Fixture(bool fail = false, net::TileCache *tiles = nullptr)
        {
            auto fake = std::make_unique<FakeTransport>();
            transport = fake.get();
            transport->responder = [fail](const net::Transport::Request &req, int) {
                if (fail)
                    return FakeTransport::httpStatus(503);
                const QString path = req.url.path();
                const QString q = QUrlQuery(req.url).queryItemValue(QStringLiteral("q"));
                if (path.endsWith(QStringLiteral("/taxa"))) {
                    if (q == QStringLiteral("zzzz"))
                        return FakeTransport::ok(R"({"total_results": 0, "results": []})");
                    return FakeTransport::ok(R"({"total_results": 3, "results": [
                        {"id": 47217, "rank": "family", "rank_level": 30, "name": "Orchidaceae",
                         "preferred_common_name": "orchids", "is_active": true, "ancestry": "48460/47126"},
                        {"id": 1, "rank": "genus", "name": "Orchidion", "is_active": false},
                        {"id": 47218, "rank": "genus", "rank_level": 20, "name": "Orchis",
                         "is_active": true, "ancestry": "48460/47126/47217"}]})");
                }
                if (path.endsWith(QStringLiteral("/places/autocomplete"))) {
                    if (q.startsWith(QStringLiteral("south")))
                        return FakeTransport::ok(R"({"total_results": 1, "results": [
                            {"id": 7331, "name": "South Australia", "display_name": "South Australia, AU",
                             "admin_level": 10, "ancestor_place_ids": [97393, 6744, 7331],
                             "bounding_box_geojson": {"type": "Polygon", "coordinates": [[[129.0, -38.1],
                               [141.0, -38.1], [141.0, -26.0], [129.0, -26.0], [129.0, -38.1]]]}}]})");
                    return FakeTransport::ok(R"({"total_results": 1, "results": [
                        {"id": 7330, "name": "Victoria", "display_name": "Victoria, AU", "admin_level": 10,
                         "ancestor_place_ids": [97393, 6744, 7330],
                         "bounding_box_geojson": {"type": "Polygon", "coordinates": [[[140.9, -39.2],
                           [150.0, -39.2], [150.0, -34.0], [140.9, -34.0], [140.9, -39.2]]]}}]})");
                }
                // A place's outline, asked for by id.
                if (path.contains(QStringLiteral("/places/"))) {
                    // Rough outlines: Victoria's south-east corner cut, South Australia's coast.
                    const QString id = path.section(QLatin1Char('/'), -1);
                    const char *ring = id == QStringLiteral("7331")
                        ? "[[129.0, -31.7], [134.0, -32.5], [137.8, -35.9], [139.8, -37.6], [141.0, -38.1],"
                          " [141.0, -26.0], [129.0, -26.0], [129.0, -31.7]]"
                        : "[[141.0, -38.1], [144.0, -38.4], [146.4, -39.1], [150.0, -37.5], [148.2, -36.8],"
                          " [146.0, -36.0], [144.0, -35.9], [141.0, -34.0], [141.0, -38.1]]";
                    return FakeTransport::ok(QStringLiteral(R"({"total_results": 1, "results": [
                        {"id": %1, "name": "x", "geometry_geojson": {"type": "Polygon", "coordinates": [%2]}}]})")
                                                 .arg(id, QLatin1String(ring))
                                                 .toUtf8());
                }
                if (path.endsWith(QStringLiteral("/observations/species_counts"))) {
                    // Victoria 383, South Australia 300, both 512 (171 shared).
                    const QString place = QUrlQuery(req.url).queryItemValue(QStringLiteral("place_id"));
                    const int total = place == QStringLiteral("7330")        ? 383
                                      : place == QStringLiteral("7331")      ? 300
                                      : place == QStringLiteral("7330,7331") ? 512
                                      : place == QStringLiteral("7331,7330") ? 512
                                                                             : 9000;
                    return FakeTransport::ok(
                        QStringLiteral(R"({"total_results": %1, "page": 1, "per_page": 1, "results": []})")
                            .arg(total)
                            .toUtf8());
                }
                return FakeTransport::httpStatus(404);
            };
            http = std::make_unique<net::HttpClient>(std::move(fake), nullptr);
            http->setMinRequestIntervalMs(0);
            http->setMaxRetries(0);
            inat = std::make_unique<net::INatClient>(*http);
            dialog = std::make_unique<NewProjectDialog>(*inat, nullptr, tiles);
            dialog->setLookupDelay(10);
            const QList<QLineEdit *> edits = dialog->findChildren<QLineEdit *>();
            for (QLineEdit *e : edits) {
                if (e->placeholderText().startsWith(QStringLiteral("Type a group")))
                    taxon = e;
                else if (e->placeholderText().startsWith(QStringLiteral("Leave empty")))
                    place = e;
                else if (e->placeholderText().startsWith(QStringLiteral("Filled in")))
                    name = e;
            }
            const QList<QListWidget *> lists = dialog->findChildren<QListWidget *>();
            if (lists.size() == 2) {
                taxa = lists.at(0);
                places = lists.at(1);
            }
            for (QPushButton *b : dialog->findChildren<QPushButton *>())
                if (b->text() == QStringLiteral("Build"))
                    build = b;
            size = dialog->findChild<QLabel *>(QStringLiteral("newTreeSize"));
            map = dialog->findChild<RegionMap *>();
            dialog->show();
        }

        void addRegion(const QString &typed)
        {
            QTest::keyClicks(place, typed);
            QTRY_COMPARE(places->count(), 1);
            QTest::keyClick(place, Qt::Key_Return);
        }

        QToolButton *removeButton(int row) const
        {
            QList<QToolButton *> buttons;
            for (QToolButton *b : dialog->findChildren<QToolButton *>(QStringLiteral("newTreeRegionRemove")))
                if (b->isVisible())
                    buttons << b;
            std::sort(buttons.begin(), buttons.end(),
                      [](QToolButton *a, QToolButton *b) { return a->mapToGlobal(QPoint()).y() < b->mapToGlobal(QPoint()).y(); });
            return buttons.value(row);
        }

        int requestsTo(const QString &pathEnd) const
        {
            int n = 0;
            for (const auto &r : transport->received)
                n += r.url.path().endsWith(pathEnd) ? 1 : 0;
            return n;
        }
    };

private slots:
    void namesFromTheGroupAndRegion()
    {
        taxonomy::Taxon orchids;
        orchids.name = QStringLiteral("Orchidaceae");
        orchids.commonName = QStringLiteral("orchids");
        taxonomy::Place victoria;
        victoria.name = QStringLiteral("Victoria");
        victoria.displayName = QStringLiteral("Victoria, AU");
        QCOMPARE(NewProjectDialog::suggestedName(orchids, victoria), QStringLiteral("Orchids of Victoria"));
        QCOMPARE(NewProjectDialog::suggestedName(orchids, std::nullopt), QStringLiteral("Orchids of the World"));
        taxonomy::Taxon caladenia;
        caladenia.name = QStringLiteral("Caladenia");
        QCOMPARE(NewProjectDialog::suggestedName(caladenia, victoria), QStringLiteral("Caladenia of Victoria"));

        // Several regions.
        taxonomy::Place sa;
        sa.name = QStringLiteral("South Australia");
        taxonomy::Place tas;
        tas.name = QStringLiteral("Tasmania");
        taxonomy::Place nsw;
        nsw.name = QStringLiteral("New South Wales");
        QCOMPARE(NewProjectDialog::suggestedName(orchids, QList<taxonomy::Place>{victoria, sa}),
                 QStringLiteral("Orchids of Victoria and South Australia"));
        QCOMPARE(NewProjectDialog::suggestedName(orchids, QList<taxonomy::Place>{victoria, sa, tas}),
                 QStringLiteral("Orchids of Victoria, South Australia and Tasmania"));
        QCOMPARE(NewProjectDialog::suggestedName(orchids, QList<taxonomy::Place>{victoria, sa, tas, nsw}),
                 QStringLiteral("Orchids of Victoria and 3 other regions"));
    }

    // Typing waits, then lists the current matches; picking settles the group,
    // fills the name and counts the species; Build needs the pick.
    void pickTheGroupAndRegion()
    {
        Fixture f;
        QVERIFY(f.taxon && f.place && f.name && f.taxa && f.places && f.build && f.size);
        QVERIFY(!f.build->isEnabled());

        QTest::keyClicks(f.taxon, QStringLiteral("orch"));
        QTRY_COMPARE(f.taxa->count(), 2);   // the retired name is left out
        // One lookup for the typing, not one per key.
        QCOMPARE(f.requestsTo(QStringLiteral("/taxa")), 1);
        QVERIFY(f.taxa->item(0)->text().startsWith(QStringLiteral("Orchidaceae")));
        QVERIFY(!f.build->isEnabled());

        QTest::keyClick(f.taxon, Qt::Key_Return);   // the highlighted match
        QVERIFY(f.taxa->isHidden());
        QCOMPARE(f.name->text(), QStringLiteral("Orchids of the World"));
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("recorded worldwide")));
        QVERIFY(f.build->isEnabled());

        // A region typed but not picked: Build waits for the pick.
        QTest::keyClicks(f.place, QStringLiteral("vic"));
        QVERIFY(!f.build->isEnabled());
        QTRY_COMPARE(f.places->count(), 1);
        QTest::keyClick(f.place, Qt::Key_Down);
        QTest::keyClick(f.places, Qt::Key_Return);
        // Picked: in the list, and the field clear for another.
        QVERIFY(f.place->text().isEmpty());
        QVERIFY(f.places->isHidden());
        QCOMPARE(f.dialog->regions().size(), 1);
        QCOMPARE(f.name->text(), QStringLiteral("Orchids of Victoria"));
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("in Victoria")));
        QCOMPARE(f.dialog->regionCounts(), QStringList{QStringLiteral("383 species")});
        QVERIFY(f.build->isEnabled());

        const taxonomy::ProjectBuilder::Request r = f.dialog->request();
        QCOMPARE(r.projectName, QStringLiteral("Orchids of Victoria"));
        QVERIFY(r.confirmedTaxon && r.confirmedTaxon->inatId == 47217);
        QVERIFY(r.confirmedPlace && r.confirmedPlace->inatId == 7330);
        QCOMPARE(r.confirmedPlaces.size(), 1);
        QVERIFY(r.rank.isEmpty());

        // Taken off the list: worldwide again.
        QTRY_VERIFY(f.removeButton(0));   // rows added to a shown dialog show on the next event loop turn
        f.removeButton(0)->click();
        QCOMPARE(f.name->text(), QStringLiteral("Orchids of the World"));
        QVERIFY(!f.dialog->request().confirmedPlace);
        QVERIFY(f.dialog->request().confirmedPlaces.isEmpty());
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("worldwide")));
        QVERIFY(f.build->isEnabled());
    }

    // Region after region: each adds what's new, the total counts each
    // species once, the name and the map follow, and they come off again.
    void severalRegions()
    {
        Fixture f;
        QTest::keyClicks(f.taxon, QStringLiteral("orch"));
        QTRY_COMPARE(f.taxa->count(), 2);
        QTest::keyClick(f.taxon, Qt::Key_Return);

        f.addRegion(QStringLiteral("vic"));
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("383")));
        f.addRegion(QStringLiteral("south"));
        QTRY_COMPARE(f.dialog->regionCounts(),
                     (QStringList{QStringLiteral("383 species"), QStringLiteral("+129 new")}));
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("512")));
        QVERIFY(f.size->text().contains(QStringLiteral("Victoria and South Australia")));
        QCOMPARE(f.name->text(), QStringLiteral("Orchids of Victoria and South Australia"));

        const taxonomy::ProjectBuilder::Request r = f.dialog->request();
        QCOMPARE(r.confirmedPlaces.size(), 2);
        QCOMPARE(r.confirmedPlaces.at(0).inatId, qint64(7330));
        QCOMPARE(r.confirmedPlaces.at(1).inatId, qint64(7331));
        QCOMPARE(r.confirmedPlace->inatId, qint64(7330));
        QCOMPARE(r.projectName, QStringLiteral("Orchids of Victoria and South Australia"));

        // The map shows both, with their outlines once fetched.
        QVERIFY(f.map && f.map->isVisible());
        QCOMPARE(f.map->regions().size(), 2);
        QVERIFY(!f.map->preview());
        QTRY_VERIFY(f.map->regions().at(0).shape && f.map->regions().at(1).shape);
        // The outline goes with the region to the build.
        QVERIFY(!f.dialog->request().confirmedPlaces.at(1).geometryGeoJson.isEmpty());

        // The same region again: said, not added.
        f.addRegion(QStringLiteral("vic"));
        QCOMPARE(f.dialog->regions().size(), 2);
        auto *note = f.dialog->findChildren<QLabel *>(QStringLiteral("newTreeNote")).value(1);
        QVERIFY(note && note->text().contains(QStringLiteral("already")));

        // Victoria off: South Australia alone, counted afresh.
        QTRY_VERIFY(f.removeButton(0));
        f.removeButton(0)->click();
        QCOMPARE(f.dialog->regions().size(), 1);
        QCOMPARE(f.name->text(), QStringLiteral("Orchids of South Australia"));
        QTRY_COMPARE(f.dialog->regionCounts(), QStringList{QStringLiteral("300 species")});
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("300")));

        // Backspace in the empty field takes the last one off.
        f.place->setFocus();
        QTest::keyClick(f.place, Qt::Key_Backspace);
        QVERIFY(f.dialog->regions().isEmpty());
        QVERIFY(f.map->isEmpty());   // the world again
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("worldwide")));
    }

    // A suggestion under the cursor shows on the map, dashed, before it's picked.
    void theMapPreviewsASuggestion()
    {
        Fixture f;
        QVERIFY(f.map->isVisible());   // the world, beside the fields
        QVERIFY(f.map->isEmpty());
        QTest::keyClicks(f.place, QStringLiteral("vic"));
        QTRY_COMPARE(f.places->count(), 1);
        QVERIFY(f.map->preview());
        QCOMPARE(f.map->preview()->id, qint64(7330));
        QVERIFY(f.map->preview()->box);   // its outline follows
        QTRY_VERIFY(f.map->preview() && f.map->preview()->shape);
        QVERIFY(f.map->zoom() > 3);   // zoomed to it, not the world
        f.place->clear();
        QTRY_VERIFY(f.map->isEmpty());
    }

    // A name typed by hand stays; emptied, it's filled in again.
    void aTypedNameStays()
    {
        Fixture f;
        QTest::keyClicks(f.taxon, QStringLiteral("orch"));
        QTRY_COMPARE(f.taxa->count(), 2);
        f.taxa->setCurrentRow(1);
        QTest::keyClick(f.taxa, Qt::Key_Return);
        QCOMPARE(f.name->text(), QStringLiteral("Orchis of the World"));

        f.name->selectAll();
        QTest::keyClicks(f.name, QStringLiteral("My Orchids"));
        QTest::keyClicks(f.place, QStringLiteral("vic"));
        QTRY_COMPARE(f.places->count(), 1);
        QTest::keyClick(f.place, Qt::Key_Return);
        QCOMPARE(f.name->text(), QStringLiteral("My Orchids"));

        f.name->selectAll();
        QTest::keyClick(f.name, Qt::Key_Backspace);
        QCOMPARE(f.name->text(), QStringLiteral("Orchis of Victoria"));
    }

    // Editing the group after picking it undoes the pick.
    void editingUndoesThePick()
    {
        Fixture f;
        QTest::keyClicks(f.taxon, QStringLiteral("orch"));
        QTRY_COMPARE(f.taxa->count(), 2);
        QTest::keyClick(f.taxon, Qt::Key_Return);
        QVERIFY(f.build->isEnabled());
        QTest::keyClick(f.taxon, Qt::Key_End);
        QTest::keyClick(f.taxon, Qt::Key_Backspace);
        QVERIFY(!f.build->isEnabled());
        QVERIFY(!f.dialog->request().confirmedTaxon);
    }

    void noMatchesSaysSo()
    {
        Fixture f;
        QTest::keyClicks(f.taxon, QStringLiteral("zzzz"));
        auto *note = f.dialog->findChildren<QLabel *>(QStringLiteral("newTreeNote")).value(0);
        QVERIFY(note);
        QTRY_VERIFY(note->text().startsWith(QStringLiteral("No matches")));
        QCOMPARE(f.taxa->count(), 0);
        QVERIFY(!f.build->isEnabled());
    }

    void offlineSaysSo()
    {
        Fixture f(true);
        QTest::keyClicks(f.taxon, QStringLiteral("orch"));
        auto *note = f.dialog->findChildren<QLabel *>(QStringLiteral("newTreeNote")).value(0);
        QVERIFY(note);
        QTRY_VERIFY(note->text().startsWith(QStringLiteral("Couldn't reach iNaturalist")));
        QVERIFY(!f.build->isEnabled());
    }
    // Pictures for checking by eye: SHOT_OUT=dir. Light, dark, and dark compact
    // at 125%, while matches show and once both are picked. SHOT_TILES=dir
    // draws OpenStreetMap's tiles under the regions (downloaded into dir).
    void screenshots()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        struct Look { const char *name; ThemeMode mode; Density density; double scale; };
        for (const Look &look : {Look{"light", ThemeMode::Light, Density::Comfortable, 1.0},
                                 Look{"dark", ThemeMode::Dark, Density::Comfortable, 1.0},
                                 Look{"dark-compact125", ThemeMode::Dark, Density::Compact, 1.25}}) {
            AppearancePrefs p;
            p.themeMode = look.mode;
            p.density = look.density;
            p.fontScale = look.scale;
            ThemeManager::instance().apply(*qApp, p);
            std::unique_ptr<net::TileCache> tiles;
            if (const QString dir = qEnvironmentVariable("SHOT_TILES"); !dir.isEmpty())
                tiles = std::make_unique<net::TileCache>(dir, QByteArray("PhotoLife-tests"));
            Fixture f(false, tiles.get());
            QTest::keyClicks(f.taxon, QStringLiteral("orch"));
            QTRY_COMPARE(f.taxa->count(), 2);
            QTest::qWait(50);
            f.dialog->grab().save(QStringLiteral("%1/newtree-%2-typing.png").arg(out, QLatin1String(look.name)));
            QTest::keyClick(f.taxon, Qt::Key_Return);
            f.addRegion(QStringLiteral("vic"));
            QTRY_VERIFY(f.size->text().contains(QStringLiteral("in Victoria")));
            QTest::qWait(50);
            f.dialog->grab().save(QStringLiteral("%1/newtree-%2-one.png").arg(out, QLatin1String(look.name)));
            QTest::keyClicks(f.place, QStringLiteral("south"));
            QTRY_COMPARE(f.places->count(), 1);
            QTest::qWait(50);
            f.dialog->grab().save(QStringLiteral("%1/newtree-%2-adding.png").arg(out, QLatin1String(look.name)));
            QTest::keyClick(f.place, Qt::Key_Return);
            QTRY_VERIFY(f.size->text().contains(QStringLiteral("512")));
            QTest::qWait(tiles ? 4000 : 50);
            f.dialog->grab().save(QStringLiteral("%1/newtree-%2-picked.png").arg(out, QLatin1String(look.name)));
        }
    }
};

QTEST_MAIN(TestNewProjectDialog)
#include "tst_newprojectdialog.moc"
