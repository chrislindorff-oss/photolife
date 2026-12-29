// New Reference Tree: the group and region are picked from iNaturalist's
// matches as you type (scripted here), the name is filled in, the tree's size
// is shown, and what's built is exactly what was picked.

#include "ui/NewProjectDialog.h"

#include "FakeTransport.h"
#include "net/HttpClient.h"
#include "net/INatClient.h"
#include "ui/ThemeManager.h"

#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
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

        explicit Fixture(bool fail = false)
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
                if (path.endsWith(QStringLiteral("/places/autocomplete")))
                    return FakeTransport::ok(R"({"total_results": 1, "results": [
                        {"id": 7330, "name": "Victoria", "display_name": "Victoria, AU", "admin_level": 10}]})");
                if (path.endsWith(QStringLiteral("/observations/species_counts")))
                    return FakeTransport::ok(R"({"total_results": 383, "page": 1, "per_page": 1, "results": []})");
                return FakeTransport::httpStatus(404);
            };
            http = std::make_unique<net::HttpClient>(std::move(fake), nullptr);
            http->setMinRequestIntervalMs(0);
            http->setMaxRetries(0);
            inat = std::make_unique<net::INatClient>(*http);
            dialog = std::make_unique<NewProjectDialog>(*inat);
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
            dialog->show();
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
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("383")));
        QVERIFY(f.build->isEnabled());

        // A region typed but not picked: Build waits for the pick.
        QTest::keyClicks(f.place, QStringLiteral("vic"));
        QVERIFY(!f.build->isEnabled());
        QTRY_COMPARE(f.places->count(), 1);
        QTest::keyClick(f.place, Qt::Key_Down);
        QTest::keyClick(f.places, Qt::Key_Return);
        QCOMPARE(f.name->text(), QStringLiteral("Orchids of Victoria"));
        QTRY_VERIFY(f.size->text().contains(QStringLiteral("in Victoria")));
        QVERIFY(f.build->isEnabled());

        const taxonomy::ProjectBuilder::Request r = f.dialog->request();
        QCOMPARE(r.projectName, QStringLiteral("Orchids of Victoria"));
        QVERIFY(r.confirmedTaxon && r.confirmedTaxon->inatId == 47217);
        QVERIFY(r.confirmedPlace && r.confirmedPlace->inatId == 7330);
        QVERIFY(r.rank.isEmpty());

        // Region cleared: worldwide again.
        f.place->clear();
        QCOMPARE(f.name->text(), QStringLiteral("Orchids of the World"));
        QVERIFY(!f.dialog->request().confirmedPlace);
        QVERIFY(f.build->isEnabled());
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
    // at 125%, while matches show and once both are picked.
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
            Fixture f;
            QTest::keyClicks(f.taxon, QStringLiteral("orch"));
            QTRY_COMPARE(f.taxa->count(), 2);
            QTest::qWait(50);
            f.dialog->grab().save(QStringLiteral("%1/newtree-%2-typing.png").arg(out, QLatin1String(look.name)));
            QTest::keyClick(f.taxon, Qt::Key_Return);
            QTest::keyClicks(f.place, QStringLiteral("vic"));
            QTRY_COMPARE(f.places->count(), 1);
            QTest::keyClick(f.place, Qt::Key_Return);
            QTRY_VERIFY(f.size->text().contains(QStringLiteral("in Victoria")));
            QTest::qWait(50);
            f.dialog->grab().save(QStringLiteral("%1/newtree-%2-picked.png").arg(out, QLatin1String(look.name)));
        }
    }
};

QTEST_MAIN(TestNewProjectDialog)
#include "tst_newprojectdialog.moc"
