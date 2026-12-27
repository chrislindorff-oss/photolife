#pragma once

#include <QDialog>
#include <QList>
#include <QString>
#include <QWidget>

class QAction;
class QGridLayout;
class QHBoxLayout;

namespace pl {

// One key and what it does there: {"N", "name"}.
struct KeyHint
{
    QString key;
    QString what;
};

// Keys under a heading: "Organise New Photos: Name & cull", "Everywhere".
struct KeySection
{
    QString title;
    QList<KeyHint> keys;
};

// The menu actions that have a shortcut, as hints: their text without its
// '&' (or "…"), and the shortcut as this system writes it. Submenus are
// looked through; hidden actions (Advanced ones in Basic) are left out, and
// a shortcut is listed once.
QList<KeyHint> keysFromActions(const QList<QAction *> &actions);

// A row of key caps and their words: "[N] name  [R] reject ...". Those that
// don't fit are left off rather than squeezed (Keys… lists them all).
class KeyChips : public QWidget
{
    Q_OBJECT

public:
    explicit KeyChips(QWidget *parent = nullptr);
    void setKeys(const QList<KeyHint> &keys);
    const QList<KeyHint> &keys() const { return m_keys; }
    int shownCount() const;   // how many fit

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void fit();

    QHBoxLayout *m_layout = nullptr;
    QList<KeyHint> m_keys;
    QList<QWidget *> m_chips;
};

// Help → Keyboard Shortcuts… (or ?): the keys of the view you're in, those
// that work everywhere, and the full-size viewer's. Not modal, and shown
// without taking the keyboard, so it can stay open beside the photos.
class KeysDialog : public QDialog
{
    Q_OBJECT

public:
    explicit KeysDialog(const QList<KeySection> &sections, QWidget *parent = nullptr);
    void setSections(const QList<KeySection> &sections);
    const QList<KeySection> &sections() const { return m_sections; }

private:
    QList<KeySection> m_sections;
    QWidget *m_content = nullptr;
};

} // namespace pl
