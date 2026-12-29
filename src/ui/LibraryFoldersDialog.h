#pragma once

#include <QDialog>
#include <QStringList>

class QLabel;
class QListWidget;
class QPushButton;

namespace pl {
class Application;
}

namespace pl {

// Manage Library Folders: one list of the folders PhotoLife reads photos
// from (Settings::watchedRoots()), each with its photo count and whether it's
// there (or being scanned), and the Unsorted folders under the one they're in.
// Add Folder… and Rescan are asked of the window (signals); removing a folder
// only stops watching it, unless it's gone, when its records can be purged
// or kept. Results show in the dialog; only removing asks first.
class LibraryFoldersDialog : public QDialog
{
    Q_OBJECT

public:
    enum Kind { LibraryFolder, UnsortedFolder };
    // The list's items carry these (tests read them).
    enum Role {
        PathRole = Qt::UserRole + 1,
        KindRole,     // Kind
        StatusRole,   // "ok", "missing", "scanning" or "unsorted"
        DetailRole,   // the muted line: its path, or an Unsorted folder's runs
        CountRole,    // "1,234 photos"
        IndentRole,   // 1: an Unsorted folder inside a library folder
    };

    explicit LibraryFoldersDialog(Application &app, QWidget *parent = nullptr);

    // The folders a scan is reading now (none: no scan). Nothing that changes
    // the library can be done meanwhile; the list is read again either way.
    void setScanning(const QStringList &roots);
    void reload();
    QString message() const;

signals:
    void librariesChanged();
    // No longer Unsorted: its photos are to be catalogued (and matched) again.
    void folderSorted(const QString &folder);
    void addFolderRequested();
    void rescanRequested(const QString &root);

private:
    void removeSelected();
    void markUnsorted();
    void markSorted();
    void showMessage(const QString &text, const QString &tone);
    void updateButtons();
    QString selectedPath(int *kind = nullptr, QString *status = nullptr) const;

    Application &m_app;
    QListWidget *m_list = nullptr;
    QPushButton *m_add = nullptr;
    QPushButton *m_rescan = nullptr;
    QPushButton *m_markUnsorted = nullptr;
    QPushButton *m_markSorted = nullptr;
    QPushButton *m_remove = nullptr;
    QLabel *m_message = nullptr;
    QStringList m_scanning;
    bool m_dirty = false;
};

} // namespace pl
