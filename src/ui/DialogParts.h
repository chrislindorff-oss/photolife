#pragma once

#include <QLabel>
#include <QString>

class QAbstractItemView;
class QGroupBox;
class QPushButton;
class QWidget;

namespace pl {

// The pieces every redesigned dialog is made of, so they look and behave
// alike: the muted intro under the title, a bold summary line, a group, and
// the inline message that replaces a message box.

// "#dialogIntro": what the dialog is for, in a line or two.
QLabel *dialogIntro(const QString &text, QWidget *parent);
// "#dialogSummary": the one bold line saying what's here ("12 files have a copy").
QLabel *dialogSummary(QWidget *parent);
// A titled group of controls.
QGroupBox *dialogSection(const QString &title, QWidget *parent);

// Draw a list's items as two-line rows (RowDelegate: bold name and chips, a
// muted detail and a count), in the rounded list frame the dialogs share.
void useRows(QAbstractItemView *view);

// A button that deletes, removes or overwrites: filled red (risk="danger").
void markRisky(QPushButton *button);
// The safe button as the default, outlined rather than filled, beside a risky one.
void markQuietDefault(QPushButton *button);

// Sizes `dialog` to `width` and the height its wrapped text needs there
// (polished first, so the style sheet's fonts and margins count).
void fitToWidth(QWidget *dialog, int width);

// "#dialogMessage[tone]": a result or problem shown in the dialog itself.
// Hidden while there's nothing to say.
class DialogMessage : public QLabel
{
    Q_OBJECT

public:
    explicit DialogMessage(QWidget *parent = nullptr);

    // tone: ok | warn | error | muted
    void show(const QString &text, const QString &tone = QStringLiteral("muted"));
    void clear();
    QString tone() const { return property("tone").toString(); }
};

} // namespace pl
