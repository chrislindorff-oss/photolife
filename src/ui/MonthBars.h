#pragma once

#include <QList>
#include <QString>
#include <QWidget>

namespace pl {

// Twelve bars, January to December: how many records fall in each month
// (the Trip Planner's season chart for a species near the place). The
// trip's months are drawn in the accent colour, the rest muted; a bar's
// tooltip gives its count. With no counts, a line of text instead.
class MonthBars : public QWidget
{
    Q_OBJECT

public:
    explicit MonthBars(QWidget *parent = nullptr);

    void setCounts(const QList<int> &counts);   // 12, January first
    void setMessage(const QString &text);       // "Asking iNaturalist..."; clears the counts
    void setHighlighted(const QList<int> &months);   // 1-12; empty: none

    QList<int> counts() const { return m_counts; }
    QString message() const { return m_message; }
    // The three busiest months (1-12), most first; fewer when fewer have records.
    QList<int> bestMonths() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override;

private:
    QRectF barRect(int month) const;   // 0-11

    QList<int> m_counts;
    QList<int> m_highlighted;
    QString m_message;
};

} // namespace pl
