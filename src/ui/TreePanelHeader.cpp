#include "ui/TreePanelHeader.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QMenu>
#include <QResizeEvent>
#include <QTimer>
#include <QPushButton>

namespace pl {

TreePanelHeader::TreePanelHeader(QComboBox *store, QWidget *parent) : QWidget(parent), m_store(store)
{
    setObjectName(QStringLiteral("treePanelHeader"));
    m_button = new QPushButton(this);
    m_button->setObjectName(QStringLiteral("treePickerButton"));   // views.qss
    m_button->setAutoDefault(false);
    m_button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_button->setMinimumWidth(m_button->fontMetrics().averageCharWidth() * 8);
    m_button->setToolTip(tr("The reference tree on show: click to choose another, or for New, Rename, "
                            "Refresh and more."));
    connect(m_button, &QPushButton::clicked, this, &TreePanelHeader::showMenu);
    m_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_button, &QWidget::customContextMenuRequested, this, &TreePanelHeader::showMenu);

    m_row = new QHBoxLayout(this);
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setSpacing(6);
    m_row->addWidget(m_button, 1);

    QAbstractItemModel *model = m_store->model();
    for (auto signal : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved})
        connect(model, signal, this, &TreePanelHeader::refresh);
    connect(model, &QAbstractItemModel::modelReset, this, &TreePanelHeader::refresh);
    connect(model, &QAbstractItemModel::dataChanged, this, &TreePanelHeader::refresh);
    connect(m_store, &QComboBox::currentIndexChanged, this, &TreePanelHeader::refresh);
    refresh();
}

void TreePanelHeader::addTrailing(QWidget *widget)
{
    widget->setParent(this);
    m_row->addWidget(widget);
}

QString TreePanelHeader::text() const
{
    return m_text;
}

void TreePanelHeader::refresh()
{
    if (m_store->count() == 0)
        m_text = tr("No reference tree");
    else if (m_store->currentIndex() < 0)
        m_text = tr("Choose a reference tree");
    else
        m_text = m_store->currentText();
    // Cut short to the width it has (the whole name in the tooltip).
    const QString arrow = QStringLiteral(" ▾");
    const int room = m_button->width() - m_button->fontMetrics().horizontalAdvance(arrow) - 20;
    const QString shown = room > 0 ? m_button->fontMetrics().elidedText(m_text, Qt::ElideRight, room) : m_text;
    m_button->setText(shown + arrow);
    m_button->setToolTip(shown == m_text ? QString() : m_text);
}

void TreePanelHeader::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    // The button has its new width once the layout has run.
    QTimer::singleShot(0, this, &TreePanelHeader::refresh);
}

QMenu *TreePanelHeader::buildMenu()
{
    delete m_menu;
    m_menu = new QMenu(this);
    for (int i = 0; i < m_store->count(); ++i) {
        QAction *tree = m_menu->addAction(m_store->itemText(i));
        tree->setCheckable(true);
        tree->setChecked(i == m_store->currentIndex());
        connect(tree, &QAction::triggered, m_store, [store = m_store, i] { store->setCurrentIndex(i); });
    }
    if (m_newTree) {
        if (!m_menu->isEmpty())
            m_menu->addSeparator();
        m_menu->addAction(m_newTree);
    }
    if (m_store->currentIndex() >= 0 && m_fillTreeItems) {
        m_menu->addSeparator();
        m_fillTreeItems(m_menu);
    }
    return m_menu;
}

void TreePanelHeader::showMenu()
{
    QMenu *menu = buildMenu();
    if (menu->isEmpty())
        return;
    menu->popup(m_button->mapToGlobal(QPoint(0, m_button->height())));
}

} // namespace pl
