#pragma once

#include "scan/ScanTypes.h"

#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

namespace pl::scan {

// Walks one or more root folders and groups the image files it finds into
// captures. Pure filesystem work: no database, no hashing, no image decoding —
// just enough to know what is there. Safe to run on a worker thread.
class FileScanner
{
public:
    using ProgressFn = std::function<void(const ScanProgress &)>;
    using CancelFn = std::function<bool()>;

    // Extensions (lower-case, no dot) recognised as directly-displayable images
    // and as camera RAW respectively.
    static const QSet<QString> &imageExtensions();
    static const QSet<QString> &rawExtensions();

    // A folder holding this file (Import from Card's new day folders) is
    // skipped, with its subfolders, until Organise takes it away: its photos
    // are catalogued once, when they've been organised.
    static constexpr const char *kAwaitingOrganiseMarker = ".photolife-awaiting-organise";
    static bool isAwaitingOrganise(const QString &dirPath);

    // File names and directory names skipped outright (case-insensitive).
    static bool isIgnoredFile(const QString &fileName);
    static bool isIgnoredDir(const QString &dirName);
    // Organise's rejects, left out of the library: a "Rejects" folder (any
    // case) and files named "REJECT - ..." (Organise's Rename the rejects).
    // The library scan skips them (see setLeaveRejectsOut); elsewhere
    // they're ordinary files.
    static bool isRejectsDir(const QString &dirName);
    static bool isRejectFile(const QString &fileName);
    // `path` is in a Rejects folder or is a REJECT - file.
    static bool isRejectPath(const QString &path);

    void setProgressCallback(ProgressFn fn) { m_progress = std::move(fn); }
    void setCancelPredicate(CancelFn fn) { m_externalCancel = std::move(fn); }
    // The library scan leaves rejects out (the default); Organise lists them.
    void setLeaveRejectsOut(bool on) { m_leaveRejectsOut = on; }

    // Requests the current walk stop as soon as possible. Thread-safe.
    void cancel() { m_cancelled.store(true); }
    bool wasCancelled() const { return isCancelled(); }

    // Walks `roots` recursively. Returns every capture found, in directory order.
    // Non-existent roots are skipped silently.
    QList<DiscoveredCapture> scan(const QStringList &roots);

private:
    void scanDir(const QString &dirPath);
    bool isCancelled() const
    {
        return m_cancelled.load() || (m_externalCancel && m_externalCancel());
    }

    ProgressFn m_progress;
    CancelFn m_externalCancel;
    bool m_leaveRejectsOut = true;
    std::atomic_bool m_cancelled{false};

    ScanProgress m_stats;
    QList<DiscoveredCapture> m_captures;
    QSet<QString> m_visitedDirs;   // guards against symlink cycles
};

} // namespace pl::scan
