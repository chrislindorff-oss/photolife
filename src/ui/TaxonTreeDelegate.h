#pragma once

#include <QStyledItemDelegate>

namespace pl {

// The Reference Trees panel's tree rows, in one column that fits the panel:
// the rank (muted, for groups: "gen."), the name, the common name (muted),
// and at the right the coverage -- "3/7" with a small bar for a group, a ✔
// for a species photographed. Long names are cut short, never pushed off the
// edge, so the panel never scrolls sideways. Other columns (Seen) are drawn
// as usual.
class TaxonTreeDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    bool helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                   const QModelIndex &index) override;

    // What a row shows (tests): the rank's short form ("gen.", or empty for
    // a species), and the coverage at the right ("3/7", "✔", or empty).
    static QString rankPrefix(const QString &rank);
    static QString coverageText(const QModelIndex &index);
    // The part a group's bar fills (0–1), or -1 for none.
    static double coverageFraction(const QModelIndex &index);
};

} // namespace pl
