#pragma once

#include <QList>
#include <QWidget>

#include <functional>

class QHBoxLayout;
class QLabel;
class QLineEdit;
class QToolButton;

namespace pl {

// The row at the top of a list tab -- the Reference Tree's Missing, Life
// List, Stats, Targets and Not in Any Tree, and the iNaturalist tools -- the
// same on each: a count on the left ("212 species missing"), the filter box, and the tab's options as toggle chips,
// then anything else the tab needs (Panel, the Show list). When the row
// doesn't fit (a narrow window, a large text size), the chips and the rest
// go to a second row -- the count is never cut short, and the window is
// never made wider for it.
class TabHeader : public QWidget
{
    Q_OBJECT

public:
    // `filterPlaceholder` empty: no filter box (Stats).
    explicit TabHeader(const QString &filterPlaceholder, QWidget *parent = nullptr);

    // "212 species missing", and a muted part after it ("· 30 below species").
    void setCount(const QString &strong, const QString &muted = {});
    QString countText() const;   // both parts, plain, for tests

    QLineEdit *filter() const { return m_filter; }   // null without one
    // Esc in the filter clears it, or, already empty, calls `back` (which
    // gives the list the keyboard again).
    void setReturnFocus(std::function<void()> back) { m_back = std::move(back); }
    // "/" in a list: into the filter, its text selected.
    void focusFilter();

    // A checkable chip, marked when on: the tab connects its toggled().
    QToolButton *addToggle(const QString &text, const QString &tooltip, bool checked);
    // After the chips.
    void addWidget(QWidget *widget);

    bool isTwoRows() const { return m_twoRows; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool event(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void addTrailing(QWidget *widget);
    void arrange(bool twoRows);
    void fit();   // one row or two, for the width it has
    int oneRowWidth() const;
    int twoRowMinimum() const;

    QLabel *m_strong = nullptr;
    QLabel *m_muted = nullptr;
    QLineEdit *m_filter = nullptr;
    QHBoxLayout *m_row1 = nullptr;
    QHBoxLayout *m_row2 = nullptr;
    QList<QWidget *> m_trailing;   // the chips, then the rest
    bool m_twoRows = false;
    std::function<void()> m_back;
};

} // namespace pl
