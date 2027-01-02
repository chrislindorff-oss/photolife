#include "inat/RegionCounter.h"

#include "app/AppHome.h"

#include "net/INatClient.h"
#include "taxonomy/LifeGroups.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSaveFile>

#include <algorithm>

namespace pl::inat {

int RegionCounts::recordedIn(qint64 group) const
{
    if (group != 0)
        return recorded.value(group);
    int rest = recorded.value(0);
    for (auto it = recorded.cbegin(); it != recorded.cend(); ++it)
        if (it.key() != 0)
            rest -= it.value();
    return std::max(0, rest);
}

QString RegionCounts::filePath(qint64 placeId)
{
    return QDir(AppHome::cacheDir())
        .filePath(QStringLiteral("region-counts/%1.json").arg(placeId));
}

bool RegionCounts::save() const
{
    if (!isValid())
        return false;
    const QString path = filePath(placeId);
    QDir().mkpath(QFileInfo(path).path());
    QJsonObject groups;
    for (auto it = recorded.cbegin(); it != recorded.cend(); ++it)
        groups.insert(QString::number(it.key()), it.value());
    const auto list = [](const QSet<qint64> &ids) {
        QJsonArray out;
        for (qint64 id : ids)
            out.append(id);
        return out;
    };
    const QJsonObject root{{QStringLiteral("place"), placeId},
                           {QStringLiteral("name"), placeName},
                           {QStringLiteral("countedAt"), countedAt.toUTC().toString(Qt::ISODate)},
                           {QStringLiteral("recorded"), groups},
                           {QStringLiteral("asked"), list(asked)},
                           {QStringLiteral("found"), list(found)}};
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(root).toJson(QJsonDocument::Compact)) > 0
        && file.commit();
}

std::optional<RegionCounts> RegionCounts::load(qint64 placeId)
{
    QFile file(filePath(placeId));
    if (placeId <= 0 || !file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    RegionCounts out;
    out.placeId = root.value(QStringLiteral("place")).toInteger();
    out.placeName = root.value(QStringLiteral("name")).toString();
    out.countedAt = QDateTime::fromString(root.value(QStringLiteral("countedAt")).toString(), Qt::ISODate);
    const QJsonObject groups = root.value(QStringLiteral("recorded")).toObject();
    for (auto it = groups.begin(); it != groups.end(); ++it)
        out.recorded.insert(it.key().toLongLong(), it.value().toInt());
    for (const QJsonValue &v : root.value(QStringLiteral("asked")).toArray())
        out.asked.insert(v.toInteger());
    for (const QJsonValue &v : root.value(QStringLiteral("found")).toArray())
        out.found.insert(v.toInteger());
    if (!out.isValid() || out.placeId != placeId || !out.recorded.contains(0))
        return std::nullopt;
    return out;
}

RegionCounter::RegionCounter(net::INatClient &inat, QObject *parent) : QObject(parent), m_inat(inat) {}

void RegionCounter::start(qint64 placeId, const QString &placeName, const QList<qint64> &species)
{
    if (m_running || placeId <= 0)
        return;
    m_counts = {};
    m_counts.placeId = placeId;
    m_counts.placeName = placeName;
    m_groups = {0};
    for (const taxonomy::LifeGroup &g : taxonomy::lifeGroups())
        m_groups << g.inatId;
    m_species = species;
    std::sort(m_species.begin(), m_species.end());   // the same questions each time
    m_done = 0;
    m_total = int(m_groups.size()) + int((m_species.size() + kBatch - 1) / kBatch);
    m_running = true;
    ++m_run;
    emit progress(0, m_total);
    next();
}

void RegionCounter::stop()
{
    ++m_run;
    m_running = false;
}

void RegionCounter::fail(const QString &error)
{
    m_running = false;
    emit failed(error);
}

void RegionCounter::next()
{
    QPointer<RegionCounter> self(this);
    const int run = m_run;
    if (!m_groups.isEmpty()) {
        const qint64 group = m_groups.takeFirst();
        m_inat.speciesRecorded(group > 0 ? QList<qint64>{group} : QList<qint64>{}, m_counts.placeId, 1,
                               [self, run, group](net::Outcome<net::SpeciesCountsPage> out) {
                                   if (!self || run != self->m_run)
                                       return;
                                   if (!out.ok())
                                       return self->fail(out.error);
                                   self->m_counts.recorded.insert(group, out.value.totalResults);
                                   emit self->progress(++self->m_done, self->m_total);
                                   if (self && run == self->m_run)   // not stopped by whoever heard that
                                       self->next();
                               });
        return;
    }
    if (!m_species.isEmpty()) {
        const QList<qint64> batch = m_species.mid(0, kBatch);
        m_species = m_species.mid(batch.size());
        m_inat.speciesRecorded(batch, m_counts.placeId, 500,
                               [self, run, batch](net::Outcome<net::SpeciesCountsPage> out) {
                                   if (!self || run != self->m_run)
                                       return;
                                   if (!out.ok())
                                       return self->fail(out.error);
                                   const QSet<qint64> asked(batch.cbegin(), batch.cend());
                                   self->m_counts.asked.unite(asked);
                                   for (const net::SpeciesCount &c : out.value.results) {
                                       // Itself, or one below it.
                                       if (asked.contains(c.taxon.inatId))
                                           self->m_counts.found.insert(c.taxon.inatId);
                                       for (qint64 a : c.ancestorIds)
                                           if (asked.contains(a))
                                               self->m_counts.found.insert(a);
                                   }
                                   emit self->progress(++self->m_done, self->m_total);
                                   if (self && run == self->m_run)   // not stopped by whoever heard that
                                       self->next();
                               });
        return;
    }
    m_counts.countedAt = QDateTime::currentDateTimeUtc();
    m_counts.save();
    m_running = false;
    emit finished(m_counts);
}

} // namespace pl::inat
