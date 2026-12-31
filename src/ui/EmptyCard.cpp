#include "ui/EmptyCard.h"

#include <QAction>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include <functional>

namespace pl {

EmptyCard::EmptyCard(QWidget *parent) : QWidget(parent)
{
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("emptyCard"));   // the card style (views.qss)
    card->setMaximumWidth(520);
    m_frame = card;
    m_title = new QLabel(card);
    m_title->setObjectName(QStringLiteral("emptyTitle"));
    m_title->setAlignment(Qt::AlignCenter);
    m_title->setWordWrap(true);
    QFont f = m_title->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.2);
    m_title->setFont(f);
    m_text = new QLabel(card);
    m_text->setAlignment(Qt::AlignCenter);
    m_text->setWordWrap(true);
    m_text->setTextFormat(Qt::RichText);
    // They wrap: never what makes the window wider.
    m_title->setMinimumWidth(1);
    m_text->setMinimumWidth(1);
    m_progress = new QProgressBar(card);
    m_progress->setTextVisible(false);
    m_progress->hide();
    m_buttons = new QHBoxLayout;
    m_buttons->addStretch(1);
    m_buttons->addStretch(1);

    auto *inner = new QVBoxLayout(card);
    m_inner = inner;
    inner->setContentsMargins(24, 20, 24, 20);
    inner->setSpacing(10);
    inner->addWidget(m_title);
    inner->addWidget(m_text);
    inner->addWidget(m_progress);
    inner->addLayout(m_buttons);

    auto *row = new QHBoxLayout;
    m_row = row;
    row->addStretch(1);
    row->addWidget(card, 3);
    row->addStretch(1);
    auto *layout = new QVBoxLayout(this);
    m_outer = layout;
    m_outerMargins = layout->contentsMargins();
    layout->addStretch(1);
    layout->addLayout(row);
    layout->addStretch(2);
}

void EmptyCard::setCompact(bool compact)
{
    m_frame->setProperty("compact", compact);   // less padding (views.qss)
    m_inner->setContentsMargins(compact ? QMargins(8, 12, 8, 12) : QMargins(24, 20, 24, 20));
    m_outer->setContentsMargins(compact ? QMargins(0, 6, 0, 6) : m_outerMargins);
    m_row->setStretch(0, compact ? 0 : 1);
    m_row->setStretch(2, compact ? 0 : 1);
    m_buttons->setDirection(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
}

QPushButton *EmptyCard::addButton(const QString &text)
{
    auto *button = new QPushButton(text, this);
    button->hide();
    m_buttons->insertWidget(m_buttons->count() - 1, button);
    m_all << button;
    return button;
}

QPushButton *EmptyCard::addButton(QAction *action)
{
    QPushButton *button = addButton(action->text());
    m_actions.insert(button, action);
    const auto sync = [this, button, action] {
        button->setText(action->text());
        button->setEnabled(action->isEnabled());
        button->setToolTip(action->toolTip());
        if (button->isHidden() == (m_listed.contains(button) && action->isVisible()))
            showButtons();
    };
    sync();
    connect(action, &QAction::changed, button, sync);
    connect(button, &QPushButton::clicked, action, &QAction::trigger);
    return button;
}

void EmptyCard::setMessage(const QString &title, const QString &text, const QList<QPushButton *> &buttons)
{
    m_title->setText(title);
    m_text->setText(text);
    m_text->setVisible(!text.isEmpty());
    m_progress->hide();
    m_listed = buttons;
    showButtons();
}

void EmptyCard::showProgress(int done, int total)
{
    m_progress->setRange(0, qMax(0, total));
    m_progress->setValue(qBound(0, done, qMax(0, total)));
    m_progress->show();
}

void EmptyCard::showButtons()
{
    for (QPushButton *b : std::as_const(m_all)) {
        const QAction *action = m_actions.value(b);
        b->setVisible(m_listed.contains(b) && (!action || action->isVisible()));
    }
    // Measured again now: hiding a button invalidates only its parent's own
    // layout, and the rows nested in it (the buttons', the card's) keep
    // their old width -- which a stack counts even for a page not on show.
    std::function<void(QLayout *)> invalidate = [&invalidate](QLayout *layout) {
        for (int i = 0; i < layout->count(); ++i) {
            if (QLayout *inner = layout->itemAt(i)->layout())
                invalidate(inner);
        }
        layout->invalidate();
    };
    invalidate(m_frame->layout());
    invalidate(layout());
    m_frame->updateGeometry();
    updateGeometry();
}

QString EmptyCard::noTreeTitle(bool anyTrees)
{
    return anyTrees ? tr("Choose a reference tree") : tr("Make a reference tree");
}

QString EmptyCard::noTreeEnding(bool anyTrees)
{
    return anyTrees ? tr("Choose one at the top of the Reference Trees panel, or make one.")
                    : tr("Make one to start.");
}

bool EmptyCard::anyTrees(QPushButton *chooseTree) const
{
    const QAction *action = chooseTree ? actionOf(chooseTree) : nullptr;
    return !action || action->isVisible();
}

QString EmptyCard::title() const
{
    return m_title->text();
}

QString EmptyCard::text() const
{
    return m_text->text();
}

} // namespace pl
