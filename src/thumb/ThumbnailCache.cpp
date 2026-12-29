#include "thumb/ThumbnailCache.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QtConcurrent>

namespace pl::thumb {
namespace {

QString memKey(const QString &contentHash, int px)
{
    return QString::number(px) + QLatin1Char(':') + contentHash;
}

// Key we can still use when a rendition has no content hash yet: the source path.
QString effectiveKey(const QString &contentHash, const QString &sourcePath)
{
    if (!contentHash.isEmpty())
        return contentHash;
    return QString::fromLatin1(
        QCryptographicHash::hash(sourcePath.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QImage scaleToLongestEdge(QImage image, int longestEdge)
{
    if (image.isNull())
        return image;
    if (image.width() <= longestEdge && image.height() <= longestEdge)
        return image;
    return image.scaled(longestEdge, longestEdge, Qt::KeepAspectRatio,
                        Qt::SmoothTransformation);
}

} // namespace

QString ThumbnailCache::keyFor(const QString &contentHash, const QString &sourcePath)
{
    return effectiveKey(contentHash, sourcePath);
}

ThumbnailCache::ThumbnailCache(QString cacheDir, QObject *parent)
    : QObject(parent), m_cacheDir(std::move(cacheDir))
{
    QDir().mkpath(m_cacheDir);
}

ThumbnailCache::~ThumbnailCache()
{
    m_pool.clear();         // what hasn't started isn't wanted now
    m_pool.waitForDone();   // and what has can't call back once this is gone
}

void ThumbnailCache::setRawLoader(SourceLoader loader)
{
    m_rawLoader = std::move(loader);
    m_failed.clear();   // RAWs may load now
}

QString ThumbnailCache::diskPathFor(const QString &cacheDir, const QString &contentHash,
                                   int longestEdge)
{
    const QString shard = contentHash.left(2);
    return QDir(cacheDir)
        .filePath(QString::number(longestEdge) + QLatin1Char('/') + shard + QLatin1Char('/')
                  + contentHash + QStringLiteral(".jpg"));
}

QString ThumbnailCache::diskPath(const QString &contentHash, int longestEdge) const
{
    return diskPathFor(m_cacheDir, contentHash, longestEdge);
}

QImage ThumbnailCache::render(const QString &path, int longestEdge, const SourceLoader &rawLoader)
{
    QImage image;

    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (reader.canRead()) {
        const QSize full = reader.size();
        if (full.isValid() && (full.width() > longestEdge || full.height() > longestEdge)) {
            QSize target = full;
            target.scale(longestEdge, longestEdge, Qt::KeepAspectRatio);
            reader.setScaledSize(target);
        }
        image = reader.read();
    }
    if (image.isNull() && rawLoader)
        image = rawLoader(path, longestEdge);

    return scaleToLongestEdge(std::move(image), longestEdge);
}

bool ThumbnailCache::isCached(const QString &contentHash, int longestEdge) const
{
    if (contentHash.isEmpty())
        return false;
    if (m_memory.contains(memKey(contentHash, longestEdge)))
        return true;
    return QFileInfo::exists(diskPath(contentHash, longestEdge));
}

QPixmap ThumbnailCache::thumbnail(const QString &contentHash, const QString &sourcePath,
                                  int longestEdge)
{
    const QString key = effectiveKey(contentHash, sourcePath);
    const QString mkey = memKey(key, longestEdge);

    if (const auto it = m_memory.constFind(mkey); it != m_memory.constEnd())
        return *it;

    const QString disk = diskPath(key, longestEdge);
    if (QFileInfo::exists(disk)) {
        QPixmap pm;
        if (pm.load(disk)) {
            m_memory.insert(mkey, pm);
            return pm;
        }
    }

    if (const auto failed = m_failed.constFind(mkey); failed != m_failed.constEnd()) {
        if (*failed == QFileInfo(sourcePath).lastModified())
            return {};   // it failed, and the file hasn't changed since
        m_failed.erase(failed);
    }
    schedule(key, sourcePath, longestEdge);
    return {};
}

void ThumbnailCache::schedule(const QString &key, const QString &sourcePath, int longestEdge)
{
    const QString mkey = memKey(key, longestEdge);
    if (m_pending.contains(mkey))
        return;
    m_pending.insert(mkey);

    SourceLoader rawLoader = m_rawLoader;
    auto *watcherCtx = this;

    (void)QtConcurrent::run(&m_pool, [watcherCtx, key, mkey, sourcePath, longestEdge, rawLoader] {
        const QImage image = render(sourcePath, longestEdge, rawLoader);

        QMetaObject::invokeMethod(
            watcherCtx,
            [watcherCtx, mkey, key, sourcePath, longestEdge, image] {
                watcherCtx->onGenerated(mkey, key, sourcePath, longestEdge, image);
            },
            Qt::QueuedConnection);
    });
}

void ThumbnailCache::onGenerated(const QString &mkey, const QString &contentHash, const QString &sourcePath,
                                 int longestEdge, const QImage &image)
{
    m_pending.remove(mkey);

    if (image.isNull()) {
        m_failed.insert(mkey, QFileInfo(sourcePath).lastModified());
    } else {
        const QString disk = diskPath(contentHash, longestEdge);
        QDir().mkpath(QFileInfo(disk).absolutePath());
        image.save(disk, "JPG", 85);
        m_memory.insert(mkey, QPixmap::fromImage(image));
    }

    emit ready(contentHash, longestEdge);
}

} // namespace pl::thumb
