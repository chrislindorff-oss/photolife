#pragma once

#include "net/INatClient.h"
#include "taxonomy/TaxonomyTypes.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QSet>
#include <QString>

#include <optional>

namespace pl::net {
class INatClient;
}

namespace pl::inat {

// A library photo that may be one of an observation's photos, and why
// (LibraryPresence::matchesFor()).
struct LibraryMatch
{
    // Best first.
    enum Kind {
        Linked,        // linked to the observation already, but to no one photo of it
        SameMinute,    // whatever it's named, and wherever
        SameSighting,  // the same or a related species, close in time and place
    };
    int captureId = 0;
    Kind kind = SameSighting;
    QString name;        // its species, else the name in its file name; may be empty
    QString fileName;    // without extension
    QDate date;
    QDateTime taken;     // invalid when only the day is known
    QDateTime observed;  // the observation's time it was compared with, if it has one
    QString reasons;     // "same minute, yours is named Diuris pardina, 40 m apart"
    bool operator==(const LibraryMatch &o) const
    {
        return captureId == o.captureId && kind == o.kind && name == o.name && reasons == o.reasons;
    }
};

// One of the user's iNaturalist observations, with how it compares with the
// library and the reference trees: all of that is filled in by
// LibraryPresence::annotate(), and is false until then. Never hidden, only
// flagged -- see LibraryPresence's class comment for why.
struct Candidate
{
    taxonomy::Observation observation;
    // Library photos each of its photos may be, by photo id, best first;
    // none for a photo known to be in the library.
    QHash<qint64, QList<LibraryMatch>> matches;
    bool maybeInLibrary(qint64 photoId) const { return !matches.value(photoId).isEmpty(); }

    // Photo ids (observation.photos[].id) among this observation's photos
    // that exactly match a capture.inat_photo_id already in the library --
    // i.e. this specific photo was downloaded before (or the user said it's
    // the same photo), not just "looks like" one that was. Per-photo rather than a single bool: a user can select
    // individual photos from an observation, so some of its photos may be
    // downloaded already while others aren't.
    QSet<qint64> alreadyDownloadedPhotoIds;

    bool presenceChecked = false;
    bool inAnyTree = false;
    bool inLibrary = false;
};

// Searches one iNaturalist user's observations for every taxon in a
// reference tree project -- and, when the tree has a locality, confined to
// that place too, so a species that also occurs elsewhere doesn't pull in
// observations outside the tree's actual scope. It only fetches: comparing
// them with the library is LibraryPresence's.
//
// One HTTP page per batch of taxa (batches of 30, the same conservative size
// ReferencePhotoFetcher already uses for a taxon-id list, until a higher safe
// limit for this endpoint is confirmed against the live API), paced by the
// shared, rate-limited HttpClient underneath INatClient.
//
// Drive it from the thread that owns the INatClient.
class InatObservationFetcher : public QObject
{
    Q_OBJECT

public:
    static constexpr int kBatchSize = 30;   // taxa asked about at a time

    explicit InatObservationFetcher(net::INatClient &inat, QObject *parent = nullptr);

    // `placeId` restricts the search to that iNaturalist place (0 = worldwide)
    // -- normally the active reference tree's own locality, so results match
    // both its taxa and its geographic scope, not just the species list.
    void start(const QString &userLogin, const QList<qint64> &taxonIds, const net::PlaceFilter &places = {});

    // Every one of the user's observations with photos (optionally within
    // `placeId`, and/or at or below taxon `taxonId`), not limited to any
    // reference tree's taxa. progress() then reports observations fetched so
    // far against the API's total.
    void startAll(const QString &userLogin, const net::PlaceFilter &places = {}, qint64 taxonId = 0);
    void cancel() { m_cancelled = true; }
    bool isRunning() const { return m_running; }

signals:
    // `done`/`total` count taxon batches; `found` is the running number of
    // observations seen so far. Emitted once per HTTP page, not just once per
    // completed batch -- a single batch can span many pages (a prolific
    // observer, or a broad taxon), and `found` is what keeps the UI visibly
    // alive while `done` sits unchanged through all of them.
    void progress(int done, int total, int found);
    void finished(bool ok, const QString &error, QList<Candidate> candidates);

private:
    void fetchNextBatch();
    void fetchPage();
    void fetchAllPage();
    void begin(const QString &userLogin, const net::PlaceFilter &places);
    bool checkCancelled();
    void fail(const QString &error);
    void succeed();

    net::INatClient &m_inat;
    bool m_running = false;
    bool m_cancelled = false;
    QString m_userLogin;
    net::PlaceFilter m_places;
    qint64 m_allTaxonId = 0;   // startAll()'s taxon limit (0 = none)
    QList<QList<qint64>> m_batches;
    int m_batchIndex = 0;
    int m_page = 1;
    int m_batchFetchedCount = 0;   // results seen so far for the current batch, across pages
    qint64 m_idAbove = 0;          // startAll(): keyset cursor
    int m_allTotal = 0;            // startAll(): the API's total, from the first page

    QList<Candidate> m_candidates;

};

} // namespace pl::inat

Q_DECLARE_METATYPE(pl::inat::Candidate)
