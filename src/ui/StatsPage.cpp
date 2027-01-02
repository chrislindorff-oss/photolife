#include "ui/StatsPage.h"

#include "app/Application.h"
#include "coverage/SpeciesIndex.h"
#include "db/Database.h"
#include "inat/PresenceCheck.h"
#include "net/INatClient.h"
#include "settings/Settings.h"
#include "taxonomy/LifeGroups.h"
#include "thumb/ThumbnailCache.h"
#include "ui/DialogParts.h"
#include "ui/EmptyCard.h"
#include "ui/FlowLayout.h"
#include "ui/InatTokenGetter.h"
#include "ui/RegionDialog.h"
#include "ui/SpeciesListDialog.h"
#include "ui/StatsCards.h"
#include "ui/TabHeader.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {

namespace {
constexpr int kPlacesShown = 6;
constexpr int kTopShown = 8;

QString num(int n)
{
    return QLocale().toString(n);
}

QString speciesCount(int n)
{
    return n == 1 ? QCoreApplication::translate("pl::StatsPage", "1 species")
                  : QCoreApplication::translate("pl::StatsPage", "%1 species").arg(num(n));
}

QString photoCount(int n)
{
    return n == 1 ? QCoreApplication::translate("pl::StatsPage", "1 photo")
                  : QCoreApplication::translate("pl::StatsPage", "%1 photos").arg(num(n));
}

QString dayText(const QString &iso)
{
    return QLocale().toString(QDate::fromString(iso, Qt::ISODate), QStringLiteral("d MMM yyyy"));
}
} // namespace

StatsPage::StatsPage(Application &app, QWidget *parent) : QWidget(parent), m_app(app)
{
    setObjectName(QStringLiteral("statsPage"));
    m_header = new TabHeader(QString(), this);
    m_period = new QComboBox(this);
    m_period->setObjectName(QStringLiteral("statsPeriod"));
    m_period->setToolTip(tr("Count all your photos, or only one year's: every card follows"));
    m_period->setAccessibleName(tr("Period"));
    m_period->addItem(tr("All time"), 0);
    m_header->addWidget(m_period);
    connect(m_period, &QComboBox::currentIndexChanged, this, [this] { fill(); });

    m_body = new QStackedWidget(this);
    m_empty = new EmptyCard(m_body);
    m_body->addWidget(m_empty);
    auto *scroll = new QScrollArea(m_body);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_page = new QWidget(scroll);
    buildCards();
    scroll->setWidget(m_page);
    m_body->addWidget(scroll);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 0);
    layout->addWidget(m_header);
    layout->addWidget(m_body, 1);

    m_changed.setSingleShot(true);
    m_changed.setInterval(400);   // a scan says so many times: once is enough
    connect(&m_changed, &QTimer::timeout, this, [this] {
        if (isVisible() && m_stale)
            reload();
    });

    m_reader = new inat::PresenceCheck(m_app.inat(), m_app.database().connectionName(), this);
    connect(m_reader, &inat::PresenceCheck::progress, this, [this](const QString &, int done, int) {
        m_inatNote->setText(done > 0 ? tr("Reading your observations from iNaturalist… %1 so far").arg(num(done))
                                     : tr("Reading your observations from iNaturalist…"));
    });
    connect(m_reader, &inat::PresenceCheck::finished, this, [this](const inat::PresenceCheck::Result &r) {
        m_inatProblem = r.ok          ? QString()
            : r.cancelled ? tr("Stopped before all your observations were read. Update carries on from there.")
                          : tr("Couldn't read your observations: %1").arg(r.error);
        m_stale = true;
        reload();
    });
    m_counter = new inat::RegionCounter(m_app.inat(), this);
    connect(m_counter, &inat::RegionCounter::progress, this, [this](int done, int total) {
        m_regionProgress->setRange(0, total);
        m_regionProgress->setValue(done);
    });
    connect(m_counter, &inat::RegionCounter::finished, this, [this](const inat::RegionCounts &counts) {
        m_region = counts;
        m_regionProblem.clear();
        fillRegion();
    });
    connect(m_counter, &inat::RegionCounter::failed, this, [this](const QString &error) {
        m_regionProblem = tr("Couldn't count the species there: %1").arg(error);
        fillRegion();
    });
    connect(&m_app.thumbnails(), &thumb::ThumbnailCache::ready, this, [this](const QString &key, int edge) {
        if (edge == thumb::ThumbnailCache::kGridPx && m_thumbKeys.contains(key))
            showThumbnails();
    });
    m_region = inat::RegionCounts::load(m_app.settings().statsRegion().first);
    sizeColumns();
    fill();
}

StatsPage::~StatsPage()
{
    if (m_thread) {   // it reads on its own connection, and only for a moment
        m_thread->disconnect(this);
        m_thread->wait();
        delete m_thread;
    }
}

// --- building ---------------------------------------------------------------

void StatsPage::buildCards()
{
    auto *layout = new QVBoxLayout(m_page);
    layout->setContentsMargins(4, 6, 10, 12);
    layout->setSpacing(12);

    m_photos = new StatTile(m_page);
    m_photos->setObjectName(QStringLiteral("statsPhotos"));
    m_species = new StatTile(m_page);
    m_species->setObjectName(QStringLiteral("statsSpecies"));
    m_new = new StatTile(m_page);
    m_new->setObjectName(QStringLiteral("statsNew"));
    m_places = new StatTile(m_page);
    m_places->setObjectName(QStringLiteral("statsPlaces"));
    m_tiles = new ColumnsLayout(170, 4, 12);
    for (StatTile *t : {m_photos, m_species, m_new, m_places})
        m_tiles->addWidget(t);
    layout->addLayout(m_tiles);
    connect(m_species, &StatTile::clicked, this, [this] {
        coverage::SpeciesQuery q;
        q.year = year();
        openSpecies(tr("Species Photographed, %1").arg(periodText()), q);
    });
    connect(m_new, &StatTile::clicked, this, [this] {
        coverage::SpeciesQuery q;
        q.year = m_stats.newSpeciesYear;
        q.onlyNew = true;
        openSpecies(tr("New Species in %1").arg(m_stats.newSpeciesYear), q);
    });

    m_cards = new ColumnsLayout(440, 3, 12);
    layout->addLayout(m_cards);
    layout->addStretch(1);

    // --- species by group
    auto *groups = new StatsCard(tr("Species by group"), m_page);
    m_groupBox = new QVBoxLayout;
    m_groupBox->setSpacing(0);
    groups->body()->addLayout(m_groupBox);
    m_cards->addWidget(groups);

    // --- you and iNaturalist
    m_inatCard = new StatsCard(tr("You and iNaturalist"), m_page);
    m_inatCard->setAccessibleName(m_inatCard->title());
    m_inatUpdate = new QPushButton(tr("Update"), m_inatCard);
    m_inatUpdate->setObjectName(QStringLiteral("statsInatUpdate"));
    auto *menu = new QMenu(m_inatUpdate);
    menu->setToolTipsVisible(true);
    menu->addAction(tr("Read New Observations"), this, [this] { readObservations(false); })
        ->setToolTip(tr("Those you've added on iNaturalist since the last reading"));
    menu->addAction(tr("Read All Again"), this, [this] { readObservations(true); })
        ->setToolTip(tr("Also picks up identifications that changed, and observations you deleted"));
    m_inatUpdate->setMenu(menu);
    m_inatCard->addHeaderWidget(m_inatUpdate);
    m_inatStop = new QPushButton(tr("Stop"), m_inatCard);
    connect(m_inatStop, &QPushButton::clicked, this, [this] { m_reader->cancel(); });
    m_inatCard->addHeaderWidget(m_inatStop);
    m_inatTotals = dialogSummary(m_inatCard);
    m_inatCard->body()->addWidget(m_inatTotals);
    m_inatBar = new BarRow(m_inatCard);
    m_inatCard->body()->addWidget(m_inatBar);
    m_inatLegend = new QWidget(m_inatCard);
    auto *legend = new FlowLayout(m_inatLegend, 8, 6);
    legend->setContentsMargins(0, 0, 0, 6);
    const QStringList names = {QStringLiteral("statsOnlyPhotos"), QStringLiteral("statsBoth"),
                               QStringLiteral("statsOnlyInat")};
    for (int i = 0; i < 3; ++i) {
        auto *part = new QPushButton(m_inatLegend);
        part->setObjectName(names.at(i));
        part->setCursor(Qt::PointingHandCursor);
        part->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        legend->addWidget(part);
        m_inatParts << part;
        connect(part, &QPushButton::clicked, this, [this, i] {
            const QString titles[] = {tr("Only in Your Photos, %1"), tr("In Your Photos and on iNaturalist, %1"),
                                      tr("Only on iNaturalist, %1")};
            const QList<qint64> ids[] = {m_split.all.onlyPhotos, m_split.all.both, m_split.all.onlyInat};
            openSpecies(titles[i].arg(periodText()), ids[i], true);
        });
    }
    m_inatCard->body()->addWidget(m_inatLegend);
    m_inatBox = new QVBoxLayout;
    m_inatBox->setSpacing(0);
    m_inatCard->body()->addLayout(m_inatBox);
    m_inatNote = m_inatCard->addNote();
    m_inatNote->setObjectName(QStringLiteral("statsInatNote"));
    auto *inatButtons = new QHBoxLayout;
    m_inatRead = new QPushButton(tr("Read My Observations"), m_inatCard);
    m_inatRead->setObjectName(QStringLiteral("statsInatRead"));
    connect(m_inatRead, &QPushButton::clicked, this, [this] { readObservations(false); });
    m_inatOpen = new QPushButton(tr("Open iNaturalist Tools"), m_inatCard);
    inatButtons->addWidget(m_inatRead);
    inatButtons->addWidget(m_inatOpen);
    inatButtons->addStretch(1);
    m_inatCard->body()->addLayout(inatButtons);
    m_cards->addWidget(m_inatCard);

    // --- over the years
    m_timeCard = new StatsCard(tr("Over the years"), m_page);
    m_speciesChart = new ColumnChart(QString(), ColumnChart::Style::Columns, m_timeCard);
    m_speciesChart->setObjectName(QStringLiteral("statsSpeciesChart"));
    m_speciesChart->setLegend(tr("New to you"), tr("Photographed before"));
    m_totalChart = new ColumnChart(tr("All species so far"), ColumnChart::Style::Area, m_timeCard);
    m_totalChart->setObjectName(QStringLiteral("statsTotalChart"));
    m_photosChart = new ColumnChart(tr("Photos"), ColumnChart::Style::Columns, m_timeCard);
    m_photosChart->setObjectName(QStringLiteral("statsPhotosChart"));
    for (ColumnChart *c : {m_speciesChart, m_totalChart, m_photosChart}) {
        m_timeCard->body()->addWidget(c);
        connect(c, &ColumnChart::clicked, this, [this](int i) {
            if (year() == 0 && i < m_stats.periods.size() && m_stats.periods.at(i).photos > 0)
                setYear(m_stats.periods.at(i).number);
        });
    }
    m_records = new QLabel(m_timeCard);
    m_records->setObjectName(QStringLiteral("statsRecords"));
    m_records->setWordWrap(true);
    m_timeCard->body()->addWidget(m_records);
    m_cards->addWidget(m_timeCard);

    // --- how much of a region
    m_regionCard = new StatsCard(tr("How much of a region?"), m_page);
    m_regionUpdate = new QPushButton(tr("Update"), m_regionCard);
    m_regionUpdate->setObjectName(QStringLiteral("statsRegionUpdate"));
    connect(m_regionUpdate, &QPushButton::clicked, this, &StatsPage::countRegion);
    m_regionStop = new QPushButton(tr("Stop"), m_regionCard);
    m_regionStop->setObjectName(QStringLiteral("statsRegionStop"));
    connect(m_regionStop, &QPushButton::clicked, this, [this] {
        m_counter->stop();
        m_regionProblem = tr("Stopped, so nothing was counted.");
        fillRegion();
    });
    m_regionChoose = new QPushButton(tr("Choose Region…"), m_regionCard);
    m_regionChoose->setObjectName(QStringLiteral("statsRegionChoose"));
    connect(m_regionChoose, &QPushButton::clicked, this, &StatsPage::chooseRegion);
    for (QPushButton *b : {m_regionStop, m_regionUpdate, m_regionChoose})
        m_regionCard->addHeaderWidget(b);
    m_regionBox = new QVBoxLayout;
    m_regionBox->setSpacing(0);
    m_regionCard->body()->addLayout(m_regionBox);
    m_regionProgress = new QProgressBar(m_regionCard);
    m_regionCard->body()->addWidget(m_regionProgress);
    m_regionNote = m_regionCard->addNote();
    m_regionNote->setObjectName(QStringLiteral("statsRegionNote"));
    m_cards->addWidget(m_regionCard);

    // --- most photographed
    m_topCard = new StatsCard(tr("Most photographed"), m_page);
    auto *top = new ColumnsLayout(110, 4, 12);
    for (int i = 0; i < kTopShown; ++i) {
        auto *tile = new SpeciesTile(m_topCard);
        m_topTiles << tile;
        top->addWidget(tile);
        connect(tile, &SpeciesTile::clicked, this, [this, i] {
            if (i < m_stats.top.size())
                emit showTaxon(m_stats.top.at(i).speciesId);
        });
    }
    m_topCard->body()->addLayout(top);
    m_cards->addWidget(m_topCard);

    // --- where
    auto *where = new StatsCard(tr("Where"), m_page);
    m_regionsTitle = dialogIntro(tr("States and countries"), where);
    m_regionsBox = new QVBoxLayout;
    m_regionsBox->setSpacing(0);
    m_townsTitle = dialogIntro(tr("Towns"), where);
    m_townsBox = new QVBoxLayout;
    m_townsBox->setSpacing(0);
    where->body()->addWidget(m_regionsTitle);
    where->body()->addLayout(m_regionsBox);
    where->body()->addWidget(m_townsTitle);
    where->body()->addLayout(m_townsBox);
    m_noPlace = where->addNote();
    m_cards->addWidget(where);
}

void StatsPage::setCardActions(QAction *addFolder, QAction *openInat)
{
    m_addFolder = m_empty->addButton(addFolder);
    connect(m_inatOpen, &QPushButton::clicked, openInat, &QAction::trigger);
    fill();
}

void StatsPage::sizeColumns()
{
    // Wide enough for a name, a bar and its numbers, at any text size.
    const int em = fontMetrics().horizontalAdvance(QLatin1Char('0'));
    m_tiles->setMinColumn(em * 22);
    m_cards->setMinColumn(em * 54);
}

void StatsPage::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
        if (m_cards)
            sizeColumns();
        if (m_data && m_data->library.ok)
            QTimer::singleShot(0, this, &StatsPage::fill);   // measured and coloured again
    }
    QWidget::changeEvent(event);
}

// --- reading ----------------------------------------------------------------

void StatsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // Once it's up, never while the window is being shown.
    if (m_stale)
        QTimer::singleShot(0, this, [this] {
            if (isVisible() && m_stale)
                reload();
        });
}

void StatsPage::libraryChanged()
{
    m_stale = true;
    if (isVisible())
        m_changed.start();
}

void StatsPage::reload()
{
    if (m_thread) {
        m_again = true;
        return;
    }
    m_stale = false;
    if (!m_app.database().isOpen())
        return;
    if (!m_data)
        fill();   // "Counting your photos…"
    auto result = std::make_shared<Loaded>();
    const CatalogueDescriptor descriptor = m_app.database().descriptor();
    const QString login = m_app.settings().inatUsername().trimmed();
    m_thread = QThread::create([result, descriptor, login] {
        Database db;
        if (!db.open(descriptor))
            return;
        coverage::SpeciesIndex index;
        if (!index.load(db.connectionName(), true))
            return;
        result->library = coverage::loadLibrary(db.connectionName(), index);
        result->observed = inat::loadObserved(db.connectionName(), login, index);
    });
    connect(m_thread, &QThread::finished, this, [this, result] {
        m_thread->deleteLater();
        m_thread = nullptr;
        loaded(result);
    });
    m_thread->start(QThread::LowPriority);
}

void StatsPage::loaded(const std::shared_ptr<Loaded> &data)
{
    if (data->library.ok || !m_data)
        m_data = data;
    m_previews.clear();
    fillYears();
    fill();
    emit filled();
    if (m_again) {
        m_again = false;
        m_stale = true;
        m_changed.start();
    }
}

// --- filling ----------------------------------------------------------------

int StatsPage::year() const
{
    return m_period->currentData().toInt();
}

void StatsPage::setYear(int year)
{
    if (const int i = m_period->findData(year); i >= 0)
        m_period->setCurrentIndex(i);
}

QString StatsPage::periodText() const
{
    return year() == 0 ? tr("All Time") : QString::number(year());
}

void StatsPage::fillYears()
{
    const int chosen = year();
    const QSignalBlocker block(m_period);
    m_period->clear();
    m_period->addItem(tr("All time"), 0);
    for (int y : coverage::libraryYears(m_data->library))
        m_period->addItem(QString::number(y), y);
    m_period->setCurrentIndex(std::max(0, m_period->findData(chosen)));
}

void StatsPage::fill()
{
    const bool counted = m_data && m_data->library.ok;
    m_stats = counted ? coverage::libraryStats(m_data->library, year(), kTopShown) : coverage::LibraryStats{};
    m_period->setEnabled(counted && !m_data->library.photos.isEmpty());
    if (!counted || m_data->library.photos.isEmpty()) {
        if (!m_data)
            m_empty->setMessage(tr("Counting your photos…"), tr("This takes a moment."));
        else if (!counted)
            m_empty->setMessage(tr("The catalogue couldn't be read"), tr("Try again in a moment."));
        else
            m_empty->setMessage(tr("No photos yet"),
                                tr("Add a folder of photos to see your species, places and years here."),
                                m_addFolder ? QList<QPushButton *>{m_addFolder} : QList<QPushButton *>{});
        m_header->setCount(tr("Your photography"));
        m_body->setCurrentIndex(0);
        return;
    }
    m_empty->clear();
    m_body->setCurrentIndex(1);
    m_header->setCount(tr("Your photography"), year() == 0 ? tr("· all time") : tr("· %1").arg(year()));
    fillTiles();
    fillGroups();
    fillTime();
    fillTop();
    fillPlaces();
    fillInat();
    fillRegion();
}

void StatsPage::fillTiles()
{
    m_photos->setNumber(m_stats.photos, m_stats.photos == 1 ? tr("photo") : tr("photos"),
                        tr("%1 named to species").arg(num(m_stats.namedPhotos)));
    m_species->setNumber(m_stats.species, tr("species"),
                         m_stats.groups.size() == 1 ? tr("in 1 group")
                                                    : tr("in %1 groups").arg(num(int(m_stats.groups.size()))));
    m_species->setOpens(m_stats.species > 0);
    m_new->setNumber(m_stats.newSpecies,
                     m_stats.newSpeciesYear > 0 ? tr("new in %1").arg(m_stats.newSpeciesYear) : tr("new species"),
                     tr("photographed for the first time"));
    m_new->setOpens(m_stats.newSpecies > 0);
    m_places->setNumber(m_stats.towns, m_stats.towns == 1 ? tr("place") : tr("places"),
                        m_stats.regions.size() == 1
                            ? tr("in 1 state or country")
                            : tr("in %1 states and countries").arg(num(int(m_stats.regions.size()))));
}

QList<BarRow *> StatsPage::rows(QVBoxLayout *box, QList<BarRow *> &kept, int count,
                                const std::function<void(int)> &opened)
{
    while (kept.size() < count) {
        auto *row = new BarRow(box->parentWidget());
        const int i = int(kept.size());
        connect(row, &BarRow::clicked, this, [opened, i] { opened(i); });
        box->addWidget(row);
        kept << row;
    }
    for (int i = 0; i < kept.size(); ++i) {
        kept.at(i)->setVisible(i < count);
        kept.at(i)->setOpens(true);
    }
    return kept.mid(0, count);
}

void StatsPage::fillGroups()
{
    const auto shown = rows(m_groupBox, m_groupRows, int(m_stats.groups.size()), [this](int i) {
        if (i >= m_stats.groups.size())
            return;
        coverage::SpeciesQuery q;
        q.year = year();
        q.group = m_stats.groups.at(i).group;
        openSpecies(tr("%1, %2").arg(taxonomy::lifeGroupName(*q.group), periodText()), q);
    });
    int largest = 0;
    for (const coverage::GroupCount &g : m_stats.groups)
        largest = std::max(largest, g.species);
    for (int i = 0; i < shown.size(); ++i) {
        const coverage::GroupCount &g = m_stats.groups.at(i);
        shown.at(i)->setValue(taxonomy::lifeGroupName(g.group), g.species, largest,
                              tr("%1 · %2").arg(speciesCount(g.species), photoCount(g.photos)));
    }
    alignRows(shown);
}

void StatsPage::fillTime()
{
    const bool months = year() > 0;
    m_timeCard->setTitle(months ? tr("Through %1").arg(year()) : tr("Over the years"));
    m_speciesChart->setTitle(months ? tr("Species photographed each month") : tr("Species photographed each year"));
    QStringList labels, tips, totalTips, photoTips;
    QList<int> species, fresh, totals, photos;
    int total = 0;
    for (const coverage::PeriodCount &p : m_stats.periods) {
        const QString name = months ? QLocale().standaloneMonthName(p.number, QLocale::ShortFormat)
                                    : QString::number(p.number);
        const QString full = months ? QLocale().standaloneMonthName(p.number) : name;
        labels << name;
        species << p.species;
        fresh << p.newSpecies;
        photos << p.photos;
        total += p.newSpecies;
        totals << total;
        const QString open = months || p.photos == 0 ? QString() : QLatin1Char('\n') + tr("Click to see only %1").arg(name);
        tips << tr("%1: %2, %3 new").arg(full, speciesCount(p.species), num(p.newSpecies)) + open;
        totalTips << tr("By the end of %1: %2").arg(full, speciesCount(total)) + open;
        photoTips << tr("%1: %2").arg(full, photoCount(p.photos)) + open;
    }
    m_speciesChart->setData(labels, species, fresh, tips);
    m_totalChart->setData(labels, totals, {}, totalTips);
    m_totalChart->setVisible(!months);
    m_photosChart->setTitle(months ? tr("Photos each month") : tr("Photos each year"));
    m_photosChart->setData(labels, photos, {}, photoTips);
    for (ColumnChart *c : {m_speciesChart, m_totalChart, m_photosChart})
        c->setClickable(!months);

    QStringList lines;
    if (m_stats.bestDaySpecies > 0)
        lines << tr("<b>Best day:</b> %1 on %2").arg(speciesCount(m_stats.bestDaySpecies), dayText(m_stats.bestDay));
    if (m_stats.busiestMonthPhotos > 0) {
        const QDate month = QDate::fromString(m_stats.busiestMonth + QStringLiteral("-01"), Qt::ISODate);
        lines << tr("<b>Busiest month:</b> %1 in %2")
                     .arg(photoCount(m_stats.busiestMonthPhotos), QLocale().toString(month, QStringLiteral("MMMM yyyy")));
    }
    if (m_stats.longestRun > 1)
        lines << tr("<b>Longest run:</b> photos on %1 days in a row, %2 to %3")
                     .arg(num(m_stats.longestRun), dayText(m_stats.longestRunFrom), dayText(m_stats.longestRunTo));
    if (m_stats.undatedPhotos > 0)
        lines << (m_stats.undatedPhotos == 1 ? tr("1 photo has no date, so it's in no year.")
                                             : tr("%1 photos have no date, so they're in no year.")
                                                   .arg(num(m_stats.undatedPhotos)));
    m_records->setText(lines.join(QStringLiteral("<br>")));
    m_records->setVisible(!lines.isEmpty());
}

void StatsPage::fillTop()
{
    QList<int> missing;
    for (const coverage::TopSpecies &t : m_stats.top)
        if (!m_previews.contains(t.captureId))
            missing << t.captureId;
    m_previews.insert(coverage::photoPreviews(m_app.database().connectionName(), missing));
    for (int i = 0; i < m_topTiles.size(); ++i) {
        SpeciesTile *tile = m_topTiles.at(i);
        tile->setVisible(i < m_stats.top.size());
        if (i >= m_stats.top.size())
            continue;
        const coverage::TopSpecies &t = m_stats.top.at(i);
        const coverage::LibrarySpecies s = m_data->library.species.value(t.speciesId);
        tile->setSpecies(s.commonName.isEmpty() ? s.name : s.commonName, photoCount(t.photos));
    }
    m_topCard->setVisible(!m_stats.top.isEmpty());
    showThumbnails();
}

void StatsPage::showThumbnails()
{
    m_thumbKeys.clear();
    for (int i = 0; i < m_stats.top.size() && i < m_topTiles.size(); ++i) {
        const coverage::PhotoPreview p = m_previews.value(m_stats.top.at(i).captureId);
        m_thumbKeys.insert(thumb::ThumbnailCache::keyFor(p.contentHash, p.path), i);
        m_topTiles.at(i)->setPhoto(
            p.path.isEmpty() ? QPixmap()
                             : m_app.thumbnails().thumbnail(p.contentHash, p.path, thumb::ThumbnailCache::kGridPx));
    }
}

void StatsPage::fillPlaces()
{
    const auto list = [this](QVBoxLayout *box, QList<BarRow *> &kept, bool towns) {
        const QList<coverage::PlaceTotal> &places = towns ? m_stats.townList : m_stats.regions;
        const int count = std::min(kPlacesShown, int(places.size()));
        const auto shown = rows(box, kept, count, [this, towns](int i) {
            const QList<coverage::PlaceTotal> &now = towns ? m_stats.townList : m_stats.regions;
            if (i >= now.size())
                return;
            coverage::SpeciesQuery q;
            q.year = year();
            q.placeKey = now.at(i).key;
            openSpecies(tr("%1, %2").arg(now.at(i).name, periodText()), q);
        });
        for (int i = 0; i < count; ++i) {
            const coverage::PlaceTotal &p = places.at(i);
            shown.at(i)->setValue(p.name, p.species, places.first().species,
                                  tr("%1 · %2").arg(speciesCount(p.species), photoCount(p.photos)));
            shown.at(i)->setToolTip(p.key);
        }
        return shown;
    };
    const auto regions = list(m_regionsBox, m_regionRows, false);
    const auto towns = list(m_townsBox, m_townRows, true);
    alignRows(regions + towns);
    m_regionsTitle->setVisible(!regions.isEmpty());
    m_townsTitle->setVisible(!towns.isEmpty());
    if (m_stats.photosWithoutPlace == 0)
        m_noPlace->setText(QString());
    else if (regions.isEmpty())
        m_noPlace->setText(tr("No places are known yet. Places come from your photos' locations: add them from the "
                              "Map tab or a GPS track."));
    else
        m_noPlace->setText(m_stats.photosWithoutPlace == 1
                               ? tr("1 photo has no known place.")
                               : tr("%1 photos have no known place.").arg(num(m_stats.photosWithoutPlace)));
    m_noPlace->setVisible(!m_noPlace->text().isEmpty());
}

// --- you and iNaturalist ----------------------------------------------------

void StatsPage::fillInat()
{
    const bool reading = m_reader->isRunning();
    const QString login = m_app.settings().inatUsername().trimmed();
    const bool known = m_data && !login.isEmpty() && m_data->observed.login == login && !m_data->observed.rows.isEmpty();
    m_inatCard->setVisible(m_advanced);
    m_inatUpdate->setVisible(known && !reading);
    m_inatStop->setVisible(reading);
    m_inatOpen->setVisible(login.isEmpty());
    m_inatRead->setVisible(!login.isEmpty() && !known && !reading);
    for (QWidget *w : {static_cast<QWidget *>(m_inatTotals), static_cast<QWidget *>(m_inatBar), m_inatLegend})
        w->setVisible(known);
    if (!known) {
        rows(m_inatBox, m_inatRows, 0, {});
        m_split = {};
        if (!reading)
            m_inatNote->setText(
                login.isEmpty() ? tr("Enter your iNaturalist username in iNaturalist Tools to see which of your "
                                     "species are also among your observations.")
                : !m_inatProblem.isEmpty()
                    ? m_inatProblem
                    : tr("See which of your species are also among your iNaturalist observations. Reading them takes "
                         "a minute or so the first time."));
        return;
    }
    m_split = inat::compareWithObserved(m_data->library, m_data->observed, year());
    const inat::SpeciesSplit &all = m_split.all;
    const int together = all.photographed() + int(all.onlyInat.size());
    m_inatTotals->setText(tr("%1 in your photos, %2 on iNaturalist")
                              .arg(speciesCount(all.photographed()), num(all.observed())));
    m_inatBar->setSplit(QString(), int(all.onlyPhotos.size()), int(all.both.size()), int(all.onlyInat.size()),
                        together, QString());
    m_inatBar->setAccessibleName(m_inatTotals->text());
    const QList<int> counts = {int(all.onlyPhotos.size()), int(all.both.size()), int(all.onlyInat.size())};
    const QStringList words = {tr("%1 only in your photos"), tr("%1 in both"), tr("%1 only on iNaturalist")};
    const int box = fontMetrics().height() * 3 / 4;
    for (int i = 0; i < 3; ++i) {
        m_inatParts.at(i)->setText(QLatin1Char(' ') + words.at(i).arg(num(counts.at(i))));
        m_inatParts.at(i)->setIcon(splitSwatch(i, box, devicePixelRatioF()));
        m_inatParts.at(i)->setIconSize({box, box});
        m_inatParts.at(i)->setEnabled(counts.at(i) > 0);
    }
    const auto shown = rows(m_inatBox, m_inatRows, int(m_split.groups.size()), [this](int i) {
        if (i >= m_split.groups.size())
            return;
        const inat::SpeciesSplit &g = m_split.groups.at(i);
        openSpecies(tr("%1 in Your Photos and on iNaturalist, %2").arg(taxonomy::lifeGroupName(g.group), periodText()),
                    g.onlyPhotos + g.both + g.onlyInat, true);
    });
    int largest = 1;
    for (const inat::SpeciesSplit &g : m_split.groups)
        largest = std::max(largest, g.photographed() + int(g.onlyInat.size()));
    for (int i = 0; i < shown.size(); ++i) {
        const inat::SpeciesSplit &g = m_split.groups.at(i);
        shown.at(i)->setSplit(taxonomy::lifeGroupName(g.group), int(g.onlyPhotos.size()), int(g.both.size()),
                              int(g.onlyInat.size()), largest,
                              tr("%1 in photos · %2 on iNat").arg(num(g.photographed()), num(g.observed())));
        shown.at(i)->setToolTip(tr("%1 only in your photos, %2 in both, %3 only on iNaturalist")
                                    .arg(num(int(g.onlyPhotos.size())), num(int(g.both.size())),
                                         num(int(g.onlyInat.size()))));
    }
    alignRows(shown);
    if (reading)
        return;   // its progress is the note
    QStringList note;
    if (!m_inatProblem.isEmpty())
        note << m_inatProblem;
    if (m_data->observed.readAt.isValid())
        note << tr("Your observations as at %1.")
                    .arg(QLocale().toString(m_data->observed.readAt.toLocalTime().date(), QStringLiteral("d MMM yyyy")));
    if (m_split.observationsAboveSpecies > 0)
        note << (m_split.observationsAboveSpecies == 1
                     ? tr("1 observation isn't identified to a species, so it isn't counted.")
                     : tr("%1 observations aren't identified to a species, so they aren't counted.")
                           .arg(num(m_split.observationsAboveSpecies)));
    m_inatNote->setText(note.join(QLatin1Char(' ')));
}

void StatsPage::readObservations(bool all)
{
    const QString login = m_app.settings().inatUsername().trimmed();
    if (m_reader->isRunning() || login.isEmpty() || (m_canEdit && !m_canEdit()))
        return;
    const QString token = m_app.settings().inatApiToken();
    m_app.inat().setAccessToken(InatTokenGetter::isUsable(token) ? token : QString());
    m_inatProblem.clear();
    m_reader->startReading(login, all);
    fillInat();
}

// --- how much of a region ---------------------------------------------------

void StatsPage::fillRegion()
{
    const auto [placeId, placeName] = m_app.settings().statsRegion();
    const bool counting = m_counter->isRunning();
    const bool known = m_region && m_region->placeId == placeId && m_data;
    m_regionCard->setVisible(m_advanced);
    m_regionCard->setTitle(placeId > 0 ? tr("How much of %1?").arg(placeName) : tr("How much of a region?"));
    m_regionChoose->setText(placeId > 0 ? tr("Change…") : tr("Choose Region…"));
    m_regionChoose->setVisible(!counting);
    m_regionUpdate->setText(known ? tr("Update") : tr("Count"));
    m_regionUpdate->setVisible(placeId > 0 && !counting);
    m_regionStop->setVisible(counting);
    m_regionProgress->setVisible(counting);

    struct Line
    {
        qint64 group;
        int yours;
        int recorded;
    };
    QList<Line> lines;
    int notAsked = 0;
    if (known) {
        coverage::SpeciesQuery q;
        q.year = year();
        QHash<qint64, int> yours;
        int all = 0;
        const QHash<qint64, int> photographed = coverage::speciesFor(m_data->library, q);
        for (auto it = photographed.cbegin(); it != photographed.cend(); ++it) {
            if (!m_region->asked.contains(it.key()))
                ++notAsked;
            if (!m_region->found.contains(it.key()))
                continue;
            ++all;
            ++yours[m_data->library.species.value(it.key()).group];
        }
        lines.append({-1, all, m_region->recorded.value(0)});
        for (const taxonomy::LifeGroup &g : taxonomy::lifeGroups())
            lines.append({g.inatId, yours.value(g.inatId), m_region->recordedIn(g.inatId)});
        lines.append({0, yours.value(0), m_region->recordedIn(0)});
        lines.removeIf([](const Line &l) { return l.recorded <= 0; });
    }
    const auto shown = rows(m_regionBox, m_coverRows, int(lines.size()), [this](int i) {
        const qint64 group = m_coverRows.at(i)->property("group").toLongLong();
        coverage::SpeciesQuery q;
        q.year = year();
        if (group >= 0)
            q.group = group;
        QList<qint64> ids = coverage::speciesFor(m_data->library, q).keys();
        ids.removeIf([this](qint64 id) { return !m_region || !m_region->found.contains(id); });
        const QString what = group < 0 ? tr("All Species") : taxonomy::lifeGroupName(group);
        openSpecies(tr("%1 of %2, %3").arg(what, m_app.settings().statsRegion().second, periodText()), ids, false);
    });
    for (int i = 0; i < shown.size(); ++i) {
        const Line &l = lines.at(i);
        shown.at(i)->setProperty("group", l.group);
        const double share = 100.0 * l.yours / l.recorded;
        const QString percent = l.yours > 0 && share < 1 ? tr("under 1%") : tr("%1%").arg(int(share));
        shown.at(i)->setPart(l.group < 0 ? tr("All species") : taxonomy::lifeGroupName(l.group), l.yours, l.recorded,
                             tr("%1 of %2 · %3").arg(num(l.yours), num(l.recorded), percent));
        shown.at(i)->setOpens(l.yours > 0);
    }
    alignRows(shown);

    QStringList note;
    if (counting)
        note << tr("Asking iNaturalist which species are recorded there…");
    else if (!m_regionProblem.isEmpty())
        note << m_regionProblem;
    if (placeId <= 0)
        note << tr("Choose a state, country or park to see how many of the species recorded there on iNaturalist "
                   "you've photographed.");
    else if (known) {
        note << tr("Species recorded there on iNaturalist that you've photographed anywhere, as at %1.")
                    .arg(QLocale().toString(m_region->countedAt.toLocalTime().date(), QStringLiteral("d MMM yyyy")));
        if (notAsked > 0)
            note << (notAsked == 1 ? tr("1 species you've photographed since isn't included: press Update.")
                                   : tr("%1 species you've photographed since aren't included: press Update.")
                                         .arg(num(notAsked)));
    } else if (!counting && m_regionProblem.isEmpty())
        note << tr("Press Count to ask iNaturalist. It takes about half a minute.");
    m_regionNote->setText(note.join(QLatin1Char(' ')));
}

void StatsPage::chooseRegion()
{
    auto *dialog = new RegionDialog(m_app.inat(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &RegionDialog::chosen, this, [this](qint64 placeId, const QString &name) {
        m_app.settings().setStatsRegion(placeId, name);
        m_regionProblem.clear();
        m_region = inat::RegionCounts::load(placeId);
        if (m_region)
            fillRegion();
        else
            countRegion();
    });
    dialog->open();
}

void StatsPage::countRegion()
{
    const auto [placeId, name] = m_app.settings().statsRegion();
    if (!m_data || placeId <= 0 || m_counter->isRunning())
        return;
    m_regionProblem.clear();
    m_counter->start(placeId, name, m_data->library.species.keys());
    fillRegion();
}

// --- the rest ---------------------------------------------------------------

void StatsPage::setAdvanced(bool advanced)
{
    m_advanced = advanced;
    m_inatCard->setVisible(advanced);
    m_regionCard->setVisible(advanced);
}

void StatsPage::openSpecies(const QString &title, const coverage::SpeciesQuery &query)
{
    openSpecies(title, coverage::speciesFor(m_data->library, query).keys(), false);
}

void StatsPage::openSpecies(const QString &title, const QList<qint64> &ids, bool withObservations)
{
    coverage::SpeciesQuery q;
    q.year = year();
    const QHash<qint64, int> photos = coverage::speciesFor(m_data->library, q);
    QList<SpeciesListDialog::Row> list;
    for (qint64 id : ids) {
        const auto mine = m_data->library.species.constFind(id);
        const coverage::LibrarySpecies s =
            mine != m_data->library.species.constEnd() ? *mine : m_data->observed.species.value(id);
        list.append({id, s.name, s.commonName, photos.value(id),
                     withObservations ? m_split.observations.value(id) : -1, s.firstDay});
    }
    auto *dialog = new SpeciesListDialog(title, list, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &SpeciesListDialog::showTaxon, this, &StatsPage::showTaxon);
    dialog->open();
}

} // namespace pl
