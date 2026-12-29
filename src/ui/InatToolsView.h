#pragma once

#include "ui/KeysDialog.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QWidget>

#include <utility>

class QLabel;
class QLineEdit;
class QTabWidget;

namespace pl {

class Application;
class InatAccountChip;
class InatTabPage;
class InatComparePage;
class InatDownloadPage;
class InatUploadPage;
class InatCheckIdsPage;
class InatPresencePage;

// The iNaturalist account every iNaturalist tool acts as: a username and an
// optional personal API token (from inaturalist.org/users/api_token), kept in
// Settings. Shared by all the tools' tabs rather than repeated on each.
class InatAccountBar : public QWidget
{
    Q_OBJECT

public:
    explicit InatAccountBar(Application &app, QWidget *parent = nullptr);

    QString username() const;
    QString token() const;

    // Saves both fields to Settings and applies the token to the shared
    // INatClient. Tools call this before any request, so whatever is typed
    // right now is what gets used even if the field never lost focus.
    void commit();
    void focusUsername();
    // The fields from Settings again (changed in another account bar).
    void reload();

signals:
    // After commit(), with the saved username.
    void usernameCommitted(const QString &username);
    // Either field edited (not yet saved).
    void fieldsChanged();
    // focusUsername(): wherever the fields are, show them.
    void focusRequested();

private:
    void showTokenStatus();

    Application &m_app;
    QLineEdit *m_username = nullptr;
    QLineEdit *m_token = nullptr;
    QLabel *m_tokenStatus = nullptr;
};

// The central "iNaturalist" view mode: the account bar above one tab per
// iNaturalist tool. None of these tools belong to a particular reference
// tree, which is why they live here rather than under the Reference Tree
// view's tabs.
class InatToolsView : public QWidget
{
    Q_OBJECT

public:
    explicit InatToolsView(Application &app, QWidget *parent = nullptr);

    InatAccountBar *accountBar() const { return m_account; }
    InatDownloadPage *downloadPage() const { return m_downloadPage; }
    InatComparePage *comparePage() const { return m_comparePage; }
    InatUploadPage *uploadPage() const { return m_uploadPage; }
    InatCheckIdsPage *checkIdsPage() const { return m_checkIdsPage; }
    InatPresencePage *presencePage() const { return m_presencePage; }
    void showDownloadPage();
    void showComparePage();
    void showUploadPage();

    // The panel beside each tool's list, shown or hidden on all of them
    // (and the photo grids): MainWindow keeps the setting.
    void setPanelShown(bool shown);
    // The tool on show's single keys, for the Keys window.
    KeySection currentKeySection() const;
    // Sets a tab's count ("Upload (3)"): 0 for none.
    void setTabCount(QWidget *page, int count);

    // Passed on to every tool that works with reference trees.
    void setTrees(const QList<std::pair<int, QString>> &trees, int activeProjectId);
    void followActiveTree(int projectId);
    void setTreeSelection(qint64 inatId, const QString &name);

signals:
    void panelShownChanged(bool shown);   // the user's toggle on one tool
    void currentToolChanged();

private:
    QList<InatTabPage *> pages() const;
    void labelTab(QWidget *page);

    InatAccountBar *m_account = nullptr;
    InatAccountChip *m_accountChip = nullptr;
    QTabWidget *m_tabs = nullptr;
    QHash<QWidget *, QString> m_tabNames;   // the short names, before any count or "•"
    QHash<QWidget *, int> m_tabCounts;
    InatDownloadPage *m_downloadPage = nullptr;
    InatComparePage *m_comparePage = nullptr;
    InatUploadPage *m_uploadPage = nullptr;
    InatCheckIdsPage *m_checkIdsPage = nullptr;
    InatPresencePage *m_presencePage = nullptr;
};

} // namespace pl
