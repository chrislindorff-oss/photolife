#include <QtTest>

#include <QCheckBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>
#include <QTemporaryDir>
#include <QTimeZone>

#include "FakeTransport.h"
#include "net/HttpClient.h"
#include "net/INatClient.h"
#include "net/PhotoCache.h"
#include "thumb/ThumbnailCache.h"
#include "ui/InatObservationMatchDialog.h"

using namespace pl;
using namespace pl::net;

namespace {

taxonomy::Observation obs(qint64 id, qint64 taxon, const QString &date)
{
    taxonomy::Observation o;
    o.id = id;
    o.taxonInatId = taxon;
    o.observedOn = date;
    return o;
}

QList<qint64> ids(const QList<taxonomy::Observation> &list)
{
    QList<qint64> out;
    for (const taxonomy::Observation &o : list)
        out << o.id;
    return out;
}

} // namespace

class TestInatObservationMatch : public QObject
{
    Q_OBJECT

private slots:
    void rankPutsTheirSpeciesFirstThenNearestDate();
    void speciesTextUsesWhatThereIs();
    void dialogSearchesEverySpeciesAndOffersWhatTheObservationHas();
    void windowNarrowsByTime();
    void dialogWindowsSwitchWithoutSearchingAgain();
    void pairsEachPhotoWithItsNearestObservation();
    void datesSearchedInRuns();
    void dialogPairsAutomaticallyAndByHand();
};

void TestInatObservationMatch::rankPutsTheirSpeciesFirstThenNearestDate()
{
    const QList<taxonomy::Observation> list = {obs(1, 10, QStringLiteral("2025-01-09")),
                                               obs(2, 20, QStringLiteral("2025-01-10")),
                                               obs(3, 10, QStringLiteral("2025-01-10")),
                                               obs(4, 30, QString()),
                                               obs(5, 30, QStringLiteral("2025-01-10"))};
    const QDate centre(2025, 1, 10);
    // Species 10 first (nearest first), then the rest by date, newest id first.
    QCOMPARE(ids(InatObservationMatchDialog::rankCandidates(list, 10, centre)),
             (QList<qint64>{3, 1, 5, 2, 4}));
    // No species to prefer: by date alone.
    QCOMPARE(ids(InatObservationMatchDialog::rankCandidates(list, 0, centre)),
             (QList<qint64>{5, 3, 2, 1, 4}));
}

void TestInatObservationMatch::speciesTextUsesWhatThereIs()
{
    taxonomy::Observation o;
    o.taxonName = QStringLiteral("Petroica boodang");
    o.taxonCommonName = QStringLiteral("Scarlet Robin");
    o.taxonRank = QStringLiteral("species");
    QCOMPARE(InatObservationMatchDialog::speciesText(o),
             QStringLiteral("Scarlet Robin (Petroica boodang) · species"));
    o.taxonCommonName.clear();
    o.taxonRank.clear();
    QCOMPARE(InatObservationMatchDialog::speciesText(o), QStringLiteral("Petroica boodang"));
}

void TestInatObservationMatch::dialogSearchesEverySpeciesAndOffersWhatTheObservationHas()
{
    auto transport = std::make_unique<FakeTransport>();
    transport->responder = [](const Transport::Request &, int) {
        return FakeTransport::ok(QByteArrayLiteral(
            R"({"total_results": 2, "results": [
                {"id": 7, "observed_on": "2025-01-10",
                 "taxon": {"id": 900, "name": "Petroica boodang", "preferred_common_name": "Scarlet Robin", "rank": "species"},
                 "geojson": {"type": "Point", "coordinates": [144.9631, -37.8136]}, "photos": []},
                {"id": 8, "observed_on": "2025-01-10", "photos": []}
            ]})"));
    };
    FakeTransport *fake = transport.get();
    HttpClient http(std::move(transport), nullptr);
    http.setMinRequestIntervalMs(0);
    INatClient inat(http);
    inat.setBaseUrl(QStringLiteral("https://api.test/v1"));
    QTemporaryDir cacheDir;
    PhotoCache photos(cacheDir.path(), QByteArrayLiteral("test"));

    InatObservationMatchDialog::Selection sel;
    sel.photos = 2;
    sel.from = QDate(2025, 1, 10);
    sel.to = QDate(2025, 1, 12);
    sel.photoName = QStringLiteral("Petroica multicolor");
    sel.sampleBaseName = QStringLiteral("Petroica multicolor - Anakie 10-1-2025 (1)");
    sel.sampleNameText = QStringLiteral("Petroica multicolor");
    sel.sampleExtension = QStringLiteral("JPG");
    sel.preferCommonName = false;
    // The photos being matched, shown beside the observations. Neither has
    // a date of its own: the selection's days count for both.
    QTemporaryDir thumbDir;
    thumb::ThumbnailCache thumbs(thumbDir.filePath(QStringLiteral("thumbs")));
    for (const QColor &colour : {QColor(Qt::darkGreen), QColor(Qt::darkRed)}) {
        const QString path = thumbDir.filePath(colour.name().mid(1) + QStringLiteral(".jpg"));
        QImage image(600, 400, QImage::Format_RGB32);
        image.fill(colour);
        QVERIFY(image.save(path, "JPG"));
        sel.shown.append({path, QString(), QFileInfo(path).fileName()});
    }
    sel.shown[1].latitude = -37.8;   // the second has a place already
    sel.shown[1].longitude = 144.9;
    InatObservationMatchDialog dialog(inat, photos, QStringLiteral("someone"), sel, nullptr, &thumbs);
    dialog.show();
    QLabel *ownCaption = nullptr;
    for (QLabel *label : dialog.findChildren<QLabel *>())
        if (label->text().startsWith(QStringLiteral("1 of 2")))
            ownCaption = label;
    QVERIFY(ownCaption);
    QToolButton *next = nullptr;
    for (QToolButton *b : dialog.findChildren<QToolButton *>())
        if (b->arrowType() == Qt::RightArrow)
            next = b;
    QVERIFY(next && next->isVisible());
    next->click();
    QVERIFY(ownCaption->text().startsWith(QStringLiteral("2 of 2: 800000.jpg")));
    next->click();
    QVERIFY(ownCaption->text().startsWith(QStringLiteral("1 of 2")));

    auto *list = dialog.findChild<QListWidget *>(QStringLiteral("matchObservations"));
    auto *photoList = dialog.findChild<QListWidget *>(QStringLiteral("matchPhotos"));
    QVERIFY(list && photoList);
    QTRY_COMPARE(list->count(), 2);
    QCOMPARE(photoList->count(), 2);
    // The name it's filed under, to set against iNat's.
    bool shown = false;
    for (QLabel *label : dialog.findChildren<QLabel *>())
        shown = shown || label->text().contains(QStringLiteral("Filed as “Petroica multicolor”"));
    QVERIFY(shown);
    const QString url = fake->received.at(0).url.toString();
    QVERIFY(!url.contains(QStringLiteral("taxon_id")));
    QVERIFY(url.contains(QStringLiteral("d1=2025-01-09")));
    QVERIFY(url.contains(QStringLiteral("d2=2025-01-13")));

    // Two observations that day and no time, species or place to tell them
    // apart: neither photo is paired, and there's nothing to apply.
    QCOMPARE(dialog.pairedCount(), 0);
    QVERIFY(!dialog.applyCoordinates());
    QVERIFY(!dialog.applySpecies());
    QVERIFY(!dialog.rememberObservation());

    // Both, by hand, with the robin: species, coordinates and the link
    // ticked; the place the second has kept.
    for (int r = 0; r < list->count(); ++r)
        if (list->item(r)->toolTip().contains(QStringLiteral("Scarlet Robin")))
            list->setCurrentRow(r);
    photoList->selectAll();
    dialog.pairSelectedWithCurrent();
    QCOMPARE(dialog.pairedCount(), 2);
    QCOMPARE(dialog.pairs().at(0)->id, 7);
    QCOMPARE(dialog.pairs().at(1)->id, 7);
    QVERIFY(dialog.applySpecies());
    QVERIFY(dialog.applyCoordinates());
    QVERIFY(dialog.rememberObservation());
    QVERIFY(!dialog.replaceExistingCoordinates());
    QCheckBox *replace = nullptr;
    QCheckBox *coordinates = nullptr;
    for (QCheckBox *box : dialog.findChildren<QCheckBox *>()) {
        if (box->text().startsWith(QStringLiteral("Also replace")))
            replace = box;
        if (box->text().startsWith(QStringLiteral("Coordinates")))
            coordinates = box;
    }
    QVERIFY(replace && coordinates);
    QCOMPARE(replace->text(), QStringLiteral("Also replace those already on 1 photo(s)"));

    // Renaming: off until asked, then with the name chosen.
    QVERIFY(!dialog.renameFiles());
    QCheckBox *rename = nullptr;
    for (QCheckBox *box : dialog.findChildren<QCheckBox *>())
        if (box->text().startsWith(QStringLiteral("Also rename")))
            rename = box;
    QVERIFY(rename && rename->isEnabled());
    rename->setChecked(true);
    QVERIFY(dialog.renameFiles());
    QVERIFY(!dialog.renameWithCommonName());   // as preferred
    const taxonomy::Observation robin = *dialog.pairs().at(0);
    QCOMPARE(dialog.renameName(robin), QStringLiteral("Petroica boodang"));
    QRadioButton *common = nullptr;
    for (QRadioButton *b : dialog.findChildren<QRadioButton *>())
        if (b->text().startsWith(QStringLiteral("Common")))
            common = b;
    QVERIFY(common && common->isEnabled());
    common->setChecked(true);
    QCOMPARE(dialog.renameName(robin), QStringLiteral("Scarlet Robin"));
    bool example = false;
    for (QLabel *label : dialog.findChildren<QLabel *>())
        example = example || label->text().endsWith(QStringLiteral("→ Scarlet Robin - Anakie 10-1-2025 (1).JPG"));
    QVERIFY(example);
    if (qEnvironmentVariableIsSet("SHOT_OUT")) {
        dialog.show();
        QTest::qWait(300);
        dialog.grab().save(qEnvironmentVariable("SHOT_OUT"));
    }
    // Not without the species.
    for (QCheckBox *box : dialog.findChildren<QCheckBox *>())
        if (box->text().startsWith(QStringLiteral("Species")))
            box->setChecked(false);
    QVERIFY(!dialog.renameFiles());
    QVERIFY(!rename->isEnabled());
    replace->setChecked(true);
    QVERIFY(dialog.replaceExistingCoordinates());
    coordinates->setChecked(false);
    QVERIFY(!dialog.applyCoordinates());
    QVERIFY(!dialog.replaceExistingCoordinates());
}

namespace {

QDateTime at(int day, int hour, int minute)
{
    return QDateTime(QDate(2020, 6, day), QTime(hour, minute), QTimeZone::utc());
}

taxonomy::Observation timed(qint64 id, const QDateTime &when)
{
    taxonomy::Observation o = obs(id, 1, when.date().toString(Qt::ISODate));
    o.timeObserved = when;
    return o;
}

} // namespace

void TestInatObservationMatch::windowNarrowsByTime()
{
    using D = InatObservationMatchDialog;
    const QList<taxonomy::Observation> all = {
        timed(1, at(14, 10, 25)),                       // 5 minutes after the photo
        timed(2, at(14, 11, 30)),                       // 70 minutes after
        timed(3, at(14, 16, 0)),                        // that afternoon
        timed(4, at(15, 9, 0)),                         // the next day
        obs(5, 1, QStringLiteral("2020-06-14")),        // the day, but no time
    };
    const QList<QDateTime> photos = {at(14, 10, 20)};
    int noTime = 0;
    QCOMPARE(ids(D::withinWindow(all, photos, {}, D::Minutes, &noTime)), (QList<qint64>{1}));
    QCOMPARE(noTime, 1);
    QCOMPARE(ids(D::withinWindow(all, photos, {}, D::Hours)), (QList<qint64>{1, 2}));
    QCOMPARE(ids(D::withinWindow(all, photos, {}, D::Days)), (QList<qint64>{1, 2, 3, 4, 5}));
    // A photo with only a date matches on it, whatever the window.
    QCOMPARE(ids(D::withinWindow(all, {}, {QDate(2020, 6, 15)}, D::Minutes)), (QList<qint64>{4}));
    // Nearest in time first.
    QCOMPARE(ids(D::rankCandidates(D::withinWindow(all, photos, {}, D::Days), 0, QDate(2020, 6, 14), photos)),
             (QList<qint64>{1, 2, 3, 5, 4}));
}

void TestInatObservationMatch::dialogWindowsSwitchWithoutSearchingAgain()
{
    auto transport = std::make_unique<FakeTransport>();
    transport->responder = [](const Transport::Request &, int) {
        return FakeTransport::ok(QByteArrayLiteral(
            R"({"total_results": 3, "results": [
                {"id": 1, "observed_on": "2020-06-14", "time_observed_at": "2020-06-14T10:25:00+10:00", "photos": []},
                {"id": 2, "observed_on": "2020-06-14", "time_observed_at": "2020-06-14T11:30:00+10:00", "photos": []},
                {"id": 3, "observed_on": "2020-06-14", "photos": []}
            ]})"));
    };
    FakeTransport *fake = transport.get();
    HttpClient http(std::move(transport), nullptr);
    http.setMinRequestIntervalMs(0);
    INatClient inat(http);
    inat.setBaseUrl(QStringLiteral("https://api.test/v1"));
    QTemporaryDir cacheDir;
    PhotoCache photos(cacheDir.path(), QByteArrayLiteral("test"));

    InatObservationMatchDialog::Selection sel;
    sel.photos = 1;
    sel.from = sel.to = QDate(2020, 6, 14);
    sel.times = {at(14, 10, 20)};
    InatObservationMatchDialog dialog(inat, photos, QStringLiteral("someone"), sel);
    auto *list = dialog.findChild<QListWidget *>(QStringLiteral("matchObservations"));
    QTRY_COMPARE(list->count(), 1);   // within 10 minutes, by default
    QCOMPARE(dialog.window(), InatObservationMatchDialog::Minutes);
    QStringList labels;
    QList<QRadioButton *> windows;
    for (QRadioButton *b : dialog.findChildren<QRadioButton *>()) {
        if (b->text().contains(QLatin1Char('('))
            && (b->text().contains(QStringLiteral("minutes")) || b->text().contains(QStringLiteral("hours"))
                || b->text().contains(QStringLiteral("day")))) {
            labels << b->text();
            windows << b;
        }
    }
    QCOMPARE(labels, (QStringList{QStringLiteral("10 minutes (1)"), QStringLiteral("2 hours (2)"),
                                  QStringLiteral("A day either side (3)")}));
    windows.at(2)->setChecked(true);
    QCOMPARE(list->count(), 3);
    QCOMPARE(dialog.window(), InatObservationMatchDialog::Days);
    windows.at(1)->setChecked(true);
    QCOMPARE(list->count(), 2);
    QCOMPARE(fake->received.size(), 1);   // filtered here, not searched again
    // The name choice's buttons are a group of their own.
    for (QRadioButton *b : dialog.findChildren<QRadioButton *>())
        if (b->text().startsWith(QStringLiteral("Common")) || b->text().startsWith(QStringLiteral("Scientific")))
            b->setChecked(true);
    QVERIFY(windows.at(1)->isChecked());
}

namespace {

using Photo = InatObservationMatchDialog::Selection::Photo;

Photo photoAt(const QDateTime &taken, qint64 taxon = 0)
{
    Photo p;
    p.taken = taken;
    p.taxonInatId = taxon;
    return p;
}

taxonomy::Observation timedOf(qint64 id, qint64 taxon, const QDateTime &when, double lat = 0, double lon = 0)
{
    taxonomy::Observation o = timed(id, when);
    o.taxonInatId = taxon;
    if (lat != 0) {
        o.latitude = lat;
        o.longitude = lon;
    }
    return o;
}

QDateTime secs(int hour, int minute, int second)
{
    return QDateTime(QDate(2020, 6, 14), QTime(hour, minute, second), QTimeZone::utc());
}

} // namespace

void TestInatObservationMatch::pairsEachPhotoWithItsNearestObservation()
{
    using D = InatObservationMatchDialog;
    const QList<taxonomy::Observation> obs = {
        timedOf(1, 100, secs(10, 21, 0)),
        timedOf(2, 200, secs(10, 40, 0), -37.000, 144.000),
        timedOf(3, 300, secs(10, 40, 30), -37.100, 144.000),   // 11 km south of 2
    };
    // Nearest in time.
    QCOMPARE(D::pairPhotos({photoAt(secs(10, 20, 0)), photoAt(secs(10, 39, 0))}, obs.mid(0, 2), D::Minutes),
             (QList<qint64>{1, 2}));
    // Observations seconds apart can't be told apart by time alone.
    QCOMPARE(D::pairPhotos({photoAt(secs(10, 39, 0))}, obs, D::Minutes), QList<qint64>{0});
    // Two within a minute of each other: no telling...
    const Photo between = photoAt(secs(10, 40, 15));
    QCOMPARE(D::pairPhotos({between}, obs, D::Minutes), QList<qint64>{0});
    // ...unless the photo's species says...
    QCOMPARE(D::pairPhotos({photoAt(secs(10, 40, 15), 300)}, obs, D::Minutes), QList<qint64>{3});
    // ...or its place: it was taken by 3.
    Photo placed = between;
    placed.latitude = -37.099;
    placed.longitude = 144.0;
    QCOMPARE(D::pairPhotos({placed}, obs, D::Minutes), QList<qint64>{3});
    // Its own species beats a nearer time, within the window.
    QCOMPARE(D::pairPhotos({photoAt(secs(10, 30, 0), 100)}, obs, D::Minutes), QList<qint64>{1});
    // Nothing near enough: the window decides.
    const QList<taxonomy::Observation> one = {timedOf(1, 100, secs(10, 21, 0))};
    QCOMPARE(D::pairPhotos({photoAt(secs(10, 45, 0))}, one, D::Minutes), QList<qint64>{0});
    QCOMPARE(D::pairPhotos({photoAt(secs(10, 45, 0))}, one, D::Hours), QList<qint64>{1});
    // A photo with only its date: the one observation that day, but not one of two.
    Photo dated;
    dated.date = QDate(2020, 6, 14);
    QCOMPARE(D::pairPhotos({dated}, one, D::Minutes), QList<qint64>{1});
    QCOMPARE(D::pairPhotos({dated}, obs, D::Minutes), QList<qint64>{0});
}

void TestInatObservationMatch::datesSearchedInRuns()
{
    using D = InatObservationMatchDialog;
    const auto runs = D::dateRuns({QDate(2025, 3, 4), QDate(2025, 3, 1), QDate(2025, 9, 10), QDate(2025, 3, 2),
                                   QDate(2025, 3, 1), QDate()});
    QCOMPARE(runs.size(), 2);
    QCOMPARE(runs.at(0).first, QDate(2025, 3, 1));
    QCOMPARE(runs.at(0).second, QDate(2025, 3, 4));
    QCOMPARE(runs.at(1).first, QDate(2025, 9, 10));
    QCOMPARE(runs.at(1).second, QDate(2025, 9, 10));
}

void TestInatObservationMatch::dialogPairsAutomaticallyAndByHand()
{
    // Both runs of days get the same answer: each observation once.
    auto transport = std::make_unique<FakeTransport>();
    transport->responder = [](const Transport::Request &, int) {
        return FakeTransport::ok(QByteArrayLiteral(
            R"({"total_results": 2, "results": [
                {"id": 1, "observed_on": "2025-03-01", "time_observed_at": "2025-03-01T10:02:00+10:00",
                 "taxon": {"id": 900, "name": "Petroica boodang", "preferred_common_name": "Scarlet Robin"},
                 "geojson": {"type": "Point", "coordinates": [144.9, -37.8]}, "photos": []},
                {"id": 2, "observed_on": "2025-09-10", "time_observed_at": "2025-09-10T08:00:00+10:00",
                 "taxon": {"id": 901, "name": "Petroica rosea", "preferred_common_name": "Rose Robin"},
                 "photos": []}
            ]})"));
    };
    FakeTransport *fake = transport.get();
    HttpClient http(std::move(transport), nullptr);
    http.setMinRequestIntervalMs(0);
    INatClient inat(http);
    inat.setBaseUrl(QStringLiteral("https://api.test/v1"));
    QTemporaryDir cacheDir;
    PhotoCache photos(cacheDir.path(), QByteArrayLiteral("test"));

    InatObservationMatchDialog::Selection sel;
    sel.photos = 2;
    sel.from = QDate(2025, 3, 1);
    sel.to = QDate(2025, 9, 10);
    Photo march = photoAt(QDateTime(QDate(2025, 3, 1), QTime(10, 0), QTimeZone::utc()));
    march.captureId = 11;
    march.label = QStringLiteral("march.jpg");
    Photo september = photoAt(QDateTime(QDate(2025, 9, 10), QTime(8, 3), QTimeZone::utc()));
    september.captureId = 12;
    september.label = QStringLiteral("september.jpg");
    sel.shown = {september, march};   // put in time order
    InatObservationMatchDialog dialog(inat, photos, QStringLiteral("someone"), sel);
    auto *list = dialog.findChild<QListWidget *>(QStringLiteral("matchObservations"));
    auto *photoList = dialog.findChild<QListWidget *>(QStringLiteral("matchPhotos"));
    QTRY_COMPARE(list->count(), 2);

    // Two small searches, not one from March to September.
    QCOMPARE(fake->received.size(), 2);
    QVERIFY(fake->received.at(0).url.toString().contains(QStringLiteral("d1=2025-02-28")));
    QVERIFY(fake->received.at(0).url.toString().contains(QStringLiteral("d2=2025-03-02")));
    QVERIFY(fake->received.at(1).url.toString().contains(QStringLiteral("d1=2025-09-09")));
    QVERIFY(fake->received.at(1).url.toString().contains(QStringLiteral("d2=2025-09-11")));

    // Each paired with its own, automatically.
    QCOMPARE(dialog.photos().at(0).captureId, 11);
    QCOMPARE(dialog.pairs().at(0)->id, 1);
    QCOMPARE(dialog.pairs().at(1)->id, 2);
    QVERIFY(dialog.applySpecies());       // neither had a species
    QVERIFY(dialog.applyCoordinates());   // March's observation has a place
    QVERIFY(dialog.rememberObservation());
    QVERIFY(photoList->item(1)->text().contains(QStringLiteral("Rose Robin")));
    QVERIFY(list->item(0)->text().contains(QStringLiteral("1 photo(s)")));

    // By hand: March's photo with September's observation.
    photoList->clearSelection();
    photoList->item(0)->setSelected(true);
    list->setCurrentRow(1);
    QCOMPARE(list->item(1)->toolTip().contains(QStringLiteral("Rose Robin")), true);
    dialog.pairSelectedWithCurrent();
    QCOMPARE(dialog.pairs().at(0)->id, 2);
    QVERIFY(list->item(1)->text().contains(QStringLiteral("2 photo(s)")));
    // Only September's observation now, so no coordinates to give.
    QVERIFY(!dialog.applyCoordinates());

    // A wider window keeps the hand's pair, and searches no more.
    QRadioButton *hours = nullptr;
    for (QRadioButton *b : dialog.findChildren<QRadioButton *>())
        if (b->text().startsWith(QStringLiteral("2 hours")))
            hours = b;
    QVERIFY(hours);
    hours->setChecked(true);
    QCOMPARE(dialog.pairs().at(0)->id, 2);
    QCOMPARE(fake->received.size(), 2);

    // Unpaired by hand.
    photoList->clearSelection();
    photoList->item(1)->setSelected(true);
    dialog.unpairSelected();
    QVERIFY(!dialog.pairs().at(1).has_value());
    QCOMPARE(dialog.pairedCount(), 1);

    // And all back as they were.
    dialog.pairAutomatically();
    QCOMPARE(dialog.pairs().at(0)->id, 1);
    QCOMPARE(dialog.pairs().at(1)->id, 2);
}

QTEST_MAIN(TestInatObservationMatch)
#include "tst_inatobservationmatch.moc"
