#include "plan/TargetExport.h"

#include <QCoreApplication>
#include <QFile>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QStringList>
#include <QTextDocument>
#include <QUrl>

#include <algorithm>

namespace pl::plan {
namespace {
constexpr char kMapResource[] = "plan-map.png";
constexpr int kMapWidth = 640;   // in the document's pixels: the page's width, about
QString tr(const char *text)
{
    return QCoreApplication::translate("pl::plan::TargetExport", text);
}

QString csvField(QString field)
{
    if (field.contains(QLatin1Char(',')) || field.contains(QLatin1Char('"')) || field.contains(QLatin1Char('\n'))
        || field.contains(QLatin1Char('\r'))) {
        field.replace(QLatin1String("\""), QLatin1String("\"\""));
        return QLatin1Char('"') + field + QLatin1Char('"');
    }
    return field;
}

QString yesNo(bool on)
{
    return on ? tr("yes") : QString();
}
} // namespace

QString targetsCsv(const TargetSheet &sheet)
{
    QStringList lines;
    lines << QStringList{tr("Pinned"), tr("Common name"), tr("Scientific name"), tr("Records nearby"),
                         tr("Best months"), tr("Seen"), tr("Your photos"), tr("On the trip")}
                 .join(QLatin1Char(','));
    for (const TargetRow &r : sheet.rows)
        lines << QStringList{yesNo(r.pinned), csvField(r.commonName), csvField(r.scientificName),
                             QString::number(r.records), csvField(r.bestMonths), yesNo(r.seen),
                             QString::number(r.yourPhotos), yesNo(r.onTrip)}
                     .join(QLatin1Char(','));
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString targetsHtml(const TargetSheet &sheet)
{
    QString html = QStringLiteral(
        "<html><body style=\"font-family: sans-serif;\">"
        "<h2 style=\"margin-bottom: 2px;\">%1</h2><p style=\"color: #555;\">%2</p>%7"
        "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"4\" style=\"border-collapse: collapse;\">"
        "<tr style=\"background: #e8e8e8;\"><th></th><th align=\"left\">%3</th><th align=\"right\">%4</th>"
        "<th align=\"left\">%5</th><th align=\"left\">%6</th></tr>")
                       .arg(sheet.title.toHtmlEscaped(), sheet.subtitle.toHtmlEscaped(), tr("Species"),
                            tr("Records"), tr("Best months"), tr("Notes"),
                            sheet.map.isNull()
                                ? QString()
                                : QStringLiteral("<p><img src=\"%1\" width=\"%2\" height=\"%3\"></p>")
                                      .arg(QLatin1String(kMapResource))
                                      .arg(kMapWidth)
                                      .arg(kMapWidth * sheet.map.height() / std::max(1, sheet.map.width())));
    int i = 0;
    for (const TargetRow &r : sheet.rows) {
        QStringList notes;
        if (r.pinned)
            notes << tr("pinned");
        if (r.yourPhotos > 0 && !r.onTrip)
            notes << tr("photographed");
        if (r.seen)
            notes << tr("seen, but yet to photograph");
        if (r.onTrip)
            notes << tr("got it on the trip");
        const QString name =
            r.commonName.isEmpty()
                ? QStringLiteral("<i>%1</i>").arg(r.scientificName.toHtmlEscaped())
                : QStringLiteral("<b>%1</b> <i>%2</i>").arg(r.commonName.toHtmlEscaped(), r.scientificName.toHtmlEscaped());
        html += QStringLiteral("<tr%1><td style=\"font-size: 14pt;\">%2</td><td>%3</td><td align=\"right\">%4</td>"
                               "<td>%5</td><td>%6</td></tr>")
                    .arg(i++ % 2 ? QStringLiteral(" style=\"background: #f6f6f6;\"") : QString(),
                         r.onTrip ? QStringLiteral("\u2611") : QStringLiteral("\u2610"), name)
                    .arg(r.records)
                    .arg(r.bestMonths.toHtmlEscaped(), notes.join(QStringLiteral(", ")).toHtmlEscaped());
    }
    html += QStringLiteral("</table></body></html>");
    return html;
}

bool writeTargetsPdf(const TargetSheet &sheet, const QString &path, QString *error)
{
    {
        QFile probe(path);
        if (!probe.open(QIODevice::WriteOnly)) {
            if (error)
                *error = probe.errorString();
            return false;
        }
    }
    QPdfWriter writer(path);
    writer.setResolution(150);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(12, 12, 12, 12),
                                     QPageLayout::Millimeter));
    writer.setTitle(sheet.title);
    writer.setCreator(QStringLiteral("PhotoLife"));
    QTextDocument doc;
    if (!sheet.map.isNull())
        doc.addResource(QTextDocument::ImageResource, QUrl(QLatin1String(kMapResource)), sheet.map);
    doc.setHtml(targetsHtml(sheet));
    doc.print(&writer);
    return true;
}

} // namespace pl::plan
