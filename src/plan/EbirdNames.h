#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>

#include <optional>

namespace pl::plan {

// eBird's bird names, to tell which birds on its lists you've photographed.
// One copy is kept in the cache folder, fetched again after 90 days; it's
// never part of the catalogue or shared.
class EbirdNames
{
public:
    // The copy kept; false when there's none, or it can't be read.
    bool load();
    // Kept less than 90 days ago.
    static bool isFresh();
    // Reads eBird's answer and keeps it in place of the last; false (nothing
    // kept) when it isn't one.
    bool take(const QByteArray &json);

    bool isEmpty() const { return m_byScientific.isEmpty(); }
    // The species code, or empty. A common name is matched without its
    // capitals, hyphens, apostrophes or grey/gray.
    QString codeForScientific(const QString &name) const;
    QString codeForCommon(const QString &name) const;

    // A code's names; nullopt when it isn't a species (a hybrid, "gull sp.").
    struct Names
    {
        QString scientific;
        QString common;
    };
    std::optional<Names> namesOf(const QString &code) const;
    // The species a report is of: its own code, or a subspecies' species.
    QString speciesCode(const QString &code, const QString &scientificName) const;

private:
    bool read(const QByteArray &json);

    QHash<QString, Names> m_byCode;

    QHash<QString, QString> m_byScientific;
    QHash<QString, QString> m_byCommon;
};

// The eBird codes of the birds you've photographed: by scientific name, else
// common name, else any other name kept for them. Read-only.
QSet<QString> photographedEbirdCodes(const QString &connectionName, const EbirdNames &names);

} // namespace pl::plan
