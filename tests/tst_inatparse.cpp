#include <QtTest>

#include <QJsonDocument>
#include <QJsonObject>

#include "inat/InatToken.h"
#include "net/INatParse.h"

using namespace pl::net::inat;

namespace {
QJsonObject obj(const char *json)
{
    return QJsonDocument::fromJson(json).object();
}
} // namespace

class TestINatParse : public QObject
{
    Q_OBJECT

private slots:
    void apiTokenFromCopiedText();
    void ancestrySplits();
    void taxonCoreFields();
    void taxonParentFromAncestryWhenNoParentId();
    void taxonAncestryFromAncestorIds();
    void taxonNamesSplitIntoSynonymsAndVernacular();
    void taxonDefaultPhoto();
    void inactiveTaxon();
    void placeWithBoundingBox();
    void placeWithNullAdminLevel();
    void observationCoreFieldsAndExplicitPhotoSizes();
    void observationDerivesOriginalFromSquareUrl();
    void observationWithNoCoordinatesLeavesLatLonUnset();
    void observationParsesPlaceGuess();
    void observationTimeIsTheLocalClock();
};

void TestINatParse::ancestrySplits()
{
    QCOMPARE(ancestryIds(QStringLiteral("48460/47126/47217")),
             (QList<qint64>{48460, 47126, 47217}));
    QVERIFY(ancestryIds(QString()).isEmpty());
}

void TestINatParse::taxonCoreFields()
{
    const auto t = parseTaxon(obj(R"({
        "id": 47217, "rank": "family", "rank_level": 30, "name": "Orchidaceae",
        "preferred_common_name": "Orchids", "parent_id": 47218,
        "ancestry": "48460/47126/211194/47125/47163/47218", "is_active": true
    })"));
    QCOMPARE(t.inatId, qint64(47217));
    QCOMPARE(t.rank, QStringLiteral("family"));
    QCOMPARE(t.rankLevel.value_or(-1), 30);
    QCOMPARE(t.name, QStringLiteral("Orchidaceae"));
    QCOMPARE(t.commonName, QStringLiteral("Orchids"));
    QCOMPARE(t.parentInatId.value_or(-1), qint64(47218));
    QVERIFY(t.vernacular.contains(QStringLiteral("Orchids")));
}

void TestINatParse::taxonParentFromAncestryWhenNoParentId()
{
    const auto t = parseTaxon(obj(R"({
        "id": 5, "rank": "genus", "name": "Diuris", "ancestry": "1/2/3"
    })"));
    QCOMPARE(t.parentInatId.value_or(-1), qint64(3));
}

void TestINatParse::taxonAncestryFromAncestorIds()
{
    // A reply with only ancestor_ids (the taxon itself last): the chain above it.
    const auto t = parseTaxon(obj("{\"id\": 58669, \"rank\": \"species\", \"name\": \"Leotia lubrica\","
                                  " \"ancestor_ids\": [48460, 47170, 58673, 58669]}"));
    QCOMPARE(t.ancestry, QStringLiteral("48460/47170/58673"));
    QCOMPARE(t.parentInatId.value_or(-1), qint64(58673));
    // Its own ancestry string wins when there is one.
    const auto u = parseTaxon(obj("{\"id\": 5, \"ancestry\": \"1/2\", \"ancestor_ids\": [1, 2, 3, 5]}"));
    QCOMPARE(u.ancestry, QStringLiteral("1/2"));
}

void TestINatParse::taxonNamesSplitIntoSynonymsAndVernacular()
{
    const auto t = parseTaxon(obj(R"({
        "id": 10, "rank": "species", "name": "Caladenia carnea",
        "names": [
            {"name": "Caladenia carnea", "lexicon": "scientific-names"},
            {"name": "Petalochilus carneus", "lexicon": "scientific-names"},
            {"name": "Pink Fingers", "lexicon": "english"},
            {"name": "Pink Lady Fingers", "lexicon": "English"},
            {"name": "Rosa Fingerorchidee", "lexicon": "German", "locale": "de"},
            {"name": "Pinkies", "lexicon": "Local names", "locale": "en"}
        ]
    })"));
    QCOMPARE(t.synonyms, QStringList{QStringLiteral("Petalochilus carneus")});
    QVERIFY(t.vernacular.contains(QStringLiteral("Pink Fingers")));
    QVERIFY(t.vernacular.contains(QStringLiteral("Pink Lady Fingers")));
    QVERIFY(t.vernacular.contains(QStringLiteral("Pinkies")));   // English by locale
    QVERIFY(!t.vernacular.contains(QStringLiteral("Rosa Fingerorchidee")));   // other languages left out
    QVERIFY(!t.synonyms.contains(QStringLiteral("Caladenia carnea")));
    QVERIFY(t.allNames);

    // Without a names list, it's only the preferred name.
    QVERIFY(!parseTaxon(obj(R"({"id": 11, "rank": "species", "name": "Diuris pardina",
                                "preferred_common_name": "Leopard Orchid"})")).allNames);
}

void TestINatParse::taxonDefaultPhoto()
{
    const auto t = parseTaxon(obj(R"json({
        "id": 10, "rank": "species", "name": "Caladenia carnea",
        "default_photo": {
            "square_url": "https://inat.example/photos/1/square.jpg",
            "medium_url": "https://inat.example/photos/1/medium.jpg",
            "attribution": "(c) someone, some rights reserved (CC BY-NC)"
        }
    })json"));
    QCOMPARE(t.photoUrl, QStringLiteral("https://inat.example/photos/1/medium.jpg"));
    QCOMPARE(t.photoAttribution,
             QStringLiteral("(c) someone, some rights reserved (CC BY-NC)"));

    // Falls back to a smaller size when medium_url is absent.
    const auto small = parseTaxon(obj(R"({
        "id": 11, "rank": "species", "name": "X",
        "default_photo": {"square_url": "https://inat.example/photos/2/square.jpg"}
    })"));
    QCOMPARE(small.photoUrl, QStringLiteral("https://inat.example/photos/2/square.jpg"));

    // No default_photo -> empty, not a crash.
    const auto none = parseTaxon(obj(R"({"id": 12, "rank": "species", "name": "Y"})"));
    QVERIFY(none.photoUrl.isEmpty());
}

void TestINatParse::inactiveTaxon()
{
    const auto t = parseTaxon(obj(R"({"id": 1, "rank": "species", "name": "X", "is_active": false})"));
    QVERIFY(!t.isActive);
}

void TestINatParse::placeWithBoundingBox()
{
    const auto p = parsePlace(obj(R"({
        "id": 6744, "name": "Victoria", "display_name": "Victoria, AU", "admin_level": 10,
        "ancestor_place_ids": [97393, 6744, 7830],
        "geometry_geojson": {"type": "MultiPolygon", "coordinates": [[[
            [141.0, -38.0], [149.0, -38.0], [145.0, -34.0], [141.0, -38.0]
        ]]]},
        "bounding_box_geojson": {"type": "Polygon", "coordinates": [[
            [140.9, -39.2], [140.9, -33.9], [150.0, -33.9], [150.0, -39.2], [140.9, -39.2]
        ]]}
    })"));
    QCOMPARE(p.inatId, qint64(6744));
    QCOMPARE(p.displayName, QStringLiteral("Victoria, AU"));
    QCOMPARE(p.adminLevel.value_or(-1), 10);
    QVERIFY(p.bboxSwLat.has_value());
    QCOMPARE(p.bboxSwLat.value(), -39.2);
    QCOMPARE(p.bboxNeLng.value(), 150.0);
    QCOMPARE(p.ancestorIds, (QList<qint64>{97393, 6744, 7830}));
    // The outline is kept whole, as compact JSON.
    QVERIFY(p.geometryGeoJson.startsWith(QStringLiteral("{\"coordinates\":[[[[141,-38]")));
    QVERIFY(p.geometryGeoJson.contains(QStringLiteral("\"type\":\"MultiPolygon\"")));
}

void TestINatParse::placeWithNullAdminLevel()
{
    const auto p = parsePlace(obj(R"({"id": 7, "name": "Gabo Island", "admin_level": null})"));
    QVERIFY(!p.adminLevel.has_value());
    QVERIFY(p.ancestorIds.isEmpty());
    QVERIFY(p.geometryGeoJson.isEmpty());
}

void TestINatParse::observationCoreFieldsAndExplicitPhotoSizes()
{
    const auto o = parseObservation(obj(R"({
        "id": 987654, "observed_on": "2025-11-02",
        "taxon": {"id": 60815, "name": "Anas superciliosa", "rank": "species",
                  "preferred_common_name": "Pacific Black Duck"},
        "geojson": {"type": "Point", "coordinates": [144.9631, -37.8136]},
        "photos": [
            {"id": 1, "square_url": "https://x/1/square.jpg",
             "medium_url": "https://x/1/medium.jpg"}
        ]
    })"));
    QCOMPARE(o.id, qint64(987654));
    QCOMPARE(o.observedOn, QStringLiteral("2025-11-02"));
    QCOMPARE(o.taxonInatId, qint64(60815));
    QCOMPARE(o.taxonName, QStringLiteral("Anas superciliosa"));
    QCOMPARE(o.taxonCommonName, QStringLiteral("Pacific Black Duck"));
    QCOMPARE(o.taxonRank, QStringLiteral("species"));
    QVERIFY(o.longitude.has_value());
    QCOMPARE(o.longitude.value(), 144.9631);
    QCOMPARE(o.latitude.value(), -37.8136);
    QCOMPARE(o.photos.size(), 1);
    QCOMPARE(o.photos.first().id, qint64(1));
    QCOMPARE(o.photos.first().previewUrl, QStringLiteral("https://x/1/medium.jpg"));
    QCOMPARE(o.photos.first().downloadUrl, QStringLiteral("https://x/1/medium.jpg"));
}

void TestINatParse::observationDerivesOriginalFromSquareUrl()
{
    const auto o = parseObservation(obj(R"({
        "id": 1, "taxon": {"id": 2},
        "photos": [{"id": 5, "url": "https://x/5/square.jpg"}]
    })"));
    QCOMPARE(o.photos.size(), 1);
    // No explicit sized fields at all -> preview is derived up to "small",
    // download up to "original".
    QCOMPARE(o.photos.first().previewUrl, QStringLiteral("https://x/5/small.jpg"));
    QCOMPARE(o.photos.first().downloadUrl, QStringLiteral("https://x/5/original.jpg"));
}

void TestINatParse::observationWithNoCoordinatesLeavesLatLonUnset()
{
    const auto o = parseObservation(obj(R"({"id": 1, "taxon": {"id": 2}})"));
    QVERIFY(!o.latitude.has_value());
    QVERIFY(!o.longitude.has_value());
    QVERIFY(o.photos.isEmpty());
    QVERIFY(!o.locationObscured);
    QVERIFY(parseObservation(obj(R"({"id": 1, "taxon": {"id": 2}, "obscured": true})")).locationObscured);
}

void TestINatParse::observationParsesPlaceGuess()
{
    const auto withPlace = parseObservation(obj(
        R"({"id": 1, "taxon": {"id": 2}, "place_guess": "Fitzroy Gardens, Melbourne, VIC"})"));
    QCOMPARE(withPlace.placeGuess, QStringLiteral("Fitzroy Gardens, Melbourne, VIC"));

    const auto withoutPlace = parseObservation(obj(R"({"id": 1, "taxon": {"id": 2}})"));
    QVERIFY(withoutPlace.placeGuess.isEmpty());
}

void TestINatParse::observationTimeIsTheLocalClock()
{
    // As the clock read where it was seen: the +10:00 isn't applied.
    const auto timed = parseObservation(obj(
        R"({"id": 1, "observed_on": "2020-06-14", "time_observed_at": "2020-06-14T10:23:51+10:00"})"));
    QCOMPARE(timed.timeObserved.date(), QDate(2020, 6, 14));
    QCOMPARE(timed.timeObserved.time(), QTime(10, 23, 51));

    const auto dateOnly = parseObservation(obj(R"({"id": 1, "observed_on": "2020-06-14", "time_observed_at": null})"));
    QVERIFY(!dateOnly.timeObserved.isValid());
}

// What Get Token takes from the clipboard: the token page's JSON or the bare
// token, and when it expires.
void TestINatParse::apiTokenFromCopiedText()
{
    const QString jwt = QStringLiteral(
        "eyJhbGciOiJIUzUxMiJ9.eyJ1c2VyX2lkIjoxMjM0LCJleHAiOjE3OTM2MDY0MDB9.c2lnbmF0dXJl");
    QCOMPARE(pl::inat::extractApiToken(QStringLiteral("{\"api_token\":\"%1\"}\n").arg(jwt)), jwt);
    QCOMPARE(pl::inat::extractApiToken(QStringLiteral("  %1 ").arg(jwt)), jwt);
    // Firefox's JSON viewer, Ctrl+A then Ctrl+C: the key, a tab, the token in quotes.
    QCOMPARE(pl::inat::extractApiToken(QStringLiteral("api_token\t\"%1\"").arg(jwt)), jwt);
    // ...and its Raw Data view, pretty-printed.
    QCOMPARE(pl::inat::extractApiToken(QStringLiteral("{\n  \"api_token\": \"%1\"\n}").arg(jwt)), jwt);
    QCOMPARE(pl::inat::extractApiToken(QStringLiteral("Scarlet Robin")), QString());
    QCOMPARE(pl::inat::extractApiToken(QStringLiteral("{\"api_token\":\"nope\"}")), QString());
    QCOMPARE(pl::inat::extractApiToken(QStringLiteral("eyJ.eyJ.x and more")), QString());

    const auto expiry = pl::inat::apiTokenExpiry(jwt);
    QVERIFY(expiry);
    QCOMPARE(expiry->toSecsSinceEpoch(), qint64(1793606400));
    QVERIFY(!pl::inat::apiTokenExpiry(QStringLiteral("not-a-jwt")));
}

QTEST_APPLESS_MAIN(TestINatParse)
#include "tst_inatparse.moc"
