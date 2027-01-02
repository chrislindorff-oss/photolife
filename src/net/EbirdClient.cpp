#include "net/EbirdClient.h"

#include "net/HttpClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace pl::net {
namespace {
constexpr auto kBase = "https://api.ebird.org/v2/";

std::optional<QJsonArray> arrayOf(const QByteArray &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    return doc.isArray() ? std::optional<QJsonArray>(doc.array()) : std::nullopt;
}

QString unexpected()
{
    return EbirdClient::tr("eBird's answer couldn't be read");
}

// A species code goes into an address: letters and digits only.
bool isCode(const QString &code)
{
    return !code.isEmpty() && std::all_of(code.cbegin(), code.cend(), [](QChar c) {
        return c.unicode() < 128 && c.isLetterOrNumber();
    });
}

// eBird is told where to about 1 km.
QString around(double latitude, double longitude, int radiusKm)
{
    return QStringLiteral("lat=%1&lng=%2&dist=%3")
        .arg(latitude, 0, 'f', 2)
        .arg(longitude, 0, 'f', 2)
        .arg(std::clamp(radiusKm, 1, EbirdClient::kMaxRadiusKm));
}
} // namespace

EbirdClient::EbirdClient(HttpClient &http, QObject *parent) : QObject(parent), m_http(http) {}

bool EbirdClient::looksLikeKey(const QString &key)
{
    return !key.isEmpty() && !key.contains(QLatin1String("://")) && std::all_of(key.cbegin(), key.cend(), [](QChar c) {
        return c.unicode() > 32 && c.unicode() < 127;
    });
}

QString EbirdClient::tidyKey(const QString &pasted)
{
    QString key;
    for (const QChar c : pasted)
        if (c.isPrint() && !c.isSpace() && c != QLatin1Char('"') && c != QLatin1Char('\''))
            key += c;
    const QLatin1String header("x-ebirdapitoken");
    if (key.startsWith(header, Qt::CaseInsensitive)) {
        key = key.mid(header.size());
        if (key.startsWith(QLatin1Char(':')))
            key = key.mid(1);
    }
    return key;
}

QString EbirdClient::keyRefused()
{
    return tr("eBird didn't accept the key");
}

void EbirdClient::get(const QString &path, const QString &key, std::function<void(Outcome<QByteArray>)> done)
{
    m_http.getWithHeader(QUrl(QLatin1String(kBase) + path), "x-ebirdapitoken", key.toUtf8(),
                         [done = std::move(done)](HttpResponse resp) {
                             Outcome<QByteArray> out;
                             if (!resp.error.isEmpty())
                                 out.error = resp.error;
                             else if (resp.status == 401 || resp.status == 403)
                                 out.error = keyRefused();
                             else if (resp.status == 429)
                                 out.error = tr("eBird is busy: try again in a few minutes");
                             else if (!resp.ok())
                                 out.error = tr("eBird answered with error %1").arg(resp.status);
                             else
                                 out.value = resp.body;
                             done(std::move(out));
                         });
}

void EbirdClient::checkKey(const QString &key, std::function<void(Outcome<bool>)> done)
{
    get(QStringLiteral("ref/region/info/AU"), key.trimmed(), [done = std::move(done)](Outcome<QByteArray> got) {
        Outcome<bool> out;
        out.error = got.error;
        out.value = got.ok();
        done(std::move(out));
    });
}

void EbirdClient::hotspotsNear(double latitude, double longitude, int radiusKm,
                               std::function<void(Outcome<QList<EbirdHotspot>>)> done)
{
    get(QStringLiteral("ref/hotspot/geo?%1&fmt=json").arg(around(latitude, longitude, radiusKm)),
        m_key, [done = std::move(done)](Outcome<QByteArray> got) {
            Outcome<QList<EbirdHotspot>> out;
            out.error = got.error;
            if (got.ok()) {
                if (auto spots = parseEbirdHotspots(got.value))
                    out.value = *spots;
                else
                    out.error = unexpected();
            }
            done(std::move(out));
        });
}

void EbirdClient::speciesAt(const QString &hotspotId, std::function<void(Outcome<QStringList>)> done)
{
    if (!isEbirdLocation(hotspotId)) {
        Outcome<QStringList> out;
        out.error = unexpected();
        done(std::move(out));
        return;
    }
    get(QStringLiteral("product/spplist/") + hotspotId, m_key, [done = std::move(done)](Outcome<QByteArray> got) {
        Outcome<QStringList> out;
        out.error = got.error;
        if (got.ok()) {
            if (auto codes = parseEbirdCodes(got.value))
                out.value = *codes;
            else
                out.error = unexpected();
        }
        done(std::move(out));
    });
}

void EbirdClient::getReports(const QString &path, std::function<void(Outcome<QList<EbirdReport>>)> done)
{
    get(path, m_key, [done = std::move(done)](Outcome<QByteArray> got) {
        Outcome<QList<EbirdReport>> out;
        out.error = got.error;
        if (got.ok()) {
            if (auto reports = parseEbirdReports(got.value))
                out.value = *reports;
            else
                out.error = unexpected();
        }
        done(std::move(out));
    });
}

void EbirdClient::recentNear(double latitude, double longitude, int radiusKm,
                             std::function<void(Outcome<QList<EbirdReport>>)> done)
{
    getReports(QStringLiteral("data/obs/geo/recent?%1&back=%2").arg(around(latitude, longitude, radiusKm)).arg(kDaysBack),
               std::move(done));
}

void EbirdClient::recentAt(const QString &hotspotId, std::function<void(Outcome<QList<EbirdReport>>)> done)
{
    if (!isEbirdLocation(hotspotId)) {
        Outcome<QList<EbirdReport>> out;
        out.error = unexpected();
        done(std::move(out));
        return;
    }
    getReports(QStringLiteral("data/obs/%1/recent?back=%2").arg(hotspotId).arg(kDaysBack), std::move(done));
}

void EbirdClient::rareNear(double latitude, double longitude, int radiusKm,
                           std::function<void(Outcome<QList<EbirdReport>>)> done)
{
    getReports(QStringLiteral("data/obs/geo/recent/notable?%1&back=%2&detail=full")
                   .arg(around(latitude, longitude, radiusKm))
                   .arg(kDaysBack),
               std::move(done));
}

void EbirdClient::recentOf(const QString &code, double latitude, double longitude, int radiusKm,
                           std::function<void(Outcome<QList<EbirdReport>>)> done)
{
    if (!isCode(code)) {
        Outcome<QList<EbirdReport>> out;
        out.error = unexpected();
        done(std::move(out));
        return;
    }
    getReports(QStringLiteral("data/obs/geo/recent/%1?%2&back=%3")
                   .arg(code, around(latitude, longitude, radiusKm))
                   .arg(kDaysBack),
               std::move(done));
}

void EbirdClient::taxonomy(std::function<void(Outcome<QByteArray>)> done)
{
    get(QStringLiteral("ref/taxonomy/ebird?cat=species&fmt=json"), m_key, std::move(done));
}

std::optional<QList<EbirdHotspot>> parseEbirdHotspots(const QByteArray &json)
{
    const auto array = arrayOf(json);
    if (!array)
        return std::nullopt;
    QList<EbirdHotspot> out;
    for (const QJsonValue &v : *array) {
        const QJsonObject o = v.toObject();
        EbirdHotspot h;
        h.id = o.value(QLatin1String("locId")).toString();
        h.name = o.value(QLatin1String("locName")).toString().simplified();
        const QJsonValue lat = o.value(QLatin1String("lat")), lng = o.value(QLatin1String("lng"));
        h.species = o.value(QLatin1String("numSpeciesAllTime")).toInt();
        if (!isEbirdLocation(h.id) || h.name.isEmpty() || !lat.isDouble() || !lng.isDouble()
            || std::abs(lat.toDouble()) > 90 || std::abs(lng.toDouble()) > 180)
            continue;
        h.latitude = lat.toDouble();
        h.longitude = lng.toDouble();
        out << h;
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const EbirdHotspot &a, const EbirdHotspot &b) { return a.species > b.species; });
    return out;
}

std::optional<QStringList> parseEbirdCodes(const QByteArray &json)
{
    const auto array = arrayOf(json);
    if (!array)
        return std::nullopt;
    QStringList out;
    for (const QJsonValue &v : *array)
        if (v.isString())
            out << v.toString();
    return out;
}

std::optional<QList<EbirdSpecies>> parseEbirdSpecies(const QByteArray &json)
{
    const auto array = arrayOf(json);
    if (!array)
        return std::nullopt;
    QList<EbirdSpecies> out;
    out.reserve(array->size());
    for (const QJsonValue &v : *array) {
        const QJsonObject o = v.toObject();
        EbirdSpecies s{o.value(QLatin1String("speciesCode")).toString(), o.value(QLatin1String("sciName")).toString(),
                       o.value(QLatin1String("comName")).toString()};
        if (!s.code.isEmpty() && !s.scientificName.isEmpty())
            out << s;
    }
    return out;
}

std::optional<QList<EbirdReport>> parseEbirdReports(const QByteArray &json)
{
    const auto array = arrayOf(json);
    if (!array)
        return std::nullopt;
    QList<EbirdReport> out;
    for (const QJsonValue &v : *array) {
        const QJsonObject o = v.toObject();
        EbirdReport r;
        r.code = o.value(QLatin1String("speciesCode")).toString();
        r.scientificName = o.value(QLatin1String("sciName")).toString();
        r.commonName = o.value(QLatin1String("comName")).toString();
        r.locationId = o.value(QLatin1String("locId")).toString();
        r.place = o.value(QLatin1String("locName")).toString().simplified();
        r.personal = o.value(QLatin1String("locationPrivate")).toBool();
        const QJsonValue lat = o.value(QLatin1String("lat")), lng = o.value(QLatin1String("lng"));
        // "2027-01-02 16:35", or just the date.
        const QString when = o.value(QLatin1String("obsDt")).toString();
        r.when = QDateTime::fromString(when, QStringLiteral("yyyy-MM-dd HH:mm"));
        r.timed = r.when.isValid();
        if (!r.timed)
            r.when = QDate::fromString(when.left(10), Qt::ISODate).startOfDay();
        r.count = o.value(QLatin1String("howMany")).toInt();
        r.confirmed = o.value(QLatin1String("obsReviewed")).toBool() && o.value(QLatin1String("obsValid")).toBool();
        if (r.code.isEmpty() || !r.when.isValid() || !lat.isDouble() || !lng.isDouble() || std::abs(lat.toDouble()) > 90
            || std::abs(lng.toDouble()) > 180)
            continue;
        r.latitude = lat.toDouble();
        r.longitude = lng.toDouble();
        out << r;
    }
    std::stable_sort(out.begin(), out.end(), [](const EbirdReport &a, const EbirdReport &b) { return a.when > b.when; });
    return out;
}

bool isEbirdLocation(const QString &id)
{
    return id.size() > 1 && id.size() < 20 && id.at(0) == QLatin1Char('L')
           && std::all_of(id.cbegin() + 1, id.cend(), [](QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); });
}

QString ebirdHotspotUrl(const QString &id)
{
    return QLatin1String(kEbirdUrl) + QStringLiteral("/hotspot/") + id;
}

QString ebirdSpeciesUrl(const QString &code)
{
    return QLatin1String(kEbirdUrl) + QStringLiteral("/species/") + code;
}

} // namespace pl::net
