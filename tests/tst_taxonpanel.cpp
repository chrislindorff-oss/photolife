// The species panel beside the Reference Tree tabs' lists: its names, marks
// and rows, its buttons' state, and the empty text.

#include "ui/TaxonPanel.h"
#include "util/TaxonNames.h"

#include <QPushButton>
#include <QSignalSpy>
#include <QtTest>

using namespace pl;
using Action = TaxonPanel::Action;

class TestTaxonPanel : public QObject
{
    Q_OBJECT

private:
    static TaxonPanel::Info sunshineDiuris()
    {
        TaxonPanel::Info info;
        info.inatId = 900023;
        info.name = QStringLiteral("Diuris fragrantissima");
        info.commonName = QStringLiteral("Sunshine Diuris");
        info.rank = QStringLiteral("species");
        info.status = QStringLiteral("Critically Endangered");
        return info;
    }

private slots:
    void nothingSelected()
    {
        TaxonPanel panel(nullptr);
        QVERIFY(panel.isEmptyShown());
        QCOMPARE(panel.inatId(), qint64(0));
        for (Action a : {Action::ShowInTree, Action::ShowPhotos, Action::ViewLarger, Action::OpenInat})
            QVERIFY(!panel.button(a)->isEnabled());
    }

    void aSpeciesNotPhotographed()
    {
        TaxonPanel panel(nullptr);
        TaxonPanel::Info info = sunshineDiuris();
        info.introduced = true;
        panel.setInfo(info);
        QVERIFY(!panel.isEmptyShown());
        // Scientific name first (the default), in italics, the common name under it.
        QCOMPARE(panel.title(), QStringLiteral("Diuris fragrantissima"));
        QVERIFY(panel.titleItalic());
        QCOMPARE(panel.subtitleHtml(), QStringLiteral("Sunshine Diuris"));
        // Common name first: the scientific one under it, in italics.
        names::setCommonFirst(true);
        panel.setInfo(info);
        QCOMPARE(panel.title(), QStringLiteral("Sunshine Diuris"));
        QVERIFY(!panel.titleItalic());
        QCOMPARE(panel.subtitleHtml(), QStringLiteral("<i>Diuris fragrantissima</i>"));
        names::setCommonFirst(false);
        const QString badges = panel.badgesText();
        QVERIFY2(badges.contains(QStringLiteral("species")), qPrintable(badges));
        QVERIFY(badges.contains(QStringLiteral("Critically Endangered")));
        QVERIFY(badges.contains(QStringLiteral("Introduced")));
        QVERIFY(badges.contains(QStringLiteral("Not photographed")));
        QCOMPARE(panel.rows().size(), 1);   // no first photo
        QCOMPARE(panel.rows().first().heading, QStringLiteral("Your photos"));
        QVERIFY(panel.rows().first().html.contains(QStringLiteral("None yet")));
        QVERIFY(panel.button(Action::ShowInTree)->isEnabled());
        QVERIFY(!panel.button(Action::ShowPhotos)->isEnabled());   // nothing to show
        QVERIFY(!panel.button(Action::ViewLarger)->isEnabled());   // no reference photo
        QVERIFY(panel.button(Action::OpenInat)->isEnabled());
    }

    void aSpeciesPhotographed()
    {
        TaxonPanel panel(nullptr);
        TaxonPanel::Info info = sunshineDiuris();
        info.status.clear();
        info.photoCount = 3;
        info.firstOn = QStringLiteral("2024-09-01");
        info.firstPlace = QStringLiteral("Anakie");
        info.photoUrl = QStringLiteral("https://example.invalid/photo.jpg");
        panel.setInfo(info);
        QVERIFY(panel.badgesText().contains(QStringLiteral("Photographed")));
        QVERIFY(!panel.badgesText().contains(QStringLiteral("Endangered")));
        QCOMPARE(panel.rows().size(), 2);
        QVERIFY(panel.rows().at(0).html.contains(QStringLiteral("3")));
        QCOMPARE(panel.rows().at(1).heading, QStringLiteral("First photo"));
        QVERIFY(panel.rows().at(1).html.contains(QStringLiteral("Anakie")));
        QVERIFY(panel.rows().at(1).html.contains(QStringLiteral("2024")));
        QVERIFY(panel.button(Action::ShowPhotos)->isEnabled());
        QVERIFY(panel.button(Action::ViewLarger)->isEnabled());
    }

    void noCommonName()
    {
        TaxonPanel panel(nullptr);
        TaxonPanel::Info info = sunshineDiuris();
        info.commonName.clear();
        panel.setInfo(info);
        QCOMPARE(panel.title(), QStringLiteral("Diuris fragrantissima"));
    }

    void buttonsAskForTheirAction()
    {
        TaxonPanel panel(nullptr);
        TaxonPanel::Info info = sunshineDiuris();
        info.photoCount = 1;
        panel.setInfo(info);
        QSignalSpy asked(&panel, &TaxonPanel::actionRequested);
        panel.button(Action::ShowPhotos)->click();
        panel.button(Action::OpenInat)->click();
        QCOMPARE(asked.count(), 2);
        QCOMPARE(asked.at(0).at(0).value<Action>(), Action::ShowPhotos);
        QCOMPARE(asked.at(1).at(0).value<Action>(), Action::OpenInat);
        // The keys stay with the list.
        QCOMPARE(panel.button(Action::ShowInTree)->focusPolicy(), Qt::NoFocus);

        panel.clear();
        QVERIFY(panel.isEmptyShown());
        QVERIFY(!panel.button(Action::OpenInat)->isEnabled());
    }
};

QTEST_MAIN(TestTaxonPanel)
#include "tst_taxonpanel.moc"
