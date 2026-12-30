#include "model/CaptureListModel.h"

#include "catalogue/RejectStore.h"
#include "util/TaxonNames.h"

#include "scan/CatalogueMaintenance.h"

#include <algorithm>

#include "geo/SavedPlaces.h"

#include "db/Database.h"

#include <QCoreApplication>
#include "thumb/ThumbnailCache.h"

#include "ui/ThemeManager.h"

#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <QSqlDatabase>
#include <QFileInfo>
#include <QSqlQuery>
#include <QStringList>
#include <QThread>

namespace pl::model {
namespace {

constexpr int kThumbPx = pl::thumb::ThumbnailCache::kGridPx;

bool registerMetaTypes()
{
    qRegisterMetaType<pl::model::CaptureListModel::QueryParams>(
        "pl::model::CaptureListModel::QueryParams");
    qRegisterMetaType<QList<pl::model::CaptureListModel::Row>>(
        "QList<pl::model::CaptureListModel::Row>");
    return true;
}
const bool kMetaTypesRegistered = registerMetaTypes();

QIcon makePlaceholder()
{
    QPixmap pm(kThumbPx, kThumbPx);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(pl::ThemeManager::instance().colors().placeholder);   // shows on light and dark
    p.drawRoundedRect(pm.rect().adjusted(24, 24, -24, -24), 8, 8);
    p.end();
    return QIcon(pm);
}

} // namespace

// Runs fetchRows() on its own thread with its own catalogue connection, so a
// tree click's query never blocks the GUI thread -- important once the
// catalogue is a shared Postgres connection where each round trip can be tens
// of milliseconds. Persistent (not one-shot like ScanService/MatchService's
// workers): tree clicks are frequent, so a fresh connection per click would
// undercut the point of the fix.
class CaptureListModel::Worker : public QObject
{
    Q_OBJECT

public:
    explicit Worker(CatalogueDescriptor descriptor) : m_descriptor(std::move(descriptor)) {}

public slots:
    void run(quint64 generation, pl::model::CaptureListModel::QueryParams params)
    {
        if (!m_db.isOpen() && !m_db.open(m_descriptor))
            return;
        const QList<CaptureListModel::Row> rows = CaptureListModel::fetchRows(
            QSqlDatabase::database(m_db.connectionName(), false), params);
        emit rowsReady(generation, rows);
    }

    // Closes the connection while still running on this worker's own thread
    // -- Qt's SQL drivers tie a connection to the thread that opened it, and
    // closing/destroying it from elsewhere (e.g. the model's destructor,
    // running on the GUI thread, deleting this Worker after the thread has
    // already stopped) trips "database does not belong to the calling
    // thread". Invoked with a blocking queued connection just before the
    // model tears the worker thread down.
    void shutdown() { m_db.close(); }

signals:
    void rowsReady(quint64 generation, QList<pl::model::CaptureListModel::Row> rows);

private:
    CatalogueDescriptor m_descriptor;
    Database m_db;
};

CaptureListModel::CaptureListModel(pl::Database &db, pl::thumb::ThumbnailCache &thumbs,
                                   QObject *parent)
    : QAbstractListModel(parent), m_db(db), m_thumbs(thumbs), m_placeholder(makePlaceholder())
{
    Q_UNUSED(kMetaTypesRegistered);
    connect(&m_thumbs, &pl::thumb::ThumbnailCache::ready,
            this, &CaptureListModel::onThumbnailReady);
    // A theme change redraws the tiles still waiting for their photo.
    connect(&pl::ThemeManager::instance(), &pl::ThemeManager::themeChanged, this, [this] {
        m_placeholder = makePlaceholder();
        if (const int rows = rowCount(); rows > 0)
            emit dataChanged(index(0, 0), index(rows - 1, 0), {Qt::DecorationRole});
    });
}

CaptureListModel::~CaptureListModel()
{
    if (m_workerThread) {
        if (m_worker)
            QMetaObject::invokeMethod(m_worker, "shutdown", Qt::BlockingQueuedConnection);
        m_workerThread->quit();
        m_workerThread->wait();
    }
    delete m_worker;
    delete m_workerThread;
}

int CaptureListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QHash<int, QByteArray> CaptureListModel::roleNames() const
{
    return {
        {IdRole, "captureId"},
        {NameRole, "name"},
        {FolderPathRole, "folderPath"},
        {CapturedOnRole, "capturedOn"},
        {DateSourceRole, "dateSource"},
        {PreviewPathRole, "previewPath"},
        {MatchStatusRole, "matchStatus"},
        {MatchedNameRole, "matchedName"},
        {MatchedCommonNameRole, "matchedCommonName"},
        {RunSizeRole, "runSize"},
        {DisplayNameRole, "displayName"},
        {ExtRole, "ext"},
        {HasGpsRole, "hasGps"},
        {LatitudeRole, "latitude"},
        {LongitudeRole, "longitude"},
        {IsBestShotRole, "isBestShot"},
        {ShowFileTypeBadgeRole, "showFileTypeBadge"},
        {FullCaptionRole, "fullCaption"},
        {LocalityRole, "locality"},
        {MatchedTaxonInatIdRole, "matchedTaxonInatId"},
        {PreviewIsRawRole, "previewIsRaw"},
        {FileMissingRole, "fileMissing"},
        {RejectedRole, "rejected"},
    };
}

QVariant CaptureListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};

    const Row &row = m_rows.at(index.row());
    const QString displayName = row.name.isEmpty() ? row.baseName : row.name;

    // Shared field composition: `includeFileType` is false for the grid
    // caption (file type is drawn as an on-image badge there instead) and
    // true for the full-size viewer, which has room for it as plain text.
    auto compose = [&](bool includeFileType) {
        QStringList lines;
        if ((m_captionFields & CaptionName) && !displayName.isEmpty())
            lines << displayName;
        // Both names, in the order chosen (the delegate puts the scientific one in italics).
        if ((m_captionFields & CaptionTaxon) && !row.matchedName.isEmpty())
            lines << names::plain(row.matchedName, row.matchedCommonName);
        if ((m_captionFields & CaptionDate) && !row.capturedOn.isEmpty())
            lines << row.capturedOn.left(10);
        if ((m_captionFields & CaptionFilename) && !row.baseName.isEmpty())
            lines << row.baseName;
        if ((m_captionFields & CaptionLocality) && !row.locality.isEmpty())
            lines << row.locality;
        if (includeFileType && (m_captionFields & CaptionFileType) && !row.ext.isEmpty())
            lines << row.ext.toUpper();
        return lines.join(QLatin1Char('\n'));
    };

    switch (role) {
    case Qt::DisplayRole:
        return compose(false);
    case FullCaptionRole:
        return compose(true);
    case Qt::ToolTipRole: {
        QString tip = row.folderPath;
        if (!row.capturedOn.isEmpty())
            tip += QStringLiteral("\n%1 (%2)").arg(row.capturedOn, row.dateSource);
        if (!row.matchedName.isEmpty())
            tip += QStringLiteral("\n→ %1 (%2)").arg(names::plain(row.matchedName, row.matchedCommonName),
                                                     row.matchStatus);
        else if (!row.matchStatus.isEmpty())
            tip += QStringLiteral("\n%1").arg(row.matchStatus);
        tip += row.hasGps ? QStringLiteral("\nGPS: %1, %2")
                                .arg(row.latitude, 0, 'f', 5)
                                .arg(row.longitude, 0, 'f', 5)
                          : QStringLiteral("\nGPS: no");
        if (row.runExtra > 0)
            tip += QCoreApplication::translate("pl::model::CaptureListModel",
                                               "\nUnsorted: 1 of %1 shots in this run (the others aren't catalogued "
                                               "until the folder is sorted)")
                       .arg(row.runExtra + 1);
        return tip;
    }
    case Qt::DecorationRole: {
        if (row.previewPath.isEmpty())
            return m_placeholder;
        const QPixmap pm = m_thumbs.thumbnail(row.previewHash, row.previewPath, kThumbPx);
        return pm.isNull() ? m_placeholder : QIcon(pm);
    }
    case IdRole:
        return row.id;
    case NameRole:
        return row.name;
    case FolderPathRole:
        return row.folderPath;
    case CapturedOnRole:
        return row.capturedOn;
    case DateSourceRole:
        return row.dateSource;
    case PreviewPathRole:
        return row.previewPath;
    case MatchStatusRole:
        return row.matchStatus;
    case MatchedNameRole:
        return row.matchedName;
    case DisplayNameRole:
        return displayName;
    case ExtRole:
        return row.ext;
    case HasGpsRole:
        return row.hasGps;
    case LatitudeRole:
        return row.latitude;
    case LongitudeRole:
        return row.longitude;
    case IsBestShotRole:
        return row.isBestShot;
    case ShowFileTypeBadgeRole:
        return (m_captionFields & CaptionFileType) != 0;
    case LocalityRole:
        return row.locality;
    case MatchedTaxonInatIdRole:
        return row.matchedTaxonInatId;
    case PreviewIsRawRole:
        return row.previewIsRaw;
    case RunSizeRole:
        return row.runExtra > 0 ? row.runExtra + 1 : 0;
    case MatchedCommonNameRole:
        return row.matchedCommonName;
    case PreviewHashRole:
        return row.previewHash;
    case FileMissingRole:
        return fileMissing(row);
    case RejectedRole:
        return row.isRejected;
    case PlaceholderShownRole:
        return row.previewPath.isEmpty() || m_thumbs.thumbnail(row.previewHash, row.previewPath, kThumbPx).isNull();
    default:
        return {};
    }
}

void CaptureListModel::setStatusFilter(const QString &status)
{
    if (m_statusFilter == status)
        return;
    m_statusFilter = status;
    reload();
}

void CaptureListModel::setTaxonScope(qint64 taxonInatId)
{
    const bool hadSet = !m_taxonSet.isEmpty();
    m_taxonSet.clear();
    if (m_taxonScope == taxonInatId && !hadSet)
        return;
    m_taxonScope = taxonInatId;
    reloadAsync();
}

void CaptureListModel::setProjectScope(int projectId)
{
    const int normalised = projectId > 0 ? projectId : 0;
    if (m_projectScope == normalised)
        return;
    m_projectScope = normalised;
    reloadAsync();
}

void CaptureListModel::setScope(int projectId, qint64 taxonInatId)
{
    const bool hadSet = !m_taxonSet.isEmpty();
    m_taxonSet.clear();
    const int normalised = projectId > 0 ? projectId : 0;
    if (m_projectScope == normalised && m_taxonScope == taxonInatId && !hadSet)
        return;
    m_projectScope = normalised;
    m_taxonScope = taxonInatId;
    reloadAsync();
}

void CaptureListModel::setTaxonSetScope(int projectId, const QList<qint64> &taxonInatIds)
{
    const int normalised = projectId > 0 ? projectId : 0;
    if (m_projectScope == normalised && m_taxonScope == 0 && m_taxonSet == taxonInatIds)
        return;
    m_projectScope = normalised;
    m_taxonScope = 0;
    m_taxonSet = taxonInatIds;
    reloadAsync();
}

void CaptureListModel::setBestShotOnly(bool on)
{
    if (m_bestShotOnly == on)
        return;
    m_bestShotOnly = on;
    reload();
}

void CaptureListModel::setGpsFilter(GpsFilter filter)
{
    if (m_gpsFilter == filter)
        return;
    m_gpsFilter = filter;
    reloadAsync();
}

void CaptureListModel::setAreaFilter(std::optional<geo::GeoBox> area)
{
    const auto same = [](const geo::GeoBox &a, const geo::GeoBox &b) {
        return a.swLat == b.swLat && a.swLng == b.swLng && a.neLat == b.neLat && a.neLng == b.neLng;
    };
    if (m_area.has_value() == area.has_value() && (!area || same(*m_area, *area)))
        return;
    m_area = area;
    reloadAsync();
}

void CaptureListModel::setPhotoFilter(const coverage::PhotoFilter &filter)
{
    if (m_photoFilter == filter)
        return;
    m_photoFilter = filter;
    reloadAsync();
}

void CaptureListModel::setTodoFilter(int flags)
{
    if (m_todoFilter == flags)
        return;
    m_todoFilter = flags;
    reloadAsync();
}

namespace {
QSet<QString> &onlineOnlyPaths()
{
    static QSet<QString> paths;
    return paths;
}
} // namespace

void CaptureListModel::setOnlineOnly(const QSet<QString> &paths)
{
    onlineOnlyPaths() = paths;
}

QString CaptureListModel::todoClause(int flags, const QList<int> &missing)
{
    const QString named = QStringLiteral("match_status IN ('auto', 'confirmed') AND matched_id IS NOT NULL");
    QStringList any;
    if (flags & TodoUnnamed)   // rejected ones are decided: there's nothing to name them
        any << QStringLiteral("(match_status IS NULL OR match_status = 'pending' OR matched_id IS NULL) "
                              "AND (match_status IS NULL OR match_status <> 'rejected')");
    if (flags & TodoToUpload)
        // Not linked to an observation, and not marked as on iNaturalist
        // (Already on iNaturalist?, or by hand).
        any << named + QStringLiteral(" AND latitude IS NOT NULL AND longitude IS NOT NULL "
                                      "AND inat_observation_id IS NULL AND NOT EXISTS (SELECT 1 FROM "
                                      "capture_inat_status s WHERE s.capture_id = id AND s.status = 'on_inat') "
                                      // Unsorted folders: culled and sorted first.
                                      "AND NOT in_unsorted");
    if (flags & TodoNoLocation)
        any << QStringLiteral("latitude IS NULL OR longitude IS NULL");
    if (flags & TodoNotInTree)
        any << named + QStringLiteral(" AND NOT EXISTS (SELECT 1 FROM project_taxon pt "
                                      "WHERE pt.taxon_id = matched_id)");
    if (flags & TodoMissing) {
        QStringList ids;
        ids.reserve(missing.size());
        for (int id : missing)
            ids << QString::number(id);
        any << (ids.isEmpty() ? QStringLiteral("1 = 0")
                              : QStringLiteral("id IN (%1)").arg(ids.join(QLatin1Char(','))));
    }
    if (any.isEmpty())
        return {};
    return QStringLiteral("((") + any.join(QStringLiteral(") OR (")) + QStringLiteral("))");
}

void CaptureListModel::setSearch(const QString &text)
{
    const QString simplified = text.simplified();
    if (m_search == simplified)
        return;
    m_search = simplified;
    reloadAsync();
}

QString CaptureListModel::searchClause(const QString &search, QStringList *binds)
{
    static const QStringList columns = {
        QStringLiteral("name_text"),   QStringLiteral("matched_name"), QStringLiteral("matched_common_name"),
        QStringLiteral("base_name"),   QStringLiteral("path"),         QStringLiteral("locality"),
        QStringLiteral("captured_on"),
    };
    QStringList words;
    for (const QString &w : search.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts))
        words << w.toLower();
    if (words.isEmpty())
        return {};
    QStringList perWord;
    for (const QString &word : std::as_const(words)) {
        // LIKE's own wildcards in what was typed match themselves.
        QString escaped = word;
        escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
            .replace(QLatin1Char('%'), QStringLiteral("\\%"))
            .replace(QLatin1Char('_'), QStringLiteral("\\_"));
        QStringList anyColumn;
        for (const QString &column : columns) {
            // LOWER() on both sides: Postgres's LIKE heeds case, SQLite's doesn't.
            anyColumn << QStringLiteral("LOWER(COALESCE(%1, '')) LIKE ? ESCAPE '\\'").arg(column);
            *binds << QLatin1Char('%') + escaped + QLatin1Char('%');
        }
        perWord << QLatin1Char('(') + anyColumn.join(QStringLiteral(" OR ")) + QLatin1Char(')');
    }
    return perWord.join(QStringLiteral(" AND "));
}

void CaptureListModel::applyBestShot(const QList<int> &captureIds, bool on)
{
    if (captureIds.isEmpty())
        return;
    const QSet<int> ids(captureIds.cbegin(), captureIds.cend());
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].isBestShot == on || !ids.contains(m_rows[i].id))
            continue;
        m_rows[i].isBestShot = on;
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx, {IsBestShotRole});
    }
}

void CaptureListModel::applyGps(int captureId, double latitude, double longitude)
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].id != captureId)
            continue;
        m_rows[i].hasGps = true;
        m_rows[i].latitude = latitude;
        m_rows[i].longitude = longitude;
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx, {HasGpsRole, LatitudeRole, LongitudeRole});
        return;
    }
}

void CaptureListModel::refreshCaptions()
{
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1), {Qt::DisplayRole, FullCaptionRole, Qt::ToolTipRole});
}

void CaptureListModel::setCaptionFields(int fields)
{
    if (m_captionFields == fields)
        return;
    m_captionFields = fields;
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1), {Qt::DisplayRole});
}

bool CaptureListModel::fileMissing(const Row &row) const
{
    if (const auto it = m_fileMissing.constFind(row.id); it != m_fileMissing.constEnd())
        return *it;
    bool missing = row.previewPath.isEmpty() || !QFileInfo::exists(row.previewPath);
    if (missing && m_db.isOpen()) {
        // The shown file is gone; any other of its files (the RAW of a pair) still counts.
        QSqlQuery q(QSqlDatabase::database(m_db.connectionName(), false));
        q.prepare(QStringLiteral("SELECT path FROM rendition WHERE capture_id = ?"));
        q.addBindValue(row.id);
        if (q.exec()) {
            while (missing && q.next()) {
                const QString path = q.value(0).toString();
                if (!path.isEmpty() && path != row.previewPath && QFileInfo::exists(path))
                    missing = false;
            }
        }
    }
    m_fileMissing.insert(row.id, missing);
    return missing;
}

void CaptureListModel::reload()
{
    beginResetModel();
    m_rows.clear();
    m_rowsByHash.clear();
    m_fileMissing.clear();

    if (m_db.isOpen()) {
        const QueryParams params{m_statusFilter, m_taxonScope, m_projectScope, m_bestShotOnly,
                                 m_taxonSet, m_gpsFilter, m_search, m_todoFilter, m_area, m_photoFilter,
                                 (m_todoFilter & TodoMissing) ? onlineOnlyPaths() : QSet<QString>()};
        m_rows = fetchRows(QSqlDatabase::database(m_db.connectionName(), false), params);
        sortRows();
    }

    endResetModel();
}

bool CaptureListModel::lessThan(Sort sort, const Row &a, const Row &b)
{
    // Newest first: undated last, then the later id first (the query's order).
    const auto newer = [](const Row &x, const Row &y) {
        if (x.capturedOn.isEmpty() != y.capturedOn.isEmpty())
            return y.capturedOn.isEmpty();
        if (x.capturedOn != y.capturedOn)
            return x.capturedOn > y.capturedOn;
        return x.id > y.id;
    };
    switch (sort) {
    case Sort::Newest:
        return newer(a, b);
    case Sort::Oldest:
        if (a.capturedOn.isEmpty() != b.capturedOn.isEmpty())
            return b.capturedOn.isEmpty();
        if (a.capturedOn != b.capturedOn)
            return a.capturedOn < b.capturedOn;
        return a.id < b.id;
    case Sort::Scientific:
    case Sort::Common: {
        const auto name = [sort](const Row &r) {
            return sort == Sort::Common && !r.matchedCommonName.isEmpty() ? r.matchedCommonName : r.matchedName;
        };
        const QString na = name(a), nb = name(b);
        if (na.isEmpty() != nb.isEmpty())
            return nb.isEmpty();   // no species: last
        if (const int c = na.compare(nb, Qt::CaseInsensitive); c != 0)
            return c < 0;
        return newer(a, b);
    }
    }
    return false;
}

void CaptureListModel::sortRows()
{
    if (m_sort != Sort::Newest)   // Newest is the query's order already
        std::stable_sort(m_rows.begin(), m_rows.end(),
                         [this](const Row &a, const Row &b) { return lessThan(m_sort, a, b); });
    m_rowsByHash.clear();
    for (int i = 0; i < m_rows.size(); ++i) {
        if (!m_rows[i].previewHash.isEmpty())
            m_rowsByHash[m_rows[i].previewHash].append(i);
    }
}

void CaptureListModel::setSort(Sort sort)
{
    if (sort == m_sort)
        return;
    m_sort = sort;
    emit layoutAboutToBeChanged({}, QAbstractItemModel::VerticalSortHint);
    const QModelIndexList before = persistentIndexList();
    QList<int> ids;
    ids.reserve(before.size());
    for (const QModelIndex &i : before)
        ids << (i.isValid() && i.row() < m_rows.size() ? m_rows.at(i.row()).id : -1);
    if (m_sort == Sort::Newest)   // back to the query's order
        std::stable_sort(m_rows.begin(), m_rows.end(),
                         [](const Row &a, const Row &b) { return lessThan(Sort::Newest, a, b); });
    sortRows();
    QHash<int, int> rowById;
    rowById.reserve(m_rows.size());
    for (int r = 0; r < m_rows.size(); ++r)
        rowById.insert(m_rows.at(r).id, r);
    QModelIndexList after;
    after.reserve(before.size());
    for (int k = 0; k < before.size(); ++k) {
        const int row = rowById.value(ids.at(k), -1);
        after << (row >= 0 ? index(row, before.at(k).column()) : QModelIndex());
    }
    changePersistentIndexList(before, after);
    emit layoutChanged({}, QAbstractItemModel::VerticalSortHint);
}

void CaptureListModel::ensureWorker()
{
    if (m_worker)
        return;
    m_workerThread = new QThread();
    m_worker = new Worker(m_db.descriptor());
    m_worker->moveToThread(m_workerThread);
    connect(this, &CaptureListModel::requestFetch, m_worker, &Worker::run);
    connect(m_worker, &Worker::rowsReady, this, &CaptureListModel::onRowsReady);
    m_workerThread->start();
}

void CaptureListModel::reloadAsync()
{
    ensureWorker();
    const quint64 generation = ++m_generation;
    emit requestFetch(generation, QueryParams{m_statusFilter, m_taxonScope, m_projectScope,
                                              m_bestShotOnly, m_taxonSet, m_gpsFilter, m_search,
                                              m_todoFilter, m_area, m_photoFilter,
                                              (m_todoFilter & TodoMissing) ? onlineOnlyPaths()
                                                                           : QSet<QString>()});
}

void CaptureListModel::onRowsReady(quint64 generation, QList<Row> rows)
{
    if (generation != m_generation)
        return;   // superseded by a later request -- discard

    beginResetModel();
    m_rows = std::move(rows);
    m_fileMissing.clear();
    sortRows();
    endResetModel();
}

QList<CaptureListModel::Row> CaptureListModel::fetchRows(QSqlDatabase db,
                                                         const QueryParams &params)
{
    QList<Row> rows;
    if (!db.isOpen())
        return rows;

    {
        QStringList clauses;
        if (params.statusFilter == QLatin1String("auto"))
            clauses << QStringLiteral("match_status = 'auto'");
        else if (params.statusFilter == QLatin1String("confirmed"))
            clauses << QStringLiteral("match_status = 'confirmed'");
        else if (params.statusFilter == QLatin1String("confirmedOrAuto"))
            clauses << QStringLiteral("match_status IN ('confirmed', 'auto')");
        else if (params.statusFilter == QLatin1String("pending"))
            clauses << QStringLiteral("match_status = 'pending' AND matched_id IS NOT NULL");
        else if (params.statusFilter == QLatin1String("unmatched"))
            clauses << QStringLiteral(
                "(match_status IS NULL OR (match_status = 'pending' AND matched_id IS NULL))");

        const qint64 taxonScope = params.taxonScope;
        const int projectScope = params.projectScope;
        if (!params.taxonSet.isEmpty()) {
            QStringList placeholders(params.taxonSet.size(), QStringLiteral("?"));
            if (projectScope > 0) {
                // Still confine to this reference tree, same reasoning as the
                // plain-taxonScope+projectScope branch below.
                clauses << QStringLiteral(
                    "matched_id IN ("
                    "  SELECT pt.taxon_id FROM project_taxon pt JOIN taxon pt_t ON pt_t.id = pt.taxon_id "
                    "  WHERE pt.project_id = ? AND pt_t.inat_id IN (%1))")
                              .arg(placeholders.join(QLatin1Char(',')));
            } else {
                clauses << QStringLiteral(
                    "matched_id IN (SELECT id FROM taxon WHERE inat_id IN (%1))")
                              .arg(placeholders.join(QLatin1Char(',')));
            }
        } else if (projectScope > 0 && taxonScope > 0) {
            // Descendants of the selected taxon, then narrowed to taxa that are
            // actually in this reference tree — otherwise selecting an ancestor
            // node a tree only shows for structure (up to the synthetic "Life"
            // root) would pull in every other tree's photos under it.
            clauses << QStringLiteral(
                "matched_id IN ("
                "  SELECT pt.taxon_id FROM project_taxon pt JOIN taxon pt_t ON pt_t.id = pt.taxon_id "
                "  WHERE pt.project_id = ? AND pt_t.inat_id IN ("
                "    WITH RECURSIVE sub(x) AS (SELECT ? "
                "      UNION ALL SELECT t.inat_id FROM taxon t JOIN sub ON t.parent_inat_id = sub.x) "
                "    SELECT x FROM sub))");
        } else if (projectScope > 0) {
            // No taxon picked: still confine to this reference tree rather than
            // falling back to the whole library.
            clauses << QStringLiteral(
                "matched_id IN (SELECT taxon_id FROM project_taxon WHERE project_id = ?)");
        } else if (taxonScope > 0) {
            clauses << QStringLiteral(
                "matched_id IN (SELECT id FROM taxon WHERE inat_id IN ("
                "  WITH RECURSIVE sub(x) AS (SELECT ? "
                "    UNION ALL SELECT t.inat_id FROM taxon t JOIN sub ON t.parent_inat_id = sub.x) "
                "  SELECT x FROM sub))");
        }

        if (params.bestShotOnly)
            // Not "is_best_shot = 1": is_best_shot comes from EXISTS(...), an
            // actual boolean on Postgres (comparing it to an integer literal
            // is a type error there), but a plain truthy 0/1 on SQLite. A
            // bare boolean-context reference is valid truthiness on both.
            clauses << QStringLiteral("is_best_shot");
        // As the GEO pill is drawn (HasGpsRole): both coordinates known.
        if (params.gpsFilter == GpsFilter::With)
            clauses << QStringLiteral("(latitude IS NOT NULL AND longitude IS NOT NULL)");
        else if (params.gpsFilter == GpsFilter::Without)
            clauses << QStringLiteral("(latitude IS NULL OR longitude IS NULL)");
        // Missing: looked for on the drive (on this, the loading thread).
        QList<int> missing;
        if (params.todo & TodoMissing) {
            const scan::CatalogueMaintenance maint(db.connectionName());
            for (const auto &mc : maint.capturesWithMissingFiles(params.onlineOnly))
                missing << mc.captureId;
        }
        if (const QString todo = todoClause(params.todo & ~TodoRejected, missing); !todo.isEmpty())
            clauses << todo;
        // Rejects only with the Rejected filter, and then only them.
        const bool rejects = params.todo & TodoRejected;
        clauses << (rejects ? catalogue::RejectStore::rejectedClause(QStringLiteral("id"))
                            : catalogue::RejectStore::notRejectedClause(QStringLiteral("id")));
        if (params.area)
            clauses << geo::boxClause(*params.area, QStringLiteral("latitude"), QStringLiteral("longitude"));

        // When and where the photo was taken; bound after the scope's values.
        QVariantList photoBinds;
        if (!params.photo.isEmpty()) {
            coverage::PhotoFilterColumns columns;
            columns.capturedOn = QStringLiteral("captured_on");
            columns.latitude = QStringLiteral("latitude");
            columns.longitude = QStringLiteral("longitude");
            columns.locality = QStringLiteral("locality");
            columns.localityText = QStringLiteral("locality_text");
            clauses << coverage::photoFilterClause(params.photo, photoBinds, columns);
        }

        // Last: its values are bound after the scope's.
        QStringList searchBinds;
        if (const QString clause = searchClause(params.search, &searchBinds); !clause.isEmpty())
            clauses << clause;
        const QString where =
            clauses.isEmpty() ? QString()
                              : QStringLiteral(" WHERE ") + clauses.join(QStringLiteral(" AND "));

        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QStringLiteral(
            "SELECT id, base_name, name_text, captured_on, date_source, path, preview_path, "
            "       preview_hash, match_status, matched_name, preview_ext, latitude, longitude, "
            "       is_best_shot, locality, matched_taxon_inat_id, preview_kind, "
            "       matched_common_name, run_extra "
            "FROM ("
            "  SELECT c.id, c.base_name, c.name_text, c.captured_on, c.date_source, f.path, "
            "    (SELECT r.path FROM rendition r WHERE r.capture_id = c.id "
            "       ORDER BY (r.kind = 'raw'), r.id LIMIT 1) AS preview_path, "
            "    (SELECT r.content_hash FROM rendition r WHERE r.capture_id = c.id "
            "       ORDER BY (r.kind = 'raw'), r.id LIMIT 1) AS preview_hash, "
            "    (SELECT r.ext FROM rendition r WHERE r.capture_id = c.id "
            "       ORDER BY (r.kind = 'raw'), r.id LIMIT 1) AS preview_ext, "
            "    m.status AS match_status, m.taxon_id AS matched_id, t.name AS matched_name, "
            "    c.latitude, c.longitude, c.inat_observation_id, "
            "    EXISTS (SELECT 1 FROM unsorted_folder uf WHERE f.path = uf.path "
            "            OR substr(f.path, 1, length(uf.path) + 1) = uf.path || '/') AS in_unsorted, "
            "    (SELECT COUNT(DISTINCT u.base_name) FROM unsorted_photo u WHERE u.capture_id = c.id) AS run_extra, "
            "    EXISTS(SELECT 1 FROM best_shot bs WHERE bs.capture_id = c.id) AS is_best_shot, "
            "    g.locality AS locality, t.inat_id AS matched_taxon_inat_id, "
            "    (SELECT r.kind FROM rendition r WHERE r.capture_id = c.id "
            "       ORDER BY (r.kind = 'raw'), r.id LIMIT 1) AS preview_kind, "
            "    t.common_name AS matched_common_name, c.locality_text AS locality_text "
            "  FROM capture c JOIN folder f ON f.id = c.folder_id "
            "  LEFT JOIN capture_match m ON m.id = ("
            "     SELECT id FROM capture_match WHERE capture_id = c.id "
            "     ORDER BY (decided_by = 'user') DESC, confidence DESC LIMIT 1) "
            "  LEFT JOIN taxon t ON t.id = m.taxon_id "
            // CAST(... AS NUMERIC): Postgres's two-argument ROUND() has no
            // overload for a bare double precision/real column; the cast is
            // a no-op on SQLite.
            "  LEFT JOIN geocode_cache g ON g.lat_round = ROUND(CAST(c.latitude AS NUMERIC), 3) "
            "     AND g.lon_round = ROUND(CAST(c.longitude AS NUMERIC), 3) "
            ")") + where + QStringLiteral(
            " ORDER BY (captured_on IS NULL), captured_on DESC, id DESC"));
        if (!params.taxonSet.isEmpty()) {
            if (projectScope > 0)
                q.addBindValue(projectScope);
            for (qint64 id : params.taxonSet)
                q.addBindValue(qlonglong(id));
        } else {
            if (projectScope > 0)
                q.addBindValue(projectScope);
            if (taxonScope > 0)
                q.addBindValue(qlonglong(taxonScope));
        }
        for (const QVariant &b : std::as_const(photoBinds))
            q.addBindValue(b);
        for (const QString &b : std::as_const(searchBinds))
            q.addBindValue(b);
        q.exec();

        while (q.next()) {
            Row row;
            row.id = q.value(0).toInt();
            row.baseName = q.value(1).toString();
            row.name = q.value(2).toString();
            row.capturedOn = q.value(3).toString();
            row.dateSource = q.value(4).toString();
            row.folderPath = q.value(5).toString();
            row.previewPath = q.value(6).toString();
            row.previewHash = q.value(7).toString();

            const QString rawStatus = q.value(8).toString();
            const bool hasTaxon = !q.value(9).isNull();
            if (rawStatus.isEmpty())
                row.matchStatus = QStringLiteral("unmatched");
            else if (rawStatus == QLatin1String("pending") && !hasTaxon)
                row.matchStatus = QStringLiteral("unmatched");
            else
                row.matchStatus = rawStatus;
            row.matchedName = q.value(9).toString();
            row.ext = q.value(10).toString();
            row.hasGps = !q.value(11).isNull() && !q.value(12).isNull();
            if (row.hasGps) {
                row.latitude = q.value(11).toDouble();
                row.longitude = q.value(12).toDouble();
            }
            row.isBestShot = q.value(13).toBool();
            row.locality = q.value(14).toString();
            row.matchedTaxonInatId = q.value(15).toLongLong();
            row.previewIsRaw = q.value(16).toString() == QLatin1String("raw");
            row.matchedCommonName = q.value(17).toString();
            row.runExtra = q.value(18).toInt();
            row.isRejected = rejects;

            rows.append(std::move(row));
        }
    }

    return rows;
}

void CaptureListModel::onThumbnailReady(const QString &contentHash, int longestEdge)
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

#include "CaptureListModel.moc"
