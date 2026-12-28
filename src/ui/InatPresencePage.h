#pragma once

#include "ui/InatTabPage.h"

#include <functional>

class QAbstractButton;
class QPushButton;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pl {

class Application;
class InatAccountBar;
class InatObservationPanel;
namespace inat {
class PresenceCheck;
}

// Already on iNaturalist?: finds library photos that are already on the
// user's iNaturalist account -- posted from the app or website, or before
// PhotoLife -- by comparing them with the details of their observations
// (inat::PresenceCheck). High matches are marked on iNaturalist; the rest
// are listed here, by confidence and observation, for a yes or no. Only
// reads from iNaturalist. The photo selected and the observation it may be
// are in the panel beside the list.
class InatPresencePage : public InatTabPage
{
    Q_OBJECT

public:
    InatPresencePage(Application &app, InatAccountBar &account, QWidget *parent = nullptr);

    // Decisions need an editable catalogue; this says whether it is (and may
    // offer to start editing).
    void setEditGuard(std::function<bool()> canEdit) { m_canEdit = std::move(canEdit); }
    void reload();
    int toCheckCount() const { return m_toCheckCount; }

signals:
    // Photos marked on iNaturalist or not: the To upload lists change.
    void changed();
    // How many matches wait for a yes or no (the tab shows it).
    void toCheckChanged(int matches);

private:
    void check();
    void finished();
    void fill();
    QList<int> selectedCaptures() const;
    QList<QTreeWidgetItem *> selectedPhotoRows() const;
    void yes();
    void no();
    void openSelected();
    void undoLastCheck();
    void updateButtons();
    void updatePanel();
    void updateCard();
    void applyFilter();
    bool canEdit();

    Application &m_app;
    InatAccountBar &m_account;
    inat::PresenceCheck *m_check = nullptr;
    QPushButton *m_checkButton = nullptr;
    QAbstractButton *m_rereadAll = nullptr;
    QToolButton *m_toCheck = nullptr;
    QToolButton *m_autoMarked = nullptr;
    InatObservationPanel *m_panel = nullptr;
    QPushButton *m_cardAccount = nullptr;
    QPushButton *m_cardCheck = nullptr;
    QPushButton *m_cardClear = nullptr;
    int m_itemCount = 0;
    int m_toCheckCount = 0;   // photos listed under the chip chosen
    QTreeWidget *m_tree = nullptr;
    QPushButton *m_yes = nullptr;
    QPushButton *m_no = nullptr;
    QPushButton *m_open = nullptr;
    QPushButton *m_undo = nullptr;
    std::function<bool()> m_canEdit;
};

} // namespace pl
