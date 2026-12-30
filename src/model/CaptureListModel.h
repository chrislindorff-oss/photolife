#pragma once

#include "coverage/PhotoFilter.h"
#include "db/CatalogueDescriptor.h"
#include "geo/GeoBox.h"

#include <QAbstractListModel>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QSet>
#include <QMetaType>
#include <QString>

class QThread;
class QSqlDatabase;

namespace pl {
class Database;
}
namespace pl::thumb {
class ThumbnailCache;
}

namespace pl::model {

// Flat list of every capture in the catalogue, newest first, for the grid view.
// Rows are loaded up front (the library is ~16k captures); thumbnails are pulled
// lazily from the ThumbnailCache and filled in as they arrive.
class CaptureListModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        FolderPathRole,
        CapturedOnRole,
        DateSourceRole,
        PreviewPathRole,
        MatchStatusRole,   // "auto" | "pending" | "unmatched" | "confirmed"
        MatchedNameRole,
        DisplayNameRole,   // name_text, falling back to the raw filename — independent
                          // of the configurable caption shown under the grid thumbnail
        ExtRole,           // the shown rendition's file extension, e.g. "jpg" | "cr2"
        HasGpsRole,        // true when the capture's EXIF carried GPS coordinates
        LatitudeRole,      // valid only when HasGpsRole is true
        LongitudeRole,     // valid only when HasGpsRole is true
        IsBestShotRole,    // true when the user has starred this capture as a
                          // best shot of its identified species
        ShowFileTypeBadgeRole,   // true when File Type is checked (drawn as an
                                 // on-image badge, not a Qt::DisplayRole line)
        FullCaptionRole,   // every checked field (file type included), one per
                          // line — for the full-size viewer, which has room
                          // for real text and no on-image badge of its own
        LocalityRole,      // reverse-geocoded "Town, State, Country", or empty
        MatchedTaxonInatIdRole,   // matched taxon's iNat id, or 0 if unmatched
        PreviewIsRawRole,  // true when PreviewPathRole's rendition is a RAW file
                          // (only possible when the capture has no JPEG rendition)
        MatchedCommonNameRole,   // matched taxon's common name, or empty
        RunSizeRole,             // in an Unsorted folder: the shots in its run (it stands for them); 0 otherwise
        PreviewHashRole,         // the shown rendition's content hash (its thumbnail's key)
        FileMissingRole,         // true when none of the photo's files is where the catalogue has
                                 // them (moved, renamed or deleted outside PhotoLife). Checked the
                                 // first time it's asked, so only for cells on screen; kept until
                                 // the next reload. Photos kept online only count as missing here:
                                 // the grid's delegate tells those apart.
        PlaceholderShownRole,    // true when Qt::DecorationRole is the grey placeholder, not the photo
        RejectedRole,            // true when rejected in the library (only the Rejected filter shows them)
    };

    // Which fields the Qt::DisplayRole caption (shown under each grid thumbnail)
    // combines, one per line. Bits may be OR'd together; Name is the default.
    enum CaptionField {
        CaptionName     = 1 << 0,
        CaptionDate     = 1 << 1,
        CaptionFilename = 1 << 2,
        CaptionFileType = 1 << 3,
        CaptionTaxon    = 1 << 4,
        CaptionLocality = 1 << 5,
    };

    CaptureListModel(pl::Database &db, pl::thumb::ThumbnailCache &thumbs,
                     QObject *parent = nullptr);
    ~CaptureListModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Re-reads every row from the catalogue.
    void reload();

    // "" = all; "auto" | "pending" | "unmatched" | "confirmed" | "confirmedOrAuto"
    // restrict the grid.
    void setStatusFilter(const QString &status);
    QString statusFilter() const { return m_statusFilter; }

    // 0 = every capture; otherwise only captures matched to this taxon (by iNat
    // id) or any of its descendants.
    void setTaxonScope(qint64 taxonInatId);
    qint64 taxonScope() const { return m_taxonScope; }

    // When > 0, results are confined to taxa that belong to this reference tree
    // (project_taxon) — on its own with no taxon scope, and intersected with the
    // subtree when a taxon scope is also set. Without it, selecting an ancestor
    // node shared by several trees (or the synthetic "Life" root a tree shows
    // above its real scope) would pull in every project's photos under that
    // ancestor, and clearing the selection would fall back to the whole library.
    void setProjectScope(int projectId);
    int projectScope() const { return m_projectScope; }

    // Combined setTaxonScope()+setProjectScope(), reloading (asynchronously,
    // see below) at most once and only if something actually changed --
    // MainWindow::onTreeSelectionChanged() sets both on every tree click, and
    // separate setters would otherwise mean two redundant reloads per click.
    void setScope(int projectId, qint64 taxonInatId);

    // Combined project scope + an explicit set of taxon ids (no subtree walk)
    // -- for "every photo of taxa carrying conservation status X". Mutually
    // exclusive with setScope()/setTaxonScope(): applying one clears the
    // other's narrowing so they can't silently combine.
    void setTaxonSetScope(int projectId, const QList<qint64> &taxonInatIds);

    // When true, the grid is restricted to captures the user has starred as a
    // best shot (the best_shot table). Combines with the status and taxon
    // filters.
    void setBestShotOnly(bool on);
    bool bestShotOnly() const { return m_bestShotOnly; }

    // Only photos with a location (the GEO pill), or only those without one.
    // Combines with the other filters; reloads asynchronously.
    enum class GpsFilter { Any, With, Without };
    void setGpsFilter(GpsFilter filter);
    GpsFilter gpsFilter() const { return m_gpsFilter; }

    // To do: only photos still needing something, by kind; several kinds
    // show photos needing any of them. Combines with the other filters.
    enum TodoFlag {
        TodoNone = 0,
        TodoUnnamed = 1,      // no species yet: never matched, or waiting in Review
        TodoToUpload = 2,     // named and located, but no iNaturalist observation
        TodoNoLocation = 4,   // no coordinates
        TodoNotInTree = 8,    // named, but its taxon isn't in any reference tree
        TodoMissing = 16,     // none of its files where the catalogue has them (looked for
                              // on the drive as the rows load, so not in todoClause())
        TodoRejected = 32,    // rejected in the library: shown only with this, the other
                              // kinds then narrowing them down (not in todoClause())
    };
    void setTodoFilter(int flags);
    // Only photos inside a map area (Shift-drag on the map, or a saved
    // place); nullopt: anywhere. Combines with the other filters.
    void setAreaFilter(std::optional<geo::GeoBox> area);
    std::optional<geo::GeoBox> areaFilter() const { return m_area; }
    int todoFilter() const { return m_todoFilter; }
    // Only photos taken when and where `filter` says (the reference tree's
    // Taken and Where boxes); empty: all. Combines with the other filters.
    void setPhotoFilter(const coverage::PhotoFilter &filter);
    const coverage::PhotoFilter &photoFilter() const { return m_photoFilter; }
    // The WHERE clause for `flags` over fetchRows()'s columns (empty: none);
    // exposed for tests.
    // `missing`: the photos TodoMissing stands for (found on the drive).
    static QString todoClause(int flags, const QList<int> &missing = {});
    // Photos kept online only (photo sync): not Missing. Set with the grids'
    // ONLINE badges (CaptureDelegate::setOnlineOnly).
    static void setOnlineOnly(const QSet<QString> &paths);

    // Search: only photos where every word (case aside) is in the photo's
    // name, its taxon's scientific or common name, its file name, folder,
    // place or date ("2025-10"). Empty: no search. Combines with the rest.
    void setSearch(const QString &text);
    QString search() const { return m_search; }
    // The WHERE clause for `search` over fetchRows()'s columns, and its bind
    // values in order: exposed for tests.
    static QString searchClause(const QString &search, QStringList *binds);

    // Patches the starred state of the given captures in place (no model reset),
    // for a snappy repaint of the star overlay after the user stars/unstars
    // from the grid. Rows not currently loaded are ignored.
    void applyBestShot(const QList<int> &captureIds, bool on);

    // Patches a single capture's GPS in place (no model reset), for the
    // "Attempt to fetch coordinates from iNat" action -- reloading the whole
    // ~16k-capture library to reflect one row's change would be wasteful.
    // A no-op if the capture isn't currently loaded in this model.
    void applyGps(int captureId, double latitude, double longitude);

    // OR of CaptionField bits controlling the grid caption. Purely a display
    // setting — no re-query needed, so this just repaints.
    void setCaptionFields(int fields);
    // The captions again, after the order of the taxon's names changed (names::setCommonFirst).
    void refreshCaptions();
    int captionFields() const { return m_captionFields; }

    int captureCount() const { return int(m_rows.size()); }

    // The grid's order. Newest is the query's own; the others sort the loaded
    // rows (no new query), keeping the selection where it was. Photos with no
    // date, or no species, always come last.
    enum class Sort { Newest, Oldest, Scientific, Common };
    void setSort(Sort sort);
    Sort sort() const { return m_sort; }

    // One catalogue row as loaded by reload()/fetchRows(). Public rather than
    // private so it can cross the async worker thread's queued-connection
    // boundary (see Q_DECLARE_METATYPE below -- that needs the type nameable
    // from outside the class).
    struct Row
    {
        int id = 0;
        QString baseName;
        QString name;
        QString folderPath;
        QString capturedOn;
        QString dateSource;
        QString previewPath;
        QString previewHash;
        QString ext;
        QString matchStatus;
        QString matchedName;
        QString matchedCommonName;
        int runExtra = 0;   // remembered shots of its run (Unsorted folders)
        bool hasGps = false;
        double latitude = 0.0;
        double longitude = 0.0;
        bool isBestShot = false;
        QString locality;
        qint64 matchedTaxonInatId = 0;
        bool previewIsRaw = false;
        bool isRejected = false;
    };

    // Parameters that fully determine which rows a query returns -- shared by
    // the synchronous (reload()) and asynchronous (background-thread) paths.
    struct QueryParams
    {
        QString statusFilter;
        qint64 taxonScope = 0;
        int projectScope = 0;
        bool bestShotOnly = false;
        QList<qint64> taxonSet;   // empty = disabled; see setTaxonSetScope()
        GpsFilter gpsFilter = GpsFilter::Any;
        QString search;   // words, each matching a name, file, folder, place or date
        int todo = 0;     // TodoFlag bits
        std::optional<geo::GeoBox> area;
        coverage::PhotoFilter photo;
        QSet<QString> onlineOnly;   // for TodoMissing: kept online, so not missing
    };

    // Whether `a` comes before `b` in `sort` (exposed for tests).
    static bool lessThan(Sort sort, const Row &a, const Row &b);
    bool fileMissing(const Row &row) const;

signals:
    // Internal: drives the background worker thread. Connected to
    // Worker::run() with an (implicitly queued, cross-thread) connection.
    void requestFetch(quint64 generation, pl::model::CaptureListModel::QueryParams params);

private:
    class Worker;

    static QList<Row> fetchRows(QSqlDatabase db, const QueryParams &params);

    void onThumbnailReady(const QString &contentHash, int longestEdge);
    void ensureWorker();
    void reloadAsync();
    void onRowsReady(quint64 generation, QList<Row> rows);
    void sortRows();   // m_rows into m_sort's order, and m_rowsByHash to match

    pl::Database &m_db;
    pl::thumb::ThumbnailCache &m_thumbs;
    QList<Row> m_rows;
    QHash<QString, QList<int>> m_rowsByHash;   // preview hash -> row indices
    mutable QHash<int, bool> m_fileMissing;    // capture id -> FileMissingRole, as checked
    QIcon m_placeholder;
    QThread *m_workerThread = nullptr;
    Worker *m_worker = nullptr;
    quint64 m_generation = 0;   // bumped per request; discards superseded replies
    QString m_statusFilter;
    qint64 m_taxonScope = 0;
    int m_projectScope = 0;
    bool m_bestShotOnly = false;
    GpsFilter m_gpsFilter = GpsFilter::Any;
    int m_todoFilter = 0;
    std::optional<geo::GeoBox> m_area;
    coverage::PhotoFilter m_photoFilter;
    QString m_search;
    QList<qint64> m_taxonSet;
    int m_captionFields = CaptionName;
    Sort m_sort = Sort::Newest;
};

} // namespace pl::model

Q_DECLARE_METATYPE(pl::model::CaptureListModel::Row)
Q_DECLARE_METATYPE(pl::model::CaptureListModel::QueryParams)
