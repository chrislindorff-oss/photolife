#pragma once

#include <QAbstractButton>
#include <QFrame>
#include <QLayout>
#include <QList>
#include <QPixmap>
#include <QString>
#include <QWidget>

class QHBoxLayout;
class QLabel;
class QVBoxLayout;

namespace pl {

// The pieces the Stats page is made of. All drawn in the theme's colours at
// the moment they're painted, and measured from the font, so they follow
// light, dark, the accent and the text size. What a chart shows is always in
// words or numbers too, never in colour alone.

// Cards in columns of equal width, as many as fit (each at least
// `minColumn` wide, up to `maxColumns`), each card going to the shortest
// column. Hidden cards take no room.
class ColumnsLayout : public QLayout
{
public:
    ColumnsLayout(int minColumn, int maxColumns, int spacing, QWidget *parent = nullptr);
    ~ColumnsLayout() override;

    void addItem(QLayoutItem *item) override { m_items << item; }
    int count() const override { return int(m_items.size()); }
    QLayoutItem *itemAt(int index) const override { return m_items.value(index); }
    QLayoutItem *takeAt(int index) override;
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange(QRect(0, 0, width, 0), true); }
    QSize sizeHint() const override;
    QSize minimumSize() const override;
    void setGeometry(const QRect &rect) override;
    int columnsFor(int width) const;
    void setMinColumn(int width);

private:
    int arrange(const QRect &rect, bool testOnly) const;

    QList<QLayoutItem *> m_items;
    int m_minColumn;
    int m_maxColumns;
};

// A rounded card with a title, room for a control beside it, and a body.
class StatsCard : public QFrame
{
    Q_OBJECT

public:
    explicit StatsCard(const QString &title, QWidget *parent = nullptr);
    void setTitle(const QString &title);
    QString title() const;
    void addHeaderWidget(QWidget *widget);
    QVBoxLayout *body() const { return m_body; }
    // A muted line of its own in the body.
    QLabel *addNote(const QString &text = {});

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QLabel *m_title = nullptr;
    QHBoxLayout *m_header = nullptr;
    QVBoxLayout *m_body = nullptr;
};

// A headline number with what it is under it; a button when it can be opened.
class StatTile : public QAbstractButton
{
    Q_OBJECT

public:
    explicit StatTile(QWidget *parent = nullptr);
    void setNumber(int value, const QString &label, const QString &detail = {});
    int value() const { return m_value; }
    QString label() const { return m_label; }
    QString detail() const { return m_detail; }
    void setOpens(bool on);   // clicking does something
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QFont numberFont() const;
    int m_value = 0;
    QString m_label;
    QString m_detail;
};

// One line of a bar list: a name, a bar and its numbers in words. The bar is
//  - a value against the list's largest (setValue),
//  - a part of a whole, on a track (setPart), or
//  - three parts: only photos, both, only iNaturalist (setSplit).
class BarRow : public QAbstractButton
{
    Q_OBJECT

public:
    explicit BarRow(QWidget *parent = nullptr);
    void setValue(const QString &name, int value, int largest, const QString &numbers);
    void setPart(const QString &name, int part, int whole, const QString &numbers);
    void setSplit(const QString &name, int onlyPhotos, int both, int onlyInat, int largest, const QString &numbers);
    // The list's columns, so its bars line up.
    void setColumns(int nameWidth, int numbersWidth);
    int nameWidth() const;
    int numbersWidth() const;
    void setOpens(bool on);
    QString name() const { return m_name; }
    QString numbers() const { return m_numbers; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void changed();
    QString m_name;
    QString m_numbers;
    QList<int> m_parts;
    int m_whole = 1;
    bool m_track = false;
    bool m_split = false;
    int m_nameWidth = 0;
    int m_numbersWidth = 0;
};
// Lines the rows' columns up.
void alignRows(const QList<BarRow *> &rows);

// The three colours of a comparison: only photos, both, only iNaturalist.
QList<QColor> splitColors();
// A square of one, for the words beside it.
QPixmap splitSwatch(int part, int size, qreal ratio);

// Columns over time: the values, part of each told apart (the new species),
// or a filled line for a running total. One scale. Hovering tells of a
// column; clicking it (or Left, Right and Enter) opens it.
class ColumnChart : public QWidget
{
    Q_OBJECT

public:
    enum class Style { Columns, Area };
    explicit ColumnChart(const QString &title, Style style = Style::Columns, QWidget *parent = nullptr);

    // `highlighted` (may be empty): the part of each value drawn in the
    // accent, the rest paler. `tips`: what hovering says.
    void setData(const QStringList &labels, const QList<int> &values, const QList<int> &highlighted,
                 const QStringList &tips);
    void setTitle(const QString &title);
    QString title() const { return m_title; }
    // "New" and "seen before", for the legend when there's a highlighted part.
    void setLegend(const QString &highlighted, const QString &rest);
    void setClickable(bool on);
    QList<int> values() const { return m_values; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void clicked(int index);

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    QRectF plot() const;
    int columnAt(const QPointF &pos) const;
    void setCurrent(int index);

    QString m_title;
    Style m_style;
    QStringList m_labels;
    QList<int> m_values;
    QList<int> m_highlighted;
    QStringList m_tips;
    QString m_legendNew;
    QString m_legendRest;
    bool m_clickable = false;
    int m_current = -1;
};

// A photo of a species with its name and how many photos you have.
class SpeciesTile : public QAbstractButton
{
    Q_OBJECT

public:
    explicit SpeciesTile(QWidget *parent = nullptr);
    void setSpecies(const QString &name, const QString &detail);
    void setPhoto(const QPixmap &photo);
    QString name() const { return m_name; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_name;
    QString m_detail;
    QPixmap m_photo;
};

} // namespace pl
