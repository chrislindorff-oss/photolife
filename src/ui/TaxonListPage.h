#pragma once

#include "ui/KeysDialog.h"
#include "ui/TaxonPanel.h"

#include <QList>
#include <QWidget>

#include <functional>

class QAbstractItemView;
class QKeyEvent;
class QScrollArea;
class QToolButton;

namespace pl {

class TabHeader;

// A Reference Tree tab's species list (or lists: Missing's list and grid)
// with the taxon panel beside it, and single keys on the list: Enter shows
// it in the tree, S its photos, Space its reference photo larger, O its
// iNaturalist page, / goes to the filter and P shows or hides the panel.
// Without a panel (Not in Any Tree) the keys still work.
class TaxonListPage : public QWidget
{
    Q_OBJECT

public:
    // `content`: the tab as it was (header, notes, list). `panel` may be null.
    TaxonListPage(QWidget *content, TabHeader *header, TaxonPanel *panel, QWidget *parent = nullptr);

    // A list whose current row is the taxon: its iNat id in `role` of `column`.
    void addList(QAbstractItemView *view, int role, int column = 0);
    // Something else whose taxon the panel shows (the Map: the tree's
    // selection), the single keys working on `keysOn`. Call refreshPanel()
    // when `current` changes.
    void addSource(QWidget *keysOn, std::function<qint64()> current);
    // The panel's details for a taxon (the window gathers them).
    void setInfoSource(std::function<TaxonPanel::Info(qint64 inatId)> source) { m_infoFor = std::move(source); }

    qint64 currentTaxon() const;   // of the list on show; 0 for none
    void refreshPanel();

    void setPanelShown(bool shown);
    bool panelShown() const { return m_panelShown; }
    // Hidden whatever the setting while the tab shows its empty card.
    void setPanelSuppressed(bool suppressed);
    TaxonPanel *panel() const { return m_panel; }
    QToolButton *panelButton() const { return m_panelButton; }

    static KeySection keySection();

signals:
    void actionRequested(pl::TaxonPanel::Action action, qint64 inatId);
    void panelShownChanged(bool shown);   // the user's toggle (Panel, P)

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct List
    {
        QWidget *widget = nullptr;          // the view, or addSource()'s widget
        QAbstractItemView *view = nullptr;  // null for a source
        int role = 0;
        int column = 0;
        std::function<qint64()> current;    // a source's taxon
    };
    bool listKey(QKeyEvent *event);
    void updatePanelVisibility();

    TabHeader *m_header = nullptr;
    TaxonPanel *m_panel = nullptr;
    QScrollArea *m_panelScroll = nullptr;
    QToolButton *m_panelButton = nullptr;
    QList<List> m_lists;
    std::function<TaxonPanel::Info(qint64)> m_infoFor;
    bool m_panelShown = true;
    bool m_suppressed = false;
};

} // namespace pl
