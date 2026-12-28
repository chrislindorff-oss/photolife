#include "ui/StatisticsPage.h"

#include "ui/EmptyCard.h"
#include "ui/TabHeader.h"

#include "app/Application.h"
#include "coverage/LifeList.h"
#include "coverage/PhotoStats.h"
#include "db/Database.h"
#include "ui/Theme.h"

#include <QCoreApplication>
#include <QDate>
#include <QSet>
#include <QHash>
#include <QLabel>
#include <QLocale>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMap>
#include <QMouseEvent>
#include <QTreeWidget>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {

BarChart::BarChart(const QString &title, bool horizontal, QWidget *parent)
    : QWidget(parent), m_title(title), m_horizontal(horizontal)
{
    setMinimumHeight(horizontal ? 120 : 220);
}

void BarChart::setData(const QStringList &labels, const QList<int> &values, const QList<int> &line,
                       const QString &lineName)
{
    m_labels = labels;
    m_values = values;
    m_line = line;
    m_lineName = lineName;
    if (m_horizontal)
        setMinimumHeight(40 + int(labels.size()) * 24);
    updateGeometry();
    update();
}

void BarChart::setTitle(const QString &title)
{
    m_title = title;
    update();
}

void BarChart::setClickable(bool on)
{
    m_clickable = on;
    setCursor(on ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

int BarChart::barAt(const QPoint &pos) const
{
    if (m_values.isEmpty())
        return -1;
    if (m_horizontal) {
        const int i = (pos.y() - 30) / 24;
        return pos.y() >= 30 && i < m_values.size() ? i : -1;
    }
    const int left = 8, right = width() - (m_line.isEmpty() ? 8 : 48);
    if (pos.x() < left || pos.x() >= right)
        return -1;
    const int i = int((pos.x() - left) / (double(right - left) / m_values.size()));
    return i >= 0 && i < m_values.size() ? i : -1;
}

void BarChart::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_clickable && event->button() == Qt::LeftButton) {
        if (const int i = barAt(event->position().toPoint()); i >= 0)
            emit barClicked(i);
    }
    QWidget::mouseReleaseEvent(event);
}

QSize BarChart::sizeHint() const
{
    return {600, m_horizontal ? 40 + int(m_labels.size()) * 24 : 260};
}

void BarChart::paintEvent(QPaintEvent *)
{
    const ThemeColors &t = themeColors(currentThemeVariant());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QFont titleFont = font();
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.setPen(t.text);
    p.drawText(QRect(0, 0, width(), 22), Qt::AlignLeft | Qt::AlignVCenter, m_title);
    p.setFont(font());
    const QFontMetrics fm(font());
    if (m_values.isEmpty()) {
        p.setPen(t.mutedText);
        p.drawText(rect().adjusted(0, 22, 0, 0), Qt::AlignCenter, tr("Nothing to show yet."));
        return;
    }
    const int maxValue = std::max(1, *std::max_element(m_values.cbegin(), m_values.cend()));
    QColor bar = t.primaryAccent;
    if (m_horizontal) {
        int labelWidth = 0;
        for (const QString &l : m_labels)
            labelWidth = std::max(labelWidth, fm.horizontalAdvance(l));
        labelWidth = std::min(labelWidth + 8, width() / 2);
        const int rowH = 24;
        const int plotW = width() - labelWidth - 50;
        for (int i = 0; i < m_values.size(); ++i) {
            const int y = 30 + i * rowH;
            p.setPen(t.text);
            p.drawText(QRect(0, y, labelWidth - 8, rowH), Qt::AlignRight | Qt::AlignVCenter,
                       fm.elidedText(m_labels.value(i), Qt::ElideRight, labelWidth - 8));
            const int w = std::max(2, int(double(plotW) * m_values.at(i) / maxValue));
            p.setPen(Qt::NoPen);
            p.setBrush(bar);
            p.drawRoundedRect(QRect(labelWidth, y + 4, w, rowH - 8), 3, 3);
            p.setPen(t.mutedText);
            p.drawText(QRect(labelWidth + w + 6, y, 44, rowH), Qt::AlignLeft | Qt::AlignVCenter,
                       QString::number(m_values.at(i)));
        }
        return;
    }
    // Vertical bars, labels underneath; the line on its own scale.
    const int top = 30, bottom = height() - fm.height() - 8;
    const int left = 8, right = width() - (m_line.isEmpty() ? 8 : 48);
    const int n = int(m_values.size());
    const double slot = double(right - left) / n;
    const double barW = std::max(3.0, slot * 0.7);
    const int every = std::max(1, int(std::ceil(fm.horizontalAdvance(QStringLiteral("0000")) * 1.4 / slot)));
    for (int i = 0; i < n; ++i) {
        const double h = double(bottom - top - 14) * m_values.at(i) / maxValue;
        const QRectF r(left + i * slot + (slot - barW) / 2, bottom - h, barW, h);
        p.setPen(Qt::NoPen);
        p.setBrush(bar);
        p.drawRoundedRect(r, 2, 2);
        if (m_values.at(i) > 0 && slot >= fm.horizontalAdvance(QString::number(m_values.at(i))) + 2) {
            p.setPen(t.mutedText);
            p.drawText(QRectF(r.left() - 10, r.top() - 14, r.width() + 20, 14), Qt::AlignCenter,
                       QString::number(m_values.at(i)));
        }
        if (i % every == 0) {
            p.setPen(t.text);
            p.drawText(QRectF(left + i * slot - 20, bottom + 4, slot + 40, fm.height()), Qt::AlignHCenter | Qt::AlignTop,
                       m_labels.value(i));
        }
    }
    p.setPen(QPen(t.border, 1));
    p.drawLine(left, bottom, right, bottom);
    if (!m_line.isEmpty()) {
        const int maxLine = std::max(1, *std::max_element(m_line.cbegin(), m_line.cend()));
        QPainterPath path;
        for (int i = 0; i < m_line.size() && i < n; ++i) {
            const QPointF pt(left + i * slot + slot / 2, bottom - double(bottom - top - 14) * m_line.at(i) / maxLine);
            if (i == 0)
                path.moveTo(pt);
            else
                path.lineTo(pt);
        }
        p.setPen(QPen(t.secondaryAccent, 2.5));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.setPen(t.secondaryAccent);
        p.drawText(QRect(right + 4, top - 4, 44, fm.height()), Qt::AlignLeft, QString::number(maxLine));
        p.drawText(QRect(width() - 260, 0, 260, 22), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("— ") + m_lineName);
    }
}

namespace {
enum Column { NameColumn, SpeciesColumn, PhotosColumn, NewColumn };
enum Role { FromRole = Qt::UserRole + 1, ToRole, PlaceRole, LabelRole, NoPlaceRole };

QTreeWidget *makeTable(const QStringList &headers, QWidget *parent)
{
    auto *table = new QTreeWidget(parent);
    table->setHeaderLabels(headers);
    table->setUniformRowHeights(true);
    table->setAlternatingRowColors(true);
    table->setSortingEnabled(false);
    table->setMinimumHeight(260);
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    for (int c = 1; c < headers.size(); ++c)
        table->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    return table;
}

QTreeWidgetItem *countItem(const QString &name, int species, int photos, int fresh, bool withNew)
{
    auto *item = new QTreeWidgetItem;
    item->setText(NameColumn, name);
    item->setText(SpeciesColumn, QLocale().toString(species));
    item->setText(PhotosColumn, QLocale().toString(photos));
    if (withNew)
        item->setText(NewColumn, fresh > 0 ? QLocale().toString(fresh) : QString());
    for (int c = SpeciesColumn; c <= NewColumn; ++c)
        item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
    return item;
}

// Species first photographed at each place (and the places containing it),
// by the place keys PhotoFilter::place takes.
QHash<QString, int> firstPhotographedAt(const QList<coverage::LifeListEntry> &entries)
{
    QHash<QString, int> out;
    for (const coverage::LifeListEntry &e : entries) {
        for (const QString &key : coverage::placeKeys(e.locality))
            ++out[key];
    }
    return out;
}

void addPlaces(QTreeWidgetItem *parent, QTreeWidget *table, const QList<coverage::PlaceCount> &places,
               const QHash<QString, int> &firstHere)
{
    for (const coverage::PlaceCount &p : places) {
        QTreeWidgetItem *item = countItem(p.name, p.species, p.photos, firstHere.value(p.key), true);
        item->setData(NameColumn, PlaceRole, p.key);
        item->setData(NameColumn, LabelRole, p.name);
        item->setToolTip(NameColumn, QCoreApplication::translate("pl::StatisticsPage",
                                                                 "%1 — double-click to count only the photos taken here")
                                         .arg(p.key));
        if (parent)
            parent->addChild(item);
        else
            table->addTopLevelItem(item);
        addPlaces(item, table, p.children, firstHere);
    }
}
} // namespace

StatisticsPage::StatisticsPage(Application &app, QWidget *parent) : QWidget(parent), m_app(app)
{
    m_summary = new QLabel(this);
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::RichText);
    m_perYear = new BarChart(tr("Species photographed each year"), false, this);
    m_perYear->setClickable(true);
    m_perYear->setToolTip(tr("Click a year to count only its photos."));
    connect(m_perYear, &BarChart::barClicked, this, [this](int i) {
        const int year = m_chartYears.value(i);
        if (year > 0)
            emit periodChosen(QDate(year, 1, 1), QDate(year, 12, 31), QString::number(year));
    });
    m_years = new BarChart(tr("New species each year"), false, this);
    m_months = new BarChart(tr("Species photographed in each month (any year)"), false, this);

    m_yearTable = makeTable({tr("Year"), tr("Species"), tr("Photos"), tr("New")}, this);
    m_yearTable->headerItem()->setToolTip(NewColumn, tr("Species photographed for the first time ever"));
    m_placeTable = makeTable({tr("Place"), tr("Species"), tr("Photos"), tr("First here")}, this);
    m_placeTable->headerItem()->setToolTip(NewColumn, tr("Species whose first photo (in these photos) was taken here"));
    for (QTreeWidget *table : {m_yearTable, m_placeTable})
        connect(table, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) { activated(item); });
    auto *hint = new QLabel(tr("Double-click a year, month or place to count only its photos — everywhere, the "
                               "reference tree included. Double-click No place looked up to see those photos. "
                               "Show all, above the tree, counts them all again."),
                            this);
    hint->setObjectName(QStringLiteral("muted"));
    hint->setWordWrap(true);

    auto *content = new QWidget(this);
    auto *inner = new QVBoxLayout(content);
    inner->addWidget(m_summary);
    inner->addSpacing(8);
    inner->addWidget(m_perYear);
    inner->addSpacing(12);
    auto *tables = new QHBoxLayout;
    tables->addWidget(m_yearTable, 2);
    tables->addWidget(m_placeTable, 3);
    inner->addLayout(tables);
    inner->addWidget(hint);
    inner->addSpacing(12);
    inner->addWidget(m_years);
    inner->addSpacing(12);
    inner->addWidget(m_months);
    inner->addStretch(1);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    m_header = new TabHeader(QString(), this);   // no filter box
    m_card = new EmptyCard(this);
    m_body = new QStackedWidget(this);
    m_body->addWidget(scroll);
    m_body->addWidget(m_card);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(9, 9, 9, 0);   // in line with the other tabs' headers
    headerRow->addWidget(m_header);
    layout->addLayout(headerRow);
    layout->addWidget(m_body, 1);
}

void StatisticsPage::setCardActions(QAction *chooseTree, QAction *newTree, QAction *clearTakenWhere,
                                    QAction *openReview)
{
    m_chooseTree = chooseTree ? m_card->addButton(chooseTree) : nullptr;
    m_newTree = newTree ? m_card->addButton(newTree) : nullptr;
    m_clearTakenWhere = clearTakenWhere ? m_card->addButton(clearTakenWhere) : nullptr;
    m_openReview = openReview ? m_card->addButton(openReview) : nullptr;
}

bool StatisticsPage::isCardShown() const
{
    return m_body->currentWidget() == m_card;
}

void StatisticsPage::showCard(const QString &title, const QString &text, const QList<QPushButton *> &buttons)
{
    QList<QPushButton *> shown;
    for (QPushButton *b : buttons)
        if (b)
            shown << b;
    m_card->setMessage(title, text, shown);
    m_body->setCurrentWidget(m_card);
}

void StatisticsPage::activated(QTreeWidgetItem *item)
{
    if (!item)
        return;
    if (item->data(NameColumn, NoPlaceRole).toBool()) {
        emit noPlaceChosen();
        return;
    }
    const QString place = item->data(NameColumn, PlaceRole).toString();
    if (!place.isEmpty()) {
        emit placeChosen(place, item->data(NameColumn, LabelRole).toString());
        return;
    }
    const QDate from = item->data(NameColumn, FromRole).toDate();
    if (from.isValid())
        emit periodChosen(from, item->data(NameColumn, ToRole).toDate(), item->data(NameColumn, LabelRole).toString());
}

void StatisticsPage::reload(int projectId, const coverage::PhotoFilter &filter)
{
    const bool open = projectId > 0 && m_app.database().isOpen();
    const QString conn = m_app.database().connectionName();
    const QDate today = QDate::currentDate();
    const QList<coverage::PhotoSighting> allTime =
        open ? coverage::loadSightings(conn, projectId, {}, today) : QList<coverage::PhotoSighting>{};
    const QList<coverage::PhotoSighting> sightings =
        filter.isEmpty() || !open ? allTime : coverage::loadSightings(conn, projectId, filter, today);
    // First photos, among these photos: the new-each-year chart and First here.
    const QList<coverage::LifeListEntry> firsts =
        open ? coverage::numberedLifeList(coverage::loadLifeList(conn, projectId, today, filter), false)
             : QList<coverage::LifeListEntry>{};

    // Species each year (bars), the ones new to the list (line).
    const QList<coverage::YearCount> years = coverage::yearCounts(sightings, allTime);
    QStringList yearLabels;
    QList<int> yearSpecies, yearNew;
    m_chartYears.clear();
    if (!years.isEmpty()) {
        QHash<int, coverage::YearCount> byYear;
        for (const coverage::YearCount &y : years)
            byYear.insert(y.year, y);
        for (int y = years.first().year; y <= years.last().year; ++y) {
            m_chartYears << y;
            yearLabels << QString::number(y);
            yearSpecies << byYear.value(y).species;
            yearNew << byYear.value(y).newSpecies;
        }
    }
    m_perYear->setData(yearLabels, yearSpecies, yearNew, tr("new to your list"));

    // New species each year, among these photos, and the running total.
    QMap<int, int> perYear;
    for (const coverage::LifeListEntry &e : firsts) {
        const QDate d = QDate::fromString(e.firstOn.left(10), Qt::ISODate);
        if (d.isValid())
            ++perYear[d.year()];
    }
    QStringList newLabels;
    QList<int> newValues, running;
    if (!perYear.isEmpty()) {
        int total = 0;
        for (int y = perYear.firstKey(); y <= today.year() && y <= perYear.lastKey(); ++y) {
            newLabels << QString::number(y);
            newValues << perYear.value(y);
            total += perYear.value(y);
            running << total;
        }
    }
    m_years->setTitle(filter.isEmpty() ? tr("New species each year")
                                       : tr("New species each year, in these photos"));
    m_years->setData(newLabels, newValues, running, tr("running total"));

    // Each calendar month, any year: a species counts once a month.
    QList<QSet<qint64>> monthSets(12);
    for (const coverage::PhotoSighting &s : sightings) {
        const int m = s.day.size() >= 7 ? s.day.mid(5, 2).toInt() : 0;
        if (m >= 1 && m <= 12)
            monthSets[m - 1].insert(s.speciesId);
    }
    QStringList monthLabels;
    QList<int> months;
    for (int m = 1; m <= 12; ++m) {
        monthLabels << QLocale().standaloneMonthName(m, QLocale::ShortFormat);
        months << int(monthSets.at(m - 1).size());
    }
    m_months->setData(monthLabels, open && !sightings.isEmpty() ? months : QList<int>{});

    // Year > Month, newest first.
    m_yearTable->clear();
    for (auto it = years.crbegin(); it != years.crend(); ++it) {
        QTreeWidgetItem *year = countItem(QString::number(it->year), it->species, it->photos, it->newSpecies, true);
        year->setData(NameColumn, FromRole, QDate(it->year, 1, 1));
        year->setData(NameColumn, ToRole, QDate(it->year, 12, 31));
        year->setData(NameColumn, LabelRole, QString::number(it->year));
        for (int m = 12; m >= 1; --m) {
            if (it->monthPhotos.at(m - 1) == 0)
                continue;
            const QDate first(it->year, m, 1);
            const QString label = QLocale().toString(first, QStringLiteral("MMMM yyyy"));
            QTreeWidgetItem *month = countItem(QLocale().standaloneMonthName(m), it->monthSpecies.at(m - 1),
                                               it->monthPhotos.at(m - 1), 0, false);
            month->setData(NameColumn, FromRole, first);
            month->setData(NameColumn, ToRole, first.addMonths(1).addDays(-1));
            month->setData(NameColumn, LabelRole, label);
            year->addChild(month);
        }
        m_yearTable->addTopLevelItem(year);
    }

    // Country > State > Town.
    m_placeTable->clear();
    addPlaces(nullptr, m_placeTable, coverage::placeOutline(sightings), firstPhotographedAt(firsts));
    for (int i = 0; i < m_placeTable->topLevelItemCount(); ++i)
        m_placeTable->topLevelItem(i)->setExpanded(m_placeTable->topLevelItemCount() == 1);
    const coverage::PhotoTotals totals = coverage::photoTotals(sightings);
    if (totals.photosWithoutPlace > 0) {
        auto *item = countItem(tr("No place looked up"), totals.speciesWithoutPlace, totals.photosWithoutPlace, 0,
                               false);
        item->setData(NameColumn, NoPlaceRole, true);
        item->setForeground(NameColumn, themeColors(currentThemeVariant()).mutedText);
        const QString tip = tr("Photos with no town looked up from their GPS: no GPS, or not looked up yet. "
                               "Double-click to see them in Photos of Tree Selection.");
        for (int col = 0; col < m_placeTable->columnCount(); ++col)
            item->setToolTip(col, tip);
        m_placeTable->addTopLevelItem(item);
    }

    m_body->setCurrentWidget(m_body->widget(0));
    m_card->clear();
    if (!open) {
        m_header->setCount(tr("No statistics"));
        const bool any = m_card->anyTrees(m_chooseTree);
        showCard(EmptyCard::noTreeTitle(any),
                 tr("Statistics count a tree's species and photos by year, month and place.") + QLatin1Char(' ')
                     + EmptyCard::noTreeEnding(any),
                 {m_chooseTree, m_newTree});
        m_summary->clear();
        return;
    }
    if (sightings.isEmpty()) {
        m_header->setCount(tr("No photos"));
        m_summary->clear();
        if (filter.isEmpty())
            showCard(tr("Nothing photographed yet"),
                     tr("None of this tree's species has a photo matched to it yet. Review Unmatched is where "
                        "photos get their species."),
                     {m_openReview});
        else
            showCard(tr("Nothing photographed in %1").arg(filter.describe()),
                     tr("Taken and Where, above the reference tree, leave out every photo of its species."),
                     {m_clearTakenWhere});
        return;
    }
    m_header->setCount(tr("%n species", nullptr, totals.species),
                       tr("\u00B7 %n photo(s)", nullptr, totals.photos));
    int best = 0, bestYear = 0;
    for (const coverage::YearCount &y : years) {
        if (y.species > best) {
            best = y.species;
            bestYear = y.year;
        }
    }
    // The header has how many; this, the rest.
    QStringList parts;
    if (!filter.isEmpty())
        parts << tr("From %1").arg(filter.describe().toHtmlEscaped());
    if (!years.isEmpty())
        parts << tr("over %n year(s)", nullptr, years.last().year - years.first().year + 1);
    if (years.size() > 1 && bestYear > 0)
        parts << tr("the most species in a year was %n, in %1", nullptr, best).arg(bestYear);
    if (filter.isEmpty())
        parts << tr("%n new so far this year", nullptr, perYear.value(today.year()));
    QString text = parts.join(QStringLiteral("; "));
    if (!text.isEmpty())
        text[0] = text.at(0).toUpper();
    m_summary->setText(text.isEmpty() ? QString() : text + QLatin1Char('.'));
}

} // namespace pl
