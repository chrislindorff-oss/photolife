// The panel beside an iNaturalist tool's list: empty text, the tab's names
// and rows, its photos (none here: no caches), and its buttons and keys.

#include "ui/InatObservationPanel.h"

#include <QPushButton>
#include <QtTest>

using namespace pl;

class TestInatObservationPanel : public QObject
{
    Q_OBJECT

private slots:
    void emptyThenAnObservation()
    {
        InatObservationPanel panel(nullptr, nullptr);
        panel.clear(QStringLiteral("Select an observation"));
        QVERIFY(panel.isEmptyShown());
        QCOMPARE(panel.photoCount(), 0);

        panel.setHeader(QStringLiteral("Sunshine Diuris"), QStringLiteral("<i>Diuris fragrantissima</i>"),
                        {{PhotoPanel::Tone::Ok, QStringLiteral("Research grade")}});
        panel.setRows({{QStringLiteral("Seen"), QStringLiteral("1 Sep 2024"), {}}});
        panel.setPhotos({{QStringLiteral("https://example.invalid/a.jpg"), {}, {}},
                         {QStringLiteral("https://example.invalid/b.jpg"), {}, {}}});
        QVERIFY(!panel.isEmptyShown());
        QCOMPARE(panel.photoCount(), 2);
        QCOMPARE(panel.title(), QStringLiteral("Sunshine Diuris"));
        QVERIFY(panel.badgesText().contains(QStringLiteral("Research grade")));

        panel.clear(QStringLiteral("Select an observation"));
        QCOMPARE(panel.photoCount(), 0);
        QVERIFY(panel.isEmptyShown());
    }

    void buttonsLeaveTheKeyboardAlone()
    {
        InatObservationPanel panel(nullptr, nullptr);
        auto *a = new QPushButton(QStringLiteral("Download Selected…"));
        auto *b = new QPushButton(QStringLiteral("Open"));
        auto *c = new QPushButton(QStringLiteral("Select All"));
        panel.addActions({{a}, {b, c}}, {{{QStringLiteral("D"), QStringLiteral("download")}}}, {});
        for (QPushButton *button : {a, b, c}) {
            QCOMPARE(button->focusPolicy(), Qt::NoFocus);
            QVERIFY(panel.isAncestorOf(button));
        }
        QVERIFY(panel.findChild<KeyChips *>());
    }
};

QTEST_MAIN(TestInatObservationPanel)
#include "tst_inatobservationpanel.moc"
