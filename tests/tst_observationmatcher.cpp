// Matching photos with iNaturalist observations: the times compared, how
// sure a match is, a camera clock that was wrong, and what copying changes.

#include "inat/ObservationMatcher.h"
#include "net/INatParse.h"

#include <QJsonObject>
#include <QTimeZone>
#include <QtTest>

using namespace pl;
using namespace pl::inat;
namespace M = pl::inat::ObservationMatcher;

namespace {

QDateTime at(int day, int hour, int minute, int second = 0)
{
    return QDateTime(QDate(2020, 6, day), QTime(hour, minute, second), QTimeZone::utc());
}

MatchPhoto photoAt(const QDateTime &taken, qint64 taxon = 0)
{
    MatchPhoto p;
    p.taken = taken;
    p.taxonInatId = taxon;
    return p;
}

taxonomy::Observation dated(qint64 id, const QString &date)
{
    taxonomy::Observation o;
    o.id = id;
    o.observedOn = date;
    return o;
}

taxonomy::Observation timed(qint64 id, const QDateTime &when, qint64 taxon = 1, double lat = 0, double lon = 0)
{
    taxonomy::Observation o = dated(id, when.date().toString(Qt::ISODate));
    o.timeObserved = when;
    o.taxonInatId = taxon;
    o.taxonName = QStringLiteral("Taxon %1").arg(taxon);
    if (lat != 0) {
        o.latitude = lat;
        o.longitude = lon;
    }
    return o;
}

QList<qint64> ids(const QList<taxonomy::Observation> &list)
{
    QList<qint64> out;
    for (const taxonomy::Observation &o : list)
        out << o.id;
    return out;
}

QList<qint64> paired(const QList<MatchPhoto> &photos, const QList<taxonomy::Observation> &obs, MatchWindow w)
{
    QList<qint64> out;
    for (const M::Pairing &p : M::pairPhotos(photos, obs, w))
        out << p.observation;
    return out;
}

QString text(const QDateTime &photo, const QDateTime &obs)
{
    return M::gapText(M::gapBetween(photoAt(photo), timed(1, obs)));
}

} // namespace

class TestObservationMatcher : public QObject
{
    Q_OBJECT

private slots:
    void gapsInWords()
    {
        QCOMPARE(text(at(14, 10, 20, 14), at(14, 10, 20)), QStringLiteral("same minute"));
        QCOMPARE(text(at(14, 10, 20, 14), at(14, 10, 20, 51)), QStringLiteral("same minute"));
        QCOMPARE(text(at(14, 10, 20, 50), at(14, 10, 21, 2)), QStringLiteral("12 s later"));
        QCOMPARE(text(at(14, 10, 39, 2), at(14, 10, 45, 10)), QStringLiteral("6 min later"));
        QCOMPARE(text(at(14, 11, 45), at(14, 10, 39)), QStringLiteral("1 h 6 min earlier"));
        QCOMPARE(text(at(14, 23, 58), at(15, 0, 3)), QStringLiteral("5 min later"));
        const M::TimeGap midnight = M::gapBetween(photoAt(at(14, 23, 58)), timed(1, at(15, 0, 3)));
        QCOMPARE(midnight.days, 1);
        QCOMPARE(M::shortGapText(midnight), QStringLiteral("+5 min"));

        // Only dates: no time made up.
        const M::TimeGap day = M::gapBetween(photoAt(at(14, 10, 0)), dated(1, QStringLiteral("2020-06-15")));
        QVERIFY(day.known && !day.timed);
        QCOMPARE(M::gapText(day), QStringLiteral("next day"));
        MatchPhoto undated;
        QCOMPARE(M::gapText(M::gapBetween(undated, timed(1, at(14, 10, 0)))), QStringLiteral("no date to compare"));

        // Words and a tone.
        QCOMPARE(M::gapTone(M::gapBetween(photoAt(at(14, 10, 0)), timed(1, at(14, 10, 1)))), QStringLiteral("ok"));
        QCOMPARE(M::gapTone(M::gapBetween(photoAt(at(14, 10, 0)), timed(1, at(14, 10, 8)))), QStringLiteral("muted"));
        QCOMPARE(M::gapTone(M::gapBetween(photoAt(at(14, 10, 0)), timed(1, at(14, 10, 11)))), QStringLiteral("warn"));
    }

    void theTimeAsEntered()
    {
        // iNaturalist moved it into another time zone; as entered it's the photo's.
        taxonomy::Observation o = timed(1, at(14, 20, 20, 14));
        o.timeEntered = at(14, 10, 20, 14);
        const M::TimeGap gap = M::gapBetween(photoAt(at(14, 10, 20, 14)), o);
        QVERIFY(gap.entered);
        QCOMPARE(gap.observed, o.timeEntered);
        QCOMPARE(gap.seconds, 0);
        QCOMPARE(paired({photoAt(at(14, 10, 20, 14))}, {o}, MatchWindow::Minutes), QList<qint64>{1});
        // The one iNaturalist shows, when that's the nearer.
        QVERIFY(!M::gapBetween(photoAt(at(14, 20, 0)), o).entered);
    }

    void enteredInTheAfternoon()
    {
        const auto entered = [](const char *as) {
            return net::inat::parseObservation(QJsonObject{{QStringLiteral("id"), 1},
                                                           {QStringLiteral("observed_on_string"), QLatin1String(as)}})
                .timeEntered.time();
        };
        QCOMPARE(entered("2020-06-14 1:53 PM"), QTime(13, 53));
        QCOMPARE(entered("2020-06-14 12:05:09 am"), QTime(0, 5, 9));
        QCOMPARE(entered("2020-06-14T13:53:00+10:00"), QTime(13, 53));
    }

    void windowNarrowsByTime()
    {
        const QList<taxonomy::Observation> all = {
            timed(1, at(14, 10, 25)),                    // 5 minutes after the photo
            timed(2, at(14, 11, 30)),                    // 70 minutes after
            timed(3, at(14, 16, 0)),                     // that afternoon
            timed(4, at(15, 9, 0)),                      // the next day
            dated(5, QStringLiteral("2020-06-14")),      // the day, but no time
        };
        const QList<MatchPhoto> photos = {photoAt(at(14, 10, 20))};
        int noTime = 0;
        QCOMPARE(ids(M::withinWindow(all, photos, MatchWindow::Minutes, {}, &noTime)), (QList<qint64>{1}));
        QCOMPARE(noTime, 1);
        QCOMPARE(ids(M::withinWindow(all, photos, MatchWindow::Hours)), (QList<qint64>{1, 2}));
        QCOMPARE(ids(M::withinWindow(all, photos, MatchWindow::Days)), (QList<qint64>{1, 2, 3, 4, 5}));
        // A photo with only a date matches on it, whatever the window.
        MatchPhoto day;
        day.date = QDate(2020, 6, 15);
        QCOMPARE(ids(M::withinWindow(all, {day}, MatchWindow::Minutes)), (QList<qint64>{4}));
        // Those nearest, whatever the window, in the order they were made.
        QCOMPARE(ids(M::nearby(photos.first(), all)), (QList<qint64>{1, 2, 3, 5, 4}));
        QCOMPARE(ids(M::nearby(photoAt(at(14, 15, 0)), all, {}, 2)), (QList<qint64>{2, 3}));
    }

    void pairsEachPhotoWithItsNearestObservation()
    {
        const QList<taxonomy::Observation> obs = {
            timed(1, at(14, 10, 21), 100),
            timed(2, at(14, 10, 40), 200, -37.000, 144.000),
            timed(3, at(14, 10, 40, 30), 300, -37.100, 144.000),   // 11 km south of 2
        };
        const auto Minutes = MatchWindow::Minutes;
        // Nearest in time.
        QCOMPARE(paired({photoAt(at(14, 10, 20)), photoAt(at(14, 10, 39))}, obs.mid(0, 2), Minutes), (QList<qint64>{1, 2}));
        // Observations seconds apart can't be told apart by time alone, and it says how many.
        const M::Pairing tie = M::pairPhotos({photoAt(at(14, 10, 39))}, obs, Minutes).first();
        QCOMPARE(tie.observation, 0);
        QCOMPARE(tie.tied, 2);
        // ...unless one has the photo's very second...
        QCOMPARE(paired({photoAt(at(14, 10, 40, 30))}, obs, Minutes), QList<qint64>{3});
        // ...or the photo's species says...
        QCOMPARE(paired({photoAt(at(14, 10, 40, 15))}, obs, Minutes), QList<qint64>{0});
        QCOMPARE(paired({photoAt(at(14, 10, 40, 15), 300)}, obs, Minutes), QList<qint64>{3});
        // ...or its place: it was taken by 3.
        MatchPhoto placed = photoAt(at(14, 10, 40, 15));
        placed.latitude = -37.099;
        placed.longitude = 144.0;
        QCOMPARE(paired({placed}, obs, Minutes), QList<qint64>{3});
        // Its own species beats a nearer time, within the window.
        QCOMPARE(paired({photoAt(at(14, 10, 30), 100)}, obs, Minutes), QList<qint64>{1});
        // Nothing near enough: the window decides.
        QCOMPARE(paired({photoAt(at(14, 10, 45))}, obs.mid(0, 1), Minutes), QList<qint64>{0});
        QCOMPARE(paired({photoAt(at(14, 10, 45))}, obs.mid(0, 1), MatchWindow::Hours), QList<qint64>{1});
        // A photo with only its date: the one observation that day, but not one of two.
        MatchPhoto day;
        day.date = QDate(2020, 6, 14);
        QCOMPARE(paired({day}, obs.mid(0, 1), Minutes), QList<qint64>{1});
        QCOMPARE(paired({day}, obs, Minutes), QList<qint64>{0});
    }

    void howSure()
    {
        const auto verdict = [](const MatchPhoto &p, const taxonomy::Observation &o,
                                const QList<taxonomy::Observation> &all = {}, bool renaming = false) {
            M::Context c;
            c.renaming = renaming;
            return M::classify(p, &o, 0, all, c);
        };
        const taxonomy::Observation o = timed(1, at(14, 10, 20), 100);
        QCOMPARE(verdict(photoAt(at(14, 10, 21)), o).state, M::State::Matched);
        QCOMPARE(verdict(photoAt(at(14, 11, 21)), o).reason, QStringLiteral("far apart"));
        QCOMPARE(verdict(photoAt(at(14, 10, 20)), dated(2, QStringLiteral("2020-06-14"))).reason, QStringLiteral("date only"));
        // Another species -- but not when its name is what's in question.
        QCOMPARE(verdict(photoAt(at(14, 10, 20), 200), o).reason, QStringLiteral("different species"));
        QCOMPARE(verdict(photoAt(at(14, 10, 20), 200), o, {}, true).state, M::State::Matched);
        // A subspecies of it, or its genus, isn't another species.
        taxonomy::Observation subspecies = o;
        subspecies.taxonInatId = 101;
        subspecies.taxonAncestorIds = {1, 100};
        QCOMPARE(verdict(photoAt(at(14, 10, 20), 100), subspecies).state, M::State::Matched);
        MatchPhoto fine = photoAt(at(14, 10, 20), 101);
        fine.taxonAncestorIds = {1, 100};
        QCOMPARE(verdict(fine, o).state, M::State::Matched);
        // Another nearly as near, when neither is close.
        const taxonomy::Observation other = timed(2, at(14, 10, 28, 30), 300);
        QCOMPARE(verdict(photoAt(at(14, 10, 23, 30)), o, {o, other}).reason, QStringLiteral("another is nearly as near"));
        QCOMPARE(verdict(photoAt(at(14, 10, 20, 30)), o, {o, timed(2, at(14, 10, 22), 300)}).state, M::State::Matched);
        // None: to choose when they tied.
        QCOMPARE(M::classify(photoAt(at(14, 10, 0)), nullptr, 2, {}).state, M::State::Choose);
        QCOMPARE(M::classify(photoAt(at(14, 10, 0)), nullptr, 0, {}).state, M::State::NoMatch);
    }

    void cameraClock()
    {
        const auto shifted = [](qint64 seconds) {
            QList<MatchPhoto> photos;
            for (const QDateTime &t : {at(14, 10, 0, 5), at(14, 10, 37, 40), at(14, 13, 12, 9), at(14, 16, 51, 30)})
                photos << photoAt(t.addSecs(seconds));
            return photos;
        };
        const QList<taxonomy::Observation> obs = {timed(1, at(14, 10, 0)), timed(2, at(14, 10, 37)),
                                                  timed(3, at(14, 13, 12)), timed(4, at(14, 16, 51))};
        QVERIFY(!M::suggestOffset(shifted(0), obs));
        QCOMPARE(M::suggestOffset(shifted(-3600), obs), std::optional<qint64>(3600));   // an hour behind
        QCOMPARE(M::suggestOffset(shifted(3600), obs), std::optional<qint64>(-3600));
        QCOMPARE(M::suggestOffset(shifted(-10 * 3600), obs), std::optional<qint64>(10 * 3600));   // across midnight
        // Not a whole half hour: within a minute of it.
        const auto odd = M::suggestOffset(shifted(-17 * 60), obs);
        QVERIFY(odd && std::abs(*odd - 17 * 60) <= 60);
        // Too few to tell; and a burst of one bird says nothing.
        QVERIFY(!M::suggestOffset(shifted(-3600).mid(0, 2), obs));
        QVERIFY(!M::suggestOffset({photoAt(at(14, 9, 0)), photoAt(at(14, 9, 0, 5)), photoAt(at(14, 9, 0, 9))}, obs.mid(0, 1)));
        // Unrelated times.
        QVERIFY(!M::suggestOffset({photoAt(at(14, 6, 3)), photoAt(at(14, 9, 44)), photoAt(at(14, 11, 17)),
                                   photoAt(at(14, 12, 31))},
                                  {timed(1, at(14, 10, 0)), timed(2, at(14, 18, 25))}));
        // Allowed for, they match.
        M::Context c;
        c.clockOffset = 3600;
        QCOMPARE(M::pairPhotos(shifted(-3600), obs, MatchWindow::Minutes, c).at(3).observation, 4);
        QCOMPARE(M::takenAt(shifted(-3600).at(0), c), at(14, 10, 0, 5));
    }

    void datesSearchedInRuns()
    {
        const auto runs = M::dateRuns({QDate(2025, 3, 4), QDate(2025, 3, 1), QDate(2025, 9, 10), QDate(2025, 3, 2),
                                       QDate(2025, 3, 1), QDate()});
        QCOMPARE(runs.size(), 2);
        QCOMPARE(runs.at(0), std::pair(QDate(2025, 3, 1), QDate(2025, 3, 4)));
        QCOMPARE(runs.at(1), std::pair(QDate(2025, 9, 10), QDate(2025, 9, 10)));
    }

    void nowAndAfter()
    {
        MatchPhoto p = photoAt(at(14, 10, 0), 200);
        p.path = QStringLiteral("/x/Petroica multicolor - Anakie (1).JPG");
        p.label = QStringLiteral("Petroica multicolor - Anakie (1).JPG");
        p.baseName = QStringLiteral("Petroica multicolor - Anakie (1)");
        p.nameText = QStringLiteral("Petroica multicolor");
        p.speciesName = QStringLiteral("Norfolk Robin");
        p.latitude = -37.8;
        p.longitude = 144.9;
        taxonomy::Observation o = timed(7, at(14, 10, 0), 100, -37.5, 144.5);
        o.taxonName = QStringLiteral("Petroica boodang");
        o.taxonCommonName = QStringLiteral("Scarlet Robin");
        M::CopyChoices c;
        QList<M::CopyLine> lines = M::changesFor(p, o, c);
        for (const M::CopyLine &l : lines)
            QVERIFY(l.after.isEmpty() && !l.why.isEmpty());
        c.species = c.location = c.rename = c.link = true;
        lines = M::changesFor(p, o, c);
        QCOMPARE(lines.at(M::CopyLine::Species).now, QStringLiteral("Norfolk Robin"));
        QCOMPARE(lines.at(M::CopyLine::Species).after, QStringLiteral("Scarlet Robin"));
        QCOMPARE(lines.at(M::CopyLine::Location).why, QStringLiteral("kept"));
        QCOMPARE(lines.at(M::CopyLine::FileName).after, QStringLiteral("Scarlet Robin - Anakie (1).JPG"));
        QCOMPARE(lines.at(M::CopyLine::Link).after, QStringLiteral("observation 7"));
        c.replaceLocation = true;
        c.commonName = false;
        lines = M::changesFor(p, o, c);
        QCOMPARE(lines.at(M::CopyLine::Location).after, QStringLiteral("-37.50000, 144.50000"));
        QCOMPARE(lines.at(M::CopyLine::FileName).after, QStringLiteral("Petroica boodang - Anakie (1).JPG"));
        p.taxonInatId = 100;
        QCOMPARE(M::changesFor(p, o, c).at(M::CopyLine::Species).why, QStringLiteral("no change"));
    }
};

QTEST_GUILESS_MAIN(TestObservationMatcher)
#include "tst_observationmatcher.moc"
