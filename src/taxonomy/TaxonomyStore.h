#pragma once

#include "geo/GeoBox.h"
#include "geo/GeoShape.h"
#include "taxonomy/TaxonomyTypes.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

#include <optional>

namespace pl::taxonomy {

// Read/write access to the taxonomy cache (schema v2): places, taxa and their
// names, reference-tree projects, and the API client's conditional-GET cache.
// Constructed with the name of an open QSqlDatabase connection; all calls run on
// the caller's thread.
class TaxonomyStore
{
public:
    explicit TaxonomyStore(QString connectionName);

    // Normalises a name for lookup: lower-cased, accents stripped, whitespace
    // collapsed. Public so callers can build matching queries the same way.
    // Does NOT touch the hybrid multiplication sign (×) -- stored taxon names
    // keep it as-is; see foldSearchText() for typed search input.
    static QString foldName(const QString &name);

    // taxon_name.kind of a common name the user supplied (a tree file's
    // "Common name" column): matched like iNaturalist's ("vernacular"), but
    // kept when a taxon's iNaturalist names are replaced.
    static inline const QString kUserVernacular = QStringLiteral("user-vernacular");

    // Folds a user-typed search query the same way as foldName(), but first
    // swaps a standalone "x"/"X" token for the hybrid multiplication sign
    // (×) iNaturalist stores hybrid names with -- e.g. someone typing
    // "Eucalyptus x carolaniae" is looking for "Eucalyptus × carolaniae".
    // Never touches "x" inside a word, so ordinary names are unaffected.
    static QString foldSearchText(const QString &text);

    // Folds a scientific name from an Australian list (ALA, the APC) the way
    // iNaturalist writes it: foldSearchText(), minus infraspecific rank
    // connectors -- "Acacia longifolia subsp. longifolia" -> "acacia
    // longifolia longifolia", matching iNat's own trinomials.
    static QString foldListName(const QString &name);

    // True for a rank at or below species: species itself, the infraspecific
    // ranks, and the hybrid-formula ranks (genus and intraspecific).
    static bool isLeafRank(const QString &rank);

    // The parent to hang a taxon from in a tree holding the taxa `present`:
    // its own parent when that's in the tree, else the nearest ancestor in
    // its iNaturalist `ancestry` ("48460/47126/...", root first) that is.
    // iNaturalist adds levels -- a complex, a section -- and a taxon's record
    // can name one before the tree has it; without this the taxon would sit
    // alone at the top. nullopt when nothing above it is in the tree.
    static std::optional<qint64> parentWithin(std::optional<qint64> parent, const QString &ancestry,
                                              const QSet<qint64> &present);

    // True for a rank that can appear as a direct child of a species taxon
    // (subspecies, variety, form, hybrid, infrahybrid).
    static bool isInfraspecificRank(const QString &rank);

    // Not a species proper: a subspecies, variety or form, or a hybrid (of
    // species or genera) -- what Unphotographed Taxa and the life list can hide.
    static bool isBelowSpeciesRank(const QString &rank);

    // --- writes -------------------------------------------------------------

    bool upsertPlace(const Place &place);

    // True when `inner` is `outer` or lies within it: by iNaturalist's place
    // ancestry when `inner` has one, else by bounding-box containment.
    static bool placeWithin(const Place &inner, const Place &outer);

    // Reference-tree regions whose place ancestry hasn't been fetched yet.
    QList<qint64> projectPlacesMissingAncestry() const;
    // Records that iNaturalist has no ancestry for this place, so it isn't
    // asked again (bounding boxes stay the fallback for it).
    bool markPlaceAncestryUnavailable(qint64 inatId);
    // Reference-tree regions whose outline hasn't been fetched yet, and the
    // matching "iNaturalist has none" marker.
    QList<qint64> projectPlacesMissingGeometry() const;
    bool markPlaceGeometryUnavailable(qint64 inatId);

    // Inserts or updates the taxon (keyed by inat_id) and replaces its
    // taxon_name rows. Returns the local taxon.id, or -1 on failure.
    // Implemented in terms of upsertTaxa() below.
    int upsertTaxon(const Taxon &taxon);

    // Batched analogue of upsertTaxon(): one multi-row INSERT ... ON
    // CONFLICT for the taxa, one SELECT to resolve all local ids, one
    // DELETE + one multi-row INSERT for all their name rows combined -- a
    // constant handful of round trips regardless of list size, instead of
    // ~4 PER taxon. This is the difference between a reference-tree build
    // taking seconds and minutes against a remote Postgres catalogue.
    //
    // Deduplicates by inat_id (last one wins) before building SQL -- a
    // required correctness step, not an optimization: Postgres's
    // ON CONFLICT ... DO UPDATE raises "cannot affect row a second time" if
    // one multi-row INSERT targets the same conflicting key twice, whereas
    // SQLite's upsert tolerates it -- a real portability trap that would
    // pass local SQLite tests and fail against real Postgres. Also chunks
    // any list larger than a safe per-statement bind-parameter budget
    // (don't assume a build's SQLite raises the classic 999-parameter
    // default).
    //
    // Returns inat_id -> local id for every taxon written; empty on any
    // failure (nothing is partially applied by one call).
    QHash<qint64, int> upsertTaxa(const QList<Taxon> &taxa);

    bool addStatus(qint64 taxonInatId, const StatusRecord &status);
    // Batched addStatus()/addOrigin(): chunked multi-row upserts, a handful of
    // round trips for any number of records (taxa not cached are skipped).
    // False if a statement failed.
    bool addStatuses(const QList<std::pair<qint64, StatusRecord>> &statuses);
    bool addOrigins(const QList<std::pair<qint64, OriginRecord>> &origins);

    // Records (or updates) a taxon's origin in a place, from one source.
    bool addOrigin(qint64 taxonInatId, const OriginRecord &origin);
    // Records each of `introducedInatIds` as introduced in `placeInatId`,
    // from `source` -- one transaction. Only adds: several trees can share a
    // region, each fetching its own taxa. Ids not in the taxon cache are
    // skipped. Returns how many were written, or -1.
    int addIntroduced(qint64 placeInatId, const QString &source,
                      const QList<qint64> &introducedInatIds);

    // One row for replaceStatusesFromSource()/replaceOriginsFromSource():
    // `taxonId` is the local taxon.id; `value` the status or origin text.
    struct SourcedFact
    {
        qint64 taxonId = 0;
        std::optional<qint64> placeInatId;
        QString value;
    };
    // Replaces everything `source` recorded (every region) with `rows`, in
    // one transaction -- for sources that are re-downloaded whole (ALA
    // lists, the APC). By content: unchanged rows keep their ids and aren't
    // rewritten; only gone, changed and new rows are (so a shared catalogue
    // only has real changes to send). Chunked, so large sources stay cheap. Returns rows written, or -1 (nothing
    // changed).
    int replaceStatusesFromSource(const QString &source, const QList<SourcedFact> &rows);
    int replaceOriginsFromSource(const QString &source, const QList<SourcedFact> &rows);

    // Folded name (accepted, synonym or common) -> local taxon.id, for every
    // cached taxon at species rank or below -- for matching an external
    // list's names without a lookup per name. An accepted name wins over
    // another taxon's synonym of the same spelling.
    QHash<QString, qint64> leafTaxaByFoldedName() const;

    // Reference trees with a region and root taxon whose introduced taxa
    // haven't been fetched from iNaturalist yet.
    QList<int> projectsMissingOrigins() const;
    bool setProjectOriginsFetchedNow(int projectId);

    // Adds one alternative name to an existing taxon (kept if already present).
    bool addName(qint64 taxonInatId, const QString &name, const QString &kind);

    // Returns the project id, creating the row if `name` is new.
    int ensureProject(const QString &name, std::optional<qint64> rootTaxonInatId,
                      std::optional<qint64> placeInatId, const QString &source);
    bool setProjectRefreshedNow(int projectId);

    // Implemented in terms of addProjectTaxa() below.
    bool addProjectTaxon(int projectId, qint64 taxonInatId, bool inRegion, bool fromChecklist);

    // One local taxon id + the project_taxon flags to write for it.
    struct ProjectTaxonLink
    {
        int taxonLocalId = 0;
        bool inRegion = false;
        bool fromChecklist = false;
    };

    // Batched analogue of addProjectTaxon(): one multi-row INSERT ... ON
    // CONFLICT for every link (same dedup-by-taxonLocalId + chunking rules
    // as upsertTaxa()), instead of one round trip per taxon. Takes
    // already-resolved local ids (e.g. from upsertTaxa()'s return) so a
    // caller that already has them doesn't pay a redundant lookup.
    bool addProjectTaxa(int projectId, const QList<ProjectTaxonLink> &links);

    // Resume point for an interrupted build/refresh's species-pagination
    // phase. saveBuildCheckpoint() is meant to be called inside the same
    // beginBatch()/commitBatch() transaction as the page's own writes, so the
    // checkpoint and the data it describes commit atomically. One row per
    // project -- saving replaces any previous checkpoint.
    bool saveBuildCheckpoint(int projectId, const BuildCheckpoint &checkpoint);
    std::optional<BuildCheckpoint> buildCheckpoint(int projectId) const;
    bool clearBuildCheckpoint(int projectId);

    // The iNat ids of every ancestor (by the shared taxon cache's `ancestry`
    // column) of the project's in-region species -- including ancestors that
    // were written by an earlier, interrupted run and so never entered this
    // run's own in-memory needed-ancestors set. ProjectBuilder::fillAncestors()
    // folds this in unconditionally so a resumed run's ancestor fill is
    // correct-by-construction rather than a resume-only special case.
    QList<qint64> projectSpeciesAncestorIds(int projectId) const;

    // Wraps a run of the write calls above in one transaction. Building a
    // reference tree can mean hundreds of upsertTaxon()/addProjectTaxon()
    // calls per network page; on a local SQLite file each is effectively
    // free, but on a shared Postgres connection every call is its own
    // network round trip, and each auto-committed statement separately pays
    // a commit-acknowledgement wait -- wrapping a page's worth of calls in
    // one transaction (one commit instead of many) cuts that overhead
    // sharply. Safe on both backends; a no-op improvement on SQLite.
    bool beginBatch();
    bool commitBatch();
    void rollbackBatch();

    // Deletes the project and its project_taxon / representative rows (cascaded by the
    // schema). The shared taxon cache and any matched captures are left untouched.
    bool deleteProject(int projectId);

    // How many of the project's current taxa would be removed by pruning
    // `taxonInatId` (itself plus every descendant by the shared taxon
    // cache's ancestry) -- for a confirmation prompt before committing.
    // 0 if the taxon isn't currently in the project's tree.
    int projectPruneCount(int projectId, qint64 taxonInatId) const;

    // Removes `taxonInatId` and everything beneath it from the project's
    // tree (the shared taxon cache and other projects are untouched), and
    // records the exclusion so a later refresh won't re-add any of them --
    // ProjectBuilder loads projectExcludedTaxonIds() once per refresh and
    // skips them, including taxa iNaturalist later adds under a pruned
    // group. Returns the number of project_taxon rows removed, or -1 on
    // error.
    int pruneTaxonFromProject(int projectId, qint64 taxonInatId);

    // True once anything has ever been pruned from this project.
    bool projectIsPruned(int projectId) const;

    // Every taxon id excluded from this project (self+descendants recorded
    // at prune time).
    QList<qint64> projectExcludedTaxonIds(int projectId) const;

    // The levels missing between the project's taxa and their nearest
    // ancestor in the tree -- a complex or section iNaturalist added after
    // the tree was built, which a taxon's record already names as its parent
    // (iNat ids, from each such taxon's ancestry). Pruned taxa aren't listed.
    QList<qint64> projectMissingAncestorIds(int projectId) const;

    // Records each of `taxonInatIds` as excluded from the project, as a prune
    // would (for restoring an exported tree -- see treefile/TreeImporter).
    // Ids not in the taxon cache are skipped. Returns how many were recorded
    // (already-excluded ones included), or -1 on error.
    int addProjectExclusions(int projectId, const QList<qint64> &taxonInatIds);

    // Removes one exclusion row (a no-op success if none exists) -- the
    // inverse of pruneTaxonFromProject() for a single taxon. Called when a
    // previously-pruned taxon is explicitly re-added, so a later refresh can
    // discover new species under it / re-link it as a parent again, instead
    // of permanently treating it as still-pruned.
    bool clearProjectExclusion(int projectId, qint64 taxonInatId);

    // Taxa the user chose to keep after a refresh found iNaturalist no longer
    // lists them (TreeChangeFinder), so the next refresh doesn't ask again.
    bool keepProjectTaxa(int projectId, const QList<qint64> &taxonInatIds);
    QSet<qint64> projectKeptTaxonIds(int projectId) const;

    // A tree member a complete refresh's species list didn't include -- a
    // species (or below) -- or a group with no members beneath it.
    struct ChangeCandidate
    {
        qint64 inatId = 0;
        QString name;
        QString rank;
        QString commonName;
        bool emptyGroup = false;     // else a leaf rank the list didn't include
        bool inRegion = false;
        bool fromChecklist = false;
        bool kept = false;           // keepProjectTaxa()
        int photos = 0;              // captures matched to it (auto or confirmed)
    };
    QList<ChangeCandidate> projectChangeCandidates(int projectId, const QSet<qint64> &listedInatIds) const;

    // A taxon renamed on iNaturalist: everything that points at `oldInatId`
    // -- photos' matches (the user's own decisions too, which stay theirs),
    // learned names, keyword hints, cover choices -- points at `newInatId`
    // instead. A photo already matched to both keeps its match to the new
    // one, taking the old one's decision if that was the user's. Both must be
    // cached. Returns how many photos moved, or -1 on error.
    int moveTaxonReferences(qint64 oldInatId, qint64 newInatId);

    // Upserts each ancestor (root-first) and `taxon` itself into the shared
    // cache, links them all into `projectId` (ancestors non-in-region;
    // `taxon` in-region iff isLeafRank(taxon.rank)), and clears any prior
    // prune-exclusion recorded against each of them -- see
    // clearProjectExclusion(). Mirrors the write sequence
    // ProjectBuilder::fetchRootDetail() uses for a project's own root spine.
    // Runs in its own transaction; rolls back and returns false if any step
    // fails.
    bool addTaxonWithAncestors(int projectId, const QList<Taxon> &ancestors, const Taxon &taxon);

    // The project's own root taxon id, or nullopt if it has none set.
    std::optional<qint64> projectRootTaxonInatId(int projectId) const;

    // The iNat ids of the project's species-rank taxa that haven't yet been checked
    // for infraspecific children (see InfraspecificFiller). When `scopeInatId` > 0,
    // only species at or below that taxon in the tree.
    QList<qint64> projectSpeciesNeedingInfraCheck(int projectId, qint64 scopeInatId = 0) const;

    // Marks a species as checked, so a later run doesn't query it again.
    bool markInfraChecked(int projectId, qint64 speciesInatId);

    // --- reads ------------------------------------------------------------

    std::optional<Place> placeByInatId(qint64 inatId) const;
    std::optional<qint64> taxonLocalId(qint64 inatId) const;
    // Batched taxonLocalId(): inat id -> taxon.id for the cached ones among
    // `inatIds` (the rest are absent). Chunked, so any list size is fine.
    QHash<qint64, qint64> taxonLocalIds(const QList<qint64> &inatIds) const;

    // A cached taxon's name and iNaturalist reference photo (empty strings when
    // the column is null; `found` is false when the taxon isn't cached at all).
    struct TaxonPhoto
    {
        QString name;
        QString commonName;
        QString photoUrl;
        QString attribution;
        bool found = false;
    };
    TaxonPhoto taxonPhoto(qint64 inatId) const;

    // The cached taxa among `inatIds` (rank, names, ancestry, parent), keyed
    // by inat id; ids not in the cache are simply absent. Chunked, so any
    // list size is fine.
    QHash<qint64, Taxon> taxaByInatIds(const QList<qint64> &inatIds) const;

    // The iNat id of a taxon whose accepted or alternative name folds to `folded`
    // (accepted preferred). Lets a caller skip a network lookup for a name
    // already cached.
    std::optional<qint64> taxonInatIdByFoldedName(const QString &folded) const;

    // Distinct genus tokens (first word of the accepted name) among a project's
    // taxa, lower-cased.
    QStringList projectGenera(int projectId) const;

    int taxonCount() const;
    std::optional<int> projectIdByName(const QString &name) const;
    // The tree's stored name (without any display decoration), or empty.
    QString projectName(int projectId) const;
    // Renames a tree. Refuses (false) an empty name, or one another tree
    // already has; renaming to its own name is a successful no-op.
    bool renameProject(int projectId, const QString &name);
    // The tree's first region (project.place_inat_id).
    std::optional<qint64> projectPlaceInatId(int projectId) const;
    // Every region of the tree, in the order they were added; empty for a
    // worldwide tree. One region unless it was built for several
    // (project_place, schema v29).
    QList<qint64> projectPlaceInatIds(int projectId) const;
    // Records the tree's regions, first region first (which ensureProject()
    // stored as project.place_inat_id).
    bool setProjectPlaces(int projectId, const QList<qint64> &placeInatIds);

    // The box around all the tree's regions, or nullopt if it has none, or
    // none of them is cached with a bbox.
    std::optional<geo::GeoBox> projectLocalityBox(int projectId) const;
    // The first region's outline, or nullopt if the project has no
    // locality or its outline hasn't been fetched (or iNaturalist has none).
    std::optional<geo::GeoShape> projectLocalityShape(int projectId) const;
    // Every region's outline that's known, one shape each (regions may
    // overlap: a point is in the locality when it's in any of them).
    QList<geo::GeoShape> projectLocalityShapes(int projectId) const;
    QList<qint64> projectTaxonInatIds(int projectId) const;
    // The taxa of every reference tree, and those photos are matched to
    // (iNat ids), each once, most useful for matching first: the matched
    // taxa (tier 0), species and below of genera with matched photos (1),
    // other species and below (2), genera (3), the rest (4).
    QList<std::pair<qint64, int>> treeTaxaByNamePriority() const;
    // How many common names (iNaturalist's and the user's) these taxa have.
    int commonNameCount(const QList<qint64> &inatIds) const;

    // One recorded conservation status or origin of a project taxon, from any
    // source and for any place -- for exporting a tree.
    struct TaxonFact
    {
        qint64 taxonInatId = 0;
        std::optional<qint64> placeInatId;
        QString value;    // the status text, or "introduced" / "native"
        QString source;
    };
    QList<TaxonFact> projectStatuses(int projectId) const;
    QList<TaxonFact> projectOrigins(int projectId) const;

    // The project's tree, parents before children (breadth-ish via rank_level).
    QList<TreeNode> projectTree(int projectId) const;

    // One species (or infraspecific / hybrid leaf taxon) in a project, with its
    // cached iNaturalist reference photo if one has been fetched.
    struct LeafPhoto
    {
        qint64 inatId = 0;
        QString name;
        QString commonName;
        QString rank;
        QString photoUrl;        // empty until ReferencePhotoFetcher fills it
        QString attribution;
    };

    // The project's leaf-rank taxa (species and below), name-sorted. When
    // `scopeInatId` > 0, only those at or below that taxon in the tree.
    QList<LeafPhoto> projectLeafPhotos(int projectId, qint64 scopeInatId = 0) const;

    // Same, but restricted to exactly this set of taxon ids (no subtree walk)
    // -- for "every photo of taxa carrying conservation status X".
    QList<LeafPhoto> projectLeafPhotos(int projectId, const QList<qint64> &taxonInatIds) const;

    // For each of `taxonInatIds`, the name of its nearest ancestor of `rank`
    // ("family", "order", "genus"...), by the shared taxon cache's
    // parent_inat_id chain. Taxa with no such ancestor cached are left out.
    QHash<qint64, QString> ancestorNamesAtRank(const QList<qint64> &taxonInatIds,
                                               const QString &rank) const;

    // iNat ids of the project's leaf-rank taxa that have no reference photo URL
    // cached yet (ReferencePhotoFetcher's work list).
    QList<qint64> projectLeafTaxaMissingPhoto(int projectId) const;

    // Local taxon ids (taxon.id, not iNat ids) of the project's members at or
    // below `rootInatId` -- the group MatchEngine::matchGroup() matches against.
    QList<qint64> projectSubtreeTaxonIds(int projectId, qint64 rootInatId) const;

private:
    QString m_connectionName;
};

} // namespace pl::taxonomy
