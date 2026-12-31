#include "net/INatParse.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QTimeZone>

#include <limits>

namespace pl::net::inat {
namespace {

std::optional<qint64> optId(const QJsonValue &v)
{
    if (v.isDouble())
        return qint64(v.toDouble());
    if (v.isString()) {
        bool ok = false;
        const qint64 n = v.toString().toLongLong(&ok);
        if (ok)
            return n;
    }
    return std::nullopt;
}

} // namespace

QList<qint64> ancestryIds(const QString &ancestry)
{
    QList<qint64> ids;
    const QStringList parts =
        ancestry.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &p : parts) {
        bool ok = false;
        const qint64 n = p.toLongLong(&ok);
        if (ok)
            ids.append(n);
    }
    return ids;
}

pl::taxonomy::Taxon parseTaxon(const QJsonObject &obj)
{
    pl::taxonomy::Taxon t;
    t.inatId = optId(obj.value(QStringLiteral("id"))).value_or(0);
    t.rank = obj.value(QStringLiteral("rank")).toString();
    if (const QJsonValue rl = obj.value(QStringLiteral("rank_level")); rl.isDouble())
        t.rankLevel = int(rl.toDouble());
    t.name = obj.value(QStringLiteral("name")).toString();
    t.commonName = obj.value(QStringLiteral("preferred_common_name")).toString();
    t.ancestry = obj.value(QStringLiteral("ancestry")).toString();
    if (t.ancestry.isEmpty()) {
        // Some replies give the chain only as ancestor_ids (root first, the taxon itself last).
        QStringList chain;
        for (const QJsonValue &v : obj.value(QStringLiteral("ancestor_ids")).toArray()) {
            if (const auto id = optId(v); id && *id != t.inatId)
                chain << QString::number(*id);
        }
        t.ancestry = chain.join(QLatin1Char('/'));
    }
    t.isActive = obj.value(QStringLiteral("is_active")).toBool(true);
    for (const QJsonValue &v : obj.value(QStringLiteral("current_synonymous_taxon_ids")).toArray()) {
        if (const auto id = optId(v))
            t.currentSynonymIds.append(*id);
    }

    if (const auto pid = optId(obj.value(QStringLiteral("parent_id"))))
        t.parentInatId = pid;
    else if (const QList<qint64> chain = ancestryIds(t.ancestry); !chain.isEmpty())
        t.parentInatId = chain.last();

    // default_photo carries several sized URLs; prefer a mid-size one for the
    // Reference Photos grid, falling back to whatever is present.
    const QJsonObject photo = obj.value(QStringLiteral("default_photo")).toObject();
    if (!photo.isEmpty()) {
        for (const char *key : {"medium_url", "small_url", "square_url", "url"}) {
            const QString u = photo.value(QLatin1String(key)).toString();
            if (!u.isEmpty()) {
                t.photoUrl = u;
                break;
            }
        }
        t.photoAttribution = photo.value(QStringLiteral("attribution")).toString();
    }

    if (!t.commonName.isEmpty())
        t.vernacular.append(t.commonName);

    // All its names (with all_names=true): the scientific ones, and the
    // English common names -- other languages' names would only make false
    // matches against an English-named library.
    t.allNames = obj.value(QStringLiteral("names")).isArray();
    const QJsonArray names = obj.value(QStringLiteral("names")).toArray();
    for (const QJsonValue &nv : names) {
        const QJsonObject n = nv.toObject();
        const QString name = n.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            continue;
        const QString lexicon = n.value(QStringLiteral("lexicon")).toString().toLower();
        if (lexicon == QLatin1String("scientific-names")) {
            if (name != t.name)
                t.synonyms.append(name);
        } else if ((lexicon.startsWith(QLatin1String("english"))
                    || n.value(QStringLiteral("locale")).toString().startsWith(QLatin1String("en")))
                   && !t.vernacular.contains(name)) {
            t.vernacular.append(name);
        }
    }

    t.synonyms.removeDuplicates();
    t.vernacular.removeDuplicates();
    return t;
}

pl::taxonomy::Place parsePlace(const QJsonObject &obj)
{
    pl::taxonomy::Place p;
    p.inatId = optId(obj.value(QStringLiteral("id"))).value_or(0);
    p.name = obj.value(QStringLiteral("name")).toString();
    p.displayName = obj.value(QStringLiteral("display_name")).toString();
    if (const QJsonValue al = obj.value(QStringLiteral("admin_level")); al.isDouble())
        p.adminLevel = int(al.toDouble());
    for (const QJsonValue &a : obj.value(QStringLiteral("ancestor_place_ids")).toArray()) {
        if (const auto id = optId(a))
            p.ancestorIds.append(*id);
    }

    const QJsonObject geometry = obj.value(QStringLiteral("geometry_geojson")).toObject();
    if (!geometry.isEmpty())
        p.geometryGeoJson =
            QString::fromUtf8(QJsonDocument(geometry).toJson(QJsonDocument::Compact));

    const QJsonObject box = obj.value(QStringLiteral("bounding_box_geojson")).toObject();
    const QJsonArray rings = box.value(QStringLiteral("coordinates")).toArray();
    if (!rings.isEmpty()) {
        double minLat = std::numeric_limits<double>::max();
        double minLng = std::numeric_limits<double>::max();
        double maxLat = std::numeric_limits<double>::lowest();
        double maxLng = std::numeric_limits<double>::lowest();
        bool any = false;
        for (const QJsonValue &pv : rings.first().toArray()) {
            const QJsonArray pt = pv.toArray();
            if (pt.size() < 2)
                continue;
            const double lng = pt.at(0).toDouble();
            const double lat = pt.at(1).toDouble();
            minLat = std::min(minLat, lat);
            maxLat = std::max(maxLat, lat);
            minLng = std::min(minLng, lng);
            maxLng = std::max(maxLng, lng);
            any = true;
        }
        if (any) {
            p.bboxSwLat = minLat;
            p.bboxSwLng = minLng;
            p.bboxNeLat = maxLat;
            p.bboxNeLng = maxLng;
        }
    }
    return p;
}

pl::taxonomy::Observation parseObservation(const QJsonObject &obj)
{
    pl::taxonomy::Observation o;
    o.id = optId(obj.value(QStringLiteral("id"))).value_or(0);
    o.observedOn = obj.value(QStringLiteral("observed_on")).toString();
    // "2020-06-14T10:23:51+10:00", in the observation's own time zone: kept as
    // that wall-clock time.
    if (const QDateTime at = QDateTime::fromString(obj.value(QStringLiteral("time_observed_at")).toString(),
                                                   Qt::ISODate);
        at.isValid())
        o.timeObserved = QDateTime(at.date(), at.time(), QTimeZone::utc());   // "UTC": no zone rules
    {
        // "2015-09-09T13:17:45+00:00", "2026-10-18 12:53:00": the date and
        // time as written, any zone ignored.
        static const QRegularExpression entered(
            QStringLiteral(R"(^(\d{4}-\d{2}-\d{2})[T ](\d{1,2}:\d{2}(?::\d{2})?)(?:\s*([AaPp])[Mm])?)"));
        const QRegularExpressionMatch m = entered.match(obj.value(QStringLiteral("observed_on_string")).toString().trimmed());
        if (m.hasMatch()) {
            const QDate d = QDate::fromString(m.captured(1), Qt::ISODate);
            QTime t = QTime::fromString(m.captured(2), QStringLiteral("H:mm:ss"));
            if (!t.isValid())
                t = QTime::fromString(m.captured(2), QStringLiteral("H:mm"));
            // "1:53 PM"
            if (t.isValid() && !m.captured(3).isEmpty() && t.hour() <= 12)
                t.setHMS(t.hour() % 12 + (m.captured(3).toLower() == QLatin1String("p") ? 12 : 0), t.minute(), t.second());
            if (d.isValid() && t.isValid())
                o.timeEntered = QDateTime(d, t, QTimeZone::utc());   // "UTC": no zone rules
        }
    }
    o.placeGuess = obj.value(QStringLiteral("place_guess")).toString();
    o.qualityGrade = obj.value(QStringLiteral("quality_grade")).toString();
    o.communityTaxonId = optId(obj.value(QStringLiteral("community_taxon_id"))).value_or(0);
    o.identificationsCount = obj.value(QStringLiteral("identifications_count")).toInt();
    o.agreements = obj.value(QStringLiteral("num_identification_agreements")).toInt();
    o.disagreements = obj.value(QStringLiteral("num_identification_disagreements")).toInt();

    const QJsonObject taxon = obj.value(QStringLiteral("taxon")).toObject();
    if (!taxon.isEmpty()) {
        o.taxonInatId = optId(taxon.value(QStringLiteral("id"))).value_or(0);
        o.taxonName = taxon.value(QStringLiteral("name")).toString();
        o.taxonCommonName = taxon.value(QStringLiteral("preferred_common_name")).toString();
        o.taxonRank = taxon.value(QStringLiteral("rank")).toString();
        for (const QJsonValue &v : taxon.value(QStringLiteral("ancestor_ids")).toArray())
            if (const std::optional<qint64> id = optId(v); id && *id != o.taxonInatId)
                o.taxonAncestorIds << *id;
    }

    // Same [lng, lat] GeoJSON point convention already used for a place's
    // bounding box above. Absent (geoprivacy-obscured with no public
    // fallback, or simply not recorded) rather than (0, 0) when missing.
    const QJsonObject geojson = obj.value(QStringLiteral("geojson")).toObject();
    const QJsonArray point = geojson.value(QStringLiteral("coordinates")).toArray();
    if (point.size() == 2) {
        o.longitude = point.at(0).toDouble();
        o.latitude = point.at(1).toDouble();
    }

    o.locationObscured = obj.value(QStringLiteral("obscured")).toBool();

    const QJsonArray photos = obj.value(QStringLiteral("photos")).toArray();
    for (const QJsonValue &photoValue : photos) {
        const QJsonObject photoObj = photoValue.toObject();
        pl::taxonomy::ObservationPhoto photo;
        photo.id = optId(photoObj.value(QStringLiteral("id"))).value_or(0);

        // Prefer an explicit sized field if the response included one (some
        // Photo shapes do, like default_photo's medium_url/etc.); the base
        // "url" iNat always includes is normally the smallest ("square").
        const QString base = photoObj.value(QStringLiteral("url")).toString();
        auto explicitUrl = [&](std::initializer_list<const char *> keys) -> QString {
            for (const char *key : keys) {
                const QString u = photoObj.value(QLatin1String(key)).toString();
                if (!u.isEmpty())
                    return u;
            }
            return {};
        };
        // Derives a different size from the default "url" via iNat's
        // size-suffix URL convention (".../photos/<id>/square.jpg" etc.).
        auto derivedUrl = [&](const char *targetSize) -> QString {
            for (const char *size : {"square", "small", "medium", "large", "original"}) {
                if (base.contains(QLatin1String(size)))
                    return QString(base).replace(QLatin1String(size),
                                                 QLatin1String(targetSize));
            }
            return {};
        };

        // Preview at "small" (240 px): the base "square" is only 75 px, which
        // looks blurry scaled up to the download grid's 192 px thumbnails.
        photo.previewUrl = explicitUrl({"small_url", "medium_url"});
        if (photo.previewUrl.isEmpty())
            photo.previewUrl = derivedUrl("small");
        if (photo.previewUrl.isEmpty())
            photo.previewUrl = explicitUrl({"square_url"});
        if (photo.previewUrl.isEmpty())
            photo.previewUrl = base;

        photo.downloadUrl = explicitUrl({"original_url", "large_url", "medium_url"});
        if (photo.downloadUrl.isEmpty())
            photo.downloadUrl = derivedUrl("original");
        if (photo.downloadUrl.isEmpty())
            photo.downloadUrl = base;

        if (!photo.previewUrl.isEmpty() || !photo.downloadUrl.isEmpty())
            o.photos.append(photo);
    }
    return o;
}

} // namespace pl::net::inat
