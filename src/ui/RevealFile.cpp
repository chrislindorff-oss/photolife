#include "ui/RevealFile.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QUrl>

namespace pl {

// Falls through a few common Linux file managers' own "select" flags before
// giving up and just opening the containing folder.
void revealInFileManager(const QString &path)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return;
#if defined(Q_OS_WIN)
    QProcess::startDetached(QStringLiteral("explorer.exe"),
                            {QStringLiteral("/select,"), QDir::toNativeSeparators(path)});
#elif defined(Q_OS_MACOS)
    QProcess::startDetached(QStringLiteral("open"), {QStringLiteral("-R"), path});
#else
    if (QProcess::startDetached(QStringLiteral("nautilus"), {QStringLiteral("--select"), path}))
        return;
    if (QProcess::startDetached(QStringLiteral("dolphin"), {QStringLiteral("--select"), path}))
        return;
    if (QProcess::startDetached(QStringLiteral("nemo"), {path}))
        return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

} // namespace pl
