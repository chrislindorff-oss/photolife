// R in the library's photo grid: the photos are rejected -- hidden, their
// files renamed "REJECT - ..." when asked -- the Rejected filter shows them,
// R there brings them back with their old names, and the notice's Undo
// takes back either. No network: the HTTP clients answer from a fake.

#include "FakeTransport.h"
#include "TestHome.h"

#include "app/Application.h"
#include "catalogue/RejectStore.h"
#include "model/CaptureListModel.h"
#include "net/HttpClient.h"
#include "scan/CatalogueWriter.h"
#include "scan/FileScanner.h"
#include "ui/MainWindow.h"
#include "ui/RejectPhotosDialog.h"
#include "ui/TodoFilterBar.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QListView>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QtTest>

using namespace pl;
using model::CaptureListModel;

class TstLibraryReject : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    QTemporaryDir m_lib;
    std::unique_ptr<Application> m_app;

    QString file(const QString &name) const { return QDir(m_lib.path()).filePath(name); }
    static void write(const QString &path)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(path.toUtf8());
    }
    static void pressR(QListView *grid)
    {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_R, Qt::NoModifier, QStringLiteral("r"));
        QApplication::sendEvent(grid, &press);
    }
    static QToolButton *chip(QWidget *bar, const QString &text)
    {
        for (QToolButton *b : bar->findChildren<QToolButton *>())
            if (b->text() == text)
                return b;
        return nullptr;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid() && m_lib.isValid());
        testhome::use(m_home.path());
        m_app = std::make_unique<Application>();
        m_app->setInteractive(false);
        QVERIFY(m_app->initialize());
        m_app->settings().setGuideShowAtStartup(false);
        for (net::HttpClient *http : {&m_app->http(), &m_app->geocodeHttp()}) {
            auto fake = std::make_unique<FakeTransport>();
            fake->responder = [](const net::Transport::Request &, int) { return FakeTransport::httpStatus(404); };
            http->setTransportForTesting(std::move(fake));
        }
        write(file(QStringLiteral("DSC_0001.JPG")));
        write(file(QStringLiteral("DSC_0002.JPG")));
        write(file(QStringLiteral("DSC_0002.NEF")));
        write(file(QStringLiteral("DSC_0003.JPG")));
        scan::CatalogueWriter writer(m_app->database().connectionName());
        QVERIFY(writer.sync(scan::FileScanner().scan({m_lib.path()}), {m_lib.path()}).ok());
    }

    void cleanupTestCase() { m_app.reset(); }

    void rejectRenameKeepAndUndo()
    {
        MainWindow window(*m_app);
        auto *grid = window.findChild<QListView *>(QStringLiteral("libraryGrid"));
        QVERIFY(grid);
        auto *model = qobject_cast<CaptureListModel *>(grid->model());
        QVERIFY(model);
        QTRY_COMPARE(model->rowCount(), 3);

        // Two selected; the prompt asks, and the files are renamed.
        const auto select = [&](const QStringList &bases) {
            grid->clearSelection();
            for (int r = 0; r < model->rowCount(); ++r)
                if (bases.contains(
                        QFileInfo(model->index(r, 0).data(CaptureListModel::PreviewPathRole).toString()).completeBaseName()))
                    grid->selectionModel()->select(model->index(r, 0), QItemSelectionModel::Select);
        };
        select({QStringLiteral("DSC_0001"), QStringLiteral("DSC_0002")});
        bool asked = false;
        QTimer::singleShot(0, this, [&asked] {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (auto *d = qobject_cast<RejectPhotosDialog *>(w)) {
                    asked = true;
                    d->findChild<QCheckBox *>(QStringLiteral("rejectRename"))->setChecked(true);
                    d->findChild<QPushButton *>(QStringLiteral("rejectGo"))->click();
                }
        });
        pressR(grid);
        QVERIFY(asked);
        QVERIFY(QFile::exists(file(QStringLiteral("REJECT - DSC_0001.JPG"))));
        QVERIFY(QFile::exists(file(QStringLiteral("REJECT - DSC_0002.JPG"))));
        QVERIFY(QFile::exists(file(QStringLiteral("REJECT - DSC_0002.NEF"))));
        QVERIFY(!QFile::exists(file(QStringLiteral("DSC_0002.NEF"))));
        QTRY_COMPARE(model->rowCount(), 1);
        QVERIFY(m_app->notices().last().text.startsWith(QStringLiteral("Rejected 2 photo")));

        // The Rejected filter shows them, marked; R there brings them back, named as before.
        auto *bar = window.findChild<TodoFilterBar *>(QStringLiteral("libraryTodo"));
        QVERIFY(bar);
        QToolButton *rejected = chip(bar, QStringLiteral("Rejected"));
        QVERIFY(rejected);
        rejected->click();
        QTRY_COMPARE(model->rowCount(), 2);
        QVERIFY(model->index(0, 0).data(CaptureListModel::RejectedRole).toBool());
        grid->selectAll();
        pressR(grid);   // all rejects: kept again, without asking
        QVERIFY(QFile::exists(file(QStringLiteral("DSC_0001.JPG"))));
        QVERIFY(QFile::exists(file(QStringLiteral("DSC_0002.NEF"))));
        QVERIFY(!QFile::exists(file(QStringLiteral("REJECT - DSC_0002.NEF"))));
        QTRY_COMPARE(model->rowCount(), 0);
        QVERIFY(m_app->notices().last().text.startsWith(QStringLiteral("Brought back 2 photo")));

        // Undo: rejected (and renamed) again; Undo of that: back once more.
        Notice undoKeep = m_app->notices().last();
        QCOMPARE(undoKeep.actions.size(), 1);
        undoKeep.actions.first().run();
        QVERIFY(QFile::exists(file(QStringLiteral("REJECT - DSC_0002.NEF"))));
        QTRY_COMPARE(model->rowCount(), 2);
        m_app->notices().last().actions.first().run();
        QVERIFY(QFile::exists(file(QStringLiteral("DSC_0002.NEF"))));
        rejected->click();   // the filter off: all three
        QTRY_COMPARE(model->rowCount(), 3);

        // Not asking (Settings): R just hides them, names kept.
        m_app->settings().setRejectAsk(false);
        m_app->settings().setRejectRename(false);
        select({QStringLiteral("DSC_0003")});
        pressR(grid);
        QTRY_COMPARE(model->rowCount(), 2);
        QVERIFY(QFile::exists(file(QStringLiteral("DSC_0003.JPG"))));
        QSqlQuery q(QSqlDatabase::database(m_app->database().connectionName(), false));
        QVERIFY(q.exec(QStringLiteral("SELECT id FROM capture WHERE base_name = 'DSC_0003'")) && q.next());
        QVERIFY(catalogue::RejectStore(m_app->database().connectionName()).isRejected(q.value(0).toInt()));
        m_app->settings().setRejectAsk(true);
    }
};

QTEST_MAIN(TstLibraryReject)
#include "tst_libraryreject.moc"
