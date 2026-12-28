#include "ui/PlacePicker.h"

#include <QApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QScreen>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTreeView>
#include <QVBoxLayout>

namespace pl {

namespace {
enum Role { KindRole = Qt::UserRole + 1, KeyRole, NameRole, SavedRole };
enum Kind { Anywhere = 1, NoPlace, Place, Saved, Heading };

void addPlaces(QStandardItem *parent, const QList<coverage::PlaceCount> &places)
{
    for (const coverage::PlaceCount &p : places) {
        auto *name = new QStandardItem(p.name);
        name->setData(Place, KindRole);
        name->setData(p.key, KeyRole);
        name->setData(p.name, NameRole);
        name->setToolTip(QCoreApplication::translate("pl::PlacePicker", "%1: %n species", nullptr, p.species)
                             .arg(p.key));
        auto *count = new QStandardItem(QLocale().toString(p.species));
        count->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        count->setData(Place, KindRole);
        addPlaces(name, p.children);
        parent->appendRow({name, count});
    }
}
} // namespace

PlacePicker::PlacePicker(QWidget *parent) : QFrame(parent, Qt::Popup)
{
    setFrameShape(QFrame::StyledPanel);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Type a town, state or country…"));
    m_search->setClearButtonEnabled(true);
    // Its two columns from the start, so the header's sizing below has sections
    // to size (and keeps them: setPlaces empties the rows, not the columns).
    m_model = new QStandardItemModel(0, 2, this);
    m_model->setHorizontalHeaderLabels({tr("Place"), tr("Species")});
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setRecursiveFilteringEnabled(true);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setFilterKeyColumn(0);
    m_view = new QTreeView(this);
    m_view->setModel(m_proxy);
    m_view->setHeaderHidden(false);
    m_view->setUniformRowHeights(true);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->header()->setStretchLastSection(false);
    m_view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_view->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_proxy->setFilterFixedString(text.trimmed());
        if (!text.trimmed().isEmpty())
            m_view->expandAll();
    });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        // The first place shown that matches the words itself.
        const QString words = m_search->text().trimmed();
        std::function<QModelIndex(const QModelIndex &)> first = [&](const QModelIndex &parent) -> QModelIndex {
            for (int r = 0; r < m_proxy->rowCount(parent); ++r) {
                const QModelIndex idx = m_proxy->index(r, 0, parent);
                const int kind = idx.data(KindRole).toInt();
                if (kind != Heading && idx.data().toString().contains(words, Qt::CaseInsensitive))
                    return idx;
                if (const QModelIndex inner = first(idx); inner.isValid())
                    return inner;
            }
            return {};
        };
        const QModelIndex current = m_view->currentIndex();
        pick(current.isValid() ? current : first(QModelIndex()));
    });
    connect(m_view, &QAbstractItemView::clicked, this, &PlacePicker::pick);
    connect(m_view, &QAbstractItemView::activated, this, &PlacePicker::pick);
    m_search->installEventFilter(this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(m_search);
    layout->addWidget(m_view, 1);
    resize(360, 420);
}

void PlacePicker::setPlaces(const QList<coverage::PlaceCount> &places, const QList<geo::SavedPlace> &saved)
{
    m_saved = saved;
    m_model->removeRows(0, m_model->rowCount());
    auto *anywhere = new QStandardItem(tr("Anywhere"));
    anywhere->setData(Anywhere, KindRole);
    m_model->appendRow({anywhere, new QStandardItem});
    auto *noPlace = new QStandardItem(tr("No place looked up"));
    noPlace->setData(NoPlace, KindRole);
    noPlace->setToolTip(tr("Photos with no town looked up from their GPS: no GPS, or not looked up yet"));
    m_model->appendRow({noPlace, new QStandardItem});
    if (!saved.isEmpty()) {
        auto *heading = new QStandardItem(tr("Saved places"));
        heading->setData(Heading, KindRole);
        heading->setSelectable(false);
        QFont bold = heading->font();
        bold.setBold(true);
        heading->setFont(bold);
        for (int i = 0; i < saved.size(); ++i) {
            auto *item = new QStandardItem(saved.at(i).name);
            item->setData(Saved, KindRole);
            item->setData(i, SavedRole);
            item->setToolTip(tr("An area saved from the map: the photos inside it"));
            heading->appendRow({item, new QStandardItem});
        }
        m_model->appendRow({heading, new QStandardItem});
    }
    addPlaces(m_model->invisibleRootItem(), places);
    if (places.isEmpty()) {
        auto *none = new QStandardItem(tr("No towns looked up yet for this tree's photos"));
        none->setData(Heading, KindRole);
        none->setEnabled(false);
        m_model->appendRow({none, new QStandardItem});
    }
}

void PlacePicker::popup(QWidget *anchor)
{
    m_search->clear();
    m_view->collapseAll();
    // Saved places, and a lone country, open.
    for (int r = 0; r < m_proxy->rowCount(); ++r) {
        const QModelIndex idx = m_proxy->index(r, 0);
        if (idx.data(KindRole).toInt() == Heading)
            m_view->expand(idx);
    }
    int countries = 0;
    for (int r = 0; r < m_proxy->rowCount(); ++r)
        countries += m_proxy->index(r, 0).data(KindRole).toInt() == Place ? 1 : 0;
    if (countries == 1) {
        for (int r = 0; r < m_proxy->rowCount(); ++r) {
            const QModelIndex idx = m_proxy->index(r, 0);
            if (idx.data(KindRole).toInt() == Place)
                m_view->expand(idx);
        }
    }
    QPoint at = anchor->mapToGlobal(QPoint(0, anchor->height()));
    if (const QScreen *screen = anchor->screen()) {
        const QRect area = screen->availableGeometry();
        at.setX(std::min(at.x(), area.right() - width()));
        if (at.y() + height() > area.bottom())
            at.setY(anchor->mapToGlobal(QPoint(0, 0)).y() - height());
    }
    move(at);
    show();
    m_search->setFocus();
}

bool PlacePicker::eventFilter(QObject *watched, QEvent *event)
{
    // Down from the search box goes into the list.
    if (watched == m_search && event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Down) {
        m_view->setFocus();
        if (!m_view->currentIndex().isValid())
            m_view->setCurrentIndex(m_proxy->index(0, 0));
        return true;
    }
    return QFrame::eventFilter(watched, event);
}

void PlacePicker::pick(const QModelIndex &proxyIndex)
{
    if (!proxyIndex.isValid())
        return;
    const QModelIndex idx = proxyIndex.sibling(proxyIndex.row(), 0);
    coverage::PhotoFilter where;
    switch (idx.data(KindRole).toInt()) {
    case Anywhere:
        break;
    case NoPlace:
        where.noPlace = true;
        where.whereLabel = tr("No place looked up");
        break;
    case Place:
        where.place = idx.data(KeyRole).toString();
        where.placeName = idx.data(NameRole).toString();
        where.whereLabel = where.placeName;
        break;
    case Saved: {
        const geo::SavedPlace saved = m_saved.value(idx.data(SavedRole).toInt());
        where.area = saved.box;
        where.whereLabel = saved.name;
        break;
    }
    default:
        return;   // a heading
    }
    hide();
    emit chosen(where);
}

} // namespace pl
