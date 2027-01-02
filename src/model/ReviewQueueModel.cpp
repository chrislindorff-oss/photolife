#include "model/ReviewQueueModel.h"

#include "catalogue/RejectStore.h"
#include "db/Database.h"
#include "thumb/ThumbnailCache.h"

#include "ui/ThemeManager.h"

#include <QPainter>
#include <QPixmap>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStringList>

#include <algorithm>

namespace pl::model {
namespace {

constexpr int kThumbPx = pl::thumb::ThumbnailCache::kGridPx;

QIcon makePlaceholder()
{
    QPixmap pm(kThumbPx, kThumbPx);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(pl::ThemeManager::instance().colors().placeholder);   // shows on light and dark
    p.drawRoundedRect(pm.rect().adjusted(24, 24, -24, -24), 8, 8);
    return QIcon(pm);
}

} // namespace

ReviewQueueModel::ReviewQueueModel(pl::Database &db, pl::thumb::ThumbnailCache &thumbs,
                                   QObject *parent)
    : QAbstractListModel(parent), m_db(db), m_thumbs(thumbs), m_placeholder(makePlaceholder())
{
    connect(&m_thumbs, &pl::thumb::ThumbnailCache::ready,
            this, &ReviewQueueModel::onThumbnailReady);
    // A theme change redraws the tiles still waiting for their photo.
    connect(&pl::ThemeManager::instance(), &pl::ThemeManager::themeChanged, this, [this] {
        m_placeholder = makePlaceholder();
        if (const int rows = rowCount(); rows > 0)
            emit dataChanged(index(0, 0), index(rows - 1, 0), {Qt::DecorationRole});
    });
}

int ReviewQueueModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant ReviewQueueModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows.at(index.row());

    switch (role) {
    case Qt::DisplayRole:
        return row.nameText.isEmpty() ? row.baseName : row.nameText;
    case Qt::ToolTipRole: {
        QString tip = row.folderPath;
        if (!row.guessName.isEmpty())
            tip += QStringLiteral("\nguess: %1 (%2%)")
                       .arg(row.guessName)
                       .arg(int(row.confidence * 100));
        if (!row.note.isEmpty())
            tip += QStringLiteral("\n%1").arg(row.note);
        return tip;
    }
    case Qt::DecorationRole: {
        if (row.previewPath.isEmpty())
            return m_placeholder;
        const QPixmap pm = m_thumbs.thumbnail(row.previewHash, row.previewPath, kThumbPx);
        return pm.isNull() ? m_placeholder : QIcon(pm);
    }
    case CaptureIdRole:      return row.id;
    case FolderIdRole:       return row.folderId;
    case FolderPathRole:     return row.folderPath;
    case BaseNameRole:       return row.baseName;
    case NameTextRole:       return row.nameText;
    case PreviewPathRole:    return row.previewPath;
    case GuessNameRole:      return row.guessName;
    case GuessInatIdRole:    return row.guessInatId;
    case ConfidenceRole:     return row.confidence;
    case NoteRole:           return row.note;
    case QualifierRole:      return row.qualifier;
    case SearchTextRole:
        return QStringList{row.nameText, row.baseName, row.folderPath, row.guessName, row.guessCommon}
            .join(QLatin1Char(' '));
    case HasCandidateRole:   return row.guessInatId > 0;
    case CapturedOnRole:     return row.capturedOn;
    case SuggestedRole:      return row.suggested;
    case CapturedAtRole:     return row.capturedAt;
    case PreviewHashRole:    return row.previewHash;
    case GuessCommonNameRole: return row.guessCommon;
    default:                 return {};
    }
}

void ReviewQueueModel::reload()
{
    beginResetModel();
    m_rows.clear();
    m_rowsByHash.clear();
    m_goneHere.clear();

    if (m_db.isOpen()) {
        QSqlQuery q(QSqlDatabase::database(m_db.connectionName(), false));
        q.setForwardOnly(true);
        q.exec(QStringLiteral(
            "SELECT c.id, c.folder_id, f.path, c.base_name, c.name_text, "
            "  (SELECT r.path FROM rendition r WHERE r.capture_id = c.id "
            "     ORDER BY (r.kind='raw'), r.id LIMIT 1), "
            "  (SELECT r.content_hash FROM rendition r WHERE r.capture_id = c.id "
            "     ORDER BY (r.kind='raw'), r.id LIMIT 1), "
            "  m.confidence, m.note, m.qualifier, t.name, t.inat_id, c.captured_on, m.decided_by, t.common_name "
            "FROM capture c JOIN folder f ON f.id = c.folder_id "
            "LEFT JOIN capture_match m ON m.id = ("
            "   SELECT id FROM capture_match WHERE capture_id = c.id "
            "   ORDER BY (decided_by='user') DESC, confidence DESC LIMIT 1) "
            "LEFT JOIN taxon t ON t.id = m.taxon_id "
            "WHERE (m.status IS NULL OR m.status = 'pending') AND ")
            + catalogue::RejectStore::notRejectedClause(QStringLiteral("c.id"))
            + QStringLiteral(" ORDER BY f.path, c.base_name"));

        while (q.next()) {
            Row row;
            row.id = q.value(0).toLongLong();
            if (m_gone.contains(row.id)) {
                m_goneHere.insert(row.id);
                continue;
            }
            row.folderId = q.value(1).toInt();
            row.folderPath = q.value(2).toString();
            row.baseName = q.value(3).toString();
            row.nameText = q.value(4).toString();
            row.previewPath = q.value(5).toString();
            row.previewHash = q.value(6).toString();
            row.confidence = q.value(7).toDouble();
            row.note = q.value(8).toString();
            row.qualifier = q.value(9).toString();
            row.guessName = q.value(10).toString();
            row.guessInatId = q.value(11).toLongLong();
            QString when = q.value(12).toString().left(19);
            row.capturedOn = QDate::fromString(when.left(10), Qt::ISODate);
            if (when.size() > 10)   // a time, not just the day
                row.capturedAt = QDateTime::fromString(when.replace(QLatin1Char(' '), QLatin1Char('T')), Qt::ISODate);
            row.guessCommon = q.value(14).toString();
            row.suggested = q.value(13).toString() == QLatin1String("vision");
            if (!row.previewHash.isEmpty())
                m_rowsByHash[row.previewHash].append(int(m_rows.size()));
            m_rows.append(std::move(row));
        }
    }

    endResetModel();
}

bool ReviewQueueModel::setGone(const QSet<qint64> &captureIds)
{
    m_gone = captureIds;
    // Any on show that are gone now, or left out that are back?
    const bool changed = std::any_of(m_rows.cbegin(), m_rows.cend(),
                                     [this](const Row &row) { return m_gone.contains(row.id); })
                         || std::any_of(m_goneHere.cbegin(), m_goneHere.cend(),
                                        [this](qint64 id) { return !m_gone.contains(id); });
    if (changed)
        reload();
    return changed;
}

QList<qint64> ReviewQueueModel::captureIds(bool withGone) const
{
    QList<qint64> ids;
    ids.reserve(m_rows.size());
    for (const Row &row : m_rows)
        ids << row.id;
    if (withGone)
        ids.append(QList<qint64>(m_goneHere.cbegin(), m_goneHere.cend()));
    return ids;
}

void ReviewQueueModel::dropCapture(qint64 captureId)
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows.at(i).id != captureId)
            continue;
        beginRemoveRows({}, i, i);
        m_rows.removeAt(i);
        m_rowsByHash.clear();
        for (int r = 0; r < m_rows.size(); ++r) {
            if (!m_rows.at(r).previewHash.isEmpty())
                m_rowsByHash[m_rows.at(r).previewHash].append(r);
        }
        endRemoveRows();
        return;
    }
}

void ReviewQueueModel::dropCaptures(const QSet<qint64> &captureIds)
{
    if (captureIds.isEmpty())
        return;
    if (captureIds.size() == 1) {
        dropCapture(*captureIds.cbegin());
        return;
    }
    beginResetModel();
    m_rows.removeIf([&](const Row &row) { return captureIds.contains(row.id); });
    m_rowsByHash.clear();
    for (int r = 0; r < m_rows.size(); ++r) {
        if (!m_rows.at(r).previewHash.isEmpty())
            m_rowsByHash[m_rows.at(r).previewHash].append(r);
    }
    endResetModel();
}

int ReviewQueueModel::noCandidateCount() const
{
    int n = 0;
    for (const Row &row : m_rows) {
        if (row.guessInatId <= 0)
            ++n;
    }
    return n;
}

int ReviewQueueModel::pendingInFolder(int folderId) const
{
    int n = 0;
    for (const Row &row : m_rows) {
        if (row.folderId == folderId)
            ++n;
    }
    return n;
}

int ReviewQueueModel::pendingUnderFolder(const QString &folderPath) const
{
    int n = 0;
    const QString prefix = folderPath + QLatin1Char('/');
    for (const Row &row : m_rows) {
        if (row.folderPath == folderPath || row.folderPath.startsWith(prefix))
            ++n;
    }
    return n;
}

void ReviewQueueModel::onThumbnailReady(const QString &contentHash, int longestEdge)
{
    if (longestEdge != kThumbPx)
        return;
    const auto it = m_rowsByHash.constFind(contentHash);
    if (it == m_rowsByHash.constEnd())
        return;
    for (int r : *it) {
        const QModelIndex idx = index(r);
        emit dataChanged(idx, idx, {Qt::DecorationRole});
    }
}

} // namespace pl::model
