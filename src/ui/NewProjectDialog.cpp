#include "ui/NewProjectDialog.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include "net/INatClient.h"

namespace pl {

namespace {

constexpr int kDetailRole = Qt::UserRole + 1;   // muted, at the right (a taxon's rank)
constexpr int kIndexRole = Qt::UserRole + 2;    // into the results
constexpr int kMaxSuggestions = 8;

// A suggestion: the name at the left, a muted detail at the right.
class SuggestionDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QString text = opt.text;
        opt.text.clear();
        QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const QRect r = opt.rect.adjusted(8, 0, -8, 0);
        const QString detail = index.data(kDetailRole).toString();
        const QFontMetrics fm(opt.font);
        const int detailWidth = detail.isEmpty() ? 0 : fm.horizontalAdvance(detail) + 12;
        painter->save();
        const bool selected = opt.state & QStyle::State_Selected;
        const QPalette::ColorRole textRole = selected ? QPalette::HighlightedText : QPalette::Text;
        painter->setPen(opt.palette.color(index.flags() & Qt::ItemIsEnabled ? QPalette::Normal : QPalette::Disabled,
                                          textRole));
        painter->drawText(r.adjusted(0, 0, -detailWidth, 0), Qt::AlignLeft | Qt::AlignVCenter,
                          fm.elidedText(text, Qt::ElideRight, r.width() - detailWidth));
        if (!detail.isEmpty()) {
            QColor muted = opt.palette.color(QPalette::PlaceholderText);
            if (selected)
                muted = opt.palette.color(QPalette::HighlightedText);
            painter->setPen(muted);
            painter->drawText(r, Qt::AlignRight | Qt::AlignVCenter, detail);
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        s.setHeight(std::max(s.height(), option.fontMetrics.height() + 10));
        return s;
    }
};

QListWidget *suggestionList(QWidget *parent)
{
    auto *list = new QListWidget(parent);
    list->setObjectName(QStringLiteral("newTreeSuggestions"));
    list->setItemDelegate(new SuggestionDelegate(list));
    list->setUniformItemSizes(true);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->hide();
    return list;
}

// Shows `count` rows (at most kMaxSuggestions) without a scroll bar.
void fitRows(QListWidget *list)
{
    const int rows = std::min(list->count(), kMaxSuggestions);
    const int row = list->count() > 0 ? list->sizeHintForRow(0) : 0;
    list->setFixedHeight(rows * row + 2 * list->frameWidth() + 2);
    list->setVisible(rows > 0);
}

QLabel *note(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QStringLiteral("newTreeNote"));
    label->setWordWrap(true);
    label->hide();
    return label;
}

void setNote(QLabel *label, const QString &text, const QString &tone)
{
    // The style first: a label works out its size when its text is set.
    if (label->property("tone").toString() != tone) {
        label->setProperty("tone", tone);
        label->style()->unpolish(label);
        label->style()->polish(label);
    }
    label->setText(text);
    label->setVisible(!text.isEmpty());
}

QString taxonLine(const taxonomy::Taxon &t)
{
    return !t.commonName.isEmpty() && t.commonName.compare(t.name, Qt::CaseInsensitive) != 0
               ? QStringLiteral("%1  ·  %2").arg(t.name, t.commonName)
               : t.name;
}

QString placeLine(const taxonomy::Place &p)
{
    return p.displayName.isEmpty() ? p.name : p.displayName;
}

} // namespace

NewProjectDialog::NewProjectDialog(net::INatClient &inat, QWidget *parent)
    : QDialog(parent), m_inat(inat)
{
    setObjectName(QStringLiteral("newTreeDialog"));
    setWindowTitle(tr("New Reference Tree"));
    setModal(true);
    setMinimumWidth(fontMetrics().averageCharWidth() * 64);

    auto *intro = new QLabel(tr("Choose a group of living things and, if you like, a region. PhotoLife "
                                "builds the tree from iNaturalist."),
                             this);
    intro->setObjectName(QStringLiteral("newTreeIntro"));
    intro->setWordWrap(true);

    m_taxonSearch = new QLineEdit(this);
    m_taxonSearch->setPlaceholderText(tr("Type a group: orchids, Caladenia, birds…"));
    m_taxonSearch->setClearButtonEnabled(true);
    m_taxa = suggestionList(this);
    m_taxonNote = note(this);

    m_placeSearch = new QLineEdit(this);
    m_placeSearch->setPlaceholderText(tr("Leave empty for worldwide"));
    m_placeSearch->setClearButtonEnabled(true);
    m_places = suggestionList(this);
    m_placeNote = note(this);

    m_name = new QLineEdit(this);
    m_name->setPlaceholderText(tr("Filled in from the group and region"));

    m_size = note(this);
    m_size->setObjectName(QStringLiteral("newTreeSize"));
    // Its padding here, not in the style sheet: a wrapping label's height
    // doesn't count style-sheet padding.
    m_size->setContentsMargins(8, 6, 8, 6);

    auto *hint = new QLabel(tr("PhotoLife fetches the taxonomy and the region's species list from "
                               "iNaturalist; a large family can take a minute."),
                            this);
    hint->setObjectName(QStringLiteral("newTreeHint"));
    hint->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_build = buttons->button(QDialogButtonBox::Ok);
    m_build->setText(tr("Build"));
    m_build->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *groupBox = new QVBoxLayout;
    groupBox->setSpacing(4);
    groupBox->addWidget(m_taxonSearch);
    groupBox->addWidget(m_taxa);
    groupBox->addWidget(m_taxonNote);
    auto *placeBox = new QVBoxLayout;
    placeBox->setSpacing(4);
    placeBox->addWidget(m_placeSearch);
    placeBox->addWidget(m_places);
    placeBox->addWidget(m_placeNote);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(10);
    form->addRow(tr("&Group:"), groupBox);
    form->addRow(tr("R&egion:"), placeBox);
    form->addRow(tr("&Name:"), m_name);
    if (auto *label = qobject_cast<QLabel *>(form->labelForField(groupBox)))
        label->setBuddy(m_taxonSearch);
    if (auto *label = qobject_cast<QLabel *>(form->labelForField(placeBox)))
        label->setBuddy(m_placeSearch);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addLayout(form);
    layout->addWidget(m_size);
    layout->addWidget(hint);
    layout->addStretch(1);
    layout->addWidget(buttons);

    for (QTimer *timer : {&m_taxonTimer, &m_placeTimer}) {
        timer->setSingleShot(true);
        timer->setInterval(350);
    }
    connect(&m_taxonTimer, &QTimer::timeout, this, &NewProjectDialog::searchTaxa);
    connect(&m_placeTimer, &QTimer::timeout, this, &NewProjectDialog::searchPlaces);

    // Typing (not a pick filling the field in) starts a new search.
    connect(m_taxonSearch, &QLineEdit::textEdited, this, [this] {
        clearTaxon();
        m_taxonTimer.start();
    });
    connect(m_placeSearch, &QLineEdit::textEdited, this, [this] {
        clearPlace();
        m_placeTimer.start();
    });
    // The clear button doesn't count as an edit.
    connect(m_taxonSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.isEmpty() && m_taxon) {
            clearTaxon();
            m_taxonTimer.start();
        }
    });
    connect(m_placeSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.isEmpty() && m_place) {
            clearPlace();
            m_placeTimer.start();
        }
    });
    connect(m_taxa, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        pickTaxon(m_taxa->row(item));
    });
    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        pickPlace(m_places->row(item));
    });
    connect(m_name, &QLineEdit::textEdited, this, [this](const QString &text) {
        // Emptied by hand: filled in again from the picks.
        m_nameEdited = !text.trimmed().isEmpty();
        if (!m_nameEdited)
            refreshName();
        updateBuildState();
    });

    for (QObject *o : {static_cast<QObject *>(m_taxonSearch), static_cast<QObject *>(m_placeSearch),
                       static_cast<QObject *>(m_taxa), static_cast<QObject *>(m_places)})
        o->installEventFilter(this);

    updateBuildState();
}

void NewProjectDialog::setLookupDelay(int ms)
{
    m_taxonTimer.setInterval(ms);
    m_placeTimer.setInterval(ms);
}

QString NewProjectDialog::suggestedName(const taxonomy::Taxon &taxon, const std::optional<taxonomy::Place> &place)
{
    QString group = taxon.commonName.trimmed().isEmpty() ? taxon.name : taxon.commonName.trimmed();
    if (!group.isEmpty() && taxon.commonName.trimmed() == group)
        group[0] = group.at(0).toUpper();
    const QString region = place ? (place->name.isEmpty() ? place->displayName : place->name) : QString();
    return region.isEmpty() ? tr("%1 of the World").arg(group) : tr("%1 of %2").arg(group, region);
}

bool NewProjectDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::KeyPress)
        return QDialog::eventFilter(watched, event);
    const auto *key = static_cast<QKeyEvent *>(event);
    const bool taxonSide = watched == m_taxonSearch || watched == m_taxa;
    QListWidget *list = taxonSide ? m_taxa : m_places;
    QLineEdit *field = taxonSide ? m_taxonSearch : m_placeSearch;
    const bool enter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;

    if (watched == field) {
        if ((key->key() == Qt::Key_Down || key->key() == Qt::Key_Up) && list->isVisible() && list->count() > 0) {
            list->setFocus();
            if (list->currentRow() < 0)
                list->setCurrentRow(0);
            return true;
        }
        if (enter && list->isVisible() && list->currentRow() >= 0) {
            taxonSide ? pickTaxon(list->currentRow()) : pickPlace(list->currentRow());
            return true;
        }
        if (enter && list->isHidden() && (taxonSide ? !m_taxon : !m_place && !field->text().trimmed().isEmpty())) {
            // Not picked yet: look now rather than build.
            taxonSide ? (m_taxonTimer.stop(), searchTaxa()) : (m_placeTimer.stop(), searchPlaces());
            return true;
        }
    } else if (watched == list) {
        if (enter && list->currentRow() >= 0) {
            taxonSide ? pickTaxon(list->currentRow()) : pickPlace(list->currentRow());
            return true;
        }
        if (key->key() == Qt::Key_Up && list->currentRow() <= 0) {
            field->setFocus();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void NewProjectDialog::searchTaxa()
{
    const QString query = m_taxonSearch->text().trimmed();
    const int seq = ++m_taxonSeq;
    m_taxonResults.clear();
    m_taxa->clear();
    fitRows(m_taxa);
    if (query.size() < 2) {
        setNote(m_taxonNote, QString(), QString());
        return;
    }
    setNote(m_taxonNote, tr("Looking on iNaturalist…"), QStringLiteral("muted"));
    QPointer<NewProjectDialog> self(this);
    m_inat.searchTaxa(query, QString(), [self, seq](net::Outcome<QList<taxonomy::Taxon>> out) {
        if (!self || seq != self->m_taxonSeq || self->m_taxon)
            return;
        if (!out.ok()) {
            setNote(self->m_taxonNote, tr("Couldn't reach iNaturalist: %1").arg(out.error), QStringLiteral("error"));
            return;
        }
        // Current names first; a retired one only when nothing else matches.
        QList<taxonomy::Taxon> results;
        for (const taxonomy::Taxon &t : std::as_const(out.value))
            if (t.isActive)
                results << t;
        if (results.isEmpty())
            results = out.value;
        results = results.mid(0, kMaxSuggestions);
        self->m_taxonResults = results;
        for (int i = 0; i < results.size(); ++i) {
            auto *item = new QListWidgetItem(taxonLine(results.at(i)), self->m_taxa);
            item->setData(kDetailRole, results.at(i).rank);
            item->setData(kIndexRole, i);
            item->setToolTip(results.at(i).isActive ? QString() : tr("No longer a current name on iNaturalist"));
        }
        fitRows(self->m_taxa);
        if (!results.isEmpty())
            self->m_taxa->setCurrentRow(0);
        setNote(self->m_taxonNote,
                results.isEmpty() ? tr("No matches. Check the spelling, or try the scientific name.") : QString(),
                QStringLiteral("warn"));
    });
}

void NewProjectDialog::searchPlaces()
{
    const QString query = m_placeSearch->text().trimmed();
    const int seq = ++m_placeSeq;
    m_placeResults.clear();
    m_places->clear();
    fitRows(m_places);
    if (query.size() < 2) {
        setNote(m_placeNote, QString(), QString());
        updateBuildState();
        return;
    }
    setNote(m_placeNote, tr("Looking on iNaturalist…"), QStringLiteral("muted"));
    updateBuildState();
    QPointer<NewProjectDialog> self(this);
    m_inat.resolvePlaces(query, [self, seq](net::Outcome<QList<taxonomy::Place>> out) {
        if (!self || seq != self->m_placeSeq || self->m_place)
            return;
        if (!out.ok()) {
            setNote(self->m_placeNote, tr("Couldn't reach iNaturalist: %1").arg(out.error), QStringLiteral("error"));
            return;
        }
        const QList<taxonomy::Place> results = out.value.mid(0, kMaxSuggestions);
        self->m_placeResults = results;
        for (int i = 0; i < results.size(); ++i) {
            auto *item = new QListWidgetItem(placeLine(results.at(i)), self->m_places);
            item->setData(kIndexRole, i);
        }
        fitRows(self->m_places);
        if (!results.isEmpty())
            self->m_places->setCurrentRow(0);
        setNote(self->m_placeNote,
                results.isEmpty() ? tr("No region matches. Try another spelling, or leave it empty for worldwide.")
                                  : tr("Pick a region from the list, or leave it empty for worldwide."),
                results.isEmpty() ? QStringLiteral("warn") : QStringLiteral("muted"));
    });
}

void NewProjectDialog::pickTaxon(int row)
{
    if (row < 0 || row >= m_taxonResults.size())
        return;
    m_taxon = m_taxonResults.at(row);
    ++m_taxonSeq;   // a late reply no longer matters
    m_taxonTimer.stop();
    m_taxonSearch->setText(taxonLine(*m_taxon));
    m_taxonSearch->setCursorPosition(0);
    m_taxa->clear();
    fitRows(m_taxa);
    setNote(m_taxonNote, tr("✓ %1, %2").arg(m_taxon->name, m_taxon->rank), QStringLiteral("ok"));
    refreshName();
    countSpecies();
    updateBuildState();
    m_placeSearch->setFocus();
}

void NewProjectDialog::pickPlace(int row)
{
    if (row < 0 || row >= m_placeResults.size())
        return;
    m_place = m_placeResults.at(row);
    ++m_placeSeq;
    m_placeTimer.stop();
    m_placeSearch->setText(placeLine(*m_place));
    m_placeSearch->setCursorPosition(0);
    m_places->clear();
    fitRows(m_places);
    setNote(m_placeNote, tr("✓ %1").arg(placeLine(*m_place)), QStringLiteral("ok"));
    refreshName();
    countSpecies();
    updateBuildState();
    m_name->setFocus();
}

void NewProjectDialog::clearTaxon()
{
    if (!m_taxon)
        return;
    m_taxon.reset();
    setNote(m_taxonNote, QString(), QString());
    ++m_countSeq;
    setNote(m_size, QString(), QString());
    updateBuildState();
}

void NewProjectDialog::clearPlace()
{
    if (!m_place) {
        updateBuildState();
        return;
    }
    m_place.reset();
    setNote(m_placeNote, QString(), QString());
    refreshName();
    countSpecies();
    updateBuildState();
}

void NewProjectDialog::refreshName()
{
    if (m_nameEdited || !m_taxon)
        return;
    m_name->setText(suggestedName(*m_taxon, m_place));
}

void NewProjectDialog::countSpecies()
{
    const int seq = ++m_countSeq;
    if (!m_taxon) {
        setNote(m_size, QString(), QString());
        return;
    }
    setNote(m_size, tr("Counting the species iNaturalist has recorded…"), QStringLiteral("muted"));
    const QString where = m_place ? (m_place->name.isEmpty() ? m_place->displayName : m_place->name) : QString();
    QPointer<NewProjectDialog> self(this);
    m_inat.speciesCounts(m_taxon->inatId, m_place ? m_place->inatId : 0, 1, 1,
                         [self, seq, where](net::Outcome<net::SpeciesCountsPage> out) {
                             if (!self || seq != self->m_countSeq)
                                 return;
                             if (!out.ok()) {
                                 setNote(self->m_size, QString(), QString());
                                 return;
                             }
                             const QString n = QLocale().toString(out.value.totalResults);
                             setNote(self->m_size,
                                     where.isEmpty()
                                         ? tr("About %1 species recorded worldwide.", nullptr,
                                              out.value.totalResults).arg(n)
                                         : tr("About %1 species recorded in %2.", nullptr, out.value.totalResults)
                                               .arg(n, where),
                                     QStringLiteral("size"));
                         });
}

void NewProjectDialog::updateBuildState()
{
    // A region typed but not picked would quietly become worldwide: pick one or clear it.
    const bool placeSettled = m_place || m_placeSearch->text().trimmed().isEmpty();
    m_build->setEnabled(m_taxon && placeSettled && !m_name->text().trimmed().isEmpty());
}

taxonomy::ProjectBuilder::Request NewProjectDialog::request() const
{
    taxonomy::ProjectBuilder::Request r;
    r.projectName = m_name->text().trimmed();
    if (m_taxon) {
        r.taxonQuery = m_taxon->name;
        r.confirmedTaxon = m_taxon;
    }
    if (m_place) {
        r.placeQuery = placeLine(*m_place);
        r.confirmedPlace = m_place;
    }
    return r;
}

} // namespace pl
