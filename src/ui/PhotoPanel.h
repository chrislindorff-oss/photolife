#pragma once

#include <QFrame>
#include <QList>
#include <QString>

class QLabel;
class QVBoxLayout;

namespace pl {

// A photo's details beside the photos, the same in every view that has one
// (Organise New Photos, Review Unmatched): its name, a line under it, marks
// such as Reject or Best shot, rows of details, and then the view's own
// sections -- buttons, a list of candidates, whatever the view needs.
class PhotoPanel : public QFrame
{
    Q_OBJECT

public:
    // A mark's colour, from the theme.
    enum class Tone { Error, Gold, Accent, Ok, Warn, Muted };
    struct Badge
    {
        Tone tone = Tone::Accent;
        QString text;
    };
    struct Row
    {
        QString heading;   // "Where"
        QString html;      // its value, as rich text (muted() for "none")
        QString tooltip;
    };

    explicit PhotoPanel(QWidget *parent = nullptr);

    // Nothing to show: `text` ("Select a photo") in place of the details;
    // the sections stay (a view disables what can't be used).
    void showEmpty(const QString &text = {});
    bool isEmptyShown() const;
    // The photo: `subtitleHtml` is rich text. Shows the details again.
    void setHeader(const QString &title, const QString &subtitleHtml, const QList<Badge> &badges = {});
    // The title in italics (a scientific name) until the next setHeader().
    void setTitleItalic(bool on);
    void setRows(const QList<Row> &rows);
    // A view's own part, below the details (and a heading over it, if given).
    // A section with a stretch takes the panel's spare height (a list).
    void addSection(QWidget *section, const QString &heading = {}, int stretch = 0);
    // Above the rows, under the names and marks: what matters most about it.
    void addLead(QWidget *lead);
    // About `chars` average characters wide; it follows the text size.
    void setWidthChars(int chars);
    // On the viewer's dark chrome: its text, muted text, marks and links in
    // the viewer's colours (views.qss, and the colours it writes itself).
    void setOnDark(bool onDark);
    bool isOnDark() const { return m_onDark; }
    // A mark's colour here (tests).
    QColor toneColour(Tone tone) const;

    QString title() const { return m_titleText; }
    bool titleItalic() const { return m_titleItalic; }
    QString subtitleHtml() const { return m_subtitleHtml; }
    QString badgesText() const;   // the marks, plain, for tests
    QList<Row> rows() const { return m_rowData; }

    // "<span style='color:muted'>text</span>", in the theme's muted text colour.
    static QString muted(const QString &text);
    // A heading in the panel's style (small, bold, muted), for a view's sections.
    static QLabel *heading(const QString &text, QWidget *parent);

protected:
    void changeEvent(QEvent *event) override;

private:
    void render();
    void applyWidth();

    QLabel *m_empty = nullptr;
    QWidget *m_details = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_subtitle = nullptr;
    QLabel *m_badges = nullptr;
    QVBoxLayout *m_rowsLayout = nullptr;
    QVBoxLayout *m_sections = nullptr;
    QVBoxLayout *m_layout = nullptr;
    QList<QLabel *> m_rowLabels;   // heading, value, heading, value...
    QString m_titleText;
    bool m_titleItalic = false;
    QString m_subtitleHtml;
    QList<Badge> m_badgeData;
    QList<Row> m_rowData;
    int m_widthChars = 32;
    bool m_onDark = false;
};

} // namespace pl
