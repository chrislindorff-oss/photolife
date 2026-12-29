#include "ui/RowDelegate.h"

#include "ui/Theme.h"

#include <QApplication>
#include <QPainter>
#include <QStyle>

namespace pl {

void RowDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QString name = opt.text;
    opt.text.clear();
    QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);   // with the tick box, if any

    const ThemeColors &t = currentThemeColors();
    const bool selected = opt.state & QStyle::State_Selected;
    QRect r = opt.rect.adjusted(10, 6, -10, -6);
    if (opt.features & QStyleOptionViewItem::HasCheckIndicator) {
        const QRect check = style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &opt, opt.widget);
        r.setLeft(check.right() + 10);
    }
    const bool enabled = opt.state & QStyle::State_Enabled;
    const QFontMetrics fm(opt.font);
    QFont bold = opt.font;
    bold.setBold(true);
    const QFontMetrics bfm(bold);
    const int line = fm.height();
    const QColor text = selected ? opt.palette.color(QPalette::HighlightedText)
                        : enabled ? t.textPrimary
                                  : t.textMuted;
    const QColor muted = selected ? opt.palette.color(QPalette::HighlightedText) : t.textMuted;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    // The chips, right to left from the top right.
    int right = r.right() + 1;
    const QStringList chips = index.data(ChipsRole).toStringList();
    for (auto it = chips.crbegin(); it != chips.crend(); ++it) {
        const QString chip = it->section(QLatin1Char('|'), 0, 0);
        const QString toneName = it->section(QLatin1Char('|'), 1, 1);
        const QColor tone = toneName == QLatin1String("accent") ? t.accent
                            : toneName == QLatin1String("ok")   ? t.statusOk
                            : toneName == QLatin1String("warn") ? t.statusWarn
                                                                : t.textMuted;
        const int w = fm.horizontalAdvance(chip) + 14;
        const QRect chipRect(right - w, r.top(), w, line + 2);
        QColor fill = tone;
        fill.setAlpha(36);
        painter->setPen(QPen(tone, 1));
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(chipRect).adjusted(0.5, 0.5, -0.5, -0.5), chipRect.height() / 2.0,
                                 chipRect.height() / 2.0);
        painter->setPen(selected ? opt.palette.color(QPalette::HighlightedText) : tone);
        painter->drawText(chipRect, Qt::AlignCenter, chip);
        right -= w + 6;
    }
    painter->setFont(bold);
    painter->setPen(text);
    const QRect nameRect(r.left(), r.top(), right - r.left() - 6, line + 2);
    painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, bfm.elidedText(name, Qt::ElideRight, nameRect.width()));
    painter->setFont(opt.font);
    const QString count = index.data(CountRole).toString();
    const int countW = count.isEmpty() ? 0 : fm.horizontalAdvance(count) + 12;
    const QRect second(r.left(), r.top() + line + 4, r.width(), line);
    painter->setPen(muted);
    painter->drawText(second.adjusted(0, 0, -countW, 0), Qt::AlignLeft | Qt::AlignVCenter,
                      fm.elidedText(index.data(DetailRole).toString(), Qt::ElideMiddle, second.width() - countW));
    if (!count.isEmpty()) {
        painter->setPen(text);
        painter->drawText(second, Qt::AlignRight | Qt::AlignVCenter, count);
    }
    painter->restore();
}

QSize RowDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
    return {200, option.fontMetrics.height() * 2 + 18};
}

} // namespace pl
