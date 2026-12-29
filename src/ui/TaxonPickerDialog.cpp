#include "ui/TaxonPickerDialog.h"

#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QVBoxLayout>

namespace pl {

TaxonPickerDialog::TaxonPickerDialog(QString connectionName, QWidget *parent)
    : QDialog(parent), m_finder(std::move(connectionName))
{
    setWindowTitle(tr("Choose a Taxon"));
    setObjectName(QStringLiteral("taxonPickerDialog"));
    resize(460, 500);

    auto *intro = dialogIntro(tr("Search the taxa PhotoLife knows by scientific or common name."), this);
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("taxonPickerSearch"));
    m_search->setPlaceholderText(tr("Search for a taxon…"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textEdited, this, &TaxonPickerDialog::runSearch);

    m_candidates = new QListWidget(this);
    m_candidates->setObjectName(QStringLiteral("taxonPickerList"));
    m_candidates->setUniformItemSizes(true);
    useRows(m_candidates);
    connect(m_candidates, &QListWidget::itemDoubleClicked, this, &QDialog::accept);

    m_message = new DialogMessage(this);
    m_message->setObjectName(QStringLiteral("taxonPickerMessage"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_choose = buttons->button(QDialogButtonBox::Ok);
    m_choose->setText(tr("Choose"));
    m_choose->setEnabled(false);
    connect(m_candidates, &QListWidget::currentRowChanged, this, [this](int row) { m_choose->setEnabled(row >= 0); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(m_search);
    layout->addWidget(m_candidates, 1);
    layout->addWidget(m_message);
    layout->addWidget(buttons);
    m_message->show(tr("Type at least three letters."));

    m_search->setFocus();
}

qint64 TaxonPickerDialog::chosenTaxonInatId() const
{
    const QListWidgetItem *item = m_candidates->currentItem();
    return item ? item->data(Qt::UserRole).toLongLong() : 0;
}

void TaxonPickerDialog::runSearch(const QString &text)
{
    if (text.trimmed().size() < 3) {
        m_candidates->clear();
        m_message->show(tr("Type at least three letters."));
        return;
    }
    const QList<pl::match::TaxonCandidate> found = m_finder.search(text);
    populateCandidates(found);
    if (found.isEmpty())
        m_message->show(tr("No taxon matched \u201c%1\u201d. Try another spelling, or the scientific name.")
                            .arg(text.trimmed()),
                        QStringLiteral("warn"));
    else
        m_message->clear();
}

void TaxonPickerDialog::populateCandidates(const QList<pl::match::TaxonCandidate> &candidates)
{
    m_candidates->clear();
    for (const auto &c : candidates) {
        auto *item = new QListWidgetItem(c.name, m_candidates);
        if (!c.commonName.isEmpty() && c.commonName != c.name)
            item->setData(RowDelegate::DetailRole, c.commonName);
        item->setData(RowDelegate::ChipsRole, QStringList{c.rank + QStringLiteral("|muted")});
        item->setData(Qt::UserRole, c.inatId);
    }
    if (m_candidates->count() > 0)
        m_candidates->setCurrentRow(0);
}

} // namespace pl
