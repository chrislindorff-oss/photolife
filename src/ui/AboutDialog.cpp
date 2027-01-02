#include "ui/AboutDialog.h"

#include "pl/Version.h"
#include "app/DesktopIntegration.h"
#include "ui/DialogParts.h"

#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QVBoxLayout>

namespace pl {

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    const QString app = QString::fromLatin1(kAppName);
    setObjectName(QStringLiteral("aboutDialog"));
    setWindowTitle(tr("About %1").arg(app));

    auto *icon = new QLabel(this);
    icon->setPixmap(DesktopIntegration::appIcon().pixmap(QSize(64, 64), devicePixelRatioF()));
    auto *name = new QLabel(QStringLiteral("<span style='font-size:x-large; font-weight:600'>%1 %2</span>")
                                .arg(app, QString::fromLatin1(kAppVersion)),
                            this);
    name->setObjectName(QStringLiteral("aboutName"));
    name->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *what = dialogIntro(tr("Your nature photos, catalogued by species. See what you've photographed, what's "
                                "still to find, and where to look for it."),
                             this);
    auto *words = new QVBoxLayout;
    words->setSpacing(4);
    words->addWidget(name);
    words->addWidget(what);
    auto *top = new QHBoxLayout;
    top->setSpacing(14);
    top->addWidget(icon, 0, Qt::AlignTop);
    top->addLayout(words, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(12);
    layout->addLayout(top);

    layout->addWidget(section(tr("Made by"),
                              tr("<p><b>Chris Lindorff</b>, developer</p>"
                                 "<p><b>Campbell van Praagh</b>, testing and support</p>"),
                              "aboutPeople"));
    layout->addWidget(section(
        tr("With thanks to"),
        tr("<p><a href=\"https://www.inaturalist.org\">iNaturalist</a> and its community, for species names, "
           "reference photos, observations and identification suggestions. Each reference photo is credited to "
           "its photographer where it's shown.</p>"
           "<p><a href=\"https://ebird.org\">eBird</a>, from the Cornell Lab of Ornithology, and its birders, for "
           "the birding hotspots and sightings being added to the Trip Planner.</p>"
           "<p><a href=\"https://www.openstreetmap.org/copyright\">OpenStreetMap</a> contributors, for the street "
           "map and place names, and <a href=\"https://www.esri.com\">Esri</a>, for the satellite map.</p>"),
        "aboutThanks"));

    // LibRaw is optional when PhotoLife is built.
#ifdef PHOTOLIFE_HAVE_LIBRAW
    const QString software = tr("Built with <a href=\"https://www.qt.io\">Qt</a>, "
                                "<a href=\"https://exiv2.org\">Exiv2</a> and "
                                "<a href=\"https://www.libraw.org\">LibRaw</a>.");
#else
    const QString software = tr("Built with <a href=\"https://www.qt.io\">Qt</a> and "
                                "<a href=\"https://exiv2.org\">Exiv2</a>.");
#endif
    auto *small = dialogIntro(software + QLatin1Char(' ')
                                  + tr("%1 is independent: none of these organisations runs or endorses it.").arg(app)
                                  + QStringLiteral("<br>")
                                  + tr("Build %1 · Qt %2")
                                        .arg(QString::fromLatin1(kAppVersionFull), QString::fromLatin1(qVersion())),
                              this);
    small->setTextFormat(Qt::RichText);
    small->setOpenExternalLinks(true);
    small->setTextInteractionFlags(Qt::TextBrowserInteraction);
    layout->addWidget(small);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *site = new QLabel(QStringLiteral("<a href=\"%1\">%2</a>")
                                .arg(QString::fromLatin1(kHomepageUrl), tr("%1 website").arg(app)),
                            this);
    site->setOpenExternalLinks(true);
    site->setTextInteractionFlags(Qt::TextBrowserInteraction);
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(site);
    bottom->addStretch(1);
    bottom->addWidget(buttons);
    layout->addLayout(bottom);
    fitToWidth(this, 520);
}

QWidget *AboutDialog::section(const QString &title, const QString &html, const char *name)
{
    QGroupBox *box = dialogSection(title, this);
    auto *text = new QLabel(html, box);
    text->setObjectName(QString::fromLatin1(name));
    text->setTextFormat(Qt::RichText);
    text->setWordWrap(true);
    text->setOpenExternalLinks(true);
    text->setTextInteractionFlags(Qt::TextBrowserInteraction);
    if (!box->layout())
        new QVBoxLayout(box);
    box->layout()->addWidget(text);
    return box;
}

} // namespace pl
