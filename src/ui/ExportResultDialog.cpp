#include "ui/ExportResultDialog.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QGroupBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

namespace {

QPlainTextEdit *fileList(const QStringList &lines, QWidget *parent)
{
    auto *list = new QPlainTextEdit(lines.join(QLatin1Char('\n')), parent);
    list->setReadOnly(true);
    list->setLineWrapMode(QPlainTextEdit::NoWrap);
    list->setMinimumHeight(list->fontMetrics().height() * 4);
    return list;
}

QLabel *note(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsNote"));
    label->setWordWrap(true);
    return label;
}

} // namespace

bool ExportResultDialog::worthShowing(const collection::ExportSummary &summary)
{
    return !summary.ok() || summary.photosFailed > 0 || !summary.failures.isEmpty()
           || !summary.unexpectedFiles.isEmpty();
}

QString ExportResultDialog::counts(const collection::ExportSummary &s)
{
    QStringList parts;
    parts << tr("%n copied", nullptr, s.photosCopied);
    if (s.foldersCreated > 0)
        parts << tr("%n new folder(s)", nullptr, s.foldersCreated);
    if (s.photosSkippedExisting > 0)
        parts << tr("%n already there", nullptr, s.photosSkippedExisting);
    if (s.photosRenamedForCollision > 0)
        parts << tr("%n renamed to avoid a clash", nullptr, s.photosRenamedForCollision);
    if (s.photosFailed > 0)
        parts << tr("%n failed", nullptr, s.photosFailed);
    return parts.join(QStringLiteral(" \u00B7 "));
}

ExportResultDialog::ExportResultDialog(const collection::ExportSummary &s, QWidget *parent) : QDialog(parent)
{
    const bool stopped = !s.ok();
    setWindowTitle(stopped ? tr("Export Didn't Finish") : tr("Export Finished"));
    resize(640, 480);

    auto *headline = new QLabel(this);
    headline->setObjectName(QStringLiteral("dialogMessage"));
    headline->setWordWrap(true);
    QString tone;
    if (stopped) {
        headline->setText(tr("The export stopped: %1").arg(s.error));
        tone = QStringLiteral("error");
    } else if (s.photosFailed > 0 || !s.failures.isEmpty()) {
        headline->setText(tr("Exported, but %n photo(s) couldn't be copied.", nullptr,
                             std::max<int>(s.photosFailed, int(s.failures.size()))));
        tone = QStringLiteral("warn");
    } else {
        headline->setText(tr("Exported %n new photo(s).", nullptr, s.photosCopied));
        tone = QStringLiteral("ok");
    }
    headline->setProperty("tone", tone);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(headline);
    layout->addWidget(note(counts(s), this));
    if (stopped)
        layout->addWidget(note(tr("Exporting again later picks up where it left off: photos already there are "
                                  "skipped."),
                               this));

    if (!s.failures.isEmpty()) {
        auto *box = new QGroupBox(tr("Couldn't Be Copied (%1)").arg(s.failures.size()), this);
        box->setObjectName(QStringLiteral("exportFailures"));
        auto *v = new QVBoxLayout(box);
        v->addWidget(fileList(s.failures, box), 1);
        v->addWidget(note(tr("Everything else was exported. Exporting again later tries these again."), box));
        layout->addWidget(box, 1);
    }
    if (!s.unexpectedFiles.isEmpty()) {
        auto *box = new QGroupBox(tr("Not Part of This Export (%1)").arg(s.unexpectedFiles.size()), this);
        box->setObjectName(QStringLiteral("exportUnexpected"));
        auto *v = new QVBoxLayout(box);
        v->addWidget(fileList(s.unexpectedFiles, box), 1);
        v->addWidget(note(tr("Files in the collection that this export didn't write: photos moved to another taxon "
                             "or left out since the last export, or files added by hand. Nothing was deleted; "
                             "tidy them up yourself if they're no longer wanted."),
                          box));
        layout->addWidget(box, 1);
    }
    if (s.failures.isEmpty() && s.unexpectedFiles.isEmpty())
        layout->addStretch(1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    if (!s.collectionRoot.isEmpty() && QDir(s.collectionRoot).exists()) {
        QPushButton *open = buttons->addButton(tr("Open Folder"), QDialogButtonBox::ActionRole);
        open->setAutoDefault(false);
        const QString root = s.collectionRoot;
        connect(open, &QPushButton::clicked, this, [root] { QDesktopServices::openUrl(QUrl::fromLocalFile(root)); });
    }
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

} // namespace pl
