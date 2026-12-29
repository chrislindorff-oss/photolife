#include "ui/DialogParts.h"

#include "ui/RowDelegate.h"

#include <QAbstractItemView>

#include <QGroupBox>
#include <QEvent>
#include <QLayout>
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

namespace {
// Re-measures every layout under `w`, so cached heights from before the
// style sheet was applied don't count.
void invalidateAll(QWidget *w)
{
    if (QLayout *l = w->layout())
        l->invalidate();
    for (QWidget *child : w->findChildren<QWidget *>())
        if (QLayout *l = child->layout())
            l->invalidate();
}

int heightAt(QWidget *dialog, int width)
{
    QLayout *layout = dialog->layout();
    if (!layout)
        return dialog->height();
    invalidateAll(dialog);
    layout->activate();
    const int height = layout->hasHeightForWidth() ? layout->totalHeightForWidth(width) : layout->totalSizeHint().height();
    return std::max(height, layout->totalMinimumSize().height());
}

// Sizes the dialog once, when it's first shown: everything is polished by then.
class FitOnShow : public QObject
{
public:
    FitOnShow(QWidget *dialog, int width) : QObject(dialog), m_width(width) { dialog->installEventFilter(this); }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show) {
            auto *dialog = static_cast<QWidget *>(watched);
            const int width = std::max(m_width, dialog->width());
            dialog->resize(width, heightAt(dialog, width));
            dialog->removeEventFilter(this);
            deleteLater();
        }
        return false;
    }

private:
    int m_width;
};
} // namespace

void fitToWidth(QWidget *dialog, int width)
{
    dialog->setMinimumWidth(width);
    dialog->ensurePolished();
    for (QWidget *child : dialog->findChildren<QWidget *>())
        child->ensurePolished();
    dialog->resize(width, heightAt(dialog, width));
    new FitOnShow(dialog, width);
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
