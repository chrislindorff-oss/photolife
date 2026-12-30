#include "ui/CompareViewer.h"

#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

using namespace pl;

class TestCompareViewer : public QObject
{
    Q_OBJECT

private:
    static QVector<ImageViewer::Item> items(const QTemporaryDir &dir)
    {
        QVector<ImageViewer::Item> out;
        const QList<Qt::GlobalColor> colours{Qt::darkGreen, Qt::darkBlue, Qt::darkRed};
        for (int i = 0; i < 3; ++i) {
            const QString path = dir.filePath(QStringLiteral("p%1.jpg").arg(i));
            QImage image(600, 400, QImage::Format_RGB32);
            image.fill(colours.at(i));
            image.save(path);
            ImageViewer::Item item;
            item.path = path;
            item.title = QStringLiteral("DSC_000%1").arg(i + 1);
            item.canReject = true;
            item.canName = true;
            out << item;
        }
        return out;
    }

    static QToolButton *button(QWidget *in, const QString &text)
    {
        for (QToolButton *b : in->findChildren<QToolButton *>())
            if (b->text() == text)
                return b;
        return nullptr;
    }

private slots:
    // The photo last under the pointer is the outlined one the buttons act on.
    void outlineFollowsThePointer()
    {
        QTemporaryDir dir;
        const QVector<ImageViewer::Item> list = items(dir);
        CompareViewer viewer(list, {10, 11, 12});
        viewer.setAttribute(Qt::WA_DeleteOnClose, false);
        viewer.resize(1200, 600);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QCOMPARE(viewer.activeIndex(), 0);

        // Into the third photo.
        QList<QWidget *> panes;
        for (QWidget *w : viewer.findChildren<QWidget *>())
            if (QByteArray(w->metaObject()->className()) == "QWidget" && w->minimumWidth() == 200)
                panes << w;
        QCOMPARE(panes.size(), 3);
        QEnterEvent enter(QPointF(10, 10), QPointF(10, 10), panes.at(2)->mapToGlobal(QPointF(10, 10)));
        QCoreApplication::sendEvent(panes.at(2), &enter);
        QCOMPARE(viewer.activeIndex(), 2);

        QSignalSpy rejected(&viewer, &CompareViewer::rejectToggleRequested);
        QToolButton *reject = button(&viewer, QStringLiteral("Reject"));
        QVERIFY(reject);
        reject->click();
        QCOMPARE(rejected.size(), 1);
        QCOMPARE(rejected.at(0).at(0).toInt(), 12);   // the owner's own index
        QCOMPARE(rejected.at(0).at(1).toBool(), true);
    }

    // Its caption shows its marks once the owner has acted.
    void captionShowsTheMarks()
    {
        QTemporaryDir dir;
        QVector<ImageViewer::Item> list = items(dir);
        CompareViewer viewer(list, {0, 1, 2});
        viewer.setAttribute(Qt::WA_DeleteOnClose, false);
        QVERIFY(viewer.captionText(1).contains(QStringLiteral("DSC_0002")));
        QVERIFY(!viewer.captionText(1).contains(QStringLiteral("Rejected")));
        list[1].rejected = true;
        list[1].bestShot = true;
        viewer.updateItem(1, list[1], QStringLiteral("sharpest of the burst"));
        QVERIFY(viewer.captionText(1).contains(QStringLiteral("Rejected")));
        QVERIFY(viewer.captionText(1).contains(QStringLiteral("Best shot")));
        QVERIFY(viewer.captionText(1).contains(QStringLiteral("sharpest of the burst")));
    }

    // An ordinary window, so the window manager lets F11 take it full screen.
    void isAnOrdinaryWindow()
    {
        QTemporaryDir dir;
        CompareViewer viewer(items(dir), {0, 1});
        viewer.setAttribute(Qt::WA_DeleteOnClose, false);
        QCOMPARE(viewer.windowType(), Qt::Window);
    }

    // The zoom shows in the top bar.
    void zoomText()
    {
        QTemporaryDir dir;
        CompareViewer viewer(items(dir), {0, 1, 2});
        viewer.setAttribute(Qt::WA_DeleteOnClose, false);
        viewer.resize(1200, 600);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QVERIFY(button(&viewer, QStringLiteral("Fit")));
        viewer.setView(false, 1.0, {0.5, 0.5});
        QVERIFY(button(&viewer, QStringLiteral("100%")));
    }
};

QTEST_MAIN(TestCompareViewer)
#include "tst_compareviewer.moc"
