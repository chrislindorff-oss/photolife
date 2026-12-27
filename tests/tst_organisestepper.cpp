// Organise New Photos' stage strip, key chips and Keys list. SHOT_OUT=<dir>
// also saves a picture of the strip in light and dark.

#include "organise/OrganiseSession.h"
#include "settings/Appearance.h"
#include "ui/OrganiseInspector.h"
#include "ui/OrganiseStepper.h"
#include "ui/ThemeManager.h"

#include <QApplication>
#include <QLabel>
#include <QPushButton>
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
        const auto keysOf = [](bool advanced) {
            QStringList keys;
            for (const KeySection &section : organiseKeySections(advanced))
                for (const KeyHint &k : section.keys)
                    keys << k.key;
            return keys;
        };
        const QStringList keys = keysOf(true);
        for (const char *k : {"E", "R", "B", "U", "T", "C", "G", "I", "?"})
            QVERIFY2(keys.contains(QString::fromLatin1(k)), k);
        QVERIFY(!keysOf(false).contains(QStringLiteral("I")));

        KeysDialog dialog(organiseKeySections(true));
        QVERIFY(!dialog.isModal());
        QVERIFY(dialog.testAttribute(Qt::WA_ShowWithoutActivating));
    }

    void inspectorFollowsThePhoto()
    {
        using Action = OrganiseInspector::Action;
        OrganiseInspector inspector;
        inspector.show();
        // Nothing selected: nothing to do.
        QVERIFY(!inspector.button(Action::Name)->isEnabled());

        InspectorPhoto p;
        p.valid = true;
        p.fileName = QStringLiteral("DSC_4104");
        p.kinds = QStringLiteral("NEF+JPG");
        p.taken = QDateTime(QDate(2026, 12, 20), QTime(7, 42));
        inspector.setPhoto(p);
        QVERIFY(inspector.button(Action::Name)->isEnabled());
        QCOMPARE(inspector.button(Action::Name)->text(), QStringLiteral("Name…"));
        QCOMPARE(inspector.button(Action::Reject)->text(), QStringLiteral("Reject"));
        // Not named: nothing to be unsure of, or end, or note.
        QVERIFY(!inspector.button(Action::NotSure)->isEnabled());
        QVERIFY(!inspector.button(Action::EndOfRun)->isEnabled());
        QVERIFY(!inspector.button(Action::Notes)->isEnabled());

        p.runName = QStringLiteral("Scarlet Robin");
        p.namedHere = true;
        p.rejected = true;
        p.best = false;
        p.unsure = true;
        inspector.setPhoto(p);
        QCOMPARE(inspector.button(Action::Name)->text(), QStringLiteral("Rename…"));
        QCOMPARE(inspector.button(Action::Reject)->text(), QStringLiteral("Keep"));
        QCOMPARE(inspector.button(Action::NotSure)->text(), QStringLiteral("Sure Now"));
        QVERIFY(inspector.button(Action::Notes)->isEnabled());

        // Identify only with Advanced features.
        QVERIFY(inspector.button(Action::Identify)->isVisible());
        inspector.setAdvanced(false);
        QVERIFY(!inspector.button(Action::Identify)->isVisible());

        // Its buttons leave the keys with the photos, and ask for their action.
        QSignalSpy asked(&inspector, &OrganiseInspector::actionRequested);
        for (QPushButton *b : inspector.findChildren<QPushButton *>())
            QCOMPARE(b->focusPolicy(), Qt::NoFocus);
        inspector.button(Action::Best)->click();
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().first().value<Action>(), Action::Best);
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
            auto *inspector = new OrganiseInspector(&w);
            InspectorPhoto photo;
            photo.valid = true;
            photo.fileName = QStringLiteral("DSC_4104");
            photo.kinds = QStringLiteral("NEF+JPG");
            photo.taken = QDateTime(QDate(2026, 12, 20), QTime(7, 42));
            photo.runName = QStringLiteral("Scarlet Robin");
            photo.namedHere = true;
            photo.best = true;
            photo.inBurst = true;
            photo.sharpest = true;
            photo.notes = QStringLiteral("Male · Adult");
            photo.place = QStringLiteral("Anakie, Victoria");
            photo.latitude = -37.9;
            photo.longitude = 144.25;
            inspector->setPhoto(photo);
            layout->addWidget(inspector, 0, Qt::AlignRight);
            w.resize(1100, w.sizeHint().height());
            w.show();
            QCoreApplication::processEvents();
            QDir().mkpath(out);
            QVERIFY(w.grab().save(out + (mode == ThemeMode::Dark ? "/stepper-dark.png" : "/stepper-light.png")));
            KeysDialog keys(organiseKeySections(true));
            keys.show();
            QCoreApplication::processEvents();
            QVERIFY(keys.grab().save(out + (mode == ThemeMode::Dark ? "/keys-dark.png" : "/keys-light.png")));
        }
    }
};

QTEST_MAIN(TestOrganiseStepper)
#include "tst_organisestepper.moc"
