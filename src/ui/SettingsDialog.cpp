#include "ui/SettingsDialog.h"

#include "settings/Settings.h"
#include "ui/AppearancePage.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFont>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSet>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

namespace pl {

namespace {

QLabel *note(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsNote"));
    label->setWordWrap(true);
    return label;
}

// A page's widget, scrolling if the window is short.
QWidget *scrolling(QWidget *page)
{
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("settingsPage"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(page);
    return scroll;
}

// "subspecies" -> "Subspecies".
QString rankLabel(const QString &rank)
{
    return rank.isEmpty() ? rank : rank.at(0).toUpper() + rank.mid(1);
}

} // namespace

const QList<QStringList> &SettingsDialog::rankBands()
{
    static const QList<QStringList> bands = {
        {QStringLiteral("kingdom")},
        {QStringLiteral("phylum"), QStringLiteral("subphylum")},
        {QStringLiteral("class"), QStringLiteral("superclass"), QStringLiteral("subclass"), QStringLiteral("infraclass")},
        {QStringLiteral("order"), QStringLiteral("superorder"), QStringLiteral("suborder"), QStringLiteral("infraorder")},
        {QStringLiteral("family"), QStringLiteral("superfamily"), QStringLiteral("subfamily"), QStringLiteral("tribe"),
         QStringLiteral("subtribe")},
        {QStringLiteral("genus"), QStringLiteral("subgenus"), QStringLiteral("section"), QStringLiteral("subsection"),
         QStringLiteral("complex")},
        {QStringLiteral("species"), QStringLiteral("subspecies"), QStringLiteral("variety"), QStringLiteral("form")},
    };
    return bands;
}

QStringList SettingsDialog::nonMainRanks()
{
    QStringList ranks;
    for (const QStringList &band : rankBands())
        ranks << band.mid(1);
    // Rarer in-between ranks iNaturalist uses (hybrids stay: they're the
    // species themselves).
    ranks << QStringLiteral("subterclass") << QStringLiteral("parvorder") << QStringLiteral("zoosection")
          << QStringLiteral("zoosubsection") << QStringLiteral("epifamily") << QStringLiteral("supertribe");
    return ranks;
}

SettingsDialog::SettingsDialog(Settings &settings, bool advancedFeatures, QWidget *parent)
    : QDialog(parent), m_settings(settings)
{
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(tr("Settings"));
    setModal(false);

    m_pages = new QListWidget(this);
    m_pages->setObjectName(QStringLiteral("settingsPages"));
    m_pages->addItems({tr("General"), tr("Appearance"), tr("Reference Trees")});
    m_pages->setFixedWidth(m_pages->sizeHintForColumn(0) + fontMetrics().averageCharWidth() * 6);
    m_pages->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_appearance = new AppearancePage(settings);
    m_stack = new QStackedWidget(this);
    QSize fits;   // the widest page's width, the tallest's height
    for (QWidget *page : {buildGeneralPage(), static_cast<QWidget *>(m_appearance), buildTreesPage()}) {
        fits = fits.expandedTo(page->sizeHint());
        m_stack->addWidget(scrolling(page));
    }
    // Wide enough for every page (they only scroll down, on a short screen).
    m_stack->setMinimumWidth(fits.width() + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 4);
    m_fitsHeight = fits.height();
    connect(m_pages, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);
    m_pages->setCurrentRow(0);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);

    auto *body = new QHBoxLayout;
    body->addWidget(m_pages);
    body->addWidget(m_stack, 1);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(body, 1);
    layout->addWidget(buttons);

    sync(advancedFeatures);
    // Tall enough for the tallest page too, if the screen has room.
    resize(sizeHint().width(), sizeHint().height() + qMax(0, m_fitsHeight - m_stack->sizeHint().height()));
}

QWidget *SettingsDialog::buildGeneralPage()
{
    auto *page = new QWidget;

    auto *features = new QGroupBox(tr("Features"), page);
    m_features = new QButtonGroup(this);
    auto *basic = new QRadioButton(tr("Basic"), features);
    auto *advanced = new QRadioButton(tr("Advanced"), features);
    m_features->addButton(basic, 0);
    m_features->addButton(advanced, 1);
    auto *featureRow = new QHBoxLayout;
    featureRow->addWidget(basic);
    featureRow->addWidget(advanced);
    featureRow->addStretch(1);
    auto *featureBox = new QVBoxLayout(features);
    featureBox->addLayout(featureRow);
    featureBox->addWidget(note(tr("Basic hides the advanced menu items, tabs and buttons; nothing else "
                                  "changes. Also under View \u2192 Advanced Features."),
                               features));
    connect(m_features, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (on && !m_syncing)
            emit featureModeRequested(id == 1);
    });

    auto *startup = new QGroupBox(tr("When PhotoLife opens"), page);
    m_guideAtStartup = new QCheckBox(tr("Open the Getting Started guide while the basics aren't done"), startup);
    m_photoAtStartup = new QCheckBox(tr("Show the Nature Photo of the Day"), startup);
    auto *startupBox = new QVBoxLayout(startup);
    startupBox->addWidget(m_guideAtStartup);
    startupBox->addWidget(m_photoAtStartup);
    connect(m_guideAtStartup, &QCheckBox::toggled, this, [this](bool on) {
        if (m_syncing)
            return;
        m_settings.setGuideShowAtStartup(on);
        emit guideAtStartupChanged(on);
    });
    connect(m_photoAtStartup, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_syncing)
            m_settings.setPhotoOfDayAtStartup(on);
    });

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(features);
    layout->addWidget(startup);
    layout->addStretch(1);
    return page;
}

QWidget *SettingsDialog::buildTreesPage()
{
    auto *page = new QWidget;

    auto *ranks = new QGroupBox(tr("Ranks shown in the tree"), page);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(fontMetrics().averageCharWidth() * 2);
    int row = 0;
    for (const QStringList &band : rankBands()) {
        for (int col = 0; col < band.size(); ++col) {
            const QString &rank = band.at(col);
            auto *box = new QCheckBox(rankLabel(rank), ranks);
            box->setObjectName(QStringLiteral("rank_") + rank);
            if (col == 0) {   // the main rank of the band
                QFont f = box->font();
                f.setBold(true);
                box->setFont(f);
            }
            grid->addWidget(box, row, col);
            m_rankBoxes.insert(rank, box);
            connect(box, &QCheckBox::toggled, this, [this, rank](bool on) {
                if (m_syncing)
                    return;
                QStringList hidden = m_settings.treeHiddenRanks();
                if (on)
                    hidden.removeAll(rank);
                else
                    hidden << rank;
                setHiddenRanks(hidden);
            });
        }
        ++row;
    }
    grid->setColumnStretch(grid->columnCount(), 1);

    auto *showAll = new QPushButton(tr("Show All"), ranks);
    showAll->setObjectName(QStringLiteral("ranksShowAll"));
    auto *mainOnly = new QPushButton(tr("Main Ranks Only"), ranks);
    mainOnly->setObjectName(QStringLiteral("ranksMainOnly"));
    mainOnly->setToolTip(tr("Kingdom, phylum, class, order, family, genus and species"));
    for (QPushButton *b : {showAll, mainOnly})
        b->setAutoDefault(false);
    connect(showAll, &QPushButton::clicked, this, [this] { setHiddenRanks({}); });
    connect(mainOnly, &QPushButton::clicked, this, [this] { setHiddenRanks(nonMainRanks()); });
    auto *buttonRow = new QHBoxLayout;
    buttonRow->addWidget(showAll);
    buttonRow->addWidget(mainOnly);
    buttonRow->addStretch(1);

    auto *box = new QVBoxLayout(ranks);
    box->addLayout(grid);
    box->addLayout(buttonRow);
    box->addWidget(note(tr("Every tree starts with these each time PhotoLife opens; the Ranks chip above "
                           "the tree changes them for now, and Clear goes back to them. A hidden rank's "
                           "groups are left out, and what's in them moves up a level: hide Genus and "
                           "the species sit straight under their family. Ranks a tree doesn't use "
                           "make no difference to it."),
                        ranks));

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(ranks);
    layout->addStretch(1);
    return page;
}

void SettingsDialog::setHiddenRanks(const QStringList &hidden)
{
    const QStringList before = m_settings.treeHiddenRanks();
    m_settings.setTreeHiddenRanks(hidden);
    syncRanks();
    if (m_settings.treeHiddenRanks() != before)
        emit defaultRanksChanged();
}

void SettingsDialog::showPage(Page page)
{
    m_pages->setCurrentRow(int(page));
}

SettingsDialog::Page SettingsDialog::currentPage() const
{
    return Page(m_pages->currentRow());
}

void SettingsDialog::sync(bool advancedFeatures)
{
    m_syncing = true;
    if (QAbstractButton *b = m_features->button(advancedFeatures ? 1 : 0))
        b->setChecked(true);
    m_guideAtStartup->setChecked(m_settings.guideShowAtStartup());
    m_photoAtStartup->setChecked(m_settings.photoOfDayAtStartup());
    m_syncing = false;
    syncRanks();
}

void SettingsDialog::syncRanks()
{
    m_syncing = true;
    const QStringList hiddenList = m_settings.treeHiddenRanks();
    const QSet<QString> hidden(hiddenList.cbegin(), hiddenList.cend());
    for (auto it = m_rankBoxes.cbegin(); it != m_rankBoxes.cend(); ++it)
        it.value()->setChecked(!hidden.contains(it.key()));
    m_syncing = false;
}

} // namespace pl
