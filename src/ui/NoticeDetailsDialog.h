#pragma once

#include <QDialog>
#include <QStringList>

namespace pl {

// Every file or problem behind a notice's Details…: a plain list to read or
// copy, with Open Folder when they're all in one place.
class NoticeDetailsDialog : public QDialog
{
    Q_OBJECT

public:
    NoticeDetailsDialog(const QString &title, const QString &intro, const QStringList &lines,
                        const QString &folder = {}, QWidget *parent = nullptr);
};

} // namespace pl
