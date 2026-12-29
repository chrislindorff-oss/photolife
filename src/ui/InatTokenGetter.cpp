#include "ui/InatTokenGetter.h"

#include "app/Application.h"
#include "inat/InatToken.h"
#include "net/INatClient.h"
#include "ui/DialogParts.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFrame>
#include <QStyle>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace pl {

namespace {

QPointer<InatTokenGetter> &current()
{
    static QPointer<InatTokenGetter> getter;
    return getter;
}

QString keys(QKeySequence::StandardKey key)
{
    return QKeySequence(key).toString(QKeySequence::NativeText);
}

} // namespace

void InatTokenGetter::start(Application &app)
{
    if (!current())
        current() = new InatTokenGetter(app);
    InatTokenGetter *getter = current();
    getter->openPage();
    getter->watch();
    getter->show();
    getter->raise();
}

InatTokenGetter::InatTokenGetter(Application &app)
    : QDialog(nullptr, Qt::Dialog | Qt::WindowStaysOnTopHint), m_app(app)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);   // open or not, closing PhotoLife quits it
    connect(&app, &QObject::destroyed, this, [this] { delete this; });
    setWindowTitle(tr("Get Your iNaturalist Token"));

    setObjectName(QStringLiteral("inatTokenGetter"));

    auto *intro = dialogIntro(tr("PhotoLife takes your token from what you copy: there's nothing to paste."), this);
    // The three steps, as Getting Started shows its own.
    struct Step
    {
        QString title, detail;
    };
    const QList<Step> steps = {
        {tr("Open the token page"), tr("iNaturalist's token page is open in your browser.")},
        {tr("Sign in"), tr("Sign in to iNaturalist there, if it asks.")},
        {tr("Copy the page"),
         tr("Press %1, then %2.").arg(keys(QKeySequence::SelectAll), keys(QKeySequence::Copy))},
    };
    auto *stepsLayout = new QVBoxLayout;
    stepsLayout->setSpacing(8);
    for (int i = 0; i < steps.size(); ++i) {
        auto *card = new QFrame(this);
        card->setObjectName(QStringLiteral("guideCard"));
        auto *badge = new QLabel(QString::number(i + 1), card);
        badge->setObjectName(QStringLiteral("guideBadge"));
        badge->setAlignment(Qt::AlignCenter);
        badge->setFixedSize(22, 22);
        auto *title = new QLabel(steps.at(i).title, card);
        QFont bold = title->font();
        bold.setWeight(QFont::DemiBold);
        title->setFont(bold);
        auto *detail = dialogIntro(steps.at(i).detail, card);
        auto *words = new QVBoxLayout;
        words->setSpacing(2);
        words->addWidget(title);
        words->addWidget(detail);
        auto *row = new QHBoxLayout(card);
        row->setContentsMargins(10, 8, 10, 8);
        row->setSpacing(10);
        row->addWidget(badge, 0, Qt::AlignTop);
        row->addLayout(words, 1);
        if (i == 0) {
            m_again = new QPushButton(tr("Open Again"), card);
            m_again->setToolTip(tr("Opens iNaturalist's token page again, and watches for five more minutes."));
            row->addWidget(m_again, 0, Qt::AlignVCenter);
        }
        stepsLayout->addWidget(card);
        m_cards << card;
        m_badges << badge;
    }

    m_busy = new QProgressBar(this);
    m_busy->setRange(0, 0);   // busy, for as long as it's watching
    m_busy->setTextVisible(false);
    m_busy->setMaximumHeight(6);
    m_status = new DialogMessage(this);
    m_status->setObjectName(QStringLiteral("tokenStatus"));

    m_paste = new QLineEdit(this);
    m_paste->setPlaceholderText(tr("Or paste the token (or the whole page) here"));
    m_paste->setEchoMode(QLineEdit::Password);
    m_paste->setClearButtonEnabled(true);
    connect(m_paste, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (!text.trimmed().isEmpty())
            take(text, false);
    });

    connect(m_again, &QPushButton::clicked, this, [this] {
        openPage();
        watch();
    });
    m_again->setAutoDefault(false);   // Enter in the paste box mustn't open the page
    m_close = new QPushButton(tr("Cancel"), this);
    m_close->setAutoDefault(false);
    connect(m_close, &QPushButton::clicked, this, &QDialog::close);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(m_close);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addLayout(stepsLayout);
    layout->addWidget(m_busy);
    layout->addWidget(m_status);
    layout->addWidget(m_paste);
    layout->addLayout(buttons);
    setStepsDone(1);
    fitToWidth(this, 460);

    m_tick = new QTimer(this);
    m_tick->setInterval(1000);
    connect(m_tick, &QTimer::timeout, this, &InatTokenGetter::tick);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &InatTokenGetter::clipboardChanged);
    // Some desktops (Wayland) only tell an application about the clipboard
    // while it's in front: look again on coming back to it.
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            clipboardChanged();
    });
}

void InatTokenGetter::openPage()
{
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(inat::kApiTokenPage)));
}

void InatTokenGetter::watch(const QString &waiting, const QString &tone)
{
    m_watching = true;
    m_secondsLeft = kWatchSeconds;
    m_waiting = waiting.isEmpty() ? tr("Waiting for the token\u2026") : waiting;
    m_waitingTone = tone;
    setStepsDone(1);
    m_close->setText(tr("Cancel"));
    m_tick->start();
    tick();
}

void InatTokenGetter::tick()
{
    if (!m_watching)
        return;
    if (m_secondsLeft <= 0) {
        m_watching = false;
        m_tick->stop();
        say(tr("Stopped watching the clipboard. Press <b>Open Again</b> to try again, or paste the token below."),
            QStringLiteral("warn"), false);
        return;
    }
    say(tr("%1 (%2:%3 left)")
            .arg(m_waiting)
            .arg(m_secondsLeft / 60)
            .arg(m_secondsLeft % 60, 2, 10, QLatin1Char('0')),
        m_waitingTone, true);
    --m_secondsLeft;
}

void InatTokenGetter::clipboardChanged()
{
    if (!m_watching)
        return;
    const QString text = QGuiApplication::clipboard()->text();
    if (!text.trimmed().isEmpty())
        take(text, true);
}

void InatTokenGetter::take(const QString &text, bool copied)
{
    const QString token = inat::extractApiToken(text);
    if (token.isEmpty()) {
        if (copied) {
            // Still watching: say so, and what to copy instead.
            m_waiting = tr("What you copied isn't a token. On iNaturalist's page press <b>%1</b>, then <b>%2</b>, "
                           "to copy the whole page. Still watching\u2026")
                            .arg(keys(QKeySequence::SelectAll), keys(QKeySequence::Copy));
            m_waitingTone = QStringLiteral("warn");
            tick();
        } else {
            say(tr("That isn't a token. Copy it from iNaturalist's page, or the whole page."), QStringLiteral("warn"),
                m_watching);
        }
        return;
    }
    m_watching = false;
    m_tick->stop();
    m_app.setInatApiToken(token);
    // Not left lying about for whatever is pasted next.
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (copied && clipboard->text() == text)
        clipboard->clear();
    check(token);
}

void InatTokenGetter::check(const QString &token)
{
    setStepsDone(3);
    say(tr("Got your token. Checking it with iNaturalist\u2026"), QStringLiteral("muted"), true);
    m_app.inat().setAccessToken(token);
    QPointer<InatTokenGetter> self(this);
    m_app.inat().fetchMe([self, token](net::Outcome<QString> out) {
        if (!self)
            return;
        if (out.status == 401) {
            self->watch(tr("iNaturalist didn't accept that token (it may be an old one). Copy it again from the "
                           "page."),
                        QStringLiteral("error"));
            return;
        }
        self->m_close->setText(tr("Done"));
        self->m_close->setDefault(true);
        QApplication::alert(self);
        if (!out.ok()) {
            self->say(tr("Got your token and saved it, but couldn't reach iNaturalist to check it (%1).")
                           .arg(out.error.toHtmlEscaped()),
                      QStringLiteral("warn"), false);
            return;
        }
        self->say(tr("Got it: you're <b>@%1</b> on iNaturalist. %2.").arg(out.value.toHtmlEscaped(), status(token)),
                  QStringLiteral("ok"), false);
        QTimer::singleShot(6000, self, &QDialog::close);
    });
}

void InatTokenGetter::say(const QString &text, const QString &tone, bool busy)
{
    m_status->show(text, tone);
    m_busy->setVisible(busy);
}

void InatTokenGetter::setStepsDone(int done)
{
    for (int i = 0; i < m_cards.size(); ++i) {
        const QString state = i < done ? QStringLiteral("done") : QStringLiteral("next");
        m_cards.at(i)->setProperty("state", i < done ? QString() : state);
        m_badges.at(i)->setProperty("state", state);
        m_badges.at(i)->setText(i < done ? QStringLiteral("\u2713") : QString::number(i + 1));
        for (QWidget *w : {static_cast<QWidget *>(m_cards.at(i)), static_cast<QWidget *>(m_badges.at(i))}) {
            w->style()->unpolish(w);
            w->style()->polish(w);
        }
    }
}

bool InatTokenGetter::isUsable(const QString &token)
{
    if (token.isEmpty())
        return false;
    const std::optional<QDateTime> expiry = inat::apiTokenExpiry(token);
    return !expiry || *expiry > QDateTime::currentDateTimeUtc();
}

QString InatTokenGetter::status(const QString &token)
{
    if (token.isEmpty())
        return {};
    const std::optional<QDateTime> expiry = inat::apiTokenExpiry(token);
    if (!expiry)
        return tr("Token set");
    if (*expiry <= QDateTime::currentDateTimeUtc())
        return tr("Your token has expired");
    const QDateTime local = expiry->toLocalTime();
    const QString time = QLocale().toString(local.time(), QLocale::ShortFormat);
    const qint64 days = QDate::currentDate().daysTo(local.date());
    return days == 0   ? tr("Signed in until %1 today").arg(time)
           : days == 1 ? tr("Signed in until %1 tomorrow").arg(time)
                       : tr("Signed in until %1").arg(QLocale().toString(local, QLocale::ShortFormat));
}

} // namespace pl
