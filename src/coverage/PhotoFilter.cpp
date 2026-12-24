#include "coverage/PhotoFilter.h"

#include "geo/SavedPlaces.h"

#include <QCoreApplication>
#include <QLocale>
#include <QSet>
#include <QStringList>

namespace pl::coverage {

namespace {
QString tr(const char *text)
{
    return QCoreApplication::translate("pl::coverage::PhotoFilter", text);
}

// For LIKE ... ESCAPE '\'.
QString escapeLike(const QString &text)
{
    QString out = text;
    out.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    out.replace(QLatin1Char('%'), QLatin1String("\\%"));
    out.replace(QLatin1Char('_'), QLatin1String("\\_"));
    return out;
}
} // namespace

QString PhotoFilter::describe() const
{
    const QString when = hasPeriod() ? whenLabel : QString();
    const QString where = noPlace ? tr("an unknown place") : hasPlace() ? whereLabel : QString();
    if (when.isEmpty())
        return where;
    if (where.isEmpty())
        return when;
    return tr("%1 at %2").arg(when, where);
}

bool PhotoFilter::operator==(const PhotoFilter &o) const
{
    const auto sameArea = [](const std::optional<geo::GeoBox> &a, const std::optional<geo::GeoBox> &b) {
        if (a.has_value() != b.has_value())
            return false;
        return !a || (a->swLat == b->swLat && a->swLng == b->swLng && a->neLat == b->neLat && a->neLng == b->neLng);
    };
    return from == o.from && to == o.to && place == o.place && placeName == o.placeName && words == o.words
           && sameArea(area, o.area) && noPlace == o.noPlace && whenLabel == o.whenLabel && whereLabel == o.whereLabel;
}

QString photoFilterClause(const PhotoFilter &filter, QVariantList &binds, const PhotoFilterColumns &col,
                          const QDate &today)
{
    QStringList clauses;
    if (filter.hasPeriod()) {
        // By the day (captured_on may carry a time); never after today, so a
        // file name misread as 2912 doesn't fall in an open-ended period.
        const QDate to = filter.to.isValid() && filter.to < today ? filter.to : today;
        clauses << QStringLiteral("(%1 IS NOT NULL AND SUBSTR(%1, 1, 10) >= ? AND SUBSTR(%1, 1, 10) <= ?)")
                       .arg(col.capturedOn);
        binds << filter.from.toString(Qt::ISODate) << to.toString(Qt::ISODate);
    }
    if (!filter.place.isEmpty()) {
        // Looked up there or somewhere inside it ("..., Victoria, Australia");
        // with nothing looked up, the place typed in the file name names it.
        QString clause = QStringLiteral("(%1 = ? OR %1 LIKE ? ESCAPE '\\'").arg(col.locality);
        binds << filter.place << QStringLiteral("%, ") + escapeLike(filter.place);
        if (!filter.placeName.trimmed().isEmpty()) {
            clause += QStringLiteral(" OR ((%1 IS NULL OR %1 = '') AND LOWER(COALESCE(%2, '')) LIKE ? ESCAPE '\\')")
                          .arg(col.locality, col.localityText);
            binds << QStringLiteral("%") + escapeLike(filter.placeName.trimmed().toLower()) + QStringLiteral("%");
        }
        clauses << clause + QLatin1Char(')');
    }
    if (filter.noPlace)
        clauses << QStringLiteral("(%1 IS NULL OR %1 = '')").arg(col.locality);
    const QStringList words = filter.words.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &word : words) {
        clauses << QStringLiteral("LOWER(COALESCE(%1, '') || ' ' || COALESCE(%2, '')) LIKE ? ESCAPE '\\'")
                       .arg(col.locality, col.localityText);
        binds << QStringLiteral("%") + escapeLike(word.toLower()) + QStringLiteral("%");
    }
    if (filter.area)
        clauses << geo::boxClause(*filter.area, col.latitude, col.longitude);
    return clauses.isEmpty() ? QStringLiteral("1=1") : clauses.join(QStringLiteral(" AND "));
}

QString localityJoin(const QString &capture, const QString &geo)
{
    return QStringLiteral("LEFT JOIN geocode_cache %2 ON %2.lat_round = ROUND(CAST(%1.latitude AS NUMERIC), 3) "
                          "AND %2.lon_round = ROUND(CAST(%1.longitude AS NUMERIC), 3)")
        .arg(capture, geo);
}

bool isCountryName(const QString &name)
{
    static const QSet<QString> countries = [] {
        QSet<QString> out;
        for (int t = 1; t <= int(QLocale::LastTerritory); ++t)
            out.insert(QLocale::territoryToString(QLocale::Territory(t)).toLower());
        // As OpenStreetMap spells some of them.
        for (const char *alias : {"united states", "united kingdom", "czechia", "türkiye", "south korea",
                                  "north korea", "russia", "vietnam", "laos", "iran", "syria", "bolivia",
                                  "venezuela", "tanzania", "the netherlands", "aotearoa / new zealand"})
            out.insert(QString::fromUtf8(alias));
        return out;
    }();
    return countries.contains(name.trimmed().toLower());
}

PlaceParts placeParts(const QString &locality)
{
    QStringList parts;
    for (const QString &p : locality.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        if (!p.trimmed().isEmpty())
            parts << p.trimmed();
    }
    PlaceParts out;
    const qsizetype n = parts.size();
    if (n == 0)
        return out;
    if (isCountryName(parts.last())) {
        out.country = parts.last();
        if (n >= 2)
            out.state = parts.at(n - 2);
        if (n >= 3)
            out.town = parts.at(n - 3);
    } else if (n == 1) {
        out.town = parts.first();
    } else {
        out.town = parts.at(n - 2);
        out.state = parts.at(n - 1);
    }
    return out;
}

} // namespace pl::coverage
