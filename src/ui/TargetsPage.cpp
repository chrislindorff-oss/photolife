#include "ui/TargetsPage.h"

#include "net/EbirdClient.h"

#include "app/Application.h"
#include "catalogue/SeenStore.h"
#include "coverage/Photographed.h"
#include "db/Database.h"
#include "geo/LatLon.h"
#include "geo/SavedPlaces.h"
#include "net/GeocodeClient.h"
#include "net/PhotoCache.h"
#include "plan/TargetExport.h"
#include "settings/Settings.h"
#include "taxonomy/TaxonomyStore.h"
#include "ui/EbirdKeyBox.h"
#include "ui/EmptyCard.h"
#include "ui/Icons.h"
#include "ui/LocationPickerMap.h"
#include "ui/MonthBars.h"
#include "ui/PlanMapImage.h"
#include "plan/PlaceOutlines.h"
#include "ui/TabHeader.h"
#include "ui/TaxonPickerDialog.h"
#include "util/TaxonNames.h"

#include <QApplication>
#include <QCheckBox>
#include <QToolButton>
#include <QComboBox>
#include <QCompleter>
#include <QDate>
#include <QDateEdit>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QKeyEvent>
#include <QPainter>
#include <QSplitter>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QSqlQuery>
#include <QStackedWidget>
#include <QStringListModel>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtMath>

#include <cmath>
#include <memory>
#include <utility>

namespace pl {
namespace {
constexpr int kPerPage = 500;   // iNaturalist's most per page
constexpr int kLookForRole = Qt::UserRole;
const QString kAnyTaxon = QStringLiteral("pick:");   // "Any taxon..." in the Look for box

constexpr int kPinnedRole = Qt::UserRole + 5;   // on the Pin column
constexpr int kEbirdFreshMins = 30;             // an answer from eBird is used again for this long
constexpr int kBirdPages = 4;                   // of iNaturalist's birds alone
constexpr int kThumb = 44;                      // the reference photo's side, in the list

// Sorts by number where a column holds one (records, photos), else by text
// -- the pinned first, whichever way.
class TargetItem : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override
    {
        QTreeWidget *tree = treeWidget();
        const int column = tree ? tree->sortColumn() : 0;
        const bool mine = data(TargetsPage::PinColumn, kPinnedRole).toBool();
        const bool theirs = other.data(TargetsPage::PinColumn, kPinnedRole).toBool();
        if (mine != theirs && column != TargetsPage::PinColumn) {
            const bool ascending = !tree || tree->header()->sortIndicatorOrder() == Qt::AscendingOrder;
            return ascending ? mine : theirs;
        }
        const QVariant a = data(column, Qt::UserRole), b = other.data(column, Qt::UserRole);
        if (a.isValid() && b.isValid())
            return a.toDouble() < b.toDouble();
        return text(column).localeAwareCompare(other.text(column)) < 0;
    }
};

// The Species column: the iNaturalist photo, then both names on two lines
// in the chosen order, the scientific name in italics.
class TargetNameDelegate : public QStyledItemDelegate
{
public:
    TargetNameDelegate(net::PhotoCache *photos, QObject *parent) : QStyledItemDelegate(parent), m_photos(photos) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(std::max({size.height(), kThumb + 6, option.fontMetrics.height() * 2 + 8}));
        return size;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        opt.text.clear();
        opt.icon = QIcon();
        const QWidget *widget = option.widget;
        QStyle *style = widget ? widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

        const QRect r = option.rect.adjusted(3, 3, -3, -3);
        QRect thumb(r.left(), r.top() + (r.height() - kThumb) / 2, kThumb, kThumb);
        const QString url = index.data(TargetsPage::kPhotoUrlRole).toString();
        // Asked for only when it's drawn: a long list downloads what's seen.
        const QPixmap photo = m_photos && !url.isEmpty() ? m_photos->photo(url) : QPixmap();
        painter->save();
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        if (!photo.isNull()) {
            const QPixmap square = photo.scaled(thumb.size() * painter->device()->devicePixelRatioF(),
                                                Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            const QRect source((square.width() - thumb.width() * square.devicePixelRatioF()) / 2,
                               (square.height() - thumb.height() * square.devicePixelRatioF()) / 2,
                               thumb.width() * square.devicePixelRatioF(), thumb.height() * square.devicePixelRatioF());
            painter->drawPixmap(thumb, square, source);
        } else {
            QColor box = option.palette.color(QPalette::Text);
            box.setAlphaF(0.08);
            painter->fillRect(thumb, box);
        }
        const names::Ordered o = names::ordered(index.data(TargetsPage::kScientificRole).toString(),
                                                index.data(TargetsPage::kCommonRole).toString());
        const bool selected = option.state & QStyle::State_Selected;
        QColor text = option.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);
        QColor muted = text;
        muted.setAlphaF(0.65);
        QFont first = option.font;
        first.setItalic(o.firstIsScientific);
        QFont second = option.font;
        second.setItalic(!o.firstIsScientific);
        const QRect textRect(thumb.right() + 8, r.top(), r.right() - thumb.right() - 8, r.height());
        const int lineH = option.fontMetrics.height();
        const int top = textRect.top() + (textRect.height() - (o.second.isEmpty() ? lineH : lineH * 2)) / 2;
        // Rare there, or seen but not photographed: labels just after the name.
        QStringList labels;
        if (index.data(TargetsPage::kRareRole).toBool())
            labels << TargetsPage::tr("Rare");
        if (index.data(TargetsPage::kSeenRole).toBool())
            labels << TargetsPage::tr("Seen, but yet to photograph");
        QFont label = option.font;
        label.setPointSizeF(label.pointSizeF() * 0.85);
        const QFontMetrics labelMetrics(label);
        int labelsW = 0;
        for (const QString &l : std::as_const(labels))
            labelsW += labelMetrics.horizontalAdvance(l) + 14 + 6;
        const QFontMetrics firstMetrics(first);
        const int nameRoom = labels.isEmpty() ? textRect.width() : std::max(40, textRect.width() - labelsW - 2);
        const QString firstText = firstMetrics.elidedText(o.first, Qt::ElideRight, nameRoom);
        painter->setFont(first);
        painter->setPen(text);
        painter->drawText(QRect(textRect.left(), top, nameRoom, lineH), Qt::AlignLeft | Qt::AlignVCenter, firstText);
        int x = textRect.left() + firstMetrics.horizontalAdvance(firstText) + 8;
        for (const QString &l : std::as_const(labels)) {
            const int labelW = labelMetrics.horizontalAdvance(l) + 14;
            if (x + 20 > textRect.right())
                break;
            const int h = labelMetrics.height() + 2;
            const QRectF pill(x, top + (lineH - h) / 2.0, std::min(labelW, textRect.right() - x), h);
            QColor accent = selected ? text : option.palette.color(QPalette::Highlight);
            QColor fill = accent;
            fill.setAlphaF(0.14);
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(fill);
            painter->drawRoundedRect(pill, h / 2.0, h / 2.0);
            painter->setFont(label);
            painter->setPen(selected ? text : option.palette.color(QPalette::Text));
            painter->drawText(pill, Qt::AlignCenter,
                              labelMetrics.elidedText(l, Qt::ElideRight, int(pill.width()) - 10));
            x += labelW + 6;
        }
        if (!o.second.isEmpty()) {
            painter->setFont(second);
            painter->setPen(muted);
            painter->drawText(QRect(textRect.left(), top + lineH, textRect.width(), lineH),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              QFontMetrics(second).elidedText(o.second, Qt::ElideRight, textRect.width()));
        }
        painter->restore();
    }

private:
    net::PhotoCache *m_photos = nullptr;
};
} // namespace

QList<TargetsPage::Group> TargetsPage::groups()
{
    return {{3, QT_TR_NOOP("Birds")},          {47126, QT_TR_NOOP("Plants")},
            {47170, QT_TR_NOOP("Fungi")},      {47158, QT_TR_NOOP("Insects")},
            {40151, QT_TR_NOOP("Mammals")},    {26036, QT_TR_NOOP("Reptiles")},
            {20978, QT_TR_NOOP("Amphibians")}, {47178, QT_TR_NOOP("Ray-finned fishes")},
            {47119, QT_TR_NOOP("Spiders and kin")}, {47115, QT_TR_NOOP("Molluscs")}};
}

TargetsPage::TargetsPage(Application &app, QWidget *parent) : QWidget(parent), m_app(app)
{
    m_where = new QLineEdit(this);
    m_where->setObjectName(QStringLiteral("planWhere"));
    m_where->setPlaceholderText(tr("A place (Anakie, Victoria), coordinates (-37.90, 144.22), or a saved place"));
    m_where->setToolTip(tr("Places saved from the Map tab (Places → Save Area as Place…) are offered as you type: "
                           "the planner then looks around the middle of the area, as far as its corners."));
    m_where->setClearButtonEnabled(true);
    {
        auto *completer = new QCompleter(this);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        auto *names = new QStringListModel(completer);
        completer->setModel(names);
        m_where->setCompleter(completer);
        // Saved places may change while this page is open: refreshed on focus.
        m_where->installEventFilter(this);
        m_savedNames = names;
    }
    connect(m_where, &QLineEdit::returnPressed, this, &TargetsPage::findPlace);
    m_place = new QLabel(this);
    m_place->setObjectName(QStringLiteral("muted"));
    m_place->setOpenExternalLinks(true);
    m_radius = new QSpinBox(this);
    m_radius->setObjectName(QStringLiteral("planRadius"));
    m_radius->setRange(1, 200);
    m_radius->setValue(25);
    m_radius->setSuffix(tr(" km"));
    m_radius->setToolTip(tr("How far from the place to count records."));
    m_from = new QDateEdit(this);
    m_from->setObjectName(QStringLiteral("planFrom"));
    m_to = new QDateEdit(this);
    m_to->setObjectName(QStringLiteral("planTo"));
    for (QDateEdit *d : {m_from, m_to}) {
        d->setCalendarPopup(true);
        d->setDisplayFormat(QStringLiteral("d MMM yyyy"));
        d->setToolTip(tr("The trip's dates: iNaturalist's records from those months, of any year, are counted."));
    }
    m_day = new QDateEdit(this);
    m_day->setObjectName(QStringLiteral("planHotspotDay"));
    m_day->setCalendarPopup(true);
    m_day->setDisplayFormat(QStringLiteral("d MMM yyyy"));
    m_day->setSpecialValueText(tr("Any day"));
    m_day->setToolTip(tr("When you'll visit it (optional): the hotspots are numbered in visiting order, and On the "
                         "trip counts your photos from that day."));
    m_day->hide();
    connect(m_day, &QDateEdit::editingFinished, this, [this] {
        if (!m_plan || m_loading || !currentHotspot())
            return;
        edited();
        refreshPhotographed();   // the visit's photos: another day
    });
    m_anyTime = new QCheckBox(tr("Any month"), this);
    m_anyTime->setObjectName(QStringLiteral("planAnyTime"));
    m_anyTime->setToolTip(tr("Count records from the whole year, not just the trip's months."));
    m_lookFor = new QComboBox(this);
    m_lookFor->setObjectName(QStringLiteral("planLookFor"));
    m_lookFor->setToolTip(tr("What to look for: all life, a group, any taxon, or the species of one of your trees."));
    refillLookFor();

    m_header = new TabHeader(tr("Filter by common or scientific name…"), this);
    m_hideSeen = m_header->addToggle(tr("Hide seen"), tr("Leave out species you've ticked as seen in the Reference "
                                                         "Tree but not photographed yet."),
                                     false);
    m_includePhotographed = m_header->addToggle(
        tr("Photographed too"), tr("List the species you've already photographed as well, for better shots."), false);
    m_includePhotographed->setObjectName(QStringLiteral("planIncludePhotographed"));
    m_pinnedOnly = m_header->addToggle(tr("Pinned only"), tr("Only the targets you've pinned (K, or click the pin "
                                                             "column)."),
                                       false);
    m_pinnedOnly->setObjectName(QStringLiteral("planPinnedOnly"));
    m_showMap = m_header->addToggle(tr("Map"), tr("Show the place and the circle searched on a map; click it to "
                                                  "look somewhere else."),
                                    true);
    m_showMap->setObjectName(QStringLiteral("planShowMap"));
    m_atHotspots = m_header->addToggle(tr("At hotspots"), tr("Only the targets recorded at one or more of the "
                                                            "trip's hotspots."),
                                       false);
    m_atHotspots->setObjectName(QStringLiteral("planAtHotspots"));
    m_atHotspots->hide();
    m_lately = m_header->addToggle(tr("Seen lately"), tr("Only the birds reported on eBird near there in the last 30 days."),
                                   false);
    m_lately->setObjectName(QStringLiteral("planSeenLately"));
    m_rare = m_header->addToggle(tr("Rare"), tr("Only the birds eBird calls notable there: rare, or out of season."), false);
    m_rare->setObjectName(QStringLiteral("planRare"));
    m_ebirdToo = m_header->addToggle(tr("eBird's too"),
                                     tr("List the birds eBird has there and iNaturalist has no records of in those "
                                        "months as well, after the others. Rare ones are always listed."),
                                     true);
    m_ebirdToo->setObjectName(QStringLiteral("planEbirdToo"));
    for (QAbstractButton *chip : {m_lately, m_rare, m_ebirdToo}) {
        chip->hide();
        connect(chip, &QAbstractButton::toggled, this, &TargetsPage::fill);
    }
    connect(m_atHotspots, &QAbstractButton::toggled, this, &TargetsPage::fill);
    connect(m_hideSeen, &QAbstractButton::toggled, this, &TargetsPage::fill);
    connect(m_includePhotographed, &QAbstractButton::toggled, this, &TargetsPage::fill);
    connect(m_pinnedOnly, &QAbstractButton::toggled, this, &TargetsPage::fill);
    m_export = new QPushButton(tr("Export…"), this);
    m_export->setObjectName(QStringLiteral("planExport"));
    m_export->setToolTip(tr("Save the targets listed as a PDF checklist to print, or a spreadsheet (CSV)."));
    connect(m_export, &QPushButton::clicked, this, &TargetsPage::exportChosen);
    m_header->addWidget(m_export);
    connect(m_header->filter(), &QLineEdit::textChanged, this, &TargetsPage::fill);
    m_find = new QPushButton(tr("Find Targets"), this);
    m_find->setObjectName(QStringLiteral("planFind"));
    m_find->setDefault(true);
    connect(m_find, &QPushButton::clicked, this, &TargetsPage::findPlace);

    // Changing what's asked: saved in the plan, and asked again.
    connect(m_radius, &QSpinBox::editingFinished, this, [this] {
        if (m_plan && !m_loading && area().radiusKm != m_radius->value()) {
            edited();
            showPlaceOnMap();
            refreshPhotographed();   // the trip's photos: a bigger or smaller circle
            find();
        }
    });
    for (QDateEdit *d : {m_from, m_to})
        connect(d, &QDateEdit::editingFinished, this, [this] {
            if (!m_plan || m_loading)
                return;
            if (m_to->date() < m_from->date())
                m_to->setDate(m_from->date());
            const QList<int> before = m_plan->months();
            edited();
            if (m_plan->months() != before)
                find();
            else {
                refreshPhotographed();   // the trip's photos: other dates
            }
        });
    connect(m_anyTime, &QCheckBox::toggled, this, [this] {
        if (m_loading || !m_plan)
            return;
        edited();
        find();
    });
    // The months searched: the trip's (fixed on), and any others added.
    for (int m = 1; m <= 12; ++m) {
        auto *chip = new QToolButton(this);
        chip->setObjectName(QStringLiteral("planMonth%1").arg(m));
        chip->setText(QLocale().monthName(m, QLocale::ShortFormat));
        chip->setCheckable(true);
        chip->setProperty("chip", true);
        chip->setFocusPolicy(Qt::TabFocus);
        connect(chip, &QToolButton::clicked, this, [this, m, chip](bool on) {
            if (!m_plan || m_loading)
                return;
            if (m_plan->tripMonths().contains(m)) {   // the trip's: always searched
                const QSignalBlocker block(chip);
                chip->setChecked(true);
                return;
            }
            if (on && !m_plan->alsoMonths.contains(m)) {
                m_plan->alsoMonths << m;
                std::sort(m_plan->alsoMonths.begin(), m_plan->alsoMonths.end());
            } else if (!on) {
                m_plan->alsoMonths.removeAll(m);
            }
            edited();
            updateMonthChips();
            find();
        });
        m_monthChips << chip;
    }
    connect(m_lookFor, &QComboBox::activated, this, &TargetsPage::lookForChosen);

    auto *row = new QHBoxLayout;
    m_nearLabel = new QLabel(tr("Near:"), this);
    row->addWidget(m_nearLabel);
    row->addWidget(m_where, 1);
    m_withinLabel = new QLabel(tr("within"), this);
    row->addWidget(m_withinLabel);
    row->addWidget(m_radius);
    auto *row2 = new QHBoxLayout;
    m_datesLabel = new QLabel(tr("Trip dates:"), this);
    row2->addWidget(m_datesLabel);
    row2->addWidget(m_from);
    m_toLabel = new QLabel(tr("to"), this);
    row2->addWidget(m_toLabel);
    row2->addWidget(m_to);
    row2->addWidget(m_day);
    row2->addSpacing(12);
    row2->addWidget(new QLabel(tr("Look for:"), this));
    row2->addWidget(m_lookFor);
    row2->addStretch(1);
    row2->addWidget(m_find);
    auto *row3 = new QHBoxLayout;
    row3->setSpacing(4);
    auto *monthsLabel = new QLabel(tr("Search months:"), this);
    monthsLabel->setToolTip(tr("The months of any year iNaturalist's records are counted from: the trip's, and any "
                               "others you add."));
    row3->addWidget(monthsLabel);
    for (QToolButton *chip : std::as_const(m_monthChips))
        row3->addWidget(chip);
    row3->addSpacing(8);
    row3->addWidget(m_anyTime);
    row3->addStretch(1);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("planStatus"));
    m_status->setWordWrap(true);
    m_status->setProperty("keyHint", true);   // muted, under the header
    // eBird: what it said and when, its credit, and the button to ask it.
    m_ebirdRow = new QWidget(this);
    auto *ebirdLayout = new QHBoxLayout(m_ebirdRow);
    ebirdLayout->setContentsMargins(0, 0, 0, 0);
    m_ebirdLine = new QLabel(m_ebirdRow);
    m_ebirdLine->setObjectName(QStringLiteral("planEbirdLine"));
    m_ebirdLine->setProperty("keyHint", true);
    m_ebirdLine->setWordWrap(true);
    m_ebirdLine->setTextFormat(Qt::RichText);
    m_ebirdLine->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_ebirdLine->setOpenExternalLinks(true);
    m_ebirdButton = new QPushButton(m_ebirdRow);
    m_ebirdButton->setObjectName(QStringLiteral("planEbirdButton"));
    m_ebirdButton->setAutoDefault(false);
    connect(m_ebirdButton, &QPushButton::clicked, this, [this] {
        if (m_app.ebird().hasApiKey() && !m_ebirdKeyRefused) {
            checkEbird(true);
            return;
        }
        EbirdConnectDialog connectEbird(m_app, this);
        if (connectEbird.exec() == QDialog::Accepted)
            checkEbird(true);
    });
    ebirdLayout->addWidget(m_ebirdLine, 1);
    ebirdLayout->addWidget(m_ebirdButton, 0, Qt::AlignTop);
    m_ebirdRow->hide();
    m_reports = new QLabel(this);
    m_reports->setObjectName(QStringLiteral("planEbirdReports"));
    m_reports->setWordWrap(true);
    m_reports->setTextFormat(Qt::RichText);
    m_reports->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_reports->setOpenExternalLinks(true);
    m_reports->hide();
    m_birdTimer = new QTimer(this);   // not for each bird passed with the arrow keys
    m_birdTimer->setSingleShot(true);
    m_birdTimer->setInterval(500);
    connect(m_birdTimer, &QTimer::timeout, this, &TargetsPage::birdChosen);
    connect(&m_app, &Application::ebirdApiKeyChanged, this, [this] {
        m_ebirdKeyRefused = false;
        m_ebirdProblem.clear();
        updateEbirdLine();
    });
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("planTargets"));
    m_tree->setColumnCount(PinColumn + 1);
    m_tree->setHeaderLabels({tr("Records nearby"), tr("Species"), tr("You"), tr("On the trip"), tr("Seen lately"),
                             tr("Hotspots"),
                             QString()});
    m_tree->headerItem()->setToolTip(HotspotColumn, tr("The trip's hotspots (by number) where it's recorded too"));
    m_tree->headerItem()->setToolTip(LatelyColumn, tr("Last reported on eBird in the last 30 days, and how far from the middle"));
    m_tree->headerItem()->setIcon(PinColumn, icons::icon(icons::Id::Pin));
    m_tree->headerItem()->setToolTip(PinColumn, tr("Pinned: the ones you most want (K pins the selected)"));
    m_tree->header()->moveSection(PinColumn, 0);   // first, where it's easy to click
    m_tree->setItemDelegateForColumn(NameColumn, new TargetNameDelegate(&m_app.photoCache(), m_tree));
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setUniformRowHeights(true);
    m_tree->installEventFilter(this);   // K
    connect(&m_app.photoCache(), &net::PhotoCache::ready, m_tree->viewport(), qOverload<>(&QWidget::update));
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int column) {
        if (column == PinColumn)
            togglePins({item->data(NameColumn, kInatIdRole).toLongLong()});
    });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &TargetsPage::updateMonthBars);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] {
        showReports();
        m_birdTimer->start();
    });
    m_tree->headerItem()->setToolTip(YouColumn, tr("How many photos you have of it, anywhere"));
    m_tree->headerItem()->setToolTip(TripColumn, tr("Photographed between the trip's dates, within the circle"));
    m_tree->setRootIsDecorated(false);
    m_tree->setSortingEnabled(true);
    m_tree->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    m_tree->header()->setStretchLastSection(false);   // the names get the room, not On the trip
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        if (!isExporting())   // exporting: the plan stays on show
            emit showTaxon(item->data(NameColumn, kInatIdRole).toLongLong());
    });
    connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *item = m_tree->itemAt(pos);
        if (!item)
            return;
        const qint64 id = item->data(NameColumn, kInatIdRole).toLongLong();
        QList<qint64> chosen;
        for (QTreeWidgetItem *i : m_tree->selectedItems())
            chosen << i->data(NameColumn, kInatIdRole).toLongLong();
        if (!chosen.contains(id))
            chosen = {id};
        QMenu menu(this);
        const bool pinned = isPinned(id);
        menu.addAction(pinned ? tr("Unpin") : tr("Pin"), this, [this, chosen] { togglePins(chosen); })
            ->setEnabled(!isExporting() && id > 0);
        menu.addSeparator();
        if (m_inOpenTree && m_inOpenTree(id))
            menu.addAction(tr("Show in the Reference Tree"), this, [this, id] { emit showTaxon(id); })
                ->setEnabled(!isExporting());
        if (const QString code = item->data(NameColumn, kEbirdCodeRole).toString(); !code.isEmpty())
            menu.addAction(tr("Open on eBird"), this, [code] {
                QDesktopServices::openUrl(QUrl(net::ebirdSpeciesUrl(code)));
            });
        auto *onInat = menu.addAction(tr("Open on iNaturalist"), this, [id] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/taxa/%1").arg(id)));
        });
        onInat->setEnabled(id > 0);   // a bird only eBird has, not looked up yet
        if (const Area a = area(); a.known && id > 0) {
            menu.addAction(tr("Show Records Near Here on iNaturalist"), this, [a, id] {
                const QString where = a.placeId > 0 ? QStringLiteral("place_id=%1").arg(a.placeId)
                                                    : QStringLiteral("lat=%1&lng=%2&radius=%3")
                                                          .arg(a.latitude, 0, 'f', 5)
                                                          .arg(a.longitude, 0, 'f', 5)
                                                          .arg(a.radiusKm);
                QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/observations?"
                                                              "taxon_id=%1&%2&verifiable=true")
                                                   .arg(id)
                                                   .arg(where)));
            });
        }
        menu.addSeparator();
        menu.addAction(isExporting() ? tr("Stop Exporting") : tr("Export…"), this, &TargetsPage::exportChosen);
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });

    // The place and its circle; a click looks there instead.
    m_map = new LocationPickerMap(m_app.tileCache(), m_app.satelliteTileCache(), this);
    m_map->setObjectName(QStringLiteral("planMap"));
    m_map->setMinimumHeight(150);
    connect(m_map, &LocationPickerMap::pinMoved, this, [this](double lat, double lon) {
        if (!m_plan)
            return;
        const QString at = QStringLiteral("%1, %2").arg(lat, 0, 'f', 4).arg(lon, 0, 'f', 4);
        placeFound(lat, lon, at, tr("At %1 (chosen on the map)").arg(at));
    });
    connect(m_showMap, &QAbstractButton::toggled, m_map, &QWidget::setVisible);
    m_map->installEventFilter(this);   // fitted to the circle again as it's resized
    m_monthBars = new MonthBars(this);
    m_monthBars->setToolTip(tr("iNaturalist's records of it near the place, by month (any year); the trip's months "
                               "are highlighted."));

    m_more = new QPushButton(this);
    m_more->setObjectName(QStringLiteral("planMore"));
    m_more->hide();
    connect(m_more, &QPushButton::clicked, this, [this] { find(m_pagesFetched + 1); });

    // With nothing to list: why, and the next step.
    m_card = new EmptyCard(this);
    m_choosePlace = m_card->addButton(tr("Choose a Place…"));
    connect(m_choosePlace, &QPushButton::clicked, this, [this] {
        m_where->setFocus(Qt::OtherFocusReason);
        m_where->selectAll();
    });
    m_showSeen = m_card->addButton(tr("Show Seen"));
    connect(m_showSeen, &QPushButton::clicked, this, [this] { m_hideSeen->setChecked(false); });
    m_showPhotographed = m_card->addButton(tr("Show Photographed"));
    connect(m_showPhotographed, &QPushButton::clicked, this, [this] { m_includePhotographed->setChecked(true); });
    m_clearSearch = m_card->addButton(tr("Clear Filter"));
    connect(m_clearSearch, &QPushButton::clicked, m_header->filter(), &QLineEdit::clear);
    m_body = new QStackedWidget(this);
    m_body->addWidget(m_tree);
    m_body->addWidget(m_card);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(row);
    layout->addLayout(row2);
    layout->addLayout(row3);
    layout->addWidget(m_place);
    layout->addWidget(m_header);
    layout->addWidget(m_status);
    layout->addWidget(m_ebirdRow);
    auto *split = new QSplitter(Qt::Vertical, this);
    split->setObjectName(QStringLiteral("planMapSplit"));
    split->setChildrenCollapsible(false);
    split->addWidget(m_map);
    split->addWidget(m_body);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({220, 400});
    layout->addWidget(split, 1);
    layout->addWidget(m_more, 0, Qt::AlignLeft);
    setPlan(std::nullopt);
}

void TargetsPage::setCardActions(QAction *newPlan)
{
    m_newPlan = newPlan ? m_card->addButton(newPlan) : nullptr;
    updateCard();
}

bool TargetsPage::isCardShown() const
{
    return m_body->currentWidget() == m_card;
}

void TargetsPage::refillLookFor()
{
    const QString current = m_plan ? m_plan->lookFor : QString();
    const QSignalBlocker block(m_lookFor);
    m_lookFor->clear();
    m_lookFor->addItem(tr("All life"), QString());
    for (const Group &g : groups())
        m_lookFor->addItem(tr(g.name), plan::TripPlan::taxonLookFor(g.inatId, QString::fromLatin1(g.name)));
    // A taxon chosen with Any taxon...: its own row.
    if (m_plan && m_plan->lookForTaxon() > 0 && m_lookFor->findData(current) < 0) {
        bool group = false;
        for (const Group &g : groups())
            group = group || g.inatId == m_plan->lookForTaxon();
        if (!group)
            m_lookFor->addItem(m_plan->lookForName(), current);
    }
    m_lookFor->addItem(tr("Any taxon…"), kAnyTaxon);
    if (m_app.database().isOpen()) {
        QSqlQuery q(QSqlDatabase::database(m_app.database().connectionName(), false));
        if (q.exec(QStringLiteral("SELECT id, name FROM project ORDER BY name"))) {
            bool first = true;
            while (q.next()) {
                if (first)
                    m_lookFor->insertSeparator(m_lookFor->count());
                first = false;
                m_lookFor->addItem(tr("Tree: %1").arg(q.value(1).toString()),
                                   plan::TripPlan::treeLookFor(q.value(0).toInt()));
            }
        }
    }
    // A group is saved with its English name: matched by the id.
    int index = m_lookFor->findData(current);
    if (index < 0 && m_plan && m_plan->lookForTaxon() > 0)
        for (int i = 0; i < m_lookFor->count() && index < 0; ++i)
        {
            plan::TripPlan item;
            item.lookFor = m_lookFor->itemData(i).toString();
            if (item.lookForTaxon() == m_plan->lookForTaxon())
                index = i;
        }
    m_lookFor->setCurrentIndex(std::max(0, index));
}

void TargetsPage::lookForChosen()
{
    if (!m_plan)
        return;
    QString lookFor = m_lookFor->currentData(kLookForRole).toString();
    if (lookFor == kAnyTaxon) {
        TaxonPickerDialog picker(m_app.database().connectionName(), this);
        qint64 id = 0;
        if (picker.exec() == QDialog::Accepted)
            id = picker.chosenTaxonInatId();
        if (id <= 0) {
            refillLookFor();   // back to what it was
            return;
        }
        const QHash<qint64, taxonomy::Taxon> taxa =
            taxonomy::TaxonomyStore(m_app.database().connectionName()).taxaByInatIds({id});
        const taxonomy::Taxon t = taxa.value(id);
        const QString name = t.name.isEmpty() ? QString::number(id)
                             : t.commonName.isEmpty() ? t.name
                                                      : QStringLiteral("%1 (%2)").arg(t.commonName, t.name);
        lookFor = plan::TripPlan::taxonLookFor(id, name);
    }
    if (lookFor == m_plan->lookFor)
        return;
    m_plan->lookFor = lookFor;
    refillLookFor();
    edited();
    find();
}

void TargetsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refillLookFor();   // the trees may have changed
    // eBird isn't asked while the page is out of sight. Once the window is up:
    // reading the key from the keychain runs an event loop, which mustn't
    // happen in the middle of showing it.
    QTimer::singleShot(0, this, [this] {
        m_app.ebird();
        m_ebirdReady = true;
        if (!m_ebirdRun)
            afterFind();
    });
}

void TargetsPage::setPlan(const std::optional<plan::TripPlan> &plan, int hotspot)
{
    // Another plan (or this one reloaded): an export running is dropped.
    if (isExporting()) {
        m_exportFile.clear();
        if (m_exportMapper)
            m_exportMapper->deleteLater();
        m_exportMapper = nullptr;
        setExporting(false);
    }
    stopFetchingMonths(false);
    stopFetchingHotspots(false);
    m_plan = plan;
    m_hotspot = m_plan && hotspot >= 0 && hotspot < m_plan->hotspots.size() ? hotspot : -1;
    ++m_generation;   // an answer for the last plan is dropped
    m_ebirdRun = 0;
    m_ebirdProblem.clear();
    m_extras.clear();
    m_codes.clear();
    m_sightings.clear();
    m_results.clear();
    m_total = 0;
    m_pagesFetched = 0;
    m_outsideTree = 0;
    m_searched = false;
    m_statusNote.clear();
    m_find->setEnabled(true);
    m_tree->clear();
    m_loading = true;
    const bool on = m_plan.has_value();
    for (QWidget *w : std::initializer_list<QWidget *>{m_where, m_radius, m_from, m_to, m_day, m_anyTime, m_lookFor,
                                                       m_find})
        w->setEnabled(on);
    const QDate today = QDate::currentDate();
    if (const plan::Hotspot *h = currentHotspot()) {
        m_where->setText(h->isPlace() ? h->name : QStringLiteral("%1, %2").arg(h->latitude, 0, 'f', 4).arg(h->longitude, 0, 'f', 4));
        m_where->setEnabled(!h->isPlace());
        m_radius->setValue(h->radiusKm);
        m_place->setText(h->isPlace() ? tr("%1, a hotspot of %2: iNaturalist's place, inside its boundary.")
                                            .arg(h->name, m_plan->name)
                         : h->isEbird() ? tr("%1, a hotspot of %2, from <a href=\"%3\">eBird.org</a>.")
                                              .arg(h->name.toHtmlEscaped(), m_plan->name.toHtmlEscaped(),
                                                   net::ebirdHotspotUrl(h->ebirdId))
                                        : tr("%1, a hotspot of %2: click the map to move it.").arg(h->name, m_plan->name));
        const QDate first = m_plan->from.isValid() ? m_plan->from : today;
        const QDate last = m_plan->to.isValid() && m_plan->to >= first ? m_plan->to : first.addYears(1);
        m_day->setDateRange(first.addDays(-1), last);   // the minimum: Any day
        m_day->setDate(h->day.isValid() && h->day >= first && h->day <= last ? h->day : first.addDays(-1));
        m_from->setDate(first);
        m_to->setDate(m_plan->to.isValid() ? m_plan->to : first);
        m_anyTime->setChecked(m_plan->anyTime);
    } else if (m_plan) {
        m_where->setText(m_plan->placeLabel);
        m_place->setText(m_plan->hasPlace ? tr("At %1, %2").arg(m_plan->latitude, 0, 'f', 4).arg(m_plan->longitude, 0, 'f', 4)
                                          : QString());
        m_radius->setValue(m_plan->radiusKm);
        m_from->setDate(m_plan->from.isValid() ? m_plan->from : today);
        m_to->setDate(m_plan->to.isValid() ? m_plan->to : m_from->date());
        m_anyTime->setChecked(m_plan->anyTime);
    } else {
        m_where->clear();
        m_place->clear();
        m_anyTime->setChecked(false);
    }
    showHotspotInputs();
    refillLookFor();
    updateMonthChips();
    m_loading = false;
    showPlaceOnMap();
    m_monthBars->setHighlighted(m_plan ? m_plan->months() : QList<int>{});
    m_monthBars->setMessage(tr("Select a species to see when it's recorded there."));
    refreshPhotographed();
    if (area().known)
        find();
    else
        fill();
}

void TargetsPage::showHotspotInputs()
{
    const plan::Hotspot *h = currentHotspot();
    m_nearLabel->setText(h ? tr("Hotspot:") : tr("Near:"));
    m_datesLabel->setText(h ? tr("Day:") : tr("Trip dates:"));
    for (QWidget *w : std::initializer_list<QWidget *>{m_from, m_toLabel, m_to})
        w->setVisible(!h);
    m_day->setVisible(h);
    // A park keeps its boundary: no radius to set.
    m_radius->setVisible(!h || !h->isPlace());
    m_withinLabel->setVisible(!h || !h->isPlace());
    m_tree->headerItem()->setText(TripColumn, h ? tr("On the visit") : tr("On the trip"));
    m_tree->headerItem()->setToolTip(TripColumn, h ? tr("Photographed there on its day (or the trip's dates)")
                                                   : tr("Photographed between the trip's dates, within the circle"));
}

plan::Hotspot *TargetsPage::currentHotspot()
{
    return m_plan && m_hotspot >= 0 && m_hotspot < m_plan->hotspots.size() ? &m_plan->hotspots[m_hotspot] : nullptr;
}

const plan::Hotspot *TargetsPage::currentHotspot() const
{
    return m_plan && m_hotspot >= 0 && m_hotspot < m_plan->hotspots.size() ? &m_plan->hotspots.at(m_hotspot) : nullptr;
}

TargetsPage::Area TargetsPage::area() const
{
    Area a;
    if (const plan::Hotspot *h = currentHotspot()) {
        a.known = true;
        a.latitude = h->latitude;
        a.longitude = h->longitude;
        a.radiusKm = h->radiusKm;
        a.placeId = h->placeId;
        a.label = h->name;
    } else if (m_plan && m_plan->hasPlace) {
        a.known = true;
        a.latitude = m_plan->latitude;
        a.longitude = m_plan->longitude;
        a.radiusKm = m_plan->radiusKm;
        a.label = m_plan->placeLabel;
    }
    return a;
}

QList<qint64> &TargetsPage::pins()
{
    if (plan::Hotspot *h = currentHotspot())
        return h->pinned;
    return m_plan->pinned;
}

bool TargetsPage::isPinned(qint64 id) const
{
    if (const plan::Hotspot *h = currentHotspot())
        return h->pinned.contains(id);
    return m_plan && m_plan->pinned.contains(id);
}

QList<MapOverlay> TargetsPage::hotspotOverlays() const
{
    QList<MapOverlay> out;
    if (!m_plan)
        return out;
    for (int i = 0; i < m_plan->hotspots.size(); ++i) {
        const plan::Hotspot &h = m_plan->hotspots.at(i);
        MapOverlay o;
        o.latitude = h.latitude;
        o.longitude = h.longitude;
        o.radiusKm = h.radiusKm;
        o.label = QString::number(m_plan->hotspotNumber(i));
        o.strong = i == m_hotspot;
        if (h.isPlace())
            if (const auto it = m_outlines.constFind(h.placeId); it != m_outlines.constEnd())
                o.rings = it->rings;
        out << o;
    }
    return out;
}

QList<MapOverlay> TargetsPage::mapOverlays() const
{
    QList<MapOverlay> out = hotspotOverlays();
    const QTreeWidgetItem *item = m_tree->currentItem();
    const QString code = item ? item->data(NameColumn, kEbirdCodeRole).toString() : QString();
    const QList<net::EbirdReport> reports = code.isEmpty() ? QList<net::EbirdReport>{} : m_birdReports.value(reportsKey(code));
    // The newest last, over the others.
    for (qsizetype i = reports.size() - 1; i >= 0; --i) {
        MapOverlay o;
        o.latitude = reports.at(i).latitude;
        o.longitude = reports.at(i).longitude;
        o.dot = true;
        o.strong = i == 0;
        out << o;
    }
    return out;
}

const geo::GeoShape *TargetsPage::outlineOf(qint64 placeId)
{
    if (placeId <= 0)
        return nullptr;
    if (const auto it = m_outlines.constFind(placeId); it != m_outlines.constEnd())
        return &*it;
    if (const auto shape = geo::parseGeoJsonShape(plan::placeOutline(placeId))) {
        m_outlines.insert(placeId, *shape);
        return &m_outlines[placeId];
    }
    // Not kept: asked for once, then drawn and counted again.
    if (!m_outlinesAsked.contains(placeId)) {
        m_outlinesAsked.insert(placeId);
        QPointer<TargetsPage> self(this);
        m_app.inat().fetchPlaces({placeId}, [self, placeId](net::Outcome<QList<taxonomy::Place>> out) {
            if (!self || !out.ok() || out.value.isEmpty() || out.value.first().geometryGeoJson.isEmpty())
                return;
            plan::keepPlaceOutline(placeId, out.value.first().geometryGeoJson);
            if (const auto shape = geo::parseGeoJsonShape(out.value.first().geometryGeoJson)) {
                self->m_outlines.insert(placeId, *shape);
                self->m_map->setOverlays(self->mapOverlays());
                if (self->area().placeId == placeId)
                    self->refreshPhotographed();
            }
        });
    }
    return nullptr;
}

qint64 TargetsPage::lookForRoot() const
{
    if (!m_plan)
        return 0;
    const int tree = m_plan->lookForTree();
    return tree > 0 ? taxonomy::TaxonomyStore(m_app.database().connectionName()).projectRootTaxonInatId(tree).value_or(0)
                    : m_plan->lookForTaxon();
}

void TargetsPage::edited()
{
    if (!m_plan || m_loading)
        return;
    if (plan::Hotspot *h = currentHotspot()) {
        if (!h->isPlace())
            h->radiusKm = m_radius->value();
        h->day = m_day->date() > m_day->minimumDate() ? m_day->date() : QDate();
    } else {
        m_plan->radiusKm = m_radius->value();
        m_plan->from = m_from->date();
        m_plan->to = m_to->date();
    }
    m_plan->anyTime = m_anyTime->isChecked();
    m_monthBars->setHighlighted(m_plan->months());
    updateMonthChips();
    emit planEdited(*m_plan);
}

void TargetsPage::updateMonthChips()
{
    const QList<int> trip = m_plan ? m_plan->tripMonths() : QList<int>{};
    // Dates a year or more apart: every month already.
    const bool wholeYear = m_plan && trip.isEmpty() && m_plan->from.isValid() && m_plan->to.isValid();
    const bool any = m_plan && (m_plan->anyTime || wholeYear);
    const QLocale locale;
    for (int m = 1; m <= 12; ++m) {
        QToolButton *chip = m_monthChips.at(m - 1);
        const bool ofTrip = trip.contains(m);
        const QSignalBlocker block(chip);
        chip->setChecked(m_plan && (any || ofTrip || m_plan->alsoMonths.contains(m)));
        chip->setEnabled(m_plan && !any && !isExporting());
        QFont font = chip->font();
        font.setBold(ofTrip && !any);   // the trip's own
        chip->setFont(font);
        const QString name = locale.monthName(m);
        chip->setToolTip(!m_plan  ? QString()
                         : any    ? tr("Every month is searched.")
                         : ofTrip ? tr("%1: the trip's month, always searched.").arg(name)
                                  : tr("Search %1 too: species recorded then count as well.").arg(name));
    }
}

bool TargetsPage::tripStarted() const
{
    if (!m_plan || !area().known)
        return false;
    if (const plan::Hotspot *h = currentHotspot(); h && h->day.isValid())
        return h->day <= QDate::currentDate();
    return m_plan->from.isValid() && m_plan->from <= QDate::currentDate();
}

int TargetsPage::photosBefore(qint64 species) const
{
    return m_photos.value(species) - m_tripPhotos.value(species);
}

void TargetsPage::refreshPhotographed()
{
    m_photos.clear();
    m_tripPhotos.clear();
    if (m_app.database().isOpen()) {
        const QString connection = m_app.database().connectionName();
        m_photos = coverage::photographedSpecies(connection);
        if (tripStarted()) {
            const Area a = area();
            coverage::PhotoFilter trip;
            trip.from = m_plan->from;
            trip.to = m_plan->to.isValid() ? m_plan->to : m_plan->from;
            if (const plan::Hotspot *h = currentHotspot(); h && h->day.isValid())
                trip.from = trip.to = h->day;
            trip.area = plan::boxAround(a.latitude, a.longitude, a.radiusKm);
            // A park: inside its boundary (until it's in, roughly its circle).
            const geo::GeoShape *shape = a.placeId > 0 ? outlineOf(a.placeId) : nullptr;
            if (shape)
                trip.area.reset();
            m_tripPhotos = coverage::photographedSpecies(
                connection, trip,
                shape ? std::nullopt : std::optional(coverage::Circle{a.latitude, a.longitude, double(a.radiusKm)}),
                shape);
        }
    }
    fill();
}

void TargetsPage::updateCard()
{
    const QString search = m_header->filter()->text().trimmed();
    bool card = true;
    if (!m_plan) {
        m_card->setMessage(tr("Plan a trip"),
                           tr("A plan is a place, how far around it, and your dates: the planner asks iNaturalist "
                              "what's been recorded there in those months that you haven't photographed yet. "
                              "Each plan is a trip too, for Taken above the reference tree."),
                           m_newPlan ? QList<QPushButton *>{m_newPlan} : QList<QPushButton *>{});
    } else if (!area().known) {
        m_card->setMessage(tr("Where are you going?"),
                           tr("Type a place, coordinates or a saved place above, or click the map: the planner lists "
                              "what you could photograph there, the most recorded first."),
                           {m_choosePlace});
    } else if (m_searched && m_results.isEmpty() && m_extras.isEmpty()) {
        m_card->setMessage(tr("Nothing recorded there"),
                           tr("iNaturalist has no records near %1 of what you're looking for, in those months. "
                              "Try further out, another month, or more to look for.")
                               .arg(area().label.toHtmlEscaped()));
    } else if (m_searched && m_tree->topLevelItemCount() == 0 && search.isEmpty()
               && ((m_lately->isVisibleTo(this) && m_lately->isChecked()) || (m_rare->isVisibleTo(this) && m_rare->isChecked()))) {
        m_card->setMessage(m_rare->isChecked() ? tr("No rare birds reported") : tr("None seen lately"),
                           tr("eBird has no such reports near there in the last 30 days of what's listed. Turn off "
                              "<b>%1</b> to see the other targets.")
                               .arg(m_rare->isChecked() ? m_rare->text() : m_lately->text()));
    } else if (!m_results.isEmpty() && m_tree->topLevelItemCount() == 0 && search.isEmpty()) {
        QList<QPushButton *> buttons;
        if (!m_includePhotographed->isChecked())
            buttons << m_showPhotographed;
        if (m_hideSeen->isChecked())
            buttons << m_showSeen;
        m_card->setMessage(tr("Nothing left to find there"),
                           tr("You've photographed every species recorded there, or ticked it as seen."), buttons);
    } else if (!m_results.isEmpty() && m_tree->topLevelItemCount() == 0) {
        m_card->setMessage(tr("No species match \u201C%1\u201D").arg(search), {}, {m_clearSearch});
    } else if (!m_searched) {
        // Asking iNaturalist: the empty list, with the status above it.
        card = false;
        m_card->clear();
    } else {
        card = false;
        m_card->clear();
    }
    const bool was = isCardShown();
    m_body->setCurrentWidget(card ? static_cast<QWidget *>(m_card) : m_tree);
    const int shown = m_tree->topLevelItemCount();
    const int all = int(m_results.size() + m_extras.size());
    m_header->setCount(all == 0 ? tr("No targets") : tr("%n target(s)", nullptr, shown),
                       shown < all ? tr("\u00B7 %1 hidden").arg(all - shown) : QString());
    const int left = m_total - int(m_results.size()) - m_outsideTree;
    m_more->setVisible(m_searched && m_pagesFetched * kPerPage < m_total && left > 0);
    m_more->setText(tr("Look at the Next %1 Species").arg(std::min(kPerPage, std::max(0, m_total - m_pagesFetched * kPerPage))));
    if (was != card)
        emit cardShown(card);
}

bool TargetsPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_map && event->type() == QEvent::Resize && area().known) {
        const Area a = area();
        const geo::GeoBox b = plan::boxAround(a.latitude, a.longitude, a.radiusKm);
        m_map->fitTo(b.swLat, b.swLng, b.neLat, b.neLng);
    }
    if (watched == m_tree && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_K && !(key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            QList<qint64> ids;
            for (QTreeWidgetItem *item : m_tree->selectedItems())
                ids << item->data(NameColumn, kInatIdRole).toLongLong();
            if (ids.isEmpty() && m_tree->currentItem())
                ids << m_tree->currentItem()->data(NameColumn, kInatIdRole).toLongLong();
            togglePins(ids);
            return true;
        }
    }
    if (watched == m_where && event->type() == QEvent::FocusIn) {
        QStringList names;
        for (const geo::SavedPlace &p : geo::parseSavedPlaces(m_app.settings().savedPlaces()))
            names << p.name;
        m_savedNames->setStringList(names);
    }
    return QWidget::eventFilter(watched, event);
}

void TargetsPage::findPlace()
{
    if (!m_plan)
        return;
    // A park's hotspot: its boundary is the place.
    if (const plan::Hotspot *h = currentHotspot(); h && h->isPlace()) {
        edited();
        find();
        return;
    }
    QString text = m_where->text().trimmed();
    if (text.isEmpty()) {
        m_place->setText(tr("Type a place, or paste coordinates."));
        return;
    }
    // Already found: ask again (the radius or dates may have changed).
    if (!currentHotspot() && m_plan->hasPlace && text == m_plan->placeLabel) {
        edited();
        find();
        return;
    }
    // A place saved from the map: its middle, out to its corners.
    if (text.startsWith(QLatin1String("place:"), Qt::CaseInsensitive))
        text = text.mid(6).trimmed();
    if (const auto saved = geo::findSavedPlace(geo::parseSavedPlaces(m_app.settings().savedPlaces()), text)) {
        const geo::GeoBox &b = saved->box;
        const double midLat = (b.swLat + b.neLat) / 2.0;
        const double midLng = (b.swLng + b.neLng) / 2.0;
        const double northKm = std::abs(b.neLat - b.swLat) * 111.32;
        const double eastKm = std::abs(b.neLng - b.swLng) * 111.32 * std::cos(qDegreesToRadians(midLat));
        m_radius->setValue(qBound(1, int(std::ceil(std::hypot(northKm, eastKm) / 2.0)), m_radius->maximum()));
        placeFound(midLat, midLng, saved->name, tr("%1 (saved place)").arg(saved->name));
        return;
    }
    if (const std::optional<QPointF> at = geo::parseLatLon(text)) {   // parseLatLon: x = longitude
        placeFound(at->y(), at->x(), text, tr("At %1, %2").arg(at->y(), 0, 'f', 4).arg(at->x(), 0, 'f', 4));
        return;
    }
    m_place->setText(tr("Finding %1…").arg(text));
    QPointer<TargetsPage> self(this);
    const int generation = m_generation;
    m_app.geocoder().search(text, [self, text, generation](net::Outcome<QList<net::geocode::Place>> out) {
        if (!self || generation != self->m_generation || !self->m_plan)
            return;
        if (!out.ok() || out.value.isEmpty()) {
            self->m_place->setText(out.ok() ? tr("Nothing found for “%1”.").arg(text)
                                            : tr("The place couldn't be looked up (%1).").arg(out.error));
            return;
        }
        const net::geocode::Place &p = out.value.first();
        self->placeFound(p.latitude, p.longitude, text, p.name);
    });
}

void TargetsPage::placeFound(double latitude, double longitude, const QString &label, const QString &note)
{
    if (!m_plan)
        return;
    if (plan::Hotspot *h = currentHotspot()) {
        if (h->isPlace()) {
            m_place->setText(tr("%1 is iNaturalist's place, searched inside its boundary: add another hotspot to "
                                "look somewhere else.")
                                 .arg(h->name));
            return;
        }
        h->latitude = latitude;
        h->longitude = longitude;
        h->ebirdId.clear();   // somewhere else now: a circle of your own
        const QSignalBlocker block(m_where);
        m_where->setText(QStringLiteral("%1, %2").arg(latitude, 0, 'f', 4).arg(longitude, 0, 'f', 4));
    } else {
        m_plan->hasPlace = true;
        m_plan->latitude = latitude;
        m_plan->longitude = longitude;
        m_plan->placeLabel = label;
        const QSignalBlocker block(m_where);
        m_where->setText(label);
    }
    m_place->setText(note);
    edited();
    showPlaceOnMap();
    refreshPhotographed();
    find();
}

void TargetsPage::showPlaceOnMap()
{
    const Area a = area();
    if (m_plan && m_plan->hasPlace)
        m_map->setCircle(m_plan->latitude, m_plan->longitude, m_plan->radiusKm);
    else
        m_map->setCircle(0, 0, 0);
    for (const plan::Hotspot &h : m_plan ? m_plan->hotspots : QList<plan::Hotspot>{})
        if (h.isPlace())
            outlineOf(h.placeId);
    m_map->setOverlays(mapOverlays());
    if (!a.known) {
        m_map->clearPin();
        return;
    }
    m_map->setPin(a.latitude, a.longitude);
    geo::GeoBox b = plan::boxAround(a.latitude, a.longitude, a.radiusKm);
    // A park: its boundary, once it's known.
    if (const auto it = m_outlines.constFind(a.placeId); a.placeId > 0 && it != m_outlines.constEnd()) {
        bool first = true;
        for (const QList<QPointF> &ring : it->rings)
            for (const QPointF &p : ring) {
                if (first) {
                    b.swLng = b.neLng = p.x();
                    b.swLat = b.neLat = p.y();
                    first = false;
                }
                b.swLng = std::min(b.swLng, p.x());
                b.neLng = std::max(b.neLng, p.x());
                b.swLat = std::min(b.swLat, p.y());
                b.neLat = std::max(b.neLat, p.y());
            }
    }
    m_map->fitTo(b.swLat, b.swLng, b.neLat, b.neLng);
}

void TargetsPage::find(int page)
{
    const Area a = area();
    if (!m_plan || !a.known || !m_app.database().isOpen()) {
        fill();
        return;
    }
    m_ebirdRun = 0;   // what it's compared with is about to change
    if (page <= 1) {
        m_results.clear();
        m_extras.clear();
        m_total = 0;
        m_pagesFetched = 0;
        m_outsideTree = 0;
        m_searched = false;
        m_tree->clear();
    }
    const int tree = m_plan->lookForTree();
    const qint64 root = lookForRoot();
    const int generation = ++m_generation;
    m_statusNote = tr("Asking iNaturalist…");
    updateStatus();
    updateCard();
    m_find->setEnabled(false);
    m_more->setEnabled(false);
    QPointer<TargetsPage> self(this);
    auto answered = [self, generation, tree, page](net::Outcome<net::SpeciesCountsPage> out) {
        if (!self || generation != self->m_generation)
            return;
        self->m_find->setEnabled(true);
        self->m_more->setEnabled(true);
        if (!out.ok()) {
            self->m_statusNote = tr("iNaturalist couldn't be asked: %1").arg(out.error);
            self->updateStatus();
            self->updateCard();
            self->updateEbirdLine();
            return;
        }
        self->m_statusNote.clear();
        QSet<qint64> inTree;
        if (tree > 0) {
            const QList<qint64> ids =
                taxonomy::TaxonomyStore(self->m_app.database().connectionName()).projectTaxonInatIds(tree);
            inTree = QSet<qint64>(ids.cbegin(), ids.cend());
        }
        for (const net::SpeciesCount &c : std::as_const(out.value.results)) {
            if (tree > 0 && !inTree.contains(c.taxon.inatId)) {
                ++self->m_outsideTree;
                continue;
            }
            Target t;
            t.count = c;
            // A subspecies counts for its species: the last of its ancestors.
            const bool below = c.taxon.rankLevel && *c.taxon.rankLevel < 10 && !c.ancestorIds.isEmpty();
            t.species = below ? c.ancestorIds.last() : c.taxon.inatId;
            self->m_results << t;
        }
        self->m_total = out.value.totalResults;
        self->m_pagesFetched = page;
        self->m_searched = true;
        self->joinEbird();
        self->fill();
        // The trip's list: which hotspots have each, as they're asked.
        if (self->m_hotspot < 0 && !self->m_plan->hotspots.isEmpty() && !self->isExporting())
            self->fetchHotspotLists();
        self->afterFind();
    };
    if (a.placeId > 0)
        m_app.inat().speciesCountsInPlace(root, a.placeId, m_plan->months(), page, kPerPage, answered);
    else
        m_app.inat().speciesCountsNear(root, a.latitude, a.longitude, a.radiusKm, m_plan->months(), page, kPerPage,
                                       answered);
}

void TargetsPage::updateStatus()
{
    QString text = m_statusNote;
    if (text.isEmpty() && m_searched && m_plan) {
        int photographed = 0, onTrip = 0;
        for (const Target &t : std::as_const(m_results)) {
            if (photosBefore(t.species) > 0)
                ++photographed;
            else if (m_tripPhotos.value(t.species) > 0)
                ++onTrip;
        }
        const int fresh = int(m_results.size()) - photographed;
        text = tr("%n species recorded there", nullptr, int(m_results.size()));
        if (photographed > 0)
            text += m_includePhotographed->isChecked()
                        ? tr("; you've photographed %n of them", nullptr, photographed)
                        : tr("; %n you've photographed are left out", nullptr, photographed);
        if (m_outsideTree > 0)
            text += tr(" (%n more aren't in the tree)", nullptr, m_outsideTree);
        text += QStringLiteral(".");
        if (tripStarted())
            text += QLatin1Char(' ') + tr("On the trip you photographed %1 of the %n target(s).", nullptr, fresh).arg(onTrip);
        if (m_total > m_pagesFetched * kPerPage)
            text += QLatin1Char(' ')
                    + tr("Only the %1 most recorded of %2 were looked at.").arg(m_pagesFetched * kPerPage).arg(m_total);
        if (m_hotspot < 0 && !m_plan->hotspots.isEmpty()) {
            int asked = 0;
            for (int i = 0; i < m_plan->hotspots.size(); ++i)
                asked += m_hotspotSpecies.contains(m_plan->searchKey(i)) ? 1 : 0;
            text += QLatin1Char(' ') + (asked < m_plan->hotspots.size()
                                            ? tr("Hotspots: %1 of %2 checked.").arg(asked).arg(m_plan->hotspots.size())
                                            : tr("Hotspots: all %n checked.", nullptr, asked));
        }
    }
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty() && area().known);
}

void TargetsPage::fill()
{
    // The one chosen stays chosen, and the order as it was.
    const QTreeWidgetItem *was = m_tree->currentItem();
    const qint64 chosen = was ? was->data(NameColumn, kInatIdRole).toLongLong() : 0;
    const QString chosenCode = was ? was->data(NameColumn, kEbirdCodeRole).toString() : QString();
    const int sortedBy = m_tree->sortColumn();
    const Qt::SortOrder order = m_tree->header()->sortIndicatorOrder();
    m_tree->setSortingEnabled(false);
    m_tree->clear();
    const QSet<qint64> seen = m_results.isEmpty() ? QSet<qint64>{}
                                                  : catalogue::SeenStore(m_app.database().connectionName()).seenTaxa();
    const QString search = m_header->filter()->text().trimmed();
    const bool includePhotographed = m_includePhotographed->isChecked();
    const bool byHotspot = m_plan && m_hotspot < 0 && !m_plan->hotspots.isEmpty();
    m_atHotspots->setVisible(byHotspot);
    const bool ebird = ebirdCheck() && m_birds.value_or(false);
    for (QAbstractButton *chip : {m_lately, m_rare, m_ebirdToo})
        chip->setVisible(ebird);
    m_latelyShown = 0;
    const QLocale locale;
    for (const Target &t : m_results + m_extras) {
        const net::SpeciesCount &c = t.count;
        const int before = photosBefore(t.species);
        const int onTrip = m_tripPhotos.value(t.species);
        if (before > 0 && !includePhotographed)
            continue;
        const bool isSeen = seen.contains(c.taxon.inatId) || seen.contains(t.species);
        if (isSeen && m_hideSeen->isChecked() && m_photos.value(t.species) == 0)
            continue;
        if (!search.isEmpty() && !c.taxon.name.contains(search, Qt::CaseInsensitive)
            && !c.taxon.commonName.contains(search, Qt::CaseInsensitive))
            continue;
        const bool pinned = isPinned(c.taxon.inatId);
        if (m_pinnedOnly->isChecked() && !pinned)
            continue;
        const bool ebirdOnly = !t.ebirdCode.isEmpty();
        const QString code = ebirdOnly ? t.ebirdCode : m_codes.value(c.taxon.inatId);
        const auto sighting = ebird ? m_sightings.constFind(code) : m_sightings.constEnd();
        const bool lately = sighting != m_sightings.constEnd();
        const bool rare = lately && sighting->rare;
        if (ebird && ((m_lately->isChecked() && !lately) || (m_rare->isChecked() && !rare)
                      || (ebirdOnly && !rare && !m_ebirdToo->isChecked())))
            continue;
        if (byHotspot && m_atHotspots->isChecked() && hotspotsWith(t.species, code).isEmpty())
            continue;
        auto *item = new TargetItem(m_tree);
        item->setData(PinColumn, kPinnedRole, pinned);
        if (pinned)
            item->setIcon(PinColumn, icons::icon(icons::Id::Pin));
        item->setToolTip(PinColumn, pinned ? tr("Pinned: click to unpin (K)") : tr("Click to pin (K)"));
        item->setTextAlignment(PinColumn, Qt::AlignCenter);
        if (ebirdOnly) {
            item->setText(CountColumn, tr("eBird"));
            item->setToolTip(CountColumn, lately ? tr("iNaturalist has no records of it there in those months: it's been "
                                                      "reported on eBird lately")
                                                 : tr("iNaturalist has no records of it there in those months: it's on "
                                                      "eBird's list for a hotspot, at any time of year"));
        } else {
            item->setData(CountColumn, Qt::DisplayRole, c.count);
        }
        item->setData(CountColumn, Qt::UserRole, c.count);
        item->setTextAlignment(CountColumn, Qt::AlignRight | Qt::AlignVCenter);
        item->setText(NameColumn, names::plain(c.taxon.name, c.taxon.commonName));
        item->setToolTip(NameColumn, names::html(c.taxon.name, c.taxon.commonName));
        item->setData(NameColumn, kInatIdRole, c.taxon.inatId);
        item->setData(NameColumn, kScientificRole, c.taxon.name);
        item->setData(NameColumn, kCommonRole, c.taxon.commonName);
        item->setData(NameColumn, kPhotoUrlRole, c.taxon.photoUrl);
        item->setData(NameColumn, kEbirdCodeRole, code);
        item->setData(NameColumn, kRareRole, rare);
        item->setData(NameColumn, kEbirdOnlyRole, ebirdOnly);
        item->setText(LatelyColumn, lately ? lastSeenText(*sighting) : QStringLiteral("\u2013"));
        item->setData(LatelyColumn, Qt::UserRole, lately ? double(sighting->last.when.toSecsSinceEpoch()) : 0.0);
        if (lately) {
            ++m_latelyShown;
            QStringList tip{sighting->last.personal ? tr("At a personal location") : sighting->last.place,
                            locale.toString(sighting->last.when.date(), QLocale::LongFormat)};
            if (rare)
                tip << (sighting->confirmed ? tr("Rare there, or out of season")
                                            : tr("Rare there, or out of season: not confirmed yet"));
            item->setToolTip(LatelyColumn, tip.join(QLatin1Char('\n')));
        }
        const int yours = m_photos.value(t.species);
        item->setText(YouColumn, yours > 0 ? tr("%n photo(s)", nullptr, yours) : tr("New"));
        item->setData(YouColumn, Qt::UserRole, yours);
        item->setText(TripColumn, onTrip > 0 ? QStringLiteral("✓") : QString());
        item->setData(TripColumn, Qt::UserRole, onTrip);
        item->setTextAlignment(TripColumn, Qt::AlignCenter);
        // Seen and photographed: You says so.
        item->setData(NameColumn, kSeenRole, isSeen && yours == 0);
        item->setData(HotspotColumn, Qt::UserRole, t.species);
    }
    m_tree->setColumnHidden(HotspotColumn, !byHotspot);
    if (byHotspot)
        updateHotspotColumn();
    m_tree->setColumnHidden(YouColumn, !includePhotographed);
    m_tree->setColumnHidden(TripColumn, !tripStarted());
    m_tree->setColumnHidden(LatelyColumn, !ebird);
    m_tree->setSortingEnabled(true);
    if (sortedBy >= 0 && sortedBy != CountColumn && !m_tree->isColumnHidden(sortedBy))
        m_tree->sortByColumn(sortedBy, order);
    else
        m_tree->sortByColumn(CountColumn, sortedBy == CountColumn ? order : Qt::DescendingOrder);
    m_tree->resizeColumnToContents(LatelyColumn);
    if (chosen > 0 || !chosenCode.isEmpty())
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = m_tree->topLevelItem(i);
            if (chosen > 0 ? item->data(NameColumn, kInatIdRole).toLongLong() == chosen
                           : item->data(NameColumn, kEbirdCodeRole).toString() == chosenCode) {
                m_tree->setCurrentItem(item);
                break;
            }
        }
    m_tree->resizeColumnToContents(CountColumn);
    m_tree->resizeColumnToContents(PinColumn);
    m_tree->resizeColumnToContents(HotspotColumn);
    m_export->setEnabled(isExporting() || m_tree->topLevelItemCount() > 0);
    updateStatus();
    updateCard();
    if (!m_ebirdRun)
        updateEbirdLine();
}

void TargetsPage::togglePins(const QList<qint64> &given)
{
    QList<qint64> ids = given;
    ids.removeAll(0);   // a bird only eBird has, not looked up yet: pins are iNaturalist's ids
    if (!m_plan || ids.isEmpty() || isExporting())
        return;
    QList<qint64> &pinned = pins();
    // All pinned already: unpin them; else pin the rest.
    bool all = true;
    for (qint64 id : ids)
        all = all && pinned.contains(id);
    for (qint64 id : ids) {
        if (all)
            pinned.removeAll(id);
        else if (!pinned.contains(id))
            pinned << id;
    }
    const qint64 current = m_tree->currentItem() ? m_tree->currentItem()->data(NameColumn, kInatIdRole).toLongLong() : 0;
    edited();
    fill();
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        if (m_tree->topLevelItem(i)->data(NameColumn, kInatIdRole).toLongLong() == current) {
            m_tree->setCurrentItem(m_tree->topLevelItem(i));
            break;
        }
}

void TargetsPage::updateHotspotColumn()
{
    if (!m_plan || m_hotspot >= 0)
        return;
    for (int r = 0; r < m_tree->topLevelItemCount(); ++r) {
        QTreeWidgetItem *item = m_tree->topLevelItem(r);
        const qint64 species = item->data(HotspotColumn, Qt::UserRole).toLongLong();
        QStringList numbers;
        QStringList tip;
        for (int i : hotspotsWith(species, item->data(NameColumn, kEbirdCodeRole).toString())) {
            const int records = m_hotspotSpecies.value(m_plan->searchKey(i)).value(species);
            numbers << QString::number(m_plan->hotspotNumber(i));
            tip << tr("%1. %2: %3")
                       .arg(m_plan->hotspotNumber(i))
                       .arg(m_plan->hotspots.at(i).name,
                            records == 1  ? tr("1 record")
                            : records > 0 ? tr("%1 records").arg(records)
                                          : tr("on eBird's list, any time of year"));
        }
        item->setText(HotspotColumn, numbers.join(QStringLiteral(", ")));
        item->setToolTip(HotspotColumn, tip.isEmpty() ? tr("Not recorded at the hotspots (of those checked)")
                                                      : tip.join(QLatin1Char('\n')));
    }
    m_tree->resizeColumnToContents(HotspotColumn);
}

std::optional<QHash<qint64, int>> TargetsPage::hotspotSpecies(int index) const
{
    if (!m_plan || index < 0 || index >= m_plan->hotspots.size())
        return std::nullopt;
    const auto it = m_hotspotSpecies.constFind(m_plan->searchKey(index));
    if (it == m_hotspotSpecies.constEnd())
        return std::nullopt;
    return *it;
}

void TargetsPage::stopFetchingHotspots(bool finish)
{
    if (!m_hotspotsRun)
        return;
    m_hotspotsRun = 0;   // replies still on their way are dropped
    auto done = std::exchange(m_hotspotsDone, nullptr);
    if (finish && done)
        done(false);
    else
        updateStatus();
}

void TargetsPage::fetchHotspotLists(std::function<void(bool complete)> done)
{
    stopFetchingHotspots(false);
    QList<int> missing;
    if (m_plan && m_hotspot < 0)
        for (int i : m_plan->itinerary())
            if (!m_hotspotSpecies.contains(m_plan->searchKey(i)))
                missing << i;
    if (missing.isEmpty()) {
        if (done)
            done(true);
        return;
    }
    const int run = ++m_hotspotsRuns;
    m_hotspotsRun = run;
    m_hotspotsDone = std::move(done);
    const int total = int(missing.size());
    const qint64 root = lookForRoot();
    // One after another, like the season charts.
    auto next = std::make_shared<std::function<void(int)>>();
    const std::weak_ptr<std::function<void(int)>> weakNext = next;
    *next = [this, run, missing, total, root, weakNext](int at) {
        if (m_hotspotsRun != run || !m_plan)
            return;
        if (at >= total) {
            m_hotspotsRun = 0;
            updateStatus();
            if (auto finished = std::exchange(m_hotspotsDone, nullptr))
                finished(true);
            return;
        }
        m_status->setText(tr("Checking the hotspots on iNaturalist: %1 of %2. %3")
                              .arg(at + 1)
                              .arg(total)
                              .arg(isExporting() ? tr("Stop saves what's found so far.") : QString()));
        m_status->show();
        const plan::Hotspot h = m_plan->hotspots.at(missing.at(at));
        const QString key = m_plan->searchKey(missing.at(at));
        QPointer<TargetsPage> self(this);
        auto answered = [self, run, key, next = weakNext.lock(), at](net::Outcome<net::SpeciesCountsPage> out) {
            if (!self || self->m_hotspotsRun != run)
                return;
            if (out.ok()) {
                QHash<qint64, int> species;
                for (const net::SpeciesCount &c : std::as_const(out.value.results)) {
                    const bool below = c.taxon.rankLevel && *c.taxon.rankLevel < 10 && !c.ancestorIds.isEmpty();
                    species[below ? c.ancestorIds.last() : c.taxon.inatId] += c.count;
                }
                self->m_hotspotSpecies.insert(key, species);
                if (self->m_atHotspots->isChecked())
                    self->fill();
                else
                    self->updateHotspotColumn();
            }
            (*next)(at + 1);
        };
        if (h.isPlace())
            m_app.inat().speciesCountsInPlace(root, h.placeId, m_plan->months(), 1, kPerPage, answered);
        else
            m_app.inat().speciesCountsNear(root, h.latitude, h.longitude, h.radiusKm, m_plan->months(), 1, kPerPage,
                                           answered);
    };
    (*next)(0);
}

void TargetsPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        m_tree->viewport()->update();
}

QString TargetsPage::histogramKey(qint64 inatId) const
{
    const Area a = area();
    if (!a.known)
        return {};
    if (a.placeId > 0)
        return QStringLiteral("p%1:%2").arg(a.placeId).arg(inatId);
    return QStringLiteral("%1,%2,%3:%4").arg(a.latitude, 0, 'f', 4).arg(a.longitude, 0, 'f', 4).arg(a.radiusKm).arg(inatId);
}

void TargetsPage::requestHistogram(qint64 inatId, std::function<void(net::Outcome<QList<int>>)> done)
{
    const Area a = area();
    if (a.placeId > 0)
        m_app.inat().monthHistogramInPlace(inatId, a.placeId, std::move(done));
    else
        m_app.inat().monthHistogram(inatId, a.latitude, a.longitude, a.radiusKm, std::move(done));
}

void TargetsPage::updateMonthBars()
{
    QTreeWidgetItem *item = m_tree->currentItem();
    if (!item || !area().known) {
        m_monthBars->setMessage(tr("Select a species to see when it's recorded there."));
        return;
    }
    const qint64 id = item->data(NameColumn, kInatIdRole).toLongLong();
    if (id <= 0) {   // a bird only eBird has: birdChosen() looks it up
        m_monthBars->setMessage(m_lookedUp.contains(item->data(NameColumn, kEbirdCodeRole).toString())
                                    ? tr("iNaturalist doesn't know it by this name.")
                                    : tr("Looking it up on iNaturalist…"));
        return;
    }
    const QString key = histogramKey(id);
    if (const auto it = m_histograms.constFind(key); it != m_histograms.constEnd()) {
        m_monthBars->setCounts(*it);
        return;
    }
    m_monthBars->setMessage(tr("Asking iNaturalist…"));
    QPointer<TargetsPage> self(this);
    requestHistogram(id, [self, key, id](net::Outcome<QList<int>> out) {
        if (!self)
            return;
        if (out.ok())
            self->m_histograms.insert(key, out.value);
        // Still the one chosen: shown.
        QTreeWidgetItem *now = self->m_tree->currentItem();
        if (!now || now->data(NameColumn, kInatIdRole).toLongLong() != id || self->histogramKey(id) != key)
            return;
        if (out.ok())
            self->m_monthBars->setCounts(out.value);
        else
            self->m_monthBars->setMessage(tr("iNaturalist couldn't be asked: %1").arg(out.error));
    });
}

QList<TargetsPage::Row> TargetsPage::shownRows() const
{
    QList<Row> rows;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *item = m_tree->topLevelItem(i);
        Row r;
        r.inatId = item->data(NameColumn, kInatIdRole).toLongLong();
        r.scientificName = item->data(NameColumn, kScientificRole).toString();
        r.commonName = item->data(NameColumn, kCommonRole).toString();
        r.records = item->data(CountColumn, Qt::UserRole).toInt();
        r.pinned = item->data(PinColumn, kPinnedRole).toBool();
        r.seen = item->data(NameColumn, kSeenRole).toBool();
        r.yourPhotos = item->data(YouColumn, Qt::UserRole).toInt();
        r.onTrip = item->data(TripColumn, Qt::UserRole).toInt() > 0;
        if (const auto it = m_histograms.constFind(histogramKey(r.inatId)); it != m_histograms.constEnd()) {
            MonthBars bars;
            bars.setCounts(*it);
            r.bestMonths = bars.bestMonths();
        }
        if (m_plan && m_hotspot < 0) {
            const qint64 species = item->data(HotspotColumn, Qt::UserRole).toLongLong();
            const QList<int> with = hotspotsWith(species, item->data(NameColumn, kEbirdCodeRole).toString());
            for (int i : m_plan->itinerary())
                r.atHotspot << with.contains(i);
        }
        const QString code = item->data(NameColumn, kEbirdCodeRole).toString();
        r.ebirdOnly = item->data(NameColumn, kEbirdOnlyRole).toBool();
        if (const auto it = m_sightings.constFind(code); ebirdCheck() && it != m_sightings.constEnd())
            r.lately = *it;
        rows << r;
    }
    return rows;
}

bool TargetsPage::exportTo(const QString &path, QString *error, const QImage &map) const
{
    plan::TargetSheet sheet;
    sheet.map = map;
    if (m_plan) {
        const QLocale locale;
        QStringList parts;
        if (const plan::Hotspot *h = currentHotspot()) {
            sheet.title = QStringLiteral("%1: %2").arg(m_plan->name, h->name);
            parts << (h->isPlace() ? tr("Inside %1 (iNaturalist's place)").arg(h->name)
                                   : tr("Within %n km of its middle", nullptr, h->radiusKm));
            if (h->day.isValid())
                parts << locale.toString(h->day, QLocale::ShortFormat);
        } else {
            sheet.title = m_plan->name;
            if (m_plan->hasPlace)
                parts << tr("Near %1, within %2 km").arg(m_plan->placeLabel).arg(m_plan->radiusKm);
        }
        if (!currentHotspot() || !currentHotspot()->day.isValid())
            if (m_plan->from.isValid() && m_plan->to.isValid())
                parts << QStringLiteral("%1 \u2013 %2").arg(locale.toString(m_plan->from, QLocale::ShortFormat),
                                                             locale.toString(m_plan->to, QLocale::ShortFormat));
        parts << m_lookFor->currentText();
        sheet.subtitle = parts.join(QStringLiteral(" \u00b7 "));
        // The trip's hotspots, numbered in visiting order.
        if (m_hotspot < 0)
            for (int i : m_plan->itinerary()) {
                const plan::Hotspot &h = m_plan->hotspots.at(i);
                plan::SheetHotspot sh;
                sh.number = m_plan->hotspotNumber(i);
                sh.name = h.name;
                sh.day = h.day.isValid() ? locale.toString(h.day, QLocale::ShortFormat) : QString();
                sh.kind = h.isPlace()   ? tr("iNaturalist place")
                          : h.isEbird() ? tr("eBird hotspot, %n km circle", nullptr, h.radiusKm)
                                        : tr("%n km circle", nullptr, h.radiusKm);
                const auto species = hotspotSpecies(i);
                sh.species = species ? int(species->size()) : -1;
                sheet.hotspots << sh;
            }
    }
    if (m_plan) {
        const plan::Hotspot *h = currentHotspot();
        sheet.fromEbird = h ? h->isEbird()
                            : std::any_of(m_plan->hotspots.cbegin(), m_plan->hotspots.cend(),
                                          [](const plan::Hotspot &spot) { return spot.isEbird(); });
    }
    const QLocale locale;
    if (const EbirdCheck *check = ebirdCheck(); check && m_birds.value_or(false)) {
        sheet.fromEbird = sheet.ebirdReports = true;
        sheet.ebirdFetched = locale.toString(check->at.date(), QStringLiteral("d MMM yyyy"));
    }
    for (const Row &r : shownRows()) {
        plan::TargetRow t;
        t.pinned = r.pinned;
        t.commonName = r.commonName;
        t.scientificName = r.scientificName;
        t.records = r.records;
        QStringList months;
        for (int m : r.bestMonths)
            months << locale.standaloneMonthName(m, QLocale::ShortFormat);
        t.bestMonths = months.join(QStringLiteral(", "));
        t.seen = r.seen;
        t.yourPhotos = r.yourPhotos;
        t.onTrip = r.onTrip;
        t.atHotspot = r.atHotspot;
        t.ebirdOnly = r.ebirdOnly;
        if (r.lately) {
            t.rare = r.lately->rare;
            t.ebirdDay = locale.toString(r.lately->last.when.date(), QStringLiteral("d MMM"));
            t.ebirdWhere = r.lately->last.personal ? QString() : r.lately->last.place;
            t.ebirdKm = r.lately->km;
        }
        sheet.rows << t;
    }
    if (path.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive)) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = f.errorString();
            return false;
        }
        f.write(plan::targetsCsv(sheet).toUtf8());
        return true;
    }
    return plan::writeTargetsPdf(sheet, path, error);
}

void TargetsPage::exportChosen()
{
    // Stop: saved with what's in.
    if (isExporting()) {
        stopExport();
        return;
    }
    if (m_tree->topLevelItemCount() == 0)
        return;
    const QString base = m_plan ? m_plan->name : tr("Targets");
    QString chosenFilter;
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Targets"),
        QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(base + QStringLiteral(".pdf")),
        tr("PDF checklist (*.pdf);;Spreadsheet (*.csv)"), &chosenFilter);
    if (path.isEmpty())
        return;
    QString file = path;
    if (QFileInfo(file).suffix().isEmpty())
        file += chosenFilter.contains(QLatin1String("csv")) ? QStringLiteral(".csv") : QStringLiteral(".pdf");
    exportPlan(file);
}

void TargetsPage::exportPlan(const QString &path)
{
    if (isExporting() || path.isEmpty())
        return;
    m_exportFile = path;
    setExporting(true);
    // What each hotspot has (the trip's list), then the best months: each
    // target's season chart, those not fetched yet. Stopped: saved at once.
    QPointer<TargetsPage> self(this);
    fetchHotspotLists([self](bool all) {
        if (!self || !self->isExporting())
            return;
        if (!all) {
            self->writeExport(false);
            return;
        }
        self->fetchBestMonths([self](bool complete) {
            if (self && self->isExporting())
                self->writeExport(complete);
        });
    });
}

void TargetsPage::stopExport()
{
    if (!isExporting())
        return;
    if (isFetchingHotspots())
        stopFetchingHotspots(true);
    else if (isFetchingMonths())
        stopFetchingMonths(true);   // on to the map: drawn with the tiles there are
    else if (m_exportMapper)
        m_exportMapper->finishNow();
}

void TargetsPage::writeExport(bool complete)
{
    const QString file = m_exportFile;
    const bool pdf = !file.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive);
    // A PDF has the place on a street map: its tiles fetched first (stopped:
    // drawn with those there are).
    if (const Area a = area(); pdf && a.known && !m_exportMapper) {
        auto *mapper = new PlanMapImage(m_app.tileCache(), a.latitude, a.longitude, a.radiusKm, QSize(1280, 640), this);
        mapper->setOverlays(hotspotOverlays());
        m_exportMapper = mapper;
        m_status->setText(tr("Fetching the map for the checklist… Stop saves it with what's there."));
        m_status->show();
        QPointer<TargetsPage> self(this);
        mapper->start([self, mapper, complete](const QImage &image, bool allTiles) {
            mapper->deleteLater();
            if (!self || !self->isExporting())
                return;
            self->finishExport(complete && allTiles, image);
        }, complete ? 20000 : 0);
        return;
    }
    finishExport(complete, {});
}

void TargetsPage::finishExport(bool complete, const QImage &map)
{
    const QString file = std::exchange(m_exportFile, QString());
    m_exportMapper = nullptr;
    setExporting(false);
    QString error;
    if (!exportTo(file, &error, map)) {
        m_status->setText(tr("The targets couldn't be saved: %1").arg(error));
        m_status->show();
        emit exported(file, error);
        return;
    }
    m_status->setText(complete ? tr("Saved %1.").arg(QDir::toNativeSeparators(file))
                               : tr("Saved %1, stopped before every best month (or the whole map) was in.")
                                     .arg(QDir::toNativeSeparators(file)));
    if (ebirdCheck() && m_birds.value_or(false))
        m_status->setText(m_status->text() + QLatin1Char(' ')
                          + tr("It includes eBird's data: take it along or share it with a companion, but don't publish it online."));
    m_status->show();
    emit exported(file, {});
}

void TargetsPage::setExporting(bool on)
{
    // Everything but Stop, while the export runs: the list it's saving stays as it is.
    if (on) {
        if (m_ebirdRun)
            finishEbird(tr("Stopped for the export"));
        m_lockedWhileExporting.clear();
        for (QWidget *w : std::initializer_list<QWidget *>{
                 m_where, m_radius, m_from, m_to, m_day, m_anyTime, m_lookFor, m_find, m_more, m_hideSeen, m_atHotspots,
                 m_lately, m_rare, m_ebirdToo, m_ebirdButton,
                 m_monthChips.value(0), m_monthChips.value(1), m_monthChips.value(2), m_monthChips.value(3),
                 m_monthChips.value(4), m_monthChips.value(5), m_monthChips.value(6), m_monthChips.value(7),
                 m_monthChips.value(8), m_monthChips.value(9), m_monthChips.value(10), m_monthChips.value(11),
                 m_includePhotographed, m_pinnedOnly, m_showMap, m_map, m_choosePlace, m_showSeen,
                 m_showPhotographed, m_clearSearch, m_newPlan, m_header->filter()}) {
            if (!w)
                continue;
            m_lockedWhileExporting.append({w, w->isEnabled()});
            w->setEnabled(false);
        }
    } else {
        for (const auto &[w, enabled] : std::as_const(m_lockedWhileExporting))
            if (w)
                w->setEnabled(enabled);
        m_lockedWhileExporting.clear();
    }
    m_export->setText(on ? tr("Stop") : tr("Export…"));
    m_export->setToolTip(on ? tr("Stop, and save the list with what's been found so far.")
                            : tr("Save the targets listed as a PDF checklist to print, or a spreadsheet (CSV)."));
    m_export->setEnabled(on || m_tree->topLevelItemCount() > 0);
    emit exportingChanged(on);
}

void TargetsPage::stopFetchingMonths(bool finish)
{
    if (!m_monthsRun)
        return;
    m_monthsRun = 0;   // replies still on their way are dropped
    auto done = std::exchange(m_monthsDone, nullptr);
    if (finish && done)
        done(false);
    else
        updateStatus();
}

void TargetsPage::fetchBestMonths(std::function<void(bool complete)> done)
{
    stopFetchingMonths(false);
    QList<qint64> missing;
    if (m_plan && area().known)
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            const qint64 id = m_tree->topLevelItem(i)->data(NameColumn, kInatIdRole).toLongLong();
            if (id > 0 && !m_histograms.contains(histogramKey(id)))
                missing << id;
        }
    if (missing.isEmpty()) {
        done(true);
        return;
    }
    const int run = ++m_monthsRuns;
    m_monthsRun = run;
    m_monthsDone = std::move(done);
    const int total = int(missing.size());
    // One after another (iNaturalist takes about one request a second).
    auto next = std::make_shared<std::function<void(int)>>();
    const std::weak_ptr<std::function<void(int)>> weakNext = next;   // no cycle: the replies hold it
    *next = [this, run, missing, total, weakNext](int at) {
        if (m_monthsRun != run)
            return;
        if (at >= total) {
            m_monthsRun = 0;
            updateStatus();
            if (auto finished = std::exchange(m_monthsDone, nullptr))
                finished(true);
            return;
        }
        m_status->setText(tr("Finding each species' best months on iNaturalist: %1 of %2 (about %n second(s) "
                             "left). Stop saves what's found so far.",
                             nullptr, total - at)
                              .arg(at + 1)
                              .arg(total));
        m_status->show();
        const qint64 id = missing.at(at);
        const QString key = histogramKey(id);
        QPointer<TargetsPage> self(this);
        requestHistogram(id, [self, run, key, next = weakNext.lock(), at](net::Outcome<QList<int>> out) {
            if (!self || self->m_monthsRun != run)
                return;
            if (out.ok())
                self->m_histograms.insert(key, out.value);
            (*next)(at + 1);
        });
    };
    (*next)(0);
}

// ---- eBird ----------------------------------------------------------------

bool TargetsPage::canAskEbird() const
{
    return m_ebirdReady && m_plan && area().known && m_birds.value_or(false) && m_app.ebird().hasApiKey()
           && !isExporting();
}

QString TargetsPage::ebirdAreaKey() const
{
    if (const plan::Hotspot *h = currentHotspot(); h && h->isEbird())
        return h->ebirdId;
    const Area a = area();
    return QStringLiteral("%1,%2,%3").arg(a.latitude, 0, 'f', 2).arg(a.longitude, 0, 'f', 2).arg(a.radiusKm);
}

const TargetsPage::EbirdCheck *TargetsPage::ebirdCheck() const
{
    if (!m_plan || !area().known)
        return nullptr;
    const auto it = m_ebirdChecks.constFind(ebirdAreaKey());
    return it == m_ebirdChecks.constEnd() ? nullptr : &*it;
}

QStringList TargetsPage::ebirdHotspotIds() const
{
    QStringList out;
    if (const plan::Hotspot *h = currentHotspot()) {
        if (h->isEbird())
            out << h->ebirdId;
    } else if (m_plan) {
        for (const plan::Hotspot &h : m_plan->hotspots)
            if (h.isEbird())
                out << h.ebirdId;
    }
    return out;
}

QList<int> TargetsPage::hotspotsWith(qint64 species, const QString &code) const
{
    QList<int> out;
    if (!m_plan || m_hotspot >= 0)
        return out;
    for (int i : m_plan->itinerary()) {
        const auto it = m_hotspotSpecies.constFind(m_plan->searchKey(i));
        const bool inat = species > 0 && it != m_hotspotSpecies.constEnd() && it->contains(species);
        if (inat || (!code.isEmpty() && m_ebirdLists.value(m_plan->hotspots.at(i).ebirdId).contains(code)))
            out << i;
    }
    return out;
}

QString TargetsPage::lastSeenText(const plan::EbirdSighting &s) const
{
    const qint64 days = s.last.when.date().daysTo(QDate::currentDate());
    const QString when = days <= 0 ? tr("today") : days == 1 ? tr("yesterday") : tr("%1 days ago").arg(days);
    return s.km < 1 ? tr("%1, under 1 km").arg(when) : tr("%1, %2 km").arg(when).arg(qRound(s.km));
}

void TargetsPage::afterFind()
{
    if (!m_plan || !area().known || !m_ebirdReady || !isVisible()) {
        updateEbirdLine();
        return;
    }
    const qint64 root = lookForRoot();
    if (m_birdsRoot != root) {
        m_birdsRoot = root;
        m_birds = plan::hasBirds(m_app.database().connectionName(), root);
        if (!m_birds) {
            // Not in a tree: iNaturalist knows.
            QPointer<TargetsPage> self(this);
            m_app.inat().fetchTaxon(root, [self, root](net::Outcome<net::TaxonDetail> out) {
                if (!self || self->m_birdsRoot != root)
                    return;
                if (!out.ok()) {
                    self->m_birdsRoot = -1;   // asked again next time
                    return;
                }
                self->m_birds = std::any_of(out.value.ancestors.cbegin(), out.value.ancestors.cend(),
                                            [](const taxonomy::Taxon &t) { return t.inatId == plan::kBirds; });
                self->afterFind();
            });
        }
        joinEbird();
        fill();
    }
    updateEbirdLine();
    // Near enough in time, or asked before (then only what's missing is).
    if (m_searched && canAskEbird() && !m_ebirdKeyRefused
        && (ebirdCheck() || plan::checksEbirdItself(*m_plan, QDate::currentDate())))
        checkEbird();
}

void TargetsPage::checkEbird(bool again)
{
    if (!canAskEbird())
        return;
    m_ebirdProblem.clear();
    m_ebirdKeyRefused = false;
    const int run = ++m_ebirdRuns;
    m_ebirdRun = run;
    if (again && ebirdCheck() && ebirdCheck()->at.secsTo(QDateTime::currentDateTime()) >= kEbirdFreshMins * 60)
        m_birdReports.clear();
    if (!m_names.isEmpty() || (m_names.load() && plan::EbirdNames::isFresh()))
        ebirdRecent(run, again);
    else
        ebirdNames(run);
}

void TargetsPage::ebirdNames(int run)
{
    updateEbirdLine(tr("Getting eBird's bird names (once every few months)…"));
    QPointer<TargetsPage> self(this);
    m_app.ebird().taxonomy([self, run](net::Outcome<QByteArray> out) {
        if (!self)
            return;
        if (out.ok())
            self->m_names.take(out.value);   // not got: the old ones, if any, still do
        if (self->m_ebirdRun != run)
            return;
        if (self->m_names.isEmpty()) {
            self->m_ebirdKeyRefused = out.error == net::EbirdClient::keyRefused();
            self->finishEbird(out.ok() ? tr("eBird's bird names couldn't be read") : out.error);
            return;
        }
        self->ebirdRecent(run, false);
    });
}

void TargetsPage::ebirdRecent(int run, bool again)
{
    if (m_ebirdRun != run)
        return;
    if (const EbirdCheck *check = ebirdCheck();
        check && !again && check->at.secsTo(QDateTime::currentDateTime()) < kEbirdFreshMins * 60) {
        ebirdLists(run);
        return;
    }
    updateEbirdLine(tr("Asking eBird what's been reported there lately…"));
    const Area a = area();
    const QString key = ebirdAreaKey();
    QPointer<TargetsPage> self(this);
    auto got = [self, run, key, a](net::Outcome<QList<net::EbirdReport>> recent) {
        if (!self || self->m_ebirdRun != run)
            return;
        if (!recent.ok()) {
            self->m_ebirdKeyRefused = recent.error == net::EbirdClient::keyRefused();
            self->finishEbird(recent.error);
            return;
        }
        self->m_app.ebird().rareNear(a.latitude, a.longitude, a.radiusKm,
                                     [self, run, key, recent = recent.value](net::Outcome<QList<net::EbirdReport>> rare) {
            if (!self || self->m_ebirdRun != run)
                return;
            if (!rare.ok()) {
                self->finishEbird(rare.error);
                return;
            }
            self->m_ebirdChecks.insert(key, {recent, rare.value, QDateTime::currentDateTime()});
            self->joinEbird();
            self->fill();
            // Offered again once it's half an hour old.
            QTimer::singleShot((kEbirdFreshMins * 60 + 1) * 1000, self.data(), [self] {
                if (!self->m_ebirdRun)
                    self->updateEbirdLine();
            });
            self->ebirdLists(run);
        });
    };
    if (const plan::Hotspot *h = currentHotspot(); h && h->isEbird())
        m_app.ebird().recentAt(h->ebirdId, got);
    else
        m_app.ebird().recentNear(a.latitude, a.longitude, a.radiusKm, got);
}

void TargetsPage::ebirdLists(int run)
{
    if (m_ebirdRun != run)
        return;
    QStringList missing;
    for (const QString &id : ebirdHotspotIds())
        if (!m_ebirdLists.contains(id))
            missing << id;
    if (missing.isEmpty()) {
        ebirdBirdsAlone(run, 1);
        return;
    }
    updateEbirdLine(tr("Getting eBird's lists of birds, hotspots left: %1…").arg(missing.size()));
    QPointer<TargetsPage> self(this);
    m_app.ebird().speciesAt(missing.first(), [self, run, id = missing.first()](net::Outcome<QStringList> out) {
        if (!self || self->m_ebirdRun != run)
            return;
        if (!out.ok()) {
            self->finishEbird(out.error);
            return;
        }
        self->m_ebirdLists.insert(id, out.value);
        self->ebirdLists(run);
    });
}

bool TargetsPage::inatListComplete() const
{
    return m_searched && m_pagesFetched * kPerPage >= m_total;
}

// Only the most recorded species are listed: before saying iNaturalist has
// no records of a bird, it's asked for the birds alone.
void TargetsPage::ebirdBirdsAlone(int run, int page)
{
    if (m_ebirdRun != run)
        return;
    const QString key = m_plan->searchKey(m_hotspot);
    if (!m_searched || inatListComplete() || m_birdsAlone.contains(key)) {
        finishEbird();
        return;
    }
    if (page == 1)
        m_birdsSoFar.clear();
    updateEbirdLine(tr("Comparing with iNaturalist's birds…"));
    QPointer<TargetsPage> self(this);
    auto answered = [self, run, key, page](net::Outcome<net::SpeciesCountsPage> out) {
        if (!self || self->m_ebirdRun != run)
            return;
        if (!out.ok()) {
            self->finishEbird(tr("iNaturalist couldn't be asked for the birds alone, so those only eBird has aren't listed"));
            return;
        }
        for (const net::SpeciesCount &c : std::as_const(out.value.results))
            self->m_birdsSoFar << c.taxon;
        if (page * kPerPage < out.value.totalResults && page < kBirdPages) {
            self->ebirdBirdsAlone(run, page + 1);
            return;
        }
        self->m_birdsAlone.insert(key, self->m_birdsSoFar);
        self->finishEbird();
    };
    const Area a = area();
    if (a.placeId > 0)
        m_app.inat().speciesCountsInPlace(plan::kBirds, a.placeId, m_plan->months(), page, kPerPage, answered);
    else
        m_app.inat().speciesCountsNear(plan::kBirds, a.latitude, a.longitude, a.radiusKm, m_plan->months(), page, kPerPage,
                                       answered);
}

void TargetsPage::finishEbird(const QString &problem)
{
    m_ebirdRun = 0;
    m_ebirdProblem = problem;
    joinEbird();
    fill();
    m_birdTimer->start();
}

void TargetsPage::joinEbird()
{
    m_codes.clear();
    m_extras.clear();
    m_sightings.clear();
    const EbirdCheck *check = ebirdCheck();
    if (!check || !m_birds.value_or(false) || m_names.isEmpty())
        return;
    const Area a = area();
    const QString connection = m_app.database().connectionName();
    m_sightings = plan::ebirdSightings(m_names, check->recent, check->rare, a.latitude, a.longitude);
    QList<taxonomy::Taxon> birds;
    QSet<qint64> has;   // on iNaturalist there
    const qint64 root = lookForRoot();
    for (const Target &t : std::as_const(m_results)) {
        has << t.count.taxon.inatId << t.species;
        if (root == plan::kBirds || t.count.ancestorIds.contains(plan::kBirds))
            birds << t.count.taxon;
    }
    m_codes = plan::ebirdCodes(connection, m_names, birds);

    // The birds only eBird has: once iNaturalist's are all known.
    const QString key = m_plan->searchKey(m_hotspot);
    if (!m_searched || (!inatListComplete() && !m_birdsAlone.contains(key)))
        return;
    const QList<QString> listed = m_codes.values();
    QSet<QString> hasCodes(listed.cbegin(), listed.cend());
    const QList<taxonomy::Taxon> alone = m_birdsAlone.value(key);
    for (const taxonomy::Taxon &t : alone)
        has << t.inatId;
    for (const QString &code : plan::ebirdCodes(connection, m_names, alone))
        hasCodes << code;
    QSet<QString> wanted;
    for (auto it = m_sightings.constBegin(); it != m_sightings.constEnd(); ++it)
        wanted << it.key();
    for (const QString &id : ebirdHotspotIds())
        for (const QString &code : m_ebirdLists.value(id))
            if (m_names.namesOf(code))
                wanted << code;
    wanted -= hasCodes;

    // Only what's looked for: a tree's birds, or those of the taxon.
    const int tree = m_plan->lookForTree();
    QSet<qint64> inTree;
    if (tree > 0) {
        const QList<qint64> ids = taxonomy::TaxonomyStore(connection).projectTaxonInatIds(tree);
        inTree = QSet<qint64>(ids.cbegin(), ids.cend());
    }
    const QList<qint64> withAllBirds{0, 48460, 1, 2, 355675, plan::kBirds};
    const bool allBirds = tree <= 0 && withAllBirds.contains(root);
    const QHash<QString, plan::KnownBird> known = plan::knownBirds(connection, m_names, wanted);
    for (const QString &code : std::as_const(wanted)) {
        Target t;
        t.ebirdCode = code;
        taxonomy::Taxon &taxon = t.count.taxon;
        if (const auto it = known.constFind(code); it != known.constEnd()) {
            if (has.contains(it->inatId)
                || (tree > 0 ? !inTree.contains(it->inatId)
                             : !allBirds && it->inatId != root
                                   && !it->ancestry.split(QLatin1Char('/')).contains(QString::number(root))))
                continue;
            taxon.inatId = it->inatId;
            taxon.name = it->scientificName;
            taxon.commonName = it->commonName;
            const auto photo = m_app.taxonomyStore().taxonPhoto(it->inatId);
            taxon.photoUrl = photo.photoUrl;
            taxon.photoAttribution = photo.attribution;
        } else if (!allBirds) {
            continue;   // not known to be one
        } else if (const taxonomy::Taxon found = m_lookedUp.value(code); found.inatId > 0) {
            if (has.contains(found.inatId))
                continue;
            taxon = found;
        } else {
            const auto names = m_names.namesOf(code);
            taxon.name = names->scientific;
            taxon.commonName = names->common;
        }
        taxon.rank = QStringLiteral("species");
        t.species = taxon.inatId;
        m_extras << t;
    }
    // The latest first, then by name.
    std::sort(m_extras.begin(), m_extras.end(), [this](const Target &x, const Target &y) {
        const auto sx = m_sightings.constFind(x.ebirdCode), sy = m_sightings.constFind(y.ebirdCode);
        const qint64 wx = sx == m_sightings.constEnd() ? 0 : sx->last.when.toSecsSinceEpoch();
        const qint64 wy = sy == m_sightings.constEnd() ? 0 : sy->last.when.toSecsSinceEpoch();
        return wx != wy ? wx > wy : x.count.taxon.name < y.count.taxon.name;
    });
}

void TargetsPage::updateEbirdLine(const QString &doing)
{
    // Out of sight, the keychain isn't opened for the key either.
    const bool on = m_ebirdReady && m_plan && area().known && m_birds.value_or(false);
    m_ebirdRow->setVisible(on);
    if (!on)
        return;
    const bool key = m_app.ebird().hasApiKey();
    const EbirdCheck *check = ebirdCheck();
    const bool fresh = check && check->at.secsTo(QDateTime::currentDateTime()) < kEbirdFreshMins * 60;
    QStringList parts;
    if (!doing.isEmpty()) {
        parts << doing.toHtmlEscaped();
    } else if (!key) {
        parts << tr("For birds, eBird can say what's been reported there lately, with a free key of your own.");
    } else {
        if (!m_ebirdProblem.isEmpty())
            parts << tr("%1.").arg(m_ebirdProblem.toHtmlEscaped());
        if (check) {
            const QLocale locale;
            parts << tr("Birds listed that were reported on eBird in the last 30 days: %1 (checked %2).")
                         .arg(m_latelyShown)
                         .arg(check->at.date() == QDate::currentDate()
                                  ? locale.toString(check->at.time(), QLocale::ShortFormat)
                                  : locale.toString(check->at, QLocale::ShortFormat));
            if (!plan::checksEbirdItself(*m_plan, QDate::currentDate()))
                parts << tr("Those reports are from now, not your trip's dates.");
            if (area().radiusKm > net::EbirdClient::kMaxRadiusKm)
                parts << tr("eBird looks up to %1 km from the middle.").arg(net::EbirdClient::kMaxRadiusKm);
        } else if (m_ebirdProblem.isEmpty()) {
            parts << tr("eBird knows what's been reported in the last 30 days. It hasn't been asked about this trip.");
        }
    }
    if (check || !ebirdHotspotIds().isEmpty())
        parts << ebirdCredit() + QLatin1Char('.');
    m_ebirdLine->setText(parts.join(QLatin1Char(' ')));
    m_ebirdButton->setText(!key                 ? tr("Connect eBird…")
                           : m_ebirdKeyRefused  ? tr("Change Key…")
                           : check              ? tr("Check Again")
                                                : tr("Check eBird"));
    m_ebirdButton->setVisible(!key || m_ebirdKeyRefused || !fresh || !m_ebirdProblem.isEmpty());
    m_ebirdButton->setEnabled(doing.isEmpty() && !isExporting());
}

QString TargetsPage::reportsKey(const QString &code) const
{
    return code + QLatin1Char('@') + ebirdAreaKey();
}

void TargetsPage::birdChosen()
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    const QString code = item ? item->data(NameColumn, kEbirdCodeRole).toString() : QString();
    if (code.isEmpty() || !canAskEbird() || m_ebirdRun)
        return;
    QPointer<TargetsPage> self(this);
    // A bird in no tree: iNaturalist's page for it, by its exact name.
    if (item->data(NameColumn, kInatIdRole).toLongLong() <= 0 && !m_lookedUp.contains(code)) {
        const QString name = item->data(NameColumn, kScientificRole).toString();
        m_app.inat().searchTaxa(name, QStringLiteral("species"),
                                [self, code, name](net::Outcome<QList<taxonomy::Taxon>> out) {
            if (!self || !out.ok())
                return;
            taxonomy::Taxon found;
            for (const taxonomy::Taxon &t : std::as_const(out.value))
                if (t.name.compare(name, Qt::CaseInsensitive) == 0
                    && t.ancestry.split(QLatin1Char('/')).contains(QString::number(plan::kBirds))) {
                    found = t;
                    break;
                }
            self->m_lookedUp.insert(code, found);
            if (self->isExporting())
                return;
            self->joinEbird();
            self->fill();
            self->updateMonthBars();
        });
    }
    // Where it's been, if anywhere lately.
    const QString key = reportsKey(code);
    if (!m_sightings.contains(code) || m_birdReports.contains(key))
        return;
    const Area a = area();
    m_app.ebird().recentOf(code, a.latitude, a.longitude, a.radiusKm,
                           [self, key](net::Outcome<QList<net::EbirdReport>> out) {
        if (!self || !out.ok())
            return;   // the newest is shown already
        self->m_birdReports.insert(key, out.value);
        self->showReports();
    });
}

void TargetsPage::showReports()
{
    constexpr int kShown = 6;
    const QTreeWidgetItem *item = m_tree->currentItem();
    const QString code = item ? item->data(NameColumn, kEbirdCodeRole).toString() : QString();
    m_map->setOverlays(mapOverlays());
    m_reports->setVisible(!code.isEmpty() && ebirdCheck());
    if (m_reports->isHidden()) {
        m_reports->clear();
        return;
    }
    const QLocale locale;
    const Area a = area();
    const auto sighting = m_sightings.constFind(code);
    QStringList lines{QStringLiteral("<b>%1</b>").arg(tr("Reported on eBird"))};
    if (sighting == m_sightings.constEnd()) {
        lines << tr("Not in the last 30 days near there.");
    } else {
        if (sighting->rare)
            lines << (sighting->confirmed ? tr("Rare there, or out of season.")
                                          : tr("Rare there, or out of season: not confirmed yet."));
        QList<net::EbirdReport> reports = m_birdReports.value(reportsKey(code));
        if (reports.isEmpty())
            reports << sighting->last;
        for (const net::EbirdReport &r : reports.mid(0, kShown)) {
            const double km = plan::distanceKm(a.latitude, a.longitude, r.latitude, r.longitude);
            QStringList parts{locale.toString(r.when.date(), QStringLiteral("d MMM")),
                              r.personal ? tr("a personal location") : r.place.toHtmlEscaped()};
            if (r.count > 0)
                parts << (r.count == 1 ? tr("1 bird") : tr("%1 birds").arg(r.count));
            parts << (km < 1 ? tr("under 1 km") : tr("%1 km").arg(qRound(km)));
            lines << parts.join(QStringLiteral(" \u00b7 "));
        }
        if (reports.size() > kShown)
            lines << (reports.size() == kShown + 1 ? tr("and 1 more place, on the map")
                                                  : tr("and %1 more places, on the map").arg(reports.size() - kShown));
    }
    lines << QStringLiteral("<a href=\"%1\">%2</a>").arg(net::ebirdSpeciesUrl(code), tr("Open on eBird"))
                 + QStringLiteral(" \u00b7 ") + ebirdCredit();
    m_reports->setText(lines.join(QStringLiteral("<br>")));
}

TaxonPanel::Info TargetsPage::info(qint64 inatId) const
{
    TaxonPanel::Info info;
    info.inatId = inatId;
    for (const Target &t : m_results + m_extras) {
        if (t.count.taxon.inatId != inatId)
            continue;
        info.name = t.count.taxon.name;
        info.commonName = t.count.taxon.commonName;
        info.rank = t.count.taxon.rank;
        info.photoUrl = t.count.taxon.photoUrl;
        info.attribution = t.count.taxon.photoAttribution;
        info.photoCount = m_photos.value(t.species);
        break;
    }
    return info;
}

} // namespace pl
