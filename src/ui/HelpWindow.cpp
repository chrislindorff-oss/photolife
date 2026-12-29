#include "ui/HelpWindow.h"

#include "pl/Version.h"
#include "settings/Settings.h"
#include "ui/ThemeManager.h"

#include <QAction>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QScreen>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

namespace {
const QString kHelpPage = QStringLiteral("qrc:/help/help.html");
constexpr int kHeadingRole = Qt::UserRole + 1;
} // namespace

HelpWindow::HelpWindow(QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setWindowTitle(tr("%1 Help").arg(QString::fromLatin1(kAppName)));
    setObjectName(QStringLiteral("helpWindow"));

    m_browser = new QTextBrowser(this);
    m_browser->setObjectName(QStringLiteral("helpPage"));
    m_browser->setOpenExternalLinks(false);
    m_browser->setSearchPaths({QStringLiteral(":/help")});
    // Qt lays a long page out a bit at a time; when the width changes while
    // it's doing that (the window opening, resized, the contents dragged
    // wider), whole stretches of the page can be left without lines -- blank
    // when scrolled to. So once the size settles the page is laid out again
    // in one go (well under a tenth of a second).
    m_relayout = new QTimer(this);
    m_relayout->setSingleShot(true);
    m_relayout->setInterval(60);
    connect(m_relayout, &QTimer::timeout, this, &HelpWindow::settleLayout);
    m_browser->viewport()->installEventFilter(this);
    // Sized by View > Appearance's text size: again, and the page reloaded,
    // when it changes.
    followTheme(this, [this] {
        const double scale = ThemeManager::instance().colors().fontScale;
        const auto pt = [scale](double size) { return QString::number(size * scale, 'f', 1); };
        m_browser->document()->setDefaultStyleSheet(
            QStringLiteral("body { font-size: %1pt; }"
                           "h1 { font-size: %2pt; }"
                           "h2 { font-size: %3pt; margin-top: 18px; }"
                           "tt, pre { font-family: monospace; }"
                           "pre { background: palette(alternate-base); padding: 8px; }"
                           "table { margin: 6px 0; }"
                           "a { text-decoration: none; }")
                .arg(pt(10.5), pt(17), pt(13)));
        if (!m_browser->source().isEmpty()) {
            m_browser->reload();
            m_relayout->start();
            buildContents();
            findMatches();
        }
    });

    // Open http(s) links in the system browser; keep qrc: navigation in-window.
    connect(m_browser, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme().startsWith(QLatin1String("http")))
            QDesktopServices::openUrl(url);
        else
            m_browser->setSource(url);
    });

    // Contents: the page's headings.
    m_contents = new QTreeWidget(this);
    m_contents->setObjectName(QStringLiteral("helpContents"));
    m_contents->setHeaderHidden(true);
    m_contents->setProperty("rows", true);
    m_contents->setRootIsDecorated(true);
    m_contents->setUniformRowHeights(true);
    connect(m_contents, &QTreeWidget::itemClicked, this,
            [this](QTreeWidgetItem *item) { goToHeading(item->data(0, kHeadingRole).toInt()); });
    connect(m_contents, &QTreeWidget::itemActivated, this,
            [this](QTreeWidgetItem *item) { goToHeading(item->data(0, kHeadingRole).toInt()); });

    // The bar: Back, Forward, then the search.
    auto *bar = new QToolBar(this);
    bar->setObjectName(QStringLiteral("helpBar"));
    QAction *back = bar->addAction(tr("Back"));
    QAction *forward = bar->addAction(tr("Forward"));
    back->setShortcut(QKeySequence::Back);
    forward->setShortcut(QKeySequence::Forward);
    back->setToolTip(tr("Back (%1)").arg(QKeySequence(QKeySequence::Back).toString(QKeySequence::NativeText)));
    forward->setToolTip(
        tr("Forward (%1)").arg(QKeySequence(QKeySequence::Forward).toString(QKeySequence::NativeText)));
    connect(back, &QAction::triggered, m_browser, &QTextBrowser::backward);
    connect(forward, &QAction::triggered, m_browser, &QTextBrowser::forward);
    connect(m_browser, &QTextBrowser::backwardAvailable, back, &QAction::setEnabled);
    connect(m_browser, &QTextBrowser::forwardAvailable, forward, &QAction::setEnabled);
    back->setEnabled(false);
    forward->setEnabled(false);

    auto *spacer = new QWidget(bar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);
    m_count = new QLabel(bar);
    m_count->setObjectName(QStringLiteral("helpMatches"));
    m_count->setProperty("dialogPart", QStringLiteral("intro"));
    bar->addWidget(m_count);
    m_search = new QLineEdit(bar);
    m_search->setObjectName(QStringLiteral("helpSearch"));
    m_search->setPlaceholderText(tr("Search help"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(240);
    m_search->setToolTip(tr("Enter finds the next match, Shift+Enter the previous one"));
    m_search->installEventFilter(this);
    bar->addWidget(m_search);
    auto *find = new QAction(tr("Search Help"), this);
    find->setShortcut(QKeySequence::Find);
    connect(find, &QAction::triggered, this, [this] {
        m_search->setFocus();
        m_search->selectAll();
    });
    addAction(find);
    connect(m_search, &QLineEdit::textChanged, this, &HelpWindow::search);

    auto *split = new QSplitter(this);
    split->setObjectName(QStringLiteral("helpSplit"));
    split->addWidget(m_contents);
    split->addWidget(m_browser);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({240, 640});
    split->setChildrenCollapsible(false);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(bar);
    layout->addWidget(split, 1);

    m_browser->setSource(QUrl(kHelpPage));
    buildContents();
    connect(m_browser, &QTextBrowser::sourceChanged, this, [this] {
        m_relayout->start();
        buildContents();
        findMatches();
    });
    //FOLLOW connect(m_browser->verticalScrollBar(), &QScrollBar::valueChanged, this, &HelpWindow::followScroll);

    if (!restoreGeometry(Settings().helpGeometry())) {
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QSize s = screen->availableSize();
            resize(qMin(1060, s.width() - 80), qMin(760, s.height() - 80));
        } else {
            resize(960, 680);
        }
    }
}

// The page laid out again in one go (see the constructor), now if it's due.
void HelpWindow::settleLayout()
{
    m_relayout->stop();
    QTextDocument *doc = m_browser->document();
    doc->markContentsDirty(0, doc->characterCount());
}

void HelpWindow::hideEvent(QHideEvent *event)
{
    Settings().setHelpGeometry(saveGeometry());
    QWidget::hideEvent(event);
}

void HelpWindow::showPage(const QString &anchor)
{
    show();
    raise();
    activateWindow();
    if (anchor.isEmpty())
        return;
    if (m_browser->source().toString(QUrl::RemoveFragment) != kHelpPage)
        m_browser->setSource(QUrl(kHelpPage));
    settleLayout();
    m_browser->scrollToAnchor(anchor);
}

// --- Contents -------------------------------------------------------------------

QTextBlock HelpWindow::headingBlock(int index) const
{
    int n = 0;
    for (QTextBlock b = m_browser->document()->begin(); b.isValid(); b = b.next()) {
        const int level = b.blockFormat().headingLevel();
        if ((level == 2 || level == 3) && b.text().trimmed() != tr("Contents") && n++ == index)
            return b;
    }
    return {};
}

void HelpWindow::buildContents()
{
    if (qEnvironmentVariableIsSet("NOBUILD")) return;
    m_headings.clear();
    Heading *current = nullptr;
    for (QTextBlock b = m_browser->document()->begin(); b.isValid(); b = b.next()) {
        const int level = b.blockFormat().headingLevel();
        if (level == 2 || level == 3) {
            if (b.text().trimmed() == tr("Contents")) {   // the page's own list of links
                current = nullptr;
                continue;
            }
            Heading h;
            h.level = level;
            h.title = b.text().trimmed();
            for (auto it = b.begin(); !it.atEnd() && h.anchor.isEmpty(); ++it) {
                const QStringList names = it.fragment().charFormat().anchorNames();
                if (!names.isEmpty())
                    h.anchor = names.first();
            }
            if (h.anchor.isEmpty()) {
                const QStringList names = b.charFormat().anchorNames();
                if (!names.isEmpty())
                    h.anchor = names.first();
            }
            h.text = h.title;
            m_headings << h;
            current = &m_headings.last();
        } else if (current && level == 0) {
            current->text += QLatin1Char(' ') + b.text();
        }
    }

    const QSignalBlocker block(m_contents);
    m_contents->clear();
    QTreeWidgetItem *parent = nullptr;
    for (int i = 0; i < m_headings.size(); ++i) {
        const Heading &h = m_headings.at(i);
        QTreeWidgetItem *item = h.level == 3 && parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_contents);
        item->setText(0, h.title);
        item->setToolTip(0, h.title);
        item->setData(0, kHeadingRole, i);
        if (h.level == 2)
            parent = item;
    }
    m_contents->expandAll();
    filterContents(m_search ? m_search->text() : QString());
}

void HelpWindow::filterContents(const QString &text)
{
    const QString term = text.trimmed();
    for (int i = 0; i < m_contents->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = m_contents->topLevelItem(i);
        auto matches = [&](QTreeWidgetItem *item) {
            return term.isEmpty()
                   || m_headings.value(item->data(0, kHeadingRole).toInt()).text.contains(term, Qt::CaseInsensitive);
        };
        bool anyChild = false;
        for (int c = 0; c < top->childCount(); ++c) {
            const bool shown = matches(top->child(c));
            top->child(c)->setHidden(!shown);
            anyChild = anyChild || shown;
        }
        top->setHidden(!matches(top) && !anyChild);
    }
}

void HelpWindow::goToHeading(int index)
{
    if (index < 0 || index >= m_headings.size())
        return;
    const Heading &h = m_headings.at(index);
    settleLayout();
    if (!h.anchor.isEmpty()) {   // through setSource, so Back comes back here
        m_browser->setSource(QUrl(kHelpPage + QLatin1Char('#') + h.anchor));
        return;
    }
    if (m_browser->source().toString(QUrl::RemoveFragment) != kHelpPage)
        m_browser->setSource(QUrl(kHelpPage));
    const QTextBlock b = headingBlock(index);
    if (b.isValid()) {   // to the end of the page, then back: the heading ends up at the top
        m_browser->moveCursor(QTextCursor::End);
        m_browser->setTextCursor(QTextCursor(b));
        m_browser->ensureCursorVisible();
    }
}

// The contents follow the page: the section being read is the one selected.
void HelpWindow::followScroll()
{
    if (m_headings.isEmpty())
        return;
    // By where the text at the top of the page is in the document, not by
    // asking the layout where each heading is (that would lay out the page
    // ahead of Qt's own layout, and parts of it then don't show).
    const int top = m_browser->cursorForPosition(QPoint(0, 8)).position();
    int index = 0, n = 0;
    for (QTextBlock b = m_browser->document()->begin(); b.isValid(); b = b.next()) {
        const int level = b.blockFormat().headingLevel();
        if ((level != 2 && level != 3) || b.text().trimmed() == tr("Contents"))
            continue;
        if (b.position() > top)
            break;
        index = n++;
    }
    QTreeWidgetItemIterator it(m_contents);
    for (; *it; ++it)
        if ((*it)->data(0, kHeadingRole).toInt() == index) {
            const QSignalBlocker block(m_contents);
            m_contents->setCurrentItem(*it);
            m_contents->scrollToItem(*it);
            break;
        }
}

// --- Search ---------------------------------------------------------------------

void HelpWindow::search(const QString &text)
{
    if (m_search->text() != text)
        m_search->setText(text);   // comes back here through textChanged
    else {
        filterContents(text);
        findMatches();
        if (!m_matches.isEmpty()) {
            // The first match from where the page is being read.
            const int from = m_browser->cursorForPosition(QPoint(0, 0)).position();
            m_current = 0;
            for (int i = 0; i < m_matches.size(); ++i)
                if (m_matches.at(i).selectionStart() >= from) {
                    m_current = i;
                    break;
                }
            showMatch();
        }
    }
}

void HelpWindow::findMatches()
{
    m_matches.clear();
    m_current = -1;
    const QString term = m_search ? m_search->text().trimmed() : QString();
    QList<QTextEdit::ExtraSelection> marks;
    if (term.size() >= 2) {
        const QColor mark = ThemeManager::instance().colors().selectedRow;
        for (QTextCursor c = m_browser->document()->find(term); !c.isNull();
             c = m_browser->document()->find(term, c)) {
            m_matches << c;
            QTextEdit::ExtraSelection sel;
            sel.cursor = c;
            sel.format.setBackground(mark);
            marks << sel;
        }
    }
    m_browser->setExtraSelections(marks);
    if (term.size() < 2)
        m_count->clear();
    else if (m_matches.isEmpty())
        m_count->setText(tr("No matches"));
    else
        m_count->setText(tr("%n match(es)", nullptr, int(m_matches.size())));
}

void HelpWindow::findNext(bool backward)
{
    if (m_matches.isEmpty())
        return;
    const int n = int(m_matches.size());
    m_current = m_current < 0 ? (backward ? n - 1 : 0) : (m_current + (backward ? n - 1 : 1)) % n;
    showMatch();
}

void HelpWindow::showMatch()
{
    if (m_current < 0 || m_current >= m_matches.size())
        return;
    if (m_relayout->isActive())
        settleLayout();
    m_browser->setTextCursor(m_matches.at(m_current));
    m_browser->ensureCursorVisible();
    // A third of the way down rather than at the edge.
    QScrollBar *bar = m_browser->verticalScrollBar();
    bar->setValue(bar->value() + m_browser->cursorRect().top() - m_browser->viewport()->height() / 3);
    m_count->setText(tr("%1 of %2").arg(m_current + 1).arg(m_matches.size()));
}

bool HelpWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_browser->viewport() && event->type() == QEvent::Resize)
        m_relayout->start();
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            findNext(key->modifiers() & Qt::ShiftModifier);
            return true;
        }
        if (key->key() == Qt::Key_Escape && !m_search->text().isEmpty()) {
            m_search->clear();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace pl
