#include "ui/ReviewDecisionBar.h"

#include "ui/FlowLayout.h"
#include "util/TaxonNames.h"

#include <QAction>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace pl {
namespace {
constexpr int kMaxChoices = 5;

QString escaped(QString text)
{
    return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}
} // namespace

QString ReviewDecisionBar::Choice::label() const
{
    return names::ordered(name, commonName).first;
}

QString ReviewDecisionBar::Choice::fullLabel() const
{
    QString text = names::plain(name, commonName);
    if (!rank.isEmpty())
        text += QStringLiteral(" (%1)").arg(rank);
    return text;
}

ReviewDecisionBar::ReviewDecisionBar(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("reviewDecision"));   // views.qss
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

    m_question = new QLabel(this);
    m_question->setObjectName(QStringLiteral("reviewQuestion"));
    m_question->setTextFormat(Qt::RichText);
    m_question->setWordWrap(true);
    QFont big = m_question->font();
    big.setPointSizeF(big.pointSizeF() * 1.25);
    m_question->setFont(big);
    m_detail = new QLabel(this);
    m_detail->setProperty("keyHint", true);   // muted
    m_detail->setWordWrap(true);

    m_choiceRow = new QWidget(this);
    m_choiceFlow = new FlowLayout(m_choiceRow, 6, 6);
    search = new QLineEdit(m_choiceRow);
    search->setPlaceholderText(tr("Search for a taxon…"));
    search->setToolTip(tr("Search for a taxon by name (/ from the queue; Enter takes the first, Esc goes back)"));
    search->setClearButtonEnabled(true);
    search->setMinimumWidth(search->fontMetrics().averageCharWidth() * 30);
    search->setMaximumWidth(search->fontMetrics().averageCharWidth() * 46);
    search->installEventFilter(this);
    m_choiceFlow->addWidget(search);

    m_results = new QListWidget(this);
    m_results->setObjectName(QStringLiteral("reviewResults"));
    m_results->setFixedHeight(m_results->fontMetrics().height() * 8);
    m_results->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_results->setTextElideMode(Qt::ElideRight);
    m_results->installEventFilter(this);
    m_results->hide();
    connect(m_results, &QListWidget::itemClicked, this, &ReviewDecisionBar::takeResult);

    m_recentRow = new QWidget(this);
    m_recentFlow = new FlowLayout(m_recentRow, 6, 6);
    m_recentFlow->addWidget(new QLabel(tr("Used lately:"), m_recentRow));
    m_recentRow->hide();

    const auto button = [this](const QString &tip) {
        auto *b = new QPushButton(this);
        b->setToolTip(tip);
        b->setAutoDefault(false);
        b->setFocusPolicy(Qt::TabFocus);   // clicked, the keyboard stays with the queue
        return b;
    };
    confirm = button(tr("Give these photos this name (C or Ctrl+Enter)"));
    confirm->setDefault(true);
    skip = button(tr("Leave these photos here for later (S or Ctrl+Right)"));
    noMatch = button(tr("None of these names is right: the photos leave Review without one. They stay in your "
                        "library (R or Ctrl+Backspace)"));
    undo = button({});
    identify = button(tr("Ask iNaturalist's computer vision what this photo shows (I or Ctrl+Shift+I). The photo is "
                         "sent to be scored, not posted."));
    suggest = button(tr("Ask iNaturalist's computer vision about these photos: one photo per run of shots (taken "
                        "within 30 seconds of each other). They move to To Confirm for you to check. Nothing is "
                        "posted."));
    more = button(tr("More decisions"));
    more->setText(tr("More"));
    folder = button(tr("What can be done with the whole folder"));
    folder->setText(tr("Folder"));
    setKeyed(skip, tr("&Skip"), QStringLiteral("S"));
    setKeyed(identify, tr("&Identify"), QStringLiteral("I"));

    auto *moreMenu = new QMenu(more);
    moreMenu->setToolTipsVisible(true);
    genusAction = moreMenu->addAction(QString());
    placeAction = moreMenu->addAction(tr("This Folder Is a Place, Not a Species") + QStringLiteral("\tN"));
    placeAction->setToolTip(tr("Its name is a place or a general folder: these photos leave Review, and PhotoLife stops "
                               "reading the folder's name as a species"));
    moreMenu->addSeparator();
    treeAction = moreMenu->addAction(QString());
    identifyAction = moreMenu->addAction(tr("Identify with iNaturalist") + QStringLiteral("\tI"));
    viewAction = moreMenu->addAction(tr("View Full Size") + QStringLiteral("\tV"));
    more->setMenu(moreMenu);

    auto *folderMenu = new QMenu(folder);
    folderMenu->setToolTipsVisible(true);
    folderInfo = folderMenu->addAction(QString());
    folderInfo->setEnabled(false);
    applyAction = folderMenu->addAction(tr("Apply This Name to the Folder…") + QStringLiteral("\tCtrl+Shift+F"));
    applyAction->setToolTip(tr("Give the chosen name to every photo in Review from this folder"));
    subfoldersAction = folderMenu->addAction(tr("Include Subfolders"));
    subfoldersAction->setCheckable(true);
    ignoreAction = folderMenu->addAction(tr("Ignore Folder…"));
    ignoreAction->setToolTip(tr("Take every photo in this folder and its subfolders out of Review"));
    folderMenu->addSeparator();
    organiseAction = folderMenu->addAction(tr("Open in Organise"));
    organiseAction->setToolTip(tr("Name this folder's photos in Organise, a run of shots at a time"));
    suggestAction = folderMenu->addAction(tr("Suggest Names"));
    folder->setMenu(folderMenu);

    auto *decisions = new QWidget(this);
    auto *flow = new FlowLayout(decisions, 8, 6);
    for (QPushButton *b : {confirm, skip, noMatch, identify, suggest, more, folder})
        flow->addWidget(b);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(12, 10, 12, 10);
    m_layout->setSpacing(8);
    m_layout->addWidget(m_question);
    m_layout->addWidget(m_detail);
    m_layout->addWidget(m_choiceRow);
    m_layout->addWidget(m_results);
    m_layout->addWidget(m_recentRow);
    auto *decideRow = new QHBoxLayout;
    decideRow->addWidget(decisions, 1);
    decideRow->addWidget(undo, 0, Qt::AlignBottom);
    m_layout->addLayout(decideRow);
}

void ReviewDecisionBar::setKeyed(QPushButton *button, const QString &text, const QString &key)
{
    button->setText(QStringLiteral("%1  (%2)").arg(text, key));
}

void ReviewDecisionBar::setQuestion(const QString &question, const QString &detail)
{
    m_question->setText(question);
    m_detail->setText(detail);
    m_detail->setVisible(!detail.isEmpty());
}

void ReviewDecisionBar::setChoices(const QList<Choice> &choices, qint64 chosen)
{
    m_choices = choices.mid(0, kMaxChoices);
    m_chosen = chosen;
    rebuildChoices();
    emit chosenChanged();
}

void ReviewDecisionBar::choose(const Choice &choice)
{
    if (choice.inatId <= 0)
        return;
    if (std::none_of(m_choices.cbegin(), m_choices.cend(), [&](const Choice &c) { return c.inatId == choice.inatId; })) {
        m_choices.prepend(choice);
        if (m_choices.size() > kMaxChoices)
            m_choices.removeLast();
    }
    m_chosen = choice.inatId;
    rebuildChoices();
    emit chosenChanged();
}

ReviewDecisionBar::Choice ReviewDecisionBar::chosen() const
{
    for (const Choice &c : m_choices)
        if (c.inatId == m_chosen)
            return c;
    return {};
}

void ReviewDecisionBar::rebuildChoices()
{
    for (QWidget *w : std::as_const(m_choiceButtons)) {
        m_choiceFlow->removeWidget(w);
        w->hide();
        w->deleteLater();   // it may be the one just clicked
    }
    m_choiceButtons.clear();
    m_choiceFlow->removeWidget(search);
    for (const Choice &c : std::as_const(m_choices)) {
        auto *chip = new QToolButton(m_choiceRow);
        chip->setProperty("chip", true);
        chip->setProperty("taxon", c.inatId);
        chip->setCheckable(true);
        chip->setChecked(c.inatId == m_chosen);
        chip->setText(escaped(c.label()));
        chip->setToolTip(c.fullLabel()
                         + (c.via.isEmpty() ? QString() : QLatin1Char('\n') + c.via)
                         + (c.score > 0 ? QStringLiteral(" %1%").arg(qRound(c.score * 100)) : QString()));
        chip->setFocusPolicy(Qt::TabFocus);
        connect(chip, &QToolButton::clicked, this, [this, c] { choose(c); });
        m_choiceFlow->addWidget(chip);
        chip->show();
        m_choiceButtons << chip;
    }
    m_choiceFlow->addWidget(search);
    m_choiceRow->updateGeometry();
}

void ReviewDecisionBar::setRecent(const QList<Choice> &recent)
{
    m_recent = recent;
    for (QWidget *w : std::as_const(m_recentButtons)) {
        m_recentFlow->removeWidget(w);
        w->hide();
        w->deleteLater();
    }
    m_recentButtons.clear();
    for (int i = 0; i < m_recent.size(); ++i) {
        const Choice c = m_recent.at(i);
        auto *chip = new QToolButton(m_recentRow);
        chip->setProperty("chip", true);
        chip->setText(QStringLiteral("%1  %2").arg(i + 1).arg(escaped(c.label())));
        chip->setToolTip(tr("%1\nChoose it with %2, then Confirm").arg(c.fullLabel()).arg(i + 1));
        chip->setFocusPolicy(Qt::TabFocus);
        connect(chip, &QToolButton::clicked, this, [this, c] { choose(c); });
        m_recentFlow->addWidget(chip);
        chip->show();
        m_recentButtons << chip;
    }
    m_recentRow->setVisible(!m_recent.isEmpty());
}

bool ReviewDecisionBar::chooseRecent(int index)
{
    if (index < 0 || index >= m_recent.size())
        return false;
    choose(m_recent.at(index));
    return true;
}

void ReviewDecisionBar::setResults(const QList<Choice> &results, bool searching)
{
    m_found = results;
    m_results->clear();
    for (const Choice &c : results) {
        auto *item = new QListWidgetItem(c.fullLabel(), m_results);
        item->setToolTip(c.fullLabel());
        item->setData(Qt::UserRole, c.inatId);
    }
    if (searching && results.isEmpty()) {
        auto *none = new QListWidgetItem(tr("No taxon of that name in PhotoLife"), m_results);
        none->setFlags(Qt::NoItemFlags);
    }
    m_results->setVisible(searching);
}

void ReviewDecisionBar::endSearch()
{
    search->clear();
    setResults({}, false);
}

void ReviewDecisionBar::takeResult(QListWidgetItem *item)
{
    const int row = item ? m_results->row(item) : -1;
    if (row < 0 || row >= m_found.size())
        return;
    const Choice c = m_found.at(row);
    endSearch();
    choose(c);
    emit searchLeft();
}

void ReviewDecisionBar::insertPanel(QWidget *panel)
{
    panel->setParent(this);
    panel->setMinimumHeight(170);
    panel->setMaximumHeight(240);
    m_layout->insertWidget(m_layout->indexOf(m_choiceRow), panel);
}

bool ReviewDecisionBar::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::KeyPress)
        return QFrame::eventFilter(watched, event);
    const int key = static_cast<QKeyEvent *>(event)->key();
    const bool enter = (key == Qt::Key_Return || key == Qt::Key_Enter)
                       && !(static_cast<QKeyEvent *>(event)->modifiers() & Qt::ControlModifier);
    if (key == Qt::Key_Escape) {
        endSearch();
        emit searchLeft();
        return true;
    }
    if (watched == search && key == Qt::Key_Down && !m_found.isEmpty()) {
        m_results->setCurrentRow(0);
        m_results->setFocus(Qt::ShortcutFocusReason);
        return true;
    }
    if (enter && !m_found.isEmpty()) {
        takeResult(watched == m_results && m_results->currentItem() ? m_results->currentItem() : m_results->item(0));
        return true;
    }
    return QFrame::eventFilter(watched, event);
}

} // namespace pl
