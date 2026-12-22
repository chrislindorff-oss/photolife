#include "organise/CardImporter.h"

#include "scan/Exif.h"
#include "scan/FileScanner.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStorageInfo>

#include <algorithm>

namespace pl::organise {
namespace {

bool isPhoto(const QString &suffix)
{
    return scan::FileScanner::rawExtensions().contains(suffix) || scan::FileScanner::imageExtensions().contains(suffix);
}

bool isSidecar(const QString &suffix)
{
    return suffix == QLatin1String("xmp");
}

// A shot as the log knows it: its name, size and date on the card.
QString logKey(const QString &fileName, qint64 size, const QDateTime &modified)
{
    return QStringLiteral("%1|%2|%3").arg(fileName).arg(size).arg(modified.toSecsSinceEpoch());
}

QString logPath(const QString &destination)
{
    return QDir(destination).filePath(QLatin1String(CardImporter::kLogFile));
}

QJsonObject readLog(const QString &destination)
{
    QFile file(logPath(destination));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

QByteArray sha256(const QString &path, bool *ok)
{
    QFile file(path);
    *ok = file.open(QIODevice::ReadOnly);
    if (!*ok)
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    *ok = hash.addData(&file);
    return hash.result();
}

// Copies `from` to `part`, reading the card once, and checks what landed
// on the disk against it; `hash` gets the SHA-256. The copy keeps the
// original's date. On failure `part` is gone.
bool verifiedCopy(const QString &from, const QString &part, QByteArray *hashOut, QString *why)
{
    QFile::remove(part);   // a leftover from an import that was stopped
    QFile in(from);
    if (!in.open(QIODevice::ReadOnly)) {
        *why = QStringLiteral("couldn't be read from the card (%1)").arg(in.errorString());
        return false;
    }
    QFile out(part);
    if (!out.open(QIODevice::WriteOnly)) {
        *why = QStringLiteral("couldn't be written (%1)").arg(out.errorString());
        return false;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer;
    while (!(buffer = in.read(4 * 1024 * 1024)).isEmpty()) {
        hash.addData(buffer);
        if (out.write(buffer) != buffer.size()) {
            *why = QStringLiteral("couldn't be written (%1)").arg(out.errorString());
            out.close();
            QFile::remove(part);
            return false;
        }
    }
    const bool readError = in.error() != QFileDevice::NoError;
    const QDateTime modified = QFileInfo(from).lastModified();
    if (!out.flush() || readError) {
        *why = readError ? QStringLiteral("the card stopped being readable part-way (%1)").arg(in.errorString())
                         : QStringLiteral("couldn't be written (%1)").arg(out.errorString());
        out.close();
        QFile::remove(part);
        return false;
    }
    out.setFileTime(modified, QFileDevice::FileModificationTime);
    out.close();
    // Read back what landed on the disk, not what was meant to.
    bool ok = false;
    *hashOut = hash.result();
    if (sha256(part, &ok) != *hashOut || !ok) {
        *why = QStringLiteral("the copy didn't match the original, so it was discarded");
        QFile::remove(part);
        return false;
    }
    return true;
}

// "DSC_1234" for DSC_1234.NEF, DSC_1234.xmp and DSC_1234.NEF.xmp alike.
QString stemOf(const QString &fileName)
{
    return fileName.section(QLatin1Char('.'), 0, 0);
}

} // namespace

QString CardImporter::folderName(const QDate &day, const QString &name)
{
    QString n = name.simplified();
    // Nothing a file system would refuse.
    static const QString bad = QStringLiteral("/\\:*?\"<>|");
    for (QChar &c : n) {
        if (bad.contains(c) || c.unicode() < 32)
            c = QLatin1Char('-');
    }
    const QString date = day.isValid() ? day.toString(Qt::ISODate) : QStringLiteral("Undated");
    return n.isEmpty() ? date : date + QLatin1Char(' ') + n;
}

QList<CardImporter::Source> CardImporter::survey(const QString &root, const QString &destination,
                                                 const std::atomic<bool> *cancel)
{
    QList<Source> all;
    const QDir base(root);
    QDirIterator it(root, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (cancel && *cancel)
            return {};
        it.next();
        const QFileInfo info = it.fileInfo();
        const QString suffix = info.suffix().toLower();
        if (info.fileName().startsWith(QLatin1Char('.')) || (!isPhoto(suffix) && !isSidecar(suffix)))
            continue;
        Source s;
        s.path = info.absoluteFilePath();
        s.relative = base.relativeFilePath(s.path);
        s.size = info.size();
        s.modified = info.lastModified();
        // The camera stamps each file with its clock when it's taken: the
        // day to go by until the copy's EXIF says (import()).
        s.taken = s.modified.date();
        all << s;
    }
    markImported(all, destination);
    std::sort(all.begin(), all.end(), [](const Source &a, const Source &b) {
        return a.taken != b.taken ? a.taken < b.taken : a.relative < b.relative;
    });
    return all;
}

void CardImporter::markImported(QList<Source> &files, const QString &destination)
{
    const QJsonObject imported = readLog(destination).value(QStringLiteral("imported")).toObject();
    for (Source &s : files)
        s.alreadyImported = imported.contains(logKey(QFileInfo(s.path).fileName(), s.size, s.modified));
}

CardImporter::Result CardImporter::import(const QList<Source> &files, const QString &destination,
                                          const QString &nameForFolders, bool again,
                                          const std::function<void(int, int)> &progress,
                                          const std::atomic<bool> *cancel)
{
    Result out;
    QList<const Source *> todo;
    for (const Source &s : files) {
        if (s.alreadyImported && !again)
            ++out.skipped;
        else
            todo << &s;
    }
    QJsonObject root = readLog(destination);
    QJsonObject imported = root.value(QStringLiteral("imported")).toObject();
    auto saveLog = [&] {
        root.insert(QStringLiteral("version"), 1);
        root.insert(QStringLiteral("imported"), imported);
        QSaveFile log(logPath(destination));
        if (log.open(QIODevice::WriteOnly)) {
            log.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
            log.commit();
        }
    };
    if (!QDir().mkpath(destination)) {
        out.failures << QStringLiteral("%1: the folder couldn't be made").arg(destination);
        return out;
    }
    // Photos first, so each sidecar knows where its photo went.
    std::stable_partition(todo.begin(), todo.end(),
                          [](const Source *s) { return !isSidecar(QFileInfo(s->path).suffix().toLower()); });
    struct Placed
    {
        QString folder;
        QString stem;   // as named there: "DSC_1234", or "DSC_1234-2" when that was taken
    };
    QHash<QString, Placed> placed;   // card folder + stem -> where its photo went
    QElapsedTimer clock;
    clock.start();
    const int total = int(todo.size());
    for (int i = 0; i < total; ++i) {
        if (cancel && *cancel) {
            out.cancelled = true;
            break;
        }
        const Source &s = *todo.at(i);
        const QFileInfo info(s.path);
        const QString suffix = info.suffix().toLower();
        const bool sidecar = isSidecar(suffix);
        const QString stem = stemOf(info.fileName());
        const QString stemKey = info.absolutePath() + QLatin1Char('/') + stem;
        auto fail = [&](const QString &why) {
            out.failures << QStringLiteral("%1: %2").arg(s.relative, why);
            if (progress)
                progress(i + 1, total);
        };

        // Off the card, once: beside the day folders, so filing it is a rename.
        const QString part = QDir(destination).filePath(info.fileName() + QStringLiteral(".photolife-part"));
        QByteArray hash;
        QString why;
        if (!verifiedCopy(s.path, part, &hash, &why)) {
            fail(why);
            continue;
        }

        // Its day: a photo's from the copy's EXIF (read from the disk, not
        // the card), else the file's; a sidecar goes with its photo.
        QString folder;
        QString name = info.fileName();
        if (sidecar && placed.contains(stemKey)) {
            const Placed &photo = placed.value(stemKey);
            folder = photo.folder;
            name = photo.stem + info.fileName().mid(stem.size());
        } else {
            QDate day = s.taken;
            if (!sidecar) {
                const QDateTime taken = scan::readTakenCheaply(part, suffix);
                if (taken.isValid())
                    day = taken.date();
            }
            folder = QDir(destination).filePath(folderName(day, nameForFolders));
        }
        if (!out.folders.contains(folder)) {
            const bool made = !QFileInfo::exists(folder);
            if (!QDir().mkpath(folder)) {
                QFile::remove(part);
                fail(QStringLiteral("the folder %1 couldn't be made").arg(folder));
                continue;
            }
            // A day folder made here isn't catalogued until it's organised
            // (scan::FileScanner skips it). One that was there already may be
            // catalogued, so it's left as it is.
            if (made) {
                QFile marker(QDir(folder).filePath(QLatin1String(scan::FileScanner::kAwaitingOrganiseMarker)));
                if (marker.open(QIODevice::WriteOnly))
                    marker.write("Imported from a card by PhotoLife: catalogued once it's organised.\n");
            }
            out.folders << folder;
        }

        // A name already taken in the folder: the same photo (left), or another (a new name).
        QString target = QDir(folder).filePath(name);
        bool identical = false;
        for (int n = 2; QFileInfo::exists(target); ++n) {
            if (QFileInfo(target).size() == s.size) {
                bool ok = false;
                if (sha256(target, &ok) == hash && ok) {
                    identical = true;
                    break;
                }
            }
            target = QDir(folder).filePath(QStringLiteral("%1-%2%3")
                                               .arg(stemOf(name))
                                               .arg(n)
                                               .arg(name.mid(stemOf(name).size())));
        }
        if (identical) {
            QFile::remove(part);
            ++out.skipped;
        } else if (QFile::rename(part, target)) {
            ++out.copied;
            out.bytesCopied += s.size;
        } else {
            QFile::remove(part);
            fail(QStringLiteral("couldn't be given its name"));
            continue;
        }
        if (!sidecar)
            placed.insert(stemKey, Placed{folder, stemOf(QFileInfo(target).fileName())});
        imported.insert(logKey(info.fileName(), s.size, s.modified),
                        QJsonObject{{QStringLiteral("to"), QDir(destination).relativeFilePath(target)},
                                    {QStringLiteral("on"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}});
        if ((i + 1) % 50 == 0)
            saveLog();   // a card pulled out part-way still knows what came off it
        if (progress)
            progress(i + 1, total);
    }
    const double seconds = std::max(0.001, clock.elapsed() / 1000.0);
    qInfo("Import from Card: %d copied, %d skipped, %d failed; %.1f MB in %.1f s (%.1f MB/s)", out.copied,
          out.skipped, int(out.failures.size()), out.bytesCopied / 1e6, seconds, out.bytesCopied / 1e6 / seconds);
    saveLog();
    std::sort(out.folders.begin(), out.folders.end());
    return out;
}

bool CardImporter::looksLikeCard(const QString &path)
{
    return QDir(path).exists(QStringLiteral("DCIM"));
}

QStringList CardImporter::cardsMounted()
{
    QStringList out;
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes()) {
        if (!volume.isValid() || !volume.isReady() || volume.isRoot())
            continue;
        if (looksLikeCard(volume.rootPath()))
            out << volume.rootPath();
    }
    return out;
}

} // namespace pl::organise
