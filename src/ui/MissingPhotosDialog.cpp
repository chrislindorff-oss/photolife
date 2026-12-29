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
                                         QWidget *parent, Round round, const QString &searchedFolder)
    : QDialog(parent)
{
    setWindowTitle(tr("Missing Photos"));
    setObjectName(QStringLiteral("missingPhotosDialog"));

    const int n = int(missing.size());
    const QString where = QDir::toNativeSeparators(searchedFolder);
    QString introText;
    if (round == Round::First)
        introText = tr("These photos' files are no longer where PhotoLife has them, usually because they were "
                       "renamed or moved outside PhotoLife. Look for Them\u2026 searches a folder for the ticked "
                       "ones, by their content, and points PhotoLife at them again; they keep their species, best "
                       "shots and iNaturalist links. Remove drops the ticked ones from PhotoLife. Your files aren't "
                       "touched.");
    else if (n == 1)
        introText = tr("This one couldn't be found in %1: deleted, or changed since. Remove it from PhotoLife? "
                       "(Your files aren't touched.)")
                        .arg(where);
    else
        introText = tr("These %1 couldn't be found in %2: deleted, or changed since. Remove them from PhotoLife? "
                       "(Your files aren't touched.)")
                        .arg(n)
                        .arg(where);
    auto *intro = dialogIntro(introText, this);
    intro->setObjectName(QStringLiteral("missingIntro"));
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
    m_remove = buttons->addButton(tr("Remove from PhotoLife"), QDialogButtonBox::DestructiveRole);
    m_remove->setObjectName(QStringLiteral("missingRemove"));
    markRisky(m_remove);
    m_look = buttons->addButton(round == Round::First ? tr("Look for Them\u2026") : tr("Look Elsewhere\u2026"),
                                QDialogButtonBox::ActionRole);
    m_look->setObjectName(QStringLiteral("missingLook"));
    QPushButton *cancel = buttons->addButton(round == Round::First ? tr("Cancel")
                                             : n == 1               ? tr("Keep It")
                                                                    : tr("Keep Them"),
                                             QDialogButtonBox::RejectRole);
    cancel->setObjectName(QStringLiteral("missingCancel"));
    for (QPushButton *b : {m_remove, m_look, cancel})
        b->setAutoDefault(false);
    if (round == Round::First)
        m_look->setDefault(true);   // finding them comes before giving up on them
    else
        markQuietDefault(cancel);
    connect(m_remove, &QPushButton::clicked, this, [this] { finish(Choice::Remove); });
    connect(m_look, &QPushButton::clicked, this, [this] { finish(Choice::LookForThem); });
    connect(cancel, &QPushButton::clicked, this, [this] { finish(Choice::Cancel); });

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

void MissingPhotosDialog::finish(Choice choice)
{
    m_choice = choice;
    if (choice == Choice::Cancel)
        reject();
    else
        accept();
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
    m_look->setEnabled(n > 0);
    m_remove->setText(tr("Remove %n from PhotoLife", nullptr, n));
}

} // namespace pl
