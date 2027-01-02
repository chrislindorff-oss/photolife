#pragma once

#include <QAbstractItemModel>
#include <QHash>
#include <QList>
#include <QString>

namespace pl::model {

// A two-level tree over the flat review queue (usually a QSortFilterProxyModel
// on ReviewQueueModel): captures that share a key -- their display name, the
// engine's guess, or their folder and day (setGroupBy) -- are gathered under a
// collapsible group row; a key with only one capture stays a plain top-level
// row. Leaf rows forward every role straight through to the source, so the
// existing ReviewQueueModel::Roles keep working; group rows carry a "Name (n)"
// label and the first member's thumbnail.
//
// Photos of one folder taken within 30 seconds of each other, each to the
// next, are one row (not by display name, nor without a time): it answers for
// its first photo, with RunSizeRole, and photos() gives them all. "Leaf" below
// is such a row, of one photo or several.
//
// The structure is rebuilt whenever the source's row set changes; per-row data
// updates (thumbnails arriving, etc.) are forwarded in place without a reset.
class ReviewQueueGroupModel : public QAbstractItemModel
{
    Q_OBJECT

public:
    enum class GroupBy {
        DisplayName,     // same name (file or folder name)
        Guess,           // same engine guess, for confirming many together
        FolderAndDate,   // same folder and day taken, for photos with no guess
    };

    enum Roles { RunSizeRole = Qt::UserRole + 200 };   // photos in the row (a group: in all of it)

    explicit ReviewQueueGroupModel(QObject *parent = nullptr);

    void setGroupBy(GroupBy groupBy);
    GroupBy groupBy() const { return m_groupBy; }

    void setSourceModel(QAbstractItemModel *source);
    QAbstractItemModel *sourceModel() const { return m_source; }

    QModelIndex index(int row, int column, const QModelIndex &parent = {}) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

    // The photos of a row, as rows of the source: a leaf's one or several, a
    // group's every one.
    QModelIndexList photos(const QModelIndex &index) const;

    // True for a top-level row that stands for >1 capture (has an expander).
    bool isGroup(const QModelIndex &index) const;

    // The grouping key behind any row (group header, grouped leaf, or lone
    // row): the display name, the guess, or "folder|yyyy-MM-dd".
    QString groupName(const QModelIndex &index) const;

    // Every capture leaf under a group header (the row itself for a lone row
    // or a leaf).
    QModelIndexList groupMembers(const QModelIndex &index) const;

    // Flat walk of every capture leaf, top to bottom, ignoring expansion — for
    // queue navigation (next / previous / skip).
    int captureCount() const;
    QModelIndex captureAt(int n) const;
    int captureNumberOf(const QModelIndex &index) const;   // -1 if not a capture leaf

    // The group header a grouped leaf sits under; invalid for a lone row.
    QModelIndex groupParentOf(const QModelIndex &index) const;

private:
    struct Group
    {
        QString name;            // the key
        QString label;           // what the header shows
        QString tip;
        QList<int> sourceRows;   // >= 1; size 1 means a lone top-level row
        QList<QList<int>> runs;  // the same, as the rows under it: each one photo or several
    };
    const QList<int> *runAt(const QModelIndex &index) const;   // null: a group, or not a row

    void rebuild();
    void splitRuns();
    void onSourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight,
                             const QList<int> &roles);

    QAbstractItemModel *m_source = nullptr;
    QList<Group> m_groups;
    GroupBy m_groupBy = GroupBy::DisplayName;
};

} // namespace pl::model
