#include "model/ReviewQueueGroupModel.h"

#include "inat/RunSuggester.h"
#include "model/ReviewQueueModel.h"
#include "util/TaxonNames.h"

#include <QDate>
#include <QFileInfo>
#include <QLocale>

#include <algorithm>

namespace pl::model {
namespace {
// internalId of a top-level row (group header or lone capture). Child rows carry
// their parent group's index instead, which is always a small non-negative int.
constexpr quintptr kTop = ~quintptr(0);
} // namespace

ReviewQueueGroupModel::ReviewQueueGroupModel(QObject *parent)
    : QAbstractItemModel(parent)
{
}

void ReviewQueueGroupModel::setSourceModel(QAbstractItemModel *source)
{
    if (m_source == source)
        return;

    beginResetModel();
    if (m_source)
        m_source->disconnect(this);
    m_source = source;
    if (m_source) {
        const auto structural = [this] {
            beginResetModel();
            rebuild();
            endResetModel();
        };
        connect(m_source, &QAbstractItemModel::modelReset, this, structural);
        connect(m_source, &QAbstractItemModel::rowsInserted, this, structural);
        connect(m_source, &QAbstractItemModel::rowsRemoved, this, structural);
        connect(m_source, &QAbstractItemModel::rowsMoved, this, structural);
        connect(m_source, &QAbstractItemModel::layoutChanged, this, structural);
        connect(m_source, &QAbstractItemModel::dataChanged, this,
                &ReviewQueueGroupModel::onSourceDataChanged);
    }
    rebuild();
    endResetModel();
}

void ReviewQueueGroupModel::setGroupBy(GroupBy groupBy)
{
    if (m_groupBy == groupBy)
        return;
    beginResetModel();
    m_groupBy = groupBy;
    rebuild();
    endResetModel();
}

void ReviewQueueGroupModel::rebuild()
{
    m_groups.clear();
    if (!m_source)
        return;

    QHash<QString, int> byName;
    const int rows = m_source->rowCount();
    for (int r = 0; r < rows; ++r) {
        const QModelIndex src = m_source->index(r, 0);
        QString name, label, tip;
        switch (m_groupBy) {
        case GroupBy::DisplayName:
            name = label = src.data(Qt::DisplayRole).toString();
            break;
        case GroupBy::Guess:
            name = label = src.data(ReviewQueueModel::GuessNameRole).toString();
            if (name.isEmpty())   // no guess: by its own name, as before
                name = label = src.data(Qt::DisplayRole).toString();
            tip = tr("The engine guessed %1 for these photos").arg(label);
            if (const QString common = src.data(ReviewQueueModel::GuessCommonNameRole).toString();
                !common.isEmpty())
                label = names::plain(label, common);
            break;
        case GroupBy::FolderAndDate: {
            const QString folder = src.data(ReviewQueueModel::FolderPathRole).toString();
            const QDate day = src.data(ReviewQueueModel::CapturedOnRole).toDate();
            name = folder + QLatin1Char('|') + day.toString(Qt::ISODate);
            label = QStringLiteral("%1 · %2")
                        .arg(QFileInfo(folder).fileName(),
                             day.isValid() ? QLocale().toString(day, QLocale::ShortFormat) : tr("no date"));
            tip = folder;
            break;
        }
        }
        const auto it = byName.constFind(name);
        if (it == byName.constEnd()) {
            byName.insert(name, int(m_groups.size()));
            m_groups.append({name, label, tip, QList<int>{r}, {}});
        } else {
            m_groups[*it].sourceRows.append(r);
        }
    }
    splitRuns();
}

void ReviewQueueGroupModel::splitRuns()
{
    using Photo = inat::RunSuggester::Photo;
    for (Group &g : m_groups) {
        g.runs.clear();
        if (m_groupBy == GroupBy::DisplayName || g.sourceRows.size() == 1) {
            for (int r : std::as_const(g.sourceRows))
                g.runs << QList<int>{r};
            continue;
        }
        QHash<QString, QList<Photo>> byFolder;
        for (int r : std::as_const(g.sourceRows)) {
            const QModelIndex src = m_source->index(r, 0);
            Photo p;
            p.captureId = r;   // the row: all that's needed back
            p.taken = src.data(ReviewQueueModel::CapturedAtRole).toDateTime();
            byFolder[src.data(ReviewQueueModel::FolderPathRole).toString()] << p;
        }
        for (const QList<Photo> &photos : std::as_const(byFolder)) {
            for (const QList<Photo> &run : inat::RunSuggester::splitRuns(photos, inat::RunSuggester::kDefaultGapSeconds)) {
                QList<int> rows;
                for (const Photo &p : run)
                    rows << int(p.captureId);
                g.runs << rows;
            }
        }
        // In the queue's own order, by each run's earliest row there.
        std::sort(g.runs.begin(), g.runs.end(), [](const QList<int> &a, const QList<int> &b) {
            return *std::min_element(a.cbegin(), a.cend()) < *std::min_element(b.cbegin(), b.cend());
        });
    }
}

const QList<int> *ReviewQueueGroupModel::runAt(const QModelIndex &index) const
{
    if (!index.isValid() || isGroup(index))
        return nullptr;
    const bool top = index.internalId() == kTop;
    const int gi = top ? index.row() : int(index.internalId());
    const int ri = top ? 0 : index.row();
    if (gi < 0 || gi >= m_groups.size() || ri < 0 || ri >= m_groups[gi].runs.size())
        return nullptr;
    return &m_groups[gi].runs[ri];
}

QModelIndexList ReviewQueueGroupModel::photos(const QModelIndex &index) const
{
    QModelIndexList out;
    if (isGroup(index)) {
        for (const QList<int> &run : m_groups[index.row()].runs)
            for (int r : run)
                out << m_source->index(r, 0);
    } else if (const QList<int> *run = runAt(index)) {
        for (int r : *run)
            out << m_source->index(r, 0);
    }
    return out;
}

QModelIndex ReviewQueueGroupModel::index(int row, int column, const QModelIndex &parent) const
{
    if (column != 0 || row < 0)
        return {};

    if (!parent.isValid())
        return row < m_groups.size() ? createIndex(row, column, kTop) : QModelIndex();

    if (parent.internalId() != kTop)
        return {};   // capture leaves never have children
    const int gi = parent.row();
    if (gi < 0 || gi >= m_groups.size() || m_groups[gi].sourceRows.size() <= 1)
        return {};
    if (row >= m_groups[gi].runs.size())
        return {};
    return createIndex(row, column, quintptr(gi));
}

QModelIndex ReviewQueueGroupModel::parent(const QModelIndex &child) const
{
    if (!child.isValid())
        return {};
    const quintptr id = child.internalId();
    if (id == kTop)
        return {};
    return createIndex(int(id), 0, kTop);
}

int ReviewQueueGroupModel::rowCount(const QModelIndex &parent) const
{
    if (!parent.isValid())
        return int(m_groups.size());
    if (parent.internalId() != kTop)
        return 0;
    const int gi = parent.row();
    if (gi < 0 || gi >= m_groups.size())
        return 0;
    return m_groups[gi].sourceRows.size() > 1 ? int(m_groups[gi].runs.size()) : 0;
}

int ReviewQueueGroupModel::columnCount(const QModelIndex &) const
{
    return 1;
}

QVariant ReviewQueueGroupModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || !m_source)
        return {};

    const quintptr id = index.internalId();
    if (id == kTop) {
        const int gi = index.row();
        if (gi < 0 || gi >= m_groups.size())
            return {};
        const Group &g = m_groups[gi];
        if (g.sourceRows.size() == 1)
            return role == RunSizeRole ? QVariant(1) : m_source->index(g.sourceRows.first(), 0).data(role);

        // A group header is just the shared name and a count — deliberately no
        // thumbnail; expanding it reveals the photos.
        switch (role) {
        case RunSizeRole:
            return int(g.sourceRows.size());
        case Qt::DisplayRole:
            return QStringLiteral("%1  (%2)")
                .arg(g.label.isEmpty() ? tr("Unnamed") : g.label)
                .arg(g.sourceRows.size());
        case Qt::ToolTipRole:
            return g.tip.isEmpty() ? tr("%1 to review under this name").arg(g.sourceRows.size())
                                   : g.tip;
        default:
            return {};
        }
    }

    const QList<int> *run = runAt(index);
    if (!run)
        return {};
    const QModelIndex first = m_source->index(run->first(), 0);
    if (role == RunSizeRole)
        return int(run->size());
    if (role == Qt::DisplayRole && run->size() > 1) {
        // Named: the name they share. By the camera: the first and last.
        if (const QString name = first.data(ReviewQueueModel::NameTextRole).toString(); !name.isEmpty())
            return tr("%1\n%2 photos").arg(name).arg(run->size());
        const QString from = first.data(ReviewQueueModel::BaseNameRole).toString();
        const QString to = m_source->index(run->last(), 0).data(ReviewQueueModel::BaseNameRole).toString();
        return tr("%1 to %2\n%3 photos").arg(from, to).arg(run->size());
    }
    return first.data(role);
}

Qt::ItemFlags ReviewQueueGroupModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    if (isGroup(index))
        return Qt::ItemIsEnabled;   // can expand/collapse, but selection lands on a capture
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

QHash<int, QByteArray> ReviewQueueGroupModel::roleNames() const
{
    return m_source ? m_source->roleNames() : QAbstractItemModel::roleNames();
}

bool ReviewQueueGroupModel::isGroup(const QModelIndex &index) const
{
    if (!index.isValid() || index.internalId() != kTop)
        return false;
    const int gi = index.row();
    return gi >= 0 && gi < m_groups.size() && m_groups[gi].sourceRows.size() > 1;
}

QString ReviewQueueGroupModel::groupName(const QModelIndex &index) const
{
    if (!index.isValid())
        return {};
    const quintptr id = index.internalId();
    const int gi = (id == kTop) ? index.row() : int(id);
    return (gi >= 0 && gi < m_groups.size()) ? m_groups[gi].name : QString();
}

QModelIndexList ReviewQueueGroupModel::groupMembers(const QModelIndex &index) const
{
    if (!isGroup(index))
        return index.isValid() ? QModelIndexList{index} : QModelIndexList{};
    QModelIndexList out;
    const int n = int(m_groups[index.row()].runs.size());
    for (int i = 0; i < n; ++i)
        out << createIndex(i, 0, quintptr(index.row()));
    return out;
}

int ReviewQueueGroupModel::captureCount() const
{
    int n = 0;
    for (const Group &g : m_groups)
        n += g.runs.size();
    return n;
}

QModelIndex ReviewQueueGroupModel::captureAt(int n) const
{
    if (n < 0)
        return {};
    int seen = 0;
    for (int gi = 0; gi < m_groups.size(); ++gi) {
        const int sz = int(m_groups[gi].runs.size());
        if (n < seen + sz) {
            const int local = n - seen;
            return m_groups[gi].sourceRows.size() == 1 ? createIndex(gi, 0, kTop) : createIndex(local, 0, quintptr(gi));
        }
        seen += sz;
    }
    return {};
}

int ReviewQueueGroupModel::captureNumberOf(const QModelIndex &index) const
{
    if (!index.isValid())
        return -1;
    const quintptr id = index.internalId();
    int seen = 0;
    if (id == kTop) {
        for (int gi = 0; gi < m_groups.size(); ++gi) {
            if (gi == index.row())
                return m_groups[gi].sourceRows.size() == 1 ? seen : -1;
            seen += m_groups[gi].runs.size();
        }
        return -1;
    }
    const int target = int(id);
    for (int gi = 0; gi < m_groups.size(); ++gi) {
        if (gi == target)
            return seen + index.row();
        seen += m_groups[gi].runs.size();
    }
    return -1;
}

QModelIndex ReviewQueueGroupModel::groupParentOf(const QModelIndex &index) const
{
    if (!index.isValid() || index.internalId() == kTop)
        return {};
    return createIndex(int(index.internalId()), 0, kTop);
}

void ReviewQueueGroupModel::onSourceDataChanged(const QModelIndex &topLeft,
                                                const QModelIndex &bottomRight,
                                                const QList<int> &roles)
{
    if (!topLeft.isValid() || !bottomRight.isValid())
        return;
    const int lo = topLeft.row();
    const int hi = bottomRight.row();

    for (int gi = 0; gi < m_groups.size(); ++gi) {
        const Group &g = m_groups[gi];
        const bool grouped = g.sourceRows.size() > 1;
        for (int ri = 0; ri < g.runs.size(); ++ri) {
            // A row shows its first photo.
            if (const int sr = g.runs[ri].first(); sr < lo || sr > hi)
                continue;
            // The header shows only a static name + count, so leaf updates
            // (thumbnails arriving, etc.) never need to reach it.
            const QModelIndex leaf = grouped ? createIndex(ri, 0, quintptr(gi)) : createIndex(gi, 0, kTop);
            emit dataChanged(leaf, leaf, roles);
        }
    }
}

} // namespace pl::model
