#include "ui/SpeciesListDialog.h"

#include "ui/DialogParts.h"

#include <QDate>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

namespace {
enum Column { CommonColumn, NameColumn, PhotosColumn, ObservationsColumn, FirstColumn };
constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kSortRole = Qt::UserRole + 2;

// Numbers and dates sort by what they are, not how they're written.
class Item : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override
    {
        const int c = treeWidget() ? treeWidget()->sortColumn() : 0;
        const QVariant a = data(c, kSortRole), b = other.data(c, kSortRole);
        if (a.typeId() == QMetaType::Int && b.typeId() == QMetaType::Int)
            return a.toInt() < b.toInt();
        if (a.isValid() && b.isValid())
            return a.toString() < b.toString();
        return text(c).localeAwareCompare(other.text(c)) < 0;
    }
};
} // namespace

SpeciesListDialog::SpeciesListDialog(const QString &title, const QList<Row> &rows, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(title);
    setObjectName(QStringLiteral("speciesListDialog"));
    const bool withObservations = std::any_of(rows.cbegin(), rows.cend(), [](const Row &r) { return r.observations >= 0; });

    m_summary = dialogSummary(this);
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("Filter species…"));
    m_filter->setClearButtonEnabled(true);
    m_list = new QTreeWidget(this);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAlternatingRowColors(true);
    m_list->setHeaderLabels({tr("Common name"), tr("Scientific name"), tr("Library photos"), tr("iNat observations"),
                             tr("First photographed")});
    m_list->setColumnHidden(ObservationsColumn, !withObservations);
    // Species only on iNaturalist have no photos to count: more room for names.
    const bool withPhotos = std::any_of(rows.cbegin(), rows.cend(), [](const Row &r) { return r.photos > 0; });
    m_list->setColumnHidden(PhotosColumn, !withPhotos);
    m_list->setColumnHidden(FirstColumn, !withPhotos);
    const QLocale loc;
    for (const Row &r : rows) {
        auto *item = new Item(m_list);
        item->setData(CommonColumn, kIdRole, r.inatId);
        item->setText(CommonColumn, r.commonName.isEmpty() ? r.name : r.commonName);
        item->setText(NameColumn, r.name);
        QFont italic = item->font(NameColumn);
        italic.setItalic(true);
        item->setFont(NameColumn, italic);
        item->setText(PhotosColumn, r.photos > 0 ? loc.toString(r.photos) : QString());
        item->setData(PhotosColumn, kSortRole, r.photos);
        item->setText(ObservationsColumn, r.observations > 0 ? loc.toString(r.observations) : QString());
        item->setData(ObservationsColumn, kSortRole, std::max(0, r.observations));
        item->setText(FirstColumn, r.firstDay.isEmpty()
                                       ? QString()
                                       : loc.toString(QDate::fromString(r.firstDay, Qt::ISODate), QLocale::ShortFormat));
        item->setData(FirstColumn, kSortRole, r.firstDay);
        for (int c : {PhotosColumn, ObservationsColumn, FirstColumn})
            item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
    }
    m_list->setSortingEnabled(true);
    m_list->sortByColumn(CommonColumn, Qt::AscendingOrder);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(CommonColumn, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    for (int c : {PhotosColumn, ObservationsColumn, FirstColumn})
        m_list->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

    m_inTree = new QPushButton(tr("Show in Tree"), this);
    m_inTree->setToolTip(tr("Go to this species in the open reference tree"));
    m_online = new QPushButton(tr("Open on iNaturalist"), this);
    auto *close = new QPushButton(tr("Close"), this);
    close->setDefault(true);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_inTree);
    buttons->addWidget(m_online);
    buttons->addStretch(1);
    buttons->addWidget(close);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_summary);
    layout->addWidget(m_filter);
    layout->addWidget(m_list, 1);
    layout->addLayout(buttons);

    connect(m_filter, &QLineEdit::textChanged, this, &SpeciesListDialog::applyFilter);
    const auto enable = [this] {
        m_inTree->setEnabled(current() > 0);
        m_online->setEnabled(current() > 0);
    };
    connect(m_list, &QTreeWidget::currentItemChanged, this, enable);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_inTree, &QPushButton::clicked, this, [this] {
        const qint64 id = current();
        accept();
        emit showTaxon(id);
    });
    connect(m_online, &QPushButton::clicked, this, [this] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(current())));
    });
    enable();
    applyFilter();
    resize(fontMetrics().horizontalAdvance(QLatin1Char('0')) * 110, 600);
}

qint64 SpeciesListDialog::current() const
{
    const QTreeWidgetItem *item = m_list->currentItem();
    return item && !item->isHidden() ? item->data(CommonColumn, kIdRole).toLongLong() : 0;
}

void SpeciesListDialog::applyFilter()
{
    const QString text = m_filter->text().trimmed();
    int shown = 0;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_list->topLevelItem(i);
        const bool match = text.isEmpty() || item->text(CommonColumn).contains(text, Qt::CaseInsensitive)
            || item->text(NameColumn).contains(text, Qt::CaseInsensitive);
        item->setHidden(!match);
        shown += match;
    }
    const QLocale loc;
    const int all = m_list->topLevelItemCount();
    m_summary->setText(shown == all ? (all == 1 ? tr("1 species") : tr("%1 species").arg(loc.toString(all)))
                                    : tr("%1 of %2 species").arg(loc.toString(shown), loc.toString(all)));
}

} // namespace pl
