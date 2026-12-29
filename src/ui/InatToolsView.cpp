#include "ui/InatToolsView.h"

#include "app/Application.h"
#include "net/INatClient.h"
#include "settings/Settings.h"
#include "ui/InatAccountChip.h"
#include "ui/InatComparePage.h"
#include "ui/InatDownloadPage.h"
#include "ui/InatTokenGetter.h"
#include "ui/InatCheckIdsPage.h"
#include "ui/InatPresencePage.h"
#include "ui/InatTabPage.h"
#include "ui/InatUploadPage.h"
#include "ui/RunStrip.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace pl {

InatAccountBar::InatAccountBar(Application &app, QWidget *parent)
    : QWidget(parent), m_app(app)
{
    m_username = new QLineEdit(this);
    m_username->setPlaceholderText(tr("iNaturalist username"));
    m_username->setText(m_app.settings().inatUsername());

    m_token = new QLineEdit(this);
    m_token->setPlaceholderText(tr("Personal API token (required for uploading)"));
    m_token->setText(m_app.settings().inatApiToken());
    m_token->setEchoMode(QLineEdit::Password);
    m_token->setToolTip(
        tr("Optional. Without one, geoprivacy-obscured species (common for rare orchids) come "
           "back with fuzzed coordinates even for your own observations. Get a token from "
           "inaturalist.org/users/api_token while logged in — it expires after about 24 hours, "
           "so you may need a fresh one each session. Get Token fetches it for you."));

    auto *getToken = new QPushButton(tr("Get Token…"), this);
    getToken->setToolTip(tr("Opens iNaturalist's token page in your browser. Sign in there if asked, "
                            "then press Ctrl+A and Ctrl+C — PhotoLife takes the token from what you "
                            "copied."));
    connect(getToken, &QPushButton::clicked, this, [this] { InatTokenGetter::start(m_app); });
    m_tokenStatus = new QLabel(this);
    m_tokenStatus->setProperty("keyHint", true);   // muted, following the theme
    connect(&m_app, &Application::inatApiTokenChanged, this, [this](const QString &token) {
        m_token->setText(token);
        showTokenStatus();
    });
    connect(m_token, &QLineEdit::textChanged, this, [this] { showTokenStatus(); });
    showTokenStatus();

    // Saved as soon as either field is edited, not only when a tool runs:
    // the photo grids' "Attempt to fetch coordinates from iNat" reads them
    // straight from Settings.
    connect(m_username, &QLineEdit::editingFinished, this, &InatAccountBar::commit);
    connect(m_token, &QLineEdit::editingFinished, this, &InatAccountBar::commit);

    connect(m_username, &QLineEdit::textChanged, this, &InatAccountBar::fieldsChanged);
    connect(m_token, &QLineEdit::textChanged, this, &InatAccountBar::fieldsChanged);

    // In the account chip's pop-up, one above the other.
    auto *title = new QLabel(tr("Your iNaturalist account"), this);
    title->setProperty("inspectorHeading", true);
    auto *note = new QLabel(tr("The username finds your observations. The token, from iNaturalist, lets "
                               "PhotoLife upload, and see exact places of obscured species."),
                            this);
    note->setWordWrap(true);
    note->setProperty("keyHint", true);
    m_tokenStatus->setWordWrap(true);
    auto *tokenRow = new QHBoxLayout;
    tokenRow->addWidget(getToken);
    tokenRow->addWidget(m_tokenStatus, 1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(title);
    layout->addWidget(note);
    layout->addWidget(m_username);
    layout->addWidget(m_token);
    layout->addLayout(tokenRow);
}

QString InatAccountBar::token() const
{
    return m_token->text().trimmed();
}

void InatAccountBar::showTokenStatus()
{
    m_tokenStatus->setText(InatTokenGetter::status(m_token->text().trimmed()));
}

QString InatAccountBar::username() const
{
    return m_username->text().trimmed();
}

void InatAccountBar::commit()
{
    const QString token = m_token->text().trimmed();
    m_app.settings().setInatUsername(username());
    m_app.setInatApiToken(token);
    emit usernameCommitted(username());
}

void InatAccountBar::reload()
{
    if (!m_username->hasFocus())
        m_username->setText(m_app.settings().inatUsername());
    if (!m_token->hasFocus())
        m_token->setText(m_app.settings().inatApiToken());
}

void InatAccountBar::focusUsername()
{
    emit focusRequested();   // the chip shows its pop-up
    m_username->setFocus();
    m_username->selectAll();
}

InatToolsView::InatToolsView(Application &app, QWidget *parent)
    : QWidget(parent)
{
    m_account = new InatAccountBar(app, this);
    m_downloadPage = new InatDownloadPage(app, *m_account, this);
    m_comparePage = new InatComparePage(app, *m_account, this);
    m_uploadPage = new InatUploadPage(app, *m_account, this);

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("inatTabs"));
    // Short names, the full ones in the tooltips (as the Reference Tree's tabs).
    const auto add = [this](QWidget *page, const QString &name, const QString &full) {
        const int i = m_tabs->addTab(page, name);
        m_tabs->setTabToolTip(i, full);
        m_tabNames.insert(page, name);
    };
    add(m_downloadPage, tr("Download"), tr("Download My Observations: your observations on iNaturalist that "
                                           "aren't in your library yet"));
    add(m_comparePage, tr("Compare"), tr("Compare Species: an observer's species on iNaturalist against your "
                                         "reference trees"));
    add(m_uploadPage, tr("Upload"), tr("Upload Observations: send your photos to iNaturalist as observations"));
    m_checkIdsPage = new InatCheckIdsPage(app, *m_account, this);
    add(m_checkIdsPage, tr("Check IDs"), tr("Check Identifications: where iNaturalist's name for your photos "
                                            "differs from yours"));
    m_presencePage = new InatPresencePage(app, *m_account, this);
    add(m_presencePage, tr("Already There?"), tr("Already on iNaturalist?: which of your photos are on "
                                                 "iNaturalist already"));
    // The account, at the tabs' right.
    m_accountChip = new InatAccountChip(m_account, this);
    m_tabs->setCornerWidget(m_accountChip, Qt::TopRightCorner);
    connect(m_tabs, &QTabWidget::currentChanged, this, &InatToolsView::currentToolChanged);
    connect(m_uploadPage, &InatUploadPage::waitingChanged, this,
            [this](int n) { setTabCount(m_uploadPage, n); });
    connect(m_presencePage, &InatPresencePage::toCheckChanged, this,
            [this](int n) { setTabCount(m_presencePage, n); });
    setTabCount(m_presencePage, m_presencePage->toCheckCount());
    for (InatTabPage *page : pages()) {
        connect(page, &InatTabPage::panelShownChanged, this, &InatToolsView::panelShownChanged);
        // A dot on the tab while it asks iNaturalist something.
        connect(page->runStrip(), &RunStrip::runningChanged, this, [this, page] { labelTab(page); });
    }

    // In a scroll area, so the view never asks for more width than the main
    // window has beside its docked panels: Qt 6.4 crashes laying out the
    // docks when the central widget's minimum doesn't fit. Too narrow, and
    // it scrolls instead.
    auto *content = new QWidget(this);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->addWidget(m_tabs, 1);
    auto *scroll = new QScrollArea(this);
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(scroll);
}

QList<InatTabPage *> InatToolsView::pages() const
{
    QList<InatTabPage *> out;
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (auto *page = qobject_cast<InatTabPage *>(m_tabs->widget(i)))
            out << page;
    }
    return out;
}

void InatToolsView::setPanelShown(bool shown)
{
    for (InatTabPage *page : pages())
        page->setPanelShown(shown);
}

KeySection InatToolsView::currentKeySection() const
{
    auto *page = qobject_cast<InatTabPage *>(m_tabs->currentWidget());
    if (!page)
        return {};
    return page->keySection(tr("In %1").arg(m_tabNames.value(page)));
}

void InatToolsView::setTabCount(QWidget *page, int count)
{
    m_tabCounts.insert(page, count);
    labelTab(page);
}

void InatToolsView::labelTab(QWidget *page)
{
    const int i = m_tabs->indexOf(page);
    if (i < 0)
        return;
    QString text = m_tabNames.value(page);
    if (const int n = m_tabCounts.value(page); n > 0)
        text += QStringLiteral(" (%1)").arg(n);
    auto *tab = qobject_cast<InatTabPage *>(page);
    if (tab && tab->runStrip()->isRunning())
        text += QStringLiteral(" •");
    m_tabs->setTabText(i, text);
}

void InatToolsView::showDownloadPage()
{
    m_tabs->setCurrentWidget(m_downloadPage);
}

void InatToolsView::showComparePage()
{
    m_tabs->setCurrentWidget(m_comparePage);
}

void InatToolsView::showUploadPage()
{
    m_tabs->setCurrentWidget(m_uploadPage);
}

void InatToolsView::setTrees(const QList<std::pair<int, QString>> &trees, int activeProjectId)
{
    m_downloadPage->setTrees(trees, activeProjectId);
    m_comparePage->setTrees(trees, activeProjectId);
}

void InatToolsView::followActiveTree(int projectId)
{
    m_downloadPage->followActiveTree(projectId);
    m_comparePage->followActiveTree(projectId);
}

void InatToolsView::setTreeSelection(qint64 inatId, const QString &name)
{
    m_downloadPage->setTreeSelection(inatId, name);
    m_comparePage->setTreeSelection(inatId, name);
}

} // namespace pl
