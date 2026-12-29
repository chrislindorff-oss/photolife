#include "ui/ConfirmDialog.h"

#include "ui/DialogParts.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

ConfirmDialog::ConfirmDialog(const Confirm &c, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("confirmDialog"));
    setWindowTitle(c.title);
    setModal(true);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    auto *top = new QHBoxLayout;
    top->setSpacing(12);
    auto *glyph = new QLabel(c.risky ? QStringLiteral("\u26A0") : QStringLiteral("?"), this);
    glyph->setObjectName(QStringLiteral("confirmGlyph"));
    glyph->setProperty("risky", c.risky);
    glyph->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    top->addWidget(glyph, 0, Qt::AlignTop);

    auto *words = new QVBoxLayout;
    words->setSpacing(6);
    auto *text = new QLabel(c.text, this);
    text->setObjectName(QStringLiteral("confirmText"));
    text->setWordWrap(true);
    text->setTextFormat(Qt::AutoText);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text->setMinimumWidth(380);
    words->addWidget(text);
    if (!c.detail.isEmpty())
        words->addWidget(dialogIntro(c.detail, this));
    top->addLayout(words, 1);
    layout->addLayout(top);

    if (!c.items.isEmpty()) {
        auto *list = new QPlainTextEdit(this);
        list->setObjectName(QStringLiteral("confirmItems"));
        list->setReadOnly(true);
        list->setLineWrapMode(QPlainTextEdit::NoWrap);
        QStringList shown = c.items.mid(0, kMaxItems);
        if (c.items.size() > kMaxItems)
            shown << tr("\u2026 and %n more", nullptr, int(c.items.size() - kMaxItems));
        list->setPlainText(shown.join(QLatin1Char('\n')));
        const int lines = int(qMin<qsizetype>(shown.size(), 10));
        list->setFixedHeight(list->fontMetrics().lineSpacing() * lines + 16);
        layout->addWidget(list);
    }

    if (!c.option.isEmpty()) {
        m_option = new QCheckBox(c.option, this);
        m_option->setObjectName(QStringLiteral("confirmOption"));
        layout->addWidget(m_option);
    }

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto choice = [this](int i) {
        return [this, i] {
            m_choice = i;
            if (i < 0)
                reject();
            else
                accept();
        };
    };
    QList<QPushButton *> choices;   // 0 accept, then the extras
    auto *acceptButton = new QPushButton(c.accept.isEmpty() ? tr("OK") : c.accept, this);
    acceptButton->setObjectName(QStringLiteral("confirmAccept"));
    if (c.risky)
        acceptButton->setProperty("risk", QStringLiteral("danger"));
    connect(acceptButton, &QPushButton::clicked, this, choice(0));
    buttons->addWidget(acceptButton);
    choices << acceptButton;
    for (int i = 0; i < c.extra.size(); ++i) {
        auto *b = new QPushButton(c.extra.at(i), this);
        b->setObjectName(QStringLiteral("confirmExtra"));
        connect(b, &QPushButton::clicked, this, choice(i + 1));
        buttons->addWidget(b);
        choices << b;
    }
    auto *cancel = new QPushButton(c.cancel.isEmpty() ? tr("Cancel") : c.cancel, this);
    cancel->setObjectName(QStringLiteral("confirmCancel"));
    connect(cancel, &QPushButton::clicked, this, choice(-1));
    buttons->addWidget(cancel);
    layout->addLayout(buttons);

    // Enter does the safe thing when it's risky; otherwise what was asked.
    for (QPushButton *b : findChildren<QPushButton *>())
        b->setAutoDefault(false);
    const int which = c.byDefault == -2 ? (c.risky ? -1 : 0) : c.byDefault;
    QPushButton *byDefault = which >= 0 && which < choices.size() ? choices.at(which) : cancel;
    byDefault->setDefault(true);
    if (byDefault == cancel)
        cancel->setProperty("quiet", true);   // the default, without the accent fill
    byDefault->setFocus();
}

bool ConfirmDialog::optionTicked() const
{
    return m_option && m_option->isChecked();
}

int ConfirmDialog::choose(QWidget *parent, const Confirm &confirm, bool *option)
{
    ConfirmDialog dialog(confirm, parent);
    dialog.exec();
    if (option)
        *option = dialog.optionTicked();
    return dialog.choice();
}

} // namespace pl
