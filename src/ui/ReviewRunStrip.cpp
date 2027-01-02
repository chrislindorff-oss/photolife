#include "ui/ReviewRunStrip.h"

#include "thumb/ThumbnailCache.h"
#include "ui/Theme.h"
#include "ui/ThemeManager.h"

#include <QAbstractListModel>
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListView>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace pl {
namespace {
constexpr QSize kThumb(92, 70);
constexpr int kPad = 3;
} // namespace

class RunStripModel : public QAbstractListModel
{
public:
    RunStripModel(thumb::ThumbnailCache &thumbs, QObject *parent) : QAbstractListModel(parent), m_thumbs(thumbs)
    {
        connect(&m_thumbs, &thumb::ThumbnailCache::ready, this, [this](const QString &hash, int) {
            for (int r = 0; r < m_photos.size(); ++r)
                if (m_photos.at(r).hash == hash)
                    emit dataChanged(index(r), index(r), {Qt::DecorationRole});
        });
    }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_photos.size()); }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= m_photos.size())
            return {};
        const ReviewRunStrip::Photo &p = m_photos.at(index.row());
        switch (role) {
        case Qt::ToolTipRole:
        case Qt::AccessibleTextRole:
            return p.name;
        case Qt::CheckStateRole:
            return m_left.contains(p.id) ? Qt::Unchecked : Qt::Checked;
        case Qt::DecorationRole:
            return p.path.isEmpty() ? QPixmap() : m_thumbs.thumbnail(p.hash, p.path, thumb::ThumbnailCache::kGridPx);
        default:
            return {};
        }
    }

    void setPhotos(const QList<ReviewRunStrip::Photo> &photos)
    {
        QSet<qint64> before, now;
        for (const auto &p : std::as_const(m_photos))
            before << p.id;
        for (const auto &p : photos)
            now << p.id;
        beginResetModel();
        m_photos = photos;
        if (before != now)
            m_left.clear();
        endResetModel();
    }

    void setChosen(int row, bool chosen)
    {
        const qint64 id = m_photos.at(row).id;
        if (chosen)
            m_left.remove(id);
        else
            m_left.insert(id);
        emit dataChanged(index(row), index(row), {Qt::CheckStateRole});
    }

    int rowOf(qint64 id) const
    {
        for (int r = 0; r < m_photos.size(); ++r)
            if (m_photos.at(r).id == id)
                return r;
        return -1;
    }

    thumb::ThumbnailCache &m_thumbs;
    QList<ReviewRunStrip::Photo> m_photos;
    QSet<qint64> m_left;   // unticked
    qint64 m_shown = 0;
};

namespace {

QRect tickRect(const QRect &cell)
{
    const int side = QApplication::style()->pixelMetric(QStyle::PM_IndicatorWidth);
    return {cell.left() + kPad + 4, cell.top() + kPad + 4, side, side};
}

class StripDelegate : public QStyledItemDelegate
{
public:
    StripDelegate(RunStripModel *model, std::function<void()> changed, std::function<void(qint64)> picked,
                  QObject *parent)
        : QStyledItemDelegate(parent), m_model(model), m_changed(std::move(changed)), m_picked(std::move(picked))
    {
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return kThumb + QSize(2 * kPad, 2 * kPad);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto &colors = ThemeManager::instance().colors();
        const bool ticked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        const QRect cell = option.rect.adjusted(kPad, kPad, -kPad, -kPad);
        p->save();
        p->fillRect(cell, colors.placeholder);
        if (const QPixmap pm = index.data(Qt::DecorationRole).value<QPixmap>(); !pm.isNull()) {
            // Filling its cell, cropped at the edges.
            const QSizeF part = QSizeF(cell.size()).scaled(pm.size(), Qt::KeepAspectRatio);
            const QRectF from(QPointF((pm.width() - part.width()) / 2, (pm.height() - part.height()) / 2), part);
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->setOpacity(ticked ? 1.0 : 0.35);
            p->drawPixmap(QRectF(cell), pm, from);
            p->setOpacity(1.0);
        }
        if (m_model->m_photos.at(index.row()).id == m_model->m_shown
            || (option.state & QStyle::State_HasFocus)) {
            p->setPen(QPen(colors.accent, 2));
            p->drawRect(cell);
        }
        QStyleOptionViewItem tick(option);
        tick.rect = tickRect(option.rect);
        p->fillRect(tick.rect.adjusted(-2, -2, 2, 2), option.palette.color(QPalette::Base));
        tick.state = QStyle::State_Enabled | (ticked ? QStyle::State_On : QStyle::State_Off);
        const QStyle *style = option.widget ? option.widget->style() : QApplication::style();
        style->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck, &tick, p, option.widget);
        p->restore();
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override
    {
        // The tick only ticks (Space, from the keyboard); anywhere else shows the photo.
        if (event->type() == QEvent::KeyPress) {
            if (static_cast<QKeyEvent *>(event)->key() != Qt::Key_Space)
                return false;
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() != Qt::LeftButton)
                return false;
            if (!tickRect(option.rect).adjusted(-5, -5, 5, 5).contains(mouse->pos())) {
                m_picked(m_model->m_photos.at(index.row()).id);
                return true;
            }
        } else {
            return false;
        }
        m_model->setChosen(index.row(), index.data(Qt::CheckStateRole).toInt() != Qt::Checked);
        m_changed();
        return true;
    }

private:
    RunStripModel *m_model;
    std::function<void()> m_changed;
    std::function<void(qint64)> m_picked;
};

} // namespace

ReviewRunStrip::ReviewRunStrip(thumb::ThumbnailCache &thumbs, QWidget *parent)
    : QWidget(parent), m_model(new RunStripModel(thumbs, this)), m_view(new QListView(this)), m_count(new QLabel(this)),
      m_all(new QToolButton(this))
{
    const auto changed = [this] {
        updateCount();
        emit chosenChanged();
    };
    m_view->setModel(m_model);
    m_view->setItemDelegate(new StripDelegate(m_model, changed, [this](qint64 id) { emit photoPicked(id); }, m_view));
    m_view->setFlow(QListView::LeftToRight);
    m_view->setWrapping(false);
    m_view->setUniformItemSizes(true);
    m_view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_view->setSelectionMode(QAbstractItemView::NoSelection);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setFocusPolicy(Qt::TabFocus);   // a click leaves the keyboard with the queue
    m_view->setFixedHeight(kThumb.height() + 2 * kPad + m_view->horizontalScrollBar()->sizeHint().height() + 2);
    m_view->setAccessibleName(tr("The photos this decision covers"));
    m_count->setProperty("keyHint", true);   // muted
    connect(m_all, &QToolButton::clicked, this, [this, changed] {
        const bool tick = !m_model->m_left.isEmpty();
        for (int r = 0; r < m_model->rowCount(); ++r)
            m_model->setChosen(r, tick);
        changed();
    });
    m_all->setFocusPolicy(Qt::TabFocus);

    auto *line = new QHBoxLayout;
    line->addWidget(m_count);
    line->addWidget(m_all);
    line->addStretch(1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->addLayout(line);
    layout->addWidget(m_view);
    hide();
}

void ReviewRunStrip::setPhotos(const QList<Photo> &photos)
{
    const bool same = photos.size() == m_model->m_photos.size()
                      && std::equal(photos.cbegin(), photos.cend(), m_model->m_photos.cbegin(),
                                    [](const Photo &a, const Photo &b) { return a.id == b.id && a.path == b.path; });
    if (!same)
        m_model->setPhotos(photos);
    setVisible(photos.size() > 1);
    updateCount();
}

void ReviewRunStrip::setShown(qint64 id)
{
    m_model->m_shown = id;
    if (const int row = m_model->rowOf(id); row >= 0)
        m_view->scrollTo(m_model->index(row));
    m_view->viewport()->update();
}

int ReviewRunStrip::count() const
{
    return m_model->rowCount();
}

QList<qint64> ReviewRunStrip::chosen() const
{
    QList<qint64> ids;
    for (const Photo &p : std::as_const(m_model->m_photos))
        if (!m_model->m_left.contains(p.id))
            ids << p.id;
    return ids;
}

void ReviewRunStrip::setChosen(qint64 id, bool chosen)
{
    const int row = m_model->rowOf(id);
    if (row < 0 || count() < 2)   // the only photo is always the one decided
        return;
    m_model->setChosen(row, chosen);
    updateCount();
    emit chosenChanged();
}

void ReviewRunStrip::toggle(qint64 id)
{
    setChosen(id, m_model->m_left.contains(id));
}

void ReviewRunStrip::updateCount()
{
    const int total = count(), left = int(m_model->m_left.size());
    m_count->setText(left == 0 ? tr("All %1 photos chosen").arg(total) : tr("%1 of %2 photos chosen").arg(total - left).arg(total));
    m_all->setText(left == 0 ? tr("Untick All") : tr("Tick All"));
}

} // namespace pl
