#pragma once

#include "sync/ChangeSummary.h"
#include "ui/ServerBar.h"

#include <QDialog>

#include <optional>

class QCheckBox;
class QLabel;
class QPushButton;
class QTabWidget;
class QTableWidget;
class QTreeWidget;

namespace pl {

// Server > Server Status, Review Changes and Activity Log, in one window
// with a tab each:
//   Status: the shared catalogue at a glance, as cards with state chips --
//     connection, who you are and what mode you're in, the edit lock,
//     versions, your unsent changes, the photo library folder and backups;
//   Changes: what this computer has changed since the last sync, by kind,
//     each expandable to the items (automatic updates grouped apart);
//   Activity: every server action on this computer, newest first.
// Non-modal; MainWindow keeps it up to date with setView() and setSummary().
class ServerWindow : public QDialog
{
    Q_OBJECT

public:
    enum class Tab { Status, Changes, Activity };

    explicit ServerWindow(QString activityLogPath, QWidget *parent = nullptr);

    void showTab(Tab tab);
    Tab currentTab() const;

    void setView(const ServerView &view);
    void setSummary(const std::optional<sync::ChangeSummary> &summary, bool editing, const QString &error = {});
    void reloadActivity();

signals:
    // Status
    void startEditingRequested();
    void getLatestRequested();
    void syncRequested();
    void finishEditingRequested();
    void testConnectionRequested();
    void restoreBackupRequested();
    void syncPhotosRequested();
    // Changes: count them again (the tab was opened, or Refresh); send them;
    // throw them away.
    void changesRequested();
    void sendChangesRequested();
    void discardRequested();

private:
    QWidget *buildStatus();
    QWidget *buildChanges();
    QWidget *buildActivity();
    QLabel *card(QWidget *parent, const QString &title, QWidget **cardOut = nullptr);
    void setChip(QLabel *chip, const QString &text, const QString &tone);

    QString m_logPath;
    QTabWidget *m_tabs = nullptr;

    // Status
    QLabel *m_mode = nullptr;
    QLabel *m_modeChip = nullptr;
    QLabel *m_changesChip = nullptr;
    QLabel *m_photosChip = nullptr;
    QLabel *m_server = nullptr;
    QLabel *m_connection = nullptr;
    QLabel *m_you = nullptr;
    QLabel *m_lock = nullptr;
    QLabel *m_versions = nullptr;
    QLabel *m_changes = nullptr;
    QLabel *m_library = nullptr;
    QLabel *m_photos = nullptr;
    QLabel *m_backups = nullptr;
    QPushButton *m_syncPhotos = nullptr;
    QPushButton *m_startEditing = nullptr;
    QPushButton *m_getLatest = nullptr;
    QPushButton *m_sync = nullptr;
    QPushButton *m_finish = nullptr;

    // Changes
    QLabel *m_headline = nullptr;
    QTreeWidget *m_tree = nullptr;
    QPushButton *m_sendChanges = nullptr;
    QPushButton *m_discard = nullptr;

    // Activity
    QLabel *m_activitySummary = nullptr;
    QTableWidget *m_table = nullptr;
    QCheckBox *m_problemsOnly = nullptr;
};

// A time for these windows: "3:10 pm" today, else date and time.
QString describeTime(const QDateTime &time);

} // namespace pl
