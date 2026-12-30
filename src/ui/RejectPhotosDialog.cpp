#include "ui/RejectPhotosDialog.h"

#include "organise/OrganiseSession.h"
#include "settings/Settings.h"
#include "ui/DialogParts.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

RejectPhotosDialog::RejectPhotosDialog(const Input &input, Settings &settings, QWidget *parent)
    : QDialog(parent), m_in(input), m_settings(settings)
{
    setObjectName(QStringLiteral("rejectPhotosDialog"));
    setWindowTitle(tr("Reject Photos"));

    auto *summary = dialogSummary(this);
    summary->setObjectName(QStringLiteral("rejectSummary"));
    summary->setText(m_in.photos == 1 ? tr("Reject this photo?") : tr("Reject %1 photos?").arg(m_in.photos));
    auto *intro = dialogIntro(tr("Rejects are hidden from the tree, the photo grids, the Life List and Statistics. "
                                 "Nothing is deleted: the Rejected filter above the photos shows them, and R there "
                                 "brings them back."),
                              this);
    intro->setObjectName(QStringLiteral("rejectIntro"));

    m_rename = new QCheckBox(tr("Also rename the files \u201cREJECT - \u2026\u201d, so they stand out in your folders"),
                             this);
    m_rename->setObjectName(QStringLiteral("rejectRename"));
    m_rename->setChecked(settings.rejectRename());
    m_example = new QLabel(this);
    m_example->setObjectName(QStringLiteral("rejectExample"));
    m_example->setWordWrap(true);
    m_example->setContentsMargins(24, 0, 0, 4);

    m_warnings = new DialogMessage(this);
    m_warnings->setObjectName(QStringLiteral("rejectWarnings"));
    m_dontAsk = new QCheckBox(tr("Don\u2019t ask again (File \u2192 Settings \u2192 Organise && Naming asks again)"),
                              this);
    m_dontAsk->setObjectName(QStringLiteral("rejectDontAsk"));

    auto *buttons = new QDialogButtonBox(this);
    m_go = buttons->addButton(m_in.photos == 1 ? tr("Reject Photo") : tr("Reject %1 Photos").arg(m_in.photos),
                              QDialogButtonBox::AcceptRole);
    m_go->setObjectName(QStringLiteral("rejectGo"));
    m_go->setDefault(true);
    QPushButton *cancel = buttons->addButton(QDialogButtonBox::Cancel);
    cancel->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_rename, &QCheckBox::toggled, this, &RejectPhotosDialog::update);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(6);
    layout->addWidget(summary);
    layout->addWidget(intro);
    layout->addSpacing(4);
    layout->addWidget(m_rename);
    layout->addWidget(m_example);
    layout->addWidget(m_warnings);
    layout->addStretch(1);
    layout->addWidget(m_dontAsk);
    layout->addWidget(buttons);
    update();
    fitToWidth(this, 560);
}

bool RejectPhotosDialog::renameFiles() const
{
    return m_rename->isChecked();
}

void RejectPhotosDialog::update()
{
    const QString file = m_in.exampleFile.isEmpty() ? QStringLiteral("DSC_1240.NEF") : m_in.exampleFile;
    m_example->setText(m_rename->isChecked()
                           ? QStringLiteral("%1  \u2192  %2").arg(file, organise::OrganiseSession::rejectBase(file))
                           : tr("The file names stay as they are."));
    QStringList warn;
    if (m_in.onInat > 0)
        warn << (m_in.onInat == 1 && m_in.photos == 1 ? tr("It\u2019s on iNaturalist.")
                 : m_in.onInat == 1                   ? tr("1 of them is on iNaturalist.")
                                                      : tr("%1 of them are on iNaturalist.").arg(m_in.onInat));
    if (m_in.bestShots > 0)
        warn << (m_in.bestShots == 1 && m_in.photos == 1 ? tr("It\u2019s a best shot.")
                 : m_in.bestShots == 1                   ? tr("1 of them is a best shot.")
                                                         : tr("%1 of them are best shots.").arg(m_in.bestShots));
    if (warn.isEmpty())
        m_warnings->clear();
    else
        m_warnings->show(warn.join(QLatin1Char(' ')) + QLatin1Char(' ')
                             + tr("That stays as it is, just hidden with the photo."),
                         QStringLiteral("warn"));
}

void RejectPhotosDialog::accept()
{
    m_settings.setRejectRename(m_rename->isChecked());
    if (m_dontAsk->isChecked())
        m_settings.setRejectAsk(false);
    QDialog::accept();
}

} // namespace pl
