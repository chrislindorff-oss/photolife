#include "ui/CatalogueConnectDialog.h"

#include "ui/DialogParts.h"

#include <QFrame>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

CatalogueConnectDialog::CatalogueConnectDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("PhotoLife"));
    setObjectName(QStringLiteral("catalogueConnect"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setFixedWidth(420);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("connectCard"));
    m_title = new QLabel(tr("Opening the shared catalogue"), card);
    m_title->setObjectName(QStringLiteral("connectTitle"));
    m_title->setWordWrap(true);
    QFont big = m_title->font();
    big.setPointSizeF(big.pointSizeF() * 1.15);
    big.setBold(true);
    m_title->setFont(big);
    m_busy = new QProgressBar(card);
    m_busy->setObjectName(QStringLiteral("connectBusy"));
    m_busy->setRange(0, 0);   // busy: how long the server takes isn't known
    m_busy->setTextVisible(false);
    m_busy->setFixedHeight(6);
    m_status = dialogIntro(tr("Connecting to shared catalogue\u2026"), card);
    m_status->setObjectName(QStringLiteral("connectStatus"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(14, 12, 14, 12);
    cardLayout->setSpacing(8);
    cardLayout->addWidget(m_title);
    cardLayout->addWidget(m_busy);
    cardLayout->addWidget(m_status);

    m_useLocal = new QPushButton(tr("Use Local Catalogue Instead"), this);
    m_useLocal->setObjectName(QStringLiteral("connectUseLocal"));
    m_useLocal->setAutoDefault(false);
    m_useLocal->setToolTip(tr("Stop waiting and open your Local catalogue this time"));
    connect(m_useLocal, &QPushButton::clicked, this, &CatalogueConnectDialog::useLocalRequested);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(card);
    layout->addWidget(m_useLocal, 0, Qt::AlignRight);
}

void CatalogueConnectDialog::setCatalogueName(const QString &name)
{
    m_title->setText(name.isEmpty() ? tr("Opening the shared catalogue") : tr("Opening %1").arg(name));
}

void CatalogueConnectDialog::setStatus(const QString &text)
{
    m_status->setText(text);
}

void CatalogueConnectDialog::hideUseLocalButton()
{
    m_useLocal->setVisible(false);
}

} // namespace pl
