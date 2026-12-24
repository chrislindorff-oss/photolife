#pragma once

#include "coverage/PhotoFilter.h"
#include "coverage/PhotoStats.h"
#include "geo/SavedPlaces.h"

#include <QFrame>

class QLineEdit;
class QSortFilterProxyModel;
class QStandardItemModel;
class QTreeView;

namespace pl {

// Where, above the reference tree: a pop-up list of the places the tree's
// photos were taken -- Country > State > Town, as looked up from their GPS,
// with how many species each -- and the places saved from the map at the
// top. Typing narrows it (a match keeps its country and state showing).
class PlacePicker : public QFrame
{
    Q_OBJECT

public:
    explicit PlacePicker(QWidget *parent = nullptr);

    void setPlaces(const QList<coverage::PlaceCount> &places, const QList<geo::SavedPlace> &saved);
    // Opens under `anchor`, the search box ready for typing.
    void popup(QWidget *anchor);

signals:
    // The place part of a filter: `place`, `placeName`, `area` and
    // `whereLabel` set -- all empty for Anywhere.
    void chosen(const coverage::PhotoFilter &where);

private:
    void pick(const QModelIndex &proxyIndex);
    bool eventFilter(QObject *watched, QEvent *event) override;

    QLineEdit *m_search = nullptr;
    QTreeView *m_view = nullptr;
    QStandardItemModel *m_model = nullptr;
    QSortFilterProxyModel *m_proxy = nullptr;
    QList<geo::SavedPlace> m_saved;
};

} // namespace pl
