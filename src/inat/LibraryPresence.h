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
// The photo: it's in the library when a capture has its iNaturalist photo id.
// Otherwise its observation may be, when a capture of the same taxon was
// taken within a day of it (and within a kilometre, where both have a
// location) -- photos catalogued some other way have no link to iNaturalist,
// so that can only be a guess, and is flagged, never hidden: the user makes
// the final call.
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

    // A photo in the library looks like this observation's.
    bool looksLikeDuplicate(const taxonomy::Observation &obs) const;
    // Which of the observation's photos are in the library themselves.
    QSet<qint64> downloadedPhotoIds(const taxonomy::Observation &obs) const;

    // load() plus filling everything a candidate says about the library and
    // the trees. False, with the candidates as they were, when it couldn't.
    static bool annotate(const QString &connectionName, QList<Candidate> &candidates);

private:
    struct LocalRecord
    {
        QDate date;
        std::optional<double> latitude;
        std::optional<double> longitude;
    };
    static constexpr double kDuplicateRadiusKm = 1.0;

    QString m_connectionName;
    QSet<qint64> m_treeTaxa;
    QSet<qint64> m_coveredTaxa;        // matched taxa and all their ancestors
    QSet<QString> m_unmatchedNames;    // folded name_text of captures with no match
    QHash<qint64, QList<LocalRecord>> m_localRecords;   // dated captures, by taxon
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
    int noLongerNew = 0;         // species
    int newAgain = 0;
    int nowInTree = 0;
    int nowInNoTree = 0;
    bool any() const
    {
        return nowInLibrary || nowMaybe || nowNotInLibrary || noLongerNew || newAgain || nowInTree || nowInNoTree;
    }
};
PresenceChanges changesBetween(const PresenceSummary &before, const PresenceSummary &after);

} // namespace pl::inat
