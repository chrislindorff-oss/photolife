// The photo panel shared by Organise and Review: its header, marks, rows,
// sections, empty state and width.

#include "settings/Appearance.h"
#include "ui/PhotoPanel.h"
#include "ui/ThemeManager.h"

#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QtTest>

using namespace pl;

class TestPhotoPanel : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
    }

    void emptyThenAPhoto()
    {
        PhotoPanel panel;
        panel.show();
        QVERIFY(panel.isEmptyShown());
        panel.showEmpty(QStringLiteral("Nothing here"));
        QVERIFY(panel.findChildren<QLabel *>().first()->text() == QStringLiteral("Nothing here"));

        panel.setHeader(QStringLiteral("DSC_4104"), QStringLiteral("JPG · 20/12/26"),
                        {{PhotoPanel::Tone::Error, QStringLiteral("Reject")},
                         {PhotoPanel::Tone::Gold, QStringLiteral("Best shot")}});
        QVERIFY(!panel.isEmptyShown());
        QCOMPARE(panel.title(), QStringLiteral("DSC_4104"));
        QCOMPARE(panel.badgesText(), QStringLiteral("Reject, Best shot"));

        panel.showEmpty();
        QVERIFY(panel.isEmptyShown());
    }

    void rowsShowAndAreReused()
    {
        PhotoPanel panel;
        panel.setHeader(QStringLiteral("DSC_1"), {});
        panel.setRows({{QStringLiteral("Name"), QStringLiteral("<b>Scarlet Robin</b>")},
                       {QStringLiteral("Where"), PhotoPanel::muted(QStringLiteral("No location")), QStringLiteral("tip")}});
        const auto texts = [&panel] {
            QStringList out;
            for (QLabel *l : panel.findChildren<QLabel *>())
                out << l->text();
            return out;
        };
        QVERIFY(texts().contains(QStringLiteral("Name")));
        QVERIFY(texts().contains(QStringLiteral("<b>Scarlet Robin</b>")));
        const int labels = int(panel.findChildren<QLabel *>().size());
        panel.setRows({{QStringLiteral("Name"), QStringLiteral("Grey Fantail")},
                       {QStringLiteral("Where"), QStringLiteral("Anakie")}});
        QCoreApplication::processEvents();
        QCOMPARE(int(panel.findChildren<QLabel *>().size()), labels);   // reused
        QVERIFY(texts().contains(QStringLiteral("Grey Fantail")));
        QCOMPARE(panel.rows().size(), 2);
        // The muted helper escapes its text.
        QVERIFY(PhotoPanel::muted(QStringLiteral("a<b")).contains(QStringLiteral("a&lt;b")));
    }

    void sectionsGoBelow()
    {
        PhotoPanel panel;
        auto *button = new QPushButton(QStringLiteral("Confirm"));
        panel.addSection(button, QStringLiteral("Decide"));
        QCOMPARE(button->parentWidget(), &panel);
        bool headed = false;
        for (QLabel *l : panel.findChildren<QLabel *>())
            headed = headed || (l->text() == QStringLiteral("Decide") && l->property("inspectorHeading").toBool());
        QVERIFY(headed);
    }

    void widthFollowsTheTextSize()
    {
        PhotoPanel panel;
        panel.setWidthChars(44);
        const int normal = panel.width();
        AppearancePrefs p;
        p.themeMode = ThemeMode::Light;
        p.fontScale = 1.25;
        ThemeManager::instance().apply(*qApp, p);
        QCoreApplication::processEvents();
        QVERIFY2(panel.width() > normal, qPrintable(QStringLiteral("%1 -> %2").arg(normal).arg(panel.width())));
        p.fontScale = 1.0;
        ThemeManager::instance().apply(*qApp, p);
    }
};

QTEST_MAIN(TestPhotoPanel)
#include "tst_photopanel.moc"
