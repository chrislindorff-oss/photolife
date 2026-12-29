#include "ui/DialogParts.h"

#include "ui/RowDelegate.h"

#include <QAbstractItemView>

#include <QGroupBox>
#include <QPushButton>
#include <QStyle>

namespace pl {

QLabel *dialogIntro(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("dialogIntro"));
    label->setProperty("dialogPart", QStringLiteral("intro"));   // styled even when renamed
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    label->setOpenExternalLinks(true);
    return label;
}

QLabel *dialogSummary(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QStringLiteral("dialogSummary"));
    label->setProperty("dialogPart", QStringLiteral("summary"));
    label->setWordWrap(true);
    return label;
}

QGroupBox *dialogSection(const QString &title, QWidget *parent)
{
    auto *box = new QGroupBox(title, parent);
    box->setObjectName(QStringLiteral("dialogSection"));
    return box;
}

void useRows(QAbstractItemView *view)
{
    view->setItemDelegate(new RowDelegate(view));
    view->setProperty("rows", true);
    view->setAlternatingRowColors(false);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
}

namespace {
void repolish(QWidget *w)
{
    w->style()->unpolish(w);
    w->style()->polish(w);
}
} // namespace

void markRisky(QPushButton *button)
{
    button->setProperty("risk", QStringLiteral("danger"));
    repolish(button);
}

void markQuietDefault(QPushButton *button)
{
    button->setDefault(true);
    button->setProperty("quiet", true);
    repolish(button);
}

DialogMessage::DialogMessage(QWidget *parent)
    : QLabel(parent)
{
    setObjectName(QStringLiteral("dialogMessage"));
    setProperty("dialogPart", QStringLiteral("message"));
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
