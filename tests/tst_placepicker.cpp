// Where's pop-up list of places: made before it has any places (the Where chip
// makes it on its first click), filled, and filled again.

#include "ui/PlacePicker.h"

#include <QHeaderView>
#include <QPushButton>
#include <QTreeView>
#include <QtTest>

using namespace pl;

class TestPlacePicker : public QObject
{
    Q_OBJECT

private:
    static QList<coverage::PlaceCount> places()
    {
        coverage::PlaceCount town{QStringLiteral("Anakie, Victoria, Australia"), QStringLiteral("Anakie"),
                                  coverage::PlaceCount::Town, 3, 9, {}};
        coverage::PlaceCount state{QStringLiteral("Victoria, Australia"), QStringLiteral("Victoria"),
                                   coverage::PlaceCount::State, 3, 9, {town}};
        return {coverage::PlaceCount{QStringLiteral("Australia"), QStringLiteral("Australia"),
                                     coverage::PlaceCount::Country, 3, 9, {state}}};
    }

private slots:
    // The header is sized from the start, and keeps its sizing when refilled.
    void columnsKeepTheirSizing()
    {
        QWidget host;
        auto *picker = new PlacePicker(&host);
        auto *view = picker->findChild<QTreeView *>();
        QVERIFY(view);
        QCOMPARE(view->model()->columnCount(), 2);
        QCOMPARE(view->header()->sectionResizeMode(0), QHeaderView::Stretch);
        QCOMPARE(view->header()->sectionResizeMode(1), QHeaderView::ResizeToContents);

        for (int pass = 0; pass < 2; ++pass) {
            picker->setPlaces(places(), {});
            QCOMPARE(view->model()->columnCount(), 2);
            QCOMPARE(view->model()->headerData(0, Qt::Horizontal).toString(), QStringLiteral("Place"));
            QCOMPARE(view->header()->sectionResizeMode(0), QHeaderView::Stretch);
            QCOMPARE(view->header()->sectionResizeMode(1), QHeaderView::ResizeToContents);
            // Anywhere, No place looked up, Australia.
            QCOMPARE(view->model()->rowCount(), 3);
        }
    }

    // Opened from a chip, with or without places.
    void opensUnderItsAnchor()
    {
        QWidget host;
        auto *chip = new QPushButton(QStringLiteral("Where"), &host);
        host.show();
        auto *picker = new PlacePicker(&host);
        picker->setPlaces({}, {});
        picker->popup(chip);
        QVERIFY(picker->isVisible());
        picker->close();
        picker->setPlaces(places(), {});
        picker->popup(chip);
        QVERIFY(picker->isVisible());
    }
};

QTEST_MAIN(TestPlacePicker)
#include "tst_placepicker.moc"
