// The Trip Planner: plans kept as trips, a place found and saved, the
// targets iNaturalist has there (all life, a group or a tree), the species
// you've photographed left out (a subspecies counting for its species), and
// after the trip the ones you photographed on it. No network: iNaturalist
// answers from a fake.

#include "FakeTransport.h"
#include "TestHome.h"

#include "app/Application.h"
#include "net/HttpClient.h"
#include "plan/TripPlan.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"
#include "settings/Settings.h"
#include "ui/MainWindow.h"
#include "ui/NavRail.h"
#include "ui/PlanView.h"
#include "ui/RowDelegate.h"
#include "ui/TargetsPage.h"
#include "ui/TripsDialog.h"

#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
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
                if (req.url.path().endsWith(QLatin1String("/observations/species_counts"))) {
                    m_asked << QUrlQuery(req.url);
                    return FakeTransport::ok(answer());
                }
                return FakeTransport::httpStatus(404);
            };
            m_app->http().setTransportForTesting(std::move(fake));
            auto geocode = std::make_unique<FakeTransport>();
            geocode->responder = [](const net::Transport::Request &, int) { return FakeTransport::httpStatus(404); };
            m_app->geocodeHttp().setTransportForTesting(std::move(geocode));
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
        QCOMPARE(plans->count(), 1);   // the old trip, as a plan with no place
        QVERIFY(plans->item(0)->data(RowDelegate::DetailRole).toString().contains(QStringLiteral("no place yet")));

        view.newPlan(QStringLiteral("Anakie"));
        QCOMPARE(plans->count(), 2);
        QCOMPARE(plans->currentRow(), 1);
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

        // Saved: the place is the plan's, and a trip's.
        const plan::TripPlan saved = plan::parseTrip(m_app->settings().lifeListTrips().at(1));
        QVERIFY(saved.hasPlace);
        QCOMPARE(saved.latitude, -37.90);
        QCOMPARE(saved.longitude, 144.22);
        QVERIFY(trips::filter(*m_app, 1).area.has_value());   // Taken counts the circle's photos

        // The robin (photographed before) and the whistler (its subspecies)
        // are left out; the raven, photographed on the trip, is ticked.
        QCOMPARE(names(tree), (QStringList{QStringLiteral("Little Raven (Corvus mellori)"),
                                           QStringLiteral("Brown Thornbill (Acanthiza pusilla)")}));
        QVERIFY(!tree->isColumnHidden(TargetsPage::TripColumn));
        QCOMPARE(row(tree, QStringLiteral("Little Raven"))->text(TargetsPage::TripColumn), QStringLiteral("✓"));
        QVERIFY(row(tree, QStringLiteral("Brown Thornbill"))->text(TargetsPage::TripColumn).isEmpty());
        auto *status = targets->findChild<QLabel *>(QStringLiteral("planStatus"));
        QVERIFY2(status->text().contains(QStringLiteral("2 you've photographed are left out")), qPrintable(status->text()));
        QVERIFY2(status->text().contains(QStringLiteral("you photographed 1 of the 2 target(s)")), qPrintable(status->text()));

        // Photographed too: all four, with your photos.
        auto *include = targets->findChild<QToolButton *>(QStringLiteral("planIncludePhotographed"));
        include->setChecked(true);
        QCOMPARE(tree->topLevelItemCount(), 4);
        QVERIFY(!tree->isColumnHidden(TargetsPage::YouColumn));
        QCOMPARE(row(tree, QStringLiteral("Golden Whistler"))->text(TargetsPage::YouColumn), QStringLiteral("1 photo(s)"));
        QCOMPARE(row(tree, QStringLiteral("Brown Thornbill"))->text(TargetsPage::YouColumn), QStringLiteral("New"));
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
        plans->setCurrentRow(0);
        QVERIFY(!targets->plan()->hasPlace);
        QVERIFY(targets->isCardShown());
        m_asked.clear();
        plans->setCurrentRow(1);
        QTRY_COMPARE(m_asked.size(), 1);   // asked again for it
        QCOMPARE(lookFor->currentText(), QStringLiteral("Birds"));
        QCOMPARE(where->text(), QStringLiteral("-37.90, 144.22"));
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
        view.plans()->setCurrentRow(0);
        QTimer::singleShot(0, this, [] {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (auto *d = qobject_cast<QDialog *>(w); d && d->isVisible())
                    for (QPushButton *b : d->findChildren<QPushButton *>())
                        if (b->text() == QLatin1String("Delete"))
                            b->click();
        });
        view.findChild<QPushButton *>(QStringLiteral("planDelete"))->click();
        QCOMPARE(m_app->settings().lifeListTrips(), QStringList{QStringLiteral("Two\t2026-02-01\t2026-02-02\t")});
        QCOMPARE(view.plans()->count(), 1);
        QCOMPARE(targets->plan()->name, QStringLiteral("Two"));
    }
};

QTEST_MAIN(TstPlanView)
#include "tst_planview.moc"
