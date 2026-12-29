// Rename Files on Drive: the part of each name that changes is marked (in
// whole words), a name that's taken gets its "(n)" as a chip, a photo that
// keeps its name is said so, and the count line adds them up.

#include "TestHome.h"

#include <QtTest>

#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTreeWidget>

#include "db/Database.h"
#include "settings/Settings.h"
#include "ui/RenameFilesDialog.h"

using namespace pl;

class TestRenameFilesDialog : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_db;
    std::unique_ptr<QTemporaryDir> m_dir;
    int m_folder = 0;

    QSqlQuery query() const { return QSqlQuery(QSqlDatabase::database(m_db->connectionName(), false)); }
    qint64 addCapture(const QString &base, const QString &nameText)
    {
        QSqlQuery q = query();
        q.prepare(QStringLiteral("INSERT INTO capture (folder_id, base_name, name_text) VALUES (?, ?, ?)"));
        q.addBindValue(m_folder);
        q.addBindValue(base);
        q.addBindValue(nameText);
        if (!q.exec())
            return 0;
        const qint64 id = q.lastInsertId().toLongLong();
        const QString path = QDir(m_dir->path()).filePath(base + QStringLiteral(".jpg"));
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(base.toUtf8());
        f.close();
        QSqlQuery r = query();
        r.prepare(QStringLiteral("INSERT INTO rendition (capture_id, path, kind, ext) VALUES (?, ?, 'jpeg', 'jpg')"));
        r.addBindValue(id);
        r.addBindValue(path);
        r.exec();
        return id;
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("PhotoLifeTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_renamefilesdialog"));
        testhome::use();   // its own settings file: not the registry, nor the real one
        QSettings().clear();
    }

    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        m_db = std::make_unique<Database>();
        QVERIFY(m_db->open(QStringLiteral(":memory:")));
        // A folder inside the library (not a library root), so it could be renamed.
        QSqlQuery q = query();
        q.prepare(QStringLiteral("INSERT INTO folder (path, parent_id, name, depth) VALUES (?, NULL, 'Galls', 0)"));
        q.addBindValue(m_dir->path());
        QVERIFY(q.exec());
        m_folder = q.lastInsertId().toInt();
    }

    void cleanup()
    {
        m_db.reset();
        m_dir.reset();
    }

    void theChangeInWholeWords()
    {
        using P = std::pair<int, int>;
        // The name part: the place and date after it are kept.
        QCOMPARE(RenameFilesDialog::unchangedEnds(QStringLiteral("Gall - Anakie 1-9-2024"),
                                                  QStringLiteral("Apiomorpha - Anakie 1-9-2024")),
                 P(0, 18));
        // A whole new name: nothing kept, not the stray "1" both end in.
        QCOMPARE(RenameFilesDialog::unchangedEnds(QStringLiteral("IMG_0001"),
                                                  QStringLiteral("Caladenia_carnea_2024-09-01_001")),
                 P(0, 0));
        // A word in the middle.
        QCOMPARE(RenameFilesDialog::unchangedEnds(QStringLiteral("Orchid Caladenia carnea"),
                                                  QStringLiteral("Orchid Caladenia major")),
                 P(17, 0));
    }

    void rowsAndCount()
    {
        const qint64 a = addCapture(QStringLiteral("Gall - X 1-1-2020"), QStringLiteral("Gall"));
        const qint64 b = addCapture(QStringLiteral("Wasp Gall - X 1-1-2020"), QStringLiteral("Wasp Gall"));
        const qint64 c = addCapture(QStringLiteral("Apiomorpha - Y"), QStringLiteral("Apiomorpha"));
        Settings settings;
        RenameFilesDialog d(m_db->connectionName(), {a, b, c}, settings);
        auto *name = d.findChildren<QLineEdit *>().value(0);
        QVERIFY(name);
        name->setText(QStringLiteral("Apiomorpha"));
        emit name->textEdited(name->text());

        auto *tree = d.findChild<QTreeWidget *>(QStringLiteral("renamePreview"));
        QVERIFY(tree);
        QStringList clashes, keeps;
        int marked = 0;
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            const QTreeWidgetItem *item = tree->topLevelItem(i);
            if (item->text(0).startsWith(QLatin1String("Folder:")))
                continue;
            const QStringList parts = item->data(1, Qt::UserRole + 1).toStringList();
            if (parts.isEmpty()) {
                keeps << item->text(0);
                QCOMPARE(item->text(1), QStringLiteral("keeps its name"));
                continue;
            }
            ++marked;
            QCOMPARE(parts.at(1), QStringLiteral("Apiomorpha"));   // the change, bold
            QCOMPARE(parts.at(2), QStringLiteral(" - X 1-1-2020.jpg"));
            if (!parts.at(3).isEmpty())
                clashes << parts.at(3);
        }
        QCOMPARE(marked, 2);
        QCOMPARE(clashes, QStringList{QStringLiteral("2")});
        QCOMPARE(keeps, QStringList{QStringLiteral("Apiomorpha - Y.jpg")});
        auto *summary = d.findChild<QLabel *>(QStringLiteral("renameSummary"));
        QVERIFY(summary->text().startsWith(QStringLiteral("2 photos renamed")));
        QVERIFY(summary->text().contains(QStringLiteral("1 keeps its name")));
        QVERIFY(summary->text().contains(QStringLiteral("1 gets a number")));
    }
};

QTEST_MAIN(TestRenameFilesDialog)
#include "tst_renamefilesdialog.moc"
