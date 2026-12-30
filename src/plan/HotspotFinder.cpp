#include "plan/HotspotFinder.h"

#include "geo/WebMercator.h"
#include "plan/TripPlan.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

namespace pl::plan {
namespace {
QString tr(const char *text)
{
    return QCoreApplication::translate("HotspotFinder", text);
}

double boxArea(double swLat, double swLng, double neLat, double neLng)
{
    return std::max(0.0, neLat - swLat) * std::max(0.0, neLng - swLng);
}

bool inside(const Candidate &c, double lat, double lon)
{
    return distanceKm(c.latitude, c.longitude, lat, lon) <= c.radiusKm;
}
} // namespace

QList<Candidate> placeCandidates(const QList<taxonomy::Place> &places, double latitude, double longitude,
                                 int radiusKm, int limit)
{
    const geo::GeoBox circle = boxAround(latitude, longitude, radiusKm);
    const double quarter = boxArea(circle.swLat, circle.swLng, circle.neLat, circle.neLng) / 4.0;
    QList<std::pair<double, Candidate>> kept;
    for (const taxonomy::Place &p : places) {
        if (p.inatId <= 0 || p.adminLevel.has_value() || !p.bboxSwLat || !p.bboxSwLng || !p.bboxNeLat
            || !p.bboxNeLng)
            continue;
        const double area = boxArea(*p.bboxSwLat, *p.bboxSwLng, *p.bboxNeLat, *p.bboxNeLng);
        if (area <= 0.0 || area > quarter)
            continue;
        Candidate c;
        c.name = p.name.simplified();
        c.placeId = p.inatId;
        c.latitude = (*p.bboxSwLat + *p.bboxNeLat) / 2.0;
        c.longitude = (*p.bboxSwLng + *p.bboxNeLng) / 2.0;
        c.distanceKm = distanceKm(latitude, longitude, c.latitude, c.longitude);
        if (c.distanceKm > radiusKm)
            continue;
        const double halfDiagonal =
            distanceKm(*p.bboxSwLat, *p.bboxSwLng, *p.bboxNeLat, *p.bboxNeLng) / 2.0;
        c.radiusKm = std::max(1, int(std::ceil(halfDiagonal)));
        c.outline = p.geometryGeoJson;
        kept.append({area, c});
    }
    std::stable_sort(kept.begin(), kept.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QList<Candidate> out;
    for (const auto &[area, c] : std::as_const(kept)) {
        if (out.size() >= limit)
            break;
        out << c;
    }
    return out;
}

QList<Candidate> busySpots(const QList<BusyCell> &cells, double latitude, double longitude, int radiusKm,
                           const QList<Candidate> &avoid, const QList<taxonomy::Place> &places, int limit)
{
    QList<BusyCell> left;
    for (const BusyCell &c : cells)
        if (c.count > 0 && distanceKm(latitude, longitude, c.latitude, c.longitude) <= radiusKm)
            left << c;
    std::stable_sort(left.begin(), left.end(), [](const BusyCell &a, const BusyCell &b) { return a.count > b.count; });

    // The named places small enough to say where a spot is.
    const QList<Candidate> landmarks = placeCandidates(places, latitude, longitude, radiusKm * 2, 1000);
    QList<Candidate> out;
    int numbered = 0;
    while (!left.isEmpty() && out.size() < limit) {
        const BusyCell seed = left.first();
        QList<BusyCell> members;
        QList<BusyCell> rest;
        for (const BusyCell &c : std::as_const(left))
            (distanceKm(seed.latitude, seed.longitude, c.latitude, c.longitude) <= 1.5 ? members : rest) << c;
        left = rest;
        double lat = 0.0, lon = 0.0;
        int count = 0;
        for (const BusyCell &c : std::as_const(members)) {
            lat += c.latitude * c.count;
            lon += c.longitude * c.count;
            count += c.count;
        }
        Candidate spot;
        spot.latitude = lat / count;
        spot.longitude = lon / count;
        spot.observations = count;
        double far = 0.0;
        for (const BusyCell &c : std::as_const(members))
            far = std::max(far, distanceKm(spot.latitude, spot.longitude, c.latitude, c.longitude));
        spot.radiusKm = std::clamp(int(std::ceil(far + 0.5)), 1, 3);
        spot.distanceKm = distanceKm(latitude, longitude, spot.latitude, spot.longitude);
        const bool covered = std::any_of(avoid.cbegin(), avoid.cend(),
                                         [&](const Candidate &a) { return inside(a, spot.latitude, spot.longitude); })
                             || std::any_of(out.cbegin(), out.cend(), [&](const Candidate &a) {
                                    return distanceKm(a.latitude, a.longitude, spot.latitude, spot.longitude)
                                           < a.radiusKm + spot.radiusKm;
                                });
        if (covered)
            continue;
        // Named after the nearest small place.
        const Candidate *nearest = nullptr;
        for (const Candidate &l : landmarks)
            if (!nearest || distanceKm(l.latitude, l.longitude, spot.latitude, spot.longitude)
                                < distanceKm(nearest->latitude, nearest->longitude, spot.latitude, spot.longitude))
                nearest = &l;
        spot.name = nearest ? tr("Busy spot near %1").arg(nearest->name)
                            : tr("Busy spot %1").arg(++numbered);
        out << spot;
    }
    return out;
}

QList<GridTile> gridTiles(double latitude, double longitude, int radiusKm, int maxTiles)
{
    const geo::GeoBox box = boxAround(latitude, longitude, radiusKm);
    for (int zoom = 13; zoom >= 2; --zoom) {
        const QPointF a = geo::lonLatToWorldPixel(box.swLng, box.neLat, zoom);
        const QPointF b = geo::lonLatToWorldPixel(box.neLng, box.swLat, zoom);
        const int last = (1 << zoom) - 1;
        const int x0 = std::clamp(int(std::floor(a.x() / geo::kTileSize)), 0, last);
        const int x1 = std::clamp(int(std::floor(b.x() / geo::kTileSize)), 0, last);
        const int y0 = std::clamp(int(std::floor(a.y() / geo::kTileSize)), 0, last);
        const int y1 = std::clamp(int(std::floor(b.y() / geo::kTileSize)), 0, last);
        if ((x1 - x0 + 1) * (y1 - y0 + 1) > maxTiles)
            continue;
        QList<GridTile> out;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                out << GridTile{zoom, x, y};
        return out;
    }
    return {};
}

} // namespace pl::plan
