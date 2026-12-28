#include "ui/KeysDialog.h"

#include <QAction>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QScreen>
#include <QScrollArea>
#include <QSet>
#include <QVBoxLayout>

namespace pl {

namespace {

void collect(const QList<QAction *> &actions, QList<KeyHint> &out, QSet<QString> &seen)
{
    for (QAction *a : actions) {
        if (!a || a->isSeparator() || !a->isVisible())
            continue;
        if (QMenu *menu = a->menu()) {
            collect(menu->actions(), out, seen);
            continue;
        }
        if (a->shortcut().isEmpty())
            continue;
        const QString key = a->shortcut().toString(QKeySequence::NativeText);
        if (seen.contains(key))
            continue;
        seen.insert(key);
        QString text = a->text();
        text.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
        text.remove(QLatin1Char('&'));
        text.replace(QStringLiteral("\x01"), QStringLiteral("&"));
        if (text.endsWith(QStringLiteral("…")))
            text.chop(1);
        out.append({key, text});
    }
}

} // namespace

QList<KeyHint> keysFromActions(const QList<QAction *> &actions)
{
    QList<KeyHint> out;
    QSet<QString> seen;
    collect(actions, out, seen);
    return out;
}

// ------------------------------------------------------------------- KeyChips

KeyChips::KeyChips(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("keyChips"));
    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(12);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);   // never widens the window
}

void KeyChips::setKeys(const QList<KeyHint> &keys)
{
    m_keys = keys;
    qDeleteAll(m_chips);
    m_chips.clear();
    while (QLayoutItem *item = m_layout->takeAt(0))
        delete item;
    for (const KeyHint &k : keys) {
        auto *chip = new QWidget(this);
        auto *row = new QHBoxLayout(chip);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(4);
        auto *cap = new QLabel(k.key, chip);
        cap->setProperty("keycap", true);   // views.qss
        auto *word = new QLabel(k.what, chip);
        word->setProperty("keyHint", true);
        row->addWidget(cap);
        row->addWidget(word);
        m_layout->addWidget(chip);
        m_chips << chip;
    }
    m_layout->addStretch(1);
    fit();
}

int KeyChips::shownCount() const
{
    return int(std::count_if(m_chips.cbegin(), m_chips.cend(), [](QWidget *c) { return !c->isHidden(); }));
}

void KeyChips::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fit();
}

void KeyChips::fit()
{
    int used = 0;
    bool room = true;
    for (QWidget *chip : std::as_const(m_chips)) {
        used += chip->sizeHint().width();
        room = room && used <= width();
        chip->setVisible(room);
        used += 12;
    }
}

// ----------------------------------------------------------------- KeysDialog

KeysDialog::KeysDialog(const QList<KeySection> &sections, QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("keysDialog"));
    setWindowTitle(tr("Keyboard Shortcuts"));
    // Beside the photos, without taking the keys from them.
    setAttribute(Qt::WA_ShowWithoutActivating);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_content = new QWidget(scroll);
    scroll->setWidget(m_content);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(scroll, 1);
    layout->addWidget(buttons);
    setSections(sections);
}

void KeysDialog::setSections(const QList<KeySection> &sections)
{
    m_sections = sections;
    delete m_content->layout();
    qDeleteAll(m_content->findChildren<QWidget *>(Qt::FindDirectChildrenOnly));
    auto *grid = new QGridLayout(m_content);
    grid->setHorizontalSpacing(12);
    grid->setColumnStretch(1, 1);
    int row = 0;
    for (const KeySection &section : sections) {
        if (section.keys.isEmpty())
            continue;
        auto *heading = new QLabel(section.title, m_content);
        QFont f = heading->font();
        f.setBold(true);
        heading->setFont(f);
        if (row > 0)
            grid->setRowMinimumHeight(row++, 8);
        grid->addWidget(heading, row++, 0, 1, 2);
        for (const KeyHint &k : section.keys) {
            auto *cap = new QLabel(k.key, m_content);
            cap->setProperty("keycap", true);   // views.qss
            grid->addWidget(cap, row, 0, Qt::AlignRight | Qt::AlignVCenter);
            // One line each (a wrapped label in a grid is given too little height).
            grid->addWidget(new QLabel(k.what, m_content), row++, 1);
        }
    }
    grid->setRowStretch(row, 1);
    // Labels added while the window is open stay hidden until the event loop
    // shows them, and the layout's size leaves hidden ones out: show them now,
    // or switching view with the window open shrinks it to nothing.
    for (QWidget *w : m_content->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
        w->show();
    // As tall as it needs, up to most of the screen; it scrolls beyond that.
    const QSize content = m_content->sizeHint();
    const int maxHeight = screen() ? screen()->availableGeometry().height() * 4 / 5 : 800;
    resize(content.width() + 48, std::min(maxHeight, content.height() + 90));
}

} // namespace pl
