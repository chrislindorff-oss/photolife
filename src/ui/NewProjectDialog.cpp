#include "ui/NewProjectDialog.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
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
#include <QToolButton>
#include <QVBoxLayout>

#include "geo/GeoShape.h"
#include "net/INatClient.h"
#include "ui/RegionMap.h"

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

QString placeName(const taxonomy::Place &p)
{
    return p.name.isEmpty() ? p.displayName : p.name;
}

// "Victoria", "Victoria and South Australia", "A, B and C", "A and 3 other regions".
QString regionList(const QList<taxonomy::Place> &places)
{
    QStringList names;
    for (const taxonomy::Place &p : places)
        names << placeName(p);
    if (names.size() <= 1)
        return names.value(0);
    if (names.size() == 2)
        return NewProjectDialog::tr("%1 and %2").arg(names.at(0), names.at(1));
    if (names.size() == 3)
        return NewProjectDialog::tr("%1, %2 and %3").arg(names.at(0), names.at(1), names.at(2));
    return NewProjectDialog::tr("%1 and %2 other regions").arg(names.at(0)).arg(names.size() - 1);
}

RegionMap::Region mapRegion(const taxonomy::Place &p, const QString &outline)
{
    RegionMap::Region r;
    r.id = p.inatId;
    const QString geo = !p.geometryGeoJson.isEmpty() ? p.geometryGeoJson : outline;
    if (!geo.isEmpty())
        r.shape = geo::parseGeoJsonShape(geo);
    if (p.bboxSwLat && p.bboxSwLng && p.bboxNeLat && p.bboxNeLng)
        r.box = geo::GeoBox{*p.bboxSwLat, *p.bboxSwLng, *p.bboxNeLat, *p.bboxNeLng};
    return r;
}

} // namespace

NewProjectDialog::NewProjectDialog(net::INatClient &inat, QWidget *parent, net::TileCache *tiles)
    : QDialog(parent), m_inat(inat)
{
    setObjectName(QStringLiteral("newTreeDialog"));
    setWindowTitle(tr("New Reference Tree"));
    setModal(true);
    // No minimum size of its own: the layout's then grows the dialog as
    // regions, suggestions and notes are added.
    const int fieldWidth = fontMetrics().averageCharWidth() * 40;

    auto *intro = new QLabel(tr("Choose a group of living things and, if you like, one or more regions. "
                                "PhotoLife builds the tree from iNaturalist."),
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

    // The regions picked, a row each with what it adds; then where they are.
    m_regionBox = new QWidget(this);
    m_regionBox->setObjectName(QStringLiteral("newTreeRegions"));
    m_regionRows = new QVBoxLayout(m_regionBox);
    m_regionRows->setContentsMargins(0, 0, 0, 0);
    m_regionRows->setSpacing(2);
    m_regionBox->hide();
    // Where the regions are, beside the fields: the world until one is chosen.
    m_map = new RegionMap(tiles, this);
    m_map->setFixedWidth(fontMetrics().averageCharWidth() * 40);
    m_map->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_map->setToolTip(tr("The regions chosen, and the one highlighted in the list (dashed)"));

    m_taxonSearch->setMinimumWidth(fieldWidth);
    m_placeSearch->setMinimumWidth(fieldWidth);
    m_name = new QLineEdit(this);
    m_name->setMinimumWidth(fieldWidth);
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
    placeBox->addWidget(m_regionBox);
    placeBox->addWidget(m_placeSearch);
    placeBox->addWidget(m_places);
    placeBox->addWidget(m_placeNote);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(10);
    form->addRow(tr("&Group:"), groupBox);
    form->addRow(tr("R&egions:"), placeBox);
    form->addRow(tr("&Name:"), m_name);
    if (auto *label = qobject_cast<QLabel *>(form->labelForField(groupBox)))
        label->setBuddy(m_taxonSearch);
    if (auto *label = qobject_cast<QLabel *>(form->labelForField(placeBox)))
        label->setBuddy(m_placeSearch);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    auto *columns = new QHBoxLayout;
    columns->setSpacing(14);
    columns->addLayout(form, 1);
    columns->addWidget(m_map);
    layout->addLayout(columns);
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
        updateBuildState();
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
        if (text.isEmpty()) {   // the clear button too
            m_placeTimer.start();
            updateBuildState();
        }
    });
    connect(m_taxa, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        pickTaxon(m_taxa->row(item));
    });
    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        addRegion(m_places->row(item));
    });
    // The suggestion under the cursor, dashed on the map.
    connect(m_places, &QListWidget::currentRowChanged, this, [this](int row) {
        m_previewId.reset();
        if (row >= 0 && row < m_placeResults.size()) {
            m_previewId = m_placeResults.at(row).inatId;
            fetchOutline(m_placeResults.at(row));
        }
        updateMap();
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
    return suggestedName(taxon, place ? QList<taxonomy::Place>{*place} : QList<taxonomy::Place>{});
}

QString NewProjectDialog::suggestedName(const taxonomy::Taxon &taxon, const QList<taxonomy::Place> &places)
{
    QString group = taxon.commonName.trimmed().isEmpty() ? taxon.name : taxon.commonName.trimmed();
    if (!group.isEmpty() && taxon.commonName.trimmed() == group)
        group[0] = group.at(0).toUpper();
    const QString region = regionList(places);
    return region.isEmpty() ? tr("%1 of the World").arg(group) : tr("%1 of %2").arg(group, region);
}

QList<taxonomy::Place> NewProjectDialog::regions() const
{
    QList<taxonomy::Place> places;
    for (const Region &r : m_regions) {
        places << r.place;
        // Its outline, if fetched (while it was a suggestion, perhaps), goes
        // with it: the build stores it, and the map tab needn't ask again.
        if (places.last().geometryGeoJson.isEmpty())
            places.last().geometryGeoJson = m_outlines.value(r.place.inatId);
    }
    return places;
}

QStringList NewProjectDialog::regionCounts() const
{
    QStringList out;
    for (int i = 0; i < m_regions.size(); ++i) {
        const int total = m_regions.at(i).total;
        const int before = i > 0 ? m_regions.at(i - 1).total : 0;
        if (total < 0 || before < 0)
            out << tr("counting…");
        else if (i == 0)
            out << tr("%1 species").arg(QLocale().toString(total));
        else
            out << tr("+%1 new").arg(QLocale().toString(std::max(0, total - before)));
    }
    return out;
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
            taxonSide ? pickTaxon(list->currentRow()) : addRegion(list->currentRow());
            return true;
        }
        // Backspace in the empty region field takes the last region off.
        if (!taxonSide && key->key() == Qt::Key_Backspace && field->text().isEmpty() && !m_regions.isEmpty()) {
            removeRegion(int(m_regions.size()) - 1);
            return true;
        }
        if (enter && list->isHidden() && (taxonSide ? !m_taxon : !field->text().trimmed().isEmpty())) {
            // Not picked yet: look now rather than build.
            taxonSide ? (m_taxonTimer.stop(), searchTaxa()) : (m_placeTimer.stop(), searchPlaces());
            return true;
        }
    } else if (watched == list) {
        if (enter && list->currentRow() >= 0) {
            taxonSide ? pickTaxon(list->currentRow()) : addRegion(list->currentRow());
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
        if (!self || seq != self->m_placeSeq)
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
            self->m_places->setCurrentRow(0);   // and shown on the map
        else
            self->updateMap();
        setNote(self->m_placeNote,
                results.isEmpty() ? tr("No region matches. Try another spelling, or leave it empty for worldwide.")
                : self->m_regions.isEmpty() ? tr("Pick a region from the list, or leave it empty for worldwide.")
                                            : tr("Pick a region to add it."),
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

void NewProjectDialog::addRegion(int row)
{
    if (row < 0 || row >= m_placeResults.size())
        return;
    const taxonomy::Place place = m_placeResults.at(row);
    ++m_placeSeq;   // a late reply no longer matters
    m_placeTimer.stop();
    m_placeSearch->clear();
    m_placeResults.clear();
    m_places->clear();
    fitRows(m_places);
    m_previewId.reset();
    for (const Region &r : std::as_const(m_regions)) {
        if (r.place.inatId == place.inatId) {
            setNote(m_placeNote, tr("%1 is already in the list.").arg(placeName(place)), QStringLiteral("warn"));
            updateMap();
            updateBuildState();
            return;
        }
    }
    m_regions.append({place, -1});
    // Inside a region already listed, or around one: it adds little or replaces it.
    QString within;
    for (const Region &r : std::as_const(m_regions)) {
        if (r.place.inatId == place.inatId)
            continue;
        if (place.ancestorIds.contains(r.place.inatId))
            within = tr("%1 lies within %2, so it adds no species.").arg(placeName(place), placeName(r.place));
        else if (r.place.ancestorIds.contains(place.inatId))
            within = tr("%1 lies within %2.").arg(placeName(r.place), placeName(place));
    }
    setNote(m_placeNote,
            within.isEmpty() ? tr("Add another region, or go on to the name.") : within,
            within.isEmpty() ? QStringLiteral("muted") : QStringLiteral("warn"));
    fetchOutline(place);
    showRegions();
    refreshName();
    countSpecies(int(m_regions.size()) - 1);
    updateMap();
    updateBuildState();
    m_placeSearch->setFocus();
}

void NewProjectDialog::removeRegion(int index)
{
    if (index < 0 || index >= m_regions.size())
        return;
    m_regions.removeAt(index);
    setNote(m_placeNote, QString(), QString());
    showRegions();
    refreshName();
    countSpecies(index);   // those after it now count with one fewer before them
    updateMap();
    updateBuildState();
    m_placeSearch->setFocus();
}

void NewProjectDialog::clearTaxon()
{
    if (!m_taxon)
        return;
    m_taxon.reset();
    setNote(m_taxonNote, QString(), QString());
    ++m_countSeq;
    for (Region &r : m_regions)
        r.total = -1;
    m_worldTotal = -1;
    showRegions();
    setNote(m_size, QString(), QString());
    updateBuildState();
}

void NewProjectDialog::refreshName()
{
    if (m_nameEdited || !m_taxon)
        return;
    m_name->setText(suggestedName(*m_taxon, regions()));
}

void NewProjectDialog::countSpecies(int from)
{
    const int seq = ++m_countSeq;
    for (int i = std::max(0, from); i < m_regions.size(); ++i)
        m_regions[i].total = -1;
    if (!m_taxon) {
        showRegions();
        setNote(m_size, QString(), QString());
        return;
    }
    QPointer<NewProjectDialog> self(this);
    if (m_regions.isEmpty()) {
        m_worldTotal = -1;
        m_inat.speciesCounts(m_taxon->inatId, net::PlaceFilter(), 1, 1,
                             [self, seq](net::Outcome<net::SpeciesCountsPage> out) {
                                 if (!self || seq != self->m_countSeq)
                                     return;
                                 self->m_worldTotal = out.ok() ? out.value.totalResults : -2;
                                 self->showSize();
                             });
        showSize();
        return;
    }
    // Each region with those before it: what it adds is the difference. Any
    // still uncounted (a reply that was dropped) is asked again.
    QList<qint64> ids;
    for (int i = 0; i < m_regions.size(); ++i) {
        ids << m_regions.at(i).place.inatId;
        if (m_regions.at(i).total >= 0)
            continue;
        m_inat.speciesCounts(m_taxon->inatId, net::PlaceFilter(ids), 1, 1,
                             [self, seq, ids](net::Outcome<net::SpeciesCountsPage> out) {
                                 if (!self || seq != self->m_countSeq)
                                     return;
                                 const int k = int(ids.size()) - 1;
                                 if (k >= self->m_regions.size())
                                     return;
                                 self->m_regions[k].total = out.ok() ? out.value.totalResults : -2;
                                 self->showRegions();
                                 self->showSize();
                             });
    }
    showRegions();
    showSize();
}

void NewProjectDialog::showSize()
{
    if (!m_taxon) {
        setNote(m_size, QString(), QString());
        return;
    }
    const int total = m_regions.isEmpty() ? m_worldTotal : m_regions.last().total;
    if (total == -2) {   // the count failed: say nothing rather than guess
        setNote(m_size, QString(), QString());
        return;
    }
    if (total < 0) {
        setNote(m_size, tr("Counting the species iNaturalist has recorded…"), QStringLiteral("muted"));
        return;
    }
    const QString n = QLocale().toString(total);
    setNote(m_size,
            m_regions.isEmpty() ? tr("About %1 species recorded worldwide.", nullptr, total).arg(n)
            : m_regions.size() == 1
                ? tr("About %1 species recorded in %2.", nullptr, total).arg(n, placeName(m_regions.first().place))
                : tr("About %1 species recorded in %2, each counted once.", nullptr, total)
                      .arg(n, regionList(regions())),
            QStringLiteral("size"));
}

void NewProjectDialog::showRegions()
{
    while (QLayoutItem *item = m_regionRows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const QStringList counts = regionCounts();
    for (int i = 0; i < m_regions.size(); ++i) {
        auto *row = new QFrame(m_regionBox);
        row->setObjectName(QStringLiteral("newTreeRegion"));
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(8, 3, 3, 3);
        h->setSpacing(8);
        auto *name = new QLabel(placeLine(m_regions.at(i).place), row);
        name->setObjectName(QStringLiteral("newTreeRegionName"));
        name->setMinimumWidth(1);
        auto *count = new QLabel(m_taxon ? counts.value(i) : QString(), row);
        count->setObjectName(QStringLiteral("newTreeRegionCount"));
        count->setToolTip(i == 0 ? tr("Species iNaturalist has recorded here")
                                 : tr("Species recorded here and in none of the regions above it"));
        auto *remove = new QToolButton(row);
        remove->setObjectName(QStringLiteral("newTreeRegionRemove"));
        remove->setText(QStringLiteral("✕"));
        remove->setToolTip(tr("Take %1 off the list").arg(placeName(m_regions.at(i).place)));
        remove->setAutoRaise(true);
        connect(remove, &QToolButton::clicked, this, [this, i] { removeRegion(i); });
        h->addWidget(name, 1);
        h->addWidget(count);
        h->addWidget(remove);
        m_regionRows->addWidget(row);
    }
    m_regionBox->setVisible(!m_regions.isEmpty());
    m_placeSearch->setPlaceholderText(m_regions.isEmpty() ? tr("Leave empty for worldwide")
                                                          : tr("Add another region…"));
}

void NewProjectDialog::fetchOutline(const taxonomy::Place &place)
{
    if (place.inatId <= 0 || !place.geometryGeoJson.isEmpty() || m_outlines.contains(place.inatId))
        return;
    m_outlines.insert(place.inatId, QString());   // asked
    QPointer<NewProjectDialog> self(this);
    m_inat.fetchPlaces({place.inatId}, [self](net::Outcome<QList<taxonomy::Place>> out) {
        if (!self || !out.ok())
            return;
        for (const taxonomy::Place &p : std::as_const(out.value)) {
            if (p.geometryGeoJson.isEmpty())
                continue;
            self->m_outlines.insert(p.inatId, p.geometryGeoJson);
            // Kept with the region, so the build stores its outline too.
            for (Region &r : self->m_regions)
                if (r.place.inatId == p.inatId && r.place.geometryGeoJson.isEmpty())
                    r.place.geometryGeoJson = p.geometryGeoJson;
        }
        self->updateMap();
    });
}

void NewProjectDialog::updateMap()
{
    QList<RegionMap::Region> shown;
    for (const Region &r : std::as_const(m_regions))
        shown << mapRegion(r.place, m_outlines.value(r.place.inatId));
    m_map->setRegions(shown);
    std::optional<RegionMap::Region> preview;
    if (m_previewId) {
        for (const taxonomy::Place &p : std::as_const(m_placeResults))
            if (p.inatId == *m_previewId)
                preview = mapRegion(p, m_outlines.value(p.inatId));
    }
    m_map->setPreview(preview);
}

void NewProjectDialog::updateBuildState()
{
    // A region typed but not picked would quietly be left out: pick it or clear it.
    const bool placeSettled = m_placeSearch->text().trimmed().isEmpty();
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
    if (!m_regions.isEmpty()) {
        r.placeQuery = placeLine(m_regions.first().place);
        r.confirmedPlace = m_regions.first().place;
        r.confirmedPlaces = regions();
    }
    return r;
}

} // namespace pl
