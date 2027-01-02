#include "taxonomy/LifeGroups.h"

#include <QCoreApplication>
#include <QStringList>

namespace pl::taxonomy {

QList<LifeGroup> lifeGroups()
{
    return {{3, QT_TRANSLATE_NOOP("pl::LifeGroups", "Birds")},
            {47126, QT_TRANSLATE_NOOP("pl::LifeGroups", "Plants")},
            {47170, QT_TRANSLATE_NOOP("pl::LifeGroups", "Fungi")},
            {47158, QT_TRANSLATE_NOOP("pl::LifeGroups", "Insects")},
            {40151, QT_TRANSLATE_NOOP("pl::LifeGroups", "Mammals")},
            {26036, QT_TRANSLATE_NOOP("pl::LifeGroups", "Reptiles")},
            {20978, QT_TRANSLATE_NOOP("pl::LifeGroups", "Amphibians")},
            {47178, QT_TRANSLATE_NOOP("pl::LifeGroups", "Ray-finned fishes")},
            {47119, QT_TRANSLATE_NOOP("pl::LifeGroups", "Spiders and kin")},
            {47115, QT_TRANSLATE_NOOP("pl::LifeGroups", "Molluscs")}};
}

QString lifeGroupName(qint64 groupId)
{
    for (const LifeGroup &g : lifeGroups())
        if (g.inatId == groupId)
            return QCoreApplication::translate("pl::LifeGroups", g.name);
    return QCoreApplication::translate("pl::LifeGroups", "Other");
}

qint64 lifeGroupOf(qint64 inatId, const QList<qint64> &ancestorIds)
{
    for (const LifeGroup &g : lifeGroups())
        if (g.inatId == inatId || ancestorIds.contains(g.inatId))
            return g.inatId;
    return 0;
}

qint64 lifeGroupOf(qint64 inatId, const QString &ancestry)
{
    QList<qint64> ids;
    for (const QString &part : ancestry.split(QLatin1Char('/'), Qt::SkipEmptyParts))
        ids << part.toLongLong();
    return lifeGroupOf(inatId, ids);
}

} // namespace pl::taxonomy
