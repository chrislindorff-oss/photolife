#pragma once

#include <QList>
#include <QString>
#include <QtGlobal>

namespace pl::taxonomy {

// The groups people think of nature in -- birds, plants, insects -- as
// iNaturalist taxa: the Trip Planner's "Look for" and the Stats page's
// groups. None contains another.
struct LifeGroup
{
    qint64 inatId = 0;
    const char *name = nullptr;   // translate with lifeGroupName()
};
QList<LifeGroup> lifeGroups();

// "Birds"; "Other" for 0 (or a taxon that isn't one of the groups).
QString lifeGroupName(qint64 groupId);

// The group a taxon is in, by its own id and its ancestors'; 0: none of them.
qint64 lifeGroupOf(qint64 inatId, const QList<qint64> &ancestorIds);
// From taxon.ancestry ("48460/1/2/355675/3").
qint64 lifeGroupOf(qint64 inatId, const QString &ancestry);

} // namespace pl::taxonomy
