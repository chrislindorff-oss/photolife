#include "ui/DialogParts.h"

#include <QGroupBox>
#include <QStyle>

namespace pl {

QLabel *dialogIntro(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("dialogIntro"));
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    label->setOpenExternalLinks(true);
    return label;
}

QLabel *dialogSummary(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QStringLiteral("dialogSummary"));
    label->setWordWrap(true);
    return label;
}

QGroupBox *dialogSection(const QString &title, QWidget *parent)
{
    auto *box = new QGroupBox(title, parent);
    box->setObjectName(QStringLiteral("dialogSection"));
    return box;
}

DialogMessage::DialogMessage(QWidget *parent)
    : QLabel(parent)
{
    setObjectName(QStringLiteral("dialogMessage"));
    setWordWrap(true);
    setTextInteractionFlags(Qt::TextSelectableByMouse);
    QLabel::hide();
}

void DialogMessage::show(const QString &text, const QString &tone)
{
    setText(text);
    setProperty("tone", tone);
    style()->unpolish(this);
    style()->polish(this);
    setVisible(!text.isEmpty());
}

void DialogMessage::clear()
{
    setText(QString());
    QLabel::hide();
}

} // namespace pl
