// Organise New Photos' stage strip, key chips and Keys list. SHOT_OUT=<dir>
// also saves a picture of the strip in light and dark.

#include "organise/OrganiseSession.h"
#include "settings/Appearance.h"
#include "ui/OrganiseStepper.h"
#include "ui/ThemeManager.h"

#include <QApplication>
#include <QLabel>
#include <QSignalSpy>
#include <QVBoxLayout>
#include <QtTest>

using namespace pl;
using organise::Stage;

class TestOrganiseStepper : public QObject
{
    Q_OBJECT

private:
    static organise::StageReport report()
    {
        organise::StageReport r;
        r.stages[0] = {true, QStringLiteral("340 photo(s)")};
        r.stages[1] = {false, QStringLiteral("212 named · 41 reject(s) · 3 unnamed")};
        r.stages[2] = {false, QStringLiteral("18 without a location")};
        r.stages[3] = {false, QStringLiteral("Ready: 14 taxa, 41 reject(s)")};
        r.stages[4] = {false, QStringLiteral("Waiting to join the library")};
        r.firstUnfinished = Stage::NameCull;
        return r;
    }

private slots:
    void initTestCase()
    {
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
    }

    void clickingAStageChoosesItAlone()
    {
        OrganiseStepper strip;
        strip.resize(900, strip.sizeHint().height());
        strip.show();
        QSignalSpy chosen(&strip, &OrganiseStepper::stageChosen);
        QCOMPARE(strip.stage(), Stage::BringIn);
        QTest::mouseClick(strip.buttonFor(Stage::Locate), Qt::LeftButton);
        QCOMPARE(chosen.size(), 1);
        QCOMPARE(chosen.first().first().value<Stage>(), Stage::Locate);
        QCOMPARE(strip.stage(), Stage::Locate);
        for (int s = 0; s < organise::kStageCount; ++s)
            QCOMPARE(strip.buttonFor(Stage(s))->isChecked(), s == int(Stage::Locate));
        // Chosen in code: shown, but not announced.
        strip.setStage(Stage::Organise);
        QCOMPARE(chosen.size(), 1);
        QVERIFY(strip.buttonFor(Stage::Organise)->isChecked());
        QVERIFY(!strip.buttonFor(Stage::Locate)->isChecked());
        // The stages never take the keys from the photos.
        QCOMPARE(strip.buttonFor(Stage::NameCull)->focusPolicy(), Qt::NoFocus);
    }

    void reportShowsDoneAndSummaries()
    {
        OrganiseStepper strip;
        strip.setReport(report());
        QVERIFY(strip.buttonFor(Stage::BringIn)->isDone());
        QVERIFY(!strip.buttonFor(Stage::NameCull)->isDone());
        QCOMPARE(strip.buttonFor(Stage::Organise)->summary(), QStringLiteral("Ready: 14 taxa, 41 reject(s)"));
        QVERIFY(strip.buttonFor(Stage::BringIn)->accessibleDescription().startsWith(QStringLiteral("Done.")));
        QCOMPARE(strip.buttonFor(Stage::NameCull)->text(), QStringLiteral("Name & cull"));
    }

    void keyChipsFollowTheStage()
    {
        const QList<KeyHint> naming = keysFor(Stage::NameCull, true);
        QCOMPARE(naming.first().key, QStringLiteral("N"));
        QVERIFY(std::any_of(naming.cbegin(), naming.cend(), [](const KeyHint &k) { return k.key == "I"; }));
        // Identify needs Advanced features.
        const QList<KeyHint> basic = keysFor(Stage::NameCull, false);
        QVERIFY(std::none_of(basic.cbegin(), basic.cend(), [](const KeyHint &k) { return k.key == "I"; }));
        QCOMPARE(keysFor(Stage::Locate, true).first().key, QStringLiteral("G"));
        QCOMPARE(keysFor(Stage::Organise, true).first().key, QStringLiteral("V"));

        KeyChips chips;
        chips.setKeys(keysFor(Stage::Locate, true));
        QList<QLabel *> caps;
        for (QLabel *l : chips.findChildren<QLabel *>()) {
            if (l->property("keycap").toBool())
                caps << l;
        }
        QCOMPARE(caps.size(), 3);
        chips.setKeys(keysFor(Stage::NameCull, false));
        QCoreApplication::processEvents();   // the old chips are deleted, not hidden
        int now = 0;
        for (QLabel *l : chips.findChildren<QLabel *>())
            now += l->property("keycap").toBool() ? 1 : 0;
        QCOMPARE(now, int(keysFor(Stage::NameCull, false).size()));
    }

    void keysListHasEveryKey()
    {
        const QList<KeyHint> all = OrganiseKeysDialog::allKeys(true);
        QStringList keys;
        for (const KeyHint &k : all)
            keys << k.key;
        for (const char *k : {"E", "R", "B", "U", "T", "C", "G", "I", "F11", "?"})
            QVERIFY2(keys.contains(QString::fromLatin1(k)), k);
        QStringList basic;
        for (const KeyHint &k : OrganiseKeysDialog::allKeys(false))
            basic << k.key;
        QVERIFY(!basic.contains(QStringLiteral("I")));

        OrganiseKeysDialog dialog(true);
        QVERIFY(!dialog.isModal());
        QVERIFY(dialog.testAttribute(Qt::WA_ShowWithoutActivating));
    }

    void gallery()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        for (const ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
            AppearancePrefs p;
            p.themeMode = mode;
            ThemeManager::instance().apply(*qApp, p);
            QWidget w;
            auto *layout = new QVBoxLayout(&w);
            auto *strip = new OrganiseStepper(&w);
            strip->setReport(report());
            strip->setStage(Stage::NameCull);
            auto *chips = new KeyChips(&w);
            chips->setKeys(keysFor(Stage::NameCull, true));
            layout->addWidget(strip);
            layout->addWidget(chips);
            w.resize(1100, w.sizeHint().height());
            w.show();
            QCoreApplication::processEvents();
            QDir().mkpath(out);
            QVERIFY(w.grab().save(out + (mode == ThemeMode::Dark ? "/stepper-dark.png" : "/stepper-light.png")));
            OrganiseKeysDialog keys(true);
            keys.show();
            QCoreApplication::processEvents();
            QVERIFY(keys.grab().save(out + (mode == ThemeMode::Dark ? "/keys-dark.png" : "/keys-light.png")));
        }
    }
};

QTEST_MAIN(TestOrganiseStepper)
#include "tst_organisestepper.moc"
