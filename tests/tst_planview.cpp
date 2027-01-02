// The Trip Planner: plans kept as trips, a place found and saved, the
// targets iNaturalist has there (all life, a group or a tree), the species
// you've photographed left out (a subspecies counting for its species), and
// after the trip the ones you photographed on it. No network: iNaturalist
// answers from a fake.

#include "FakeTransport.h"
#include "TestHome.h"

#include "app/AppHome.h"
#include "app/Application.h"
#include "catalogue/SeenStore.h"
#include "net/HttpClient.h"
#include "net/TileCache.h"
#include "plan/TripPlan.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"
#include "settings/SecretStore.h"
#include "settings/Settings.h"
#include "ui/LocationPickerMap.h"
#include "ui/MainWindow.h"
#include "ui/MonthBars.h"
#include "ui/NavRail.h"
#include "plan/PlaceOutlines.h"
#include "ui/HotspotSuggestDialog.h"
#include "ui/PlanMapImage.h"
#include "ui/PlanView.h"
#include "ui/RowDelegate.h"
#include "ui/TabHeader.h"
#include "ui/TargetsPage.h"
#include "ui/TripsDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QSpinBox>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimer>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrlQuery>
#include <QtTest>

#include <algorithm>

using namespace pl;

class TstPlanView : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    QTemporaryDir m_lib;
    std::unique_ptr<Application> m_app;
    QList<QUrlQuery> m_asked;   // species_counts requests

    static QByteArray answer()
    {
        // Most recorded first; Pachycephala pectoralis is a species whose
        // subspecies you've photographed.
        return R"({"total_results": 4, "page": 1, "per_page": 500, "results": [
            {"count": 40, "taxon": {"id": 12936, "name": "Petroica phoenicea", "rank": "species", "rank_level": 10,
                                     "preferred_common_name": "Flame Robin", "ancestry": "48460/1/3/7000"}},
            {"count": 30, "taxon": {"id": 8000, "name": "Corvus mellori", "rank": "species", "rank_level": 10,
                                     "preferred_common_name": "Little Raven", "ancestry": "48460/1/3/7999"}},
            {"count": 20, "taxon": {"id": 9000, "name": "Pachycephala pectoralis", "rank": "species", "rank_level": 10,
                                     "preferred_common_name": "Golden Whistler", "ancestry": "48460/1/3/8999"}},
            {"count": 10, "taxon": {"id": 5555, "name": "Acanthiza pusilla", "rank": "species", "rank_level": 10,
                                     "preferred_common_name": "Brown Thornbill", "ancestry": "48460/1/3/5550"}}]})";
    }
    void exec(const QString &sql)
    {
        QSqlQuery q(QSqlDatabase::database(m_app->database().connectionName()));
        QVERIFY2(q.exec(sql), qPrintable(q.lastError().text() + QStringLiteral(": ") + sql));
    }
    static QStringList names(QTreeWidget *tree)
    {
        QStringList out;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            out << tree->topLevelItem(i)->text(TargetsPage::NameColumn);
        return out;
    }
    // The tiles `mapper` wants, put in the street map's cache: one blue each.
    void seedTiles(const PlanMapImage &mapper)
    {
        QImage tile(256, 256, QImage::Format_RGB32);
        tile.fill(QColor(0x40, 0x80, 0xc0));
        for (const QPoint &t : mapper.tiles()) {
            const QString dir = QStringLiteral("%1/%2/%3").arg(m_app->tileCache().cacheDir()).arg(mapper.zoom()).arg(t.x());
            QVERIFY(QDir().mkpath(dir));
            QVERIFY(tile.save(QStringLiteral("%1/%2.png").arg(dir).arg(t.y())));
        }
    }
    static QTreeWidgetItem *row(QTreeWidget *tree, const QString &startsWith)
    {
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->text(TargetsPage::NameColumn).startsWith(startsWith))
                return tree->topLevelItem(i);
        return nullptr;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid() && m_lib.isValid());
        testhome::use(m_home.path());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        m_app->settings().setGuideShowAtStartup(false);
        {
            auto fake = std::make_unique<FakeTransport>();
            fake->responder = [this](const net::Transport::Request &req, int) {
                if (req.url.path().endsWith(QLatin1String("/observations/histogram")))
                    return FakeTransport::ok(R"({"results": {"month_of_year": {"1": 5, "2": 0, "3": 1, "4": 0,
                        "5": 9, "6": 0, "7": 0, "8": 0, "9": 2, "10": 30, "11": 12, "12": 7}}})");
                if (req.url.path().endsWith(QLatin1String("/observations/species_counts"))) {
                    m_asked << QUrlQuery(req.url);
                    // A small hotspot circle (2 km): only the raven there.
                    if (QUrlQuery(req.url).queryItemValue(QStringLiteral("radius")) == QLatin1String("2.0"))
                        return FakeTransport::ok(R"({"total_results": 1, "page": 1, "per_page": 500, "results": [
                            {"count": 7, "taxon": {"id": 8000, "name": "Corvus mellori", "rank": "species",
                             "rank_level": 10, "preferred_common_name": "Little Raven", "ancestry": "48460/1/3/7999"}}]})");
                    return FakeTransport::ok(answer());
                }
                if (req.url.path().endsWith(QLatin1String("/places/nearby")))
                    return FakeTransport::ok(R"({"total_results": 2, "results": {
                        "standard": [{"id": 7830, "name": "Victoria", "admin_level": 10,
                            "bounding_box_geojson": {"type": "Polygon", "coordinates": [[[141, -39], [141, -34], [150, -34], [150, -39], [141, -39]]]}}],
                        "community": [{"id": 68795, "name": "Brisbane Ranges", "admin_level": null,
                            "bounding_box_geojson": {"type": "Polygon", "coordinates": [[[144.12, -37.92], [144.12, -37.73], [144.32, -37.73], [144.32, -37.92], [144.12, -37.92]]]},
                            "geometry_geojson": {"type": "Polygon", "coordinates": [[[144.12, -37.92], [144.12, -37.73], [144.32, -37.73], [144.32, -37.92], [144.12, -37.92]]]}}]}})");
                if (req.url.path().contains(QLatin1String("/grid/")))
                    return FakeTransport::ok(R"({"grid": [], "keys": [], "data": {
                        "1": {"cellCount": 40, "latitude": -38.05, "longitude": 144.05},
                        "2": {"cellCount": 9, "latitude": -38.051, "longitude": 144.052}}})");
                return FakeTransport::httpStatus(404);
            };
            m_app->http().setTransportForTesting(std::move(fake));
            m_app->http().setMinRequestIntervalMs(0);
            auto geocode = std::make_unique<FakeTransport>();
            geocode->responder = [](const net::Transport::Request &, int) { return FakeTransport::httpStatus(404); };
            m_app->geocodeHttp().setTransportForTesting(std::move(geocode));
            // Map tiles: none from the internet (those a test wants are put on disk).
            m_app->tileCache().setUrlTemplate(QStringLiteral("http://127.0.0.1:9/{z}/{x}/{y}.png"));
            m_app->satelliteTileCache().setUrlTemplate(QStringLiteral("http://127.0.0.1:9/{z}/{x}/{y}.png"));
        }
        for (const char *name : {"DSC_0001.JPG", "DSC_0002.JPG", "DSC_0003.JPG"}) {
            QFile f(QDir(m_lib.path()).filePath(QString::fromLatin1(name)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(name);
        }
        scan::CatalogueWriter writer(m_app->database().connectionName());
        QVERIFY(writer.sync(scan::FileScanner().scan({m_lib.path()}), {m_lib.path()}).ok());

        exec(QStringLiteral("INSERT INTO taxon (inat_id, parent_inat_id, rank, rank_level, name, common_name) VALUES "
                            "(3, 1, 'class', 50, 'Aves', 'Birds'),"
                            "(12936, 7000, 'species', 10, 'Petroica phoenicea', 'Flame Robin'),"
                            "(8000, 7999, 'species', 10, 'Corvus mellori', 'Little Raven'),"
                            "(9000, 8999, 'species', 10, 'Pachycephala pectoralis', 'Golden Whistler'),"
                            "(999001, 9000, 'subspecies', 5, 'Pachycephala pectoralis pectoralis', NULL),"
                            "(5555, 5550, 'species', 10, 'Acanthiza pusilla', 'Brown Thornbill')"));
        // 1: the robin at Anakie in 2025 (before the trip); 2: the raven at
        // Anakie on the trip; 3: the whistler's subspecies, somewhere else.
        exec(QStringLiteral("UPDATE capture SET captured_on = '2025-05-01', latitude = -37.90, longitude = 144.22 "
                            "WHERE base_name = 'DSC_0001'"));
        exec(QStringLiteral("UPDATE capture SET captured_on = '2026-11-20', latitude = -37.91, longitude = 144.23 "
                            "WHERE base_name = 'DSC_0002'"));
        exec(QStringLiteral("UPDATE capture SET captured_on = '2024-02-02', latitude = -33.0, longitude = 151.0 "
                            "WHERE base_name = 'DSC_0003'"));
        exec(QStringLiteral("INSERT INTO capture_match (capture_id, taxon_id, method, confidence, status) "
                            "SELECT c.id, t.id, 'test', 1, 'confirmed' FROM capture c, taxon t WHERE "
                            "(c.base_name = 'DSC_0001' AND t.inat_id = 12936) OR "
                            "(c.base_name = 'DSC_0002' AND t.inat_id = 8000) OR "
                            "(c.base_name = 'DSC_0003' AND t.inat_id = 999001)"));
        exec(QStringLiteral("INSERT INTO project (id, name, root_taxon_inat_id) VALUES (1, 'Anakie Birds', 3)"));
        exec(QStringLiteral("INSERT INTO project_taxon (project_id, taxon_id) SELECT 1, id FROM taxon "
                            "WHERE inat_id IN (3, 8000, 5555)"));
        // A trip made in the Trips editor, before the planner.
        m_app->settings().setLifeListTrips({QStringLiteral("Grampians\t2025-10-01\t2025-10-04\tGrampians")});
    }

    void cleanupTestCase() { m_app.reset(); }

    void theWindowPlacesThem()
    {
        m_app->settings().setAdvancedFeatures(true);
        MainWindow window(*m_app);
        auto *plan = window.findChild<QAction *>(QStringLiteral("viewPlanAction"));
        QVERIFY(plan && plan->isVisible());
        QVERIFY(window.findChild<NavRail *>()->buttonFor(plan));
        plan->trigger();
        auto *view = window.findChild<PlanView *>();
        QVERIFY(view);
        QCOMPARE(view->parentWidget()->metaObject()->className(), "QStackedWidget");
        QCOMPARE(qobject_cast<QStackedWidget *>(view->parentWidget())->currentWidget(), view);

        // Neither is a Reference Tree tab any more.
        auto *treeTabs = window.findChild<QTabWidget *>(QStringLiteral("treeTabs"));
        for (int i = 0; i < treeTabs->count(); ++i) {
            QVERIFY(!treeTabs->tabText(i).startsWith(QLatin1String("Targets")));
            QVERIFY(!treeTabs->tabText(i).startsWith(QLatin1String("Untreed")));
        }
        // Not in a Tree is Review's second tab; View > Photos Not in a Tree goes there.
        auto *review = window.findChild<QTabWidget *>(QStringLiteral("reviewTabs"));
        QVERIFY(review);
        QCOMPARE(review->count(), 2);
        QVERIFY(review->tabText(0).startsWith(QLatin1String("Unmatched")));
        QVERIFY(review->tabText(1).startsWith(QLatin1String("Not in a Tree")));
        window.findChild<QAction *>(QStringLiteral("viewNotInTreeAction"))->trigger();
        QVERIFY(window.findChild<QAction *>(QStringLiteral("viewReviewAction"))->isChecked());
        QCOMPARE(review->currentIndex(), 1);

        // Basic: both go, and Review is the queue alone.
        window.findChild<QAction *>(QStringLiteral("advancedFeaturesAction"))->trigger();
        QVERIFY(!plan->isVisible());
        QVERIFY(!review->isTabVisible(1));
        QCOMPARE(review->currentIndex(), 0);
        QVERIFY(!window.findChild<QAction *>(QStringLiteral("viewNotInTreeAction"))->isVisible());
        m_app->settings().setAdvancedFeatures(true);
    }

    void planATrip()
    {
        auto *targets = new TargetsPage(*m_app);
        PlanView view(*m_app, targets, targets);
        view.resize(1100, 700);
        auto *plans = view.plans();
        QCOMPARE(plans->topLevelItemCount(), 1);   // the old trip, as a plan with no place
        QVERIFY(plans->topLevelItem(0)->data(0, RowDelegate::DetailRole).toString().contains(QStringLiteral("no place yet")));

        view.newPlan(QStringLiteral("Anakie"));
        QCOMPARE(plans->topLevelItemCount(), 2);
        QCOMPARE(view.currentTrip(), 1);
        QVERIFY(targets->plan());
        QCOMPARE(targets->plan()->name, QStringLiteral("Anakie"));
        QVERIFY(targets->isCardShown());   // Where are you going?
        QCOMPARE(m_app->settings().lifeListTrips().size(), 2);

        // The trip's dates: around the raven photo.
        auto *from = targets->findChild<QDateEdit *>(QStringLiteral("planFrom"));
        auto *to = targets->findChild<QDateEdit *>(QStringLiteral("planTo"));
        from->setDate(QDate(2026, 11, 19));
        to->setDate(QDate(2026, 11, 21));
        emit to->editingFinished();
        QCOMPARE(plan::parseTrip(m_app->settings().lifeListTrips().at(1)).to, QDate(2026, 11, 21));

        auto *where = targets->findChild<QLineEdit *>(QStringLiteral("planWhere"));
        where->setText(QStringLiteral("-37.90, 144.22"));
        m_asked.clear();
        targets->findChild<QPushButton *>(QStringLiteral("planFind"))->click();
        auto *tree = targets->list();
        QTRY_COMPARE(tree->topLevelItemCount(), 2);
        QCOMPARE(m_asked.size(), 1);
        QCOMPARE(m_asked.first().queryItemValue(QStringLiteral("month")), QStringLiteral("11"));
        QVERIFY(!m_asked.first().hasQueryItem(QStringLiteral("taxon_id")));   // all life
        QCOMPARE(m_asked.first().queryItemValue(QStringLiteral("radius")), QStringLiteral("25.0"));

        // The months searched: the trip's fixed on, others to add.
        auto *nov = targets->findChild<QToolButton *>(QStringLiteral("planMonth11"));
        auto *jan = targets->findChild<QToolButton *>(QStringLiteral("planMonth1"));
        QVERIFY(nov && jan);
        QVERIFY(nov->isChecked());
        QVERIFY(nov->font().bold());
        nov->click();   // the trip's: stays on, nothing asked
        QVERIFY(nov->isChecked());
        QVERIFY(!jan->isChecked());
        QVERIFY(jan->isEnabled());
        m_asked.clear();
        jan->click();
        QTRY_COMPARE(m_asked.size(), 1);
        QCOMPARE(m_asked.first().queryItemValue(QStringLiteral("month")), QStringLiteral("11,1"));
        QCOMPARE(plan::parseTrip(m_app->settings().lifeListTrips().at(1)).alsoMonths, QList<int>{1});
        QTRY_COMPARE(tree->topLevelItemCount(), 2);
        // Any month: every chip on, none to change.
        auto *anyMonth = targets->findChild<QCheckBox *>(QStringLiteral("planAnyTime"));
        m_asked.clear();
        anyMonth->setChecked(true);
        QTRY_COMPARE(m_asked.size(), 1);
        QVERIFY(!m_asked.first().hasQueryItem(QStringLiteral("month")));
        QVERIFY(targets->findChild<QToolButton *>(QStringLiteral("planMonth6"))->isChecked());
        QVERIFY(!jan->isEnabled());
        anyMonth->setChecked(false);
        QVERIFY(jan->isChecked());   // the one added, kept
        QTRY_COMPARE(m_asked.size(), 2);
        QCOMPARE(m_asked.last().queryItemValue(QStringLiteral("month")), QStringLiteral("11,1"));
        QTRY_COMPARE(tree->topLevelItemCount(), 2);
        m_asked.clear();
        jan->click();   // and off again
        QTRY_COMPARE(m_asked.size(), 1);
        QCOMPARE(m_asked.first().queryItemValue(QStringLiteral("month")), QStringLiteral("11"));
        QTRY_COMPARE(tree->topLevelItemCount(), 2);

        // Saved: the place is the plan's, and a trip's.
        const plan::TripPlan saved = plan::parseTrip(m_app->settings().lifeListTrips().at(1));
        QVERIFY(saved.hasPlace);
        QCOMPARE(saved.latitude, -37.90);
        QCOMPARE(saved.longitude, 144.22);
        QVERIFY(trips::filter(*m_app, 1).area.has_value());   // Taken counts the circle's photos

        // The robin (photographed before) and the whistler (its subspecies)
        // are left out; the raven, photographed on the trip, is ticked.
        QCOMPARE(names(tree), (QStringList{QStringLiteral("Corvus mellori · Little Raven"),
                                           QStringLiteral("Acanthiza pusilla · Brown Thornbill")}));
        QCOMPARE(tree->topLevelItem(0)->data(TargetsPage::kNameColumn, TargetsPage::kCommonRole).toString(),
                 QStringLiteral("Little Raven"));
        QVERIFY(!tree->isColumnHidden(TargetsPage::TripColumn));
        QCOMPARE(row(tree, QStringLiteral("Corvus mellori"))->text(TargetsPage::TripColumn), QStringLiteral("✓"));
        QVERIFY(row(tree, QStringLiteral("Acanthiza pusilla"))->text(TargetsPage::TripColumn).isEmpty());
        auto *status = targets->findChild<QLabel *>(QStringLiteral("planStatus"));
        QVERIFY2(status->text().contains(QStringLiteral("2 you've photographed are left out")), qPrintable(status->text()));

        // Ticked as seen in the Reference Tree: said beside the name, while
        // it's not photographed (the raven is).
        catalogue::SeenStore seen(m_app->database().connectionName());
        QVERIFY(seen.setSeen(5555, true));
        QVERIFY(seen.setSeen(8000, true));
        targets->header()->filter()->setText(QStringLiteral(" "));   // listed again
        targets->header()->filter()->clear();
        QVERIFY(row(tree, QStringLiteral("Acanthiza pusilla"))->data(TargetsPage::kNameColumn, TargetsPage::kSeenRole).toBool());
        QVERIFY(!row(tree, QStringLiteral("Corvus mellori"))->data(TargetsPage::kNameColumn, TargetsPage::kSeenRole).toBool());
        QCOMPARE(tree->columnCount(), 7);   // no Seen column (Hotspots and eBird's, hidden here, instead)
        QVERIFY(tree->isColumnHidden(TargetsPage::LatelyColumn));
        QVERIFY(tree->isColumnHidden(TargetsPage::HotspotColumn));   // no hotspots yet
        QVERIFY(seen.setSeen(5555, false));
        QVERIFY(seen.setSeen(8000, false));
        QVERIFY2(status->text().contains(QStringLiteral("you photographed 1 of the 2 target(s)")), qPrintable(status->text()));

        // Photographed too: all four, with your photos.
        auto *include = targets->findChild<QToolButton *>(QStringLiteral("planIncludePhotographed"));
        include->setChecked(true);
        QCOMPARE(tree->topLevelItemCount(), 4);
        QVERIFY(!tree->isColumnHidden(TargetsPage::YouColumn));
        QCOMPARE(row(tree, QStringLiteral("Pachycephala pectoralis"))->text(TargetsPage::YouColumn), QStringLiteral("1 photo(s)"));
        QCOMPARE(row(tree, QStringLiteral("Acanthiza pusilla"))->text(TargetsPage::YouColumn), QStringLiteral("New"));
        include->setChecked(false);

        // The panel's details come from iNaturalist's answer.
        const TaxonPanel::Info info = targets->info(12936);
        QCOMPARE(info.commonName, QStringLiteral("Flame Robin"));
        QCOMPARE(info.photoCount, 1);

        // Look for the tree: its root asked about, only its species kept.
        auto *lookFor = targets->findChild<QComboBox *>(QStringLiteral("planLookFor"));
        const int treeIndex = lookFor->findText(QStringLiteral("Tree: Anakie Birds"));
        QVERIFY(treeIndex > 0);
        lookFor->setCurrentIndex(treeIndex);
        m_asked.clear();
        emit lookFor->activated(treeIndex);
        QTRY_COMPARE(m_asked.size(), 1);
        QCOMPARE(m_asked.first().queryItemValue(QStringLiteral("taxon_id")), QStringLiteral("3"));
        QTRY_VERIFY(status->text().contains(QStringLiteral("2 more aren't in the tree")));
        QCOMPARE(tree->topLevelItemCount(), 2);
        QCOMPARE(plan::parseTrip(m_app->settings().lifeListTrips().at(1)).lookForTree(), 1);

        // A group: Birds.
        const int birds = lookFor->findText(QStringLiteral("Birds"));
        lookFor->setCurrentIndex(birds);
        m_asked.clear();
        emit lookFor->activated(birds);
        QTRY_COMPARE(m_asked.size(), 1);
        QCOMPARE(m_asked.first().queryItemValue(QStringLiteral("taxon_id")), QStringLiteral("3"));
        QCOMPARE(plan::parseTrip(m_app->settings().lifeListTrips().at(1)).lookForTaxon(), qint64(3));

        // Choosing the old trip, then back: the plan as saved.
        view.choosePlan(0);
        QVERIFY(!targets->plan()->hasPlace);
        QVERIFY(targets->isCardShown());
        m_asked.clear();
        view.choosePlan(1);
        QTRY_COMPARE(m_asked.size(), 1);   // asked again for it
        QCOMPARE(lookFor->currentText(), QStringLiteral("Birds"));
        QCOMPARE(where->text(), QStringLiteral("-37.90, 144.22"));
    }

    void pinsChartMapAndExport()
    {
        plan::TripPlan p;
        p.name = QStringLiteral("Pins");
        p.from = QDate(2026, 11, 19);
        p.to = QDate(2026, 11, 21);
        p.hasPlace = true;
        p.latitude = -37.9;
        p.longitude = 144.22;
        p.placeLabel = QStringLiteral("Anakie");
        m_app->settings().setLifeListTrips({plan::formatTrip(p)});
        auto *targets = new TargetsPage(*m_app);
        PlanView view(*m_app, targets, targets);
        auto *tree = targets->list();
        QTRY_COMPARE(tree->topLevelItemCount(), 2);
        // The map shows the place and the circle.
        QVERIFY(targets->map()->hasPin());
        QVERIFY(targets->map()->hasCircle());
        QCOMPARE(targets->map()->pinLatitude(), -37.9);

        // Pin the thornbill: it sorts first, and is saved in the plan.
        QCOMPARE(tree->topLevelItem(0)->data(TargetsPage::kNameColumn, TargetsPage::kInatIdRole).toLongLong(), qint64(8000));
        targets->togglePins({5555});
        QCOMPARE(tree->topLevelItem(0)->data(TargetsPage::kNameColumn, TargetsPage::kInatIdRole).toLongLong(), qint64(5555));
        QCOMPARE(plan::parseTrip(m_app->settings().lifeListTrips().at(0)).pinned, QList<qint64>{5555});
        // K on the raven pins it too; Pinned only lists the two.
        tree->setCurrentItem(row(tree, QStringLiteral("Corvus")));
        QTest::keyClick(tree, Qt::Key_K);
        QCOMPARE(plan::parseTrip(m_app->settings().lifeListTrips().at(0)).pinned, (QList<qint64>{5555, 8000}));
        tree->setCurrentItem(row(tree, QStringLiteral("Corvus")));
        QTest::keyClick(tree, Qt::Key_K);   // and off again
        QCOMPARE(plan::parseTrip(m_app->settings().lifeListTrips().at(0)).pinned, QList<qint64>{5555});
        targets->findChild<QToolButton *>(QStringLiteral("planPinnedOnly"))->setChecked(true);
        QCOMPARE(tree->topLevelItemCount(), 1);
        targets->findChild<QToolButton *>(QStringLiteral("planPinnedOnly"))->setChecked(false);

        // The season chart for the one chosen, the trip's month marked.
        tree->setCurrentItem(row(tree, QStringLiteral("Acanthiza")));
        QTRY_COMPARE(targets->monthBars()->counts().size(), 12);
        QCOMPARE(targets->monthBars()->bestMonths(), (QList<int>{10, 11, 5}));

        // Export asks for the charts not fetched yet, so every row has its
        // best months; Stop hands over what's in. (Both were seen above: a
        // wider circle makes them new.)
        auto *radius = targets->findChild<QSpinBox *>(QStringLiteral("planRadius"));
        radius->setValue(30);
        emit radius->editingFinished();
        QTRY_COMPARE(tree->topLevelItemCount(), 2);
        // (The one chosen stays chosen, so its chart may be in already.)
        QVERIFY(std::ranges::any_of(targets->shownRows(),
                            [](const TargetsPage::Row &r) { return r.bestMonths.isEmpty(); }));
        bool finished = false, complete = false;
        targets->fetchBestMonths([&](bool all) { finished = true; complete = all; });
        QVERIFY(targets->isFetchingMonths());
        targets->stopFetchingMonths();   // stopped part way: the export goes ahead, saying so
        QVERIFY(finished);
        QVERIFY(!complete);
        QVERIFY(!targets->isFetchingMonths());
        finished = false;
        targets->fetchBestMonths([&](bool all) { finished = true; complete = all; });
        QVERIFY(targets->isFetchingMonths());
        QTRY_VERIFY(finished);
        QVERIFY(complete);
        for (const TargetsPage::Row &r : targets->shownRows())
            QCOMPARE(r.bestMonths, (QList<int>{10, 11, 5}));
        finished = false;
        targets->fetchBestMonths([&](bool all) { finished = true; complete = all; });
        QVERIFY(finished && complete);   // nothing left to ask

        // Exported: a spreadsheet, and a PDF checklist.
        QTemporaryDir out;
        QString error;
        QVERIFY2(targets->exportTo(out.filePath(QStringLiteral("t.csv")), &error), qPrintable(error));
        QFile csv(out.filePath(QStringLiteral("t.csv")));
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const QStringList lines = QString::fromUtf8(csv.readAll()).trimmed().split(QLatin1Char('\n'));
        QCOMPARE(lines.size(), 3);
        QCOMPARE(lines.at(1), QStringLiteral("yes,Brown Thornbill,Acanthiza pusilla,10,\"Oct, Nov, May\",,0,"));
        QVERIFY2(lines.at(2).startsWith(QStringLiteral(",Little Raven,Corvus mellori,30,\"Oct, Nov, May\",")),
                 qPrintable(lines.at(2)));
        QVERIFY(lines.at(2).endsWith(QStringLiteral(",yes")));   // on the trip
        QVERIFY2(targets->exportTo(out.filePath(QStringLiteral("t.pdf")), &error), qPrintable(error));
        QFile pdf(out.filePath(QStringLiteral("t.pdf")));
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QVERIFY(pdf.read(5) == "%PDF-");

        // A click on the map looks there instead.
        m_asked.clear();
        emit targets->map()->pinMoved(-38.0, 144.5);
        QTRY_COMPARE(m_asked.size(), 1);
        QCOMPARE(m_asked.first().queryItemValue(QStringLiteral("lat")), QStringLiteral("-38.00000"));
        const plan::TripPlan moved = plan::parseTrip(m_app->settings().lifeListTrips().at(0));
        QCOMPARE(moved.latitude, -38.0);
        QCOMPARE(moved.placeLabel, QStringLiteral("-38.0000, 144.5000"));
    }

    void theMapForThePdf()
    {
        // Every tile in: drawn at once, the circle and pin over them.
        PlanMapImage mapper(m_app->tileCache(), -37.9, 144.2, 10, QSize(1280, 640));
        QVERIFY(mapper.tilesWanted() > 0);
        seedTiles(mapper);
        QImage image;
        bool complete = false, called = false;
        mapper.start([&](const QImage &i, bool all) { image = i; complete = all; called = true; });
        QVERIFY(called);
        QVERIFY(complete);
        QCOMPARE(image.size(), QSize(1280, 640));
        QCOMPARE(QColor(image.pixel(5, 5)), QColor(0x40, 0x80, 0xc0));   // a tile, not the blank
        // Somewhere with no tiles: given up on after the wait, drawn blank.
        PlanMapImage far(m_app->tileCache(), 10.0, 10.0, 5, QSize(400, 200));
        called = false;
        far.start([&](const QImage &i, bool all) { image = i; complete = all; called = true; }, 50);
        QTRY_VERIFY(called);
        QVERIFY(!complete);
        QCOMPARE(image.size(), QSize(400, 200));
    }

    void exportingKeepsThePlanOnShow()
    {
        plan::TripPlan p;
        p.name = QStringLiteral("Export Trip");
        p.from = QDate(2027, 3, 1);
        p.to = QDate(2027, 3, 4);
        p.hasPlace = true;
        p.latitude = -37.9;
        p.longitude = 144.2;
        p.radiusKm = 12;
        p.placeLabel = QStringLiteral("Anakie");
        m_app->settings().setLifeListTrips({plan::formatTrip(p)});
        m_app->settings().setAdvancedFeatures(true);
        PlanMapImage tiles(m_app->tileCache(), p.latitude, p.longitude, p.radiusKm, QSize(1280, 640));
        seedTiles(tiles);

        MainWindow window(*m_app);
        auto *planAction = window.findChild<QAction *>(QStringLiteral("viewPlanAction"));
        auto *library = window.findChild<QAction *>(QStringLiteral("viewLibraryAction"));
        planAction->trigger();
        auto *targets = window.findChild<TargetsPage *>();
        auto *view = window.findChild<PlanView *>();
        auto *tree = targets->findChild<QTreeWidget *>(QStringLiteral("planTargets"));
        QTRY_VERIFY(tree->topLevelItemCount() > 0);
        auto *exportButton = targets->findChild<QPushButton *>(QStringLiteral("planExport"));
        QVERIFY(exportButton);

        // Under way: only Stop. The plan, its inputs and the other views wait.
        QTemporaryDir out;
        const QString pdfPath = out.filePath(QStringLiteral("trip.pdf"));
        QSignalSpy exported(targets, &TargetsPage::exported);
        targets->exportPlan(pdfPath);
        QVERIFY(targets->isExporting());
        QCOMPARE(exportButton->text(), QStringLiteral("Stop"));
        QVERIFY(exportButton->isEnabled());
        QVERIFY(!targets->findChild<QSpinBox *>(QStringLiteral("planRadius"))->isEnabled());
        QVERIFY(!targets->map()->isEnabled());
        QVERIFY(!view->plans()->isEnabled());
        QVERIFY(!view->newPlanAction()->isEnabled());
        QVERIFY(!library->isEnabled());
        QVERIFY(!window.findChild<QAction *>(QStringLiteral("viewNotInTreeAction"))->isEnabled());
        // Asked for another view anyway (a link, a shortcut): back to the plan.
        library->setEnabled(true);
        library->setChecked(true);
        library->setEnabled(false);
        QTRY_VERIFY(planAction->isChecked());
        auto *stack = qobject_cast<QStackedWidget *>(view->parentWidget());
        QCOMPARE(stack->currentWidget(), view);
        // Basic would hide it: refused.
        window.findChild<QAction *>(QStringLiteral("advancedFeaturesAction"))->trigger();
        QVERIFY(planAction->isVisible());
        QTRY_VERIFY(window.findChild<QAction *>(QStringLiteral("advancedFeaturesAction"))->isChecked());

        // Left to finish: the months, then the map, then saved.
        QTRY_COMPARE_WITH_TIMEOUT(exported.size(), 1, 10000);
        QCOMPARE(exported.first().at(1).toString(), QString());
        QVERIFY(!targets->isExporting());
        QCOMPARE(exportButton->text(), QStringLiteral("Export…"));
        QVERIFY(targets->findChild<QSpinBox *>(QStringLiteral("planRadius"))->isEnabled());
        QVERIFY(view->plans()->isEnabled());
        QVERIFY(library->isEnabled());
        QFile pdf(pdfPath);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        const QByteArray bytes = pdf.readAll();
        QVERIFY(bytes.startsWith("%PDF-"));
        QVERIFY2(bytes.contains("/Subtype /Image") || bytes.contains("/Subtype/Image"), "the map is in it");

        // Stopped part way: saved at once with what's in.
        auto *radius = targets->findChild<QSpinBox *>(QStringLiteral("planRadius"));
        radius->setValue(13);   // new charts to fetch, and a map with tiles missing
        emit radius->editingFinished();
        QTRY_VERIFY(tree->topLevelItemCount() > 0);
        const QString stopped = out.filePath(QStringLiteral("stopped.pdf"));
        targets->exportPlan(stopped);
        QVERIFY(targets->isExporting());
        exportButton->click();   // Stop
        QTRY_COMPARE(exported.size(), 2);
        QVERIFY(!targets->isExporting());
        QVERIFY(QFile::exists(stopped));
        QVERIFY(library->isEnabled());
        library->trigger();
        QVERIFY(library->isChecked());
    }

    void hotspotsOnTheTrip()
    {
        plan::TripPlan trip;
        trip.name = QStringLiteral("Anakie spots");
        trip.from = QDate(2026, 11, 19);
        trip.to = QDate(2026, 11, 21);
        trip.hasPlace = true;
        trip.latitude = -37.9;
        trip.longitude = 144.2;
        trip.radiusKm = 25;
        trip.placeLabel = QStringLiteral("Anakie");
        m_app->settings().setLifeListTrips({plan::formatTrip(trip)});
        // A park's outline, kept from an earlier suggestion: round the raven's photo.
        plan::keepPlaceOutline(68795, QStringLiteral(R"({"type":"Polygon","coordinates":[[[144.12,-37.95],[144.12,-37.85],)"
                                                     R"([144.3,-37.85],[144.3,-37.95],[144.12,-37.95]]]})"));
        auto *targets = new TargetsPage(*m_app);
        PlanView view(*m_app, targets, targets);
        view.resize(1100, 700);
        auto *tree = targets->list();
        QTRY_VERIFY(tree->topLevelItemCount() > 0);
        QVERIFY(view.addHotspotAction()->isEnabled());

        // Added at the trip's middle, then put where it is with a click on the map.
        m_asked.clear();
        view.addHotspot(QStringLiteral("Gorge"));
        QCOMPARE(view.currentHotspot(), 0);
        QCOMPARE(targets->hotspot(), 0);
        QTRY_COMPARE(m_asked.size(), 1);
        QCOMPARE(m_asked.last().queryItemValue(QStringLiteral("radius")), QStringLiteral("2.0"));
        m_asked.clear();
        emit targets->map()->pinMoved(-37.91, 144.23);
        QTRY_COMPARE(m_asked.size(), 1);
        QCOMPARE(m_asked.last().queryItemValue(QStringLiteral("lat")), QStringLiteral("-37.91000"));
        plan::TripPlan saved = plan::parseTrip(m_app->settings().lifeListTrips().at(0));
        QCOMPARE(saved.hotspots.size(), 1);
        QCOMPARE(saved.hotspots.first().latitude, -37.91);
        QCOMPARE(saved.name, QStringLiteral("Anakie spots"));   // the trip didn't move
        QCOMPARE(saved.latitude, -37.9);
        // Its own list: only what's recorded there; the raven photographed on the visit.
        QTRY_COMPARE(tree->topLevelItemCount(), 1);
        QCOMPARE(tree->headerItem()->text(TargetsPage::TripColumn), QStringLiteral("On the visit"));
        QCOMPARE(row(tree, QStringLiteral("Corvus"))->text(TargetsPage::TripColumn), QStringLiteral("✓"));
        // A day of its own: the 21st, the day after the photo.
        auto *day = targets->findChild<QDateEdit *>(QStringLiteral("planHotspotDay"));
        QVERIFY(day->isVisibleTo(targets));
        QVERIFY(!targets->findChild<QDateEdit *>(QStringLiteral("planTo"))->isVisibleTo(targets));
        day->setDate(QDate(2026, 11, 21));
        emit day->editingFinished();
        QCOMPARE(plan::parseTrip(m_app->settings().lifeListTrips().at(0)).hotspots.first().day, QDate(2026, 11, 21));
        QVERIFY(!row(tree, QStringLiteral("Corvus")));   // photographed before the visit now

        // A park: searched inside its boundary (place_id), the photo inside its outline.
        plan::Hotspot park;
        park.name = QStringLiteral("Brisbane Ranges");
        park.placeId = 68795;
        park.latitude = -37.82;
        park.longitude = 144.22;
        park.radiusKm = 12;
        m_asked.clear();
        view.addHotspots({park});
        view.choosePlan(0, 1);
        QCOMPARE(targets->hotspot(), 1);
        // (The trip's own search, with its new hotspot, may go first.)
        const auto parkAsked = [this]() -> std::optional<QUrlQuery> {
            for (const QUrlQuery &q : std::as_const(m_asked))
                if (q.hasQueryItem(QStringLiteral("place_id")))
                    return q;
            return std::nullopt;
        };
        QTRY_VERIFY(parkAsked().has_value());
        QCOMPARE(parkAsked()->queryItemValue(QStringLiteral("place_id")), QStringLiteral("68795"));
        QVERIFY(!parkAsked()->hasQueryItem(QStringLiteral("lat")));
        QTRY_COMPARE(tree->topLevelItemCount(), 2);
        QCOMPARE(row(tree, QStringLiteral("Corvus"))->text(TargetsPage::TripColumn), QStringLiteral("✓"));
        QVERIFY(!targets->findChild<QSpinBox *>(QStringLiteral("planRadius"))->isVisibleTo(targets));
        QCOMPARE(targets->map()->overlays().size(), 2);
        QVERIFY(targets->map()->overlays().at(1).strong);
        QVERIFY(!targets->map()->overlays().at(1).rings.isEmpty());   // its outline, from the disk

        // The trip's list: each target's hotspots, numbered in visiting order
        // (the Gorge has a day, so it's 1).
        view.choosePlan(0);
        QCOMPARE(view.plans()->topLevelItem(0)->childCount(), 2);
        QVERIFY(view.plans()->topLevelItem(0)->child(0)->text(0).startsWith(QStringLiteral("1. Gorge")));
        QTRY_VERIFY(targets->hotspotSpecies(0).has_value() && targets->hotspotSpecies(1).has_value());
        QVERIFY(!tree->isColumnHidden(TargetsPage::HotspotColumn));
        QCOMPARE(row(tree, QStringLiteral("Acanthiza"))->text(TargetsPage::HotspotColumn), QStringLiteral("2"));
        QCOMPARE(row(tree, QStringLiteral("Corvus"))->text(TargetsPage::HotspotColumn), QStringLiteral("1, 2"));
        auto *status = targets->findChild<QLabel *>(QStringLiteral("planStatus"));
        QVERIFY2(status->text().contains(QStringLiteral("Hotspots: all 2 checked")), qPrintable(status->text()));
        QCOMPARE(targets->map()->overlays().size(), 2);

        // Exported: a column for each hotspot.
        QTemporaryDir out;
        const QString csvPath = out.filePath(QStringLiteral("spots.csv"));
        QSignalSpy exported(targets, &TargetsPage::exported);
        targets->exportPlan(csvPath);
        QTRY_COMPARE(exported.size(), 1);
        QFile csv(csvPath);
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const QStringList lines = QString::fromUtf8(csv.readAll()).trimmed().split(QLatin1Char('\n'));
        QVERIFY2(lines.first().endsWith(QStringLiteral(",1. Gorge,2. Brisbane Ranges")), qPrintable(lines.first()));
        for (const QString &line : lines.mid(1)) {
            if (line.contains(QLatin1String("Acanthiza")))
                QVERIFY2(line.endsWith(QStringLiteral(",,yes")), qPrintable(line));
            if (line.contains(QLatin1String("Corvus")))
                QVERIFY2(line.endsWith(QStringLiteral(",yes,yes")), qPrintable(line));
        }

        // A hotspot deleted: only it goes.
        view.choosePlan(0, 0);
        QTimer::singleShot(0, this, [] {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (auto *d = qobject_cast<QDialog *>(w); d && d->isVisible())
                    for (QPushButton *b : d->findChildren<QPushButton *>())
                        if (b->text() == QLatin1String("Delete"))
                            b->click();
        });
        view.findChild<QPushButton *>(QStringLiteral("planDelete"))->click();
        saved = plan::parseTrip(m_app->settings().lifeListTrips().at(0));
        QCOMPARE(saved.hotspots.size(), 1);
        QCOMPARE(saved.hotspots.first().name, QStringLiteral("Brisbane Ranges"));
        QCOMPARE(view.currentHotspot(), -1);
    }

    void suggestHotspots()
    {
        plan::TripPlan trip;
        trip.name = QStringLiteral("Suggest");
        trip.from = QDate(2027, 3, 1);
        trip.to = QDate(2027, 3, 3);
        trip.hasPlace = true;
        trip.latitude = -37.9;
        trip.longitude = 144.2;
        trip.radiusKm = 25;
        trip.lookFor = plan::TripPlan::taxonLookFor(3, QStringLiteral("Birds"));
        HotspotSuggestDialog dialog(*m_app, trip, 3);
        QTest::qWait(300);   // anything the last test left queued goes first
        m_asked.clear();
        dialog.start();
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.isRunning(), 10000);
        // The park (not the state), then a busy spot named after it.
        const QList<plan::Candidate> found = dialog.candidates();
        QCOMPARE(found.size(), 2);
        QCOMPARE(found.at(0).name, QStringLiteral("Brisbane Ranges"));
        QVERIFY(found.at(0).isPlace());
        QCOMPARE(found.at(1).name, QStringLiteral("Busy spot near Brisbane Ranges"));
        QCOMPARE(found.at(1).observations, 49);
        QCOMPARE(found.at(0).species, 4);   // total_results
        // Asked in the trip's months, for what it looks for.
        bool placeAsked = false;
        for (const QUrlQuery &q : std::as_const(m_asked)) {
            QCOMPARE(q.queryItemValue(QStringLiteral("month")), QStringLiteral("3"));
            QCOMPARE(q.queryItemValue(QStringLiteral("taxon_id")), QStringLiteral("3"));
            placeAsked = placeAsked || q.queryItemValue(QStringLiteral("place_id")) == QLatin1String("68795");
        }
        QVERIFY(placeAsked);
        QCOMPARE(dialog.list()->topLevelItemCount(), 2);
        QVERIFY(dialog.chosen().isEmpty());
        for (int i = 0; i < dialog.list()->topLevelItemCount(); ++i)
            dialog.list()->topLevelItem(i)->setCheckState(HotspotSuggestDialog::NameColumn, Qt::Checked);
        const QList<plan::Hotspot> chosen = dialog.chosen();
        QCOMPARE(chosen.size(), 2);
        QVERIFY(!plan::placeOutline(68795).isEmpty());   // kept for drawing and counting
    }

    // eBird's hotspots beside iNaturalist's, when birds are looked for.
    // (Every eBird answer here is made up.)
    void suggestEbirdHotspots()
    {
        plan::TripPlan trip;
        trip.name = QStringLiteral("Birding");
        trip.from = QDate(2027, 3, 1);
        trip.to = QDate(2027, 3, 3);
        trip.hasPlace = true;
        trip.latitude = -37.9;
        trip.longitude = 144.2;
        trip.radiusKm = 25;
        plan::Hotspot had;
        had.name = QStringLiteral("Already Added");
        had.latitude = -37.9;
        had.longitude = 144.2;
        had.ebirdId = QStringLiteral("L500");
        trip.hotspots = {had};

        QStringList paths;
        bool refuse = false;
        auto fake = std::make_unique<FakeTransport>();
        fake->responder = [&](const net::Transport::Request &req, int) {
            const QString path = req.url.path();
            paths << path;
            if (refuse)
                return FakeTransport::httpStatus(403);
            if (path.endsWith(QLatin1String("/ref/hotspot/geo"))) {
                // 20 in the circle (the first inside the park), one outside, the one added.
                QStringList spots{QStringLiteral(R"({"locId":"L500","locName":"Already Added","lat":-37.9,"lng":144.2,"numSpeciesAllTime":400})"),
                                  QStringLiteral(R"({"locId":"L501","locName":"Too Far","lat":-38.3,"lng":144.2,"numSpeciesAllTime":300})")};
                for (int i = 0; i < 20; ++i)
                    spots << QStringLiteral(R"({"locId":"L%1","locName":"Pond %2","lat":%3,"lng":144.2,"numSpeciesAllTime":%4})")
                                 .arg(i + 1).arg(i + 1).arg(i == 0 ? -37.85 : -37.95).arg(100 - i);
                return FakeTransport::ok("[" + spots.join(QLatin1Char(',')).toUtf8() + "]");
            }
            if (path.endsWith(QLatin1String("/ref/taxonomy/ebird")))
                return FakeTransport::ok(R"([{"speciesCode":"m1","sciName":"Petroica phoenicea","comName":"Flame Robin"},
                    {"speciesCode":"m2","sciName":"Corvus mellori","comName":"Little Raven"},
                    {"speciesCode":"m3","sciName":"Avis nova","comName":"New Bird"}])");
            return FakeTransport::ok(R"(["m1","m2","m3","m4"])");   // a species list
        };
        m_app->ebirdHttp().setTransportForTesting(std::move(fake));
        m_app->ebirdHttp().setMinRequestIntervalMs(0);
        auto line = [](HotspotSuggestDialog &d) { return d.findChild<QLabel *>(QStringLiteral("ebirdLine")); };
        auto button = [](HotspotSuggestDialog &d, const char *name) { return d.findChild<QPushButton *>(QLatin1String(name)); };

        // No key: an offer, and nothing asked.
        {
            m_app->setEbirdApiKey(QString());
            HotspotSuggestDialog dialog(*m_app, trip, 3);
            dialog.start();
            QTRY_VERIFY_WITH_TIMEOUT(!dialog.isRunning(), 10000);
            QVERIFY(!line(dialog)->isHidden());
            QVERIFY(!button(dialog, "ebirdConnect")->isHidden());
            QVERIFY(dialog.list()->isColumnHidden(HotspotSuggestDialog::ToPhotographColumn));
            QVERIFY(paths.isEmpty());
        }
        m_app->setEbirdApiKey(QStringLiteral("testkey"));
        // Plants: no eBird at all.
        {
            QSqlQuery q(QSqlDatabase::database(m_app->database().connectionName()));
            QVERIFY(q.exec(QStringLiteral("INSERT INTO taxon (inat_id, rank, rank_level, name, ancestry) VALUES "
                                          "(47126, 'kingdom', 70, 'Plantae', '48460')")));
            HotspotSuggestDialog dialog(*m_app, trip, 47126);
            dialog.start();
            QTRY_VERIFY_WITH_TIMEOUT(!dialog.isRunning(), 10000);
            QVERIFY(line(dialog)->isHidden());
            QVERIFY(paths.isEmpty());
        }
        {
            HotspotSuggestDialog dialog(*m_app, trip, 3);
            dialog.start();
            QTRY_VERIFY_WITH_TIMEOUT(!dialog.isRunning(), 10000);
            auto *list = dialog.list();
            QCOMPARE(list->topLevelItemCount(), 15 + 2);   // and iNaturalist's two
            QVERIFY(!list->isColumnHidden(HotspotSuggestDialog::ToPhotographColumn));
            // For birds eBird's come first, the most birds at the top; the parks after, not mixed in.
            QTreeWidgetItem *first = list->topLevelItem(0);
            QCOMPARE(first->text(HotspotSuggestDialog::NameColumn), QStringLiteral("Pond 1"));
            QCOMPARE(first->text(HotspotSuggestDialog::KindColumn), QStringLiteral("eBird hotspot"));
            QVERIFY(first->text(HotspotSuggestDialog::SpeciesColumn).startsWith(QStringLiteral("100 ")));
            QCOMPARE(first->toolTip(HotspotSuggestDialog::NameColumn), QStringLiteral("In Brisbane Ranges"));
            QVERIFY(list->topLevelItem(1)->toolTip(HotspotSuggestDialog::NameColumn).isEmpty());
            QCOMPARE(list->topLevelItem(15)->text(HotspotSuggestDialog::KindColumn), QStringLiteral("Park or reserve"));
            // The robin and raven are photographed: two of the four to go.
            QCOMPARE(first->text(HotspotSuggestDialog::ToPhotographColumn), QStringLiteral("2"));
            list->sortByColumn(HotspotSuggestDialog::SpeciesColumn, Qt::AscendingOrder);
            QCOMPARE(list->topLevelItem(0)->text(HotspotSuggestDialog::NameColumn), QStringLiteral("Pond 15"));
            // Credited, and how many more there are.
            QVERIFY(line(dialog)->text().contains(QStringLiteral("15 of eBird's 20")));
            QVERIFY(line(dialog)->text().contains(QStringLiteral("href=\"https://ebird.org\"")));
            QCOMPARE(paths.count(QStringLiteral("/v2/ref/taxonomy/ebird")), 1);
            QVERIFY(!button(dialog, "ebirdMore")->isHidden());
            button(dialog, "ebirdMore")->click();
            QTRY_VERIFY_WITH_TIMEOUT(!dialog.isRunning(), 10000);
            QCOMPARE(list->topLevelItemCount(), 20 + 2);
            QVERIFY(button(dialog, "ebirdMore")->isHidden());
            QCOMPARE(paths.count(QStringLiteral("/v2/product/spplist/L1")), 1);   // each asked once
            // Chosen: a 1 km circle that knows where it's from.
            for (int i = 0; i < list->topLevelItemCount(); ++i)
                if (list->topLevelItem(i)->text(HotspotSuggestDialog::NameColumn) == QLatin1String("Pond 1"))
                    list->topLevelItem(i)->setCheckState(HotspotSuggestDialog::NameColumn, Qt::Checked);
            const QList<plan::Hotspot> chosen = dialog.chosen();
            QCOMPARE(chosen.size(), 1);
            QCOMPARE(chosen.first().ebirdId, QStringLiteral("L1"));
            QCOMPARE(chosen.first().radiusKm, 1);
            QVERIFY(!chosen.first().isPlace());
        }
        // The names are kept: not asked for again. Stop stops both.
        {
            HotspotSuggestDialog dialog(*m_app, trip, 3);
            dialog.start();
            QTRY_VERIFY_WITH_TIMEOUT(!dialog.isRunning(), 10000);
            QCOMPARE(paths.count(QStringLiteral("/v2/ref/taxonomy/ebird")), 1);
            HotspotSuggestDialog stopped(*m_app, trip, 3);
            stopped.start();
            QVERIFY(stopped.isAskingEbird());
            stopped.stop();
            QVERIFY(!stopped.isRunning());
            QTest::qWait(200);
            QCOMPARE(stopped.list()->topLevelItemCount(), 0);
        }
        // A key eBird no longer takes: said, with iNaturalist's still listed.
        {
            refuse = true;
            HotspotSuggestDialog dialog(*m_app, trip, 0);
            dialog.start();
            QTRY_VERIFY_WITH_TIMEOUT(!dialog.isRunning(), 10000);
            QCOMPARE(dialog.list()->topLevelItemCount(), 2);
            QVERIFY(line(dialog)->text().contains(QStringLiteral("didn't accept the key")));
            QCOMPARE(button(dialog, "ebirdConnect")->text(), QStringLiteral("Change Key…"));
            QVERIFY(!button(dialog, "ebirdConnect")->isHidden());
        }
        m_app->setEbirdApiKey(QString());
    }

    // eBird's reports in the list: when it's asked, what it adds, and what's
    // said with no key or no answer. Every bird, place and date is made up.
    void ebirdReportsInTheList()
    {
        const QDate today = QDate::currentDate();
        auto report = [&](const char *code, const char *name, const char *place, int ago, double lat, double lng, bool personal) {
            return QJsonDocument(QJsonObject{{QStringLiteral("speciesCode"), QLatin1String(code)},
                                             {QStringLiteral("sciName"), QLatin1String(name)},
                                             {QStringLiteral("locName"), QLatin1String(place)},
                                             {QStringLiteral("locationPrivate"), personal},
                                             {QStringLiteral("lat"), lat},
                                             {QStringLiteral("lng"), lng},
                                             {QStringLiteral("howMany"), 4},
                                             {QStringLiteral("obsReviewed"), false},
                                             {QStringLiteral("obsDt"),
                                              today.addDays(-ago).toString(Qt::ISODate) + QStringLiteral(" 08:00")}})
                .toJson(QJsonDocument::Compact);
        };
        plan::TripPlan trip;
        trip.name = QStringLiteral("Bird trip");
        trip.from = today.addDays(3);
        trip.to = today.addDays(5);
        trip.hasPlace = true;
        trip.latitude = -37.9;
        trip.longitude = 144.2;
        trip.radiusKm = 60;
        trip.lookFor = plan::TripPlan::taxonLookFor(3, QStringLiteral("Birds"));
        plan::Hotspot pond;
        pond.name = QStringLiteral("Made-up Pond");
        pond.latitude = -37.95;
        pond.longitude = 144.2;
        pond.radiusKm = 1;
        pond.ebirdId = QStringLiteral("L77");
        trip.hotspots = {pond};

        QFile::remove(QDir(AppHome::cacheDir()).filePath(QStringLiteral("ebird/names.json")));   // the last test's
        QStringList paths;
        bool down = false;
        auto fake = std::make_unique<FakeTransport>();
        fake->responder = [&](const net::Transport::Request &req, int) {
            const QString path = req.url.path();
            paths << path;
            if (down)
                return FakeTransport::httpStatus(403);
            if (path.endsWith(QLatin1String("/ref/taxonomy/ebird")))
                return FakeTransport::ok(R"([{"speciesCode":"m1","sciName":"Petroica phoenicea","comName":"Flame Robin"},
                    {"speciesCode":"m2","sciName":"Corvus mellori","comName":"Little Raven"},
                    {"speciesCode":"m3","sciName":"Avis nova","comName":"New Bird"},
                    {"speciesCode":"m4","sciName":"Avis rara","comName":"Rare Bird"},
                    {"speciesCode":"m5","sciName":"Acanthiza pusilla","comName":"Brown Thornbill"}])");
            if (path.contains(QLatin1String("/product/spplist/")))
                return FakeTransport::ok(R"(["m3","m5","mx"])");
            const QByteArray rare = report("m4", "Avis rara", "Somebody's Garden", 0, -37.9, 144.3, true);
            const QByteArray track = report("m5", "Acanthiza pusilla", "Made-up Track", 2, -37.95, 144.2, false);
            if (path.endsWith(QLatin1String("/recent/notable")))
                return FakeTransport::ok("[" + rare + "]");
            if (path.endsWith(QLatin1String("/recent/m5")))
                return FakeTransport::ok("[" + track + ","
                                         + report("m5", "Acanthiza pusilla", "Made-up Ridge", 9, -37.99, 144.2, false) + "]");
            return FakeTransport::ok("[" + track + "," + rare + "]");
        };
        m_app->ebirdHttp().setTransportForTesting(std::move(fake));
        m_app->ebirdHttp().setMinRequestIntervalMs(0);
        m_app->setEbirdApiKey(QString());

        TargetsPage page(*m_app);
        page.resize(1100, 800);
        auto *tree = page.list();
        auto *line = page.findChild<QLabel *>(QStringLiteral("planEbirdLine"));
        auto *button = page.findChild<QPushButton *>(QStringLiteral("planEbirdButton"));
        auto chip = [&](const char *name) { return page.findChild<QToolButton *>(QLatin1String(name)); };
        auto settled = [&] { return tree->topLevelItemCount() > 0 && !page.isCheckingEbird(); };

        // No key: an offer, and the list as ever.
        page.show();
        page.setPlan(trip);
        QTRY_VERIFY(settled());
        QCOMPARE(button->text(), QStringLiteral("Connect eBird…"));
        QVERIFY(tree->isColumnHidden(TargetsPage::LatelyColumn));
        QVERIFY(!chip("planSeenLately")->isVisible());
        QVERIFY(paths.isEmpty());

        // A trip months off: only when asked.
        m_app->setEbirdApiKey(QStringLiteral("testkey"));
        plan::TripPlan later = trip;
        later.from = today.addDays(100);
        later.to = today.addDays(102);
        page.setPlan(later);
        QTRY_VERIFY(settled());
        QTest::qWait(50);
        QVERIFY(paths.isEmpty());
        QCOMPARE(button->text(), QStringLiteral("Check eBird"));
        button->click();
        QTRY_VERIFY(settled() && !tree->isColumnHidden(TargetsPage::LatelyColumn));
        QVERIFY(line->text().contains(QStringLiteral("not your trip's dates")));
        QCOMPARE(paths.filter(QStringLiteral("/recent")).size(), 2);

        // A trip this week: by itself, and the answer just given used again.
        paths.clear();
        page.setPlan(trip);
        QTRY_VERIFY(settled() && !tree->isColumnHidden(TargetsPage::LatelyColumn));
        QTRY_VERIFY(row(tree, QStringLiteral("Avis nova")));
        QVERIFY(paths.filter(QStringLiteral("/recent")).isEmpty());
        QVERIFY(!line->text().contains(QStringLiteral("not your trip's dates")));
        QVERIFY(line->text().contains(QStringLiteral("href=\"https://ebird.org\"")));
        QVERIFY(line->text().contains(QStringLiteral("up to 50 km")));
        QVERIFY(!button->isVisible());
        QTreeWidgetItem *thornbill = row(tree, QStringLiteral("Acanthiza"));
        QVERIFY(thornbill);
        QCOMPARE(thornbill->text(TargetsPage::LatelyColumn), QStringLiteral("2 days ago, 6 km"));
        QCOMPARE(row(tree, QStringLiteral("Avis nova"))->text(TargetsPage::LatelyColumn), QStringLiteral("\u2013"));
        // On the pond's list, though iNaturalist's 2 km answer hasn't it.
        QTRY_COMPARE(row(tree, QStringLiteral("Acanthiza"))->text(TargetsPage::HotspotColumn), QStringLiteral("1"));
        // Only eBird has these: the rare one (at a personal location) and one of the pond's.
        QTreeWidgetItem *rare = row(tree, QStringLiteral("Avis rara"));
        QVERIFY(rare);
        QCOMPARE(rare->text(TargetsPage::CountColumn), QStringLiteral("eBird"));
        QVERIFY(rare->data(TargetsPage::NameColumn, TargetsPage::kRareRole).toBool());
        QVERIFY(rare->toolTip(TargetsPage::LatelyColumn).contains(QStringLiteral("not confirmed")));
        QVERIFY(!rare->toolTip(TargetsPage::LatelyColumn).contains(QStringLiteral("Garden")));
        QVERIFY(!row(tree, QStringLiteral("Petroica")));   // photographed
        QCOMPARE(tree->topLevelItem(tree->topLevelItemCount() - 1)->text(TargetsPage::CountColumn), QStringLiteral("eBird"));

        // The chips.
        const int all = tree->topLevelItemCount();
        chip("planEbirdToo")->setChecked(false);
        QCOMPARE(tree->topLevelItemCount(), all - 1);   // the rare one stays
        QVERIFY(row(tree, QStringLiteral("Avis rara")));
        chip("planEbirdToo")->setChecked(true);
        chip("planSeenLately")->setChecked(true);
        QCOMPARE(tree->topLevelItemCount(), 2);
        chip("planRare")->setChecked(true);
        QCOMPARE(tree->topLevelItemCount(), 1);
        chip("planSeenLately")->setChecked(false);
        chip("planRare")->setChecked(false);

        // Chosen: where it's been, in the panel and on the map.
        tree->setCurrentItem(row(tree, QStringLiteral("Acanthiza")));
        QTRY_VERIFY(page.ebirdReports()->text().contains(QStringLiteral("Made-up Ridge")));
        QVERIFY(page.ebirdReports()->text().contains(QStringLiteral("4 birds")));
        QVERIFY(page.ebirdReports()->text().contains(QStringLiteral("https://ebird.org/species/m5")));
        QCOMPARE(page.map()->overlays().size(), 1 + 2);   // the hotspot, and two places
        QVERIFY(page.map()->overlays().last().strong);
        // Still chosen after the list is filled again.
        chip("planEbirdToo")->setChecked(false);
        QVERIFY(tree->currentItem() && tree->currentItem()->text(TargetsPage::NameColumn).startsWith(QStringLiteral("Acanthiza")));
        chip("planEbirdToo")->setChecked(true);
        // A bird in no tree can't be pinned until iNaturalist has found it.
        page.togglePins({0});
        QVERIFY(page.plan()->pinned.isEmpty());

        // Exported: one line a bird, the terms, and no personal place named.
        const QString csv = m_home.filePath(QStringLiteral("birds.csv"));
        QVERIFY(page.exportTo(csv));
        QFile f(csv);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll());
        QVERIFY(text.contains(QStringLiteral("Last seen on eBird,Where,Distance (km),Rare there")));
        QVERIFY(text.contains(QStringLiteral("Made-up Track,5.6")));
        QVERIFY(text.contains(QStringLiteral("a personal location")));
        QVERIFY(!text.contains(QStringLiteral("Garden")));
        QVERIFY(text.contains(QStringLiteral("ebird-data-access-terms-of-use")));
        QVERIFY(text.contains(QStringLiteral("fetched")));

        // eBird stops taking the key: said, and iNaturalist's list stays.
        down = true;
        trip.latitude = -36.5;
        page.setPlan(trip);
        QTRY_VERIFY(line->text().contains(QStringLiteral("didn't accept the key")));
        QCOMPARE(button->text(), QStringLiteral("Change Key…"));
        QVERIFY(row(tree, QStringLiteral("Acanthiza")));

        // Plants: no eBird.
        trip.lookFor = plan::TripPlan::taxonLookFor(47126, QStringLiteral("Plants"));
        paths.clear();
        page.setPlan(trip);
        QTRY_VERIFY(settled());
        QTest::qWait(50);
        QVERIFY(!line->isVisible());
        QVERIFY(paths.isEmpty());
        m_app->setEbirdApiKey(QString());
    }

    // Opened on Plan with a bird trip: the keychain runs an event loop to
    // answer, so it mustn't be read while the window is being shown (it crashed).
    void keychainNotReadWhileShowing()
    {
        struct Store : SecretStore
        {
            bool showing = false;
            int whileShowing = 0, reads = 0;
            bool available() override { return true; }
            std::optional<QString> read(const QString &key) override
            {
                if (key == QLatin1String("ebird/apiKey")) {
                    ++reads;
                    whileShowing += showing;
                }
                return std::nullopt;
            }
            bool write(const QString &, const QString &) override { return true; }
        };
        plan::TripPlan trip;
        trip.name = QStringLiteral("Bird trip");
        trip.from = QDate::currentDate().addDays(3);
        trip.to = trip.from;
        trip.hasPlace = true;
        trip.latitude = -37.9;
        trip.longitude = 144.2;
        trip.lookFor = plan::TripPlan::taxonLookFor(3, QStringLiteral("Birds"));
        const QStringList before = m_app->settings().lifeListTrips();
        Store store;
        {
            Application app;   // its key not read yet
            app.setInteractive(false);
            QVERIFY(app.initialize());
            auto fake = std::make_unique<FakeTransport>();
            fake->responder = [](const net::Transport::Request &, int) { return FakeTransport::ok(answer()); };
            app.http().setTransportForTesting(std::move(fake));
            app.settings().setGuideShowAtStartup(false);
            Settings::setSecretStore(&store);
            app.settings().setLifeListTrips({plan::formatTrip(trip)});
            app.settings().setLastView(QStringLiteral("plan"));
            store.showing = true;
            app.showMainWindow();
            store.showing = false;
            QCOMPARE(store.whileShowing, 0);
            auto *page = app.mainWindow()->findChild<TargetsPage *>();
            QVERIFY(page && page->isVisible());
            QTRY_VERIFY(store.reads > 0);   // a moment later
            QTRY_VERIFY(page->findChild<QPushButton *>(QStringLiteral("planEbirdButton"))->isVisible());
            app.settings().setLastView(QString());
            Settings::setSecretStore(nullptr);
        }
        m_app->settings().setLifeListTrips(before);
    }

    // An eBird hotspot in a trip: said where it's from; moved, it's your own.
    void ebirdHotspotInATrip()
    {
        const QStringList before = m_app->settings().lifeListTrips();
        plan::TripPlan trip;
        trip.name = QStringLiteral("Pond trip");
        trip.hasPlace = true;
        trip.latitude = -37.9;
        trip.longitude = 144.2;
        plan::Hotspot pond;
        pond.name = QStringLiteral("Pond & Marsh");
        pond.latitude = -37.95;
        pond.longitude = 144.2;
        pond.radiusKm = 1;
        pond.ebirdId = QStringLiteral("L77");
        trip.hotspots = {pond};
        TargetsPage page(*m_app);
        plan::TripPlan edited;
        connect(&page, &TargetsPage::planEdited, this, [&](const plan::TripPlan &p) { edited = p; });
        page.setPlan(trip, 0);
        bool linked = false;
        for (const QLabel *l : page.findChildren<QLabel *>())
            linked = linked || l->text().contains(QStringLiteral("https://ebird.org/hotspot/L77"));
        QVERIFY(linked);

        // Exported with its credit and terms; without one, neither.
        page.setPlan(trip);
        const QString csv = m_home.filePath(QStringLiteral("pond.csv"));
        auto read = [&] {
            QFile f(csv);
            return page.exportTo(csv) && f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        };
        QVERIFY(read().contains(QStringLiteral("eBird.org")));
        QVERIFY(read().contains(QStringLiteral("ebird-data-access-terms-of-use")));

        page.setPlan(trip, 0);
        emit page.map()->pinMoved(-37.96, 144.21);
        QCOMPARE(edited.hotspots.size(), 1);
        QVERIFY(!edited.hotspots.first().isEbird());
        page.setPlan(edited);
        QVERIFY(!read().isEmpty());
        QVERIFY(!read().contains(QStringLiteral("eBird")));
        QCOMPARE(m_app->settings().lifeListTrips(), before);
    }

    void tripsEditorKeepsThePlan()
    {
        plan::TripPlan p;
        p.name = QStringLiteral("Plan");
        p.from = QDate(2026, 12, 28);
        p.to = QDate(2027, 1, 3);
        p.hasPlace = true;
        p.latitude = -37.9;
        p.longitude = 144.2;
        p.lookFor = plan::TripPlan::treeLookFor(1);
        p.pinned = {8000};
        m_app->settings().setLifeListTrips({plan::formatTrip(p)});
        // Changing the trip's name there keeps the plan's fields.
        QTimer::singleShot(0, this, [] {
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (w->objectName() != QLatin1String("tripsDialog"))
                    continue;
                w->findChild<QListWidget *>(QStringLiteral("tripsList"))->setCurrentRow(0);
                w->findChild<QLineEdit *>(QStringLiteral("tripName"))->setText(QStringLiteral("Summer"));
                w->findChild<QPushButton *>(QStringLiteral("tripSave"))->click();
                qobject_cast<QDialog *>(w)->accept();
            }
        });
        QVERIFY(trips::edit(*m_app, nullptr));
        const plan::TripPlan back = plan::parseTrip(m_app->settings().lifeListTrips().value(0));
        QCOMPARE(back.name, QStringLiteral("Summer"));
        QVERIFY(back.hasPlace);
        QCOMPARE(back.lookForTree(), 1);
        QCOMPARE(back.pinned, QList<qint64>{8000});
        QCOMPARE(back.months(), (QList<int>{12, 1}));
    }

    void deleteAPlan()
    {
        m_app->settings().setLifeListTrips({QStringLiteral("One\t2026-01-01\t2026-01-02\t"),
                                            QStringLiteral("Two\t2026-02-01\t2026-02-02\t")});
        auto *targets = new TargetsPage(*m_app);
        PlanView view(*m_app, targets, targets);
        view.choosePlan(0);
        QTimer::singleShot(0, this, [] {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (auto *d = qobject_cast<QDialog *>(w); d && d->isVisible())
                    for (QPushButton *b : d->findChildren<QPushButton *>())
                        if (b->text() == QLatin1String("Delete"))
                            b->click();
        });
        view.findChild<QPushButton *>(QStringLiteral("planDelete"))->click();
        QCOMPARE(m_app->settings().lifeListTrips(), QStringList{QStringLiteral("Two\t2026-02-01\t2026-02-02\t")});
        QCOMPARE(view.plans()->topLevelItemCount(), 1);
        QCOMPARE(targets->plan()->name, QStringLiteral("Two"));
    }
};

QTEST_MAIN(TstPlanView)
#include "tst_planview.moc"
