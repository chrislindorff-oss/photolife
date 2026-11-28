#include "ui/FeatureMode.h"

#include "settings/Settings.h"

#include <QSqlDatabase>
#include <QSqlQuery>

namespace pl {

bool defaultAdvancedFeatures(const QString &connectionName, const Settings &settings)
{
    if (!settings.inatUsername().isEmpty())
        return true;
    for (const Settings::CatalogueProfile &p : settings.profiles()) {
        if (p.server)
            return true;
    }
    QSqlQuery q(QSqlDatabase::database(connectionName, false));
    for (const char *table : {"capture", "project"}) {
        if (q.exec(QStringLiteral("SELECT 1 FROM %1 LIMIT 1").arg(QLatin1String(table))) && q.next())
            return true;
    }
    return false;
}

} // namespace pl
