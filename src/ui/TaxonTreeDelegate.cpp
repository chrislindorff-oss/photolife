#include "ui/TaxonTreeDelegate.h"

#include "model/TaxonomyTreeModel.h"
#include "ui/Theme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QHash>
#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>

namespace pl {

namespace {
using Model = model::TaxonomyTreeModel;

constexpr int kBarWidth = 36;
constexpr int kBarHeight = 5;
constexpr int kGap = 6;
const QString kCommonSeparator = QStringLiteral("  ·  ");

QColor blend(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}
} // namespace

QString TaxonTreeDelegate::rankPrefix(const QString &rank)
{
    static const QHash<QString, QString> shortForms = {
        {QStringLiteral("kingdom"), QStringLiteral("kgdm.")},
        {QStringLiteral("phylum"), QStringLiteral("phyl.")},
        {QStringLiteral("subphylum"), QStringLiteral("subphyl.")},
        {QStringLiteral("class"), QStringLiteral("cl.")},
        {QStringLiteral("subclass"), QStringLiteral("subcl.")},
        {QStringLiteral("superorder"), QStringLiteral("superord.")},
        {QStringLiteral("order"), QStringLiteral("ord.")},
        {QStringLiteral("suborder"), QStringLiteral("subord.")},
        {QStringLiteral("infraorder"), QStringLiteral("infraord.")},
        {QStringLiteral("superfamily"), QStringLiteral("superfam.")},
        {QStringLiteral("family"), QStringLiteral("fam.")},
        {QStringLiteral("subfamily"), QStringLiteral("subfam.")},
        {QStringLiteral("tribe"), QStringLiteral("tr.")},
        {QStringLiteral("subtribe"), QStringLiteral("subtr.")},
        {QStringLiteral("genus"), QStringLiteral("gen.")},
        {QStringLiteral("subgenus"), QStringLiteral("subg.")},
        {QStringLiteral("section"), QStringLiteral("sect.")},
        {QStringLiteral("subsection"), QStringLiteral("subsect.")},
        {QStringLiteral("complex"), QStringLiteral("cplx.")},
    };
    return shortForms.value(rank.toLower());
}

QString TaxonTreeDelegate::coverageText(const QModelIndex &index)
{
    QString text = index.sibling(index.row(), Model::CoverageColumn).data().toString();
    text.replace(QStringLiteral(" / "), QStringLiteral("/"));
    return text;
}

double TaxonTreeDelegate::coverageFraction(const QModelIndex &index)
{
    const QStringList parts = coverageText(index).split(QLatin1Char('/'));
    if (parts.size() != 2)
        return -1;
    const int of = parts.at(1).toInt();
    return of > 0 ? std::clamp(parts.at(0).toDouble() / of, 0.0, 1.0) : -1;
}

void TaxonTreeDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (index.column() != 0) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);
    const QString text = opt.text;
    opt.text.clear();
    const QWidget *widget = opt.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);   // background, selection, focus
    QRect rect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, widget).adjusted(2, 0, -4, 0);

    const ThemeColors &theme = currentThemeColors();
    const bool selected = opt.state & QStyle::State_Selected;
    const QColor ink = selected ? opt.palette.color(QPalette::HighlightedText) : opt.palette.color(QPalette::Text);
    const QColor muted = selected ? ink : blend(ink, opt.palette.color(QPalette::Base), 0.45);

    painter->save();
    painter->setClipRect(option.rect);

    // At the right: the coverage.
    const QString coverage = coverageText(index);
    if (!coverage.isEmpty()) {
        QFont small = opt.font;
        small.setBold(false);
        small.setItalic(false);
        const QFontMetrics fm(small);
        const double fraction = coverageFraction(index);
        const int textWidth = fm.horizontalAdvance(coverage);
        const int barWidth = fraction >= 0 ? kBarWidth + kGap : 0;
        QRect area(rect.right() - textWidth - barWidth + 1, rect.top(), textWidth + barWidth, rect.height());
        const QVariant fg = index.sibling(index.row(), Model::CoverageColumn).data(Qt::ForegroundRole);
        QColor mark = selected ? ink : fg.isValid() ? fg.value<QColor>() : muted;
        painter->setFont(small);
        painter->setPen(fraction >= 0 && !selected ? muted : mark);
        painter->drawText(QRect(area.left(), area.top(), textWidth, area.height()), Qt::AlignVCenter | Qt::AlignLeft,
                          coverage);
        if (fraction >= 0) {
            const QRect bar(area.right() - kBarWidth + 1, area.center().y() - kBarHeight / 2, kBarWidth, kBarHeight);
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(selected ? blend(ink, opt.palette.color(QPalette::Highlight), 0.6)
                                       : blend(theme.borderSubtle, opt.palette.color(QPalette::Base), 0.2));
            painter->drawRoundedRect(bar, 2, 2);
            if (fraction > 0) {
                QRect filled = bar;
                filled.setWidth(std::max(2, int(bar.width() * fraction)));
                painter->setBrush(selected ? ink : theme.accent);
                painter->drawRoundedRect(filled, 2, 2);
            }
        }
        rect.setRight(area.left() - kGap);
    }

    // At the left: the rank (groups), the name, the common name.
    int x = rect.left();
    const QString prefix = rankPrefix(index.data(Model::RankRole).toString());
    if (!prefix.isEmpty()) {
        QFont small = opt.font;
        small.setBold(false);
        const QFontMetrics fm(small);
        painter->setFont(small);
        painter->setPen(muted);
        painter->drawText(QRect(x, rect.top(), rect.right() - x, rect.height()), Qt::AlignVCenter | Qt::AlignLeft,
                          prefix);
        x += fm.horizontalAdvance(prefix) + 4;
    }
    const int split = text.indexOf(kCommonSeparator);
    const QString name = split >= 0 ? text.left(split) : text;
    const QString common = split >= 0 ? text.mid(split) : QString();
    const QFontMetrics fm(opt.font);
    painter->setFont(opt.font);
    painter->setPen(ink);
    const QString shownName = fm.elidedText(name, Qt::ElideRight, std::max(0, rect.right() - x));
    painter->drawText(QRect(x, rect.top(), rect.right() - x, rect.height()), Qt::AlignVCenter | Qt::AlignLeft,
                      shownName);
    x += fm.horizontalAdvance(shownName);
    if (!common.isEmpty() && shownName == name && x < rect.right()) {
        QFont plain = opt.font;
        plain.setBold(false);
        const QFontMetrics cfm(plain);
        painter->setFont(plain);
        painter->setPen(muted);
        painter->drawText(QRect(x, rect.top(), rect.right() - x, rect.height()), Qt::AlignVCenter | Qt::AlignLeft,
                          cfm.elidedText(common, Qt::ElideRight, rect.right() - x));
    }
    painter->restore();
}

QSize TaxonTreeDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    // Column 0 takes the panel's width (its names cut short to fit): it
    // asks for none of its own, so nothing scrolls sideways.
    if (index.column() == 0)
        size.setWidth(option.fontMetrics.averageCharWidth() * 12);
    return size;
}

bool TaxonTreeDelegate::helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                                  const QModelIndex &index)
{
    if (event->type() != QEvent::ToolTip || index.column() != 0)
        return QStyledItemDelegate::helpEvent(event, view, option, index);
    // The name in full (it may be cut short), its rank, and the model's notes.
    QStringList lines;
    lines << index.data().toString();
    QString rank = index.data(Model::RankRole).toString();
    if (!rank.isEmpty())
        rank[0] = rank.at(0).toUpper();
    QStringList bits;
    if (!rank.isEmpty())
        bits << rank;
    const QString coverage = coverageText(index);
    if (coverage.contains(QLatin1Char('/')))
        bits << tr("%1 species photographed").arg(coverage);
    const QString notes = index.data(Qt::ToolTipRole).toString();
    if (!notes.isEmpty())
        bits << notes;
    if (!bits.isEmpty())
        lines << bits.join(QStringLiteral(" · "));
    QToolTip::showText(event->globalPos(), lines.join(QLatin1Char('\n')), view);
    return true;
}

} // namespace pl
