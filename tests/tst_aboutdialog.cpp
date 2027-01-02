// About PhotoLife: the version, the people and the services credited, with
// links that open.

#include "pl/Version.h"
#include "ui/AboutDialog.h"

#include <QLabel>
#include <QtTest>

using namespace pl;

class TestAboutDialog : public QObject
{
    Q_OBJECT

private slots:
    void creditsPeopleAndServices()
    {
        AboutDialog dialog;
        auto text = [&dialog](const char *name) {
            auto *label = dialog.findChild<QLabel *>(QString::fromLatin1(name));
            return label ? label->text() : QString();
        };
        QVERIFY(text("aboutName").contains(QString::fromLatin1(kAppVersion)));
        QVERIFY(text("aboutPeople").contains(QStringLiteral("Chris Lindorff</b>, developer")));
        QVERIFY(text("aboutPeople").contains(QStringLiteral("Campbell van Praagh</b>, testing and support")));
        for (const char *link : {"https://www.inaturalist.org", "https://ebird.org",
                                 "https://www.openstreetmap.org/copyright", "https://www.esri.com"})
            QVERIFY2(text("aboutThanks").contains(QString::fromLatin1(link)), link);
        // Every label with a link opens it.
        for (const QLabel *label : dialog.findChildren<QLabel *>())
            if (label->text().contains(QLatin1String("<a href")))
                QVERIFY2(label->openExternalLinks(), qPrintable(label->text()));
    }

    void escCloses()
    {
        AboutDialog dialog;
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QTest::keyClick(&dialog, Qt::Key_Escape);
        QVERIFY(!dialog.isVisible());
    }
};

QTEST_MAIN(TestAboutDialog)
#include "tst_aboutdialog.moc"
