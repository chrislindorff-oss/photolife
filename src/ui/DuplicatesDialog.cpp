#include "ui/DuplicatesDialog.h"

#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSet>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

DuplicatesDialog::DuplicatesDialog(const QList<catalogue::DuplicateGroup> &groups, int stale, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Duplicate Photos"));
    setObjectName(QStringLiteral("duplicatesDialog"));
    const QLocale locale;
    qint64 spare = 0;
    int copies = 0;
    for (const auto &g : groups) {
        spare += g.spareBytes();
        copies += int(g.paths.size()) - 1;
    }

    auto *intro = dialogIntro(tr("Files with an identical copy somewhere else in the library, the most space "
                                 "first. PhotoLife never deletes photos: show a copy in the file manager and "
                                 "delete it there, and Rescan Library catches up. A RAW and its JPEG are "
                                 "different files and never appear here."),
                              this);
    auto *summary = dialogSummary(this);
    summary->setObjectName(QStringLiteral("duplicatesSummary"));
    summary->setText(groups.isEmpty()
                         ? tr("No duplicates: every file in the library is the only one of its kind.")
                         : tr("%n file(s) have a copy elsewhere: %1 spare copies, %2 to free by keeping one "
                              "of each.",
                              nullptr, int(groups.size()))
                               .arg(copies)
                               .arg(locale.formattedDataSize(spare)));
    auto *message = new DialogMessage(this);
    if (stale > 0)
        message->show(tr("%n more file(s) the catalogue lists aren't on disk any more (renamed or deleted outside "
                         "PhotoLife), so they're left out. Library \u2192 Remove Photos With Missing Files\u2026 "
                         "tidies the catalogue.",
                         nullptr, stale),
                      QStringLiteral("warn"));

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("duplicateGroups"));
    m_tree->setColumnCount(1);
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(true);
    m_tree->setUniformRowHeights(true);
    useRows(m_tree);
    for (const auto &g : groups) {
        auto *top = new QTreeWidgetItem(m_tree);
        top->setText(0, QFileInfo(g.paths.first()).fileName());
        top->setData(0, RowDelegate::ChipsRole,
                     QStringList{tr("%n copies", nullptr, int(g.paths.size())) + QStringLiteral("|accent"),
                                 locale.formattedDataSize(g.size) + QStringLiteral("|muted")});
        QStringList folders;
        QSet<QString> seen;
        for (const QString &path : g.paths) {
            const QString folder = QDir::toNativeSeparators(QFileInfo(path).absolutePath());
            if (!seen.contains(folder)) {
                seen.insert(folder);
                folders << folder;
            }
        }
        top->setData(0, RowDelegate::DetailRole, folders.join(QStringLiteral("  \u00B7  ")));
        top->setData(0, RowDelegate::CountRole,
                     tr("%1 spare").arg(locale.formattedDataSize(g.spareBytes())));
        for (const QString &path : g.paths) {
            auto *child = new QTreeWidgetItem(top);
            child->setText(0, QFileInfo(path).fileName());
            child->setData(0, RowDelegate::DetailRole, QDir::toNativeSeparators(QFileInfo(path).absolutePath()));
            child->setData(0, Qt::UserRole, path);
            child->setToolTip(0, QDir::toNativeSeparators(path));
        }
    }
    if (groups.size() <= 20)
        m_tree->expandAll();
    m_tree->setVisible(!groups.isEmpty());
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *, int) { showSelected(); });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *show = buttons->addButton(tr("Show in File Manager"), QDialogButtonBox::ActionRole);
    show->setObjectName(QStringLiteral("duplicatesShow"));
    show->setEnabled(false);
    show->setToolTip(tr("Choose one of the copies to show its folder."));
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [show](QTreeWidgetItem *item) {
        show->setEnabled(item && !item->data(0, Qt::UserRole).toString().isEmpty());
    });
    connect(show, &QPushButton::clicked, this, &DuplicatesDialog::showSelected);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(summary);
    layout->addWidget(message);
    layout->addWidget(m_tree, 1);
    if (groups.isEmpty())
        layout->addStretch(1);
    layout->addWidget(buttons);
    resize(groups.isEmpty() ? QSize(560, 220) : QSize(860, 600));
}

void DuplicatesDialog::showSelected()
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    const QString path = item ? item->data(0, Qt::UserRole).toString() : QString();
    if (!path.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}

} // namespace pl
