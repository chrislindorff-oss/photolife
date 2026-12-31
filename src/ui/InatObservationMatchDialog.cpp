#include "ui/InatObservationMatchDialog.h"

#include "net/INatClient.h"
#include "net/PhotoCache.h"
#include "thumb/ThumbnailCache.h"
#include "ui/DialogParts.h"
#include "ui/MatchCopyPanel.h"
#include "ui/MatchPairPanel.h"
#include "ui/MatchRowDelegate.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTimeEdit>
#include <QTimeZone>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {

namespace Matcher = inat::ObservationMatcher;

namespace {

QString smallUrl(const taxonomy::Observation &obs)
{
    return obs.photos.isEmpty() ? QString() : obs.photos.first().previewUrl;
}

} // namespace

InatObservationMatchDialog::InatObservationMatchDialog(net::INatClient &inat, net::PhotoCache &photos,
                                                       const QString &userLogin, const Selection &selection,
                                                       QWidget *parent, thumb::ThumbnailCache *thumbs)
    : QDialog(parent), m_inat(inat), m_photos(photos), m_thumbs(thumbs), m_userLogin(userLogin),
      m_selection(selection), m_items(selection.shown)
{
    setWindowTitle(tr("Match Photos with iNaturalist Observations"));
    setModal(true);
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    const QSize room = screen() ? screen()->availableSize() - QSize(40, 60) : QSize(1240, 820);
    resize(QSize(1240, 820).boundedTo(room));

    // In the order they were taken.
    std::stable_sort(m_items.begin(), m_items.end(), [](const Selection::Photo &a, const Selection::Photo &b) {
        const QDateTime ta = a.taken.isValid() ? a.taken : QDateTime(a.date, QTime(12, 0), QTimeZone::utc());
        const QDateTime tb = b.taken.isValid() ? b.taken : QDateTime(b.date, QTime(12, 0), QTimeZone::utc());
        if (!ta.isValid() || !tb.isValid())
            return ta.isValid() && !tb.isValid();
        return ta < tb;
    });
    m_rows = QList<Row>(m_items.size());
    m_context.rangeFrom = m_selection.from;
    m_context.rangeTo = m_selection.to;
    m_context.renaming = m_selection.fromReview;
    m_anyTimed = std::any_of(m_items.cbegin(), m_items.cend(),
                             [](const Selection::Photo &p) { return p.taken.isValid(); });
    m_window = m_anyTimed ? Window(std::clamp(m_selection.window, 0, 2)) : Window::Days;
    const bool several = m_items.size() > 1;

    m_summary = dialogSummary(this);
    m_summary->setObjectName(QStringLiteral("matchSummary"));
    m_status = new DialogMessage(this);
    m_status->setObjectName(QStringLiteral("matchMessage"));

    // Which rows are listed, how near in time, and the camera's clock.
    auto *bar = new QHBoxLayout;
    auto *chipGroup = new QButtonGroup(this);
    const char *chipNames[4] = {"matchShowAll", "matchShowCheck", "matchShowWithout", "matchShowMatched"};
    for (int f = All; f <= Matched; ++f) {
        auto *chip = new QToolButton(this);
        chip->setObjectName(QLatin1String(chipNames[f]));
        chip->setProperty("chip", true);
        chip->setCheckable(true);
        chip->setChecked(f == All);
        chip->setVisible(several);
        chipGroup->addButton(chip, f);
        m_chips[f] = chip;
        bar->addWidget(chip);
    }
    connect(chipGroup, &QButtonGroup::idClicked, this, [this](int id) {
        m_filter = Filter(id);
        applyFilter();
    });
    bar->addStretch(1);
    bar->addWidget(new QLabel(tr("Look within"), this));
    m_windowBox = new QComboBox(this);
    m_windowBox->setObjectName(QStringLiteral("matchWindow"));
    m_windowBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_windowBox->addItems({tr("%1 minutes").arg(Matcher::kMinutes), tr("%1 hours").arg(Matcher::kHours),
                           tr("a day either side")});
    m_windowBox->setCurrentIndex(int(m_window));
    m_windowBox->setEnabled(m_anyTimed);
    m_windowBox->setToolTip(m_anyTimed ? tr("How near in time an observation must be to be matched with a photo by "
                                            "itself. The number is how many of your observations that takes in.")
                                       : tr("The photos' times aren't known (no EXIF date and time), so only their "
                                            "dates can be matched."));
    connect(m_windowBox, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (m_syncing || index < 0)
            return;
        m_window = Window(index);
        rematch();
    });
    bar->addWidget(m_windowBox);
    bar->addSpacing(10);
    bar->addWidget(new QLabel(tr("Camera clock"), this));
    m_clock = new QComboBox(this);
    m_clock->setObjectName(QStringLiteral("matchClock"));
    m_clock->addItems({tr("is right"), tr("was behind by"), tr("was ahead by")});
    m_clock->setEnabled(m_anyTimed);
    m_clock->setToolTip(tr("If the camera's clock was wrong, allow for it here. It's only for matching: the photos' "
                           "own dates and times aren't changed."));
    m_clockBy = new QTimeEdit(QTime(1, 0), this);
    m_clockBy->setObjectName(QStringLiteral("matchClockBy"));
    m_clockBy->setDisplayFormat(tr("H 'h' mm 'min'"));
    m_clockBy->setToolTip(m_clock->toolTip());
    m_clockBy->setKeyboardTracking(false);
    m_clockBy->hide();
    const auto clockEdited = [this] {
        if (m_syncing)
            return;
        const int sign = m_clock->currentIndex() == 1 ? 1 : m_clock->currentIndex() == 2 ? -1 : 0;
        m_suggestionDone = true;
        setClockOffset(sign * QTime(0, 0).secsTo(m_clockBy->time()));
    };
    connect(m_clock, &QComboBox::currentIndexChanged, this, clockEdited);
    connect(m_clockBy, &QTimeEdit::timeChanged, this, clockEdited);
    bar->addWidget(m_clock);
    bar->addWidget(m_clockBy);

    m_clockRow = new QWidget(this);
    m_clockRow->setObjectName(QStringLiteral("matchClockSuggestion"));
    auto *clockLayout = new QHBoxLayout(m_clockRow);
    clockLayout->setContentsMargins(0, 0, 0, 0);
    m_clockMessage = new DialogMessage(m_clockRow);
    m_allow = new QPushButton(tr("Allow for It"), m_clockRow);
    m_allow->setObjectName(QStringLiteral("matchAllowClock"));
    m_allow->setAutoDefault(false);
    connect(m_allow, &QPushButton::clicked, this, [this] {
        m_suggestionDone = true;
        setClockOffset(m_suggested.value_or(0));
    });
    clockLayout->addWidget(m_clockMessage, 1);
    clockLayout->addWidget(m_allow);
    m_clockRow->hide();

    // A row for each photo.
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("matchRows"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({tr("Your photo"), tr("Apart"), tr("Your iNaturalist observation")});
    m_tree->headerItem()->setTextAlignment(ApartColumn, Qt::AlignCenter);
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tree->setItemDelegate(new MatchRowDelegate(m_tree));
    m_tree->header()->setSectionsMovable(false);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(PhotoColumn, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(ApartColumn, QHeaderView::Fixed);
    m_tree->header()->setSectionResizeMode(ObservationColumn, QHeaderView::Stretch);
    m_tree->header()->resizeSection(ApartColumn, 170);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->installEventFilter(this);
    for (int i = 0; i < m_items.size(); ++i)
        new QTreeWidgetItem(m_tree);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &InatObservationMatchDialog::contextMenu);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (!m_syncing)
            showCurrent();
    });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] {
        if (!m_syncing)
            showCurrent();
    });
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
        if (m_syncing || column != PhotoColumn)
            return;
        const int row = m_tree->indexOfTopLevelItem(item);
        const bool on = item->checkState(PhotoColumn) == Qt::Checked;
        if (row < 0 || on == m_rows.at(row).ticked)
            return;
        m_rows[row].ticked = on;
        m_rows[row].unticked = !on;
        if (on && m_rows.at(row).verdict.state != State::Matched) {   // seen, and accepted
            m_rows[row].byHand = true;
            m_rows[row].verdict = {State::Matched, {}};
        }
        refreshRow(row);
        refreshCounts();
        if (row == currentRow())
            updateChosen();
    });

    m_pair = new MatchPairPanel(m_photos, m_thumbs, this);
    m_pair->nearbyList()->installEventFilter(this);
    connect(m_pair, &MatchPairPanel::useRequested, this, &InatObservationMatchDialog::useShownForSelected);
    connect(m_pair, &MatchPairPanel::noMatchRequested, this, &InatObservationMatchDialog::unmatchSelected);
    connect(m_pair, &MatchPairPanel::observationShown, this, &InatObservationMatchDialog::updateChosen);

    auto *split = new QSplitter(Qt::Vertical, this);
    split->setChildrenCollapsible(false);
    split->addWidget(m_tree);
    split->addWidget(m_pair);
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 3);
    split->setSizes({270, 400});
    m_tree->setMinimumHeight(150);
    m_tree->setVisible(several);

    m_copy = new MatchCopyPanel(m_selection.preferCommonName, this);
    auto *copyScroll = new QScrollArea(this);
    copyScroll->setWidgetResizable(true);
    copyScroll->setFrameShape(QFrame::NoFrame);
    copyScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    copyScroll->setWidget(m_copy);
    copyScroll->setFixedWidth(std::max(280, fontMetrics().averageCharWidth() * 33));
    connect(m_copy, &MatchCopyPanel::changed, this, [this] {
        m_applySummary->setText(m_copy->summary());
        m_buttons->button(QDialogButtonBox::Ok)->setEnabled(m_searched && pairedCount() > 0 && m_copy->anything());
    });

    auto *middle = new QHBoxLayout;
    middle->setSpacing(12);
    middle->addWidget(split, 1);
    middle->addWidget(copyScroll);

    m_applySummary = new QLabel(this);
    m_applySummary->setObjectName(QStringLiteral("matchApplySummary"));
    m_applySummary->setWordWrap(true);
    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    for (QAbstractButton *b : m_buttons->buttons())
        if (auto *push = qobject_cast<QPushButton *>(b))
            push->setAutoDefault(false);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *foot = new QHBoxLayout;
    foot->addWidget(m_applySummary, 1);
    foot->addWidget(m_buttons);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(8);
    layout->addWidget(m_summary);
    layout->addLayout(bar);
    layout->addWidget(m_status);
    layout->addWidget(m_clockRow);
    layout->addLayout(middle, 1);
    layout->addLayout(foot);

    connect(&m_photos, &net::PhotoCache::ready, this, [this](const QString &url) {
        for (int i = 0; i < m_rows.size(); ++i)
            if (const taxonomy::Observation *obs = observation(m_rows.at(i).observation); obs && smallUrl(*obs) == url)
                refreshRow(i);
    });
    if (m_thumbs)
        connect(m_thumbs, &thumb::ThumbnailCache::ready, this, [this](const QString &key, int) {
            for (int i = 0; i < m_items.size(); ++i)
                if (key == thumb::ThumbnailCache::keyFor(m_items.at(i).contentHash, m_items.at(i).path))
                    refreshRow(i);
        });

    refreshRows();
    if (!m_items.isEmpty())
        m_tree->setCurrentItem(m_tree->topLevelItem(0));
    (several ? static_cast<QWidget *>(m_tree) : m_pair)->setFocus();
    QList<QDate> days;
    for (const Selection::Photo &p : std::as_const(m_items))
        days << Matcher::photoDates(p, m_context);
    search(days);
}

// --- results -----------------------------------------------------------------

QList<std::optional<taxonomy::Observation>> InatObservationMatchDialog::pairs() const
{
    QList<std::optional<taxonomy::Observation>> out;
    for (const Row &row : m_rows) {
        const taxonomy::Observation *obs = row.ticked ? observation(row.observation) : nullptr;
        out << (obs ? std::optional<taxonomy::Observation>(*obs) : std::nullopt);
    }
    return out;
}

int InatObservationMatchDialog::pairedCount() const
{
    return int(std::count_if(m_rows.cbegin(), m_rows.cend(), [](const Row &r) { return r.ticked; }));
}

bool InatObservationMatchDialog::applyCoordinates() const
{
    return m_copy->choices().location;
}

bool InatObservationMatchDialog::applySpecies() const
{
    return m_copy->choices().species;
}

bool InatObservationMatchDialog::replaceExistingCoordinates() const
{
    return m_copy->choices().replaceLocation;
}

bool InatObservationMatchDialog::rememberObservation() const
{
    return m_copy->choices().link;
}

bool InatObservationMatchDialog::renameFiles() const
{
    return m_copy->choices().rename;
}

bool InatObservationMatchDialog::renameWithCommonName() const
{
    return m_copy->choices().commonName;
}

QString InatObservationMatchDialog::renameName(const taxonomy::Observation &obs) const
{
    return Matcher::renameName(obs, renameWithCommonName());
}

const taxonomy::Observation *InatObservationMatchDialog::observation(qint64 id) const
{
    if (id <= 0)
        return nullptr;
    for (const taxonomy::Observation &o : m_found)
        if (o.id == id)
            return &o;
    return nullptr;
}

// --- searching ---------------------------------------------------------------

void InatObservationMatchDialog::search(QList<QDate> days)
{
    m_runs = Matcher::dateRuns(std::move(days));
    m_searched = false;
    m_failure.clear();
    m_status->show(tr("Searching your iNaturalist observations\u2026"));
    refreshCounts();
    runSearch(0, 1);
}

void InatObservationMatchDialog::runSearch(int run, int page)
{
    if (run >= m_runs.size()) {
        m_searched = true;
        rematch();
        return;
    }
    // A day either side, the same window InatObservationFetcher::looksLikeDuplicate()
    // uses to decide two records plausibly describe the same sighting.
    const QDate from = m_runs.at(run).first.addDays(-1);
    const QDate to = m_runs.at(run).second.addDays(1);
    QPointer<InatObservationMatchDialog> self(this);
    m_inat.fetchObservations(
        m_userLogin, {}, 0, from, to, page,
        [self, run, page, from, to](net::Outcome<net::ObservationPage> out) {
            if (!self)
                return;
            if (!out.ok()) {
                self->m_failure = tr("Search failed: %1").arg(out.error);
                self->m_searched = !self->m_found.isEmpty();   // what did come can still be used
                self->rematch();
                return;
            }
            int fetched = 0;
            for (const taxonomy::Observation &o : std::as_const(out.value.results)) {
                ++fetched;
                if (!self->observation(o.id))
                    self->m_found << o;
            }
            if (page < kMaxPages && fetched > 0 && page * 200 < out.value.totalResults) {
                self->runSearch(run, page + 1);
                return;
            }
            for (QDate d = from; d <= to; d = d.addDays(1))
                self->m_searchedDays.insert(d);
            self->runSearch(run + 1, 1);
        });
}

// --- matching ----------------------------------------------------------------

void InatObservationMatchDialog::rematch()
{
    const QList<Matcher::Pairing> automatic = Matcher::pairPhotos(m_items, m_found, m_window, m_context);
    for (int i = 0; i < m_rows.size(); ++i) {
        Row &row = m_rows[i];
        if (row.byHand)
            continue;
        const Matcher::Pairing pairing = automatic.value(i);
        const bool same = row.observation == pairing.observation;
        row.observation = pairing.observation;
        row.verdict = Matcher::classify(m_items.at(i), observation(row.observation), pairing.tied, m_found, m_context);
        row.unticked = row.unticked && same;
        row.ticked = row.verdict.state == State::Matched && !row.unticked;
    }

    // How many each choice of window takes in, and what was found.
    int counts[3] = {}, noTime = 0;
    for (int w = 0; w < 3; ++w) {
        int n = 0;
        counts[w] = int(Matcher::withinWindow(m_found, m_items, Window(w), m_context, &n).size());
        if (Window(w) == m_window)
            noTime = n;
        const QString label = w == 0   ? tr("%1 minutes").arg(Matcher::kMinutes)
                              : w == 1 ? tr("%1 hours").arg(Matcher::kHours)
                                       : tr("a day either side");
        m_windowBox->setItemText(w, m_searched ? QStringLiteral("%1 (%2)").arg(label).arg(counts[w]) : label);
    }
    if (!m_failure.isEmpty()) {
        m_status->show(m_failure, QStringLiteral("error"));
    } else if (m_searched) {
        QStringList text;
        if (!m_selection.photoName.isEmpty())
            text << tr("Filed as \u201C%1\u201D.").arg(m_selection.photoName);
        const int here = counts[int(m_window)];
        if (here == 0) {
            text << tr("None of your iNaturalist observations are that near in time to these photos.");
            for (int w = int(m_window) + 1; w < 3; ++w)
                if (counts[w] > 0) {
                    text << tr("Choose \u201C%1\u201D under Look within to match with %n.", nullptr, counts[w])
                                .arg(w == 1 ? tr("%1 hours").arg(Matcher::kHours) : tr("a day either side"));
                    break;
                }
        }
        if (noTime > 0)
            text << tr("%n of your observations that day have no time on iNaturalist, so they're only matched when you "
                       "choose them (or look a day either side).", nullptr, noTime);
        if (m_context.clockOffset != 0)
            text << tr("The camera's clock is allowed for in matching only: your photos' own times aren't changed.");
        m_status->show(text.join(QLatin1Char(' ')), here == 0 ? QStringLiteral("warn") : QStringLiteral("muted"));
    }

    // A camera clock that was wrong.
    m_suggested = m_searched && !m_suggestionDone ? Matcher::suggestOffset(m_items, m_found) : std::nullopt;
    m_clockRow->setVisible(m_suggested.has_value());
    if (m_suggested) {
        const QString by = Matcher::durationText(*m_suggested);
        m_clockMessage->show((*m_suggested > 0 ? tr("Your camera's clock looks %1 behind iNaturalist's times.")
                                               : tr("Your camera's clock looks %1 ahead of iNaturalist's times.")).arg(by),
                             QStringLiteral("warn"));
    }
    refreshRows();
    refreshCounts();
    applyFilter();
    showCurrent();
    // One photo: straight to the observations to choose from.
    if (m_searched && m_rows.size() == 1 && !m_focused) {
        m_focused = true;
        m_pair->nearbyList()->setFocus();
    }
}

void InatObservationMatchDialog::setClockOffset(qint64 seconds)
{
    m_context.clockOffset = seconds;
    m_syncing = true;
    m_clock->setCurrentIndex(seconds > 0 ? 1 : seconds < 0 ? 2 : 0);
    if (seconds != 0)
        m_clockBy->setTime(QTime(0, 0).addSecs(int(std::abs(seconds))));
    m_clockBy->setVisible(seconds != 0);
    m_syncing = false;
    if (!m_searched)
        return;   // matched with it when they're in
    // Photos moved to days not looked at yet: those too.
    QList<QDate> missing;
    for (const Selection::Photo &p : std::as_const(m_items))
        for (const QDate &d : Matcher::photoDates(p, m_context))
            if (!m_searchedDays.contains(d.addDays(-1)) || !m_searchedDays.contains(d)
                || !m_searchedDays.contains(d.addDays(1)))
                missing << d;
    if (missing.isEmpty())
        rematch();
    else
        search(missing);
}

void InatObservationMatchDialog::setObservation(int row, qint64 id)
{
    Row &r = m_rows[row];
    r.observation = id;
    r.byHand = true;
    r.unticked = false;
    r.ticked = id > 0;
    r.verdict = {id > 0 ? State::Matched : State::NoMatch, {}};
}

void InatObservationMatchDialog::useShownForSelected()
{
    const std::optional<taxonomy::Observation> obs = m_pair->observation();
    const QList<int> rows = selectedRows();
    if (!obs || rows.isEmpty())
        return;
    for (int row : rows) {
        setObservation(row, obs->id);
        refreshRow(row);
    }
    refreshCounts();
    goToNext(rows.last());
}

void InatObservationMatchDialog::unmatchSelected()
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty())
        return;
    for (int row : rows) {
        setObservation(row, 0);
        refreshRow(row);
    }
    refreshCounts();
    goToNext(rows.last());
}

void InatObservationMatchDialog::tickSelected()
{
    QList<int> rows = selectedRows();
    rows.erase(std::remove_if(rows.begin(), rows.end(), [this](int r) { return m_rows.at(r).observation == 0; }),
               rows.end());
    const bool all = std::all_of(rows.cbegin(), rows.cend(), [this](int r) { return m_rows.at(r).ticked; });
    for (int row : std::as_const(rows))   // itemChanged() does the rest
        m_tree->topLevelItem(row)->setCheckState(PhotoColumn, all ? Qt::Unchecked : Qt::Checked);
}

void InatObservationMatchDialog::matchAutomatically()
{
    for (Row &row : m_rows)
        row = {};
    rematch();
}

void InatObservationMatchDialog::goToNext(int from)
{
    const int n = int(m_rows.size());
    for (int i = 1; i < n; ++i) {
        const int row = (from + i) % n;
        const Row &r = m_rows.at(row);
        const bool open = r.verdict.state == State::Check || r.verdict.state == State::Choose
                          || (r.verdict.state == State::NoMatch && !r.byHand);
        if (open && !m_tree->topLevelItem(row)->isHidden()) {
            m_tree->setCurrentItem(m_tree->topLevelItem(row));
            m_tree->scrollToItem(m_tree->topLevelItem(row));
            return;
        }
    }
    showCurrent();
}

// --- showing -----------------------------------------------------------------

int InatObservationMatchDialog::currentRow() const
{
    return m_tree->currentItem() ? m_tree->indexOfTopLevelItem(m_tree->currentItem()) : -1;
}

QList<int> InatObservationMatchDialog::selectedRows() const
{
    QList<int> rows;
    for (QTreeWidgetItem *item : m_tree->selectedItems())
        if (!item->isHidden())
            rows << m_tree->indexOfTopLevelItem(item);
    if (rows.isEmpty() && currentRow() >= 0)
        rows << currentRow();
    std::sort(rows.begin(), rows.end());
    return rows;
}

void InatObservationMatchDialog::refreshRows()
{
    for (int i = 0; i < m_rows.size(); ++i)
        refreshRow(i);
}

void InatObservationMatchDialog::refreshRow(int i)
{
    QTreeWidgetItem *item = m_tree->topLevelItem(i);
    const Selection::Photo &p = m_items.at(i);
    const Row &row = m_rows.at(i);
    const taxonomy::Observation *obs = observation(row.observation);
    const bool wasSyncing = m_syncing;
    m_syncing = true;

    MatchCell own;
    const QDateTime taken = Matcher::takenAt(p, m_context);
    const QDate day = taken.isValid() ? taken.date() : p.date;
    own.date = MatchPairPanel::dateText(day);
    own.time = taken.isValid() ? MatchPairPanel::timeText(taken) : day.isValid() ? tr("no time") : tr("no date");
    own.detail = m_context.clockOffset != 0 && taken.isValid()
                     ? tr("camera %1 \u00B7 %2").arg(MatchPairPanel::timeText(p.taken), p.label)
                     : p.label;
    if (m_thumbs && !p.path.isEmpty())
        own.picture = m_thumbs->thumbnail(p.contentHash, p.path, thumb::ThumbnailCache::kGridPx);

    MatchCell apart;
    apart.kind = MatchCell::Apart;
    MatchCell theirs;
    theirs.pictureRight = true;
    if (obs) {
        const Matcher::TimeGap gap = Matcher::gapBetween(p, *obs, m_context);
        const QDate seen = gap.observed.isValid() ? gap.observed.date() : Matcher::observedDate(*obs);
        theirs.date = MatchPairPanel::dateText(seen);
        theirs.dateDiffers = gap.known && gap.days != 0;
        theirs.time = gap.observed.isValid() ? MatchPairPanel::timeText(gap.observed)
                      : seen.isValid()       ? tr("no time")
                                             : tr("no date");
        theirs.detail = Matcher::nameOf(*obs);
        theirs.picture = m_photos.photo(smallUrl(*obs));
        theirs.faint = !row.ticked;
        apart.time = Matcher::gapText(gap);
        apart.tone = Matcher::gapTone(gap);
        if (row.verdict.state == State::Check) {
            apart.chip = tr("Check");
            apart.detail = row.verdict.reason;
        } else if (!row.ticked) {
            apart.detail = tr("not copied");
        } else if (row.byHand) {
            apart.detail = tr("your choice");
        }
    } else if (row.verdict.state == State::Choose) {
        apart.chip = tr("Choose");
        apart.tone = QStringLiteral("warn");
        apart.detail = row.verdict.reason;
        theirs.detail = tr("choose it below");
        theirs.faint = true;
    } else {
        theirs.detail = !m_searched ? tr("searching\u2026") : row.byHand ? tr("no match") : tr("none that near in time");
        theirs.faint = true;
    }
    item->setData(PhotoColumn, MatchRowDelegate::CellRole, QVariant::fromValue(own));
    item->setData(ApartColumn, MatchRowDelegate::CellRole, QVariant::fromValue(apart));
    item->setData(ObservationColumn, MatchRowDelegate::CellRole, QVariant::fromValue(theirs));
    if (obs)
        item->setCheckState(PhotoColumn, row.ticked ? Qt::Checked : Qt::Unchecked);
    else
        item->setData(PhotoColumn, Qt::CheckStateRole, QVariant());
    const auto spoken = [](const MatchCell &c) {
        QStringList parts{c.date, c.time, c.chip, c.detail};
        parts.removeAll(QString());
        return parts.join(QStringLiteral(", "));
    };
    int column = 0;
    for (const MatchCell &cell : {own, apart, theirs}) {
        item->setData(column, Qt::AccessibleTextRole, spoken(cell));
        item->setToolTip(column, cell.kind == MatchCell::Apart ? spoken(cell) : cell.detail);
        ++column;
    }
    m_syncing = wasSyncing;
}

void InatObservationMatchDialog::refreshCounts()
{
    int check = 0, without = 0, matched = 0;
    QList<MatchCopyPanel::Pair> ticked;
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &row = m_rows.at(i);
        switch (row.verdict.state) {
        case State::Check:
        case State::Choose:
            ++check;
            break;
        case State::NoMatch:
            ++without;
            break;
        case State::Matched:
            ++matched;
            break;
        }
        if (const taxonomy::Observation *obs = row.ticked ? observation(row.observation) : nullptr)
            ticked.append({m_items.at(i), *obs});
    }
    const int total = int(m_rows.size());
    QStringList parts{tr("%n photo(s)", nullptr, total)};
    if (m_searched || !m_found.isEmpty()) {
        parts << tr("%1 matched").arg(matched);
        if (check > 0)
            parts << tr("%1 to check").arg(check);
        if (without > 0)
            parts << tr("%1 with no match").arg(without);
    }
    m_summary->setText(parts.join(QStringLiteral(" \u00B7 ")));
    m_chips[All]->setText(tr("All %1").arg(total));
    m_chips[Attention]->setText(tr("To check %1").arg(check));
    m_chips[Without]->setText(tr("No match %1").arg(without));
    m_chips[Matched]->setText(tr("Matched %1").arg(matched));
    m_buttons->button(QDialogButtonBox::Ok)->setText(
        ticked.isEmpty() ? tr("Apply") : tr("Apply to %n Photo(s)", nullptr, int(ticked.size())));
    m_copy->setPairs(ticked);
}

void InatObservationMatchDialog::applyFilter()
{
    QTreeWidgetItem *first = nullptr;
    for (int i = 0; i < m_rows.size(); ++i) {
        const State s = m_rows.at(i).verdict.state;
        const bool on = m_filter == All || (m_filter == Attention && (s == State::Check || s == State::Choose))
                        || (m_filter == Without && s == State::NoMatch) || (m_filter == Matched && s == State::Matched);
        m_tree->topLevelItem(i)->setHidden(!on);
        if (on && !first)
            first = m_tree->topLevelItem(i);
    }
    if (first && (!m_tree->currentItem() || m_tree->currentItem()->isHidden()))
        m_tree->setCurrentItem(first);
}

void InatObservationMatchDialog::showCurrent()
{
    const int row = currentRow();
    if (row < 0) {
        m_pair->clear({});
        m_copy->setChosen(std::nullopt);
        return;
    }
    const Selection::Photo &photo = m_items.at(row);
    QList<taxonomy::Observation> near = Matcher::nearby(photo, m_found, m_context);
    // Its own is always among them.
    const qint64 paired = m_rows.at(row).observation;
    if (const taxonomy::Observation *obs = observation(paired);
        obs && std::none_of(near.cbegin(), near.cend(), [&](const auto &o) { return o.id == paired; }))
        near.prepend(*obs);
    qint64 shown = paired;
    if (shown == 0) {   // the nearest, to start from
        qint64 best = 0;
        for (const taxonomy::Observation &o : std::as_const(near)) {
            const qint64 apart = Matcher::gapBetween(photo, o, m_context).distance();
            if (shown == 0 || apart < best) {
                best = apart;
                shown = o.id;
            }
        }
    }
    m_pair->show(photo, near, shown, paired, int(selectedRows().size()), m_context);
    updateChosen();
}

void InatObservationMatchDialog::updateChosen()
{
    const int row = currentRow();
    if (row < 0)
        return;
    const Row &r = m_rows.at(row);
    if (const taxonomy::Observation *obs = r.ticked ? observation(r.observation) : nullptr)
        m_copy->setChosen(MatchCopyPanel::Pair{m_items.at(row), *obs});
    else
        m_copy->setChosen(std::nullopt,
                          !m_searched ? QString()
                          : r.observation > 0
                              ? tr("Nothing changes: this match isn't ticked. If the two agree, press Yes, a Match.")
                              : tr("Nothing changes: it has no match. If one of the observations is of it, choose "
                                   "that and press Yes, a Match."));
}

bool InatObservationMatchDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress && (watched == m_tree || watched == m_pair->nearbyList())) {
        auto *key = static_cast<QKeyEvent *>(event);
        if ((key->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier) {
            switch (key->key()) {
            case Qt::Key_Return:
            case Qt::Key_Enter:
                useShownForSelected();
                return true;
            case Qt::Key_Delete:
            case Qt::Key_Backspace:
                unmatchSelected();
                return true;
            case Qt::Key_Space:
                tickSelected();
                return true;
            case Qt::Key_Left:
                m_pair->step(-1);
                return true;
            case Qt::Key_Right:
                m_pair->step(1);
                return true;
            default:
                break;
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

void InatObservationMatchDialog::contextMenu(const QPoint &pos)
{
    if (!m_tree->itemAt(pos))
        return;
    QMenu menu(this);
    const int n = int(selectedRows().size());
    QAction *use = menu.addAction(n > 1 ? tr("Use the Observation Shown for %n Photos", nullptr, n)
                                        : tr("Yes, a Match"));
    use->setEnabled(m_pair->observation().has_value());
    QAction *none = menu.addAction(tr("No Match"));
    menu.addSeparator();
    QAction *open = menu.addAction(tr("Open on iNaturalist"));
    const std::optional<taxonomy::Observation> obs = m_pair->observation();
    open->setEnabled(obs.has_value());
    menu.addSeparator();
    QAction *again = menu.addAction(tr("Match All Automatically Again"));
    again->setEnabled(std::any_of(m_rows.cbegin(), m_rows.cend(), [](const Row &r) { return r.byHand || r.unticked; }));
    const QAction *chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
    if (chosen == use)
        useShownForSelected();
    else if (chosen == none)
        unmatchSelected();
    else if (chosen == open)
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.inaturalist.org/observations/%1").arg(obs->id)));
    else if (chosen == again)
        matchAutomatically();
}

} // namespace pl
