#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include <optional>

namespace pl::net {
class INatClient;
}

namespace pl::inat {

// How many species iNaturalist has recorded in a place, in all and in each
// life group, and which of the species you've photographed are among them.
struct RegionCounts
{
    qint64 placeId = 0;
    QString placeName;
    QDateTime countedAt;
    QHash<qint64, int> recorded;   // by taxonomy::lifeGroups() id; 0: every species
    QSet<qint64> asked;            // the species asked about
    QSet<qint64> found;            // those recorded there

    bool isValid() const { return placeId > 0 && countedAt.isValid(); }
    // Recorded there in `group`; for 0 (Other), what the groups leave over.
    int recordedIn(qint64 group) const;

    // Kept in the cache folder, by place. Only complete counts are saved.
    bool save() const;
    static std::optional<RegionCounts> load(qint64 placeId);
    static QString filePath(qint64 placeId);
};

// Asks iNaturalist for them: one small request for each group, then your
// species a batch at a time -- some twenty requests, where the region's whole
// list would be many large pages. Nothing is kept of a count that's stopped
// or fails. Drive it from the INatClient's thread.
class RegionCounter : public QObject
{
    Q_OBJECT

public:
    static constexpr int kBatch = 200;   // species asked about at once

    explicit RegionCounter(net::INatClient &inat, QObject *parent = nullptr);

    void start(qint64 placeId, const QString &placeName, const QList<qint64> &species);
    void stop();   // no finished(): it just ends
    bool isRunning() const { return m_running; }
    qint64 placeId() const { return m_counts.placeId; }

signals:
    void progress(int done, int total);
    void finished(const pl::inat::RegionCounts &counts);
    void failed(const QString &error);

private:
    void next();
    void fail(const QString &error);

    net::INatClient &m_inat;
    RegionCounts m_counts;
    QList<qint64> m_groups;    // still to ask; 0: every species
    QList<qint64> m_species;   // still to ask
    int m_done = 0;
    int m_total = 0;
    int m_run = 0;             // a late answer to a stopped count is dropped
    bool m_running = false;
};

} // namespace pl::inat
