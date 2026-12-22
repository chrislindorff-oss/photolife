#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>

namespace pl {
class Database;
}

namespace pl::scan {

// Watches the catalogued folders for changes and raises a single debounced
// signal so the caller can trigger an incremental rescan. QFileSystemWatcher
// does not recurse, so the watch list is the set of folders recorded by the
// last scan (from the `folder` table) plus the configured roots.
class LibraryWatcher : public QObject
{
    Q_OBJECT

public:
    explicit LibraryWatcher(pl::Database &db, QObject *parent = nullptr);

    void setRoots(const QStringList &roots);
    void setDebounceInterval(int milliseconds);

    // Rebuilds the watch list from the roots and the `folder` table. Call after
    // each scan so newly-created folders are watched too.
    void refresh();

    int watchedDirectoryCount() const { return m_watcher.directories().size(); }

    // Changes in `folder` and below raise nothing while it's ignored -- an
    // import from a card writing there, whose day folders aren't catalogued
    // until they're organised. Nested calls for the same folder count.
    void ignoreUnder(const QString &folder);
    void stopIgnoring(const QString &folder);
    bool isIgnored(const QString &path) const;

signals:
    void changeDetected();

private:
    void onChanged(const QString &path);

    pl::Database &m_db;
    QStringList m_roots;
    QStringList m_ignored;   // cleaned paths, one entry per ignoreUnder()
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};

} // namespace pl::scan
