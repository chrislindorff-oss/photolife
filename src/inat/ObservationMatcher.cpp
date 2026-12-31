#include "inat/ObservationMatcher.h"

#include "geo/Distance.h"
#include "scan/CaptureRenamer.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <limits>

namespace pl::inat::ObservationMatcher {

namespace {

QString tr(const char *text, int n = -1)
{
    return QCoreApplication::translate("pl::inat::ObservationMatcher", text, nullptr, n);
}

constexpr qint64 kDay = 86400;
constexpr qint64 kFar = 1LL << 40;
constexpr int kOffsetTolerance = 2;          // minutes the photos may differ by and still agree
constexpr int kMaxOffset = 14 * 60;          // minutes
constexpr int kMinOffset = 5;

qint64 windowSeconds(MatchWindow window)
{
    return window == MatchWindow::Minutes ? kMinutes * 60LL : kHours * 3600LL;
}

// The times an observation may have been made at: as iNaturalist reads it,
// and as it was entered.
QList<QDateTime> timesOf(const taxonomy::Observation &obs)
{
    QList<QDateTime> out;
    for (const QDateTime &t : {obs.timeObserved, obs.timeEntered})
        if (t.isValid() && !out.contains(t))
            out << t;
    return out;
}

bool inSameMinute(const QDateTime &a, const QDateTime &b)
{
    return a.date() == b.date() && a.time().hour() == b.time().hour() && a.time().minute() == b.time().minute();
}

} // namespace

bool hasCoordinates(const taxonomy::Observation &obs)
{
    return obs.latitude && obs.longitude;
}

bool hasTaxon(const taxonomy::Observation &obs)
{
    return obs.taxonInatId > 0 && !obs.taxonName.isEmpty();
}

QString nameOf(const taxonomy::Observation &obs)
{
    return !obs.taxonCommonName.isEmpty() ? obs.taxonCommonName
           : !obs.taxonName.isEmpty()     ? obs.taxonName
                                          : tr("Unknown");
}

QString renameName(const taxonomy::Observation &obs, bool commonName)
{
    return commonName && !obs.taxonCommonName.isEmpty() ? obs.taxonCommonName : obs.taxonName;
}

// --- times -------------------------------------------------------------------

QDateTime takenAt(const MatchPhoto &photo, const Context &context)
{
    return photo.taken.isValid() ? photo.taken.addSecs(context.clockOffset) : QDateTime();
}

QList<QDate> photoDates(const MatchPhoto &photo, const Context &context)
{
    if (photo.taken.isValid())
        return {takenAt(photo, context).date()};
    if (photo.date.isValid())
        return {photo.date};
    QList<QDate> out;
    for (QDate d = context.rangeFrom; d.isValid() && context.rangeTo.isValid() && d <= context.rangeTo && out.size() < 62;
         d = d.addDays(1))
        out << d;
    return out;
}

QDate observedDate(const taxonomy::Observation &obs)
{
    return obs.timeObserved.isValid() ? obs.timeObserved.date() : QDate::fromString(obs.observedOn, Qt::ISODate);
}

qint64 TimeGap::distance() const
{
    return !known ? kFar : timed ? std::abs(seconds) : std::abs(days) * kDay + kDay / 2;
}

TimeGap gapBetween(const MatchPhoto &photo, const taxonomy::Observation &obs, const Context &context)
{
    TimeGap gap;
    const QDateTime taken = takenAt(photo, context);
    const QList<QDateTime> times = timesOf(obs);
    if (!times.isEmpty())
        gap.observed = times.first();
    if (taken.isValid() && !times.isEmpty()) {
        for (const QDateTime &t : times)
            if (std::abs(taken.secsTo(t)) < std::abs(taken.secsTo(gap.observed)))
                gap.observed = t;
        gap.known = gap.timed = true;
        gap.entered = gap.observed != times.first();
        gap.sameMinute = inSameMinute(taken, gap.observed);
        // iNaturalist often has the time only to the minute.
        gap.seconds = gap.sameMinute && gap.observed.time().second() == 0 ? 0 : taken.secsTo(gap.observed);
        gap.days = int(taken.date().daysTo(gap.observed.date()));
        return gap;
    }
    const QDate day = observedDate(obs);
    if (!day.isValid())
        return gap;
    for (const QDate &d : photoDates(photo, context)) {
        const int days = int(d.daysTo(day));
        if (!gap.known || std::abs(days) < std::abs(gap.days))
            gap.days = days;
        gap.known = true;
    }
    return gap;
}

QString durationText(qint64 seconds)
{
    seconds = std::abs(seconds);
    if (seconds < 60)
        return tr("%1 s").arg(seconds);
    const qint64 minutes = (seconds + 30) / 60;
    if (minutes < 60)
        return tr("%1 min").arg(minutes);
    const qint64 hours = minutes / 60;
    if (hours < 48)
        return minutes % 60 ? tr("%1 h %2 min").arg(hours).arg(minutes % 60) : tr("%1 h").arg(hours);
    return tr("%1 days").arg(hours / 24);
}

QString gapText(const TimeGap &gap)
{
    if (!gap.known)
        return tr("no date to compare");
    if (!gap.timed) {
        if (gap.days == 0)
            return tr("same day");
        if (std::abs(gap.days) == 1)
            return gap.days > 0 ? tr("next day") : tr("the day before");
        return (gap.days > 0 ? tr("%1 days later") : tr("%1 days earlier")).arg(std::abs(gap.days));
    }
    if (gap.sameMinute)
        return tr("same minute");
    return (gap.seconds > 0 ? tr("%1 later") : tr("%1 earlier")).arg(durationText(gap.seconds));
}

QString shortGapText(const TimeGap &gap)
{
    if (!gap.known || !gap.timed || gap.sameMinute)
        return gapText(gap);
    return (gap.seconds > 0 ? QStringLiteral("+") : QStringLiteral("\u2212")) + durationText(gap.seconds);
}

QString gapTone(const TimeGap &gap)
{
    if (!gap.known || !gap.timed)
        return gap.known && gap.days == 0 ? QStringLiteral("muted") : QStringLiteral("warn");
    const qint64 apart = std::abs(gap.seconds);
    return gap.sameMinute || apart <= 60 ? QStringLiteral("ok")
           : apart <= kMinutes * 60LL    ? QStringLiteral("muted")
                                         : QStringLiteral("warn");
}

// --- windows -----------------------------------------------------------------

bool isWithin(const MatchPhoto &photo, const taxonomy::Observation &obs, MatchWindow window, const Context &context)
{
    const TimeGap gap = gapBetween(photo, obs, context);
    if (!gap.known)
        return false;
    if (window == MatchWindow::Days)
        return std::abs(gap.days) <= 1;
    if (gap.timed)
        return std::abs(gap.seconds) <= windowSeconds(window);
    // A photo whose time isn't known goes by its date.
    return !photo.taken.isValid() && gap.days == 0;
}

QList<taxonomy::Observation> withinWindow(const QList<taxonomy::Observation> &all, const QList<MatchPhoto> &photos,
                                          MatchWindow window, const Context &context, int *noTime)
{
    QList<taxonomy::Observation> out;
    int untimed = 0;
    for (const taxonomy::Observation &o : all) {
        const bool in = std::any_of(photos.cbegin(), photos.cend(),
                                    [&](const MatchPhoto &p) { return isWithin(p, o, window, context); });
        if (in)
            out << o;
        else if (timesOf(o).isEmpty()
                 && std::any_of(photos.cbegin(), photos.cend(), [&](const MatchPhoto &p) {
                        const TimeGap gap = gapBetween(p, o, context);
                        return gap.known && gap.days == 0;
                    }))
            ++untimed;
    }
    if (noTime)
        *noTime = untimed;
    return out;
}

// --- pairing -----------------------------------------------------------------

bool sameLineage(const MatchPhoto &photo, const taxonomy::Observation &obs)
{
    return photo.taxonInatId == obs.taxonInatId || obs.taxonAncestorIds.contains(photo.taxonInatId)
           || photo.taxonAncestorIds.contains(obs.taxonInatId);
}

QList<Pairing> pairPhotos(const QList<MatchPhoto> &photos, const QList<taxonomy::Observation> &candidates,
                          MatchWindow window, const Context &context)
{
    struct Scored
    {
        const taxonomy::Observation *obs;
        bool sameSpecies;
        qint64 apart;
        bool exact;                 // to the second: the photo iNaturalist took the time from
        std::optional<double> km;   // from the photo, when both have a place
    };
    QList<Pairing> out;
    for (const MatchPhoto &p : photos) {
        QList<Scored> scored;
        for (const taxonomy::Observation &o : candidates) {
            if (!isWithin(p, o, window, context))
                continue;
            const TimeGap gap = gapBetween(p, o, context);
            Scored s{&o, p.taxonInatId > 0 && o.taxonInatId == p.taxonInatId, gap.distance(),
                     gap.timed && takenAt(p, context) == gap.observed && gap.observed.time().second() != 0, std::nullopt};
            if (p.hasGps() && hasCoordinates(o))
                s.km = geo::haversineKm(*p.latitude, *p.longitude, *o.latitude, *o.longitude);
            scored << s;
        }
        if (scored.isEmpty()) {
            out << Pairing{};
            continue;
        }
        std::sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) {
            if (a.sameSpecies != b.sameSpecies)
                return a.sameSpecies;
            if (a.apart != b.apart)
                return a.apart < b.apart;
            return a.obs->id > b.obs->id;
        });
        // Those as near as the nearest: one is the answer; several, only if
        // one has the photo's very second, or is clearly the nearest place.
        QList<Scored> tied, exact;
        for (const Scored &s : std::as_const(scored)) {
            if (s.sameSpecies == scored.first().sameSpecies && s.apart - scored.first().apart <= kTieSeconds) {
                tied << s;
                if (s.exact)
                    exact << s;
            }
        }
        if (exact.size() == 1)
            tied = exact;
        if (tied.size() == 1) {
            out << Pairing{tied.first().obs->id, 0};
            continue;
        }
        if (std::all_of(tied.cbegin(), tied.cend(), [](const Scored &s) { return s.km.has_value(); })) {
            std::sort(tied.begin(), tied.end(), [](const Scored &a, const Scored &b) { return *a.km < *b.km; });
            if (*tied.at(0).km + 0.05 < *tied.at(1).km) {
                out << Pairing{tied.first().obs->id, 0};
                continue;
            }
        }
        out << Pairing{0, int(tied.size())};   // no telling: the user picks
    }
    return out;
}

Verdict classify(const MatchPhoto &photo, const taxonomy::Observation *obs, int tied,
                 const QList<taxonomy::Observation> &all, const Context &context)
{
    if (!obs)
        return tied > 1 ? Verdict{State::Choose, tr("%n are as near", tied)} : Verdict{};
    const TimeGap gap = gapBetween(photo, *obs, context);
    if (!gap.timed)
        return {State::Check, tr("date only")};
    if (gap.distance() > kMinutes * 60LL)
        return {State::Check, tr("far apart")};
    if (!context.renaming && photo.taxonInatId > 0 && obs->taxonInatId > 0 && !sameLineage(photo, *obs))
        return {State::Check, tr("different species")};
    // Another species seen nearly as close in time, when this one isn't close.
    if (gap.distance() >= 60 && !(photo.taxonInatId > 0 && photo.taxonInatId == obs->taxonInatId)) {
        for (const taxonomy::Observation &o : all) {
            const TimeGap other = gapBetween(photo, o, context);
            const qint64 further = other.distance() - gap.distance();
            if (o.id != obs->id && o.taxonInatId != obs->taxonInatId && other.timed && further > kTieSeconds
                && further <= kDoubtSeconds)
                return {State::Check, tr("another is nearly as near")};
        }
    }
    return {State::Matched, {}};
}

QList<taxonomy::Observation> nearby(const MatchPhoto &photo, const QList<taxonomy::Observation> &all,
                                    const Context &context, int limit)
{
    QList<std::pair<TimeGap, const taxonomy::Observation *>> near;
    for (const taxonomy::Observation &o : all)
        near.append({gapBetween(photo, o, context), &o});
    std::stable_sort(near.begin(), near.end(),
                     [](const auto &a, const auto &b) { return a.first.distance() < b.first.distance(); });
    if (near.size() > limit)
        near.resize(limit);
    // In the order they were made; those with just a date after that day's others.
    std::stable_sort(near.begin(), near.end(), [](const auto &a, const auto &b) {
        const auto key = [](const auto &n) {
            const QDate d = n.first.observed.isValid() ? n.first.observed.date() : observedDate(*n.second);
            return std::pair(d, n.first.observed.isValid() ? n.first.observed.time() : QTime(23, 59, 59, 999));
        };
        return key(a) < key(b);
    });
    QList<taxonomy::Observation> out;
    for (const auto &n : std::as_const(near))
        out << *n.second;
    return out;
}

QList<std::pair<QDate, QDate>> dateRuns(QList<QDate> dates)
{
    dates.erase(std::remove_if(dates.begin(), dates.end(), [](const QDate &d) { return !d.isValid(); }), dates.end());
    std::sort(dates.begin(), dates.end());
    dates.erase(std::unique(dates.begin(), dates.end()), dates.end());
    QList<std::pair<QDate, QDate>> runs;
    for (const QDate &d : std::as_const(dates)) {
        if (!runs.isEmpty() && runs.last().second.daysTo(d) <= 2)
            runs.last().second = d;
        else
            runs.append({d, d});
    }
    return runs;
}

// --- the camera's clock ------------------------------------------------------

std::optional<qint64> suggestOffset(const QList<MatchPhoto> &photos, const QList<taxonomy::Observation> &all)
{
    // For each whole-minute offset, how many photos it would bring to within
    // a couple of minutes of an observation.
    QHash<int, int> agree;
    int timed = 0, asTheyAre = 0;
    for (const MatchPhoto &p : photos) {
        if (!p.taken.isValid())
            continue;
        ++timed;
        QSet<int> offsets;
        for (const taxonomy::Observation &o : all) {
            for (const QDateTime &t : timesOf(o)) {
                const int minutes = int(std::lround(double(p.taken.secsTo(t)) / 60.0));
                if (std::abs(minutes) <= kMaxOffset + kOffsetTolerance)
                    for (int d = -kOffsetTolerance; d <= kOffsetTolerance; ++d)
                        offsets.insert(minutes + d);
            }
        }
        for (int m : std::as_const(offsets))
            ++agree[m];
        asTheyAre += offsets.contains(0) ? 1 : 0;
    }
    int best = 0;
    for (auto it = agree.cbegin(); it != agree.cend(); ++it)
        if (std::abs(it.key()) >= kMinOffset && std::abs(it.key()) <= kMaxOffset)
            best = std::max(best, it.value());
    if (best < 3 || best * 10 < timed * 6 || best < asTheyAre * 2)
        return std::nullopt;
    // Of those that do as well: a whole half hour (daylight saving, a time
    // zone), then the middle of the nearest run of them.
    QList<int> ties;
    for (auto it = agree.cbegin(); it != agree.cend(); ++it)
        if (it.value() == best && std::abs(it.key()) >= kMinOffset && std::abs(it.key()) <= kMaxOffset)
            ties << it.key();
    std::sort(ties.begin(), ties.end(), [](int a, int b) { return std::pair(std::abs(a), a) < std::pair(std::abs(b), b); });
    int minutes = 0;
    for (int m : std::as_const(ties))
        if (minutes == 0 && m % 30 == 0)
            minutes = m;
    if (minutes == 0) {
        const int step = ties.first() > 0 ? 1 : -1;
        int last = ties.first();
        while (ties.contains(last + step))
            last += step;
        minutes = (ties.first() + last) / 2;
    }
    // From more than one observation: a burst of one bird says nothing.
    QSet<qint64> observations;
    for (const MatchPhoto &p : photos)
        for (const taxonomy::Observation &o : all)
            for (const QDateTime &t : timesOf(o))
                if (p.taken.isValid()
                    && std::abs(p.taken.secsTo(t) - minutes * 60LL) <= kOffsetTolerance * 60 + 30)
                    observations.insert(o.id);
    if (observations.size() < 2)
        return std::nullopt;
    return minutes * 60LL;
}

// --- what copying changes ----------------------------------------------------

QList<CopyLine> changesFor(const MatchPhoto &photo, const taxonomy::Observation &obs, const CopyChoices &choices)
{
    const auto place = [](double lat, double lon) {
        return QStringLiteral("%1, %2").arg(lat, 0, 'f', 5).arg(lon, 0, 'f', 5);
    };
    const QString notCopied = tr("not copied"), noChange = tr("no change");
    QList<CopyLine> out;

    CopyLine species{CopyLine::Species, photo.taxonInatId <= 0        ? tr("none")
                                        : photo.speciesName.isEmpty() ? tr("set")
                                                                      : photo.speciesName, {}, {}};
    if (!hasTaxon(obs))
        species.why = tr("not identified on iNaturalist");
    else if (!choices.species)
        species.why = notCopied;
    else if (photo.taxonInatId == obs.taxonInatId)
        species.why = noChange;
    else
        species.after = nameOf(obs);
    out << species;

    CopyLine location{CopyLine::Location, photo.hasGps() ? place(*photo.latitude, *photo.longitude) : tr("none"), {}, {}};
    if (!hasCoordinates(obs))
        location.why = tr("none on iNaturalist");
    else if (!choices.location)
        location.why = notCopied;
    else if (photo.hasGps() && !choices.replaceLocation)
        location.why = tr("kept");
    else
        location.after = place(*obs.latitude, *obs.longitude);
    out << location;

    CopyLine file{CopyLine::FileName, photo.label, {}, {}};
    if (!choices.species || !choices.rename || !hasTaxon(obs) || photo.baseName.isEmpty()) {
        file.why = noChange;
    } else {
        const QString stem = scan::CaptureRenamer::renamedStem(photo.baseName, photo.nameText,
                                                               renameName(obs, choices.commonName));
        const QString suffix = QFileInfo(photo.path).suffix();
        if (stem == photo.baseName)
            file.why = noChange;
        else
            file.after = suffix.isEmpty() ? stem : stem + QLatin1Char('.') + suffix;
    }
    out << file;

    CopyLine link{CopyLine::Link, {}, {}, {}};
    if (choices.link)
        link.after = tr("observation %1").arg(obs.id);
    else
        link.why = notCopied;
    out << link;
    return out;
}

} // namespace pl::inat::ObservationMatcher
