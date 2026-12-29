#include "ui/NoticeDetailsDialog.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QGuiApplication>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

NoticeDetailsDialog::NoticeDetailsDialog(const QString &title, const QString &intro, const QStringList &lines,
                                         const QString &folder, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    resize(640, 400);
    auto *label = new QLabel(intro, this);
    label->setObjectName(QStringLiteral("dialogIntro"));
    label->setWordWrap(true);
    auto *list = new QPlainTextEdit(lines.join(QLatin1Char('\n')), this);
    list->setObjectName(QStringLiteral("noticeDetailsList"));
    list->setReadOnly(true);
    list->setLineWrapMode(QPlainTextEdit::NoWrap);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *copy = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
    copy->setAutoDefault(false);
    const QString text = lines.join(QLatin1Char('\n'));
    connect(copy, &QPushButton::clicked, this, [text] { QGuiApplication::clipboard()->setText(text); });
    if (!folder.isEmpty() && QDir(folder).exists()) {
        QPushButton *open = buttons->addButton(tr("Open Folder"), QDialogButtonBox::ActionRole);
        open->setAutoDefault(false);
        connect(open, &QPushButton::clicked, this, [folder] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder)); });
    }
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(label);
    layout->addWidget(list, 1);
    layout->addWidget(buttons);
}

} // namespace pl
