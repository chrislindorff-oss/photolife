#include "ui/TripsDialog.h"

#include "app/Application.h"
#include "geo/SavedPlaces.h"
#include "settings/Settings.h"

#include <QCompleter>
#include <QCoreApplication>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl::trips {

bool edit(Application &app, QWidget *parent, int *added)
{
    QStringList trips = app.settings().lifeListTrips();
    QDialog dialog(parent);
    dialog.setWindowTitle(QCoreApplication::translate("pl::TripsDialog", "Trips"));
    auto *list = new QListWidget(&dialog);
    auto describe = [](const QString &trip) {
        const QStringList f = trip.split(QLatin1Char('\t'));
        const QLocale locale;
        QString text = QStringLiteral("%1 — %2 to %3")
                           .arg(f.value(0),
                                locale.toString(QDate::fromString(f.value(1), Qt::ISODate), QLocale::ShortFormat),
                                locale.toString(QDate::fromString(f.value(2), Qt::ISODate), QLocale::ShortFormat));
        if (!f.value(3).isEmpty())
            text += QStringLiteral(" · ") + f.value(3);
        return text;
    };
    auto refill = [&] {
        list->clear();
        for (const QString &t : std::as_const(trips))
            list->addItem(describe(t));
    };
    refill();
    auto *name = new QLineEdit(&dialog);
    name->setPlaceholderText(QCoreApplication::translate("pl::TripsDialog", "e.g. Grampians, spring 2025"));
    auto *from = new QDateEdit(QDate::currentDate().addDays(-7), &dialog);
    auto *to = new QDateEdit(QDate::currentDate(), &dialog);
    for (QDateEdit *d : {from, to}) {
        d->setCalendarPopup(true);
        d->setDisplayFormat(QStringLiteral("d MMM yyyy"));
    }
    auto *place = new QLineEdit(&dialog);
    place->setPlaceholderText(QCoreApplication::translate("pl::TripsDialog", "optional: words in the places, e.g. Grampians, or place:Name"));
    place->setToolTip(QCoreApplication::translate("pl::TripsDialog", "Words that must all be in a photo's place -- or place: and the name of an area "
                         "saved from the Map tab (Places → Save Area as Place…), for the photos inside it."));
    {
        QStringList saved;
        for (const geo::SavedPlace &p : geo::parseSavedPlaces(app.settings().savedPlaces()))
            saved << QStringLiteral("place:") + p.name;
        auto *completer = new QCompleter(saved, place);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        place->setCompleter(completer);
    }
    auto *add = new QPushButton(QCoreApplication::translate("pl::TripsDialog", "Add Trip"), &dialog);
    auto *remove = new QPushButton(QCoreApplication::translate("pl::TripsDialog", "Remove"), &dialog);
    add->setAutoDefault(false);
    remove->setAutoDefault(false);
    QObject::connect(add, &QPushButton::clicked, &dialog, [&] {
        if (name->text().trimmed().isEmpty() || from->date() > to->date())
            return;
        QString clean = name->text().simplified();
        clean.remove(QLatin1Char('\t'));
        trips << QStringLiteral("%1\t%2\t%3\t%4")
                     .arg(clean, from->date().toString(Qt::ISODate), to->date().toString(Qt::ISODate),
                          place->text().simplified().remove(QLatin1Char('\t')));
        refill();
        list->setCurrentRow(int(trips.size()) - 1);
        name->clear();
        place->clear();
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        const int row = list->currentRow();
        if (row >= 0 && row < trips.size()) {
            trips.removeAt(row);
            refill();
        }
    });
    auto *form = new QFormLayout;
    form->addRow(QCoreApplication::translate("pl::TripsDialog", "Name:"), name);
    auto *dates = new QHBoxLayout;
    dates->addWidget(from);
    dates->addWidget(new QLabel(QCoreApplication::translate("pl::TripsDialog", "to"), &dialog));
    dates->addWidget(to);
    dates->addStretch(1);
    form->addRow(QCoreApplication::translate("pl::TripsDialog", "Dates:"), dates);
    form->addRow(QCoreApplication::translate("pl::TripsDialog", "Places:"), place);
    auto *row = new QHBoxLayout;
    row->addStretch(1);
    row->addWidget(remove);
    row->addWidget(add);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QVBoxLayout(&dialog);
    auto *intro = new QLabel(QCoreApplication::translate("pl::TripsDialog", "Choose a trip in Taken, above the reference tree, and only its photos count: "
                                "those taken between its dates -- and, with place words, only where the photo's "
                                "place has them all."),
                             &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    layout->addWidget(list, 1);
    layout->addLayout(form);
    layout->addLayout(row);
    layout->addWidget(buttons);
    dialog.resize(520, 420);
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
    // Its place is part of the trip: the trip's name says it all (whereLabel empty).
    if (!out.from.isValid())
        out.from = QDate(1, 1, 1);   // a trip with no start date: any time up to its end
    return out;
}

} // namespace pl::trips
