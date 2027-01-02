#pragma once

#include <QHash>
#include <QString>

namespace pl::coverage {

// The species the catalogue knows, and the way up to them from subspecies,
// varieties and forms. Read-only; SQLite and PostgreSQL alike.
class SpeciesIndex
{
public:
    struct Entry
    {
        qint64 parent = 0;
        int level = 0;      // iNaturalist's rank level: 10 is species, lower is below it
        QString name;       // with names only
        QString commonName;
        QString ancestry;
    };

    // Names and ancestries are left out unless asked for: they're most of it.
    bool load(const QString &connectionName, bool withNames = false);

    // The species `id` counts for: itself, or the species above it (the taxon
    // itself when that isn't stored). 0: above species, or not known.
    qint64 speciesOf(qint64 id) const;

    bool contains(qint64 id) const { return m_taxa.contains(id); }
    Entry entry(qint64 id) const { return m_taxa.value(id); }

private:
    QHash<qint64, Entry> m_taxa;   // species and below
};

} // namespace pl::coverage
