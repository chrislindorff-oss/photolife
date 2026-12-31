#include "ui/MatchRowDelegate.h"

#include "ui/Theme.h"
#include "ui/ThemeTokens.h"

#include <QApplication>
#include <QPainter>
#include <QStyle>

#include <algorithm>

namespace pl {

namespace {
constexpr int kPad = 8;

QFont scaled(QFont font, double by)
{
    if (font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() * by);
    else
        font.setPixelSize(qRound(font.pixelSize() * by));
    return font;
}
} // namespace

QFont MatchRowDelegate::timeFont(const QFont &base, double scale)
{
    QFont font = scaled(base, scale);
    font.setBold(true);
    return font;
}

QColor MatchRowDelegate::toneColour(const QString &tone, const ThemeColors &colours)
{
    return tone == QLatin1String("ok")     ? colours.statusOk
           : tone == QLatin1String("warn") ? colours.statusWarn
                                           : colours.textMuted;
}

void MatchRowDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();
    QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);   // with the tick box, if any

    const MatchCell cell = index.data(CellRole).value<MatchCell>();
    const ThemeColors &t = currentThemeColors();
    const bool selected = opt.state & QStyle::State_Selected;
    const QColor text = selected ? opt.palette.color(QPalette::HighlightedText) : t.textPrimary;
    const QColor muted = selected ? opt.palette.color(QPalette::HighlightedText) : t.textMuted;
    const QFont timeF = timeFont(opt.font);
    const QFontMetrics fm(opt.font), tm(timeF);

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QRect r = opt.rect.adjusted(kPad, 5, -kPad, -5);
    if (index.column() == 0) {
        // Room for the tick box whether or not this row has one, to line up.
        const int box = style->pixelMetric(QStyle::PM_IndicatorWidth, &opt, opt.widget);
        r.setLeft(opt.rect.left() + box + 2 * kPad + 4);
    }
    const int block = fm.height() + tm.height() + fm.height();
    const int top = r.top() + (r.height() - block) / 2;

    if (cell.kind == MatchCell::Apart) {
        // The tones on the selected row too, where they read on its colour.
        const auto readable = [&](const QColor &c) {
            return selected && theme::contrastRatio(c, opt.palette.color(QPalette::Highlight)) < 3.0 ? text : c;
        };
        const QColor tone = readable(toneColour(cell.tone, t));
        const QColor chipTone = readable(t.statusWarn);
        const QFont gapF = timeFont(opt.font, 1.05);
        const QFontMetrics gm(gapF);
        const int chipH = cell.chip.isEmpty() ? 0 : fm.height() + 4;
        const int lines = gm.height() + (chipH ? chipH + 3 : 0) + (cell.detail.isEmpty() ? 0 : fm.height());
        int y = r.top() + (r.height() - lines) / 2;
        painter->setFont(gapF);
        painter->setPen(cell.tone == QLatin1String("muted") ? text : tone);
        painter->drawText(QRect(r.left(), y, r.width(), gm.height()), Qt::AlignCenter,
                          gm.elidedText(cell.time, Qt::ElideRight, r.width()));
        y += gm.height() + 3;
        painter->setFont(opt.font);
        if (chipH) {
            const int w = std::min(r.width(), fm.horizontalAdvance(cell.chip) + 16);
            const QRectF chip(r.left() + (r.width() - w) / 2.0 + 0.5, y + 0.5, w - 1, chipH - 1);
            QColor fill = chipTone;
            fill.setAlpha(36);
            painter->setPen(QPen(chipTone, 1));
            painter->setBrush(fill);
            painter->drawRoundedRect(chip, chipH / 2.0, chipH / 2.0);
            painter->drawText(chip, Qt::AlignCenter, cell.chip);
            y += chipH;
        }
        painter->setPen(muted);
        painter->drawText(QRect(r.left(), y, r.width(), fm.height()), Qt::AlignCenter,
                          fm.elidedText(cell.detail, Qt::ElideRight, r.width()));
        painter->restore();
        return;
    }

    const int side = r.height();
    const int picW = qRound(side * 1.3);
    const QRect pic(cell.pictureRight ? r.right() + 1 - picW : r.left(), r.top(), picW, side);
    if (!cell.picture.isNull()) {
        const QSizeF size = cell.picture.deviceIndependentSize().scaled(pic.size(), Qt::KeepAspectRatio);
        const QRectF target(pic.x() + (pic.width() - size.width()) / 2, pic.y() + (pic.height() - size.height()) / 2,
                            size.width(), size.height());
        painter->setOpacity(cell.faint ? 0.45 : 1.0);
        painter->drawPixmap(target, cell.picture, cell.picture.rect());
        painter->setOpacity(1.0);
    } else if (!cell.time.isEmpty()) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(t.placeholder);
        painter->drawRoundedRect(pic, 4, 4);
    }
    const QRect words = cell.pictureRight ? QRect(r.left(), r.top(), pic.left() - r.left() - kPad, side)
                                          : QRect(pic.right() + 1 + kPad, r.top(), r.right() - pic.right() - kPad, side);
    painter->setFont(opt.font);
    painter->setPen(cell.dateDiffers && !selected ? t.statusWarn : muted);
    painter->drawText(QRect(words.left(), top, words.width(), fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                      fm.elidedText(cell.date, Qt::ElideRight, words.width()));
    painter->setFont(timeF);
    painter->setPen(cell.faint ? muted : text);
    painter->drawText(QRect(words.left(), top + fm.height(), words.width(), tm.height()),
                      Qt::AlignLeft | Qt::AlignVCenter, tm.elidedText(cell.time, Qt::ElideRight, words.width()));
    painter->setFont(opt.font);
    painter->setPen(cell.pictureRight && !cell.faint ? text : muted);
    painter->drawText(QRect(words.left(), top + fm.height() + tm.height(), words.width(), fm.height()),
                      Qt::AlignLeft | Qt::AlignVCenter,
                      fm.elidedText(cell.detail, cell.pictureRight ? Qt::ElideRight : Qt::ElideMiddle, words.width()));
    painter->restore();
}

QSize MatchRowDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
    return {200, option.fontMetrics.height() * 2 + QFontMetrics(timeFont(option.font)).height() + 18};
}

} // namespace pl
