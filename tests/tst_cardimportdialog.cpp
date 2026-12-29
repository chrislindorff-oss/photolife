// Import from Card: a folder chosen becomes a source row that says what's
// on it, its days become rows with the folder each goes into, a day can be
// left out, and a destination on the card is refused in the dialog.

#include "app/Application.h"
#include "settings/Settings.h"
#include "ui/CardImportDialog.h"
#include "ui/RowDelegate.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QtTest>

using namespace pl;

class TestCardImportDialog : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    QTemporaryDir m_card;
    QTemporaryDir m_pictures;
    std::unique_ptr<Application> m_app;

    void photo(const QString &name, const QDateTime &when)
    {
        const QString path = m_card.filePath(QStringLiteral("DCIM/100TEST/") + name);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(512, 'x') + name.toUtf8());
        f.close();   // closing writes, which would set the date to now
        QVERIFY(f.open(QIODevice::ReadWrite));   // Windows only sets the time on a file open for writing
        QVERIFY(f.setFileTime(when, QFileDevice::FileModificationTime));
    }

    struct Parts
    {
        QListWidget *sources = nullptr;
        QListWidget *days = nullptr;
        QLineEdit *name = nullptr;
        QLineEdit *destination = nullptr;
        QLabel *message = nullptr;
        QPushButton *import = nullptr;
    };
    static Parts parts(CardImportDialog &d)
    {
        Parts p;
        p.sources = d.findChild<QListWidget *>(QStringLiteral("cardSources"));
        p.days = d.findChild<QListWidget *>(QStringLiteral("cardDays"));
        p.name = d.findChild<QLineEdit *>(QStringLiteral("cardFolderName"));
        p.destination = d.findChild<QLineEdit *>(QStringLiteral("cardDestination"));
        p.message = d.findChild<QLabel *>(QStringLiteral("dialogMessage"));
        p.import = d.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        return p;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid() && m_card.isValid() && m_pictures.isValid());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath(QStringLiteral("cache")).toUtf8());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        m_app->settings().setCardImportFolder(m_pictures.path());
        photo(QStringLiteral("DSC_0001.JPG"), QDateTime(QDate(2026, 12, 26), QTime(10, 0)));
        photo(QStringLiteral("DSC_0002.JPG"), QDateTime(QDate(2026, 12, 27), QTime(9, 0)));
        photo(QStringLiteral("DSC_0003.JPG"), QDateTime(QDate(2026, 12, 27), QTime(9, 5)));
    }

    void daysAsRows()
    {
        CardImportDialog dialog(*m_app);
        const Parts p = parts(dialog);
        QVERIFY(p.sources && p.days && p.name && p.destination && p.message);
        const int before = p.sources->count();   // cards in this machine, if any
        dialog.setSource(m_card.path());
        QCOMPARE(p.sources->count(), before + 1);
        QCOMPARE(p.sources->currentRow(), before);
        QCOMPARE(p.sources->currentItem()->text(), QFileInfo(m_card.path()).fileName());

        QTRY_COMPARE(p.days->count(), 2);
        const QStringList chips = p.sources->currentItem()->data(RowDelegate::ChipsRole).toStringList();
        QVERIFY2(chips.contains(QStringLiteral("3 photo(s)|ok")), qPrintable(chips.join(',')));
        QVERIFY(chips.contains(QStringLiteral("2 day(s)|muted")));
        QCOMPARE(p.days->item(1)->data(RowDelegate::ChipsRole).toStringList(), QStringList{QStringLiteral("2 new|ok")});
        QCOMPARE(p.days->item(1)->data(RowDelegate::DetailRole).toString(), QStringLiteral("Into “2026-12-27”"));
        QCOMPARE(p.import->text(), QStringLiteral("Import 3 File(s)"));

        // The name goes into each day's folder, and the first's full path.
        p.name->setText(QStringLiteral("Anakie"));
        QCOMPARE(p.days->item(1)->data(RowDelegate::DetailRole).toString(), QStringLiteral("Into “2026-12-27 Anakie”"));
        bool found = false;
        for (QLabel *l : dialog.findChildren<QLabel *>(QStringLiteral("settingsNote")))
            found |= l->text().contains(QDir::toNativeSeparators(QDir(m_pictures.path()).filePath(QStringLiteral("2026-12-26 Anakie"))));
        QVERIFY(found);
    }

    void aDayLeftOut()
    {
        CardImportDialog dialog(*m_app);
        const Parts p = parts(dialog);
        dialog.setSource(m_card.path());
        QTRY_COMPARE(p.days->count(), 2);
        p.days->item(0)->setCheckState(Qt::Unchecked);   // the 26th
        QCOMPARE(p.import->text(), QStringLiteral("Import 2 File(s)"));
        p.import->click();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        const auto &files = dialog.request().files;
        QCOMPARE(files.size(), 2);
        for (const auto &f : files)
            QCOMPARE(f.taken, QDate(2026, 12, 27));
        QCOMPARE(dialog.request().destination, m_pictures.path());
    }

    void notOntoTheCard()
    {
        CardImportDialog dialog(*m_app);
        const Parts p = parts(dialog);
        dialog.setSource(m_card.path());
        QTRY_COMPARE(p.days->count(), 2);
        p.destination->setText(m_card.filePath(QStringLiteral("copies")));
        emit p.destination->editingFinished();
        QTRY_VERIFY(p.import->isEnabled());
        p.import->click();
        QVERIFY(dialog.result() != int(QDialog::Accepted));
        QVERIFY(p.message->isVisibleTo(&dialog));
        QCOMPARE(p.message->property("tone").toString(), QStringLiteral("error"));
        QVERIFY(p.message->text().contains(QLatin1String("on the card")));
    }

    void anEmptyFolderSaysSo()
    {
        QTemporaryDir empty;
        CardImportDialog dialog(*m_app);
        const Parts p = parts(dialog);
        dialog.setSource(empty.path());
        QTRY_COMPARE(p.message->property("tone").toString(), QStringLiteral("warn"));
        QVERIFY(p.message->text().contains(QLatin1String("no photos")));
        QCOMPARE(p.days->count(), 0);
        QVERIFY(!p.import->isEnabled());
    }
};

QTEST_MAIN(TestCardImportDialog)
#include "tst_cardimportdialog.moc"
