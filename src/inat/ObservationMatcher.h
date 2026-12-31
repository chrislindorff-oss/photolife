#pragma once

#include "taxonomy/TaxonomyTypes.h"

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>

#include <optional>
#include <utility>

namespace pl::inat {

// Matching photos already in the library with the user's own iNaturalist
// observations: which observation each photo goes with, how sure that is, and
// what copying from it would change. Pure functions; the window that shows
// them is ui/InatObservationMatchDialog.

struct MatchPhoto
{
    QString path;          // its preview file
    QString contentHash;   // its thumbnail's key, when catalogued
    QString label;         // its file name
    QDateTime taken;       // when, if known (clock time, held as UTC so no zone rules apply)
    int captureId = 0;
    QDate date;            // the day, when the time isn't known
    qint64 taxonInatId = 0;   // its species now; 0 when none
    std::optional<double> latitude;
    std::optional<double> longitude;
    QString baseName;      // its file name without extension, for renaming
    QString nameText;      // ...and the name part of it, as scanned
    QString speciesName;   // its species now, as shown
    QList<qint64> taxonAncestorIds;   // that species' ancestors
    bool hasGps() const { return latitude && longitude; }
};

// How close in time an observation must be to be offered as a photo's own.
enum class MatchWindow { Minutes, Hours, Days };

namespace ObservationMatcher {

constexpr int kMinutes = 10;
constexpr int kHours = 2;
// Two observations this close in time to a photo are a tie, unless their
// species or their distance from it tells them apart.
constexpr int kTieSeconds = 60;
// Another species' observation this little further off makes a match doubtful.
constexpr int kDoubtSeconds = 120;

// What applies to all the photos at once.
struct Context
{
    qint64 clockOffset = 0;   // seconds added to every photo's time (a camera clock that was wrong)
    QDate rangeFrom, rangeTo; // the days a photo with no date at all may be from
    bool renaming = false;    // from Review: a different species is the point, not a doubt
};

// When the photo was taken, the clock allowed for.
QDateTime takenAt(const MatchPhoto &photo, const Context &context);
// The days it may have been taken on.
QList<QDate> photoDates(const MatchPhoto &photo, const Context &context);
QDate observedDate(const taxonomy::Observation &obs);

// The observation's time against the photo's.
struct TimeGap
{
    bool known = false;       // there's a date on both sides
    bool timed = false;       // ...and a time on both
    qint64 seconds = 0;       // the observation's time less the photo's; 0 in the same minute
                              // when iNaturalist has the time only to the minute
    int days = 0;             // the observation's date less the photo's
    bool sameMinute = false;
    QDateTime observed;       // the observation's time that was compared, when it has one
    bool entered = false;     // that's the time as entered, not iNaturalist's reading of it
    qint64 distance() const;  // seconds apart, for ordering; after the timed ones of that day when untimed
};
TimeGap gapBetween(const MatchPhoto &photo, const taxonomy::Observation &obs, const Context &context = {});
// "same minute", "6 min later", "1 h 6 min earlier", "same day", "next day".
QString gapText(const TimeGap &gap);
// The same, short and signed: "+6 min", "−1 h 6 min".
QString shortGapText(const TimeGap &gap);
// "6 min", "1 h 6 min", "2 days"; seconds under a minute.
QString durationText(qint64 seconds);
// ok, muted (near enough) or warn.
QString gapTone(const TimeGap &gap);

bool isWithin(const MatchPhoto &photo, const taxonomy::Observation &obs, MatchWindow window, const Context &context = {});
// The observations within `window` of any of the photos. `noTime` counts
// those left out only because iNaturalist has just their date.
QList<taxonomy::Observation> withinWindow(const QList<taxonomy::Observation> &all, const QList<MatchPhoto> &photos,
                                          MatchWindow window, const Context &context = {}, int *noTime = nullptr);

// Whether two taxa may be the same thing: equal, or one an ancestor of the other.
bool sameLineage(const MatchPhoto &photo, const taxonomy::Observation &obs);

struct Pairing
{
    qint64 observation = 0;   // 0: none in the window, or no telling which
    int tied = 0;             // how many were as near as each other, when that's why
};
// Each photo's observation: its own species first, then the nearest in time,
// then (for a tie) the nearest place when both have one.
QList<Pairing> pairPhotos(const QList<MatchPhoto> &photos, const QList<taxonomy::Observation> &candidates,
                          MatchWindow window, const Context &context = {});

enum class State { Matched, Check, Choose, NoMatch };
struct Verdict
{
    State state = State::NoMatch;
    QString reason;   // why it's to check, or to choose
};
// How sure an automatic pairing is (`obs` null: not paired).
Verdict classify(const MatchPhoto &photo, const taxonomy::Observation *obs, int tied,
                 const QList<taxonomy::Observation> &all, const Context &context = {});

// The `limit` observations nearest the photo in time, whatever the window,
// earliest first.
QList<taxonomy::Observation> nearby(const MatchPhoto &photo, const QList<taxonomy::Observation> &all,
                                    const Context &context = {}, int limit = 12);

// The days to search: the photos' dates in runs, each date within two days of
// the next, as [first, last] pairs.
QList<std::pair<QDate, QDate>> dateRuns(QList<QDate> dates);

// The seconds to add to the photos' times that would make most of them agree
// with their observations, when they clearly don't as they are: the camera's
// clock was wrong. nullopt when there's no good sign of that.
std::optional<qint64> suggestOffset(const QList<MatchPhoto> &photos, const QList<taxonomy::Observation> &all);

// What's copied from the observations.
struct CopyChoices
{
    bool species = false;
    bool location = false;
    bool replaceLocation = false;   // also on photos that have one
    bool rename = false;            // (with the species)
    bool commonName = true;         // ...with its common name where it has one
    bool link = false;
};
struct CopyLine
{
    enum What { Species, Location, FileName, Link } what = Species;
    QString now;
    QString after;       // empty: nothing changes
    QString why;         // ...because: "no change", "kept", "not copied"
};
// One photo, now and after.
QList<CopyLine> changesFor(const MatchPhoto &photo, const taxonomy::Observation &obs, const CopyChoices &choices);

bool hasCoordinates(const taxonomy::Observation &obs);
bool hasTaxon(const taxonomy::Observation &obs);
QString nameOf(const taxonomy::Observation &obs);           // common name, else scientific, else "Unknown"
QString renameName(const taxonomy::Observation &obs, bool commonName);

} // namespace ObservationMatcher
} // namespace pl::inat
