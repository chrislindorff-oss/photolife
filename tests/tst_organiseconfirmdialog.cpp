// Organise into Folders' dialog: three choices, a preview of what each does
// (an example file name per group), the rejects' REJECT names, and a button
// that says what it'll do.

#include "TestHome.h"

#include "settings/Settings.h"
#include "ui/DialogParts.h"
#include "ui/OrganiseConfirmDialog.h"
#include "ui/RowDelegate.h"

#include <QCheckBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QtTest>

using namespace pl;

class TestOrganiseConfirmDialog : public QObject
{
    Q_OBJECT

private:
    static OrganiseConfirmDialog::Input input()
    {
        OrganiseConfirmDialog::Input in;
        in.folder = QStringLiteral("/photos/Lakeside 2025-10-18");
        in.groups = {{QStringLiteral("Flame Robin"), 12, QStringLiteral("DSC_1234.NEF"),
                      QStringLiteral("Flame Robin - Anakie, Victoria, 2025-10-18.NEF"), true},
                     {QStringLiteral("Scarlet Robin"), 8, QStringLiteral("DSC_1250.NEF"),
                      QStringLiteral("Scarlet Robin - Anakie, Victoria, 2025-10-18.NEF"), false}};
        in.rejects = 41;
        in.rejectExample = QStringLiteral("DSC_1240.NEF");
        in.rejectRenamed = QStringLiteral("REJECT - DSC_1240.NEF");
        in.unnamed = 3;
        in.bestShots = 1;
        in.placesToFind = 2;
        return in;
    }
    template <typename T> static T *named(QWidget *w, const char *name)
    {
        return w->findChild<T *>(QLatin1String(name));
    }
    static QStringList rows(QListWidget *list, int role)
    {
        QStringList out;
        for (int i = 0; i < list->count(); ++i)
            out << (role < 0 ? list->item(i)->text() : list->item(i)->data(role).toString());
        return out;
    }

private slots:
    void initTestCase() { testhome::use(); }
    void init() { QSettings().clear(); }

    void moveKeepsNames()
    {
        Settings settings;
        OrganiseConfirmDialog dialog(input(), settings);
        QCOMPARE(dialog.action(), OrganiseConfirmDialog::Action::Move);   // nothing chosen before
        QVERIFY(named<QLabel>(&dialog, "organiseIntro")->text().contains(QStringLiteral("64 photos")));
        QVERIFY(named<QLabel>(&dialog, "organiseIntro")->text().contains(QStringLiteral("\u201cLakeside 2025-10-18\u201d?")));
        auto *preview = named<QListWidget>(&dialog, "organisePreview");
        QCOMPARE(rows(preview, -1), (QStringList{QStringLiteral("Flame Robin/"), QStringLiteral("Scarlet Robin/"),
                                                 QStringLiteral("Rejects/"), QStringLiteral("Left where they are")}));
        QCOMPARE(preview->item(0)->data(RowDelegate::DetailRole).toString(), QStringLiteral("DSC_1234.NEF, name kept"));
        QCOMPARE(preview->item(0)->data(RowDelegate::CountRole).toString(), QStringLiteral("12 photos"));
        QVERIFY(preview->item(0)->data(RowDelegate::ChipsRole).toStringList().join(' ').contains(QStringLiteral("best shot")));
        QCOMPARE(preview->item(3)->data(RowDelegate::CountRole).toString(), QStringLiteral("3 photos"));
        QCOMPARE(named<QLabel>(&dialog, "organiseSummary")->text(),
                 QStringLiteral("20 photos into 2 folders \u00b7 41 photos into Rejects \u00b7 3 left alone"));
        QCOMPARE(dialog.goText(), QStringLiteral("Move 61 Photos"));
        auto *rejects = named<QCheckBox>(&dialog, "organiseRenameRejects");
        QVERIFY(!rejects->isChecked());   // moving: names kept, unless ticked
        QVERIFY(named<DialogMessage>(&dialog, "organiseNotes")->text().contains(QStringLiteral("best shot")));
        QVERIFY(!named<DialogMessage>(&dialog, "organiseNotes")->text().contains(QStringLiteral("OpenStreetMap")));

        rejects->setChecked(true);
        QCOMPARE(preview->item(2)->data(RowDelegate::DetailRole).toString(),
                 QStringLiteral("DSC_1240.NEF  \u2192  REJECT - DSC_1240.NEF"));
        const auto c = dialog.choice();
        QVERIFY(!c.rename && !c.inPlace && c.renameRejects);
    }

    void moveAndRename()
    {
        Settings settings;
        OrganiseConfirmDialog dialog(input(), settings);
        named<QRadioButton>(&dialog, "organiseMoveRename")->click();
        auto *preview = named<QListWidget>(&dialog, "organisePreview");
        QCOMPARE(preview->item(0)->data(RowDelegate::DetailRole).toString(),
                 QStringLiteral("DSC_1234.NEF  \u2192  Flame Robin - Anakie, Victoria, 2025-10-18.NEF"));
        QCOMPARE(dialog.goText(), QStringLiteral("Move and Rename 61 Photos"));
        QVERIFY(named<DialogMessage>(&dialog, "organiseNotes")->text().contains(QStringLiteral("OpenStreetMap")));
        const auto c = dialog.choice();
        QVERIFY(c.rename && !c.inPlace && !c.renameRejects);
    }

    // Rename only: nothing moves; the rejects are renamed by default, and the
    // box remembers each choice's own setting.
    void renameOnly()
    {
        Settings settings;
        OrganiseConfirmDialog dialog(input(), settings);
        auto *rejects = named<QCheckBox>(&dialog, "organiseRenameRejects");
        named<QRadioButton>(&dialog, "organiseRenameOnly")->click();
        QVERIFY(rejects->isChecked());
        auto *preview = named<QListWidget>(&dialog, "organisePreview");
        QCOMPARE(preview->item(0)->text(), QStringLiteral("Flame Robin"));
        QVERIFY(preview->item(0)->data(RowDelegate::ChipsRole).toStringList().join(' ').contains(QStringLiteral("renamed here")));
        QCOMPARE(preview->item(2)->text(), QStringLiteral("Rejects, staying here"));
        QCOMPARE(dialog.goText(), QStringLiteral("Rename 61 Photos"));   // 20 named + 41 rejects
        rejects->setChecked(false);
        QCOMPARE(dialog.goText(), QStringLiteral("Rename 20 Photos"));
        QVERIFY(preview->item(2)->data(RowDelegate::DetailRole).toString().contains(QStringLiteral("left as it is")));
        named<QRadioButton>(&dialog, "organiseMove")->click();
        QVERIFY(!rejects->isChecked());
        named<QRadioButton>(&dialog, "organiseRenameOnly")->click();
        QVERIFY(!rejects->isChecked());   // as unticked for this choice
        const auto c = dialog.choice();
        QVERIFY(c.rename && c.inPlace && !c.renameRejects);

        // Accepted: remembered for next time.
        dialog.accept();
        QVERIFY(Settings().organiseRenameInPlace());
        QVERIFY(Settings().organiseRenameOnOrganise());
        QVERIFY(!Settings().organiseRenameRejects(true));
        OrganiseConfirmDialog again(input(), settings);
        QCOMPARE(again.action(), OrganiseConfirmDialog::Action::RenameOnly);
    }

    // Only rejects (no names given): no renaming of named photos to offer;
    // with no rejects, no box for them.
    void onlyRejectsOrNone()
    {
        Settings settings;
        auto in = input();
        in.groups.clear();
        OrganiseConfirmDialog rejectsOnly(in, settings);
        QVERIFY(named<QRadioButton>(&rejectsOnly, "organiseMoveRename")->isHidden());
        QCOMPARE(rejectsOnly.goText(), QStringLiteral("Move 41 Photos"));
        named<QRadioButton>(&rejectsOnly, "organiseRenameOnly")->click();
        QCOMPARE(rejectsOnly.goText(), QStringLiteral("Rename 41 Photos"));
        named<QCheckBox>(&rejectsOnly, "organiseRenameRejects")->setChecked(false);
        QVERIFY(!named<QPushButton>(&rejectsOnly, "organiseGo")->isEnabled());   // nothing to do
        QVERIFY(!rejectsOnly.choice().rename);

        in = input();
        in.rejects = 0;
        OrganiseConfirmDialog noRejects(in, settings);
        QVERIFY(named<QCheckBox>(&noRejects, "organiseRenameRejects")->isHidden());
        QCOMPARE(noRejects.goText(), QStringLiteral("Move 20 Photos"));
        QVERIFY(!noRejects.choice().renameRejects);
    }

    // SHOT_OUT=<dir>: the dialog, to look at.
    void picture()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        Settings settings;
        OrganiseConfirmDialog dialog(input(), settings);
        dialog.show();
        const QList<std::pair<OrganiseConfirmDialog::Action, const char *>> shots{
            {OrganiseConfirmDialog::Action::Move, "move"},
            {OrganiseConfirmDialog::Action::MoveRename, "move-rename"},
            {OrganiseConfirmDialog::Action::RenameOnly, "rename-only"}};
        for (const auto &[action, name] : shots) {
            dialog.setAction(action);
            QTest::qWait(50);
            QVERIFY(dialog.grab().save(QStringLiteral("%1/organise-%2.png").arg(out, QLatin1String(name))));
        }
    }
};

QTEST_MAIN(TestOrganiseConfirmDialog)
#include "tst_organiseconfirmdialog.moc"
