#include "util/TaxonNames.h"

#include <atomic>

namespace pl::names {

namespace {
std::atomic_bool g_commonFirst{false};
}

void setCommonFirst(bool on)
{
    g_commonFirst = on;
}

bool commonFirst()
{
    return g_commonFirst;
}

Ordered ordered(const QString &scientific, const QString &common)
{
    const QString sci = scientific.trimmed();
    QString com = common.trimmed();
    if (com.compare(sci, Qt::CaseInsensitive) == 0)
        com.clear();
    Ordered o;
    if (sci.isEmpty()) {
        o.first = com;
        o.firstIsScientific = false;
    } else if (com.isEmpty()) {
        o.first = sci;
    } else if (commonFirst()) {
        o.first = com;
        o.second = sci;
        o.firstIsScientific = false;
    } else {
        o.first = sci;
        o.second = com;
    }
    return o;
}

QString plain(const QString &scientific, const QString &common)
{
    const Ordered o = ordered(scientific, common);
    return o.second.isEmpty() ? o.first : o.first + QString::fromUtf8(kSeparator) + o.second;
}

QString html(const QString &scientific, const QString &common)
{
    const Ordered o = ordered(scientific, common);
    const auto part = [](const QString &text, bool italic) {
        return italic ? QStringLiteral("<i>%1</i>").arg(text.toHtmlEscaped()) : text.toHtmlEscaped();
    };
    QString out = part(o.first, o.firstIsScientific);
    if (!o.second.isEmpty())
        out += QString::fromUtf8(kSeparator) + part(o.second, !o.firstIsScientific);
    return out;
}

} // namespace pl::names
