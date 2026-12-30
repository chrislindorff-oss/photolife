// R in the library asks first: "Reject 3 photos?", a tick to rename the
// files "REJECT - ..." (with an example), warnings for photos on
// iNaturalist and best shots, and "Don't ask again".

#include "TestHome.h"

#include "settings/Settings.h"
#include "ui/DialogParts.h"
#include "ui/RejectPhotosDialog.h"

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QtTest>

using namespace pl;

class TestRejectPhotosDialog : public QObject
{
    Q_OBJECT

private:
    template <typename T> static T *named(QWidget *w, const char *name)
    {
        return w->findChild<T *>(QLatin1String(name));
    }

private slots:
    void initTestCase() { testhome::use(); }
    void init() { QSettings().clear(); }

    void saysWhatHappens()
    {
        Settings settings;
        RejectPhotosDialog dialog({3, QStringLiteral("DSC_1240.NEF"), 0, 0}, settings);
        QCOMPARE(named<QLabel>(&dialog, "rejectSummary")->text(), QStringLiteral("Reject 3 photos?"));
        QCOMPARE(named<QPushButton>(&dialog, "rejectGo")->text(), QStringLiteral("Reject 3 Photos"));
        QVERIFY(named<QLabel>(&dialog, "rejectIntro")->text().contains(QStringLiteral("Nothing is deleted")));
        // Not renamed unless asked: the example says so.
        auto *rename = named<QCheckBox>(&dialog, "rejectRename");
        QVERIFY(!rename->isChecked());
        QVERIFY(!dialog.renameFiles());
        QCOMPARE(named<QLabel>(&dialog, "rejectExample")->text(), QStringLiteral("The file names stay as they are."));
        rename->setChecked(true);
        QVERIFY(dialog.renameFiles());
        QCOMPARE(named<QLabel>(&dialog, "rejectExample")->text(),
                 QStringLiteral("DSC_1240.NEF  \u2192  REJECT - DSC_1240.NEF"));
        QVERIFY(named<DialogMessage>(&dialog, "rejectWarnings")->text().isEmpty());

        RejectPhotosDialog one({1, QStringLiteral("DSC_1.JPG"), 0, 0}, settings);
        QCOMPARE(named<QLabel>(&one, "rejectSummary")->text(), QStringLiteral("Reject this photo?"));
        QCOMPARE(named<QPushButton>(&one, "rejectGo")->text(), QStringLiteral("Reject Photo"));
    }

    void warnsAboutINatAndBestShots()
    {
        Settings settings;
        RejectPhotosDialog dialog({5, QStringLiteral("DSC_1.JPG"), 2, 1}, settings);
        auto *warn = named<DialogMessage>(&dialog, "rejectWarnings");
        QCOMPARE(warn->tone(), QStringLiteral("warn"));
        QVERIFY(warn->text().contains(QStringLiteral("2 of them are on iNaturalist.")));
        QVERIFY(warn->text().contains(QStringLiteral("1 of them is a best shot.")));
        RejectPhotosDialog one({1, QStringLiteral("DSC_1.JPG"), 1, 1}, settings);
        QVERIFY(named<DialogMessage>(&one, "rejectWarnings")->text().contains(QStringLiteral("It\u2019s on iNaturalist.")));
    }

    void remembersTheTickAndDontAsk()
    {
        Settings settings;
        QVERIFY(settings.rejectAsk());
        QVERIFY(!settings.rejectRename());
        {
            RejectPhotosDialog dialog({2, QString(), 0, 0}, settings);
            named<QCheckBox>(&dialog, "rejectRename")->setChecked(true);
            dialog.accept();
        }
        QVERIFY(settings.rejectRename());   // the next time's default
        QVERIFY(settings.rejectAsk());
        {
            RejectPhotosDialog dialog({2, QString(), 0, 0}, settings);
            QVERIFY(named<QCheckBox>(&dialog, "rejectRename")->isChecked());
            // Cancelled: nothing remembered.
            named<QCheckBox>(&dialog, "rejectRename")->setChecked(false);
            named<QCheckBox>(&dialog, "rejectDontAsk")->setChecked(true);
            dialog.reject();
        }
        QVERIFY(settings.rejectRename());
        QVERIFY(settings.rejectAsk());
        {
            RejectPhotosDialog dialog({2, QString(), 0, 0}, settings);
            named<QCheckBox>(&dialog, "rejectDontAsk")->setChecked(true);
            dialog.accept();
        }
        QVERIFY(!settings.rejectAsk());
    }

    void picture()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        Settings settings;
        RejectPhotosDialog dialog({3, QStringLiteral("DSC_1240.NEF"), 1, 1}, settings);
        named<QCheckBox>(&dialog, "rejectRename")->setChecked(true);
        dialog.show();
        QTest::qWait(50);
        QVERIFY(dialog.grab().save(QStringLiteral("%1/reject-photos.png").arg(out)));
    }
};

QTEST_MAIN(TestRejectPhotosDialog)
#include "tst_rejectphotosdialog.moc"
