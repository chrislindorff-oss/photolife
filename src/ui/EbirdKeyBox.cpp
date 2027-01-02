#include "ui/EbirdKeyBox.h"

#include "app/Application.h"
#include "net/EbirdClient.h"
#include "settings/Settings.h"
#include "ui/DialogParts.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

QString ebirdCredit()
{
    return EbirdKeyBox::tr("Data from <a href=\"%1\">eBird.org</a>").arg(QLatin1String(net::kEbirdUrl));
}

EbirdKeyBox::EbirdKeyBox(Application &app, QWidget *parent) : QWidget(parent), m_app(app)
{
    setObjectName(QStringLiteral("ebirdKeyBox"));
    auto *intro = dialogIntro(tr("eBird, from the Cornell Lab of Ornithology, knows the birding hotspots near a "
                                 "trip, and which birds have been reported there lately. It needs a free key of your own, from your eBird account."),
                              this);
    auto *get = new QPushButton(tr("Get a Key from eBird…"), this);
    get->setAutoDefault(false);
    get->setToolTip(tr("Opens eBird's key page in your browser: sign in, and copy the key it gives you"));
    connect(get, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl(QLatin1String(net::kEbirdKeyUrl))); });

    m_key = new QLineEdit(this);
    m_key->setObjectName(QStringLiteral("ebirdKey"));
    m_key->setEchoMode(QLineEdit::Password);
    m_key->setClearButtonEnabled(true);
    m_check = new QPushButton(tr("Check and Save"), this);
    m_check->setObjectName(QStringLiteral("ebirdCheck"));
    m_remove = new QPushButton(tr("Remove Key"), this);
    m_remove->setObjectName(QStringLiteral("ebirdRemove"));
    m_remove->setAutoDefault(false);
    connect(m_key, &QLineEdit::textChanged, this, &EbirdKeyBox::updateButtons);
    connect(m_key, &QLineEdit::returnPressed, this, &EbirdKeyBox::check);
    connect(m_check, &QPushButton::clicked, this, &EbirdKeyBox::check);
    connect(m_remove, &QPushButton::clicked, this, [this] {
        m_checking = 0;
        m_app.setEbirdApiKey(QString());
        m_message->show(tr("Key removed. Hotspots already in your trips stay there."));
    });
    connect(&app, &Application::ebirdApiKeyChanged, this, &EbirdKeyBox::sync);
    m_message = new DialogMessage(this);

    auto *terms = dialogIntro(tr("eBird's data is for non-commercial use; using it for a business needs eBird's "
                                 "permission. By using your key you agree to its <a href=\"%1\">API terms</a> and "
                                 "<a href=\"%2\">data terms</a>. The key is yours alone: PhotoLife keeps it on this "
                                 "computer, and sends it only to eBird.")
                                  .arg(QLatin1String(net::kEbirdApiTermsUrl), QLatin1String(net::kEbirdDataTermsUrl)),
                              this);
    terms->setTextFormat(Qt::RichText);
    terms->setTextInteractionFlags(Qt::TextBrowserInteraction);
    terms->setOpenExternalLinks(true);

    auto *getRow = new QHBoxLayout;
    getRow->addWidget(get);
    getRow->addStretch(1);
    auto *keyRow = new QHBoxLayout;
    auto *label = new QLabel(tr("Your key:"), this);
    label->setBuddy(m_key);
    keyRow->addWidget(label);
    keyRow->addWidget(m_key, 1);
    keyRow->addWidget(m_check);
    keyRow->addWidget(m_remove);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addLayout(getRow);
    layout->addLayout(keyRow);
    layout->addWidget(m_message);
    layout->addWidget(terms);
    sync();
}

void EbirdKeyBox::sync()
{
    const bool has = m_app.ebird().hasApiKey();
    m_key->setPlaceholderText(has ? tr("Connected. Paste another key to change it") : tr("Paste your key here"));
    m_remove->setVisible(has);
    updateButtons();
}

void EbirdKeyBox::updateButtons()
{
    m_check->setEnabled(!m_checking && !m_key->text().trimmed().isEmpty());
    m_check->setText(m_checking ? tr("Checking…") : tr("Check and Save"));
}

void EbirdKeyBox::check()
{
    const QString key = net::EbirdClient::tidyKey(m_key->text());
    if (m_checking || key.isEmpty())
        return;
    if (!net::EbirdClient::looksLikeKey(key)) {
        m_message->show(tr("That doesn't look like a key. Copy just the key from eBird's page, and paste it here."), QStringLiteral("warn"));
        return;
    }
    const int run = m_checking = ++m_checks;
    updateButtons();
    m_message->show(tr("Asking eBird…"));
    QPointer<EbirdKeyBox> self(this);
    m_app.ebird().checkKey(key, [self, run, key](net::Outcome<bool> out) {
        if (!self || self->m_checking != run)
            return;
        self->m_checking = 0;
        if (!out.ok()) {
            self->m_message->show(tr("%1. The key hasn't been saved.").arg(out.error), QStringLiteral("error"));
            self->updateButtons();
            return;
        }
        self->m_key->clear();
        self->m_app.setEbirdApiKey(key);
        self->m_message->show(tr("Connected to eBird."), QStringLiteral("ok"));
        emit self->saved();
    });
}

EbirdConnectDialog::EbirdConnectDialog(Application &app, QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("ebirdConnectDialog"));
    setWindowTitle(tr("Connect eBird"));
    auto *box = new EbirdKeyBox(app, this);
    connect(box, &EbirdKeyBox::saved, this, &QDialog::accept);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(12);
    layout->addWidget(box);
    layout->addWidget(buttons);
    fitToWidth(this, 560);
}

} // namespace pl
