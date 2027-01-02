#include "ui/StatsCards.h"

#include "ui/DialogParts.h"
#include "ui/Theme.h"
#include "ui/ThemeTokens.h"

#include <QHBoxLayout>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace pl {

namespace {
QString number(int n)
{
    return QLocale().toString(n);
}

// Round where the bar ends, square where it starts.
QPainterPath endedBar(const QRectF &r, double radius, bool vertical)
{
    radius = std::min({radius, r.width() / (vertical ? 2 : 1), r.height() / (vertical ? 1 : 2)});
    QPainterPath path;
    if (vertical) {
        path.moveTo(r.bottomLeft());
        path.lineTo(r.left(), r.top() + radius);
        path.quadTo(r.topLeft(), QPointF(r.left() + radius, r.top()));
        path.lineTo(r.right() - radius, r.top());
        path.quadTo(r.topRight(), QPointF(r.right(), r.top() + radius));
        path.lineTo(r.bottomRight());
    } else {
        path.moveTo(r.topLeft());
        path.lineTo(r.right() - radius, r.top());
        path.quadTo(r.topRight(), QPointF(r.right(), r.top() + radius));
        path.lineTo(r.right(), r.bottom() - radius);
        path.quadTo(r.bottomRight(), QPointF(r.right() - radius, r.bottom()));
        path.lineTo(r.bottomLeft());
    }
    path.closeSubpath();
    return path;
}

void paintFocus(QPainter &p, const QWidget *w, const ThemeColors &t)
{
    if (!w->hasFocus())
        return;
    p.setPen(QPen(t.accent, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(w->rect()).adjusted(1, 1, -1, -1), t.radiusSmall, t.radiusSmall);
}

// A round number at or above `n` for the top of a scale.
int niceTop(int n)
{
    if (n <= 4)
        return 4;
    const double power = std::pow(10.0, std::floor(std::log10(double(n))));
    for (double step : {1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0})
        if (step * power >= n)
            return int(std::ceil(step * power));
    return n;
}
} // namespace

// --- ColumnsLayout ----------------------------------------------------------

ColumnsLayout::ColumnsLayout(int minColumn, int maxColumns, int spacing, QWidget *parent)
    : QLayout(parent), m_minColumn(minColumn), m_maxColumns(maxColumns)
{
    setContentsMargins(0, 0, 0, 0);
    setSpacing(spacing);
}

ColumnsLayout::~ColumnsLayout()
{
    qDeleteAll(m_items);
}

QLayoutItem *ColumnsLayout::takeAt(int index)
{
    return index >= 0 && index < m_items.size() ? m_items.takeAt(index) : nullptr;
}

void ColumnsLayout::setMinColumn(int width)
{
    if (width == m_minColumn)
        return;
    m_minColumn = width;
    invalidate();
}

int ColumnsLayout::columnsFor(int width) const
{
    int shown = 0;
    for (const QLayoutItem *i : m_items)
        shown += !i->isEmpty();
    const int fit = (width + spacing()) / std::max(1, m_minColumn + spacing());
    return std::clamp(fit, 1, std::max(1, std::min(m_maxColumns, shown)));
}

int ColumnsLayout::arrange(const QRect &rect, bool testOnly) const
{
    const QMargins m = contentsMargins();
    const QRect area = rect.adjusted(m.left(), m.top(), -m.right(), testOnly ? 0 : -m.bottom());
    const int columns = columnsFor(area.width());
    const int width = std::max(1, (area.width() - (columns - 1) * spacing()) / columns);
    QList<int> bottoms(columns, 0);
    for (QLayoutItem *item : m_items) {
        if (item->isEmpty())
            continue;
        const int c = int(std::min_element(bottoms.cbegin(), bottoms.cend()) - bottoms.cbegin());
        const int height = item->hasHeightForWidth() ? item->heightForWidth(width) : item->sizeHint().height();
        if (!testOnly)
            item->setGeometry(QRect(area.left() + c * (width + spacing()), area.top() + bottoms.at(c), width, height));
        bottoms[c] += height + spacing();
    }
    const int tallest = *std::max_element(bottoms.cbegin(), bottoms.cend());
    return m.top() + m.bottom() + std::max(0, tallest - spacing());
}

void ColumnsLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    arrange(rect, false);
}

QSize ColumnsLayout::minimumSize() const
{
    int width = 0;
    for (const QLayoutItem *i : m_items)
        if (!i->isEmpty())
            width = std::max(width, i->minimumSize().width());
    const QMargins m = contentsMargins();
    return {width + m.left() + m.right(), 0};
}

QSize ColumnsLayout::sizeHint() const
{
    const int width = std::max(minimumSize().width(), m_minColumn);
    return {width, heightForWidth(width)};
}

// --- StatsCard --------------------------------------------------------------

StatsCard::StatsCard(const QString &title, QWidget *parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("statsCard"));
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 14, 16, 16);
    outer->setSpacing(10);
    m_header = new QHBoxLayout;
    m_header->setSpacing(8);
    m_title = new QLabel(title, this);
    QFont bold = m_title->font();
    bold.setBold(true);
    m_title->setFont(bold);
    m_title->setWordWrap(true);
    m_header->addWidget(m_title, 1);
    outer->addLayout(m_header);
    m_body = new QVBoxLayout;
    m_body->setSpacing(6);
    outer->addLayout(m_body);
}

void StatsCard::setTitle(const QString &title)
{
    m_title->setText(title);
}

QString StatsCard::title() const
{
    return m_title->text();
}

void StatsCard::addHeaderWidget(QWidget *widget)
{
    m_header->addWidget(widget, 0, Qt::AlignTop);
}

QLabel *StatsCard::addNote(const QString &text)
{
    QLabel *note = dialogIntro(text, this);
    m_body->addWidget(note);
    return note;
}

void StatsCard::paintEvent(QPaintEvent *)
{
    const ThemeColors &t = currentThemeColors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(t.borderSubtle, 1));
    p.setBrush(t.elevated);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t.radiusLarge, t.radiusLarge);
}

// --- StatTile ---------------------------------------------------------------

StatTile::StatTile(QWidget *parent) : QAbstractButton(parent)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setOpens(false);
}

QFont StatTile::numberFont() const
{
    QFont f = font();
    f.setBold(true);
    if (f.pointSizeF() > 0)
        f.setPointSizeF(f.pointSizeF() * 2.1);
    else
        f.setPixelSize(int(f.pixelSize() * 2.1));
    return f;
}

void StatTile::setNumber(int value, const QString &label, const QString &detail)
{
    m_value = value;
    m_label = label;
    m_detail = detail;
    setAccessibleName(QStringLiteral("%1 %2").arg(number(value), label));
    setAccessibleDescription(detail);
    updateGeometry();
    update();
}

void StatTile::setOpens(bool on)
{
    setEnabled(on);
    setFocusPolicy(on ? Qt::StrongFocus : Qt::NoFocus);
    setCursor(on ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

QSize StatTile::sizeHint() const
{
    const QFontMetrics big(numberFont()), fm(font());
    const int width = std::max({big.horizontalAdvance(number(m_value)), fm.horizontalAdvance(m_label),
                                fm.horizontalAdvance(m_detail)});
    return {width + 34, 14 + big.height() + fm.height() * 2 + 4 + 14};
}

void StatTile::paintEvent(QPaintEvent *)
{
    const ThemeColors &t = currentThemeColors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(underMouse() && isEnabled() ? t.accent : t.borderSubtle, 1));
    p.setBrush(t.elevated);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t.radiusLarge, t.radiusLarge);
    const QFontMetrics big(numberFont()), fm(font());
    const int left = 16, width = this->width() - 2 * left;
    int y = 14;
    p.setFont(numberFont());
    p.setPen(t.textPrimary);
    p.drawText(QRect(left, y, width, big.height()), Qt::AlignLeft | Qt::AlignVCenter, number(m_value));
    y += big.height();
    p.setFont(font());
    p.drawText(QRect(left, y, width, fm.height()), Qt::AlignLeft, fm.elidedText(m_label, Qt::ElideRight, width));
    y += fm.height() + 2;
    p.setPen(t.textMuted);
    p.drawText(QRect(left, y, width, fm.height()), Qt::AlignLeft, fm.elidedText(m_detail, Qt::ElideRight, width));
    paintFocus(p, this, t);
}

// --- BarRow -----------------------------------------------------------------

QList<QColor> splitColors()
{
    const ThemeColors &t = currentThemeColors();
    const bool dark = currentThemeVariant() == ThemeVariant::Dark;
    // Both: a quiet grey between the two. iNaturalist: an orange (or a blue,
    // for an accent that's already near orange), stepped for each background.
    const int hue = t.accent.hslHue();
    const bool warmAccent = hue >= 0 && (hue < 60 || hue > 330);
    const QColor inat = warmAccent ? QColor(dark ? 0x338ced : 0x257de0) : QColor(dark ? 0xe76624 : 0xf47230);
    return {t.accent, theme::mix(t.textMuted, t.elevated, 0.35), inat};
}

QPixmap splitSwatch(int part, int size, qreal ratio)
{
    QPixmap pm(QSize(size, size) * ratio);
    pm.setDevicePixelRatio(ratio);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(splitColors().value(part));
    p.drawRoundedRect(QRectF(1, 1, size - 2, size - 2), 3, 3);
    return pm;
}

BarRow::BarRow(QWidget *parent) : QAbstractButton(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setOpens(false);
}

void BarRow::changed()
{
    setAccessibleName(m_name + QStringLiteral(": ") + m_numbers);
    updateGeometry();
    update();
}

void BarRow::setValue(const QString &name, int value, int largest, const QString &numbers)
{
    m_name = name;
    m_numbers = numbers;
    m_parts = {value};
    m_whole = std::max(1, largest);
    m_track = m_split = false;
    changed();
}

void BarRow::setPart(const QString &name, int part, int whole, const QString &numbers)
{
    setValue(name, std::min(part, whole), whole, numbers);
    m_track = true;
}

void BarRow::setSplit(const QString &name, int onlyPhotos, int both, int onlyInat, int largest,
                      const QString &numbers)
{
    setValue(name, 0, largest, numbers);
    m_parts = {onlyPhotos, both, onlyInat};
    m_split = true;
}

void BarRow::setOpens(bool on)
{
    setEnabled(on);
    setFocusPolicy(on ? Qt::StrongFocus : Qt::NoFocus);
    setCursor(on ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

int BarRow::nameWidth() const
{
    // It rounds down, and a hair short cuts the name.
    return m_name.isEmpty() ? 0 : fontMetrics().horizontalAdvance(m_name) + 2;
}

int BarRow::numbersWidth() const
{
    return fontMetrics().horizontalAdvance(m_numbers);
}

void BarRow::setColumns(int nameWidth, int numbersWidth)
{
    m_nameWidth = nameWidth;
    m_numbersWidth = numbersWidth;
    updateGeometry();
    update();
}

QSize BarRow::sizeHint() const
{
    return {260, fontMetrics().height() + 10};
}

QSize BarRow::minimumSizeHint() const
{
    return {180, sizeHint().height()};
}

void BarRow::paintEvent(QPaintEvent *)
{
    const ThemeColors &t = currentThemeColors();
    const QFontMetrics fm(font());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (underMouse() && isEnabled()) {
        p.setPen(Qt::NoPen);
        p.setBrush(theme::mix(t.elevated, t.textMuted, 0.12));
        p.drawRoundedRect(rect(), t.radiusSmall, t.radiusSmall);
    }
    // Name | bar | numbers; a narrow row has a short bar, then a shortened name.
    const int pad = 4, gap = 10;
    const int inner = width() - 2 * pad;
    const int numbers = std::min(std::max(m_numbersWidth, numbersWidth()), inner * 2 / 3);
    const int leastBar = m_name.isEmpty() && m_numbers.isEmpty() ? 0 : 40;
    const int name = std::min(std::max(m_nameWidth, nameWidth()), std::max(40, inner - numbers - 2 * gap - leastBar));
    p.setPen(t.textPrimary);
    p.drawText(QRect(pad, 0, name, height()), Qt::AlignLeft | Qt::AlignVCenter,
               fm.elidedText(m_name, Qt::ElideRight, name));
    p.setPen(t.textMuted);
    p.drawText(QRect(width() - pad - numbers, 0, numbers, height()), Qt::AlignRight | Qt::AlignVCenter,
               fm.elidedText(m_numbers, Qt::ElideRight, numbers));
    const double left = pad + name + (name > 0 ? gap : 0);
    const double room = width() - pad - numbers - (numbers > 0 ? gap : 0) - left;
    if (room >= 12) {
        const double thick = std::max(8.0, fm.height() * 0.6), top = (height() - thick) / 2;
        p.setPen(Qt::NoPen);
        if (m_track) {
            p.setBrush(theme::mix(t.elevated, t.textMuted, 0.22));
            p.drawPath(endedBar(QRectF(left, top, room, thick), 4, false));
        }
        const QList<QColor> colours = m_split ? splitColors() : QList<QColor>{t.accent};
        double x = left;
        int last = -1;
        for (int i = 0; i < m_parts.size(); ++i)
            if (m_parts.at(i) > 0)
                last = i;
        for (int i = 0; i < m_parts.size(); ++i) {
            if (m_parts.at(i) <= 0)
                continue;
            const double w = std::max(2.0, room * m_parts.at(i) / m_whole);
            const QRectF r(x, top, std::min(w, left + room - x), thick);
            p.setBrush(colours.at(i));
            i == last ? p.drawPath(endedBar(r, 4, false)) : p.drawRect(r);
            x += w + 2;   // a gap between the parts
        }
    }
    paintFocus(p, this, t);
}

void alignRows(const QList<BarRow *> &rows)
{
    int name = 0, numbers = 0;
    for (BarRow *r : rows) {
        r->ensurePolished();   // measured in the font it's painted in
        name = std::max(name, r->nameWidth());
        numbers = std::max(numbers, r->numbersWidth());
    }
    for (BarRow *r : rows)
        r->setColumns(name, numbers);
}

// --- ColumnChart ------------------------------------------------------------

ColumnChart::ColumnChart(const QString &title, Style style, QWidget *parent)
    : QWidget(parent), m_title(title), m_style(style)
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ColumnChart::setData(const QStringList &labels, const QList<int> &values, const QList<int> &highlighted,
                          const QStringList &tips)
{
    m_labels = labels;
    m_values = values;
    m_highlighted = highlighted;
    m_tips = tips;
    m_current = -1;
    setAccessibleName(m_title);
    setAccessibleDescription(tips.join(QStringLiteral("; ")));
    update();
}

void ColumnChart::setTitle(const QString &title)
{
    m_title = title;
    setAccessibleName(title);
    update();
}

void ColumnChart::setLegend(const QString &highlighted, const QString &rest)
{
    m_legendNew = highlighted;
    m_legendRest = rest;
    update();
}

void ColumnChart::setClickable(bool on)
{
    m_clickable = on;
    setFocusPolicy(on ? Qt::StrongFocus : Qt::NoFocus);
}

QSize ColumnChart::sizeHint() const
{
    return {420, fontMetrics().height() * 3 + 130};
}

QSize ColumnChart::minimumSizeHint() const
{
    return {200, sizeHint().height()};
}

QRectF ColumnChart::plot() const
{
    const QFontMetrics fm(font());
    const int top = fm.height() * (m_legendNew.isEmpty() ? 1 : 2) + 14;
    const int axis = m_values.isEmpty() ? 0
        : fm.horizontalAdvance(number(niceTop(*std::max_element(m_values.cbegin(), m_values.cend())))) + 8;
    return QRectF(axis, top, std::max(10, width() - axis - 2), std::max(10, height() - top - fm.height() - 6));
}

int ColumnChart::columnAt(const QPointF &pos) const
{
    const QRectF area = plot();
    if (m_values.isEmpty() || pos.x() < area.left() || pos.x() >= area.right() || pos.y() < area.top() - 4)
        return -1;
    return std::clamp(int((pos.x() - area.left()) / (area.width() / m_values.size())), 0, int(m_values.size()) - 1);
}

void ColumnChart::setCurrent(int index)
{
    if (index == m_current)
        return;
    m_current = index;
    setCursor(m_clickable && index >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void ColumnChart::mouseMoveEvent(QMouseEvent *event)
{
    const int i = columnAt(event->position());
    setCurrent(i);
    if (i >= 0 && !m_tips.value(i).isEmpty())
        QToolTip::showText(event->globalPosition().toPoint(), m_tips.at(i), this);
    else
        QToolTip::hideText();
}

bool ColumnChart::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {   // shown as the mouse moves
        event->accept();
        return true;
    }
    return QWidget::event(event);
}

void ColumnChart::leaveEvent(QEvent *event)
{
    if (!hasFocus())
        setCurrent(-1);
    QWidget::leaveEvent(event);
}

void ColumnChart::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_clickable && event->button() == Qt::LeftButton)
        if (const int i = columnAt(event->position()); i >= 0)
            emit clicked(i);
}

void ColumnChart::focusInEvent(QFocusEvent *event)
{
    if (m_current < 0 && !m_values.isEmpty())
        setCurrent(int(m_values.size()) - 1);
    QWidget::focusInEvent(event);
}

void ColumnChart::focusOutEvent(QFocusEvent *event)
{
    setCurrent(-1);
    QWidget::focusOutEvent(event);
}

void ColumnChart::keyPressEvent(QKeyEvent *event)
{
    const int last = int(m_values.size()) - 1;
    if (last < 0 || !m_clickable)
        return QWidget::keyPressEvent(event);
    switch (event->key()) {
    case Qt::Key_Left: setCurrent(std::max(0, m_current - 1)); break;
    case Qt::Key_Right: setCurrent(std::min(last, m_current + 1)); break;
    case Qt::Key_Home: setCurrent(0); break;
    case Qt::Key_End: setCurrent(last); break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (m_current >= 0)
            emit clicked(m_current);
        return;
    default: return QWidget::keyPressEvent(event);
    }
    const QRectF area = plot();
    const double x = area.left() + (m_current + 0.5) * area.width() / m_values.size();
    QToolTip::showText(mapToGlobal(QPoint(int(x), int(area.top()))), m_tips.value(m_current), this);
}

void ColumnChart::paintEvent(QPaintEvent *)
{
    const ThemeColors &t = currentThemeColors();
    const QFontMetrics fm(font());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(t.textPrimary);
    p.drawText(QRect(0, 0, width(), fm.height()), Qt::AlignLeft, fm.elidedText(m_title, Qt::ElideRight, width()));
    if (m_values.isEmpty() || *std::max_element(m_values.cbegin(), m_values.cend()) <= 0) {
        p.setPen(t.textMuted);
        p.drawText(rect().adjusted(0, fm.height(), 0, 0), Qt::AlignCenter, tr("No dated photos"));
        return;
    }
    const QColor pale = theme::mix(t.accent, t.elevated, 0.6);
    if (!m_legendNew.isEmpty()) {
        int x = 0;
        const int y = fm.height() + 4, box = fm.height() * 2 / 3;
        const QList<std::pair<QString, QColor>> keys = {{m_legendNew, t.accent}, {m_legendRest, pale}};
        for (const auto &[text, colour] : keys) {
            p.setPen(Qt::NoPen);
            p.setBrush(colour);
            p.drawRoundedRect(QRectF(x, y + (fm.height() - box) / 2.0, box, box), 2, 2);
            p.setPen(t.textMuted);
            p.drawText(x + box + 5, y + fm.ascent(), text);
            x += box + 5 + fm.horizontalAdvance(text) + 14;
        }
    }
    const QRectF area = plot();
    const int top = niceTop(*std::max_element(m_values.cbegin(), m_values.cend()));
    // A quiet scale: nothing, half, the top.
    for (int k = 0; k <= 2; ++k) {
        const int value = top * k / 2;
        const double y = area.bottom() - area.height() * value / top;
        p.setPen(QPen(theme::mix(t.borderSubtle, t.elevated, k == 0 ? 0.0 : 0.45), 1));
        p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        p.setPen(t.textMuted);
        p.drawText(QRectF(0, y - fm.height() / 2.0, area.left() - 6, fm.height()), Qt::AlignRight | Qt::AlignVCenter,
                   number(value));
    }
    const int n = int(m_values.size());
    const double slot = area.width() / n;
    if (m_current >= 0 && m_current < n) {
        p.setPen(Qt::NoPen);
        p.setBrush(theme::mix(t.elevated, t.textMuted, 0.15));
        p.drawRect(QRectF(area.left() + m_current * slot, area.top(), slot, area.height()));
    }
    const auto yOf = [&](double v) { return area.bottom() - area.height() * v / top; };
    if (m_style == Style::Area) {
        QPolygonF line;
        for (int i = 0; i < n; ++i)
            line << QPointF(area.left() + (i + 0.5) * slot, yOf(m_values.at(i)));
        QPolygonF fill = line;
        fill << QPointF(line.last().x(), area.bottom()) << QPointF(line.first().x(), area.bottom());
        QColor wash = t.accent;
        wash.setAlphaF(0.18F);
        p.setPen(Qt::NoPen);
        p.setBrush(wash);
        p.drawPolygon(fill);
        p.setPen(QPen(t.accent, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(line);
        const QPointF mark = line.at(m_current >= 0 && m_current < n ? m_current : n - 1);
        p.setPen(QPen(t.elevated, 2));
        p.setBrush(t.accent);
        p.drawEllipse(mark, 5, 5);
    } else {
        const double w = std::clamp(slot - 2, 1.5, 26.0);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < n; ++i) {
            if (m_values.at(i) <= 0)
                continue;
            const double x = area.left() + (i + 0.5) * slot - w / 2;
            const int part = m_highlighted.isEmpty() ? m_values.at(i) : std::min(m_highlighted.value(i), m_values.at(i));
            const double split = yOf(part);
            const double y = std::min(yOf(m_values.at(i)), area.bottom() - 2);
            if (part < m_values.at(i)) {
                p.setBrush(pale);
                p.drawPath(endedBar(QRectF(x, y, w, std::max(1.0, split - y - (part > 0 ? 1.5 : 0))), 4, true));
            }
            if (part > 0) {
                const double from = part < m_values.at(i) ? split : y;
                p.setBrush(t.accent);
                part < m_values.at(i) ? p.drawRect(QRectF(x, from, w, area.bottom() - from))
                                      : p.drawPath(endedBar(QRectF(x, from, w, area.bottom() - from), 4, true));
            }
        }
    }
    // As many labels as fit, counted back from the last.
    int widest = 1;
    for (const QString &l : m_labels)
        widest = std::max(widest, fm.horizontalAdvance(l) + 14);
    const int every = std::max(1, int(std::ceil(widest / slot)));
    p.setPen(t.textMuted);
    qreal free = width() + 1;   // the last one may be moved in: the next keeps clear of it
    for (int i = n - 1; i >= 0; i -= every) {
        QRectF r(area.left() + (i + 0.5) * slot - widest / 2.0, area.bottom() + 4, widest, fm.height());
        if (r.right() > width())
            r.moveRight(width());
        if (r.left() < 0)
            r.moveLeft(0);
        const qreal half = fm.horizontalAdvance(m_labels.value(i)) / 2.0 + 2;
        if (r.center().x() + half > free)
            continue;
        free = r.center().x() - half;
        p.drawText(r, Qt::AlignHCenter, m_labels.value(i));
    }
    if (hasFocus())
        paintFocus(p, this, t);
}

// --- SpeciesTile ------------------------------------------------------------

SpeciesTile::SpeciesTile(QWidget *parent) : QAbstractButton(parent)
{
    setCursor(Qt::PointingHandCursor);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void SpeciesTile::setSpecies(const QString &name, const QString &detail)
{
    m_name = name;
    m_detail = detail;
    setAccessibleName(name + QStringLiteral(", ") + detail);
    setToolTip(accessibleName());
    update();
}

void SpeciesTile::setPhoto(const QPixmap &photo)
{
    m_photo = photo;
    update();
}

int SpeciesTile::heightForWidth(int width) const
{
    return width * 3 / 4 + fontMetrics().height() * 2 + 10;
}

QSize SpeciesTile::sizeHint() const
{
    return {130, heightForWidth(130)};
}

QSize SpeciesTile::minimumSizeHint() const
{
    return {90, heightForWidth(90)};
}

void SpeciesTile::paintEvent(QPaintEvent *)
{
    const ThemeColors &t = currentThemeColors();
    const QFontMetrics fm(font());
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF frame(0, 0, width(), width() * 3 / 4.0);
    QPainterPath clip;
    clip.addRoundedRect(frame, t.radiusSmall + 2, t.radiusSmall + 2);
    p.fillPath(clip, t.placeholder);
    if (!m_photo.isNull()) {
        // Filled, the middle of it.
        const QSizeF size = m_photo.size();
        const double scale = std::max(frame.width() / size.width(), frame.height() / size.height());
        const QSizeF part(frame.width() / scale, frame.height() / scale);
        const QRectF source(QPointF((size.width() - part.width()) / 2, (size.height() - part.height()) / 2), part);
        p.save();
        p.setClipPath(clip);
        p.drawPixmap(frame, m_photo, source);
        p.restore();
    }
    if (underMouse() || hasFocus()) {
        p.setPen(QPen(t.accent, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(frame.adjusted(1, 1, -1, -1), t.radiusSmall + 2, t.radiusSmall + 2);
    }
    const int y = int(frame.bottom()) + 5;
    p.setPen(t.textPrimary);
    p.drawText(QRect(0, y, width(), fm.height()), Qt::AlignLeft, fm.elidedText(m_name, Qt::ElideRight, width()));
    p.setPen(t.textMuted);
    p.drawText(QRect(0, y + fm.height(), width(), fm.height()), Qt::AlignLeft,
               fm.elidedText(m_detail, Qt::ElideRight, width()));
}

} // namespace pl
