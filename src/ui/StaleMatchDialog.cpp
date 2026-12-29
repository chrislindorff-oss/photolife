#include "ui/StaleMatchDialog.h"

#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

StaleMatchDialog::StaleMatchDialog(const QList<match::StaleDecision> &stale, QWidget *parent)
    : QDialog(parent), m_stale(stale)
{
    setWindowTitle(tr("Renamed Photos"));
    setObjectName(QStringLiteral("staleMatchDialog"));
    resize(720, 460);

    auto *intro = dialogIntro(
        tr("Photos you identified yourself whose file name now points to a different taxon, usually because "
           "the file was renamed afterwards. Match Library never changes your own identifications on its own: "
           "ticked photos move to the taxon in their new name; unticked ones keep yours, and aren't asked about "
           "again unless renamed once more."),
        this);
    m_summary = dialogSummary(this);
    m_summary->setObjectName(QStringLiteral("staleSummary"));

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("staleList"));
    m_list->setUniformItemSizes(true);
    useRows(m_list);
    for (const match::StaleDecision &s : stale) {
        auto *item = new QListWidgetItem(s.baseName, m_list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setData(RowDelegate::DetailRole,
                      tr("You said %1  \u2192  the name now says %2").arg(s.decidedName, s.suggestedName));
        item->setData(RowDelegate::ChipsRole, QStringList{tr("renamed") + QStringLiteral("|warn")});
        item->setToolTip(s.baseName);
    }

    auto *checkAll = new QPushButton(tr("Tick All"), this);
    connect(checkAll, &QPushButton::clicked, this, [this] { setAllChecked(true); });
    auto *checkNone = new QPushButton(tr("Untick All"), this);
    connect(checkNone, &QPushButton::clicked, this, [this] { setAllChecked(false); });

    auto *buttons = new QDialogButtonBox(this);
    m_apply = buttons->addButton(tr("Use the New Names"), QDialogButtonBox::AcceptRole);
    m_apply->setObjectName(QStringLiteral("staleApply"));
    m_apply->setDefault(true);
    m_apply->setToolTip(tr("Ticked photos move to the taxon in their new name; unticked photos keep your "
                           "identification."));
    QPushButton *later = buttons->addButton(tr("Decide Later"), QDialogButtonBox::RejectRole);
    later->setToolTip(tr("Change nothing now: you're asked again after the next Match Library."));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QListWidget::itemChanged, this, &StaleMatchDialog::updateSummary);

    auto *foot = new QHBoxLayout;
    foot->addWidget(checkAll);
    foot->addWidget(checkNone);
    foot->addStretch(1);
    foot->addWidget(buttons);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(m_summary);
    layout->addWidget(m_list, 1);
    layout->addLayout(foot);
    updateSummary();
}

void StaleMatchDialog::updateSummary()
{
    const int ticked = int(toReassociate().size());
    m_summary->setText(tr("%1 of %n photo(s) ticked to use the new name", nullptr, int(m_stale.size()))
                           .arg(ticked));
    m_apply->setText(ticked == int(m_stale.size()) || ticked == 0
                         ? tr("Use the New Names")
                         : tr("Use the New Names for %n", nullptr, ticked));
}

void StaleMatchDialog::setAllChecked(bool checked)
{
    for (int i = 0; i < m_list->count(); ++i)
        m_list->item(i)->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
}

QList<match::StaleDecision> StaleMatchDialog::toReassociate() const
{
    QList<match::StaleDecision> out;
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->checkState() == Qt::Checked)
            out.append(m_stale.at(i));
    }
    return out;
}

QList<match::StaleDecision> StaleMatchDialog::toKeep() const
{
    QList<match::StaleDecision> out;
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->checkState() != Qt::Checked)
            out.append(m_stale.at(i));
    }
    return out;
}

} // namespace pl
