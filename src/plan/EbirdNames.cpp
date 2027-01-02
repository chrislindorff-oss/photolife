#include "plan/EbirdNames.h"

#include "app/AppHome.h"
#include "coverage/Photographed.h"
#include "net/EbirdClient.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

namespace pl::plan {
namespace {
constexpr int kKeepDays = 90;
constexpr int kChunk = 400;   // ids in one query

QString path()
{
    return QDir(AppHome::cacheDir()).filePath(QStringLiteral("ebird/names.json"));
}

QString folded(const QString &name)
{
    QString out;
    for (const QChar c : name.toLower())
        if (c.isLetterOrNumber())
            out += c;
    return out.replace(QLatin1String("grey"), QLatin1String("gray"));
}

// Whether a taxon's ancestry ("48460/1/2/355675/3/...") has birds in it.
bool isBird(const QString &ancestry)
{
    return ancestry.split(QLatin1Char('/')).contains(QLatin1String("3"));
}
} // namespace

bool EbirdNames::read(const QByteArray &json)
{
    const auto species = net::parseEbirdSpecies(json);
    if (!species || species->isEmpty())
        return false;
    m_byCode.clear();
    m_byScientific.clear();
    m_byCommon.clear();
    m_byScientific.reserve(species->size());
    m_byCommon.reserve(species->size());
    for (const net::EbirdSpecies &s : *species) {
        m_byCode.insert(s.code, {s.scientificName, s.commonName});
        m_byScientific.insert(s.scientificName.toLower(), s.code);
        m_byCommon.insert(folded(s.commonName), s.code);
    }
    return true;
}

bool EbirdNames::load()
{
    QFile f(path());
    return f.open(QIODevice::ReadOnly) && read(f.readAll());
}

bool EbirdNames::isFresh()
{
    const QFileInfo info(path());
    return info.exists() && info.lastModified().daysTo(QDateTime::currentDateTime()) < kKeepDays;
}

bool EbirdNames::take(const QByteArray &json)
{
    if (!read(json))
        return false;
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSaveFile f(path());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(json);
        f.commit();
    }
    return true;
}

QString EbirdNames::codeForScientific(const QString &name) const
{
    return m_byScientific.value(name.toLower());
}

QString EbirdNames::codeForCommon(const QString &name) const
{
    return name.isEmpty() ? QString() : m_byCommon.value(folded(name));
}

std::optional<EbirdNames::Names> EbirdNames::namesOf(const QString &code) const
{
    const auto it = m_byCode.constFind(code);
    return it == m_byCode.constEnd() ? std::nullopt : std::optional(*it);
}

QString EbirdNames::speciesCode(const QString &code, const QString &scientificName) const
{
    if (m_byCode.contains(code))
        return code;
    // "Petroica boodang boodang": its species. Not "x sp.", a hybrid or "a/b".
    const QStringList words = scientificName.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.size() < 3 || words.at(1) == QLatin1String("x") || scientificName.contains(QLatin1Char('/')) || scientificName.contains(QLatin1String(" x ")))
        return {};
    return codeForScientific(words.at(0) + QLatin1Char(' ') + words.at(1));
}

QSet<QString> photographedEbirdCodes(const QString &connectionName, const EbirdNames &names)
{
    QSet<QString> out;
    const QList<qint64> species = coverage::photographedSpecies(connectionName).keys();
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    if (!db.isOpen() || names.isEmpty())
        return out;
    for (qsizetype at = 0; at < species.size(); at += kChunk) {
        QStringList ids;
        for (qint64 id : species.mid(at, kChunk))
            ids << QString::number(id);
        QStringList left;   // birds eBird knows by another name
        QSqlQuery q(db);
        q.setForwardOnly(true);
        if (q.exec(QStringLiteral("SELECT id, name, common_name, ancestry FROM taxon WHERE inat_id IN (%1)")
                       .arg(ids.join(QLatin1Char(',')))))
            while (q.next()) {
                QString code = names.codeForScientific(q.value(1).toString());
                // Other names only for birds: a plant may share one.
                if (code.isEmpty() && isBird(q.value(3).toString())) {
                    code = names.codeForCommon(q.value(2).toString());
                    if (code.isEmpty())
                        left << q.value(0).toString();
                }
                if (!code.isEmpty())
                    out.insert(code);
            }
        if (left.isEmpty())
            continue;
        QSqlQuery other(db);
        other.setForwardOnly(true);
        if (other.exec(QStringLiteral("SELECT name FROM taxon_name WHERE taxon_id IN (%1)").arg(left.join(QLatin1Char(',')))))
            while (other.next()) {
                const QString name = other.value(0).toString();
                QString code = names.codeForScientific(name);
                if (code.isEmpty())
                    code = names.codeForCommon(name);
                if (!code.isEmpty())
                    out.insert(code);
            }
    }
    return out;
}

} // namespace pl::plan
