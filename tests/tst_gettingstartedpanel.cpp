#include <QtTest>

#include <QDialog>
#include <QFrame>
#include <QTimer>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>

#include "ui/GettingStartedPanel.h"

using pl::GettingStartedPanel;
using pl::GuideState;

class TestGettingStartedPanel : public QObject
{
    Q_OBJECT

private slots:
    void newUserStartsAtAddingPhotos();
    void stepsTickOffInOrder();
    void buttonsWaitForWhatTheyNeed();
    void buttonsAndHelpSayWhichStep();
    void openingAtStartup();
    void picturesAreBundled();
    void basicFeaturesHideTheInatStep();
    void cardsShowWhereThingsStand();
    void pictureEnlargesInTheViewerFrame();

private:
    static QPushButton *button(GettingStartedPanel &p, const QString &text)
    {
        for (auto *b : p.findChildren<QPushButton *>())
            if (b->text() == text)
                return b;
        return nullptr;
    }
};

void TestGettingStartedPanel::newUserStartsAtAddingPhotos()
{
    GettingStartedPanel p;
    p.setState({});
    QCOMPARE(p.nextStep(), int(GettingStartedPanel::Library));
    QVERIFY(p.isExpanded(GettingStartedPanel::Library));
    QVERIFY(!p.isExpanded(GettingStartedPanel::Tree));
    QCOMPARE(p.basicsDone(), 0);
}

void TestGettingStartedPanel::stepsTickOffInOrder()
{
    GettingStartedPanel p;
    GuideState s;
    s.folders = 1;
    s.photos = 1200;
    p.setState(s);
    QVERIFY(p.isDone(GettingStartedPanel::Library));
    QCOMPARE(p.nextStep(), int(GettingStartedPanel::Tree));
    QVERIFY(!p.isExpanded(GettingStartedPanel::Library));   // done: folded away
    QVERIFY(p.isExpanded(GettingStartedPanel::Tree));

    s.trees = 2;
    s.treeNames = {"Orchids of Victoria", "Birds"};
    s.matched = 1100;
    s.toReview = 56;
    p.setState(s);
    QCOMPARE(p.nextStep(), int(GettingStartedPanel::Review));   // matched, but 56 waiting
    QCOMPARE(p.basicsDone(), 3);

    s.toReview = 0;
    s.exploredCoverage = true;
    p.setState(s);
    QCOMPARE(p.basicsDone(), GettingStartedPanel::kBasics);
    QCOMPARE(p.nextStep(), int(GettingStartedPanel::Inat));    // then the extras
    QVERIFY(!p.isExpanded(GettingStartedPanel::Inat));         // offered, not pushed

    s.inatPhotos = 12;
    s.organised = true;
    p.setState(s);
    QCOMPARE(p.nextStep(), -1);
}

void TestGettingStartedPanel::buttonsWaitForWhatTheyNeed()
{
    GettingStartedPanel p;
    p.setState({});
    QVERIFY(button(p, "Add a Folder…")->isEnabled());
    QVERIFY(button(p, "New Reference Tree…")->isEnabled());   // a tree can come first
    QVERIFY(!button(p, "Match Library")->isEnabled());
    QVERIFY(!button(p, "Open Review Unmatched")->isEnabled());

    GuideState s;
    s.folders = 1;
    s.photos = 10;
    s.trees = 1;
    p.setState(s);
    QVERIFY(button(p, "Match Library")->isEnabled());
}

void TestGettingStartedPanel::buttonsAndHelpSayWhichStep()
{
    GettingStartedPanel p;
    GuideState s;
    s.folders = 1;
    s.photos = 10;
    p.setState(s);
    QSignalSpy action(&p, &GettingStartedPanel::actionRequested);
    button(p, "New Reference Tree…")->click();
    button(p, "Import a Tree File…")->click();
    button(p, "Open a Download Folder…")->click();
    QCOMPARE(action.size(), 3);
    QCOMPARE(action.at(0), (QVariantList{int(GettingStartedPanel::Tree), 0}));
    QCOMPARE(action.at(1), (QVariantList{int(GettingStartedPanel::Tree), 1}));
    QCOMPARE(action.at(2), (QVariantList{int(GettingStartedPanel::Organise), 0}));
    QCOMPARE(GettingStartedPanel::helpAnchor(GettingStartedPanel::Explore), QStringLiteral("browse"));
}

void TestGettingStartedPanel::openingAtStartup()
{
    GuideState s;
    QVERIFY(GettingStartedPanel::basicsMissing(s));
    s.folders = 2;
    s.photos = 500;
    QVERIFY(GettingStartedPanel::basicsMissing(s));   // no tree yet
    s.trees = 4;
    QVERIFY(!GettingStartedPanel::basicsMissing(s));
}

void TestGettingStartedPanel::picturesAreBundled()
{
    for (const char *name : {"flow", "library", "tree", "match", "review", "explore", "inat", "organise"}) {
        const QImage image(QStringLiteral(":/guide/%1.png").arg(QLatin1String(name)));
        QVERIFY2(!image.isNull(), name);
        QVERIFY(image.width() >= 1000);   // drawn at twice their size
    }
}

void TestGettingStartedPanel::basicFeaturesHideTheInatStep()
{
    GettingStartedPanel p;
    p.setAdvanced(false);
    GuideState s;
    s.folders = 1;
    s.photos = 10;
    s.trees = 1;
    s.matched = 10;
    s.exploredCoverage = true;
    p.setState(s);
    QCOMPARE(p.basicsDone(), GettingStartedPanel::kBasics);
    QVERIFY(!p.isStepShown(GettingStartedPanel::Inat));
    // The next thing to do skips the hidden iNaturalist step.
    QCOMPARE(p.nextStep(), int(GettingStartedPanel::Organise));
    QPushButton *importTree = button(p, QStringLiteral("Import a Tree File…"));
    QVERIFY(importTree);
    QVERIFY(importTree->isHidden());

    // The line at the top asks for the other mode.
    QSignalSpy asked(&p, &GettingStartedPanel::featureModeRequested);
    QLabel *line = nullptr;
    for (QLabel *l : p.findChildren<QLabel *>())
        if (l->text().contains(QStringLiteral("Show Advanced Features")))
            line = l;
    QVERIFY(line);
    emit line->linkActivated(QStringLiteral("#"));
    QCOMPARE(asked.size(), 1);
    QCOMPARE(asked.first().first().toBool(), true);

    p.setAdvanced(true);
    QVERIFY(p.isStepShown(GettingStartedPanel::Inat));
    QCOMPARE(p.nextStep(), int(GettingStartedPanel::Inat));
    QVERIFY(!importTree->isHidden());
}

// Each card is marked done, next or to do (views.qss styles them by it), its
// badge says the step's number or a tick, and the bar counts the basics.
void TestGettingStartedPanel::cardsShowWhereThingsStand()
{
    GettingStartedPanel p;
    GuideState s;
    s.folders = 1;
    s.photos = 1200;
    p.setState(s);
    const QList<QFrame *> cards = p.findChildren<QFrame *>(QStringLiteral("guideCard"));
    const QList<QLabel *> badges = p.findChildren<QLabel *>(QStringLiteral("guideBadge"));
    QCOMPARE(cards.size(), int(GettingStartedPanel::StepCount));
    QCOMPARE(badges.size(), int(GettingStartedPanel::StepCount));
    QCOMPARE(cards.at(GettingStartedPanel::Library)->property("state").toString(), QStringLiteral("done"));
    QCOMPARE(cards.at(GettingStartedPanel::Tree)->property("state").toString(), QStringLiteral("next"));
    QCOMPARE(cards.at(GettingStartedPanel::Match)->property("state").toString(), QStringLiteral("todo"));
    QCOMPARE(badges.at(GettingStartedPanel::Library)->text(), QStringLiteral("✓"));
    QCOMPARE(badges.at(GettingStartedPanel::Tree)->text(), QStringLiteral("2"));
    QCOMPARE(badges.at(GettingStartedPanel::Organise)->text(), QStringLiteral("•"));
    auto *bar = p.findChild<QProgressBar *>(QStringLiteral("guideProgress"));
    QVERIFY(bar);
    QCOMPARE(bar->maximum(), GettingStartedPanel::kBasics);
    QCOMPARE(bar->value(), 1);

    s.trees = 1;
    s.treeNames = {QStringLiteral("Orchids of Victoria")};
    p.setState(s);
    QCOMPARE(cards.at(GettingStartedPanel::Tree)->property("state").toString(), QStringLiteral("done"));
    QCOMPARE(cards.at(GettingStartedPanel::Match)->property("state").toString(), QStringLiteral("next"));
    QCOMPARE(bar->value(), 2);
}

// A click on the overview picture shows it large, in the viewer's frame,
// fitted to the window; Esc closes it.
void TestGettingStartedPanel::pictureEnlargesInTheViewerFrame()
{
    GettingStartedPanel p;
    auto *picture = p.findChild<QLabel *>(QStringLiteral("guidePicture"));
    QVERIFY(picture);
    QString name, title;
    QSize pixmap;
    bool closedByEsc = false;
    QTimer::singleShot(0, [&] {
        auto *large = p.findChild<QDialog *>(QStringLiteral("guideLarge"));
        if (!large)
            return;
        name = large->objectName();
        title = large->findChild<QLabel *>(QStringLiteral("viewerTitle"))->text();
        auto *image = large->findChild<QLabel *>(QStringLiteral("guideLargeImage"));
        pixmap = image->pixmap().deviceIndependentSize().toSize();
        QVERIFY(pixmap.width() <= image->width() && pixmap.height() <= image->height());
        if (const QString out = qEnvironmentVariable("SHOT_OUT"); !out.isEmpty())
            large->grab().save(out + QStringLiteral("/guidelarge.png"));
        QTest::keyClick(large, Qt::Key_Escape);
        closedByEsc = !large->isVisible();
    });
    QTest::mouseClick(picture, Qt::LeftButton);
    QCOMPARE(name, QStringLiteral("guideLarge"));
    QVERIFY(!title.isEmpty());
    QVERIFY(!pixmap.isEmpty());
    QVERIFY(closedByEsc);
}

QTEST_MAIN(TestGettingStartedPanel)
#include "tst_gettingstartedpanel.moc"
