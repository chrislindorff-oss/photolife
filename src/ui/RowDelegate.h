#pragma once

#include <QStyledItemDelegate>

namespace pl {

// A two-line list row in the Phase 10 style: the item's text in bold with
// chips at the right ("text|tone", tone accent / ok / warn / muted), then a
// muted detail line with a count at its right. A checkable item gets its
// tick box at the left, and the lines start after it.
class RowDelegate : public QStyledItemDelegate
{
public:
    enum Role { ChipsRole = Qt::UserRole + 2, DetailRole, CountRole };

    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

} // namespace pl
