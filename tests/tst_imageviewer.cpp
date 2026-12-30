#include "TestHome.h"

#include "inat/PhotoIdentifier.h"
#include "settings/Settings.h"
#include "thumb/ThumbnailCache.h"
#include "ui/ImageViewer.h"
#include "util/TaxonNames.h"
#include "ui/ThemeTokens.h"
#include "ui/ThemeManager.h"
#include "ui/PhotoPanel.h"
#include "ui/ViewerParts.h"

#include <QBuffer>
#include <QImage>
#include <QScrollArea>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

using namespace pl;

class TestImageViewer : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;

    static QVector<ImageViewer::Item> items(const QTemporaryDir &dir, bool canReject)
    {
        QVector<ImageViewer::Item> out;
        for (const QString name : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}) {
            const QString path = dir.filePath(name + QStringLiteral(".jpg"));
            QImage image(40, 30, QImage::Format_RGB32);
            image.fill(Qt::darkGreen);
            image.save(path);
            ImageViewer::Item item;
            item.path = path;
            item.title = name;
            item.caption = name;
            item.canReject = canReject;
            out << item;
        }
        return out;
    }

    static QString rowValue(const PhotoPanel *panel, const QString &heading)
    {
        for (const PhotoPanel::Row &r : panel->rows())
            if (r.heading == heading)
                return r.html;
        return {};
    }

private slots:
    void initTestCase()
    {
        // The window and strip settings go to a scratch file, not the real one.
        QVERIFY(m_home.isValid());
        testhome::use(m_home.path());
        QCoreApplication::setOrganizationName(QStringLiteral("PhotoLifeTest"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_imageviewer"));
    }

    // P hides the details and brings them back, and says so.
    void pTogglesTheDetails()
    {
        QTemporaryDir dir;
        ImageViewer viewer;
        viewer.resize(900, 700);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        viewer.setItems(items(dir, false), 0);
        QWidget *side = viewer.findChild<QWidget *>(QStringLiteral("viewerSide"));
        QVERIFY(side && side->isVisible());
        QSignalSpy spy(&viewer, &ImageViewer::panelShownChanged);
        QTest::keyClick(&viewer, Qt::Key_P);
        QVERIFY(!viewer.panelShown());
        QVERIFY(!side->isVisible());
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).toBool(), false);
        QTest::keyClick(&viewer, Qt::Key_P);
        QVERIFY(viewer.panelShown() && side->isVisible());
        // Set from outside (the grids' Panel): no signal back.
        viewer.setPanelShown(false);
        QVERIFY(!side->isVisible());
        QCOMPARE(spy.size(), 2);
    }

    // The panel: when, where, the file and its size.
    void panelShowsTheDetails()
    {
        QTemporaryDir dir;
        QVector<ImageViewer::Item> list = items(dir, false);
        list[0].species = QStringLiteral("Petroica phoenicea");
        list[0].commonName = QStringLiteral("Flame Robin");
        list[0].taken = QDate(2025, 10, 18);
        list[0].bestShot = true;
        ImageViewer viewer;
        viewer.setItems(list, 0);
        PhotoPanel *panel = viewer.panel();
        QCOMPARE(panel->title(), QStringLiteral("Petroica phoenicea"));
        // Both names, the scientific one in italics; the common name first when chosen.
        QVERIFY(panel->titleItalic());
        QCOMPARE(panel->subtitleHtml(), QStringLiteral("Flame Robin"));
        names::setCommonFirst(true);
        viewer.setItems(list, 0);
        QCOMPARE(panel->title(), QStringLiteral("Flame Robin"));
        QVERIFY(!panel->titleItalic());
        QCOMPARE(panel->subtitleHtml(), QStringLiteral("<i>Petroica phoenicea</i>"));
        names::setCommonFirst(false);
        viewer.setItems(list, 0);
        // On the viewer's chrome: its colours, readable there, in either theme.
        QVERIFY(panel->isOnDark());
        const ThemeColors &c = ThemeManager::instance().colors();
        QCOMPARE(panel->toneColour(PhotoPanel::Tone::Muted), c.viewerChromeMuted);
        QVERIFY(theme::contrastRatio(panel->toneColour(PhotoPanel::Tone::Error), c.viewerChrome) >= 4.5);
        QVERIFY(theme::contrastRatio(panel->toneColour(PhotoPanel::Tone::Gold), c.viewerChrome) >= 3.0);
        QVERIFY(panel->badgesText().contains(QStringLiteral("Best shot")));
        QVERIFY(rowValue(panel, QStringLiteral("Taken")).contains(QStringLiteral("2025")));
        QVERIFY(rowValue(panel, QStringLiteral("Where")).contains(QStringLiteral("None")));
        QVERIFY(rowValue(panel, QStringLiteral("File")).contains(QStringLiteral("a.jpg")));
        QVERIFY(rowValue(panel, QStringLiteral("File")).contains(QStringLiteral("40 × 30")));
    }

    // The strip: there with thumbnails and more than one photo; T hides it;
    // a thumbnail picked shows that photo.
    void filmstripToggleAndPick()
    {
        QTemporaryDir dir;
        thumb::ThumbnailCache thumbs(dir.filePath(QStringLiteral("thumbs")));
        ImageViewer viewer;
        viewer.resize(900, 700);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        viewer.setItems(items(dir, false), 0);
        QVERIFY(!viewer.filmstripShown());   // no thumbnails, no strip
        viewer.setThumbnails(&thumbs);
        QVERIFY(viewer.filmstripShown());
        auto *strip = viewer.findChild<ViewerFilmstrip *>();
        QVERIFY(strip);
        QCOMPARE(strip->count(), 3);
        emit strip->itemClicked(strip->item(2));
        QCOMPARE(viewer.currentIndex(), 2);
        QCOMPARE(viewer.windowTitle(), QStringLiteral("c"));
        QTest::keyClick(&viewer, Qt::Key_T);
        QVERIFY(!viewer.filmstripShown());
        QTest::keyClick(&viewer, Qt::Key_T);
        QVERIFY(viewer.filmstripShown());
    }

    // B stars a photo with a species, and only that.
    void bStarsWhereItCan()
    {
        QTemporaryDir dir;
        QVector<ImageViewer::Item> list = items(dir, false);
        list[0].captureId = 5;
        list[0].canBestShot = true;
        list[1].captureId = 6;
        ImageViewer viewer;
        QSignalSpy spy(&viewer, &ImageViewer::bestShotToggleRequested);
        viewer.setItems(list, 0);
        QTest::keyClick(&viewer, Qt::Key_B);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).toLongLong(), 5);
        QCOMPARE(spy.at(0).at(1).toBool(), true);
        viewer.markBestShot(5, true);
        QVERIFY(viewer.panel()->badgesText().contains(QStringLiteral("Best shot")));
        QTest::keyClick(&viewer, Qt::Key_Right);
        QTest::keyClick(&viewer, Qt::Key_B);   // no species: nothing
        QCOMPARE(spy.size(), 1);
    }

    // L on a photo with no location asks the owner to set one -- where it can.
    void lAsksForALocation()
    {
        QTemporaryDir dir;
        ImageViewer viewer;
        viewer.setItems(items(dir, false), 1);
        auto *setLocation = [&viewer] {
            for (QToolButton *b : viewer.findChildren<QToolButton *>())
                if (b->text() == QStringLiteral("Set Location…"))
                    return b;
            return static_cast<QToolButton *>(nullptr);
        }();
        QVERIFY(setLocation);
        QVERIFY(!setLocation->isVisibleTo(&viewer));   // nobody to ask
        QSignalSpy spy(&viewer, &ImageViewer::setLocationRequested);
        viewer.setItems(items(dir, false), 1);
        QVERIFY(setLocation->isVisibleTo(&viewer));
        QTest::keyClick(&viewer, Qt::Key_L);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).toInt(), 1);
    }

    // The zoom shows in the top bar; the navigator only while zoomed in.
    void zoomTextAndNavigator()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("big.jpg"));
        QImage image(3000, 2000, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        QVERIFY(image.save(path));
        ImageViewer::Item item;
        item.path = path;
        ImageViewer viewer;
        viewer.resize(900, 700);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        viewer.setItems({item}, 0);
        QCOMPARE(viewer.zoomText(), QStringLiteral("Fit"));
        QVERIFY(!viewer.navigatorShown());
        QTest::keyClick(&viewer, Qt::Key_A);
        QCOMPARE(viewer.zoomText(), QStringLiteral("100%"));
        QVERIFY(viewer.navigatorShown());
        QTest::keyClick(&viewer, Qt::Key_0);
        QCOMPARE(viewer.zoomText(), QStringLiteral("Fit"));
        QVERIFY(!viewer.navigatorShown());
    }

    // Closed and opened again (even a new one), it's the size it was.
    void windowSizeRemembered()
    {
        Settings settings;
        ImageViewer::setShared(&settings, nullptr);
        QTemporaryDir dir;
        {
            ImageViewer viewer;
            viewer.show();
            QVERIFY(QTest::qWaitForWindowExposed(&viewer));
            viewer.resize(777, 555);
            QTRY_COMPARE(viewer.size(), QSize(777, 555));
            viewer.close();
        }
        ImageViewer again;
        again.show();
        QVERIFY(QTest::qWaitForWindowExposed(&again));
        QCOMPARE(again.size(), QSize(777, 555));
        ImageViewer::setShared(nullptr, nullptr);
    }

    // The full-screen button: opened full screen (as last left), it goes
    // back to a window, and full screen again; F11 the same.
    void fullScreenButtonToggles()
    {
        Settings settings;
        settings.setViewerFullScreen(true);
        ImageViewer::setShared(&settings, nullptr);
        QTemporaryDir dir;
        ImageViewer viewer;
        viewer.setItems(items(dir, false), 0);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QTRY_VERIFY(viewer.isFullScreen());
        QToolButton *button = nullptr;
        for (QToolButton *b : viewer.findChildren<QToolButton *>())
            if (b->toolTip().startsWith(QStringLiteral("Full screen")))
                button = b;
        QVERIFY(button);
        QTest::mouseClick(button, Qt::LeftButton);
        QTRY_VERIFY(!viewer.isFullScreen());
        // A window again, not one the size of the screen.
        const QRect screen = viewer.screen()->availableGeometry();
        QTRY_VERIFY(viewer.width() < screen.width() && viewer.height() < screen.height());
        QTest::mouseClick(button, Qt::LeftButton);
        QTRY_VERIFY(viewer.isFullScreen());
        QTest::keyClick(&viewer, Qt::Key_F11);
        QTRY_VERIFY(!viewer.isFullScreen());
        // F11 from a window: full screen, and it stays (the check after half a
        // second finds it done).
        QTest::keyClick(&viewer, Qt::Key_F11);
        QTRY_VERIFY(viewer.isFullScreen());
        QTest::qWait(700);
        QVERIFY(viewer.isFullScreen());
        QVERIFY(viewer.isVisible());
        viewer.close();
        ImageViewer::setShared(nullptr, nullptr);
    }

    // An ordinary window to the window manager, not a dialog: mutter-family
    // ones (Cinnamon's) won't take a dialog that's on screen to full screen.
    void isAnOrdinaryWindow()
    {
        ImageViewer viewer;
        QCOMPARE(viewer.windowType(), Qt::Window);
        QVERIFY(viewer.windowFlags() & Qt::WindowMaximizeButtonHint);
        QVERIFY(viewer.windowFlags() & Qt::WindowCloseButtonHint);
    }

    // Organise's viewer: R rejects the photo on view and moves on; on a
    // rejected one it takes the reject back and stays.
    void rRejectsAndMovesOn()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVector<ImageViewer::Item> shown = items(dir, true);
        ImageViewer viewer;
        viewer.setItems(shown, 0);
        // The owner records it and hands the item back, as Organise does.
        QSignalSpy spy(&viewer, &ImageViewer::rejectToggleRequested);
        connect(&viewer, &ImageViewer::rejectToggleRequested, &viewer, [&](int i, bool reject) {
            shown[i].rejected = reject;
            viewer.updateItem(i, shown[i]);
        });

        QTest::keyClick(&viewer, Qt::Key_R);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).toInt(), 0);
        QCOMPARE(spy.at(0).at(1).toBool(), true);
        QVERIFY(shown[0].rejected);
        QCOMPARE(viewer.windowTitle(), QStringLiteral("b"));   // on to the next

        QTest::keyClick(&viewer, Qt::Key_Left);
        QCOMPARE(viewer.windowTitle(), QStringLiteral("a"));
        QTest::keyClick(&viewer, Qt::Key_R);
        QCOMPARE(spy.size(), 2);
        QCOMPARE(spy.at(1).at(1).toBool(), false);
        QVERIFY(!shown[0].rejected);
        QCOMPARE(viewer.windowTitle(), QStringLiteral("a"));   // kept, and stays
    }

    // Elsewhere (the library, Review) R does nothing.
    void rIgnoredWhereRejectingIsntOffered()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ImageViewer viewer;
        viewer.setItems(items(dir, false), 0);
        QSignalSpy spy(&viewer, &ImageViewer::rejectToggleRequested);
        QTest::keyClick(&viewer, Qt::Key_R);
        QCOMPARE(spy.size(), 0);
        QCOMPARE(viewer.windowTitle(), QStringLiteral("a"));
    }

    // Organise's viewer: N asks for the photo on view to be named; elsewhere
    // it does nothing.
    void nNamesWhereOffered()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ImageViewer viewer;
        QVector<ImageViewer::Item> shown = items(dir, true);
        for (ImageViewer::Item &item : shown)
            item.canName = true;
        viewer.setItems(shown, 1);
        QSignalSpy spy(&viewer, &ImageViewer::nameRequested);
        QTest::keyClick(&viewer, Qt::Key_N);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).toInt(), 1);

        viewer.setItems(items(dir, true), 0);
        QTest::keyClick(&viewer, Qt::Key_N);
        QCOMPARE(spy.size(), 1);
    }

    // Shift+drag round part of the photo selects it, as a part of the
    // picture (0..1); Esc clears it first and only then closes.
    void shiftDragSelectsAPart()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("bird.jpg"));
        QImage image(400, 300, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        QVERIFY(image.save(path));
        ImageViewer::Item item;
        item.path = path;
        item.canIdentify = true;

        ImageViewer viewer;
        viewer.resize(900, 700);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        viewer.setItems({item}, 0);
        QWidget *viewport = viewer.findChild<QScrollArea *>()->viewport();
        // Shown 1:1 (it's smaller than the window), in the middle.
        const QPoint corner((viewport->width() - 400) / 2, (viewport->height() - 300) / 2);

        QTest::mousePress(viewport, Qt::LeftButton, Qt::ShiftModifier, corner + QPoint(100, 75));
        QTest::mouseMove(viewport, corner + QPoint(300, 225));
        QTest::mouseRelease(viewport, Qt::LeftButton, Qt::ShiftModifier, corner + QPoint(300, 225));
        QVERIFY(viewer.selection());
        QVERIFY(qAbs(viewer.selection()->x() - 0.25) < 0.01);
        QVERIFY(qAbs(viewer.selection()->y() - 0.25) < 0.01);
        QVERIFY(qAbs(viewer.selection()->width() - 0.5) < 0.01);
        QVERIFY(qAbs(viewer.selection()->height() - 0.5) < 0.01);

        QTest::keyClick(&viewer, Qt::Key_Escape);
        QVERIFY(!viewer.selection());
        QVERIFY(viewer.isVisible());
    }

    // What's sent for a part: just that part, from the full picture.
    void aSelectedPartIsWhatIsSent()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("two.png"));
        QImage image(400, 200, QImage::Format_RGB32);
        image.fill(Qt::red);
        for (int y = 0; y < 200; ++y)
            for (int x = 200; x < 400; ++x)
                image.setPixelColor(x, y, Qt::blue);
        QVERIFY(image.save(path));

        inat::IdentifyRequest whole;
        whole.path = path;
        QImage sent = QImage::fromData(inat::PhotoIdentifier::renderJpeg(whole), "JPG");
        QCOMPARE(sent.size(), QSize(400, 200));

        inat::IdentifyRequest right = whole;
        right.crop = QRectF(0.5, 0, 0.5, 1);
        sent = QImage::fromData(inat::PhotoIdentifier::renderJpeg(right), "JPG");
        QCOMPARE(sent.size(), QSize(200, 200));
        const QColor middle = sent.pixelColor(100, 100);
        QVERIFY(middle.blue() > 200 && middle.red() < 60);
    }
};

QTEST_MAIN(TestImageViewer)
#include "tst_imageviewer.moc"
