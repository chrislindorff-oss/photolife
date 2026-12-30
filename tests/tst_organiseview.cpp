// Organise New Photos as a whole: the welcome card with no folder, the stage
// it starts on, and the keys (through the photos' own event filter) and the
// inspector's buttons still doing what they did. Keys that open a dialog
// (N, T, G, I, C, V) aren't pressed here: they'd wait for an answer. Results
// and problems come as notices, never a message box.

#include "TestHome.h"

#include "app/Application.h"
#include "settings/Settings.h"
#include "ui/OrganiseInspector.h"
#include "ui/OrganiseStepper.h"
#include "ui/OrganiseView.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QListView>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QtTest>

using namespace pl;
using organise::Stage;

class TestOrganiseView : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    std::unique_ptr<Application> m_app;

    QString makeFolder(int photos)
    {
        const QString dir = m_home.filePath(QStringLiteral("photos/2026-12-20"));
        QDir().mkpath(dir);
        for (int i = 0; i < photos; ++i) {
            const QString path = QDir(dir).filePath(QStringLiteral("DSC_%1.JPG").arg(4100 + i));
            QImage image(16, 12, QImage::Format_RGB32);
            image.fill(QColor::fromHsv(i * 30 % 360, 160, 200));
            if (!image.save(path, "JPG"))
                return {};
            QFile f(path);
            if (!f.open(QIODevice::ReadWrite)
                || !f.setFileTime(QDateTime(QDate(2026, 12, 20), QTime(7, 30)).addSecs(60 * i),
                                  QFileDevice::FileModificationTime))
                return {};
        }
        return dir;
    }

    static void press(QListView *list, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
    {
        QTest::keyClick(list, Qt::Key(key), mods);
        QCoreApplication::processEvents();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        // Its own settings and catalogue, nowhere near the real ones.
        testhome::use(m_home.path());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
    }

    void cleanupTestCase()
    {
        m_app.reset();
    }

    void keysAndInspector()
    {
        const QString folder = makeFolder(6);
        QVERIFY(!folder.isEmpty());

        OrganiseView view(*m_app);
        view.resize(1200, 800);
        auto *body = view.findChildren<QStackedWidget *>().last();
        auto *stepper = view.findChild<OrganiseStepper *>();
        auto *inspector = view.findChild<OrganiseInspector *>();
        auto *list = view.findChild<QListView *>();
        QVERIFY(body && stepper && inspector && list);

        // No folder (and none to go back to): the welcome card.
        view.show();
        QCoreApplication::processEvents();
        QVERIFY(view.findChild<QWidget *>(QStringLiteral("organiseWelcome"))->isVisible());
        QVERIFY(!stepper->isVisible());

        view.openFolder(folder);
        QTRY_COMPARE(list->model()->rowCount(), 6);
        QTRY_VERIFY(stepper->isVisible());
        QVERIFY(!view.findChild<QWidget *>(QStringLiteral("organiseWelcome"))->isVisible());
        // Nothing named yet: it starts on naming.
        QCOMPARE(stepper->stage(), Stage::NameCull);
        QCOMPARE(m_app->settings().organiseRecentFolders().value(0), QDir::cleanPath(folder));

        QSignalSpy status(&view, &OrganiseView::statusMessage);
        list->setFocus();
        list->setCurrentIndex(list->model()->index(0, 0));

        // R rejects the photo and moves on.
        press(list, Qt::Key_R);
        QCOMPARE(list->currentIndex().row(), 1);
        QVERIFY(stepper->buttonFor(Stage::NameCull)->summary().contains(QStringLiteral("1 reject")));

        // E on a photo not named yet says why it can't.
        press(list, Qt::Key_E);
        QVERIFY(!status.isEmpty());
        QVERIFY(status.last().first().toString().contains(QStringLiteral("isn't named yet")));

        // Shift+U with nothing in doubt says so.
        press(list, Qt::Key_U, Qt::ShiftModifier);
        QVERIFY(status.last().first().toString().contains(QStringLiteral("No names are marked not sure")));

        // B marks the selected photo a best shot; the inspector follows.
        list->selectionModel()->select(list->currentIndex(), QItemSelectionModel::ClearAndSelect);
        press(list, Qt::Key_B);
        QCOMPARE(inspector->button(OrganiseInspector::Action::Best)->text(), QStringLiteral("Not Best"));

        // The inspector's Reject does what R does, and leaves the keys with the photos.
        inspector->button(OrganiseInspector::Action::Reject)->click();
        QCoreApplication::processEvents();
        QCOMPARE(list->currentIndex().row(), 2);
        QVERIFY(stepper->buttonFor(Stage::NameCull)->summary().contains(QStringLiteral("2 reject")));
        QVERIFY(list->hasFocus() || !QApplication::activeWindow());   // offscreen: no active window

        // Delete rejects (or keeps) the selection.
        list->selectionModel()->select(list->currentIndex(), QItemSelectionModel::ClearAndSelect);
        press(list, Qt::Key_Delete);
        QVERIFY(stepper->buttonFor(Stage::NameCull)->summary().contains(QStringLiteral("3 reject")));

        // ? opens the list of keys, beside the photos.
        press(list, Qt::Key_Question);
        auto *keys = view.findChild<KeysDialog *>();
        QVERIFY(keys);
        QVERIFY(keys->isVisible());
        keys->close();

        // Choosing a stage shows its tools, and leaves the photos as they are.
        const int row = list->currentIndex().row();
        QTest::mouseClick(stepper->buttonFor(Stage::Locate), Qt::LeftButton);
        QCOMPARE(stepper->stage(), Stage::Locate);
        auto *pages = view.findChildren<QStackedWidget *>().first();
        QCOMPARE(pages->currentIndex(), int(Stage::Locate));
        QCOMPARE(list->currentIndex().row(), row);

        // Organise (the rejects into Rejects): the Organise stage is ticked
        // and Undo puts them back. The questions are answered for us.
        const auto answer = [](const QString &button) {
            QTimer::singleShot(200, [button] {
                QWidget *modal = QApplication::activeModalWidget();
                if (!modal)
                    return;
                for (QAbstractButton *b : modal->findChildren<QAbstractButton *>()) {
                    if (b->text() == button) {
                        b->click();
                        return;
                    }
                }
            });
        };
        QVERIFY(!stepper->buttonFor(Stage::Organise)->isDone());
        answer(QStringLiteral("Move 3 Photos"));   // the button says what it does
        view.commit();
        QTRY_COMPARE(list->model()->rowCount(), 3);   // the three rejects moved out
        QTRY_VERIFY(stepper->buttonFor(Stage::Organise)->isDone());
        QVERIFY(QDir(folder).exists(QStringLiteral("Rejects")));
        answer(QStringLiteral("Put Them All Back"));
        view.undoLast();
        QTRY_COMPARE(list->model()->rowCount(), 6);
        QTRY_VERIFY(!stepper->buttonFor(Stage::Organise)->isDone());
        QVERIFY(stepper->buttonFor(Stage::NameCull)->summary().contains(QStringLiteral("3 reject")));

        // Rename only, with the rejects renamed: "REJECT - ..." where they
        // are, still rejects here; Undo puts the old names back.
        m_app->settings().setOrganiseRenameInPlace(true);
        const auto rejectFiles = [&folder] {
            return QDir(folder).entryList({QStringLiteral("REJECT - *")}, QDir::Files).size();
        };
        answer(QStringLiteral("Rename 3 Photos"));
        view.commit();
        QTRY_VERIFY(rejectFiles() > 0);
        const auto rejectRows = [list] {
            QAbstractItemModel *m = list->model();
            return m->rowCount() ? m->match(m->index(0, 0), Qt::DisplayRole, QStringLiteral("REJECT - "), -1,
                                            Qt::MatchContains)
                                       .size()
                                 : 0;
        };
        QTRY_COMPARE(rejectRows(), 3);   // the folder read again: renamed, and still here
        QCOMPARE(list->model()->rowCount(), 6);
        QTRY_VERIFY(stepper->buttonFor(Stage::NameCull)->summary().contains(QStringLiteral("3 reject")));
        QVERIFY(!QDir(folder).exists(QStringLiteral("Rejects")));
        answer(QStringLiteral("Put Them All Back"));
        view.undoLast();
        QTRY_COMPARE(rejectFiles(), 0);
        QTRY_COMPARE(list->model()->rowCount(), 6);
        QTRY_VERIFY(stepper->buttonFor(Stage::NameCull)->summary().contains(QStringLiteral("3 reject")));
        m_app->settings().setOrganiseRenameInPlace(false);

        // Results and problems are notices, not pop-ups: anything modal now fails.
        bool popped = false;
        QTimer watch;
        connect(&watch, &QTimer::timeout, this, [&popped] {
            if (QWidget *modal = QApplication::activeModalWidget(); modal && !modal->inherits("QDialog")) {
                popped = true;
                modal->close();
            }
            for (QWidget *w : QApplication::topLevelWidgets())
                if (w->isVisible() && w->inherits("QMessageBox")) {
                    popped = true;
                    w->close();
                }
        });
        watch.start(50);

        // Undo with nothing to undo says so.
        const int before = m_app->notices().postedCount();
        view.undoLast();
        QCOMPARE(m_app->notices().postedCount(), before + 1);
        QCOMPARE(m_app->notices().last().tone, QStringLiteral("muted"));
        QVERIFY(m_app->notices().last().text.contains(QStringLiteral("no Organise into Folders to undo")));

#ifndef Q_OS_WIN   // Windows doesn't stop writes into a read-only folder
        // A folder it can't write in: the rejects stay, and the notice lists them.
        QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        answer(QStringLiteral("Move 3 Photos"));
        view.commit();
        QTRY_COMPARE(m_app->notices().last().tone, QStringLiteral("error"));
        QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QVERIFY(m_app->notices().last().text.contains(QStringLiteral("couldn't be moved")));
        QCOMPARE(m_app->notices().last().details.size(), 3);
        QCOMPARE(m_app->notices().last().detailsFolder, folder);
        QVERIFY(!QDir(folder).exists(QStringLiteral("Rejects")));
#endif
        watch.stop();
        QVERIFY(!popped);

        // SHOT_OUT=<dir>: the grid, to look at.
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (!out.isEmpty()) {
            for (QToolButton *b : view.findChildren<QToolButton *>()) {
                if (b->text() == QStringLiteral("Grid"))
                    b->click();
            }
            QTest::mouseClick(stepper->buttonFor(Stage::NameCull), Qt::LeftButton);
            QCoreApplication::processEvents();
            QDir().mkpath(out);
            QVERIFY(view.grab().save(out + QStringLiteral("/organise-grid.png")));
        }
    }
};

QTEST_MAIN(TestOrganiseView)
#include "tst_organiseview.moc"
