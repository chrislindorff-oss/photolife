#pragma once

#include <QMetaType>
#include <QPixmap>
#include <QString>
#include <QStyledItemDelegate>

namespace pl {

struct ThemeColors;

// One cell of a pair's row in the match window: a picture with its date and
// time beside it (the time large, so two can be compared at a glance), or,
// between them, how far apart they are.
struct MatchCell
{
    enum Kind { Moment, Apart } kind = Moment;
    QPixmap picture;
    bool pictureRight = false;   // the observation's: so the two times face each other
    QString date;
    QString time;                // Apart: the gap, in words
    QString detail;              // the file or species name; Apart: why it's to check
    QString tone;                // Apart: ok, muted or warn
    QString chip;                // Apart: "Check" or "Choose", in the warning colour
    bool dateDiffers = false;    // the date in the warning colour
    bool faint = false;          // nothing here, or it won't be copied
};

// Draws MatchCells: two-sided rows with a tick box at the left.
class MatchRowDelegate : public QStyledItemDelegate
{
public:
    enum Role { CellRole = Qt::UserRole + 40 };
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    static QFont timeFont(const QFont &base, double scale = 1.35);
    static QColor toneColour(const QString &tone, const ThemeColors &colours);
};

} // namespace pl

Q_DECLARE_METATYPE(pl::MatchCell)
