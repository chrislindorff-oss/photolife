#include "ui/TripsDialog.h"

#include "plan/TripPlan.h"

#include "app/Application.h"
#include "geo/SavedPlaces.h"
#include "settings/Settings.h"
#include "ui/ConfirmDialog.h"
#include "ui/DialogParts.h"
#include "ui/RowDelegate.h"

#include <QCompleter>
#include <QCoreApplication>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace pl::trips {

namespace {
QString tr(const char *text, int n = -1)
{
    return QCoreApplication::translate("pl::TripsDialog", text, nullptr, n);
}
} // namespace

bool edit(Application &app, QWidget *parent, int *added)
{
    QStringList trips = app.settings().lifeListTrips();
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("tripsDialog"));
    dialog.setWindowTitle(tr("Trips"));
    auto *intro = dialogIntro(tr("Choose a trip in Taken, above the reference tree, and only its photos count: "
                                 "those taken between its dates and, with place words, only where the photo's "
                                 "place has them all."),
                              &dialog);
    auto *summary = dialogSummary(&dialog);
    summary->setObjectName(QStringLiteral("tripsSummary"));
    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("tripsList"));
    list->setUniformItemSizes(true);
    useRows(list);
    const QLocale locale;
    auto refill = [&](int select) {
        const QSignalBlocker block(list);
        list->clear();
        for (const QString &t : std::as_const(trips)) {
            const QStringList f = t.split(QLatin1Char('\t'));
            const QDate from = QDate::fromString(f.value(1), Qt::ISODate);
            const QDate to = QDate::fromString(f.value(2), Qt::ISODate);
            auto *item = new QListWidgetItem(f.value(0), list);
            item->setData(RowDelegate::DetailRole,
                          QStringLiteral("%1 \u2013 %2").arg(locale.toString(from, QLocale::ShortFormat),
                                                             locale.toString(to, QLocale::ShortFormat)));
            if (from.isValid() && to.isValid())
                item->setData(RowDelegate::CountRole, tr("%n day(s)", int(from.daysTo(to) + 1)));
            if (!f.value(3).isEmpty())
                item->setData(RowDelegate::ChipsRole, QStringList{f.value(3) + QStringLiteral("|accent")});
        }
        list->setCurrentRow(select);
        summary->setText(trips.isEmpty() ? tr("No trips yet: fill in a name and dates below, then Add Trip.")
                                         : tr("%n trip(s)", int(trips.size())));
    };

    auto *section = dialogSection(tr("Trip"), &dialog);
    auto *name = new QLineEdit(section);
    name->setObjectName(QStringLiteral("tripName"));
    name->setPlaceholderText(tr("e.g. Grampians, spring 2025"));
    auto *from = new QDateEdit(QDate::currentDate().addDays(-7), section);
    auto *to = new QDateEdit(QDate::currentDate(), section);
    for (QDateEdit *d : {from, to}) {
        d->setCalendarPopup(true);
        d->setDisplayFormat(QStringLiteral("d MMM yyyy"));
    }
    auto *place = new QLineEdit(section);
    place->setObjectName(QStringLiteral("tripPlace"));
    place->setPlaceholderText(tr("optional: words in the places, e.g. Grampians, or place:Name"));
    place->setToolTip(tr("Words that must all be in a photo's place, or place: and the name of an area "
                         "saved from the Map tab (Places \u2192 Save Area as Place\u2026), for the photos inside it."));
    {
        QStringList saved;
        for (const geo::SavedPlace &p : geo::parseSavedPlaces(app.settings().savedPlaces()))
            saved << QStringLiteral("place:") + p.name;
        auto *completer = new QCompleter(saved, place);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        place->setCompleter(completer);
    }
    auto *message = new DialogMessage(section);
    message->setObjectName(QStringLiteral("tripsMessage"));
    auto *add = new QPushButton(tr("Add Trip"), section);
    add->setObjectName(QStringLiteral("tripAdd"));
    auto *save = new QPushButton(tr("Save Changes"), section);
    save->setObjectName(QStringLiteral("tripSave"));
    auto *remove = new QPushButton(tr("Delete Trip\u2026"), &dialog);
    remove->setObjectName(QStringLiteral("tripDelete"));
    auto *fresh = new QPushButton(tr("New Trip"), &dialog);
    for (QPushButton *b : {add, save, remove, fresh})
        b->setAutoDefault(false);

    auto formTrip = [&]() -> QString {
        if (name->text().trimmed().isEmpty()) {
            message->show(tr("Give the trip a name."), QStringLiteral("warn"));
            return {};
        }
        if (from->date() > to->date()) {
            message->show(tr("The trip ends before it starts: check the dates."), QStringLiteral("warn"));
            return {};
        }
        message->clear();
        QString clean = name->text().simplified();
        clean.remove(QLatin1Char('\t'));
        return QStringLiteral("%1\t%2\t%3\t%4")
            .arg(clean, from->date().toString(Qt::ISODate), to->date().toString(Qt::ISODate),
                 place->text().simplified().remove(QLatin1Char('\t')));
    };
    auto updateButtons = [&] {
        const bool chosen = list->currentRow() >= 0;
        save->setEnabled(chosen);
        remove->setEnabled(chosen);
    };
    QObject::connect(list, &QListWidget::currentRowChanged, &dialog, [&](int row) {
        message->clear();
        if (row >= 0 && row < trips.size()) {
            const QStringList f = trips.at(row).split(QLatin1Char('\t'));
            name->setText(f.value(0));
            from->setDate(QDate::fromString(f.value(1), Qt::ISODate));
            to->setDate(QDate::fromString(f.value(2), Qt::ISODate));
            place->setText(f.value(3));
        }
        updateButtons();
    });
    QObject::connect(add, &QPushButton::clicked, &dialog, [&] {
        const QString trip = formTrip();
        if (trip.isEmpty())
            return;
        trips << trip;
        refill(int(trips.size()) - 1);
        message->show(tr("Added. OK saves the trips."), QStringLiteral("ok"));
        updateButtons();
    });
    QObject::connect(save, &QPushButton::clicked, &dialog, [&] {
        const int row = list->currentRow();
        const QString trip = formTrip();
        if (row < 0 || row >= trips.size() || trip.isEmpty())
            return;
        // A Trip Planner plan's fields, after the four here, are kept.
        const QStringList before = trips.at(row).split(QLatin1Char('\t'));
        trips[row] = before.size() > 4 ? trip + QLatin1Char('\t') + before.mid(4).join(QLatin1Char('\t')) : trip;
        refill(row);
        message->show(tr("Changed. OK saves the trips."), QStringLiteral("ok"));
    });
    QObject::connect(fresh, &QPushButton::clicked, &dialog, [&] {
        list->setCurrentRow(-1);
        name->clear();
        place->clear();
        from->setDate(QDate::currentDate().addDays(-7));
        to->setDate(QDate::currentDate());
        message->clear();
        name->setFocus();
        updateButtons();
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        const int row = list->currentRow();
        if (row < 0 || row >= trips.size())
            return;
        Confirm c;
        c.title = tr("Delete Trip");
        c.text = tr("Delete the trip \u201c%1\u201d?").arg(trips.at(row).section(QLatin1Char('\t'), 0, 0));
        c.detail = tr("Its photos aren't touched; only the trip's name and dates go.");
        c.accept = tr("Delete");
        c.risky = true;
        if (!ConfirmDialog::ask(&dialog, c))
            return;
        trips.removeAt(row);
        refill(-1);
        updateButtons();
    });

    auto *form = new QFormLayout;
    form->addRow(tr("Name:"), name);
    auto *dates = new QHBoxLayout;
    dates->addWidget(from);
    dates->addWidget(new QLabel(tr("to"), section));
    dates->addWidget(to);
    dates->addStretch(1);
    form->addRow(tr("Trip dates:"), dates);
    form->addRow(tr("Places:"), place);
    auto *sectionButtons = new QHBoxLayout;
    sectionButtons->addWidget(message, 10);
    sectionButtons->addStretch(1);   // the buttons their own size while there's no message
    sectionButtons->addWidget(save);
    sectionButtons->addWidget(add);
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->addLayout(form);
    sectionLayout->addLayout(sectionButtons);

    auto *listButtons = new QHBoxLayout;
    listButtons->addWidget(fresh);
    listButtons->addWidget(remove);
    listButtons->addStretch(1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(summary);
    layout->addWidget(list, 1);
    layout->addLayout(listButtons);
    layout->addWidget(section);
    layout->addWidget(buttons);
    dialog.resize(580, 560);
    refill(-1);
    updateButtons();
    const int before = int(trips.size());
    if (added)
        *added = -1;
    if (dialog.exec() != QDialog::Accepted)
        return false;
    app.settings().setLifeListTrips(trips);
    if (added && trips.size() > before)
        *added = int(trips.size()) - 1;
    return true;
}

QStringList names(Application &app)
{
    QStringList out;
    for (const QString &trip : app.settings().lifeListTrips())
        out << trip.section(QLatin1Char('\t'), 0, 0);
    return out;
}

coverage::PhotoFilter filter(Application &app, int index)
{
    const QStringList all = app.settings().lifeListTrips();
    if (index < 0 || index >= all.size())
        return {};
    const QString trip = all.at(index);
    coverage::PhotoFilter out;
    out.from = QDate::fromString(trip.section(QLatin1Char('\t'), 1, 1), Qt::ISODate);
    out.to = QDate::fromString(trip.section(QLatin1Char('\t'), 2, 2), Qt::ISODate);
    out.words = trip.section(QLatin1Char('\t'), 3, 3);
    out.whenLabel = trip.section(QLatin1Char('\t'), 0, 0);
    // place:Name -- an area saved from the map -- rather than words.
    const geo::PlaceQuery query = geo::extractPlace(out.words, geo::parseSavedPlaces(app.settings().savedPlaces()));
    if (query.place) {
        out.area = query.place->box;
        out.words = query.rest;
    }
    // A Trip Planner plan with no place words: the photos within its circle's box.
    if (out.words.trimmed().isEmpty() && !out.area)
        out.area = plan::parseTrip(trip).circleBox();
    // Its place is part of the trip: the trip's name says it all (whereLabel empty).
    if (!out.from.isValid())
        out.from = QDate(1, 1, 1);   // a trip with no start date: any time up to its end
    return out;
}

} // namespace pl::trips
