// The Stats view: its cards follow the period, its numbers open the species
// behind them, and it says what to do when there's nothing to count. No
// network: iNaturalist answers from a fake.

#include "FakeTransport.h"
#include "StatsFixture.h"
#include "TestHome.h"

#include "app/Application.h"
#include "net/HttpClient.h"
#include "net/TileCache.h"
#include "settings/Settings.h"
#include "ui/EmptyCard.h"
#include "ui/MainWindow.h"
#include "ui/NavRail.h"
#include "ui/RegionDialog.h"
#include "ui/SpeciesListDialog.h"
#include "ui/StatsCards.h"
#include "ui/StatsPage.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDockWidget>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUrlQuery>

using namespace pl;
using namespace statsfixture;

class TstStatsPage : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;
    int m_requests = 0;

    QString conn() const { return m_app->database().connectionName(); }

    std::unique_ptr<StatsPage> page(int width = 1200)
    {
        auto p = std::make_unique<StatsPage>(*m_app);
        p->resize(width, 900);
        QSignalSpy filled(p.get(), &StatsPage::filled);
        p->show();
        if (filled.isEmpty())
            filled.wait(10000);
        return p;
    }
    // The open list of species, closed again; its names.
    QStringList listed(StatsPage &p)
    {
        QStringList out;
        QTest::qWait(1);
        auto *dialog = p.findChild<SpeciesListDialog *>();
        if (!dialog)
            return out;
        for (int i = 0; i < dialog->list()->topLevelItemCount(); ++i)
            out << dialog->list()->topLevelItem(i)->text(0);
        dialog->reject();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        out.sort();
        return out;
    }
    static BarRow *row(StatsPage &p, const QString &name, const QString &numbers = {})
    {
        for (BarRow *r : p.findChildren<BarRow *>())
            if (!r->isHidden() && r->name() == name && r->numbers().contains(numbers))
                return r;
        return nullptr;
    }
    template<typename T>
    static T *named(StatsPage &p, const char *name)
    {
        return p.findChild<T *>(QLatin1String(name));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        testhome::use(m_home.path());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        m_app->settings().setGuideShowAtStartup(false);
        m_app->settings().setPhotoOfDayAtStartup(false);
        m_app->settings().setAdvancedFeatures(true);
        auto fake = std::make_unique<FakeTransport>();
        fake->responder = [this](const net::Transport::Request &req, int) {
            ++m_requests;
            const QString path = req.url.path();
            if (path.endsWith(QLatin1String("/places/autocomplete")))
                return FakeTransport::ok(R"({"total_results": 1, "results": [
                    {"id": 7830, "name": "Victoria", "display_name": "Victoria, AU"}]})");
            if (path.endsWith(QLatin1String("/observations/species_counts"))) {
                const QString taxa = QUrlQuery(req.url).queryItemValue(QStringLiteral("taxon_id"));
                if (taxa.contains(QLatin1Char(',')))
                    return FakeTransport::ok(R"({"total_results": 1, "results": [{"count": 9, "taxon": {"id": 12936,
                        "name": "Petroica phoenicea", "rank": "species", "rank_level": 10, "ancestry": "48460/1/2/3/7000"}}]})");
                return FakeTransport::ok(QStringLiteral(R"({"total_results": %1, "results": []})")
                                             .arg(taxa.isEmpty() ? 200 : taxa == QLatin1String("3") ? 50 : 0).toUtf8());
            }
            return FakeTransport::httpStatus(404);
        };
        m_app->http().setTransportForTesting(std::move(fake));
        m_app->http().setMinRequestIntervalMs(0);
        m_app->http().setMaxRetries(0);
        m_app->tileCache().setUrlTemplate(QStringLiteral("http://127.0.0.1:9/{z}/{x}/{y}.png"));
    }
    void cleanupTestCase() { m_app.reset(); }

    void nothingToCount()
    {
        auto p = page();
        QAction add(QStringLiteral("Add Folder")), inat(QStringLiteral("iNat"));
        p->setCardActions(&add, &inat);
        QCOMPARE(p->findChild<EmptyCard *>()->title(), QStringLiteral("No photos yet"));
        QVERIFY(!named<QComboBox>(*p, "statsPeriod")->isEnabled());
        fill(conn());
        fillObservations(conn());
    }

    void headlinesAndCardsFollowThePeriod()
    {
        auto p = page();
        QCOMPARE(named<StatTile>(*p, "statsPhotos")->value(), 10);
        QCOMPARE(named<StatTile>(*p, "statsSpecies")->value(), 3);
        QCOMPARE(named<StatTile>(*p, "statsNew")->label(), QStringLiteral("new in 2026"));
        QCOMPARE(named<StatTile>(*p, "statsPlaces")->value(), 3);
        QVERIFY(row(*p, QStringLiteral("Birds"), QStringLiteral("2 species")));
        QCOMPARE(named<ColumnChart>(*p, "statsSpeciesChart")->values(), (QList<int>{1, 3, 1}));
        QCOMPARE(named<ColumnChart>(*p, "statsTotalChart")->values(), (QList<int>{1, 3, 3}));

        // A click on 2025's column: that year, by month.
        emit named<ColumnChart>(*p, "statsSpeciesChart")->clicked(1);
        QCOMPARE(p->year(), 2025);
        QCOMPARE(named<StatTile>(*p, "statsPhotos")->value(), 5);
        QCOMPARE(named<StatTile>(*p, "statsNew")->value(), 2);
        QCOMPARE(named<ColumnChart>(*p, "statsPhotosChart")->values().size(), 12);
        QVERIFY(named<ColumnChart>(*p, "statsTotalChart")->isHidden());
        QVERIFY(!row(*p, QStringLiteral("Tasmania")));
        // A reading later keeps the year.
        QSignalSpy filled(p.get(), &StatsPage::filled);
        p->libraryChanged();
        QVERIFY(filled.wait(10000));
        QCOMPARE(p->year(), 2025);
    }

    void numbersOpenTheirSpecies()
    {
        auto p = page();
        named<StatTile>(*p, "statsSpecies")->click();
        QCOMPARE(listed(*p), (QStringList{QStringLiteral("Flame Robin"), QStringLiteral("Scarlet Robin"),
                                          QStringLiteral("Waxlip Orchid")}));
        row(*p, QStringLiteral("Plants"))->click();
        QCOMPARE(listed(*p), QStringList{QStringLiteral("Waxlip Orchid")});
        row(*p, QStringLiteral("Tasmania"))->click();
        QCOMPARE(listed(*p), QStringList{QStringLiteral("Scarlet Robin")});
    }

    void comparesWithInat()
    {
        const int before = m_requests;
        {
            auto p = page();   // no username yet
            QVERIFY(named<QLabel>(*p, "statsInatNote")->text().contains(QLatin1String("username")));
            QVERIFY(named<QPushButton>(*p, "statsInatRead")->isHidden());
        }
        m_app->settings().setInatUsername(QStringLiteral("someone"));
        auto p = page();
        QVERIFY(named<QPushButton>(*p, "statsOnlyPhotos")->text().trimmed().startsWith(QLatin1String("1 ")));
        QVERIFY(named<QPushButton>(*p, "statsBoth")->text().trimmed().startsWith(QLatin1String("2 ")));
        QVERIFY(named<QPushButton>(*p, "statsOnlyInat")->text().trimmed().startsWith(QLatin1String("1 ")));
        named<QPushButton>(*p, "statsOnlyInat")->click();
        QCOMPARE(listed(*p), QStringList{QStringLiteral("Microsorum pustulatum")});
        QVERIFY(named<QLabel>(*p, "statsInatNote")->text().contains(QLatin1String("2 observations")));
        QCOMPARE(m_requests, before);   // all from what the catalogue keeps
    }

    void countsAChosenRegion()
    {
        auto p = page();
        QVERIFY(named<QPushButton>(*p, "statsRegionUpdate")->isHidden());
        named<QPushButton>(*p, "statsRegionChoose")->click();
        auto *dialog = p->findChild<RegionDialog *>();
        QVERIFY(dialog);
        dialog->findChild<QLineEdit *>(QStringLiteral("regionSearch"))->setText(QStringLiteral("vict"));
        auto *places = dialog->findChild<QListWidget *>(QStringLiteral("regionList"));
        QTRY_COMPARE(places->count(), 1);
        dialog->findChild<QPushButton *>(QStringLiteral("regionUse"))->click();
        QTRY_VERIFY(row(*p, QStringLiteral("All species"), QStringLiteral("1 of 200")));
        QVERIFY(row(*p, QStringLiteral("Birds"), QStringLiteral("1 of 50")));
        QCOMPARE(m_app->settings().statsRegion().second, QStringLiteral("Victoria"));
        // Next time: from the last count, with nothing asked.
        const int asked = m_requests;
        auto again = page();
        QVERIFY(row(*again, QStringLiteral("Birds"), QStringLiteral("1 of 50")));
        again->setYear(2026);   // the robin there wasn't photographed then
        QVERIFY(row(*again, QStringLiteral("Birds"), QStringLiteral("0 of 50")));
        QCOMPARE(m_requests, asked);
    }

    void fitsNarrowWindows()
    {
        auto narrow = page(520);
        const QList<StatsCard *> cards = narrow->findChildren<StatsCard *>();
        for (StatsCard *c : cards) {
            QCOMPARE(c->x(), cards.first()->x());   // one column
            QVERIFY2(c->geometry().right() <= c->parentWidget()->width(), qPrintable(c->title()));
        }
        narrow->resize(1300, 900);
        QCoreApplication::processEvents();
        QSet<int> columns;
        for (StatsCard *c : cards)
            columns.insert(c->x());
        QVERIFY(columns.size() >= 2);
    }

    void theWindowHasIt()
    {
        {
            MainWindow window(*m_app);
            auto *stats = window.findChild<QAction *>(QStringLiteral("viewStatsAction"));
            QVERIFY(stats && window.findChild<NavRail *>()->buttonFor(stats));
            stats->trigger();
            auto *view = window.findChild<StatsPage *>();
            QCOMPARE(qobject_cast<QStackedWidget *>(view->parentWidget())->currentWidget(), view);
            QCOMPARE(m_app->settings().lastView(), QStringLiteral("stats"));
            QVERIFY(window.findChild<QDockWidget *>(QStringLiteral("referenceTreeDock"))->isHidden());
        }
        // Opened on it, in Basic: it loads once it's up, without the iNaturalist cards.
        m_app->settings().setAdvancedFeatures(false);
        MainWindow window(*m_app);
        auto *view = window.findChild<StatsPage *>();
        QSignalSpy filled(view, &StatsPage::filled);
        window.show();
        QVERIFY(!view->isLoading());
        QVERIFY(filled.wait(10000));
        QVERIFY(window.findChild<QAction *>(QStringLiteral("viewStatsAction"))->isChecked());
        for (StatsCard *c : view->findChildren<StatsCard *>())
            QCOMPARE(c->isHidden(), c->title().contains(QLatin1String("iNaturalist"))
                                        || c->title().startsWith(QLatin1String("How much")));
        // A species that isn't in the open tree: said, and the view stays.
        emit view->showTaxon(kOrchid);
        QVERIFY(window.findChild<QAction *>(QStringLiteral("viewStatsAction"))->isChecked());
    }
};

QTEST_MAIN(TstStatsPage)
#include "tst_statspage.moc"
