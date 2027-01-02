#pragma once

#include <QAbstractListModel>
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QSet>
#include <QString>

namespace pl {
class Database;
}
namespace pl::thumb {
class ThumbnailCache;
}

namespace pl::model {

// The review queue: every capture whose match is still pending or unresolved,
// with the engine's current guess, ordered by folder then file name.
class ReviewQueueModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles {
        CaptureIdRole = Qt::UserRole + 1,
        FolderIdRole,
        FolderPathRole,
        BaseNameRole,
        NameTextRole,
        PreviewPathRole,
        GuessNameRole,
        GuessInatIdRole,
        ConfidenceRole,
        NoteRole,
        QualifierRole,
        SearchTextRole,   // name + folder + guess, joined, for the filter box
        HasCandidateRole, // true if the engine found any taxon candidate at all
        CapturedOnRole,   // QDate the photo was taken (invalid when unknown)
        SuggestedRole,    // true when the guess is iNaturalist's (Suggest Names)
        CapturedAtRole,   // QDateTime it was taken (invalid when only the day, or nothing, is known)
        PreviewHashRole,
        GuessCommonNameRole,
    };

    ReviewQueueModel(pl::Database &db, pl::thumb::ThumbnailCache &thumbs,
                     QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;

    void reload();
    void dropCapture(qint64 captureId);
    void dropCaptures(const QSet<qint64> &captureIds);   // several at once: one reset

    // Photos whose files aren't where the catalogue has them: left out of the
    // queue and its counts, by every reload() too, until they're back. True
    // when that changed what's in the queue.
    bool setGone(const QSet<qint64> &captureIds);
    // Those of them that would be in the queue.
    const QSet<qint64> &goneIds() const { return m_goneHere; }
    // Everything in the queue, the gone ones too when asked.
    QList<qint64> captureIds(bool withGone = false) const;

    int queueCount() const { return int(m_rows.size()); }
    int noCandidateCount() const;
    int pendingInFolder(int folderId) const;
    int pendingUnderFolder(const QString &folderPath) const;

private:
    struct Row
    {
        qint64 id = 0;
        int folderId = 0;
        QString folderPath;
        QString baseName;
        QString nameText;
        QString previewPath;
        QString previewHash;
        QString guessName;
        QString guessCommon;
        qint64 guessInatId = 0;
        double confidence = 0.0;
        QString note;
        QString qualifier;
        QDate capturedOn;
        QDateTime capturedAt;
        bool suggested = false;
    };

    void onThumbnailReady(const QString &contentHash, int longestEdge);

    pl::Database &m_db;
    pl::thumb::ThumbnailCache &m_thumbs;
    QList<Row> m_rows;
    QSet<qint64> m_gone;        // as last checked
    QSet<qint64> m_goneHere;    // those left out of m_rows
    QHash<QString, QList<int>> m_rowsByHash;
    QIcon m_placeholder;
};

} // namespace pl::model
