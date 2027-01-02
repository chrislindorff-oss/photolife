#include "plan/TripPlan.h"

#include "net/EbirdClient.h"

#include <QStringList>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace pl::plan {
namespace {
constexpr QChar kTab = QLatin1Char('\t');
constexpr double kEarthKm = 6371.0;

QString clean(QString s)
{
    s.replace(kTab, QLatin1Char(' '));
    return s.simplified();
}

// A hotspot's name: nor its separators.
QString cleanName(QString s)
{
    s.replace(QLatin1Char(';'), QLatin1Char(',')).replace(QLatin1Char('|'), QLatin1Char('/'));
    return clean(s);
}

QString idList(const QList<qint64> &ids)
{
    QStringList out;
    for (qint64 id : ids)
        out << QString::number(id);
    return out.join(QLatin1Char(','));
}

QList<qint64> parseIds(const QString &text)
{
    QList<qint64> out;
    for (const QString &id : text.split(QLatin1Char(','), Qt::SkipEmptyParts))
        if (const qint64 n = id.toLongLong(); n > 0 && !out.contains(n))
            out << n;
    return out;
}

std::optional<Hotspot> parseHotspot(const QString &text)
{
    const QStringList f = text.split(QLatin1Char('|'));
    Hotspot h;
    h.name = f.value(0).simplified();
    h.placeId = std::max<qint64>(0, f.value(1).toLongLong());
    const QStringList at = f.value(2).split(QLatin1Char(','));
    bool okLat = false, okLon = false, okRadius = false;
    h.latitude = at.value(0).toDouble(&okLat);
    h.longitude = at.value(1).toDouble(&okLon);
    h.radiusKm = at.value(2).toInt(&okRadius);
    if (h.name.isEmpty() || !okLat || !okLon || std::abs(h.latitude) > 90 || std::abs(h.longitude) > 180)
        return std::nullopt;
    if (!okRadius || h.radiusKm < 1)
        h.radiusKm = 2;
    h.day = QDate::fromString(f.value(3), Qt::ISODate);
    h.pinned = parseIds(f.value(4));
    if (net::isEbirdLocation(f.value(5)))
        h.ebirdId = f.value(5);
    return h;
}

QString formatHotspot(const Hotspot &h)
{
    QStringList f{cleanName(h.name), QString::number(std::max<qint64>(0, h.placeId)),
                  QStringLiteral("%1,%2,%3")
                      .arg(QString::number(h.latitude, 'f', 5), QString::number(h.longitude, 'f', 5))
                      .arg(std::max(1, h.radiusKm)),
                  h.day.toString(Qt::ISODate), idList(h.pinned)};
    if (h.isEbird())
        f << h.ebirdId;
    return f.join(QLatin1Char('|'));
}
} // namespace

qint64 TripPlan::lookForTaxon() const
{
    if (!lookFor.startsWith(QLatin1String("taxon:")))
        return 0;
    return lookFor.mid(6).section(QLatin1Char('|'), 0, 0).toLongLong();
}

QString TripPlan::lookForName() const
{
    return lookFor.startsWith(QLatin1String("taxon:")) ? lookFor.section(QLatin1Char('|'), 1) : QString();
}

int TripPlan::lookForTree() const
{
    return lookFor.startsWith(QLatin1String("tree:")) ? lookFor.mid(5).toInt() : 0;
}

QString TripPlan::taxonLookFor(qint64 inatId, const QString &name)
{
    return QStringLiteral("taxon:%1|%2").arg(inatId).arg(clean(name));
}

QString TripPlan::treeLookFor(int projectId)
{
    return QStringLiteral("tree:%1").arg(projectId);
}

QList<int> TripPlan::itinerary() const
{
    QList<int> order;
    for (int i = 0; i < hotspots.size(); ++i)
        order << i;
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) {
        const QDate da = hotspots.at(a).day, db = hotspots.at(b).day;
        if (da.isValid() != db.isValid())
            return da.isValid();
        return da.isValid() && da < db;
    });
    return order;
}

int TripPlan::hotspotNumber(int index) const
{
    return int(itinerary().indexOf(index)) + 1;
}

QString TripPlan::searchKey(int hotspot) const
{
    QString area;
    if (hotspot >= 0 && hotspot < hotspots.size()) {
        const Hotspot &h = hotspots.at(hotspot);
        area = h.isPlace() ? QStringLiteral("p%1").arg(h.placeId)
                           : QStringLiteral("c%1,%2,%3")
                                 .arg(QString::number(h.latitude, 'f', 5), QString::number(h.longitude, 'f', 5))
                                 .arg(h.radiusKm);
    } else {
        area = QStringLiteral("c%1,%2,%3")
                   .arg(QString::number(latitude, 'f', 5), QString::number(longitude, 'f', 5))
                   .arg(radiusKm);
    }
    QStringList m;
    for (int month : months())
        m << QString::number(month);
    return QStringLiteral("%1|%2|%3").arg(area, m.join(QLatin1Char(',')), lookFor);
}

std::optional<geo::GeoBox> TripPlan::circleBox() const
{
    if (!hasPlace)
        return std::nullopt;
    return boxAround(latitude, longitude, radiusKm);
}

QList<int> TripPlan::tripMonths() const
{
    return monthsCovered(from, to);
}

QList<int> TripPlan::months() const
{
    if (anyTime)
        return {};
    QList<int> out = monthsCovered(from, to);
    // Dates spanning a year: every month already.
    if (out.isEmpty() && from.isValid() && to.isValid())
        return {};
    for (int m : alsoMonths)
        if (m >= 1 && m <= 12 && !out.contains(m))
            out << m;
    return out.size() >= 12 ? QList<int>{} : out;
}

TripPlan parseTrip(const QString &line)
{
    const QStringList f = line.split(kTab);
    TripPlan p;
    p.name = f.value(0);
    p.from = QDate::fromString(f.value(1), Qt::ISODate);
    p.to = QDate::fromString(f.value(2), Qt::ISODate);
    p.placeWords = f.value(3);
    const QStringList at = f.value(4).split(QLatin1Char(','));
    if (at.size() == 3) {
        bool okLat = false, okLon = false, okRadius = false;
        const double lat = at.at(0).toDouble(&okLat);
        const double lon = at.at(1).toDouble(&okLon);
        const int radius = at.at(2).toInt(&okRadius);
        if (okLat && okLon && okRadius && std::abs(lat) <= 90 && std::abs(lon) <= 180 && radius > 0) {
            p.hasPlace = true;
            p.latitude = lat;
            p.longitude = lon;
            p.radiusKm = radius;
        }
    }
    p.placeLabel = f.value(5);
    p.lookFor = f.value(6);
    for (const QString &flag : f.value(7).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        if (flag == QLatin1String("anytime"))
            p.anyTime = true;
        else if (flag.startsWith(QLatin1String("also"))) {
            bool ok = false;
            const int m = flag.mid(4).toInt(&ok);
            if (ok && m >= 1 && m <= 12 && !p.alsoMonths.contains(m))
                p.alsoMonths << m;
        }
    }
    std::sort(p.alsoMonths.begin(), p.alsoMonths.end());
    p.pinned = parseIds(f.value(8));
    for (const QString &text : f.value(9).split(QLatin1Char(';'), Qt::SkipEmptyParts))
        if (auto h = parseHotspot(text))
            p.hotspots << *h;
    return p;
}

QString formatTrip(const TripPlan &p)
{
    QStringList f = {clean(p.name), p.from.toString(Qt::ISODate), p.to.toString(Qt::ISODate), clean(p.placeWords)};
    QStringList extra;
    extra << (p.hasPlace ? QStringLiteral("%1,%2,%3")
                               .arg(QString::number(p.latitude, 'f', 5), QString::number(p.longitude, 'f', 5))
                               .arg(p.radiusKm)
                         : QString());
    QStringList flags;
    if (p.anyTime)
        flags << QStringLiteral("anytime");
    QList<int> also = p.alsoMonths;
    std::sort(also.begin(), also.end());
    for (int m : also)
        if (m >= 1 && m <= 12 && !flags.contains(QStringLiteral("also%1").arg(m)))
            flags << QStringLiteral("also%1").arg(m);
    extra << clean(p.placeLabel) << clean(p.lookFor) << flags.join(QLatin1Char(','));
    extra << idList(p.pinned);
    QStringList spots;
    for (const Hotspot &h : p.hotspots)
        spots << formatHotspot(h);
    extra << spots.join(QLatin1Char(';'));
    // A plain trip stays four fields, as the Trips editor writes it.
    while (!extra.isEmpty() && extra.last().isEmpty())
        extra.removeLast();
    return (f + extra).join(kTab);
}

QList<int> monthsCovered(const QDate &from, const QDate &to)
{
    if (!from.isValid() || !to.isValid() || to < from)
        return {};
    const int span = (to.year() - from.year()) * 12 + (to.month() - from.month());
    if (span >= 11)
        return {};
    QList<int> out;
    for (int i = 0, m = from.month(); i <= span; ++i, m = m % 12 + 1)
        out << m;
    return out;
}

double distanceKm(double lat1, double lon1, double lat2, double lon2)
{
    const double p1 = qDegreesToRadians(lat1), p2 = qDegreesToRadians(lat2);
    const double dp = p2 - p1, dl = qDegreesToRadians(lon2 - lon1);
    const double a = std::sin(dp / 2) * std::sin(dp / 2) + std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
    return 2 * kEarthKm * std::asin(std::min(1.0, std::sqrt(a)));
}

geo::GeoBox boxAround(double latitude, double longitude, double radiusKm)
{
    const double dLat = qRadiansToDegrees(radiusKm / kEarthKm);
    const double cosLat = std::max(0.01, std::cos(qDegreesToRadians(latitude)));
    const double dLon = std::min(180.0, dLat / cosLat);
    geo::GeoBox b;
    b.swLat = std::max(-90.0, latitude - dLat);
    b.neLat = std::min(90.0, latitude + dLat);
    b.swLng = std::max(-180.0, longitude - dLon);
    b.neLng = std::min(180.0, longitude + dLon);
    return b;
}

} // namespace pl::plan
