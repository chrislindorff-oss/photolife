// The Map tab's header: the count of photos on the map (and those without a
// location, or outside the tree's locality), the Tree locality chip, Fit to
// Photos, GPS Track… and Places, and the map's own keys (F, L).

#include "db/Database.h"
#include "geo/GeoBox.h"
#include "model/CaptureListModel.h"
#include "net/TileCache.h"
#include "taxonomy/TaxonomyStore.h"
#include "taxonomy/TaxonomyTypes.h"
#include "thumb/ThumbnailCache.h"
#include "ui/MapView.h"
#include "ui/TabHeader.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

using namespace pl;

class TestMapView : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<Database> m_db;
    std::unique_ptr<thumb::ThumbnailCache> m_thumbs;
    std::unique_ptr<net::TileCache> m_street;
    std::unique_ptr<net::TileCache> m_satellite;

    void addCapture(const QString &name, std::optional<QPointF> lonLat)
    {
        QSqlDatabase db = QSqlDatabase::database(m_db->connectionName(), false);
        QSqlQuery cap(db);
        cap.prepare(QStringLiteral("INSERT INTO capture (folder_id, base_name, latitude, longitude) "
                                   "VALUES (1, ?, ?, ?)"));
        cap.addBindValue(name);
        cap.addBindValue(lonLat ? QVariant(lonLat->y()) : QVariant());
        cap.addBindValue(lonLat ? QVariant(lonLat->x()) : QVariant());
        QVERIFY(cap.exec());
        QSqlQuery ren(db);
        ren.prepare(QStringLiteral("INSERT INTO rendition (capture_id, path, kind, ext) VALUES (?, ?, 'jpeg', 'jpg')"));
        ren.addBindValue(cap.lastInsertId());
        ren.addBindValue(QStringLiteral("/lib/%1.jpg").arg(name));
        QVERIFY(ren.exec());
    }

    static QToolButton *button(MapView &map, const QString &text)
    {
        for (QToolButton *b : map.header()->findChildren<QToolButton *>())
            if (b->text() == text)
                return b;
        return nullptr;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        m_db = std::make_unique<Database>();
        QVERIFY(m_db->open(m_dir.filePath(QStringLiteral("catalogue.sqlite"))));
        m_thumbs = std::make_unique<thumb::ThumbnailCache>(m_dir.filePath(QStringLiteral("thumbs")));
        // Tiles from nowhere: no downloads in a test.
        for (auto *t : {&m_street, &m_satellite}) {
            *t = std::make_unique<net::TileCache>(m_dir.filePath(QStringLiteral("tiles")), QByteArray("test"));
            (*t)->setUrlTemplate(QStringLiteral("http://127.0.0.1:1/{z}/{x}/{y}.png"));
        }
        QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false))
            .exec(QStringLiteral("INSERT INTO folder (id, path, name, depth) VALUES (1, '/lib', 'lib', 0)"));
        addCapture(QStringLiteral("anakie"), QPointF(144.25, -37.9));     // in the locality
        addCapture(QStringLiteral("grampians"), QPointF(142.5, -37.2));   // outside it
        addCapture(QStringLiteral("nowhere"), std::nullopt);
    }

    void cleanupTestCase()
    {
        m_street.reset();
        m_satellite.reset();
        m_thumbs.reset();
        m_db.reset();
    }

    void theHeader()
    {
        model::CaptureListModel model(*m_db, *m_thumbs);
        MapView map(model, *m_street, *m_satellite);
        model.reload();
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(map.header()->countText(), QStringLiteral("2 photos on the map · 1 without a location"));
        QVERIFY(button(map, QStringLiteral("Fit to Photos")));
        QVERIFY(button(map, QStringLiteral("GPS Track…")));
        QVERIFY(button(map, QStringLiteral("Places")));
        QVERIFY(button(map, QStringLiteral("Places"))->menu());

        // No locality yet: the chip can't be used.
        QToolButton *locality = button(map, QStringLiteral("Tree locality"));
        QVERIFY(locality);
        QVERIFY(locality->isCheckable());
        QVERIFY(!locality->isEnabled());

        // A locality around Anakie: the chip hides the photo outside it.
        map.setActiveLocality(geo::GeoBox{-38.2, 143.9, -37.6, 144.6}, std::nullopt);
        QVERIFY(locality->isEnabled());
        locality->setChecked(true);
        QCOMPARE(map.header()->countText(),
                 QStringLiteral("1 photo on the map · 1 without a location · 1 outside the locality"));

        // L, on the map, turns it off again; without a locality it does nothing.
        map.show();
        QVERIFY(QTest::qWaitForWindowExposed(&map));
        QTest::keyClick(&map, Qt::Key_L);
        QVERIFY(!locality->isChecked());
        map.setActiveLocality(std::nullopt, std::nullopt);
        QTest::keyClick(&map, Qt::Key_L);
        QVERIFY(!locality->isChecked());
        QTest::keyClick(&map, Qt::Key_F);   // Fit to Photos: no harm with pins or without

        // A track says so on its button.
        map.setTrack({QPolygonF{QPointF(144.2, -37.9), QPointF(144.3, -37.95)}}, QStringLiteral("Walk"));
        QVERIFY(button(map, QStringLiteral("Track: Walk ▾")));
        map.setTrack({}, {});
        QVERIFY(button(map, QStringLiteral("GPS Track…")));
    }

    void noPhotos()
    {
        model::CaptureListModel model(*m_db, *m_thumbs);
        MapView map(model, *m_street, *m_satellite);
        QCOMPARE(map.header()->countText(), QStringLiteral("No photos on the map"));
    }

    void theKeysWindowSection()
    {
        const KeySection s = MapView::keySection();
        QCOMPARE(s.title, QStringLiteral("On the map"));
        QStringList keys;
        for (const KeyHint &k : s.keys)
            keys << k.key;
        QVERIFY(keys.contains(QStringLiteral("F")));
        QVERIFY(keys.contains(QStringLiteral("L")));
        QVERIFY(keys.contains(QStringLiteral("P")));
    }
};

QTEST_MAIN(TestMapView)
#include "tst_mapview.moc"
