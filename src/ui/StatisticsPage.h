#pragma once

#include "coverage/PhotoFilter.h"

#include <QDate>
#include <QWidget>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace pl {

class Application;
class BarChart;

// Statistics for a reference tree's photos: species photographed each year
// (and how many were new), new species each year with the running total,
// which months species are photographed in, and two outlines -- Year > Month
// and Country > State > Town -- of species and photos. Only the photos the
// reference tree's Taken and Where let through count; double-clicking a
// year, month or place (or clicking a year's bar) asks for that filter.
class StatisticsPage : public QWidget
{
    Q_OBJECT

public:
    explicit StatisticsPage(Application &app, QWidget *parent = nullptr);
    void reload(int projectId, const coverage::PhotoFilter &filter = {});

signals:
    // Count only the photos taken from `from` to `to` ("2025", "March 2025").
    void periodChosen(const QDate &from, const QDate &to, const QString &label);
    // Count only the photos taken at `place` (as PhotoFilter::place takes it).
    void placeChosen(const QString &place, const QString &name);
    // Show the photos with no place looked up.
    void noPlaceChosen();

private:
    void activated(QTreeWidgetItem *item);

    Application &m_app;
    QLabel *m_summary = nullptr;
    BarChart *m_perYear = nullptr;   // species each year, new ones as the line
    BarChart *m_years = nullptr;     // new species each year, running total
    BarChart *m_months = nullptr;
    QTreeWidget *m_yearTable = nullptr;
    QTreeWidget *m_placeTable = nullptr;
    QList<int> m_chartYears;   // m_perYear's bars
};

// A simple bar chart in the theme's colours: labelled bars, with the value
// on each, and optionally a line (a running total) on its own scale.
// Horizontal bars suit long labels (places).
class BarChart : public QWidget
{
    Q_OBJECT

public:
    explicit BarChart(const QString &title, bool horizontal = false, QWidget *parent = nullptr);
    void setData(const QStringList &labels, const QList<int> &values, const QList<int> &line = {},
                 const QString &lineName = QString());
    QSize sizeHint() const override;
    // Bars that can be clicked (barClicked), with a pointing cursor.
    void setClickable(bool on);
    void setTitle(const QString &title);

signals:
    void barClicked(int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int barAt(const QPoint &pos) const;
    bool m_clickable = false;
    QString m_title;
    bool m_horizontal;
    QStringList m_labels;
    QList<int> m_values;
    QList<int> m_line;
    QString m_lineName;
};

} // namespace pl
