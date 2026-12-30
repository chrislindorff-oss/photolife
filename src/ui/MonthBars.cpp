#include "ui/MonthBars.h"

#include <QHelpEvent>
#include <QLocale>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <numeric>

namespace pl {
namespace {
constexpr int kLabelGap = 3;
}

MonthBars::MonthBars(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("monthBars"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void MonthBars::setCounts(const QList<int> &counts)
{
    m_counts = counts.mid(0, 12);
    while (!m_counts.isEmpty() && m_counts.size() < 12)
        m_counts << 0;
    m_message.clear();
    update();
}

void MonthBars::setMessage(const QString &text)
{
    m_counts.clear();
    m_message = text;
    update();
}

void MonthBars::setHighlighted(const QList<int> &months)
{
    m_highlighted = months;
    update();
}

QList<int> MonthBars::bestMonths() const
{
    QList<int> months;
    for (int m = 1; m <= m_counts.size(); ++m)
        if (m_counts.at(m - 1) > 0)
            months << m;
    std::stable_sort(months.begin(), months.end(),
                     [this](int a, int b) { return m_counts.at(a - 1) > m_counts.at(b - 1); });
    return months.mid(0, 3);
}

QSize MonthBars::sizeHint() const
{
    return {12 * (fontMetrics().horizontalAdvance(QLatin1Char('M')) + 6), minimumSizeHint().height()};
}

QSize MonthBars::minimumSizeHint() const
{
    return {12 * 8, fontMetrics().height() * 4 + kLabelGap};
}

QRectF MonthBars::barRect(int month) const
{
    const qreal labelH = fontMetrics().height() + kLabelGap;
    const qreal slot = width() / 12.0;
    const qreal areaH = height() - labelH;
    const int most = m_counts.isEmpty() ? 0 : *std::max_element(m_counts.cbegin(), m_counts.cend());
    const int n = month < m_counts.size() ? m_counts.at(month) : 0;
    const qreal h = most > 0 ? std::max(n > 0 ? 2.0 : 0.0, areaH * n / most) : 0.0;
    const qreal gap = std::max(1.5, slot * 0.18);
    return {month * slot + gap / 2, areaH - h, slot - gap, h};
}

void MonthBars::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette &pal = palette();
    QColor muted = pal.color(QPalette::PlaceholderText);
    if (!m_message.isEmpty() || m_counts.isEmpty()) {
        p.setPen(muted);
        p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, m_message);
        return;
    }
    const QColor accent = pal.color(QPalette::Highlight);
    QColor rest = pal.color(QPalette::Text);
    rest.setAlphaF(0.35);
    const qreal slot = width() / 12.0;
    const qreal labelTop = height() - fontMetrics().height();
    const QLocale locale;
    for (int m = 0; m < 12; ++m) {
        const bool on = m_highlighted.contains(m + 1);
        const QRectF bar = barRect(m);
        if (bar.height() > 0)
            p.fillRect(bar, on ? accent : rest);
        p.setPen(on ? pal.color(QPalette::Text) : muted);
        p.drawText(QRectF(m * slot, labelTop, slot, fontMetrics().height()), Qt::AlignCenter,
                   locale.standaloneMonthName(m + 1, QLocale::NarrowFormat));
    }
    // The baseline.
    p.setPen(QPen(muted, 1));
    const qreal base = height() - fontMetrics().height() - kLabelGap + 0.5;
    p.drawLine(QPointF(0, base), QPointF(width(), base));
}

bool MonthBars::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip && !m_counts.isEmpty()) {
        auto *help = static_cast<QHelpEvent *>(event);
        const int m = std::clamp(int(help->pos().x() / (width() / 12.0)), 0, 11);
        QToolTip::showText(help->globalPos(),
                           tr("%1: %n record(s)", nullptr, m_counts.at(m)).arg(QLocale().standaloneMonthName(m + 1)),
                           this);
        return true;
    }
    return QWidget::event(event);
}

} // namespace pl
