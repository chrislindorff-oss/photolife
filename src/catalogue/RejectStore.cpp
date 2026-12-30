#include "catalogue/RejectStore.h"

#include "organise/OrganiseSession.h"
#include "scan/CaptureRenamer.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace pl::catalogue {

RejectStore::RejectStore(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

QString RejectStore::notRejectedClause(const QString &idColumn)
{
    return QStringLiteral("NOT EXISTS (SELECT 1 FROM rejected_capture rj WHERE rj.capture_id = %1)").arg(idColumn);
}

QString RejectStore::rejectedClause(const QString &idColumn)
{
    return QStringLiteral("EXISTS (SELECT 1 FROM rejected_capture rj WHERE rj.capture_id = %1)").arg(idColumn);
}

QString RejectStore::renameKeepingName(int id, const QString &stem, QString *newBase)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery before(db);
    before.prepare(QStringLiteral("SELECT base_name, name_text, locality_text, organ_tags FROM capture WHERE id = ?"));
    before.addBindValue(id);
    if (!before.exec() || !before.next())
        return QStringLiteral("photo not found");
    const QString base = before.value(0).toString();
    if (newBase)
        *newBase = base;
    if (stem.isEmpty() || stem == base)
        return {};
    const scan::CaptureRenamer::Result r = scan::CaptureRenamer(m_connectionName).renameTo(id, stem);
    if (!r.renamed)
        return r.error.isEmpty() ? QString() : base + QStringLiteral(": ") + r.error;
    if (newBase)
        *newBase = r.newBaseName;
    QSqlQuery keepName(db);
    keepName.prepare(QStringLiteral("UPDATE capture SET name_text = ?, locality_text = ?, organ_tags = ? WHERE id = ?"));
    keepName.addBindValue(before.value(1));
    keepName.addBindValue(before.value(2));
    keepName.addBindValue(before.value(3));
    keepName.addBindValue(id);
    keepName.exec();
    return {};
}

RejectStore::Outcome RejectStore::reject(const QList<int> &captureIds, bool renameFiles)
{
    m_error.clear();
    Outcome out;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    for (int id : captureIds) {
        if (isRejected(id))
            continue;
        QVariant renamedFrom;
        if (renameFiles) {
            QSqlQuery base(db);
            base.prepare(QStringLiteral("SELECT base_name FROM capture WHERE id = ?"));
            base.addBindValue(id);
            if (base.exec() && base.next()) {
                const QString old = base.value(0).toString();
                QString now;
                const QString why = renameKeepingName(id, organise::OrganiseSession::rejectBase(old), &now);
                if (!why.isEmpty())
                    out.failures << why;
                else if (now != old) {
                    renamedFrom = old;
                    ++out.renamed;
                }
            }
        }
        QSqlQuery ins(db);
        ins.prepare(QStringLiteral("INSERT INTO rejected_capture (capture_id, renamed_from) VALUES (?, ?) "
                                   "ON CONFLICT(capture_id) DO NOTHING"));
        ins.addBindValue(id);
        ins.addBindValue(renamedFrom.isNull() ? QVariant(QMetaType::fromType<QString>()) : renamedFrom);
        if (!ins.exec()) {
            m_error = ins.lastError().text();
            continue;
        }
        out.changed += ins.numRowsAffected() > 0 ? 1 : 0;
    }
    return out;
}

RejectStore::Outcome RejectStore::keep(const QList<int> &captureIds)
{
    m_error.clear();
    Outcome out;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    for (int id : captureIds) {
        if (!isRejected(id))
            continue;
        if (const QString old = renamedFrom(id); !old.isEmpty()) {
            QString now;
            const QString why = renameKeepingName(id, old, &now);
            if (!why.isEmpty())
                out.failures << why;
            else
                ++out.renamed;
        }
        QSqlQuery del(db);
        del.prepare(QStringLiteral("DELETE FROM rejected_capture WHERE capture_id = ?"));
        del.addBindValue(id);
        if (!del.exec()) {
            m_error = del.lastError().text();
            continue;
        }
        out.changed += del.numRowsAffected() > 0 ? 1 : 0;
    }
    return out;
}

bool RejectStore::isRejected(int captureId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT 1 FROM rejected_capture WHERE capture_id = ?"));
    q.addBindValue(captureId);
    return q.exec() && q.next();
}

QSet<int> RejectStore::rejectedAmong(const QList<int> &captureIds) const
{
    QSet<int> out;
    for (int id : captureIds)
        if (isRejected(id))
            out.insert(id);
    return out;
}

QString RejectStore::renamedFrom(int captureId) const
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName, false));
    q.prepare(QStringLiteral("SELECT renamed_from FROM rejected_capture WHERE capture_id = ?"));
    q.addBindValue(captureId);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

} // namespace pl::catalogue
