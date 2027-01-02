#pragma once

#include <QList>
#include <QPointF>
#include <QString>

#include <functional>

class QPainter;

namespace pl {

// A trip's hotspot drawn on a map: its outline (an iNaturalist place's
// boundary) or else a circle, with its number in a badge at its middle.
// `strong`: the one being looked at.
struct MapOverlay
{
    double latitude = 0.0;
    double longitude = 0.0;
    double radiusKm = 0.0;
    QList<QList<QPointF>> rings;   // (longitude, latitude); empty: the circle
    QString label;
    bool strong = false;
    bool dot = false;   // just a spot (a bird reported on eBird), smaller
};

// Draws `overlay` with `toScreen(longitude, latitude)` placing its points.
void drawMapOverlay(QPainter &p, const MapOverlay &overlay, const std::function<QPointF(double, double)> &toScreen);

} // namespace pl
