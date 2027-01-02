#include "ui/RegionDialog.h"

#include "net/INatClient.h"
#include "ui/DialogParts.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

namespace pl {

namespace {
constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kNameRole = Qt::UserRole + 2;
} // namespace

RegionDialog::RegionDialog(net::INatClient &inat, QWidget *parent) : QDialog(parent), m_inat(inat)
{
    setWindowTitle(tr("Choose a Region"));
    setObjectName(QStringLiteral("regionDialog"));
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("regionSearch"));
    m_search->setPlaceholderText(tr("A country, state or park…"));
    m_search->setClearButtonEnabled(true);
    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("regionList"));
    m_message = new DialogMessage(this);
    m_use = new QPushButton(tr("Use This Region"), this);
    m_use->setObjectName(QStringLiteral("regionUse"));
    m_use->setDefault(true);
    m_use->setEnabled(false);
    auto *cancel = new QPushButton(tr("Cancel"), this);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(m_use);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(dialogIntro(tr("PhotoLife asks iNaturalist how many species are recorded there, and which of "
                                     "yours are among them."),
                                  this));
    layout->addWidget(m_search);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_message);
    layout->addLayout(buttons);

    m_typing.setSingleShot(true);
    m_typing.setInterval(400);
    connect(&m_typing, &QTimer::timeout, this, &RegionDialog::look);
    connect(m_search, &QLineEdit::textChanged, this, [this] { m_typing.start(); });
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) { m_use->setEnabled(row >= 0); });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &RegionDialog::choose);
    connect(m_use, &QPushButton::clicked, this, &RegionDialog::choose);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    resize(460, 380);
}

void RegionDialog::look()
{
    const QString query = m_search->text().trimmed();
    const int seq = ++m_seq;
    m_list->clear();
    if (query.size() < 2) {
        m_message->clear();
        return;
    }
    m_message->show(tr("Looking on iNaturalist…"));
    QPointer<RegionDialog> self(this);
    m_inat.resolvePlaces(query, [self, seq](net::Outcome<QList<taxonomy::Place>> out) {
        if (!self || seq != self->m_seq)
            return;
        if (!out.ok()) {
            self->m_message->show(tr("Couldn't reach iNaturalist: %1").arg(out.error), QStringLiteral("error"));
            return;
        }
        for (const taxonomy::Place &p : std::as_const(out.value)) {
            auto *item = new QListWidgetItem(p.displayName.isEmpty() ? p.name : p.displayName, self->m_list);
            item->setData(kIdRole, p.inatId);
            item->setData(kNameRole, p.name.isEmpty() ? p.displayName : p.name);
        }
        if (self->m_list->count() > 0) {
            self->m_list->setCurrentRow(0);
            self->m_message->clear();
        } else {
            self->m_message->show(tr("No region matches. Try another spelling."), QStringLiteral("warn"));
        }
    });
}

void RegionDialog::choose()
{
    // Enter while the search is still on its way: not the earlier list's.
    const QListWidgetItem *item = m_typing.isActive() ? nullptr : m_list->currentItem();
    if (!item)
        return;
    const qint64 id = item->data(kIdRole).toLongLong();
    const QString name = item->data(kNameRole).toString();
    accept();
    emit chosen(id, name);
}

} // namespace pl
