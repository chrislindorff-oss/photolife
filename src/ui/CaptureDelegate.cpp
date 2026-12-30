#include "ui/CaptureDelegate.h"

#include "model/CaptureListModel.h"
#include "ui/Theme.h"
#include "util/TaxonNames.h"

#include <QCoreApplication>
#include <QFont>
#include <QFontMetrics>
#include <QIcon>
#include <QPainter>
#include <QPolygonF>

#include <cmath>

namespace pl {
namespace {

// A five-pointed star polygon inscribed in `box`, point-up.
QPolygonF makeStar(const QRectF &box)
{
    constexpr double kPi = 3.14159265358979323846;
    const QPointF c = box.center();
    const qreal outer = qMin(box.width(), box.height()) / 2.0;
    const qreal inner = outer * 0.42;
    QPolygonF star;
    for (int i = 0; i < 10; ++i) {
        const qreal r = (i % 2 == 0) ? outer : inner;
        const qreal a = -kPi / 2.0 + i * kPi / 5.0;
        star << QPointF(c.x() + r * std::cos(a), c.y() + r * std::sin(a));
    }
    return star;
}

} // namespace

void CaptureDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const
{
    QStyledItemDelegate::initStyleOption(option, index);
    option->text.clear();
    option->icon = QIcon();
}

QSize CaptureDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    int fields = 0;
    if (const auto *m = qobject_cast<const model::CaptureListModel *>(index.model()))
        fields = m->captionFields();
    int lines = 0;
    for (int b = fields & ~model::CaptureListModel::CaptionFileType; b; b &= (b - 1))
        ++lines;
    lines = std::max(lines, 1);
    return QSize(option.decorationSize.width() + 20,
                option.decorationSize.height() + 20 + lines * 16);
}

namespace {

// "Corvus mellori · Little Raven" (or the common name first), centred in
// `rect`, the scientific name in italics; the end cut short with "…" when
// it doesn't fit.
void drawTaxonLine(QPainter *painter, const QRect &rect, const QFont &font, const QString &scientific,
                   const QString &common)
{
    const names::Ordered o = names::ordered(scientific, common);
    QFont italic = font;
    italic.setItalic(true);
    struct Part
    {
        QString text;
        QFont font;
    };
    QList<Part> parts{{o.first, o.firstIsScientific ? italic : font}};
    if (!o.second.isEmpty()) {
        parts.append({QString::fromUtf8(names::kSeparator), font});
        parts.append({o.second, o.firstIsScientific ? font : italic});
    }
    // Cut from the end until it fits.
    int room = rect.width();
    QList<int> widths;
    int total = 0;
    for (const Part &p : std::as_const(parts)) {
        widths << QFontMetrics(p.font).horizontalAdvance(p.text);
        total += widths.last();
    }
    while (total > room && !parts.isEmpty()) {
        const int last = int(parts.size()) - 1;
        const int others = total - widths.at(last);
        const QFontMetrics fm(parts.at(last).font);
        if (others < room - fm.horizontalAdvance(QStringLiteral("\u2026")) && last != 1) {
            parts[last].text = fm.elidedText(parts.at(last).text, Qt::ElideRight, room - others);
            widths[last] = fm.horizontalAdvance(parts.at(last).text);
            total = others + widths.at(last);
            break;
        }
        total = others;
        parts.removeLast();
        widths.removeLast();
    }
    int x = rect.left() + std::max(0, (room - total) / 2);
    for (int i = 0; i < parts.size(); ++i) {
        painter->setFont(parts.at(i).font);
        painter->drawText(QRect(x, rect.top(), widths.at(i), rect.height()), Qt::AlignLeft | Qt::AlignVCenter,
                          parts.at(i).text);
        x += widths.at(i);
    }
    painter->setFont(font);
}

} // namespace

void CaptureDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                            const QModelIndex &index) const
{
    // Deliberately not calling the base class's paint() at all: even with
    // icon/text cleared, it still computes its own internal "text rect"
    // purely to paint a selection-highlight fill behind it, and that
    // rect collapses to a small stray sliver landing wherever Qt's
    // layout math happens to put it — visible as a small coloured
    // artifact wherever it overlaps our own caption text. We draw the
    // background and every bit of content ourselves instead; the
    // rounded-and-filled selection highlight below already makes
    // selection unambiguous.
    const pl::ThemeColors &theme = pl::themeColors(pl::currentThemeVariant());
    const bool selected = option.state & QStyle::State_Selected;

    painter->fillRect(option.rect, option.palette.color(QPalette::Base));
    if (selected) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(theme.selectedRow);
        painter->drawRoundedRect(option.rect.adjusted(1, 1, -2, -2), theme.radius, theme.radius);
        painter->restore();
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(selected ? theme.primaryAccent : theme.border, selected ? 2 : 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(option.rect.adjusted(1, 1, -2, -2), theme.radius, theme.radius);
    painter->restore();

    // Fit the thumbnail into the decoration box ourselves (KeepAspectRatio,
    // centered) so we know its exact rect — needed to anchor the pills and
    // caption to the photo's real edge rather than the (usually taller or
    // wider) bounding box reserved for it.
    const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
    const QRect decoBox(option.rect.left() + (option.rect.width() - option.decorationSize.width()) / 2,
                        option.rect.top(), option.decorationSize.width(),
                        option.decorationSize.height());
    QRect imageRect = decoBox;
    if (!icon.isNull()) {
        const QSize native = icon.availableSizes().value(0, option.decorationSize);
        const QSize fitted = native.scaled(option.decorationSize, Qt::KeepAspectRatio);
        imageRect = QRect(QPoint(0, 0), fitted);
        imageRect.moveCenter(decoBox.center());
        painter->drawPixmap(imageRect, icon.pixmap(native));
    }
    const int imageBottom = imageRect.bottom();

    // Rejected in the library (shown only by the Rejected filter): dimmed,
    // and badged REJECT below.
    const bool rejected = index.data(model::CaptureListModel::RejectedRole).toBool();
    if (rejected) {
        QColor veil = option.palette.color(QPalette::Base);
        veil.setAlphaF(0.55);
        painter->fillRect(imageRect, veil);
    }

    // A photo whose file is gone: a quiet "file not found" where the picture
    // would be, so the grey square says what it is. (One with its thumbnail
    // still kept shows that, with the badge.)
    const bool missing = isMissing(index);
    if (missing && index.data(model::CaptureListModel::PlaceholderShownRole).toBool()) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QFont font = painter->font();
        font.setPointSizeF(qMax(6.0, 8 * theme.fontScale));
        painter->setFont(font);
        QColor muted = option.palette.color(QPalette::Text);
        muted.setAlphaF(0.55);
        painter->setPen(muted);
        const QRect box = imageRect.adjusted(8, 8, -8, -24);
        QFont glyph = font;
        glyph.setPointSizeF(font.pointSizeF() * 2.6);
        painter->setFont(glyph);
        const QRect top(box.left(), box.top(), box.width(), box.height() / 2 + 8);
        painter->drawText(top, Qt::AlignHCenter | Qt::AlignBottom, QStringLiteral("\u2300"));   // ⌀
        painter->setFont(font);
        painter->drawText(QRect(box.left(), top.bottom() + 4, box.width(), box.bottom() - top.bottom()),
                          Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                          QCoreApplication::translate("pl::CaptureDelegate", "file not found"));
        painter->restore();
    }

    const QString status = index.data(model::CaptureListModel::MatchStatusRole).toString();
    QColor colour;
    if (status == QLatin1String("auto"))
        colour = theme.statusAuto;
    else if (status == QLatin1String("confirmed"))
        colour = theme.statusConfirmed;
    else if (status == QLatin1String("pending"))
        colour = theme.statusPending;
    else
        colour = theme.statusUnmatched;

    const int d = 10;
    const QRect r = option.rect.adjusted(6, 6, 0, 0);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(colour);
    painter->drawEllipse(QRect(r.left(), r.top(), d, d));
    painter->restore();

    // A gold star just right of the status dot marks a capture the user has
    // starred as a best shot of its species.
    if (index.data(model::CaptureListModel::IsBestShotRole).toBool()) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(theme.shadow, 0.8));
        painter->setBrush(theme.bestShotGold);
        painter->drawPolygon(makeStar(QRectF(r.left() + d + 4, r.top() - 1, 13, 13)));
        painter->restore();
    }

    // File type and GPS are both drawn as a row of pills across the
    // bottom-center of the thumbnail, in the same style, side by side.
    QStringList badges;
    if (index.data(model::CaptureListModel::ShowFileTypeBadgeRole).toBool()) {
        const QString ext = index.data(model::CaptureListModel::ExtRole).toString().toUpper();
        if (!ext.isEmpty())
            badges << ext;
    }
    if (index.data(model::CaptureListModel::HasGpsRole).toBool())
        badges << QStringLiteral("GEO");
    if (isOnlineOnly(index.data(model::CaptureListModel::PreviewPathRole).toString()))
        badges << QStringLiteral("ONLINE");
    if (rejected)
        badges << QStringLiteral("REJECT");
    if (missing)
        badges << QStringLiteral("MISSING");
    // In an Unsorted folder, standing for a run of shots.
    if (const int run = index.data(model::CaptureListModel::RunSizeRole).toInt(); run > 1)
        badges << QStringLiteral("\u00d7%1").arg(run);

    if (!badges.isEmpty()) {
        QFont font = painter->font();
        font.setPointSizeF(7 * theme.fontScale);   // small, but grows with View > Appearance's text size
        font.setBold(true);
        QFontMetrics fm(font);

        const int padH = 6, pillH = 16, gap = 4;
        QList<int> widths;
        int totalW = -gap;
        for (const QString &b : std::as_const(badges)) {
            const int w = fm.horizontalAdvance(b) + padH * 2;
            widths << w;
            totalW += w + gap;
        }

        int x = option.rect.left() + (option.rect.width() - totalW) / 2;
        const int y = imageBottom - pillH - 3;

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setFont(font);
        for (int i = 0; i < badges.size(); ++i) {
            const QRect pillRect(x, y, widths.at(i), pillH);
            const bool alarm = (missing && badges.at(i) == QLatin1String("MISSING"))
                               || (rejected && badges.at(i) == QLatin1String("REJECT"));
            painter->setPen(Qt::NoPen);
            painter->setBrush(alarm ? theme.danger : theme.badgeBackground);
            painter->drawRoundedRect(pillRect, pillH / 2.0, pillH / 2.0);
            painter->setPen(alarm ? QColor(Qt::white) : theme.badgeText);
            painter->drawText(pillRect, Qt::AlignCenter, badges.at(i));
            x += widths.at(i) + gap;
        }
        painter->restore();
    }

    const QString caption = index.data(Qt::DisplayRole).toString();
    if (!caption.isEmpty()) {
        QFont font = painter->font();
        if (font.pointSize() > 0)
            font.setPointSize(qMax(1, font.pointSize() - 1));
        else
            font.setPixelSize(qMax(1, font.pixelSize() - 1));
        QFontMetrics fm(font);
        const int lineH = 16;
        const int top = imageBottom + 4;
        const QRect textArea(option.rect.left() + 4, top, option.rect.width() - 8,
                             option.rect.bottom() - top);

        // Always the plain text colour: the caption sits below the icon,
        // outside any selection-highlight fill, so HighlightedText here
        // would render (near-)invisible against the ordinary background.
        // The border above already makes selection obvious.
        painter->save();
        painter->setFont(font);
        painter->setPen(option.palette.color(QPalette::Text));
        // The matched taxon's line: its scientific name in italics.
        const QString scientific = index.data(model::CaptureListModel::MatchedNameRole).toString();
        const QString common = index.data(model::CaptureListModel::MatchedCommonNameRole).toString();
        const QString taxonLine = scientific.isEmpty() ? QString() : names::plain(scientific, common);
        int y = textArea.top();
        for (const QString &line : caption.split(QLatin1Char('\n'))) {
            const QRect lineRect(textArea.left(), y, textArea.width(), lineH);
            if (!taxonLine.isEmpty() && line == taxonLine)
                drawTaxonLine(painter, lineRect, font, scientific, common);
            else
                painter->drawText(lineRect, Qt::AlignHCenter | Qt::AlignVCenter,
                                  fm.elidedText(line, Qt::ElideRight, textArea.width()));
            y += lineH;
        }
        painter->restore();
    }
}

namespace {
QSet<QString> &onlineOnlyPaths()
{
    static QSet<QString> paths;
    return paths;
}
} // namespace

void CaptureDelegate::setOnlineOnly(QSet<QString> paths)
{
    model::CaptureListModel::setOnlineOnly(paths);   // its Missing filter leaves them out too
    onlineOnlyPaths() = std::move(paths);
}

bool CaptureDelegate::isOnlineOnly(const QString &path)
{
    return !path.isEmpty() && onlineOnlyPaths().contains(path);
}

bool CaptureDelegate::isMissing(const QModelIndex &index)
{
    // Kept online only (photo sync) isn't missing: it's badged ONLINE.
    return index.data(model::CaptureListModel::FileMissingRole).toBool()
           && !isOnlineOnly(index.data(model::CaptureListModel::PreviewPathRole).toString());
}

const QSet<QString> &CaptureDelegate::onlineOnly()
{
    return onlineOnlyPaths();
}

} // namespace pl
