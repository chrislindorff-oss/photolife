#pragma once

#include <QTextCursor>
#include <QWidget>

class QLabel;
class QLineEdit;
class QTextBrowser;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pl {

// The offline help over the bundled :/help/ pages, in a window of its own:
// a contents list beside the page, built from its headings (filtered to the
// sections that mention what's typed in the search box); a search box that
// finds in the page (Enter the next match, Shift+Enter the previous, "3 of
// 12"); Back and Forward. Its size and place are remembered.
class HelpWindow : public QWidget
{
    Q_OBJECT

public:
    explicit HelpWindow(QWidget *parent = nullptr);

    // Shows the window, raising it, and scrolls to `anchor` if given.
    void showPage(const QString &anchor = {});

    // For tests: the search, as typing it and pressing Enter / Shift+Enter.
    void search(const QString &text);
    void findNext(bool backward = false);
    int matchCount() const { return int(m_matches.size()); }
    int currentMatch() const { return m_current; }   // 0-based; -1 when none

protected:
    void hideEvent(QHideEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Heading
    {
        int level = 2;
        QString title;
        QString anchor;     // empty when the heading has no id
        QString text;       // the section's words, for the contents filter
    };
    void settleLayout();
    void buildContents();
    void filterContents(const QString &text);
    void goToHeading(int index);
    void followScroll();
    void findMatches();
    void showMatch();
    QTextBlock headingBlock(int index) const;

    QTextBrowser *m_browser = nullptr;
    QTreeWidget *m_contents = nullptr;
    QLineEdit *m_search = nullptr;
    QLabel *m_count = nullptr;
    QList<Heading> m_headings;
    QTimer *m_relayout = nullptr;
    QList<QTextCursor> m_matches;
    int m_current = -1;
};

} // namespace pl
