#pragma once

#include <QWidget>

class QLabel;
class QProgressBar;
class QScrollArea;
class QToolButton;

namespace pl {

class CoveragePanel;

// The foot of the Reference Trees panel: one line always -- "5 of 12 species
// photographed", a thin bar and the percentage -- and, opened (click it), the
// whole coverage summary above it: threatened tiers, introduced species, the
// most recent photo, the reference photos downloaded. Closed, the tree has
// the panel's height.
class CoverageFooter : public QWidget
{
    Q_OBJECT

public:
    explicit CoverageFooter(QWidget *parent = nullptr);

    CoveragePanel *panel() const { return m_panel; }

    // Opened out (it can't be while the tree has no species).
    void setOpen(bool open);
    bool isOpen() const { return m_open; }
    bool isOpenedOut() const;   // the summary actually showing
    QString summaryText() const;   // the one line (tests)

signals:
    // By a click on the line (not by setOpen()).
    void openToggled(bool open);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void refresh();
    void elide();   // the line cut short to its width (whole in the tooltip)

    CoveragePanel *m_panel = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_line = nullptr;
    QToolButton *m_toggle = nullptr;
    QLabel *m_summary = nullptr;
    QProgressBar *m_bar = nullptr;
    QLabel *m_percent = nullptr;
    bool m_open = false;
    QString m_fullSummary;
};

} // namespace pl
