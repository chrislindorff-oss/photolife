// File Naming as part chips: ✕ and Delete take a part out, Alt+←/→ move it,
// "+ Add Part" offers only the parts not used yet, and the preview follows.

#include "ui/FileNamingDialog.h"

#include <QLabel>
#include <QListWidget>
#include <QDialogButtonBox>
#include <QMenu>
#include <QPushButton>
#include <QtTest>

using namespace pl;
using collection::FileNamePattern;
using collection::NameToken;

namespace {
FileNamingDialog::Sample sample()
{
    FileNamingDialog::Sample s;
    s.fields.originalStem = QStringLiteral("DSC_0042");
    s.suffix = QStringLiteral("jpg");
    s.fields.captured = QDateTime(QDate(2026, 12, 27), QTime(9, 15));
    s.fields.scientificName = QStringLiteral("Caladenia carnea");
    s.fields.town = QStringLiteral("Anakie");
    return s;
}

FileNamePattern pattern(const QList<NameToken> &tokens)
{
    FileNamePattern p;
    for (NameToken t : tokens)
        p.parts.append({t, {}});
    p.separator = QStringLiteral("_");
    p.dateFormat = QStringLiteral("yyyy-MM-dd");
    p.spacesToSeparator = true;
    return p;
}

QList<NameToken> tokens(const FileNamePattern &p)
{
    QList<NameToken> list;
    for (const auto &part : p.parts)
        list << part.token;
    return list;
}
} // namespace

class TestFileNamingDialog : public QObject
{
    Q_OBJECT

private slots:
    void chipsFollowThePattern()
    {
        FileNamingDialog d({sample()}, pattern({NameToken::ScientificName, NameToken::DateTaken}), {}, {});
        auto *chips = d.findChild<QListWidget *>(QStringLiteral("namingParts"));
        QVERIFY(chips);
        QCOMPARE(chips->count(), 2);
        QCOMPARE(chips->item(0)->text(), FileNamePattern::tokenLabel(NameToken::ScientificName));
        QCOMPARE(d.pattern(), pattern({NameToken::ScientificName, NameToken::DateTaken}));
        QVERIFY(d.findChild<QLabel *>()->parent());   // built
        bool shown = false;
        for (QLabel *l : d.findChildren<QLabel *>())
            shown |= l->text().contains(QLatin1String("Caladenia_carnea_2026-12-27.jpg"));
        QVERIFY(shown);
    }

    void moveAndRemoveByKeys()
    {
        FileNamingDialog d({sample()}, pattern({NameToken::ScientificName, NameToken::DateTaken, NameToken::Town}),
                           {}, {});
        d.show();
        auto *chips = d.findChild<QListWidget *>(QStringLiteral("namingParts"));
        chips->setFocus();
        chips->setCurrentRow(0);
        QTest::keyClick(chips, Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(tokens(d.pattern()), (QList<NameToken>{NameToken::DateTaken, NameToken::ScientificName, NameToken::Town}));
        QCOMPARE(chips->currentRow(), 1);
        QTest::keyClick(chips, Qt::Key_Left, Qt::AltModifier);
        QTest::keyClick(chips, Qt::Key_Left, Qt::AltModifier);   // already first: stays
        QCOMPARE(tokens(d.pattern()), (QList<NameToken>{NameToken::ScientificName, NameToken::DateTaken, NameToken::Town}));

        chips->setCurrentRow(2);
        QTest::keyClick(chips, Qt::Key_Delete);
        QCOMPARE(tokens(d.pattern()), (QList<NameToken>{NameToken::ScientificName, NameToken::DateTaken}));
        bool shown = false;
        for (QLabel *l : d.findChildren<QLabel *>())
            shown |= l->text().contains(QLatin1String("Caladenia_carnea_2026-12-27.jpg"));
        QVERIFY(shown);
    }

    void theCrossTakesAPartOut()
    {
        FileNamingDialog d({sample()}, pattern({NameToken::ScientificName, NameToken::DateTaken}), {}, {});
        d.show();
        QVERIFY(QTest::qWaitForWindowExposed(&d));
        auto *chips = d.findChild<QListWidget *>(QStringLiteral("namingParts"));
        const QRect cell = chips->visualItemRect(chips->item(0));
        const QPoint cross(cell.right() - 2 - 5 - 8, cell.center().y());
        QTest::mouseClick(chips->viewport(), Qt::LeftButton, {}, cross);
        QTRY_COMPARE(chips->count(), 1);
        QCOMPARE(tokens(d.pattern()), QList<NameToken>{NameToken::DateTaken});
    }

    void addOffersOnlyUnusedParts()
    {
        FileNamingDialog d({sample()}, pattern({NameToken::ScientificName}), {}, {});
        auto *add = d.findChild<QPushButton *>(QStringLiteral("namingAddPart"));
        QVERIFY(add && add->menu());
        emit add->menu()->aboutToShow();
        QAction *town = nullptr;
        for (QAction *a : add->menu()->actions()) {
            QVERIFY(NameToken(a->data().toInt()) != NameToken::ScientificName);
            if (NameToken(a->data().toInt()) == NameToken::Town)
                town = a;
        }
        QVERIFY(town);
        town->trigger();
        QCOMPARE(tokens(d.pattern()), (QList<NameToken>{NameToken::ScientificName, NameToken::Town}));
        emit add->menu()->aboutToShow();
        for (QAction *a : add->menu()->actions())
            QVERIFY(NameToken(a->data().toInt()) != NameToken::Town);
    }

    void emptyNameCantBeOk()
    {
        FileNamingDialog d({sample()}, pattern({NameToken::ScientificName}), {}, {});
        auto *chips = d.findChild<QListWidget *>(QStringLiteral("namingParts"));
        chips->setCurrentRow(0);
        QTest::keyClick(chips, Qt::Key_Delete);
        QCOMPARE(chips->count(), 0);
        auto *ok = d.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(!ok->isEnabled());
    }
};

QTEST_MAIN(TestFileNamingDialog)
#include "tst_filenamingdialog.moc"
