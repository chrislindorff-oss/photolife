// The Reference Trees panel's tree rows: rank, name and coverage in one
// column that fits the panel.

#include "model/TaxonomyTreeModel.h"
#include "ui/TaxonTreeDelegate.h"

#include <QHeaderView>
#include <QImage>
#include <QScrollBar>
#include <QPainter>
#include <QStandardItemModel>
#include <QTreeView>
#include <QtTest>

using namespace pl;
using Model = model::TaxonomyTreeModel;

class TestTaxonTreeDelegate : public QObject
{
    Q_OBJECT

private:
    static QStandardItemModel *rows(QObject *parent)
    {
        auto *m = new QStandardItemModel(0, Model::ColumnCount, parent);
        const auto add = [m](const QString &name, const QString &rank, const QString &coverage) {
            QList<QStandardItem *> row;
            for (int c = 0; c < Model::ColumnCount; ++c)
                row << new QStandardItem;
            row[0]->setText(name);
            row[0]->setData(rank, Model::RankRole);
            row[Model::RankColumn]->setText(rank);
            row[Model::CoverageColumn]->setText(coverage);
            m->appendRow(row);
        };
        add(QStringLiteral("Caladenia  ·  Spider Orchids"), QStringLiteral("genus"), QStringLiteral("3 / 7"));
        add(QStringLiteral("Caladenia carnea  ·  Pink Fingers"), QStringLiteral("species"), QStringLiteral("✔"));
        add(QStringLiteral("Caladenia venusta  ·  Large White Spider Orchid"), QStringLiteral("species"),
            QStringLiteral("·"));
        add(QStringLiteral("Empty genus"), QStringLiteral("genus"), QString());
        return m;
    }

private slots:
    void whatARowShows()
    {
        QStandardItemModel *m = rows(this);
        QCOMPARE(TaxonTreeDelegate::coverageText(m->index(0, 0)), QStringLiteral("3/7"));
        QCOMPARE(TaxonTreeDelegate::coverageFraction(m->index(0, 0)), 3.0 / 7.0);
        QCOMPARE(TaxonTreeDelegate::coverageText(m->index(1, 0)), QStringLiteral("✔"));
        QCOMPARE(TaxonTreeDelegate::coverageFraction(m->index(1, 0)), -1.0);
        QCOMPARE(TaxonTreeDelegate::coverageText(m->index(3, 0)), QString());
        QCOMPARE(TaxonTreeDelegate::rankPrefix(QStringLiteral("genus")), QStringLiteral("gen."));
        QCOMPARE(TaxonTreeDelegate::rankPrefix(QStringLiteral("Family")), QStringLiteral("fam."));
        QCOMPARE(TaxonTreeDelegate::rankPrefix(QStringLiteral("species")), QString());
        QCOMPARE(TaxonTreeDelegate::rankPrefix(QStringLiteral("subspecies")), QString());
    }

    void fitsAnyWidth()
    {
        QTreeView view;
        view.setModel(rows(&view));
        auto *delegate = new TaxonTreeDelegate(&view);
        view.setItemDelegate(delegate);
        view.setHeaderHidden(true);
        for (int c = 1; c < Model::ColumnCount; ++c)
            view.setColumnHidden(c, true);
        view.header()->setStretchLastSection(false);
        view.header()->setSectionResizeMode(0, QHeaderView::Stretch);

        // Asks for little width of its own: the panel's is what it gets.
        QStyleOptionViewItem option;
        option.initFrom(&view);
        const QSize hint = delegate->sizeHint(option, view.model()->index(2, 0));
        QVERIFY2(hint.width() < 200, qPrintable(QString::number(hint.width())));

        // Narrow or wide, it draws (names cut short), and nothing scrolls sideways.
        for (int width : {120, 360, 900}) {
            view.resize(width, 200);
            view.show();
            QVERIFY(QTest::qWaitForWindowExposed(&view));
            QCOMPARE(view.horizontalScrollBar()->maximum(), 0);
            QImage image(view.viewport()->size(), QImage::Format_ARGB32);
            view.viewport()->render(&image);
        }
    }
};

QTEST_MAIN(TestTaxonTreeDelegate)
#include "tst_taxontreedelegate.moc"
