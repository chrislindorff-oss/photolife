#pragma once

#include "inat/InatObservationFetcher.h"

#include <QDate>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

#include <optional>

namespace pl::inat {

// Compares iNaturalist observations with the library and the reference trees,
// for Download My Observations' labels.
//
// The photo: it's in the library when a capture has its iNaturalist photo
// id. Otherwise it may be, when a capture not known to be some other photo
//  - is linked to its observation, or
//  - was taken in the same minute, whatever it's named (iNaturalist's
//    identification may have changed, or the capture has none), or
//  - is of the same or a related taxon (a species and its subspecies or
//    varieties, two of those, or its genus), within 12 hours (a day either
//    side, without times), and within a kilometre where both have a place.
// That can only be a guess, so it's flagged, never hidden, and the user says
// Same Photo or Different.
//
// The species: it's in the library when either
//  - some capture's top match (auto or confirmed) is this taxon or one below
//    it (a subspecies/variety photo counts for its species; a species photo
//    counts for its genus), or
//  - a capture with no such match has a filename naming it exactly, by
//    scientific or common name -- photos Match Library hasn't resolved yet, or
//  - one of the observations' photos of it is in the library (annotate()).
// It's in a tree when the taxon itself is a member of at least one project.
//
// Snapshot semantics: load() reads the catalogue once; call it again (or make
// a new instance) to pick up later changes. Read-only; runs on the caller's
// thread.
class LibraryPresence
{
public:
    explicit LibraryPresence(QString connectionName);

    // False when the catalogue couldn't be read: nothing it says then counts.
    bool load();

    bool inAnyTree(qint64 taxonInatId) const;
    bool inLibrary(qint64 taxonInatId, const QString &name, const QString &commonName) const;

    // Whether the library has photos of the observation's species: as
    // inLibrary(), and one of the species (or another subspecies of it)
    // counts for a subspecies.
    bool hasSpecies(const taxonomy::Observation &obs) const;
    // The library photos this photo of the observation may be, best first
    // (at most `most`).
    static constexpr int kMaxMatches = 12;
    QList<LibraryMatch> matchesFor(const taxonomy::Observation &obs, qint64 photoId, int most = kMaxMatches) const;
    // Which of the observation's photos are in the library themselves.
    QSet<qint64> downloadedPhotoIds(const taxonomy::Observation &obs) const;

    // load() plus filling everything a candidate says about the library and
    // the trees. False, with the candidates as they were, when it couldn't.
    static bool annotate(const QString &connectionName, QList<Candidate> &candidates);

    // --- the user's answers ---
    // Same Photo: the capture is this iNaturalist photo, as if it had been
    // downloaded. `before` is what undoSame() puts back. False (and nothing
    // changed) when it couldn't, say because it's another photo already.
    struct LinkBefore
    {
        int captureId = 0;
        std::optional<qint64> observationId;
        std::optional<qint64> photoId;
    };
    static bool markSame(const QString &connectionName, qint64 observationId, qint64 photoId, int captureId,
                         LinkBefore *before = nullptr);
    static bool undoSame(const QString &connectionName, const LinkBefore &before);
    // Different: none of these is this photo; remembered.
    static bool markDifferent(const QString &connectionName, qint64 photoId, const QList<int> &captureIds);
    static bool undoDifferent(const QString &connectionName, qint64 photoId, const QList<int> &captureIds);

    // A capture's preview file, and its thumbnail's key.
    struct File
    {
        QString path;
        QString hash;
    };
    static File fileOf(const QString &connectionName, int captureId);

private:
    // A dated capture, or one linked to an observation.
    struct Record
    {
        int captureId = 0;
        QDate date;
        QDateTime taken;
        qint64 minute = -1;   // `taken`, in minutes since 1970            // clock time, held as UTC
        std::optional<double> latitude;
        std::optional<double> longitude;
        qint64 taxonId = 0;         // its top match (rejected ones aside)
        QString name;               // that taxon's, else the file's
        QString fileName;
        qint64 observationId = 0;   // linked to
        mutable std::optional<QString> listName;   // foldListName(name), once asked for
    };
    // Where a taxon sits, as far as telling relatives goes.
    struct Place
    {
        qint64 speciesId = 0;   // itself, or the species it's a subspecies of; 0 above species
        QSet<qint64> toGenus;   // itself and what's above it, up to its genus; empty above that
    };
    static constexpr double kRadiusKm = 1.0;
    static constexpr double kObscuredKm = 35.0;   // iNaturalist's 0.2 degree cell, corner to corner
    static constexpr qint64 kWindowSeconds = 12 * 3600;

    enum class Relation { None, Related, Same };
    Relation relationTo(const Record &record, const taxonomy::Observation &obs, const QSet<qint64> &obsAncestors,
                        const QString &obsName, const QString &obsCommonName) const;
    Place placeOf(qint64 taxonId) const;

    QString m_connectionName;
    QSet<qint64> m_treeTaxa;
    QSet<qint64> m_coveredTaxa;        // matched taxa and all their ancestors
    QSet<QString> m_unmatchedNames;    // folded name_text of captures with no match
    QSet<qint64> m_matchedSpecies;     // species matched taxa are, or are subspecies of
    QHash<qint64, qint64> m_parentOf;
    QHash<qint64, QString> m_rankOf;
    mutable QHash<qint64, Place> m_places;
    QList<Record> m_records;
    QHash<QDate, QList<int>> m_byDay;                // into m_records
    QHash<qint64, QList<int>> m_byObservation;       // ...those linked, by observation
    QHash<qint64, QSet<int>> m_different;            // photo id -> captures it isn't
    QSet<qint64> m_downloadedPhotoIds;                  // capture.inat_photo_id
};

// What annotated candidates add up to. A photo known to be in the library
// isn't also counted as "may be", so the three make up all the photos.
struct PresenceSummary
{
    QSet<qint64> inLibrary;      // photo ids
    QSet<qint64> maybeInLibrary;
    QSet<qint64> notInLibrary;
    QSet<qint64> taxa;           // identified ones, by iNaturalist id
    QSet<qint64> newTaxa;        // no photos of them in the library
    QSet<qint64> noTreeTaxa;     // in no reference tree
};
PresenceSummary summarise(const QList<Candidate> &candidates);

// What's different between two checks of the same observations.
struct PresenceChanges
{
    int nowInLibrary = 0;        // photos
    int nowMaybe = 0;
    int nowNotInLibrary = 0;
    int noLongerMaybe = 0;       // ...that only looked like ones there
    int noLongerNew = 0;         // species
    int newAgain = 0;
    int nowInTree = 0;
    int nowInNoTree = 0;
    bool any() const
    {
        return nowInLibrary || nowMaybe || nowNotInLibrary || noLongerMaybe || noLongerNew || newAgain || nowInTree || nowInNoTree;
    }
};
PresenceChanges changesBetween(const PresenceSummary &before, const PresenceSummary &after);

} // namespace pl::inat
