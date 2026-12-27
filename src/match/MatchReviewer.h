#pragma once

#include <QList>
#include <QString>
#include <QVariant>

namespace pl::match {

// Applies a reviewer's decisions to the catalogue: writes capture_match rows
// tagged decided_by='user' (which the engine then never overwrites) and learns
// name_alias entries so the same oddity is not queued again.
//
// What a decision may change for one capture, read just before it is made,
// so Undo can put it all back: the capture's match rows (the engine's guess
// and its confidence), the learned names Confirm or Not a Taxon could write,
// and the folder's kind.
struct DecisionSnapshot
{
    struct MatchRow
    {
        QVariant taxonId; // taxon.id, not the iNat id
        QVariant matchedRank, method, confidence, status, qualifier, note, decidedBy, decidedAt,
            decidedNameText;
    };
    struct AliasRow
    {
        QString rawFolded;
        QString scope;
        bool existed = false;
        QVariant rawText, taxonId, notATaxon;
    };
    qint64 captureId = 0;
    bool found = false;
    QList<MatchRow> matches;
    QList<AliasRow> aliases;
    int folderId = 0;
    QString folderKind;
};

// Give it an open connection name; all calls run on the caller's thread.
class MatchReviewer
{
public:
    explicit MatchReviewer(QString connectionName);

    // Confirm the capture as `taxonInatId` (0 = keep whatever taxon the current
    // match already points at). When `learnAlias`, the capture's parsed name is
    // recorded as an alias for the taxon. Returns false if there is nothing to
    // confirm.
    bool confirm(qint64 captureId, qint64 taxonInatId = 0, bool learnAlias = true);

    // The capture has no acceptable match — drop it from the queue.
    bool reject(qint64 captureId);

    // Match at genus level (for "Genus sp." and friends).
    bool setGenusOnly(qint64 captureId, qint64 genusInatId);

    // Record "this is not a taxon" (a locality / staging folder). Scoped to the
    // capture's folder by default, or globally. Also reclassifies the folder.
    bool markNotATaxon(qint64 captureId, bool folderScope = true);

    // Re-open a decided capture so the engine will reconsider it.
    bool resetToPending(qint64 captureId);

    // Read what a decision on `captureId` could change (see DecisionSnapshot).
    DecisionSnapshot snapshot(qint64 captureId) const;

    // Put back what the snapshots recorded, in one transaction. Where several
    // snapshots record the same learned name or folder, the first one -- the
    // oldest state -- is the one put back. Returns the captures restored.
    int restore(const QList<DecisionSnapshot> &snapshots);

    // For a decision MatchEngine reported as possibly stale (the file was
    // renamed since): keep it as it is, and record the current name so the
    // same rename isn't reported again.
    bool keepDecision(qint64 captureId);

    // Apply one taxon to every capture in a folder (optionally its subtree).
    // `onlyPending` leaves already-decided captures alone. Returns the count.
    int applyTaxonToFolder(int folderId, qint64 taxonInatId, bool recursive,
                           bool onlyPending = true);

    // Mark a folder subtree as "ignored" (staging) so its captures leave the
    // queue. Returns the folder count updated.
    int ignoreFolderTree(int folderId);

    QString error() const { return m_error; }

private:
    struct CaptureInfo
    {
        int folderId = 0;
        QString nameText;
        QString folderName;
        QString folderPath;
        bool found = false;
    };
    CaptureInfo captureInfo(qint64 captureId) const;
    bool writeDecision(qint64 captureId, qint64 taxonInatId, const QString &status,
                       const QString &matchedRank, const QString &qualifier);
    void learnAlias(const QString &rawText, qint64 taxonInatId, const QString &scope);
    bool fail(const QString &what);

    QString m_connectionName;
    mutable QString m_error;
};

} // namespace pl::match
