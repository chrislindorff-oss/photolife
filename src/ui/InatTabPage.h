#pragma once

#include "ui/KeysDialog.h"

#include <QList>
#include <QWidget>

#include <functional>

class QAbstractItemView;
class QFrame;
class QHBoxLayout;
class QKeyEvent;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace pl {

class EmptyCard;
class PhotoPanel;
class RunStrip;
class TabHeader;

// The frame of an iNaturalist tool's tab, the same on each: what to look for
// along the top (the query strip: a tree, a place, the button that asks
// iNaturalist), the header row (a count, the filter, the tab's chips), the
// list -- or a card saying why it's empty -- with a panel beside it for what's
// selected, and the run strip along the bottom while it works. Single keys
// act on the list's selection; / goes to the filter and P shows or hides the
// panel (on every tab and photo grid at once).
class InatTabPage : public QWidget
{
    Q_OBJECT

public:
    struct ListKey
    {
        int key = 0;                 // Qt::Key_D
        QString keyText;             // "D"
        QString what;                // for the Keys window
        std::function<void()> run;   // with the selection as it is
    };

    // `filterPlaceholder` empty: no filter box.
    explicit InatTabPage(const QString &filterPlaceholder, QWidget *parent = nullptr);

    // A row in the query strip (the strip shows once it has one).
    QHBoxLayout *addQueryRow();
    TabHeader *header() const { return m_header; }
    // A line between the header and the list (a note about the filter).
    void addNote(QWidget *note);
    // The list (or a stack holding it); `keysOn` gets the single keys.
    void setList(QWidget *body, QAbstractItemView *keysOn);
    // More widgets that take the keys (Download's grid has one view; Upload's
    // tree too -- for a tab with two).
    void addKeyTarget(QWidget *target);

    EmptyCard *card() const { return m_card; }
    // The card in place of the list, with `buttons` (from card()->addButton).
    void showCard(const QString &title, const QString &text, const QList<QPushButton *> &buttons = {});
    void showList();
    bool isCardShown() const;

    void setPanel(PhotoPanel *panel);
    PhotoPanel *panel() const { return m_panel; }
    void setPanelShown(bool shown);
    bool panelShown() const { return m_panelShown; }
    QToolButton *panelButton() const { return m_panelButton; }

    RunStrip *runStrip() const { return m_run; }
    // At the bottom right, after the run strip (Upload's Upload button).
    void addBottomWidget(QWidget *widget);

    void setKeys(const QList<ListKey> &keys) { m_keys = keys; }
    // The tab's keys, then / and P, for the Keys window.
    KeySection keySection(const QString &title) const;

signals:
    void panelShownChanged(bool shown);   // the user's toggle (Panel, P)

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool listKey(QKeyEvent *event);
    void updateBottom();
    void updatePanelVisibility();

    QFrame *m_query = nullptr;
    QVBoxLayout *m_queryLayout = nullptr;
    TabHeader *m_header = nullptr;
    QVBoxLayout *m_listColumn = nullptr;
    QStackedWidget *m_body = nullptr;
    QWidget *m_listPage = nullptr;
    EmptyCard *m_card = nullptr;
    QHBoxLayout *m_middle = nullptr;
    PhotoPanel *m_panel = nullptr;
    QScrollArea *m_panelScroll = nullptr;
    QToolButton *m_panelButton = nullptr;
    bool m_panelShown = true;
    RunStrip *m_run = nullptr;
    QWidget *m_bottom = nullptr;
    QHBoxLayout *m_bottomLayout = nullptr;
    QList<QWidget *> m_keyTargets;
    QAbstractItemView *m_list = nullptr;
    QList<ListKey> m_keys;
};

} // namespace pl
