#include "ui/MissingPhotosDialog.h"

#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

MissingPhotosDialog::MissingPhotosDialog(const QList<scan::CatalogueMaintenance::MissingCapture> &missing,
                                         QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Remove Missing Photos"));
    setObjectName(QStringLiteral("missingPhotosDialog"));

    auto *intro = dialogIntro(tr("Catalogued photos whose file is no longer on your drive, usually left behind "
                                 "when a file was renamed or moved outside PhotoLife. Ticked ones are removed "
                                 "from PhotoLife's catalogue; no file is deleted from your drive."),
                              this);
    m_summary = dialogSummary(this);
    m_summary->setObjectName(QStringLiteral("missingSummary"));

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("missingList"));
    m_list->setUniformItemSizes(true);
    useRows(m_list);
    for (const auto &mc : missing) {
        QStringList names;
        for (const QString &path : mc.missingPaths)
            names << QFileInfo(path).fileName();
        if (names.isEmpty())
            names << mc.baseName;
        auto *item = new QListWidgetItem(names.join(QStringLiteral("  +  ")), m_list);
        item->setData(RowDelegate::DetailRole, QDir::toNativeSeparators(mc.folderPath));
        item->setData(RowDelegate::ChipsRole, QStringList{tr("missing") + QStringLiteral("|warn")});
        item->setToolTip(mc.missingPaths.isEmpty() ? QDir::toNativeSeparators(QDir(mc.folderPath).filePath(mc.baseName))
                                                   : QDir::toNativeSeparators(mc.missingPaths.join(QLatin1Char('\n'))));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setData(Qt::UserRole, mc.captureId);
    }
    connect(m_list, &QListWidget::itemChanged, this, &MissingPhotosDialog::update);

    auto *all = new QPushButton(tr("Tick All"), this);
    connect(all, &QPushButton::clicked, this, [this] { setAllTicked(true); });
    auto *none = new QPushButton(tr("Untick All"), this);
    connect(none, &QPushButton::clicked, this, [this] { setAllTicked(false); });

    auto *buttons = new QDialogButtonBox(this);
    m_remove = buttons->addButton(tr("Remove from PhotoLife"), QDialogButtonBox::AcceptRole);
    m_remove->setObjectName(QStringLiteral("missingRemove"));
    markRisky(m_remove);
    QPushButton *cancel = buttons->addButton(QDialogButtonBox::Cancel);
    for (QPushButton *b : {m_remove, cancel})
        b->setAutoDefault(false);
    markQuietDefault(cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *foot = new QHBoxLayout;
    foot->addWidget(all);
    foot->addWidget(none);
    foot->addStretch(1);
    foot->addWidget(buttons);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(m_summary);
    layout->addWidget(m_list, 1);
    layout->addLayout(foot);
    resize(720, 460);
    update();
}

QList<int> MissingPhotosDialog::ticked() const
{
    QList<int> ids;
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->checkState() == Qt::Checked)
            ids << m_list->item(i)->data(Qt::UserRole).toInt();
    }
    return ids;
}

void MissingPhotosDialog::setAllTicked(bool on)
{
    for (int i = 0; i < m_list->count(); ++i)
        m_list->item(i)->setCheckState(on ? Qt::Checked : Qt::Unchecked);
}

void MissingPhotosDialog::update()
{
    const int n = int(ticked().size());
    m_summary->setText(tr("%1 of %n photo(s) ticked", nullptr, m_list->count()).arg(n));
    m_remove->setEnabled(n > 0);
    m_remove->setText(tr("Remove %n from PhotoLife", nullptr, n));
}

} // namespace pl
