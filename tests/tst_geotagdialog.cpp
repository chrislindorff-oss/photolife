// Set Location: a row per photo with where it is, one search box for places
// and pasted coordinates, the places found as suggestions, and the status
// line's tones. Nominatim is faked.

#include "FakeTransport.h"

#include "app/Application.h"
#include "net/HttpClient.h"
#include "ui/GeotagDialog.h"

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QTemporaryDir>
#include <QtTest>

using namespace pl;

namespace {
constexpr int kChipRole = Qt::UserRole + 2;

QList<GeotagDialog::Photo> twoPhotos()
{
    GeotagDialog::Photo a;
    a.label = QStringLiteral("IMG_0001.JPG");
    a.taken = QDateTime(QDate(2026, 12, 27), QTime(9, 15));
    GeotagDialog::Photo b;
    b.label = QStringLiteral("IMG_0002.JPG");
    b.taken = QDateTime(QDate(2026, 12, 27), QTime(9, 40));
    b.latitude = -37.8012;
    b.longitude = 144.9034;
    return {a, b};
}

QString tone(const QLabel *label)
{
    return label->property("tone").toString();
}
} // namespace

class TestGeotagDialog : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;
    FakeTransport *m_fake = nullptr;

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath(QStringLiteral("cache")).toUtf8());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        auto fake = std::make_unique<FakeTransport>();
        m_fake = fake.get();
        m_fake->responder = [](const net::Transport::Request &request, int) {
            const QString url = request.url.toString();
            if (url.contains(QLatin1String("/search")) && url.contains(QLatin1String("Nowhere")))
                return FakeTransport::ok("[]");
            if (url.contains(QLatin1String("/search")))
                return FakeTransport::ok(R"([
                    {"lat":"-37.9050","lon":"144.2130","display_name":"Anakie, Golden Plains Shire, Victoria, Australia"},
                    {"lat":"-23.5500","lon":"147.7500","display_name":"Anakie, Central Highlands Region, Queensland, Australia"}])");
            return FakeTransport::ok(R"({"display_name":"Anakie, Victoria, Australia",
                "address":{"village":"Anakie","state":"Victoria","country":"Australia"}})");
        };
        m_app->geocodeHttp().setTransportForTesting(std::move(fake));
        m_app->geocodeHttp().setMinRequestIntervalMs(0);
    }

    void aRowForEachPhoto()
    {
        GeotagDialog dialog(*m_app, twoPhotos(), {});
        auto *rows = dialog.findChild<QListWidget *>(QStringLiteral("geotagPhotos"));
        QVERIFY(rows);
        QCOMPARE(rows->count(), 2);
        QCOMPARE(rows->item(0)->text(), QStringLiteral("IMG_0001.JPG"));
        QCOMPARE(rows->item(0)->data(kChipRole).toString(), QStringLiteral("No location"));
        QCOMPARE(rows->item(1)->data(kChipRole).toString(), QStringLiteral("-37.80, 144.90"));
        QCOMPARE(rows->currentRow(), 0);

        // Right steps to the next photo; the caption follows.
        auto *caption = dialog.findChild<QLabel *>(QStringLiteral("geotagCaption"));
        rows->setFocus();
        QTest::keyClick(&dialog, Qt::Key_Right);
        QCOMPARE(rows->currentRow(), 1);
        QVERIFY(caption->text().contains(QLatin1String("2 of 2")));
    }

    void aPastedCoordinatePlacesThePin()
    {
        GeotagDialog dialog(*m_app, twoPhotos(), {});
        auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("geotagSearch"));
        auto *status = dialog.findChild<QLabel *>(QStringLiteral("dialogMessage"));
        auto *rows = dialog.findChild<QListWidget *>(QStringLiteral("geotagPhotos"));
        QVERIFY(search && status && rows);
        QCOMPARE(tone(status), QStringLiteral("muted"));

        search->setText(QStringLiteral("-25.954, 153.105"));
        const int before = m_fake->received.size();
        QTest::keyClick(search, Qt::Key_Return);
        QCOMPARE(dialog.latitude(), -25.954);
        QCOMPARE(dialog.longitude(), 153.105);
        QCOMPARE(m_fake->received.size(), before);   // no search for coordinates
        QCOMPARE(rows->item(0)->data(kChipRole).toString(), QStringLiteral("Will be set"));
        // Replace starts ticked; without it, the one with a location keeps it.
        QCOMPARE(rows->item(1)->data(kChipRole).toString(), QStringLiteral("Will be set"));
        auto *replace = dialog.findChild<QCheckBox *>();
        QVERIFY(replace);
        replace->setChecked(false);
        QCOMPARE(rows->item(1)->data(kChipRole).toString(), QStringLiteral("-37.80, 144.90"));
        // Then the place it's in, once the pin settles.
        QTRY_COMPARE(tone(status), QStringLiteral("ok"));
        QVERIFY(status->text().contains(QLatin1String("-25.95400, 153.10500")));

        // Two numbers that aren't on Earth.
        search->setText(QStringLiteral("123, 456"));
        QTest::keyClick(search, Qt::Key_Return);
        QCOMPARE(tone(status), QStringLiteral("error"));
    }

    void placesFoundAreSuggestions()
    {
        GeotagDialog dialog(*m_app, twoPhotos(), {});
        dialog.show();
        auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("geotagSearch"));
        auto *suggestions = dialog.findChild<QListWidget *>(QStringLiteral("geotagSuggestions"));
        auto *status = dialog.findChild<QLabel *>(QStringLiteral("dialogMessage"));
        QVERIFY(search && suggestions && status);
        QVERIFY(suggestions->isHidden());

        search->setFocus();
        search->setText(QStringLiteral("Anakie"));
        QTest::keyClick(search, Qt::Key_Return);
        QVERIFY(status->text().contains(QLatin1String("Searching")));
        QTRY_VERIFY(suggestions->isVisible());
        QCOMPARE(suggestions->count(), 2);
        QVERIFY(dialog.latitude() != -23.55);   // nothing picked yet

        // Down into the list, Down again, Enter picks the second.
        QTest::keyClick(search, Qt::Key_Down);
        QCOMPARE(QApplication::focusWidget(), suggestions);
        QTest::keyClick(suggestions, Qt::Key_Down);
        QTest::keyClick(suggestions, Qt::Key_Return);
        QVERIFY(suggestions->isHidden());
        QCOMPARE(dialog.latitude(), -23.55);
        QCOMPARE(dialog.longitude(), 147.75);
        QVERIFY(dialog.isVisible());   // Enter didn't close it
        QCOMPARE(search->text(), QStringLiteral("Anakie, Central Highlands Region, Queensland, Australia"));
    }

    void nothingFoundWarns()
    {
        GeotagDialog dialog(*m_app, twoPhotos(), {});
        auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("geotagSearch"));
        auto *suggestions = dialog.findChild<QListWidget *>(QStringLiteral("geotagSuggestions"));
        auto *status = dialog.findChild<QLabel *>(QStringLiteral("dialogMessage"));
        search->setText(QStringLiteral("Nowhere at all"));
        QTest::keyClick(search, Qt::Key_Return);
        QTRY_COMPARE(tone(status), QStringLiteral("warn"));
        QVERIFY(status->text().contains(QLatin1String("Nothing found")));
        QVERIFY(suggestions->isHidden());
    }

    void onePhotoHasNoList()
    {
        GeotagDialog dialog(*m_app, {twoPhotos().first()}, {});
        auto *rows = dialog.findChild<QListWidget *>(QStringLiteral("geotagPhotos"));
        QVERIFY(rows->isHidden());
        auto *caption = dialog.findChild<QLabel *>(QStringLiteral("geotagCaption"));
        QVERIFY(caption->text().contains(QLatin1String("No location yet")));
    }
};

QTEST_MAIN(TestGeotagDialog)
#include "tst_geotagdialog.moc"
