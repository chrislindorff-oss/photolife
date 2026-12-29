#include "ui/TaxonConfirmDialog.h"

#include "net/INatClient.h"
#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

TaxonConfirmDialog::TaxonConfirmDialog(pl::net::INatClient &inat, const QString &initialQuery,
                                       const QString &initialRank, QWidget *parent,
                                       const QString &title)
    : QDialog(parent), m_inat(inat)
{
    setWindowTitle(title.isEmpty() ? tr("Confirm Root Taxon") : title);
    setModal(true);
    setObjectName(QStringLiteral("taxonConfirmDialog"));
    resize(500, 520);
    auto *intro = dialogIntro(tr("The iNaturalist taxa that match: choose the one you mean. Nothing is downloaded "
                                 "until you do."),
                              this);

    m_query = new QLineEdit(initialQuery, this);
    m_query->setObjectName(QStringLiteral("taxonConfirmQuery"));
    m_query->setPlaceholderText(tr("Search iNaturalist taxa\u2026"));
    m_query->setClearButtonEnabled(true);
    connect(m_query, &QLineEdit::returnPressed, this, &TaxonConfirmDialog::runSearch);

    m_rank = new QComboBox(this);
    m_rank->addItem(tr("(any rank)"), QString());
    for (const QString &rank : {QStringLiteral("kingdom"), QStringLiteral("phylum"),
                                QStringLiteral("class"), QStringLiteral("order"),
                                QStringLiteral("family"), QStringLiteral("subfamily"),
                                QStringLiteral("tribe"), QStringLiteral("genus"),
                                QStringLiteral("species")}) {
        m_rank->addItem(rank, rank);
    }
    const int rankIndex = m_rank->findData(initialRank);
    m_rank->setCurrentIndex(rankIndex >= 0 ? rankIndex : 0);
    connect(m_rank, &QComboBox::currentIndexChanged, this, &TaxonConfirmDialog::runSearch);

    auto *searchButton = new QPushButton(tr("Search"), this);
    connect(searchButton, &QPushButton::clicked, this, &TaxonConfirmDialog::runSearch);

    auto *searchRow = new QHBoxLayout;
    searchRow->addWidget(m_query, 1);
    searchRow->addWidget(m_rank);
    searchRow->addWidget(searchButton);

    m_status = new DialogMessage(this);
    m_status->setObjectName(QStringLiteral("taxonConfirmMessage"));

    m_candidates = new QListWidget(this);
    m_candidates->setObjectName(QStringLiteral("taxonConfirmList"));
    m_candidates->setUniformItemSizes(true);
    useRows(m_candidates);
    connect(m_candidates, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(m_candidates, &QListWidget::currentRowChanged, this, [this](int row) {
        m_buttons->button(QDialogButtonBox::Ok)->setEnabled(row >= 0);
    });

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    m_buttons->button(QDialogButtonBox::Ok)->setText(tr("Use This Taxon"));

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addLayout(searchRow);
    layout->addWidget(m_candidates, 1);
    layout->addWidget(m_status);
    layout->addWidget(m_buttons);

    runSearch();
}

std::optional<pl::taxonomy::Taxon> TaxonConfirmDialog::chosenTaxon() const
{
    const QListWidgetItem *item = m_candidates->currentItem();
    if (!item)
        return std::nullopt;
    return m_taxa.at(item->data(Qt::UserRole).toInt());
}

void TaxonConfirmDialog::setBusy(bool busy)
{
    m_query->setEnabled(!busy);
    m_rank->setEnabled(!busy);
    m_candidates->setEnabled(!busy);
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(!busy && m_candidates->currentRow() >= 0);
}

void TaxonConfirmDialog::runSearch()
{
    const QString query = m_query->text().trimmed();
    const QString rank = m_rank->currentData().toString();
    m_taxa.clear();
    m_candidates->clear();

    if (query.isEmpty()) {
        m_status->show(tr("Enter a taxon to search for."));
        return;
    }

    setBusy(true);
    m_status->show(tr("Searching for \u201c%1\u201d\u2026").arg(query));

    m_inat.searchTaxa(query, rank, [this, query](pl::net::Outcome<QList<pl::taxonomy::Taxon>> out) {
        setBusy(false);
        if (!out.ok()) {
            m_status->show(tr("Search failed: %1").arg(out.error), QStringLiteral("error"));
            populateCandidates({});
            return;
        }
        if (out.value.isEmpty())
            m_status->show(tr("No taxon matched \u201c%1\u201d. Try a different name or rank.").arg(query),
                           QStringLiteral("warn"));
        else
            m_status->show(tr("%n taxon/taxa matched \u201c%1\u201d.", nullptr, int(out.value.size())).arg(query));
        populateCandidates(out.value);
    });
}

void TaxonConfirmDialog::populateCandidates(const QList<pl::taxonomy::Taxon> &candidates)
{
    m_taxa = candidates;

    for (int i = 0; i < m_taxa.size(); ++i) {
        const pl::taxonomy::Taxon &t = m_taxa.at(i);
        auto *item = new QListWidgetItem(t.name, m_candidates);
        if (!t.commonName.isEmpty() && t.commonName != t.name)
            item->setData(RowDelegate::DetailRole, t.commonName);
        QStringList chips{t.rank + QStringLiteral("|muted")};
        if (!t.isActive)
            chips.prepend(tr("inactive") + QStringLiteral("|warn"));
        item->setData(RowDelegate::ChipsRole, chips);
        item->setData(Qt::UserRole, i);
    }

    if (!m_taxa.isEmpty()) {
        int defaultRow = 0;
        for (int i = 0; i < m_taxa.size(); ++i) {
            if (m_taxa.at(i).isActive) {
                defaultRow = i;
                break;
            }
        }
        m_candidates->setCurrentRow(defaultRow);
    }
}

} // namespace pl
