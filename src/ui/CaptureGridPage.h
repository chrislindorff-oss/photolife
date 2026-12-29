#pragma once

#include "ui/CapturePanel.h"
#include "ui/KeysDialog.h"

#include <QWidget>

class QHBoxLayout;
class QKeyEvent;
class QActionGroup;
class QListView;
class QScrollArea;
class QSlider;
class QToolButton;

namespace pl {

// A photo grid (All Library Photos, and the Reference Tree's Photos of Tree
// Selection, My Best Shots and Not in Any Tree) with a strip over it -- the
// page's own controls on the left, the thumbnail size and the Panel button
// on the right -- and the photo panel beside it. It takes the grid
// MainWindow made, so the grid's model, menu and double-click stay.
class CaptureGridPage : public QWidget
{
    Q_OBJECT

public:
    static constexpr int kMinThumb = 96;
    static constexpr int kMaxThumb = 256;   // the thumbnail cache's size: sharp up to here
    static constexpr int kThumbStep = 16;

    // `gridArea`: what goes left of the panel, when it isn't the grid alone
    // (the Library's stack of the grid and its empty card).
    explicit CaptureGridPage(QListView *grid, QWidget *gridArea = nullptr, QWidget *parent = nullptr);

    QListView *grid() const { return m_grid; }
    CapturePanel *panel() const { return m_panel; }
    // A page's own controls (the To do chips), at the strip's left.
    void addToStrip(QWidget *widget, int stretch = 0);

    // The photos' order, as CaptureListModel::Sort (0 newest first, 1 oldest
    // first, 2 species A-Z, 3 common name A-Z): the Sort button's label and tick.
    void setSort(int sort);
    int sort() const { return m_sort; }

    void setThumbSize(int px);
    int thumbSize() const { return m_thumb; }
    // The caption lines under each thumbnail (View > Captions): the cells' height.
    void setCaptionLines(int lines);
    void setPanelShown(bool shown);
    bool panelShown() const;
    // With no photos on show (the Library's empty card), no panel either.
    void setPanelSuppressed(bool suppressed);
    void setAdvanced(bool advanced);
    // The grids' keys, for the Keys window.
    static KeySection keySection(bool advanced);

signals:
    // By the user (the slider, Ctrl+wheel, Ctrl+= or Ctrl+-): to remember.
    void thumbSizeChanged(int px);
    // By the user (the Sort button's menu): to apply and remember.
    void sortChanged(int sort);
    // By the user (the Panel button): every grid follows.
    void panelShownChanged(bool shown);
    // A panel button (or a key): MainWindow does it, on this grid's selection.
    void actionRequested(pl::CapturePanel::Action action);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void applyGridSize();
    void refreshPanel();
    void stepThumb(int steps);
    void updatePanelVisibility();
    bool gridKey(QKeyEvent *event);   // V, Space, B, L, M, O, P: true when used

    QListView *m_grid = nullptr;
    CapturePanel *m_panel = nullptr;
    QScrollArea *m_panelScroll = nullptr;
    QHBoxLayout *m_stripLeft = nullptr;
    QSlider *m_slider = nullptr;
    QToolButton *m_panelButton = nullptr;
    QToolButton *m_sortButton = nullptr;
    QActionGroup *m_sortGroup = nullptr;
    int m_sort = 0;
    int m_thumb = 192;
    int m_captionLines = 1;
    bool m_panelShown = true;
    bool m_suppressed = false;
    bool m_advanced = true;
};

} // namespace pl
