#include "ui/LearnedNamesPage.h"

#include "db/Database.h"
#include "ui/ConfirmDialog.h"
#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVBoxLayout>

namespace pl {

LearnedNamesPage::LearnedNamesPage(Database &db, QWidget *parent)
    : QWidget(parent), m_db(db)
{
    setObjectName(QStringLiteral("learnedNamesPage"));
    auto *intro = dialogIntro(tr("The corrections PhotoLife has learned in Review: what a word in your file names "
                                 "means, or that it isn't a taxon. Forgetting one puts the photos it decided back "
                                 "in the review queue on the next Match Library."),
                              this);
    m_summary = dialogSummary(this);
    m_summary->setObjectName(QStringLiteral("learnedNamesSummary"));

    m_filter = new QLineEdit(this);
    m_filter->setObjectName(QStringLiteral("learnedNamesFilter"));
    m_filter->setPlaceholderText(tr("Filter by name or taxon"));
    m_filter->setClearButtonEnabled(true);
    connect(m_filter, &QLineEdit::textChanged, this, &LearnedNamesPage::applyFilter);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("learnedNamesList"));
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setUniformItemSizes(true);
    m_list->setMinimumHeight(260);
    useRows(m_list);
    connect(m_list, &QListWidget::itemSelectionChanged, this, &LearnedNamesPage::updateButtons);

    m_forget = new QPushButton(tr("Forget Selected\u2026"), this);
    m_forget->setObjectName(QStringLiteral("learnedNamesForget"));
    m_forget->setAutoDefault(false);
    connect(m_forget, &QPushButton::clicked, this, &LearnedNamesPage::forgetSelected);
    m_message = new DialogMessage(this);
    m_message->setObjectName(QStringLiteral("learnedNamesMessage"));

    auto *foot = new QHBoxLayout;
    foot->addWidget(m_message, 10);
    foot->addStretch(1);   // the button its own size while there's no message
    foot->addWidget(m_forget, 0, Qt::AlignTop);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(m_summary);
    layout->addWidget(m_filter);
    layout->addWidget(m_list, 1);
    layout->addLayout(foot);
    reload();
}

int LearnedNamesPage::count() const
{
    return m_list->count();
}

void LearnedNamesPage::reload()
{
    m_list->clear();
    if (m_db.isOpen()) {
        QSqlQuery q(QSqlDatabase::database(m_db.connectionName(), false));
        q.exec(QStringLiteral("SELECT na.id, na.raw_text, t.name, t.common_name, na.scope, na.not_a_taxon "
                              "FROM name_alias na LEFT JOIN taxon t ON t.id = na.taxon_id "
                              "ORDER BY lower(na.raw_text), na.raw_text"));
        while (q.next()) {
            const bool notTaxon = q.value(5).toInt() != 0;
            const QString taxon = q.value(2).toString();
            const QString common = q.value(3).toString();
            auto *item = new QListWidgetItem(q.value(1).toString(), m_list);
            item->setData(Qt::UserRole, q.value(0).toInt());   // the alias's id
            item->setData(RowDelegate::DetailRole,
                          notTaxon ? tr("not a taxon: a place or a sorting word")
                          : common.isEmpty() || common == taxon
                              ? tr("means %1").arg(taxon)
                              : tr("means %1 \u00B7 %2").arg(taxon, common));
            const bool everywhere = q.value(4).toString() == QLatin1String("global");
            item->setData(RowDelegate::ChipsRole,
                          QStringList{(notTaxon ? tr("not a taxon") + QStringLiteral("|muted")
                                                : tr("name") + QStringLiteral("|accent")),
                                      (everywhere ? tr("everywhere") : tr("one folder")) + QStringLiteral("|muted")});
            // What the filter looks in.
            item->setData(Qt::UserRole + 1, QStringList{item->text(), taxon, common}.join(QLatin1Char('\n')));
        }
    }
    applyFilter();
}

void LearnedNamesPage::applyFilter()
{
    const QString words = m_filter->text().trimmed();
    int shown = 0;
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem *item = m_list->item(i);
        const bool match = words.isEmpty() || item->data(Qt::UserRole + 1).toString().contains(words, Qt::CaseInsensitive);
        item->setHidden(!match);
        shown += match ? 1 : 0;
    }
    if (m_list->count() == 0)
        m_summary->setText(tr("Nothing learned yet: corrections you make in Review show here."));
    else if (words.isEmpty())
        m_summary->setText(tr("%n learned name(s)", nullptr, m_list->count()));
    else
        m_summary->setText(tr("%1 of %n learned name(s)", nullptr, m_list->count()).arg(shown));
    updateButtons();
}

void LearnedNamesPage::updateButtons()
{
    int selected = 0;
    for (QListWidgetItem *item : m_list->selectedItems())
        selected += item->isHidden() ? 0 : 1;
    m_forget->setEnabled(selected > 0);
    m_forget->setToolTip(selected > 0 ? QString() : tr("Select the names to forget first."));
}

void LearnedNamesPage::forgetSelected()
{
    QList<QListWidgetItem *> items;
    for (QListWidgetItem *item : m_list->selectedItems())
        if (!item->isHidden())
            items << item;
    if (items.isEmpty())
        return;
    if (m_canEdit && !m_canEdit())
        return;
    QStringList names;
    for (const QListWidgetItem *item : std::as_const(items))
        names << QStringLiteral("%1  (%2)").arg(item->text(), item->data(RowDelegate::DetailRole).toString());
    Confirm c;
    c.title = tr("Forget Learned Names");
    c.text = tr("Forget %n learned name(s)?", nullptr, int(items.size()));
    c.detail = tr("The photos they decided go back in the review queue on the next Match Library.");
    c.items = names;
    c.accept = tr("Forget");
    c.risky = true;
    if (!ConfirmDialog::ask(this, c))
        return;
    QSqlDatabase db = QSqlDatabase::database(m_db.connectionName(), false);
    int forgotten = 0;
    for (const QListWidgetItem *item : std::as_const(items)) {
        QSqlQuery del(db);
        del.prepare(QStringLiteral("DELETE FROM name_alias WHERE id = ?"));
        del.addBindValue(item->data(Qt::UserRole).toInt());
        if (del.exec() && del.numRowsAffected() > 0)
            ++forgotten;
    }
    reload();
    if (forgotten > 0) {
        m_message->show(tr("Forgot %n name(s). They're looked at again on the next Match Library.", nullptr, forgotten),
                        QStringLiteral("ok"));
        emit aliasesChanged();
    } else {
        m_message->show(tr("Couldn't forget them: %1").arg(db.lastError().text()), QStringLiteral("error"));
    }
}

} // namespace pl
