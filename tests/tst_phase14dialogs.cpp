// The windows and dialogs Phase 14 reworked: each opened offscreen with a
// small fixture, checking its summary, rows and inline messages, and that no
// system message box stands in for them. SHOT_OUT=<dir> also saves a picture
// of each in light, dark, and dark compact at 125%.

#include "TestHome.h"

#include "FakeTransport.h"
#include "app/Application.h"
#include "catalogue/PhotoOfTheDay.h"
#include "settings/Settings.h"
#include "ui/GpxGeotagDialog.h"
#include "ui/InatTokenGetter.h"
#include "ui/PhotoOfTheDayDialog.h"
#include "ui/TripsDialog.h"
#include "ui/UploadDuplicateDialog.h"
#include "ui/UploadPhotoPicker.h"
#include "collection/ContactSheetWriter.h"
#include "net/HttpClient.h"
#include "net/INatClient.h"
#include "net/PhotoCache.h"
#include "ui/ConfirmDialog.h"
#include "ui/ContactSheetDialog.h"
#include "ui/DateRangeDialog.h"
#include "ui/DialogParts.h"
#include "ui/DuplicatesDialog.h"
#include "ui/GpxTrackDialog.h"
#include "ui/MissingPhotosDialog.h"
#include "ui/ReferencePhotoDialog.h"
#include "ui/RowDelegate.h"
#include "ui/StaleMatchDialog.h"
#include "ui/TaxonConfirmDialog.h"
#include "ui/ThemeManager.h"
#include "ui/TreeChangesDialog.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFrame>
#include <QTimer>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUrlQuery>
#include <QtTest>

#include <functional>
#include <memory>

using namespace pl;

namespace {

QList<catalogue::DuplicateGroup> duplicates()
{
    catalogue::DuplicateGroup a;
    a.size = 4'200'000;
    a.paths = {QStringLiteral("/photos/2025/Grampians/IMG_0412.JPG"),
               QStringLiteral("/photos/backup/Grampians/IMG_0412.JPG")};
    catalogue::DuplicateGroup b;
    b.size = 25'000'000;
    b.paths = {QStringLiteral("/photos/2024/Otways/_A7R0101.ARW"), QStringLiteral("/photos/2024/Otways/copy/_A7R0101.ARW"),
               QStringLiteral("/photos/old/_A7R0101.ARW")};
    return {b, a};
}

QList<scan::CatalogueMaintenance::MissingCapture> missing()
{
    QList<scan::CatalogueMaintenance::MissingCapture> out;
    for (int i = 0; i < 4; ++i) {
        scan::CatalogueMaintenance::MissingCapture m;
        m.captureId = 10 + i;
        m.baseName = QStringLiteral("Eopsaltria australis %1").arg(i + 1);
        m.folderPath = QStringLiteral("/photos/2025/Birds");
        m.missingPaths = {QStringLiteral("/photos/2025/Birds/Eopsaltria australis %1.JPG").arg(i + 1)};
        out << m;
    }
    return out;
}

QList<match::StaleDecision> stale()
{
    match::StaleDecision a;
    a.captureId = 1;
    a.baseName = QStringLiteral("Caladenia carnea 3");
    a.decidedName = QStringLiteral("Caladenia fuscata");
    a.suggestedName = QStringLiteral("Caladenia carnea");
    match::StaleDecision b = a;
    b.captureId = 2;
    b.baseName = QStringLiteral("Pterostylis nutans 1");
    b.decidedName = QStringLiteral("Pterostylis pedunculata");
    b.suggestedName = QStringLiteral("Pterostylis nutans");
    return {a, b};
}

QList<taxonomy::TreeChange> changes()
{
    taxonomy::TreeChange renamed;
    renamed.kind = taxonomy::TreeChange::Renamed;
    renamed.taxon.inatId = 1;
    renamed.taxon.name = QStringLiteral("Caladenia dilatata");
    renamed.taxon.rank = QStringLiteral("species");
    renamed.taxon.photos = 3;
    taxonomy::Taxon to;
    to.inatId = 2;
    to.name = QStringLiteral("Arachnorchis dilatata");
    renamed.replacements = {to};
    taxonomy::TreeChange sub;
    sub.kind = taxonomy::TreeChange::SubspeciesNotRecorded;
    sub.taxon.inatId = 3;
    sub.taxon.name = QStringLiteral("Petroica boodang leggii");
    sub.taxon.rank = QStringLiteral("subspecies");
    taxonomy::TreeChange sub2 = sub;
    sub2.taxon.inatId = 4;
    sub2.taxon.name = QStringLiteral("Petroica boodang campbelli");
    return {renamed, sub, sub2};
}

// A two-hour track on 3 March 2025, from 08:00 UTC.
QString writeTrack(const QTemporaryDir &dir)
{
    const QString path = dir.filePath(QStringLiteral("walk.gpx"));
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(R"(<?xml version="1.0"?><gpx version="1.1" creator="test"><trk><trkseg>
<trkpt lat="-37.0" lon="144.0"><time>2025-03-03T08:00:00Z</time></trkpt>
<trkpt lat="-37.1" lon="144.1"><time>2025-03-03T09:00:00Z</time></trkpt>
<trkpt lat="-37.2" lon="144.2"><time>2025-03-03T10:00:00Z</time></trkpt>
</trkseg></trk></gpx>)");
    return path;
}

GpxTrackDialog::Folder gpxFolder()
{
    GpxTrackDialog::Folder folder;
    folder.path = QStringLiteral("/photos/2025/Walk");
    folder.photos = 12;
    folder.first = QDateTime(QDate(2025, 3, 3), QTime(8, 10));
    folder.last = QDateTime(QDate(2025, 3, 3), QTime(9, 50));
    // On the track only with the camera clock 10 h behind.
    folder.onTrack = [](const geo::GpxTrack &, int offset) { return offset == 10 * 3600 ? 12 : 0; };
    return folder;
}

template <typename T>
T *named(QWidget *w, const char *name)
{
    return w->findChild<T *>(QString::fromLatin1(name));
}

QPushButton *buttonText(QWidget *w, const QString &text)
{
    for (QPushButton *b : w->findChildren<QPushButton *>())
        if (b->text() == text)
            return b;
    return nullptr;
}

// No QMessageBox among the top-level widgets.
bool noMessageBox()
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (w->inherits("QMessageBox") && w->isVisible())
            return false;
    return true;
}

} // namespace

class TestPhase14Dialogs : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;

    InatTokenGetter *tokenGetter() { return new InatTokenGetter(*m_app); }

    catalogue::PhotoOfTheDay::Pick pick() const
    {
        catalogue::PhotoOfTheDay::Pick p;
        p.captureId = 1;
        p.path = m_home.filePath(QStringLiteral("robin.jpg"));
        p.name = QStringLiteral("Petroica boodang");
        p.commonName = QStringLiteral("Scarlet Robin");
        p.rank = QStringLiteral("species");
        p.capturedOn = QStringLiteral("2025-03-03T08:10:00");
        p.latitude = -37.905;
        p.longitude = 144.213;
        p.bestShot = true;
        return p;
    }

    // Runs `look` on the next modal dialog that opens, then closes it.
    void onNextModal(std::function<void(QDialog *)> look)
    {
        QTimer::singleShot(50, [look] {
            if (auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                look(d);
                d->reject();
            }
        });
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        testhome::use(m_home.path());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        auto fake = std::make_unique<FakeTransport>();   // never the real iNaturalist
        fake->responder = [](const net::Transport::Request &, int) { return FakeTransport::httpStatus(404); };
        m_app->http().setTransportForTesting(std::move(fake));
    }

    void tokenSteps()
    {
        InatTokenGetter *getter = tokenGetter();
        const QList<QFrame *> cards = getter->findChildren<QFrame *>(QStringLiteral("guideCard"));
        QCOMPARE(cards.size(), 3);
        const QList<QLabel *> badges = getter->findChildren<QLabel *>(QStringLiteral("guideBadge"));
        QCOMPARE(badges.value(0)->text(), QStringLiteral("\u2713"));   // the page is opened
        QCOMPARE(badges.value(0)->property("state").toString(), QStringLiteral("done"));
        QCOMPARE(badges.value(2)->property("state").toString(), QStringLiteral("next"));
        delete getter;
    }

    void gpxGeotagSays()
    {
        QTemporaryDir dir;
        // Two within 5 minutes of a track point; one has only a date.
        const QList<QDateTime> taken = {QDateTime(QDate(2025, 3, 3), QTime(8, 2), Qt::UTC).toLocalTime(),
                                        QDateTime(QDate(2025, 3, 3), QTime(9, 3), Qt::UTC).toLocalTime(), QDateTime()};
        GpxGeotagDialog dialog(*m_app, taken);
        auto *summary = named<QLabel>(&dialog, "gpxSummary");
        QVERIFY(summary->text().startsWith(QStringLiteral("Choose the track")));
        dialog.useTrack(writeTrack(dir));
        QCOMPARE(summary->text(), QStringLiteral("2 of 3 photo(s) fall on the track"));
        auto *message = named<DialogMessage>(&dialog, "gpxMessage");
        QCOMPARE(message->tone(), QStringLiteral("warn"));
        QCOMPARE(dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->text(),
                 QStringLiteral("Geotag 2 Photo(s)"));
    }

    void photoOfTheDayChips()
    {
        PhotoOfTheDayDialog dialog(*m_app, pick());
        const QList<QLabel *> chips = dialog.findChildren<QLabel *>(QStringLiteral("photoOfTheDayChip"));
        QCOMPARE(chips.size(), 4);   // when, where, file, best shot
        QCOMPARE(chips.last()->property("tone").toString(), QStringLiteral("gold"));
        QVERIFY(buttonText(&dialog, QStringLiteral("Open File")));
    }

    void tripsRows()
    {
        m_app->settings().setLifeListTrips({QStringLiteral("Grampians\t2025-03-01\t2025-03-05\tGrampians")});
        bool looked = false;
        onNextModal([&](QDialog *d) {
            auto *list = d->findChild<QListWidget *>(QStringLiteral("tripsList"));
            QCOMPARE(list->count(), 1);
            QCOMPARE(list->item(0)->data(RowDelegate::CountRole).toString(), QStringLiteral("5 day(s)"));
            QCOMPARE(d->findChild<QLabel *>(QStringLiteral("tripsSummary"))->text(), QStringLiteral("1 trip(s)"));
            // Naming it is the first thing asked.
            d->findChild<QLineEdit *>(QStringLiteral("tripName"))->clear();
            list->setCurrentRow(-1);
            d->findChild<QLineEdit *>(QStringLiteral("tripName"))->clear();
            d->findChild<QPushButton *>(QStringLiteral("tripAdd"))->click();
            auto *message = d->findChild<DialogMessage *>(QStringLiteral("tripsMessage"));
            QCOMPARE(message->text(), QStringLiteral("Give the trip a name."));
            looked = true;
        });
        QVERIFY(!trips::edit(*m_app, nullptr));
        QVERIFY(looked);
    }

    void duplicatesRows()
    {
        DuplicatesDialog dialog(duplicates(), 2);
        auto *summary = named<QLabel>(&dialog, "duplicatesSummary");
        QVERIFY(summary);
        QVERIFY(summary->text().startsWith(QStringLiteral("2 file(s) have a copy elsewhere: 3 spare copies")));
        auto *tree = named<QTreeWidget>(&dialog, "duplicateGroups");
        QCOMPARE(tree->topLevelItemCount(), 2);
        QCOMPARE(tree->property("rows").toBool(), true);
        QTreeWidgetItem *top = tree->topLevelItem(0);
        QCOMPARE(top->text(0), QStringLiteral("_A7R0101.ARW"));
        QCOMPARE(top->data(0, RowDelegate::ChipsRole).toStringList().value(0), QStringLiteral("3 copies|accent"));
        QCOMPARE(top->childCount(), 3);
        auto *show = named<QPushButton>(&dialog, "duplicatesShow");
        QVERIFY(!show->isEnabled());
        tree->setCurrentItem(top);
        QVERIFY(!show->isEnabled());   // a group isn't a copy
        tree->setCurrentItem(top->child(1));
        QVERIFY(show->isEnabled());
        auto *message = dialog.findChild<DialogMessage *>();
        QVERIFY(message && !message->isHidden());
        QCOMPARE(message->tone(), QStringLiteral("warn"));

        DuplicatesDialog none({}, 0);
        QVERIFY(named<QLabel>(&none, "duplicatesSummary")->text().startsWith(QStringLiteral("No duplicates")));
        QVERIFY(named<QTreeWidget>(&none, "duplicateGroups")->isHidden());
    }

    void missingTicks()
    {
        MissingPhotosDialog dialog(missing());
        auto *summary = named<QLabel>(&dialog, "missingSummary");
        auto *remove = named<QPushButton>(&dialog, "missingRemove");
        auto *list = named<QListWidget>(&dialog, "missingList");
        QCOMPARE(summary->text(), QStringLiteral("4 of 4 photo(s) ticked"));
        QCOMPARE(remove->text(), QStringLiteral("Remove 4 from PhotoLife"));
        QCOMPARE(remove->property("risk").toString(), QStringLiteral("danger"));
        QVERIFY(!remove->isDefault());
        list->item(1)->setCheckState(Qt::Unchecked);
        QCOMPARE(summary->text(), QStringLiteral("3 of 4 photo(s) ticked"));
        QCOMPARE(dialog.ticked(), (QList<int>{10, 12, 13}));
        buttonText(&dialog, QStringLiteral("Untick All"))->click();
        QVERIFY(!remove->isEnabled());
        buttonText(&dialog, QStringLiteral("Tick All"))->click();
        QCOMPARE(dialog.ticked().size(), 4);
        QCOMPARE(list->item(0)->data(RowDelegate::DetailRole).toString(),
                 QDir::toNativeSeparators(QStringLiteral("/photos/2025/Birds")));
    }

    // First, Look for Them… (the default) or Remove; after a search, the ones
    // not found, to remove, look elsewhere or keep.
    void missingRounds()
    {
        MissingPhotosDialog first(missing());
        auto *look = named<QPushButton>(&first, "missingLook");
        QCOMPARE(look->text(), QStringLiteral("Look for Them\u2026"));
        QVERIFY(look->isDefault());
        QCOMPARE(named<QPushButton>(&first, "missingCancel")->text(), QStringLiteral("Cancel"));
        QVERIFY(named<QLabel>(&first, "missingIntro")->text().contains(QStringLiteral("by their content")));
        look->click();
        QCOMPARE(first.result(), int(QDialog::Accepted));
        QCOMPARE(first.choice(), MissingPhotosDialog::Choice::LookForThem);
        buttonText(&first, QStringLiteral("Untick All"))->click();
        QVERIFY(!look->isEnabled());

        MissingPhotosDialog after(missing().mid(0, 2), nullptr, MissingPhotosDialog::Round::AfterSearch,
                                  QStringLiteral("/mnt/photos"));
        QCOMPARE(named<QLabel>(&after, "missingIntro")->text(),
                 QStringLiteral("These 2 couldn't be found in %1: deleted, or changed since. Remove them from "
                                "PhotoLife? (Your files aren't touched.)")
                     .arg(QDir::toNativeSeparators(QStringLiteral("/mnt/photos"))));
        MissingPhotosDialog one(missing().mid(0, 1), nullptr, MissingPhotosDialog::Round::AfterSearch,
                                QStringLiteral("/mnt/photos"));
        QVERIFY(named<QLabel>(&one, "missingIntro")->text().startsWith(QStringLiteral("This one couldn't be found")));
        QCOMPARE(named<QPushButton>(&one, "missingCancel")->text(), QStringLiteral("Keep It"));
        QCOMPARE(named<QPushButton>(&after, "missingLook")->text(), QStringLiteral("Look Elsewhere\u2026"));
        QVERIFY(!named<QPushButton>(&after, "missingLook")->isDefault());
        auto *keep = named<QPushButton>(&after, "missingCancel");
        QCOMPARE(keep->text(), QStringLiteral("Keep Them"));
        named<QPushButton>(&after, "missingRemove")->click();
        QCOMPARE(after.choice(), MissingPhotosDialog::Choice::Remove);
        QCOMPARE(after.ticked(), (QList<int>{10, 11}));
        keep->click();
        QCOMPARE(after.choice(), MissingPhotosDialog::Choice::Cancel);
    }

    void staleRows()
    {
        StaleMatchDialog dialog(stale());
        auto *summary = named<QLabel>(&dialog, "staleSummary");
        auto *list = named<QListWidget>(&dialog, "staleList");
        QCOMPARE(summary->text(), QStringLiteral("2 of 2 photo(s) ticked to use the new name"));
        QVERIFY(list->item(0)->data(RowDelegate::DetailRole).toString().contains(QStringLiteral("Caladenia fuscata")));
        list->item(0)->setCheckState(Qt::Unchecked);
        QCOMPARE(dialog.toReassociate().size(), 1);
        QCOMPARE(dialog.toKeep().value(0).captureId, qint64(1));
        QCOMPARE(named<QPushButton>(&dialog, "staleApply")->text(), QStringLiteral("Use the New Names for 1"));
    }

    void treeChangesSummary()
    {
        TreeChangesDialog dialog(changes(), QStringLiteral("Victorian Birds"), QStringLiteral("Victoria"));
        auto *summary = named<QLabel>(&dialog, "treeChangesSummary");
        QVERIFY(summary);
        QCOMPARE(summary->text(),
                 QStringLiteral("3 change(s). Apply: 1 moved to a new name, 2 asked about again later"));
        // Headings and rows: Renamed, its row, Subspecies..., two rows.
        auto *tree = named<QTreeWidget>(&dialog, "treeChangesList");
        QCOMPARE(tree->topLevelItemCount(), 5);
        QCOMPARE(tree->topLevelItem(1)->data(0, RowDelegate::CountRole).toString(), QStringLiteral("3 photo(s)"));
        buttonText(&dialog, QStringLiteral("Prune 2 Subspecies Without Photos"))->click();
        QCOMPARE(summary->text(), QStringLiteral("3 change(s). Apply: 1 moved to a new name, 2 pruned"));
        const QList<TreeChangesDialog::Choice> choices = dialog.choices();
        QCOMPARE(int(choices.value(0).action), int(TreeChangesDialog::Action::Move));
        QCOMPARE(choices.value(0).moveTo.name, QStringLiteral("Arachnorchis dilatata"));
        QCOMPARE(int(choices.value(2).action), int(TreeChangesDialog::Action::Prune));
    }

    void dateRangeSaysWhy()
    {
        const QDate today = QDate::currentDate();
        DateRangeDialog dialog(today.addDays(-10), today.addDays(-3));
        auto *message = named<DialogMessage>(&dialog, "dateRangeMessage");
        auto *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(ok->isEnabled());
        QVERIFY(message->isHidden());
        named<QDateEdit>(&dialog, "dateFrom")->setDate(today.addDays(-1));
        QVERIFY(!ok->isEnabled());
        QVERIFY(!message->isHidden());
        QVERIFY(message->text().startsWith(QStringLiteral("From is after To")));
        buttonText(&dialog, QStringLiteral("Just That Day"))->click();
        QVERIFY(ok->isEnabled());
        QCOMPARE(dialog.to(), dialog.from());
    }

    void contactSheetMessages()
    {
        collection::ContactSheetOptions initial;
        initial.title = QStringLiteral("Orchids");
        ContactSheetDialog dialog(initial, QStringLiteral("/tmp/x.pdf"), 10, 8);
        auto *summary = named<QLabel>(&dialog, "contactSheetSummary");
        QVERIFY(summary->text().startsWith(QStringLiteral("8 species on about ")));
        auto *message = named<DialogMessage>(&dialog, "contactSheetMessage");
        QVERIFY(message->isHidden());
        named<QLineEdit>(&dialog, "contactSheetPath")->clear();
        QVERIFY(!message->isHidden());
        QCOMPARE(message->text(), QStringLiteral("Choose where to save the PDF."));
        QVERIFY(!dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());

        ContactSheetDialog nothing(initial, QStringLiteral("/tmp/x.pdf"), 5, 0);
        QVERIFY(named<DialogMessage>(&nothing, "contactSheetMessage")->text().startsWith(QStringLiteral("None of these")));
    }

    void taxonConfirmRows()
    {
        auto fake = std::make_unique<FakeTransport>();
        fake->responder = [](const net::Transport::Request &req, int) {
            if (QUrlQuery(req.url).queryItemValue(QStringLiteral("q")) == QStringLiteral("zzzz"))
                return FakeTransport::ok(R"({"total_results": 0, "results": []})");
            return FakeTransport::ok(R"({"total_results": 2, "results": [
                {"id": 1, "rank": "genus", "name": "Orchidion", "is_active": false},
                {"id": 47217, "rank": "family", "name": "Orchidaceae", "preferred_common_name": "orchids",
                 "is_active": true}]})");
        };
        net::HttpClient http(std::move(fake), nullptr);
        http.setMinRequestIntervalMs(0);
        http.setMaxRetries(0);
        net::INatClient inat(http);
        TaxonConfirmDialog dialog(inat, QStringLiteral("orchid"), QString());
        auto *list = named<QListWidget>(&dialog, "taxonConfirmList");
        QTRY_COMPARE(list->count(), 2);
        QCOMPARE(list->currentRow(), 1);   // the first active one
        QCOMPARE(list->item(0)->data(RowDelegate::ChipsRole).toStringList(),
                 (QStringList{QStringLiteral("inactive|warn"), QStringLiteral("genus|muted")}));
        QCOMPARE(list->item(1)->data(RowDelegate::DetailRole).toString(), QStringLiteral("orchids"));
        auto *message = named<DialogMessage>(&dialog, "taxonConfirmMessage");
        QCOMPARE(message->text(), QStringLiteral("2 taxon/taxa matched \u201corchid\u201d."));
        auto *query = named<QLineEdit>(&dialog, "taxonConfirmQuery");
        query->setText(QStringLiteral("zzzz"));
        QTest::keyClick(query, Qt::Key_Return);
        QTRY_COMPARE(message->tone(), QStringLiteral("warn"));
        QVERIFY(message->text().startsWith(QStringLiteral("No taxon matched")));
        QCOMPARE(dialog.chosenTaxon().has_value(), false);
    }

    void referencePhotoBar()
    {
        QTemporaryDir cache;
        net::PhotoCache photos(cache.path(), QByteArray("PhotoLife-tests"));
        ReferencePhotoDialog dialog(photos);
        dialog.showTaxon(5, QStringLiteral("Petroica boodang"), QStringLiteral("Scarlet Robin"), QString(),
                         QStringLiteral("(c) someone, some rights reserved (CC BY)"));
        QCOMPARE(dialog.objectName(), QStringLiteral("referencePhoto"));
        QCOMPARE(named<QLabel>(&dialog, "viewerTitle")->text(), QStringLiteral("Petroica boodang"));
        QVERIFY(named<QLabel>(&dialog, "referencePhotoImage")->text().startsWith(QStringLiteral("No reference photo")));
        QVERIFY(!named<QLabel>(&dialog, "referencePhotoRights")->isHidden());
    }

    void gpxTrackSays()
    {
        QTemporaryDir dir;
        GpxTrackDialog dialog(gpxFolder(), QString(), {}, 0, QString());
        auto *summary = named<QLabel>(&dialog, "gpxSummary");
        auto *message = named<DialogMessage>(&dialog, "gpxMessage");
        QCOMPARE(summary->text(), QStringLiteral("No track for this folder"));
        QVERIFY(message->isHidden());
        dialog.useTrack(writeTrack(dir));
        QCOMPARE(summary->text(), QStringLiteral("0 of 12 photo(s) fall on the track"));
        QCOMPARE(message->tone(), QStringLiteral("warn"));
        QVERIFY(message->text().startsWith(QStringLiteral("The photos read")));
        named<ClockOffsetEdit>(&dialog, "clockOffset")->setOffsetSeconds(10 * 3600);
        QCOMPARE(summary->text(), QStringLiteral("12 of 12 photo(s) fall on the track"));
        QVERIFY(message->isHidden());
        QCOMPARE(dialog.offsetSeconds(), 10 * 3600);
        dialog.useTrack(dir.filePath(QStringLiteral("missing.gpx")));
        QCOMPARE(message->tone(), QStringLiteral("error"));
        QCOMPARE(dialog.offsetSeconds(), 0);   // no times, no correction
    }

    void noSystemBoxes() { QVERIFY(noMessageBox()); }

    // SHOT_OUT=<dir>: each dialog in light, dark, and dark compact at 125%.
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
            auto shoot = [&](QDialog &d, const char *name) {
                d.show();
                QTest::qWait(30);
                d.grab().save(QStringLiteral("%1/%2-%3.png").arg(out, QLatin1String(name), QLatin1String(look.name)));
                d.hide();
            };
            {
                DuplicatesDialog d(duplicates(), 2);
                shoot(d, "duplicates");
            }
            {
                MissingPhotosDialog d(missing());
                shoot(d, "missing");
            }
            {
                Confirm c;
                c.title = QStringLiteral("Delete Reference Tree");
                c.text = QStringLiteral("Delete \u201cVictorian Birds\u201d?");
                c.detail = QStringLiteral("This removes the tree and its coverage tracking. Your photos and any "
                                          "matches already made to its taxa are not affected.");
                c.accept = QStringLiteral("Delete");
                c.risky = true;
                ConfirmDialog d(c);
                shoot(d, "confirm-risky");
                Confirm three;
                three.title = QStringLiteral("Paste Location");
                three.text = QStringLiteral("2 of these photos already have a location. Replace theirs too?");
                three.accept = QStringLiteral("Replace Theirs Too");
                three.extra = {QStringLiteral("Keep Theirs")};
                three.byDefault = 1;
                ConfirmDialog d3(three);
                shoot(d3, "confirm-three");
                Confirm list;
                list.title = QStringLiteral("Remove Deleted Photos Online");
                list.text = QStringLiteral("3 photo(s) you deleted from the library folder on this computer are "
                                           "still in the photo storage. Remove them there too?");
                list.items = {QStringLiteral("2025/Birds/a.JPG"), QStringLiteral("2025/Birds/b.JPG"),
                              QStringLiteral("2025/Birds/c.JPG")};
                list.accept = QStringLiteral("Remove Online");
                list.risky = true;
                list.extra = {QStringLiteral("Keep Online")};
                list.cancel = QStringLiteral("Decide Later");
                list.byDefault = 1;
                ConfirmDialog dl(list);
                shoot(dl, "confirm-list");
            }
            {
                StaleMatchDialog d(stale());
                shoot(d, "stale");
            }
            {
                TreeChangesDialog d(changes(), QStringLiteral("Victorian Birds"), QStringLiteral("Victoria"));
                shoot(d, "treechanges");
            }
            {
                const QDate today = QDate::currentDate();
                DateRangeDialog d(today.addDays(-1), today.addDays(-3));
                shoot(d, "daterange");
            }
            {
                collection::ContactSheetOptions initial;
                initial.title = QStringLiteral("Orchids");
                ContactSheetDialog d(initial, QStringLiteral("/tmp/orchids.pdf"), 120, 96);
                shoot(d, "contactsheet");
            }
            {
                InatTokenGetter *getter = tokenGetter();
                shoot(*getter, "token");
                delete getter;
                PhotoOfTheDayDialog potd(*m_app, pick());
                potd.resize(900, 600);
                shoot(potd, "photooftheday");
                onNextModal([&](QDialog *d) {
                    d->grab().save(QStringLiteral("%1/trips-%2.png").arg(out, QLatin1String(look.name)));
                });
                trips::edit(*m_app, nullptr);
                UploadPhotoPicker picker(*m_app);
                shoot(picker, "uploadpicker");
                inat::UploadPhoto mine;
                mine.label = QStringLiteral("Scarlet Robin 1.JPG");
                inat::DuplicateHit hit;
                hit.existing.id = 123456;
                hit.existing.taxonName = QStringLiteral("Petroica boodang");
                hit.existing.date = QDate(2025, 3, 3);
                hit.existing.placeGuess = QStringLiteral("Anakie, Victoria");
                hit.reasons = QStringLiteral("the same species, 3 minutes and 40 m apart");
                UploadDuplicateDialog duplicate(*m_app, {mine, mine}, {hit});
                shoot(duplicate, "uploadduplicate");
            }
            {
                QTemporaryDir dir;
                GpxTrackDialog d(gpxFolder(), QString(), {}, 0, QStringLiteral("/home/me/Tracks"));
                d.useTrack(writeTrack(dir));
                shoot(d, "gpxtrack");
            }
            {
                QTemporaryDir cache;
                net::PhotoCache photos(cache.path(), QByteArray("PhotoLife-tests"));
                ReferencePhotoDialog d(photos);
                d.resize(640, 480);
                d.showTaxon(5, QStringLiteral("Petroica boodang"), QStringLiteral("Scarlet Robin"), QString(),
                            QStringLiteral("(c) someone, some rights reserved (CC BY)"));
                shoot(d, "referencephoto");
            }
        }
    }
};

QTEST_MAIN(TestPhase14Dialogs)
#include "tst_phase14dialogs.moc"
