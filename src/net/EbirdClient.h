#pragma once

#include "net/INatClient.h"   // Outcome<T>

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace pl::net {

class HttpClient;

// A public birding hotspot, as eBird lists it.
struct EbirdHotspot
{
    QString id;     // "L2547512"
    QString name;
    double latitude = 0.0;
    double longitude = 0.0;
    int species = 0;   // ever recorded there, all years and months
};

// A bird species in eBird's taxonomy.
struct EbirdSpecies
{
    QString code;   // "scarob2"
    QString scientificName;
    QString commonName;
};

// A bird reported on eBird in the last 30 days: the newest report of it in an
// area, or at one place there.
struct EbirdReport
{
    QString code;
    QString scientificName;
    QString commonName;
    QString locationId;
    QString place;
    bool personal = false;   // a personal location (may be a home): its name isn't shown
    double latitude = 0.0;
    double longitude = 0.0;
    QDateTime when;
    bool timed = false;      // `when` has a time
    int count = 0;           // 0: not counted
    bool confirmed = false;  // reviewed and accepted (only the unusual are)
};

// eBird's API 2.0 (birds only), read only. Every user has a key of their own
// (setApiKey()), sent in a header and never in an address, a log or an error.
// Goes through an HttpClient of its own, so it's asked one thing at a time
// and never holds up iNaturalist. Its data is for non-commercial use, and
// "eBird.org" is credited wherever it's shown.
class EbirdClient : public QObject
{
    Q_OBJECT

public:
    static constexpr int kMaxRadiusKm = 50;
    static constexpr int kDaysBack = 30;   // as far back as reports go

    explicit EbirdClient(HttpClient &http, QObject *parent = nullptr);

    void setApiKey(const QString &key) { m_key = key.trimmed(); }
    bool hasApiKey() const { return !m_key.isEmpty(); }
    // Whether `key` could be one: eBird doesn't say what they're made of (some
    // have hyphens), so only what can't be sent, or is a web address, is out.
    static bool looksLikeKey(const QString &key);
    // A key as pasted, without what came along with it: spaces, line breaks,
    // invisible characters, quotes, or the "X-eBirdApiToken:" before it.
    static QString tidyKey(const QString &pasted);

    // The error of an answer eBird refused for its key (or the lack of one).
    static QString keyRefused();

    // Whether eBird takes `key`: true, or an error saying why not.
    void checkKey(const QString &key, std::function<void(Outcome<bool>)> done);
    // The hotspots within `radiusKm` (kMaxRadiusKm at most) of a point, the
    // most species first. eBird is told the point to about 1 km.
    void hotspotsNear(double latitude, double longitude, int radiusKm,
                      std::function<void(Outcome<QList<EbirdHotspot>>)> done);
    // The codes of every species ever recorded at a hotspot.
    void speciesAt(const QString &hotspotId, std::function<void(Outcome<QStringList>)> done);
    // The newest report of every bird within `radiusKm` in the last 30 days.
    void recentNear(double latitude, double longitude, int radiusKm,
                    std::function<void(Outcome<QList<EbirdReport>>)> done);
    // The same at one hotspot.
    void recentAt(const QString &hotspotId, std::function<void(Outcome<QList<EbirdReport>>)> done);
    // Those eBird calls notable there: rare, or out of season.
    void rareNear(double latitude, double longitude, int radiusKm,
                  std::function<void(Outcome<QList<EbirdReport>>)> done);
    // One bird's newest report at each place within `radiusKm`.
    void recentOf(const QString &code, double latitude, double longitude, int radiusKm,
                  std::function<void(Outcome<QList<EbirdReport>>)> done);
    // Every bird species, as eBird sends it (parseEbirdSpecies()); several MB.
    void taxonomy(std::function<void(Outcome<QByteArray>)> done);

private:
    void get(const QString &path, const QString &key, std::function<void(Outcome<QByteArray>)> done);

    void getReports(const QString &path, std::function<void(Outcome<QList<EbirdReport>>)> done);

    HttpClient &m_http;
    QString m_key;
};

// eBird's answers. nullopt: not what was expected.
std::optional<QList<EbirdHotspot>> parseEbirdHotspots(const QByteArray &json);
std::optional<QStringList> parseEbirdCodes(const QByteArray &json);
std::optional<QList<EbirdSpecies>> parseEbirdSpecies(const QByteArray &json);

// Newest first.
std::optional<QList<EbirdReport>> parseEbirdReports(const QByteArray &json);

// Whether `id` is a location's ("L123").
bool isEbirdLocation(const QString &id);
// A hotspot's page on eBird.org.
QString ebirdHotspotUrl(const QString &id);
// A species' page there.
QString ebirdSpeciesUrl(const QString &code);

inline constexpr const char *kEbirdUrl = "https://ebird.org";
inline constexpr const char *kEbirdKeyUrl = "https://ebird.org/api/keygen";
inline constexpr const char *kEbirdApiTermsUrl = "https://www.birds.cornell.edu/home/ebird-api-terms-of-use/";
inline constexpr const char *kEbirdDataTermsUrl = "https://www.birds.cornell.edu/home/ebird-data-access-terms-of-use";

} // namespace pl::net
