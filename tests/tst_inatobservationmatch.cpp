// The Match Photos with iNaturalist Observations window: a row for each
// photo, the pair chosen large below, and what's copied.

#include <QtTest>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QTimeEdit>
#include <QTimeZone>
#include <QToolButton>
#include <QTreeWidget>

#include "FakeTransport.h"
#include "TestHome.h"
#include "net/HttpClient.h"
#include "net/INatClient.h"
#include "net/PhotoCache.h"
#include "thumb/ThumbnailCache.h"
#include "ui/InatObservationMatchDialog.h"
#include "ui/MatchRowDelegate.h"
#include "ui/ThemeManager.h"

using namespace pl;
using namespace pl::net;

namespace {

using Dialog = InatObservationMatchDialog;
using Photo = Dialog::Selection::Photo;
using State = Dialog::State;

QDateTime at(int hour, int minute, int second = 0, int day = 14)
{
    return QDateTime(QDate(2025, 6, day), QTime(hour, minute, second), QTimeZone::utc());
}

Photo photo(int id, const QDateTime &taken, qint64 taxon = 0)
{
    Photo p;
    p.captureId = id;
    p.taken = taken;
    p.taxonInatId = taxon;
    p.label = QStringLiteral("DSC_%1.JPG").arg(1000 + id);
    p.baseName = QStringLiteral("DSC_%1").arg(1000 + id);
    p.path = QStringLiteral("/nowhere/") + p.label;
    return p;
}

QJsonObject obs(int id, const QString &time, int taxon, const QString &name, const QString &common, bool placed = false)
{
    QJsonObject o{{QStringLiteral("id"), id}, {QStringLiteral("observed_on"), time.left(10)},
                  {QStringLiteral("photos"), QJsonArray()},
                  {QStringLiteral("taxon"), QJsonObject{{QStringLiteral("id"), taxon}, {QStringLiteral("name"), name},
                                                        {QStringLiteral("preferred_common_name"), common},
                                                        {QStringLiteral("rank"), QStringLiteral("species")}}}};
    if (time.size() > 10)
        o.insert(QStringLiteral("time_observed_at"), time + QStringLiteral("+10:00"));
    if (placed)
        o.insert(QStringLiteral("geojson"), QJsonObject{{QStringLiteral("type"), QStringLiteral("Point")},
                                                        {QStringLiteral("coordinates"), QJsonArray{144.9, -37.8}}});
    return o;
}

// An outing: a robin and a rosella, two wrens seconds apart, a late heron.
QJsonArray outing()
{
    return {obs(1, QStringLiteral("2025-06-14T10:20:00"), 900, QStringLiteral("Petroica boodang"), QStringLiteral("Scarlet Robin"), true),
            obs(2, QStringLiteral("2025-06-14T10:45:00"), 901, QStringLiteral("Platycercus elegans"), QStringLiteral("Crimson Rosella")),
            obs(3, QStringLiteral("2025-06-14T11:02:10"), 902, QStringLiteral("Malurus cyaneus"), QStringLiteral("Superb Fairywren")),
            obs(4, QStringLiteral("2025-06-14T11:02:50"), 903, QStringLiteral("Sericornis frontalis"), QStringLiteral("White-browed Scrubwren")),
            obs(5, QStringLiteral("2025-06-14T15:00:00"), 904, QStringLiteral("Egretta novaehollandiae"), QStringLiteral("White-faced Heron"))};
}

struct Fixture
{
    explicit Fixture(const QJsonArray &results)
    {
        auto transport = std::make_unique<FakeTransport>();
        const QByteArray body = QJsonDocument(QJsonObject{{QStringLiteral("total_results"), results.size()},
                                                          {QStringLiteral("results"), results}}).toJson();
        transport->responder = [body](const Transport::Request &, int) { return FakeTransport::ok(body); };
        fake = transport.get();
        http = std::make_unique<HttpClient>(std::move(transport), nullptr);
        http->setMinRequestIntervalMs(0);
        inat = std::make_unique<INatClient>(*http);
        inat->setBaseUrl(QStringLiteral("https://api.test/v1"));
        photos = std::make_unique<PhotoCache>(dir.path(), QByteArrayLiteral("test"));
    }
    std::unique_ptr<Dialog> open(const QList<Photo> &shown, int window = 0, bool review = false)
    {
        Dialog::Selection sel;
        sel.shown = shown;
        sel.window = window;
        sel.fromReview = review;
        sel.from = QDate(2025, 6, 14);
        sel.to = QDate(2025, 6, 14);
        return std::make_unique<Dialog>(*inat, *photos, QStringLiteral("someone"), sel);
    }
    QTemporaryDir dir;
    FakeTransport *fake = nullptr;
    std::unique_ptr<HttpClient> http;
    std::unique_ptr<INatClient> inat;
    std::unique_ptr<PhotoCache> photos;
};

// Robin (clear), rosella (6 min), a wren that could be either, one with none near.
QList<Photo> outingPhotos()
{
    return {photo(1, at(10, 20, 14)), photo(2, at(10, 39, 2)), photo(3, at(11, 2, 30)), photo(4, at(13, 30))};
}

MatchCell cell(Dialog &d, int row, int column)
{
    return d.findChild<QTreeWidget *>(QStringLiteral("matchRows"))
        ->topLevelItem(row)->data(column, MatchRowDelegate::CellRole).value<MatchCell>();
}

QString label(Dialog &d, const char *name)
{
    return d.findChild<QLabel *>(QLatin1String(name))->text();
}

} // namespace

class TestInatObservationMatch : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { testhome::use(); }

    void aRowForEachPair()
    {
        Fixture f(outing());
        const auto dialog = f.open(outingPhotos());
        auto *tree = dialog->findChild<QTreeWidget *>(QStringLiteral("matchRows"));
        QTRY_COMPARE(dialog->pairedCount(), 2);
        QCOMPARE(tree->topLevelItemCount(), 4);
        QVERIFY(!f.fake->received.at(0).url.toString().contains(QStringLiteral("taxon_id")));   // every species

        // The two times alike, and how far apart they are.
        QCOMPARE(cell(*dialog, 0, 0).time, QStringLiteral("10:20:14"));
        QCOMPARE(cell(*dialog, 0, 2).time, QStringLiteral("10:20:00"));
        QCOMPARE(cell(*dialog, 0, 0).date, cell(*dialog, 0, 2).date);
        QCOMPARE(cell(*dialog, 0, 1).time, QStringLiteral("same minute"));
        QCOMPARE(cell(*dialog, 0, 1).tone, QStringLiteral("ok"));
        QCOMPARE(cell(*dialog, 1, 1).time, QStringLiteral("6 min later"));
        QCOMPARE(cell(*dialog, 1, 2).detail, QStringLiteral("Crimson Rosella"));
        // Two as near: not guessed.
        QCOMPARE(dialog->state(2), State::Choose);
        QCOMPARE(cell(*dialog, 2, 1).chip, QStringLiteral("Choose"));
        QCOMPARE(dialog->state(3), State::NoMatch);
        QCOMPARE(label(*dialog, "matchSummary"), QStringLiteral("4 photo(s) \u00B7 2 matched \u00B7 1 to check \u00B7 1 with no match"));

        // The chosen pair, large.
        QCOMPARE(label(*dialog, "matchPhotoTime"), QStringLiteral("10:20:14"));
        QCOMPARE(label(*dialog, "matchObservationTime"), QStringLiteral("10:20:00"));
        QCOMPARE(label(*dialog, "matchGap"), QStringLiteral("same minute"));
        QCOMPARE(dialog->findChild<QListWidget *>(QStringLiteral("matchNearby"))->count(), 5);

        // Listing some of them.
        dialog->findChild<QToolButton *>(QStringLiteral("matchShowCheck"))->click();
        QVERIFY(tree->topLevelItem(0)->isHidden() && !tree->topLevelItem(2)->isHidden());
        QCOMPARE(tree->currentItem(), tree->topLevelItem(2));
    }

    void byHandWithTheKeyboard()
    {
        Fixture f(outing());
        const auto dialog = f.open(outingPhotos());
        dialog->show();
        auto *tree = dialog->findChild<QTreeWidget *>(QStringLiteral("matchRows"));
        QTRY_COMPARE(dialog->pairedCount(), 2);
        // The wren: Right to the other observation, Enter takes it and goes on.
        tree->setCurrentItem(tree->topLevelItem(2));
        dialog->findChild<QListWidget *>(QStringLiteral("matchNearby"))->setCurrentRow(2);
        QCOMPARE(label(*dialog, "matchObservationTime"), QStringLiteral("11:02:10"));
        QTest::keyClick(tree, Qt::Key_Right);
        QCOMPARE(label(*dialog, "matchObservationTime"), QStringLiteral("11:02:50"));
        QTest::keyClick(tree, Qt::Key_Return);
        QVERIFY(dialog->isVisible());   // not Apply
        QCOMPARE(dialog->pairs().at(2)->id, 4);
        QCOMPARE(dialog->state(2), State::Matched);
        QCOMPARE(tree->currentItem(), tree->topLevelItem(3));   // the next that needs deciding
        // No match, by hand: not asked about again.
        QTest::keyClick(tree, Qt::Key_Delete);
        QVERIFY(!dialog->pairs().at(3));
        QCOMPARE(cell(*dialog, 3, 2).detail, QStringLiteral("no match"));

        // Space unticks and ticks.
        tree->setCurrentItem(tree->topLevelItem(0));
        QTest::keyClick(tree, Qt::Key_Space);
        QVERIFY(!dialog->pairs().at(0));
        QVERIFY(dialog->findChild<QLabel *>(QStringLiteral("afterNothing"))->text().contains(QStringLiteral("isn't ticked")));
        QTest::keyClick(tree, Qt::Key_Space);
        QCOMPARE(dialog->pairs().at(0)->id, 1);

        // Several at once.
        tree->clearSelection();
        tree->setCurrentItem(tree->topLevelItem(0));
        tree->topLevelItem(1)->setSelected(true);
        QCOMPARE(dialog->findChild<QPushButton *>(QStringLiteral("matchUse"))->text(), QStringLiteral("Use for 2 Photos"));
        dialog->findChild<QPushButton *>(QStringLiteral("matchUse"))->click();
        QCOMPARE(dialog->pairs().at(1)->id, 1);

        // And all as they were.
        dialog->matchAutomatically();
        QCOMPARE(dialog->pairs().at(1)->id, 2);
        QCOMPARE(dialog->state(2), State::Choose);
    }

    void doubtfulOnesWait()
    {
        Fixture f(outing());
        // The robin's photo is already another species; the heron's is 90 minutes off.
        const QList<Photo> photos = {photo(1, at(10, 20, 14), 555), photo(2, at(13, 30))};
        const auto dialog = f.open(photos, 1);
        QTRY_COMPARE(dialog->state(0), State::Check);
        QCOMPARE(cell(*dialog, 0, 1).detail, QStringLiteral("different species"));
        QCOMPARE(dialog->state(1), State::Check);
        QCOMPARE(dialog->pairedCount(), 0);
        QVERIFY(!dialog->pairs().at(0));
        auto *apply = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(!apply->isEnabled());
        // Ticked: seen, and accepted.
        auto *tree = dialog->findChild<QTreeWidget *>(QStringLiteral("matchRows"));
        tree->topLevelItem(0)->setCheckState(0, Qt::Checked);
        QCOMPARE(dialog->state(0), State::Matched);
        QCOMPARE(dialog->pairs().at(0)->id, 1);
        QCOMPARE(apply->text(), QStringLiteral("Apply to 1 Photo(s)"));
        QVERIFY(apply->isEnabled());
        // In Review the name is what's in question.
        const auto review = f.open(photos, 0, true);
        QTRY_COMPARE(review->state(0), State::Matched);
    }

    void windowAndClockWithoutSearchingAgain()
    {
        Fixture f(outing());
        // The camera an hour behind.
        QList<Photo> photos = {photo(1, at(9, 20, 14)), photo(2, at(9, 45, 2)), photo(3, at(10, 2, 10)), photo(4, at(14, 0, 20))};
        const auto dialog = f.open(photos);
        dialog->show();
        QTRY_VERIFY(dialog->suggestedOffset().has_value());
        QCOMPARE(*dialog->suggestedOffset(), 3600);
        QVERIFY(dialog->findChild<QWidget *>(QStringLiteral("matchClockSuggestion"))->isVisible());
        auto *box = dialog->findChild<QComboBox *>(QStringLiteral("matchWindow"));
        QCOMPARE(box->itemText(0), QStringLiteral("10 minutes (0)"));
        // One by hand stays, whatever else changes.
        auto *tree = dialog->findChild<QTreeWidget *>(QStringLiteral("matchRows"));
        tree->setCurrentItem(tree->topLevelItem(1));
        dialog->findChild<QListWidget *>(QStringLiteral("matchNearby"))->setCurrentRow(4);
        dialog->useShownForSelected();
        dialog->findChild<QPushButton *>(QStringLiteral("matchAllowClock"))->click();
        QCOMPARE(dialog->clockOffset(), 3600);
        QCOMPARE(dialog->pairs().at(0)->id, 1);
        QCOMPARE(dialog->pairs().at(1)->id, 5);
        QCOMPARE(dialog->pairs().at(2)->id, 3);   // to the very second
        QCOMPARE(cell(*dialog, 0, 0).time, QStringLiteral("10:20:14"));
        QVERIFY(cell(*dialog, 0, 0).detail.startsWith(QStringLiteral("camera 09:20:14")));
        QVERIFY(!dialog->findChild<QWidget *>(QStringLiteral("matchClockSuggestion"))->isVisible());
        QCOMPARE(dialog->photos().at(0).taken, at(9, 20, 14));   // the photo's own time isn't touched
        QVERIFY(dialog->findChild<QTimeEdit *>(QStringLiteral("matchClockBy"))->isVisible());
        // And back.
        dialog->findChild<QComboBox *>(QStringLiteral("matchClock"))->setCurrentIndex(0);
        QCOMPARE(dialog->clockOffset(), 0);
        QCOMPARE(dialog->state(0), State::NoMatch);
        box->setCurrentIndex(1);
        QCOMPARE(dialog->window(), Dialog::Window::Hours);
        QCOMPARE(dialog->pairs().at(1)->id, 5);
        QCOMPARE(f.fake->received.size(), 1);
        // Allowed for across midnight: the days it brings in are looked at too.
        dialog->setClockOffset(12 * 3600);
        QTRY_COMPARE(f.fake->received.size(), 2);
        QTRY_VERIFY(!dialog->findChild<QLabel *>(QStringLiteral("matchMessage"))->text().startsWith(QStringLiteral("Searching")));
    }

    void whatIsCopied()
    {
        Fixture f(outing());
        Photo robin = photo(1, at(10, 20, 14));
        robin.latitude = -37.5;   // it has a place already
        robin.longitude = 144.5;
        const auto dialog = f.open({robin, photo(2, at(10, 20, 40)), photo(3, at(10, 45, 9))});
        dialog->show();
        QTRY_COMPARE(dialog->pairedCount(), 3);
        QVERIFY(dialog->applySpecies() && dialog->applyCoordinates() && dialog->rememberObservation());
        QVERIFY(!dialog->renameFiles() && !dialog->replaceExistingCoordinates());
        QCOMPARE(label(*dialog, "copySpeciesNote"), QStringLiteral("sets 3"));
        QCOMPARE(label(*dialog, "copyLocationNote"), QStringLiteral("adds it to 1; 1 already have one; 1 have none there"));
        QCOMPARE(label(*dialog, "matchApplySummary"),
                 QStringLiteral("Apply sets the species of 3, gives a location to 1, links 3."));
        QVERIFY(label(*dialog, "afterSpecies").contains(QStringLiteral("<b>Scarlet Robin</b>")));
        QVERIFY(label(*dialog, "afterLocation").contains(QStringLiteral("kept")));
        QVERIFY(label(*dialog, "afterLink").contains(QStringLiteral("observation 1")));

        auto *replace = dialog->findChild<QRadioButton *>(QStringLiteral("copyReplace"));
        QVERIFY(replace->isVisible());
        replace->setChecked(true);
        QVERIFY(dialog->replaceExistingCoordinates());
        QVERIFY(label(*dialog, "afterLocation").contains(QStringLiteral("-37.80000, 144.90000")));

        auto *rename = dialog->findChild<QCheckBox *>(QStringLiteral("copyFileName"));
        auto *common = dialog->findChild<QRadioButton *>(QStringLiteral("copyCommonName"));
        QVERIFY(!common->isVisible());
        rename->click();
        QVERIFY(dialog->renameFiles() && common->isVisible() && dialog->renameWithCommonName());
        QVERIFY(label(*dialog, "afterFile").contains(QStringLiteral("Scarlet Robin")));
        dialog->findChild<QRadioButton *>(QStringLiteral("copyScientificName"))->setChecked(true);
        QCOMPARE(dialog->renameName(*dialog->pairs().at(0)), QStringLiteral("Petroica boodang"));

        // Turned off by hand, it stays off; and no renaming without the species.
        auto *species = dialog->findChild<QCheckBox *>(QStringLiteral("copySpecies"));
        species->click();
        QVERIFY(!dialog->applySpecies() && !dialog->renameFiles() && !rename->isEnabled());
        dialog->matchAutomatically();
        QVERIFY(!dialog->applySpecies());
    }

    void oneAloneAndWithoutATime()
    {
        Fixture f(outing());
        const auto one = f.open({photo(1, at(10, 20, 14))});
        one->show();
        QTRY_COMPARE(one->pairedCount(), 1);
        QVERIFY(!one->findChild<QTreeWidget *>(QStringLiteral("matchRows"))->isVisible());
        QVERIFY(!one->findChild<QToolButton *>(QStringLiteral("matchShowAll"))->isVisible());
        one->unmatchSelected();
        QCOMPARE(one->pairedCount(), 0);
        one->useShownForSelected();
        QCOMPARE(one->pairedCount(), 1);

        // Only a date: no time made up, and no choice of window or clock.
        Photo dated = photo(2, QDateTime());
        dated.date = QDate(2025, 6, 14);
        const auto noTime = f.open({dated});
        QTRY_COMPARE(noTime->state(0), State::Choose);
        QVERIFY(!noTime->windowChosen());
        QVERIFY(!noTime->findChild<QComboBox *>(QStringLiteral("matchClock"))->isEnabled());
        QCOMPARE(label(*noTime, "matchPhotoTime"), QStringLiteral("no time"));
    }

    void searchedInRunsOfDays()
    {
        Fixture f(outing());
        Photo march = photo(1, QDateTime(QDate(2025, 3, 1), QTime(10, 0), QTimeZone::utc()));
        const auto dialog = f.open({photo(2, at(10, 20)), march});
        QTRY_COMPARE(f.fake->received.size(), 2);
        QVERIFY(f.fake->received.at(0).url.toString().contains(QStringLiteral("d1=2025-02-28")));
        QVERIFY(f.fake->received.at(0).url.toString().contains(QStringLiteral("d2=2025-03-02")));
        QVERIFY(f.fake->received.at(1).url.toString().contains(QStringLiteral("d1=2025-06-13")));
        QCOMPARE(dialog->photos().at(0).captureId, 1);   // in time order
    }

    // SHOT_OUT=<dir>: the window, light and dark.
    void picture()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        const auto draw = [](const QString &path, const QColor &sky, const QColor &bird) {
            QImage image(1200, 800, QImage::Format_RGB32);
            image.fill(sky);
            QPainter p(&image);
            p.setPen(Qt::NoPen);
            p.setBrush(bird);
            p.drawEllipse(QPoint(600, 420), 240, 160);
            p.drawEllipse(QPoint(840, 300), 90, 90);
            p.end();
            image.save(path, "JPG");
        };
        Fixture f(outing());
        thumb::ThumbnailCache thumbs(f.dir.filePath(QStringLiteral("thumbs")));
        const auto shoot = [&](const QString &name, QList<Photo> photos, QSize size, int row) {
            int i = 0;
            for (Photo &p : photos) {
                p.path = f.dir.filePath(p.label);
                draw(p.path, QColor::fromHsv((i * 67 + 90) % 360, 70, 190), QColor::fromHsv((i * 67) % 360, 190, 170));
                ++i;
            }
            photos[0].latitude = -37.79;
            photos[0].longitude = 144.91;
            Dialog::Selection sel;
            sel.shown = photos;
            sel.window = 1;
            sel.from = sel.to = QDate(2025, 6, 14);
            Dialog dialog(*f.inat, *f.photos, QStringLiteral("someone"), sel, nullptr, &thumbs);
            dialog.resize(size);
            dialog.show();
            QTest::qWait(700);
            auto *tree = dialog.findChild<QTreeWidget *>(QStringLiteral("matchRows"));
            tree->setCurrentItem(tree->topLevelItem(row));
            QTest::qWait(300);
            dialog.grab().save(out + QLatin1Char('/') + name + QStringLiteral(".png"));
        };
        QList<Photo> mixed = outingPhotos();
        mixed << photo(5, at(17, 20)) << photo(6, at(10, 21, 3), 555);
        const QList<Photo> behind = {photo(1, at(9, 20, 14)), photo(2, at(9, 45, 2)), photo(3, at(10, 2, 10)), photo(4, at(14, 0, 20))};
        for (const ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
            AppearancePrefs p;
            p.themeMode = mode;
            ThemeManager::instance().apply(*qApp, p);
            const QString suffix = mode == ThemeMode::Dark ? QStringLiteral("-dark") : QStringLiteral("-light");
            shoot(QStringLiteral("mixed") + suffix, mixed, QSize(1240, 820), 1);
            shoot(QStringLiteral("small") + suffix, mixed, QSize(1000, 640), 0);
            shoot(QStringLiteral("clock") + suffix, behind, QSize(1240, 820), 0);
        }
        AppearancePrefs p;
        p.fontScale = 1.25;
        ThemeManager::instance().apply(*qApp, p);
        shoot(QStringLiteral("large-text"), mixed, QSize(1240, 820), 0);
        shoot(QStringLiteral("one"), {photo(1, at(10, 20, 14))}, QSize(1240, 820), 0);
    }
};

QTEST_MAIN(TestInatObservationMatch)
#include "tst_inatobservationmatch.moc"
