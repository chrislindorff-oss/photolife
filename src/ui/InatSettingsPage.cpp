#include "ui/InatSettingsPage.h"

#include "app/Application.h"
#include "settings/Settings.h"
#include "ui/InatToolsView.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QSpinBox>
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

const QStringList kGeoprivacy{QStringLiteral("open"), QStringLiteral("obscured"), QStringLiteral("private")};

} // namespace

InatSettingsPage::InatSettingsPage(Application &app, QWidget *parent)
    : QWidget(parent), m_app(app)
{
    setObjectName(QStringLiteral("inatSettingsPage"));

    auto *account = new QGroupBox(tr("Account"), this);
    m_account = new InatAccountBar(app, account);
    connect(m_account, &InatAccountBar::usernameCommitted, this, &InatSettingsPage::accountChanged);
    for (QLabel *heading : m_account->findChildren<QLabel *>())   // the group says it already
        if (heading->property("inspectorHeading").toBool())
            heading->hide();
    auto *accountBox = new QVBoxLayout(account);
    accountBox->addWidget(m_account);

    // Match with iNaturalist Observation.
    auto *matching = new QGroupBox(tr("Matching photos with observations"), this);
    m_window = new QButtonGroup(this);
    auto *windowRow = new QHBoxLayout;
    const QStringList windows = {tr("Within 10 minutes"), tr("Within 2 hours"), tr("Within a day")};
    for (int i = 0; i < windows.size(); ++i) {
        auto *b = new QRadioButton(windows.at(i), matching);
        m_window->addButton(b, i);
        windowRow->addWidget(b);
    }
    windowRow->addStretch(1);
    connect(m_window, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (on && !m_syncing)
            m_app.settings().setInatMatchWindow(id);
    });
    m_renameCommon = new QCheckBox(tr("Rename matched photos with the common name"), matching);
    m_renameCommon->setToolTip(tr("Flame Robin rather than Petroica phoenicea; a taxon without a common name "
                                  "gets its scientific name either way."));
    connect(m_renameCommon, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_syncing)
            m_app.settings().setInatRenameWithCommonName(on);
    });
    auto *matchingForm = new QFormLayout(matching);
    matchingForm->addRow(tr("Taken:"), windowRow);
    matchingForm->addRow(QString(), note(tr("How near in time an observation must be to the photos to be "
                                            "matched with them. Match with iNaturalist Observation starts here "
                                            "and can change it each time."),
                                         matching));
    matchingForm->addRow(QString(), m_renameCommon);

    // Identify.
    auto *identify = new QGroupBox(tr("Identify with iNaturalist"), this);
    m_treesOnly = new QCheckBox(tr("Only suggest taxa in my trees"), identify);
    m_identifyCommon = new QCheckBox(tr("Name photos with common names"), identify);
    connect(m_treesOnly, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_syncing)
            m_app.settings().setInatIdentifyTreesOnly(on);
    });
    connect(m_identifyCommon, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_syncing)
            m_app.settings().setInatIdentifyCommonName(on);
    });
    auto *identifyBox = new QVBoxLayout(identify);
    identifyBox->addWidget(m_treesOnly);
    identifyBox->addWidget(m_identifyCommon);

    // Upload.
    auto *upload = new QGroupBox(tr("Uploading observations"), this);
    m_geoprivacy = new QComboBox(upload);
    m_geoprivacy->addItem(tr("Open"), kGeoprivacy.at(0));
    m_geoprivacy->addItem(tr("Obscured"), kGeoprivacy.at(1));
    m_geoprivacy->addItem(tr("Private"), kGeoprivacy.at(2));
    m_geoprivacy->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_geoprivacy->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_geoprivacy->setToolTip(tr("Open: the location is public. Obscured: the public sees an area of about 20 km, "
                                "you see the point. Private: the location is hidden."));
    connect(m_geoprivacy, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_syncing)
            m_app.settings().setInatUploadGeoprivacy(m_geoprivacy->currentData().toString());
    });
    m_gap = new QSpinBox(upload);
    m_gap->setRange(1, 24 * 60);
    m_gap->setSuffix(tr(" min"));
    m_byDistance = new QCheckBox(tr("and within"), upload);
    m_distance = new QSpinBox(upload);
    m_distance->setRange(50, 50000);
    m_distance->setSingleStep(100);
    m_distance->setSuffix(tr(" m"));
    connect(m_gap, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_syncing)
            m_app.settings().setInatUploadGapMinutes(v);
    });
    connect(m_byDistance, &QCheckBox::toggled, this, [this](bool on) {
        m_distance->setEnabled(on);
        if (!m_syncing)
            m_app.settings().setInatUploadSplitByDistance(on);
    });
    connect(m_distance, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_syncing)
            m_app.settings().setInatUploadDistanceMetres(v);
    });
    auto *groupRow = new QHBoxLayout;
    groupRow->addWidget(m_gap);
    groupRow->addWidget(m_byDistance);
    groupRow->addWidget(m_distance);
    groupRow->addStretch(1);
    auto *uploadForm = new QFormLayout(upload);
    uploadForm->addRow(tr("Geoprivacy:"), m_geoprivacy);
    uploadForm->addRow(tr("One observation:"), groupRow);
    uploadForm->addRow(QString(), note(tr("Photos of a species taken no more than this far apart (and, if "
                                          "ticked, this close together) go up as one observation. The Upload "
                                          "tab has the same choices."),
                                       upload));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    for (QGroupBox *g : {account, matching, identify, upload})
        layout->addWidget(g);
    layout->addStretch(1);
    sync();
}

void InatSettingsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    sync();
}

void InatSettingsPage::sync()
{
    m_syncing = true;
    const Settings &s = m_app.settings();
    m_account->reload();
    if (QAbstractButton *b = m_window->button(std::clamp(s.inatMatchWindow(), 0, 2)))
        b->setChecked(true);
    m_renameCommon->setChecked(s.inatRenameWithCommonName());
    m_treesOnly->setChecked(s.inatIdentifyTreesOnly());
    m_identifyCommon->setChecked(s.inatIdentifyCommonName());
    m_geoprivacy->setCurrentIndex(std::max(0, int(kGeoprivacy.indexOf(s.inatUploadGeoprivacy()))));
    m_gap->setValue(s.inatUploadGapMinutes());
    m_byDistance->setChecked(s.inatUploadSplitByDistance());
    m_distance->setValue(s.inatUploadDistanceMetres());
    m_distance->setEnabled(m_byDistance->isChecked());
    m_syncing = false;
}

} // namespace pl
