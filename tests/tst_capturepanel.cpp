// The photo grids' panel: one photo's details, a summary of several, and
// buttons that say what they'd do for the selection.

#include "model/CaptureListModel.h"
#include "ui/CapturePanel.h"

#include <QPushButton>
#include <QSignalSpy>
#include <QStandardItemModel>
#include <QtTest>

using namespace pl;
using model::CaptureListModel;

class TestCapturePanel : public QObject
{
    Q_OBJECT

private:
    static void addPhoto(QStandardItemModel &m, const QString &name, const QString &species, bool best,
                         bool gps, const QString &taken, const QString &status = QStringLiteral("confirmed"),
                         const QString &folder = QStringLiteral("/photos/2026-12-20"))
    {
        auto *item = new QStandardItem(name);
        item->setData(name, CaptureListModel::DisplayNameRole);
        item->setData(species, CaptureListModel::MatchedNameRole);
        item->setData(species.isEmpty() ? QString() : QStringLiteral("Scarlet Robin"),
                      CaptureListModel::MatchedCommonNameRole);
        item->setData(best, CaptureListModel::IsBestShotRole);
        item->setData(gps, CaptureListModel::HasGpsRole);
        item->setData(-37.75, CaptureListModel::LatitudeRole);
        item->setData(144.4, CaptureListModel::LongitudeRole);
        item->setData(gps ? QStringLiteral("Anglesea, Victoria") : QString(), CaptureListModel::LocalityRole);
        item->setData(taken, CaptureListModel::CapturedOnRole);
        item->setData(QStringLiteral("exif"), CaptureListModel::DateSourceRole);
        item->setData(status, CaptureListModel::MatchStatusRole);
        item->setData(folder, CaptureListModel::FolderPathRole);
        item->setData(QStringLiteral("/photos/%1.jpg").arg(name), CaptureListModel::PreviewPathRole);
        m.appendRow(item);
    }

private slots:
    void initTestCase()
    {
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
    }

    void onePhoto()
    {
        QStandardItemModel m;
        addPhoto(m, QStringLiteral("DSC_4104"), QStringLiteral("Petroica boodang"), true, true,
                 QStringLiteral("2026-12-20T07:42:28"));
        CapturePanel panel;
        panel.show();
        QVERIFY(panel.isEmptyShown());
        panel.setSelection({m.index(0, 0)}, m.index(0, 0));
        QVERIFY(!panel.isEmptyShown());
        QCOMPARE(panel.title(), QStringLiteral("DSC_4104"));
        QVERIFY(panel.badgesText().contains(QStringLiteral("Best shot")));
        QVERIFY(panel.badgesText().contains(QStringLiteral("Confirmed")));
        const QList<PhotoPanel::Row> rows = panel.rows();
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows.at(0).heading, QStringLiteral("Taken"));
        QVERIFY(rows.at(1).html.contains(QStringLiteral("Anglesea")));
        QCOMPARE(rows.at(2).tooltip, QDir::toNativeSeparators(QStringLiteral("/photos/2026-12-20")));
        // Starred already: the button takes the star off.
        QVERIFY(!panel.bestShotAdds());
        QCOMPARE(panel.button(CapturePanel::Action::BestShot)->text(), QStringLiteral("Remove Best Shot"));

        // Waiting in Review, no location.
        addPhoto(m, QStringLiteral("DSC_4105"), QString(), false, false, QString(), QStringLiteral("pending"));
        panel.setSelection({m.index(1, 0)}, m.index(1, 0));
        QVERIFY(panel.badgesText().contains(QStringLiteral("Waiting in Review")));
        QVERIFY(panel.rows().at(1).html.contains(QStringLiteral("No location")));
        // Unidentified: nothing to star, and no date to match by.
        QVERIFY(!panel.button(CapturePanel::Action::BestShot)->isEnabled());
        QVERIFY(!panel.button(CapturePanel::Action::MatchInat)->isEnabled());
    }

    void severalPhotos()
    {
        QStandardItemModel m;
        addPhoto(m, QStringLiteral("A"), QStringLiteral("Petroica boodang"), true, true,
                 QStringLiteral("2026-12-20T07:00:00"));
        addPhoto(m, QStringLiteral("B"), QStringLiteral("Malurus cyaneus"), false, false,
                 QStringLiteral("2026-12-22T07:00:00"));
        addPhoto(m, QStringLiteral("C"), QStringLiteral("Petroica boodang"), false, true,
                 QStringLiteral("2026-12-21T07:00:00"), QStringLiteral("auto"), QStringLiteral("/photos/other"));
        CapturePanel panel;
        panel.setSelection({m.index(0, 0), m.index(1, 0), m.index(2, 0)}, m.index(2, 0));
        QCOMPARE(panel.title(), QStringLiteral("3 photos selected"));
        QVERIFY(panel.badgesText().contains(QStringLiteral("1 best shot")));
        QVERIFY(panel.badgesText().contains(QStringLiteral("1 without a location")));
        const QList<PhotoPanel::Row> rows = panel.rows();
        QVERIFY(rows.at(0).html.contains(QStringLiteral("Petroica boodang")));
        QVERIFY(rows.at(0).html.contains(QStringLiteral("Malurus cyaneus")));
        QCOMPARE(rows.at(1).html, QStringLiteral("2 of 3 have a location"));
        QCOMPARE(rows.at(2).html, QStringLiteral("2 folders"));
        // Two identified ones not starred: the button adds.
        QVERIFY(panel.bestShotAdds());
        QCOMPARE(panel.button(CapturePanel::Action::BestShot)->text(), QStringLiteral("Add Best Shot"));

        QSignalSpy asked(&panel, &CapturePanel::actionRequested);
        panel.button(CapturePanel::Action::SetLocation)->click();
        QCOMPARE(asked.count(), 1);
        QCOMPARE(asked.at(0).at(0).value<CapturePanel::Action>(), CapturePanel::Action::SetLocation);

        // Gone in a reload: back to nothing.
        m.clear();
        panel.setSelection({}, {});
        QVERIFY(panel.isEmptyShown());
    }

    void basicHidesTheInatActions()
    {
        CapturePanel panel;
        panel.show();
        QVERIFY(panel.button(CapturePanel::Action::MatchInat)->isVisibleTo(&panel));
        panel.setAdvanced(false);
        QVERIFY(!panel.button(CapturePanel::Action::MatchInat)->isVisibleTo(&panel));
        QVERIFY(!panel.button(CapturePanel::Action::Upload)->isVisibleTo(&panel));
        QVERIFY(panel.button(CapturePanel::Action::SetLocation)->isVisibleTo(&panel));
    }

    // A photo whose file is gone: said so, with where it was, and the ways to
    // find it or let it go; those buttons show only then.
    void missingFile()
    {
        QStandardItemModel m;
        addPhoto(m, QStringLiteral("DSC_3388"), QString(), false, false, QString());
        addPhoto(m, QStringLiteral("DSC_3389"), QString(), false, false, QString());
        addPhoto(m, QStringLiteral("DSC_3390"), QString(), false, false, QString());
        m.item(0)->setData(true, CaptureListModel::FileMissingRole);
        m.item(1)->setData(true, CaptureListModel::FileMissingRole);
        CapturePanel panel;
        panel.show();
        auto *look = panel.button(CapturePanel::Action::LookForIt);
        auto *remove = panel.button(CapturePanel::Action::RemoveMissing);

        panel.setSelection({m.index(2, 0)}, m.index(2, 0));
        QVERIFY(!look->isVisibleTo(&panel));
        QVERIFY(!remove->isVisibleTo(&panel));
        QVERIFY(!panel.badgesText().contains(QStringLiteral("File not found")));

        panel.setSelection({m.index(0, 0)}, m.index(0, 0));
        QVERIFY(panel.badgesText().contains(QStringLiteral("File not found")));
        QCOMPARE(panel.rows().at(0).heading, QStringLiteral("File not found"));
        QCOMPARE(panel.rows().at(0).tooltip, QDir::toNativeSeparators(QStringLiteral("/photos/DSC_3388.jpg")));
        QVERIFY(look->isVisibleTo(&panel));
        QCOMPARE(look->text(), QStringLiteral("Look for It\u2026"));
        QCOMPARE(remove->text(), QStringLiteral("Remove from PhotoLife\u2026"));
        QCOMPARE(remove->property("risk").toString(), QStringLiteral("danger"));
        QSignalSpy spy(&panel, &CapturePanel::actionRequested);
        look->click();
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).value<CapturePanel::Action>(), CapturePanel::Action::LookForIt);

        panel.setSelection({m.index(0, 0), m.index(1, 0), m.index(2, 0)}, m.index(0, 0));
        QVERIFY(panel.badgesText().contains(QStringLiteral("2 file(s) not found")));
        QCOMPARE(look->text(), QStringLiteral("Look for Them\u2026"));
        QCOMPARE(remove->text(), QStringLiteral("Remove 2 from PhotoLife\u2026"));
    }
};

QTEST_MAIN(TestCapturePanel)
#include "tst_capturepanel.moc"
