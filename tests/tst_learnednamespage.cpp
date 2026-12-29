// Settings > Learned Names: the rows, the filter, and Forget through the
// PhotoLife confirm (answered by a timer), which tells MainWindow.

#include "TestHome.h"

#include "db/Database.h"
#include "ui/DialogParts.h"
#include "ui/LearnedNamesPage.h"
#include "ui/RowDelegate.h"
#include "ui/SettingsDialog.h"
#include "ui/ThemeManager.h"
#include "settings/Settings.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

using namespace pl;

namespace {

// Clicks `text` on the next PhotoLife question that opens.
void answerNext(const QString &text)
{
    QTimer::singleShot(0, [text] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        for (QAbstractButton *b : dialog->findChildren<QAbstractButton *>())
            if (b->text() == text) {
                b->click();
                return;
            }
        dialog->reject();
    });
}

} // namespace

class TestLearnedNamesPage : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    Database m_db;

    void exec(const QString &sql)
    {
        QSqlQuery q(QSqlDatabase::database(m_db.connectionName()));
        QVERIFY2(q.exec(sql), qPrintable(sql));
    }

private slots:
    void initTestCase()
    {
        testhome::use();
        QVERIFY(m_db.open(m_dir.filePath(QStringLiteral("catalogue.sqlite"))));
        exec(QStringLiteral("INSERT INTO taxon (inat_id, rank, name, common_name) VALUES "
                            "(1, 'species', 'Petroica boodang', 'Scarlet Robin'), "
                            "(2, 'species', 'Caladenia carnea', 'Pink Fingers')"));
        exec(QStringLiteral("INSERT INTO name_alias (raw_text, raw_folded, taxon_id, scope, not_a_taxon) VALUES "
                            "('Scarlet robbin', 'scarlet robbin', (SELECT id FROM taxon WHERE inat_id = 1), 'global', 0), "
                            "('pink finger', 'pink finger', (SELECT id FROM taxon WHERE inat_id = 2), 'folder:7', 0), "
                            "('Anglesea', 'anglesea', NULL, 'global', 1)"));
    }

    void rows()
    {
        LearnedNamesPage page(m_db);
        auto *list = page.findChild<QListWidget *>(QStringLiteral("learnedNamesList"));
        QCOMPARE(list->count(), 3);
        QCOMPARE(list->property("rows").toBool(), true);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Anglesea"));   // sorted, case aside
        QCOMPARE(list->item(0)->data(RowDelegate::DetailRole).toString(),
                 QStringLiteral("not a taxon: a place or a sorting word"));
        QCOMPARE(list->item(2)->data(RowDelegate::DetailRole).toString(),
                 QStringLiteral("means Petroica boodang \u00B7 Scarlet Robin"));
        QCOMPARE(list->item(1)->data(RowDelegate::ChipsRole).toStringList(),
                 (QStringList{QStringLiteral("name|accent"), QStringLiteral("one folder|muted")}));
        QCOMPARE(page.findChild<QLabel *>(QStringLiteral("learnedNamesSummary"))->text(),
                 QStringLiteral("3 learned name(s)"));
        QVERIFY(!page.findChild<QPushButton *>(QStringLiteral("learnedNamesForget"))->isEnabled());
    }

    void filter()
    {
        LearnedNamesPage page(m_db);
        auto *list = page.findChild<QListWidget *>(QStringLiteral("learnedNamesList"));
        page.findChild<QLineEdit *>(QStringLiteral("learnedNamesFilter"))->setText(QStringLiteral("robin"));
        int shown = 0;
        for (int i = 0; i < list->count(); ++i)
            shown += list->item(i)->isHidden() ? 0 : 1;
        QCOMPARE(shown, 1);   // by its common name
        QCOMPARE(page.findChild<QLabel *>(QStringLiteral("learnedNamesSummary"))->text(),
                 QStringLiteral("1 of 3 learned name(s)"));
    }

    void forgetAsksFirst()
    {
        LearnedNamesPage page(m_db);
        QSignalSpy changed(&page, &LearnedNamesPage::aliasesChanged);
        auto *list = page.findChild<QListWidget *>(QStringLiteral("learnedNamesList"));
        auto *forget = page.findChild<QPushButton *>(QStringLiteral("learnedNamesForget"));
        list->item(0)->setSelected(true);
        QVERIFY(forget->isEnabled());

        answerNext(QStringLiteral("Cancel"));
        forget->click();
        QCOMPARE(page.count(), 3);
        QCOMPARE(changed.count(), 0);

        // A read-only catalogue says no before anything is asked.
        page.setCanEdit([] { return false; });
        forget->click();
        QCOMPARE(page.count(), 3);
        page.setCanEdit([] { return true; });

        answerNext(QStringLiteral("Forget"));
        forget->click();
        QCOMPARE(page.count(), 2);
        QCOMPARE(changed.count(), 1);
        auto *message = page.findChild<DialogMessage *>(QStringLiteral("learnedNamesMessage"));
        QVERIFY(!message->isHidden());
        QCOMPARE(message->tone(), QStringLiteral("ok"));
    }

    // SHOT_OUT=<dir>: the page in Settings, light and dark.
    void picture()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        for (const ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
            AppearancePrefs p;
            p.themeMode = mode;
            ThemeManager::instance().apply(*qApp, p);
            Settings settings;
            SettingsDialog dialog(settings, true);
            dialog.addPage(SettingsDialog::Page::LearnedNames, QStringLiteral("Learned Names"), new LearnedNamesPage(m_db));
            dialog.showPage(SettingsDialog::Page::LearnedNames);
            dialog.show();
            QTest::qWait(30);
            dialog.grab().save(out + (mode == ThemeMode::Dark ? "/learnednames-dark.png" : "/learnednames-light.png"));
        }
    }
};

QTEST_MAIN(TestLearnedNamesPage)
#include "tst_learnednamespage.moc"
