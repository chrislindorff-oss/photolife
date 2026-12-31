#pragma once

#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace pl::net {

// A two-level cache for remote thumbnail images (iNaturalist taxon reference
// photos): an in-memory QPixmap cache over an on-disk JPEG cache, both keyed by
// a hash of the source URL. Downloads run through a private
// QNetworkAccessManager, a few at a time, off the API's rate-limited HttpClient.
//
// Ask with photo(); connect ready() to refresh when a miss has been filled.
// Lives on and is used from the GUI thread.
class PhotoCache : public QObject
{
    Q_OBJECT

public:
    // Downloaded images are scaled so their longest edge is at most this.
    static constexpr int kMaxEdge = 320;
    // `url`, to be kept at up to `edge` pixels instead: pass what this gives
    // to photo() (and expect it from ready()). A copy of its own, so the
    // same photo's thumbnail isn't changed.
    static QString atEdge(const QString &url, int edge);

    PhotoCache(QString cacheDir, QByteArray userAgent, QObject *parent = nullptr);
    ~PhotoCache() override;

    // How soon a download is wanted: Now goes to the front of the queue (a
    // dialog waiting on one photo shouldn't sit behind a grid's hundreds).
    enum class Urgency { Normal, Now };

    // The pixmap for `url` if it is already in memory or on disk; otherwise a
    // null pixmap and a scheduled download that emits ready(url) when it ends,
    // either way. A dropped connection, a timeout or a busy server is tried
    // again a couple of times first. A url that failed stays null for a while
    // (for good, when the server says it isn't there) before it's tried again.
    QPixmap photo(const QString &url, Urgency urgency = Urgency::Normal);

    // Whether `url` has failed to download (photo() returns null for it and,
    // until its wait is over, schedules nothing, so no ready() will follow).
    bool hasFailed(const QString &url) const { return m_failed.contains(url); }

    // Forgets that `url` failed and asks for it again, at the front of the queue.
    void retry(const QString &url);

    // The wait before a failed download is tried again within one ask (doubling
    // each time) -- shortened by tests.
    void setRetryBaseMs(int ms) { m_retryBaseMs = ms; }

    // Where the on-disk cache lives, for reporting total storage use.
    QString cacheDir() const { return m_cacheDir; }

    struct DiskUsage
    {
        int count = 0;       // how many of `urls` have a file on disk
        qint64 bytes = 0;    // their combined size
    };
    // How much of `urls` (e.g. a reference tree's taxon photo URLs) is already
    // downloaded, and how large that is. Urls not yet fetched are simply not
    // counted, rather than triggering a download.
    DiskUsage diskUsage(const QStringList &urls) const;

    // Larger copies of the same iNaturalist photo, biggest first: "original"
    // (up to 2048 px), "large" (1024 px), then `url` itself (often "medium").
    static QStringList largerVariants(const QString &url);

    // Downloads the largest copy of `url`'s photo there is (see
    // largerVariants()) and keeps it, as downloaded, beside the thumbnails;
    // `done` gets its file path, or an error. Already downloaded: at once.
    using LargeDone = std::function<void(const QString &path, const QString &error)>;
    void fetchLarge(const QString &url, LargeDone done);

signals:
    void ready(const QString &url);

private:
    void pump();
    void startDownload(const QString &url);
    void enqueue(const QString &url, Urgency urgency);
    void onFinished(const QString &url, QNetworkReply *reply);
    QString diskPath(const QString &url) const;
    QString largePath(const QString &url) const;
    void fetchVariant(const QString &url, QStringList variants, LargeDone done);

    QString m_cacheDir;
    QByteArray m_userAgent;
    QNetworkAccessManager *m_nam;

    QHash<QString, QPixmap> m_memory;   // url -> pixmap
    QSet<QString> m_pending;            // url in flight or queued
    struct Failure
    {
        qint64 at = 0;            // msecs since epoch
        bool permanent = false;   // a 4xx or not an image: asking again won't help
    };
    QHash<QString, Failure> m_failed;   // url whose download ended in failure
    QHash<QString, int> m_attempts;     // url -> downloads tried, while it's pending
    int m_retryBaseMs = 1500;
    QQueue<QString> m_waiting;          // url queued behind the concurrency limit
    int m_inFlight = 0;

    static constexpr int kMaxConcurrent = 4;
    static constexpr int kMaxAttempts = 3;
    static constexpr qint64 kFailureMemoryMs = 2 * 60 * 1000;   // then a new ask tries again
};

} // namespace pl::net
