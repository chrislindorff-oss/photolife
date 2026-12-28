#include "scan/Exif.h"

#include "raw/RawPreview.h"
#include "scan/FileScanner.h"

#include <algorithm>
#include <cmath>

#include <QBuffer>
#include <QFile>
#include <QRegularExpression>
#include <QIODevice>
#include <QtEndian>

namespace pl::scan {
namespace {

constexpr int kMaxScanBytes = 256 * 1024;

// EXIF field type sizes, indexed by the TIFF type code (1..12).
int typeSize(quint16 type)
{
    switch (type) {
    case 1: case 2: case 6: case 7: return 1;   // BYTE, ASCII, SBYTE, UNDEFINED
    case 3: case 8:                 return 2;   // SHORT, SSHORT
    case 4: case 9: case 11:        return 4;   // LONG, SLONG, FLOAT
    case 5: case 10: case 12:       return 8;   // RATIONAL, SRATIONAL, DOUBLE
    default:                        return 0;
    }
}

template <typename T>
T read(const QByteArray &d, int offset, bool bigEndian, bool *ok)
{
    if (offset < 0 || offset + int(sizeof(T)) > d.size()) {
        *ok = false;
        return T{};
    }
    const uchar *p = reinterpret_cast<const uchar *>(d.constData()) + offset;
    return bigEndian ? qFromBigEndian<T>(p) : qFromLittleEndian<T>(p);
}

QDateTime parseExifDateTime(const QString &s)
{
    // "YYYY:MM:DD HH:MM:SS", with a trailing NUL already stripped.
    QDateTime dt = QDateTime::fromString(s.trimmed(), QStringLiteral("yyyy:MM:dd HH:mm:ss"));
    dt.setTimeSpec(Qt::LocalTime);
    return dt;
}

struct IfdReader
{
    const QByteArray &tiff;
    bool bigEndian = false;
    bool ok = true;

    QString ascii(int valueOffset, int count)
    {
        if (valueOffset < 0 || count <= 0 || valueOffset + count > tiff.size())
            return {};
        QByteArray raw = tiff.mid(valueOffset, count);
        const int nul = raw.indexOf('\0');
        if (nul >= 0)
            raw.truncate(nul);
        return QString::fromLatin1(raw).trimmed();
    }

    // Walks one IFD at `ifdOffset`. Invokes `onTag(tag, type, count, valuePos)`
    // for each entry, where valuePos is the absolute offset of the value (inline
    // for <=4 bytes, otherwise the pointed-to location). Returns the offset of
    // the next IFD, or 0.
    template <typename Fn>
    quint32 walk(quint32 ifdOffset, Fn onTag)
    {
        bool localOk = true;
        const quint16 count = read<quint16>(tiff, ifdOffset, bigEndian, &localOk);
        if (!localOk)
            return 0;

        int entry = int(ifdOffset) + 2;
        for (int i = 0; i < count; ++i, entry += 12) {
            const quint16 tag = read<quint16>(tiff, entry, bigEndian, &localOk);
            const quint16 type = read<quint16>(tiff, entry + 2, bigEndian, &localOk);
            const quint32 num = read<quint32>(tiff, entry + 4, bigEndian, &localOk);
            if (!localOk)
                break;

            const int bytes = typeSize(type) * int(num);
            int valuePos = entry + 8;
            if (bytes > 4) {
                valuePos = int(read<quint32>(tiff, entry + 8, bigEndian, &localOk));
                if (!localOk)
                    break;
            }
            onTag(tag, type, num, valuePos);
        }

        return read<quint32>(tiff, entry, bigEndian, &localOk);
    }
};

} // namespace

ExifData parseExifSegment(const QByteArray &tiff)
{
    ExifData out;
    if (tiff.size() < 8)
        return out;

    const QByteArray order = tiff.left(2);
    bool bigEndian;
    if (order == "II")
        bigEndian = false;
    else if (order == "MM")
        bigEndian = true;
    else
        return out;

    bool ok = true;
    if (read<quint16>(tiff, 2, bigEndian, &ok) != 0x002A || !ok)
        return out;

    const quint32 ifd0 = read<quint32>(tiff, 4, bigEndian, &ok);
    if (!ok || ifd0 >= quint32(tiff.size()))
        return out;

    IfdReader reader{tiff, bigEndian};
    quint32 exifIfd = 0;
    quint32 gpsIfd = 0;

    reader.walk(ifd0, [&](quint16 tag, quint16 type, quint32 count, int valuePos) {
        switch (tag) {
        case 0x010F:  // Make
            if (type == 2)
                out.cameraMake = reader.ascii(valuePos, int(count));
            break;
        case 0x0110:  // Model
            if (type == 2)
                out.cameraModel = reader.ascii(valuePos, int(count));
            break;
        case 0x8769:  // Exif IFD pointer
            exifIfd = read<quint32>(tiff, valuePos, bigEndian, &ok);
            break;
        case 0x8825:  // GPSInfo IFD pointer
            gpsIfd = read<quint32>(tiff, valuePos, bigEndian, &ok);
            break;
        default:
            break;
        }
    });

    if (exifIfd != 0 && exifIfd < quint32(tiff.size())) {
        // One unsigned RATIONAL at `valuePos`, when it's a usable, positive number.
        auto rational = [&](int valuePos) -> std::optional<double> {
            bool ok1 = true, ok2 = true;
            const quint32 num = read<quint32>(tiff, valuePos, bigEndian, &ok1);
            const quint32 den = read<quint32>(tiff, valuePos + 4, bigEndian, &ok2);
            if (ok1 && ok2 && den != 0 && num != 0)
                return double(num) / double(den);
            return std::nullopt;
        };
        reader.walk(exifIfd, [&](quint16 tag, quint16 type, quint32 count, int valuePos) {
            if (tag == 0x920A && type == 5 && count == 1) {   // FocalLength, a RATIONAL
                out.focalLength = rational(valuePos);
                return;
            }
            if (tag == 0x829A && type == 5 && count >= 1) {   // ExposureTime
                out.exposureTime = rational(valuePos);
                return;
            }
            if (tag == 0x829D && type == 5 && count >= 1) {   // FNumber
                out.fNumber = rational(valuePos);
                return;
            }
            if (tag == 0x8827 && count >= 1 && (type == 3 || type == 4)) {   // ISO, a SHORT (or LONG)
                bool okIso = true;
                const quint32 iso = type == 3 ? read<quint16>(tiff, valuePos, bigEndian, &okIso)
                                              : read<quint32>(tiff, valuePos, bigEndian, &okIso);
                if (okIso && iso > 0)
                    out.iso = int(iso);
                return;
            }
            if (tag == 0xA434 && type == 2) {   // LensModel
                out.lensModel = reader.ascii(valuePos, int(count));
                return;
            }
            if ((tag == 0x9003 || tag == 0x0132) && type == 2 && !out.dateTimeOriginal.isValid()) {
                const QDateTime dt = parseExifDateTime(reader.ascii(valuePos, int(count)));
                if (dt.isValid())
                    out.dateTimeOriginal = dt;
            }
        });
    }

    if (gpsIfd != 0 && gpsIfd < quint32(tiff.size())) {
        QString latRef, lonRef;
        std::optional<double> latAbs, lonAbs;

        // A GPS coordinate is stored as three RATIONALs (degrees, minutes,
        // seconds), each 8 bytes: a 4-byte numerator then a 4-byte denominator.
        auto readDms = [&](int valuePos) -> std::optional<double> {
            double total = 0.0;
            const double scale[3] = {1.0, 60.0, 3600.0};
            for (int i = 0; i < 3; ++i) {
                bool ok1 = true, ok2 = true;
                const quint32 num = read<quint32>(tiff, valuePos + i * 8, bigEndian, &ok1);
                const quint32 den = read<quint32>(tiff, valuePos + i * 8 + 4, bigEndian, &ok2);
                if (!ok1 || !ok2 || den == 0)
                    return std::nullopt;
                total += (double(num) / double(den)) / scale[i];
            }
            return total;
        };

        reader.walk(gpsIfd, [&](quint16 tag, quint16 type, quint32 count, int valuePos) {
            switch (tag) {
            case 0x0001:  // GPSLatitudeRef
                if (type == 2)
                    latRef = reader.ascii(valuePos, int(count));
                break;
            case 0x0002:  // GPSLatitude
                if (type == 5 && count == 3)
                    latAbs = readDms(valuePos);
                break;
            case 0x0003:  // GPSLongitudeRef
                if (type == 2)
                    lonRef = reader.ascii(valuePos, int(count));
                break;
            case 0x0004:  // GPSLongitude
                if (type == 5 && count == 3)
                    lonAbs = readDms(valuePos);
                break;
            default:
                break;
            }
        });

        if (latAbs && lonAbs) {
            out.latitude = (latRef == QLatin1String("S")) ? -*latAbs : *latAbs;
            out.longitude = (lonRef == QLatin1String("W")) ? -*lonAbs : *lonAbs;
        }
    }

    return out;
}

ExifData readJpegExif(QIODevice &device)
{
    const QByteArray head = device.read(kMaxScanBytes);
    if (head.size() < 4 || quint8(head[0]) != 0xFF || quint8(head[1]) != 0xD8)
        return {};  // not a JPEG

    int pos = 2;
    while (pos + 4 <= head.size()) {
        if (quint8(head[pos]) != 0xFF)
            break;
        const quint8 marker = quint8(head[pos + 1]);
        if (marker == 0xD9 || marker == 0xDA)  // EOI / start of scan
            break;

        const int segLen = (quint8(head[pos + 2]) << 8) | quint8(head[pos + 3]);
        if (segLen < 2)
            break;
        const int segStart = pos + 4;
        const int segEnd = pos + 2 + segLen;

        if (marker == 0xE1 && segEnd <= head.size()) {  // APP1
            const QByteArray body = head.mid(segStart, segEnd - segStart);
            if (body.startsWith(QByteArray("Exif\0\0", 6)))
                return parseExifSegment(body.mid(6));
        }

        pos = segEnd;
    }

    return {};
}

std::optional<int> readXmpRating(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    // XMP sits near the start of a JPEG; a sidecar is all XMP.
    const QByteArray head = file.read(kMaxScanBytes * 4);
    // xmp:Rating="5" (an attribute) or <xmp:Rating>5</xmp:Rating>.
    static const QRegularExpression rating(QStringLiteral("xmp:Rating\\s*(?:=\\s*[\"']|>)\\s*(-?\\d)"));
    const int at = head.indexOf("xmp:Rating");
    if (at < 0)
        return std::nullopt;
    const QRegularExpressionMatch m = rating.match(QString::fromLatin1(head.mid(at, 64)));
    if (!m.hasMatch())
        return std::nullopt;
    return m.captured(1).toInt();
}

QHash<QString, QString> readXmpNotes(const QString &path)
{
    QHash<QString, QString> out;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return out;
    const QByteArray head = file.read(kMaxScanBytes * 4);
    if (!head.contains("photolife:"))
        return out;
    // photolife:sex="Male" (an attribute) or <photolife:sex>Male</photolife:sex>.
    static const QRegularExpression field(QStringLiteral(
        "photolife:(sex|lifeStage|alive|flowers|notes)\\s*(?:=\\s*\"([^\"]*)\"|>([^<]*)</photolife:\\1>)"));
    const QString text = QString::fromUtf8(head);
    for (auto it = field.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        QString value = m.captured(2).isNull() ? m.captured(3) : m.captured(2);
        value.replace(QStringLiteral("&amp;"), QStringLiteral("&"))
            .replace(QStringLiteral("&lt;"), QStringLiteral("<"))
            .replace(QStringLiteral("&gt;"), QStringLiteral(">"))
            .replace(QStringLiteral("&quot;"), QStringLiteral("\""))
            .replace(QStringLiteral("&apos;"), QStringLiteral("'"));
        if (!value.trimmed().isEmpty())
            out.insert(m.captured(1), value.trimmed());
    }
    return out;
}

std::optional<double> parseXmpCoordinate(const QString &text)
{
    static const QRegularExpression form(
        QStringLiteral("^\\s*(\\d+(?:\\.\\d+)?),(\\d+(?:\\.\\d+)?)(?:,(\\d+(?:\\.\\d+)?))?\\s*([NSEWnsew])\\s*$"));
    const QRegularExpressionMatch m = form.match(text);
    if (!m.hasMatch())
        return std::nullopt;
    double value = m.captured(1).toDouble() + m.captured(2).toDouble() / 60.0;
    if (!m.captured(3).isEmpty())
        value += m.captured(3).toDouble() / 3600.0;
    const QChar ref = m.captured(4).at(0).toUpper();
    return ref == QLatin1Char('S') || ref == QLatin1Char('W') ? -value : value;
}

ExifData readXmpGps(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QString text = QString::fromUtf8(file.read(kMaxScanBytes * 4));
    // exif:GPSLatitude="25,57.2544S" (an attribute) or <exif:GPSLatitude>...</exif:GPSLatitude>.
    auto value = [&text](const QString &tag) -> std::optional<double> {
        const QRegularExpression re(QStringLiteral("exif:%1\\s*(?:=\\s*[\"']|>)\\s*([^\"'<]+)").arg(tag));
        const QRegularExpressionMatch m = re.match(text);
        return m.hasMatch() ? parseXmpCoordinate(m.captured(1)) : std::nullopt;
    };
    ExifData out;
    const std::optional<double> lat = value(QStringLiteral("GPSLatitude"));
    const std::optional<double> lon = value(QStringLiteral("GPSLongitude"));
    if (lat && lon && std::abs(*lat) <= 90 && std::abs(*lon) <= 180) {
        out.latitude = lat;
        out.longitude = lon;
    }
    return out;
}

ExifData readTiffExif(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QByteArray head = file.read(64 * 1024);
    ExifData out = parseExifSegment(head);
    if (out.hasDate() && out.hasGps())
        return out;
    // The GPS directory can lie past a large maker note (Nikon puts it ~250 KB
    // in): read on to just past the furthest directory IFD0 points to.
    if (head.size() < 8 || (head.left(2) != "II" && head.left(2) != "MM"))
        return out;
    const bool bigEndian = head.at(0) == 'M';
    bool ok = true;
    const quint32 ifd0 = read<quint32>(head, 4, bigEndian, &ok);
    if (!ok || ifd0 >= quint32(head.size()))
        return out;
    quint32 furthest = 0;
    IfdReader reader{head, bigEndian};
    reader.walk(ifd0, [&](quint16 tag, quint16, quint32, int valuePos) {
        if (tag == 0x8769 || tag == 0x8825)
            furthest = std::max(furthest, read<quint32>(head, valuePos, bigEndian, &ok));
    });
    constexpr quint32 kMaxRead = 4 * 1024 * 1024;
    if (furthest < quint32(head.size()) || furthest > kMaxRead)
        return out;
    head += file.read(qint64(furthest) + 4096 - head.size());
    return parseExifSegment(head);
}

ExifData readJpegExif(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return readJpegExif(file);
}

QDateTime readTakenCheaply(const QString &path, const QString &suffixIn)
{
    const QString suffix = suffixIn.toLower();
    if (suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg") || suffix == QLatin1String("jpe"))
        return readJpegExif(path).dateTimeOriginal;
    // TIFFs and the TIFF-based RAWs from their header; the rest (CR3, RAF...) through LibRaw.
    QDateTime taken = readTiffExif(path).dateTimeOriginal;
    if (!taken.isValid() && FileScanner::rawExtensions().contains(suffix) && raw::isAvailable())
        taken = raw::readInfo(path).taken;
    return taken;
}

ExifData readPhotoExif(const QString &path)
{
    const auto said = [](const ExifData &e) {
        return e.hasDate() || !e.cameraModel.isEmpty() || !e.cameraMake.isEmpty() || e.focalLength;
    };
    ExifData out = readJpegExif(path);
    if (said(out))
        return out;
    // A RAW: cameras stamp the embedded preview with the shot's EXIF.
    const QByteArray preview = raw::extractEmbeddedJpegBytes(path);
    if (!preview.isEmpty()) {
        QBuffer buffer;
        buffer.setData(preview);
        buffer.open(QIODevice::ReadOnly);
        out = readJpegExif(buffer);
        if (said(out))
            return out;
    }
    return readTiffExif(path);
}

namespace {

// Printable text only: some cameras pad the field with NULs or junk.
QString cleaned(const QString &text)
{
    QString out;
    for (const QChar c : text)
        if (c.isPrint())
            out += c;
    return out.simplified();
}

QString prettyMake(const QString &make)
{
    const QString lower = make.toLower();
    static const QList<QPair<QString, QString>> known = {
        {QStringLiteral("nikon"), QStringLiteral("Nikon")},
        {QStringLiteral("canon"), QStringLiteral("Canon")},
        {QStringLiteral("sony"), QStringLiteral("Sony")},
        {QStringLiteral("fujifilm"), QStringLiteral("Fujifilm")},
        {QStringLiteral("olympus"), QStringLiteral("Olympus")},
        {QStringLiteral("om digital"), QStringLiteral("OM System")},
        {QStringLiteral("panasonic"), QStringLiteral("Panasonic")},
        {QStringLiteral("pentax"), QStringLiteral("Pentax")},
        {QStringLiteral("ricoh"), QStringLiteral("Ricoh")},
        {QStringLiteral("samsung"), QStringLiteral("Samsung")},
        {QStringLiteral("hewlett-packard"), QStringLiteral("HP")},
        {QStringLiteral("leica"), QStringLiteral("Leica")},
        {QStringLiteral("apple"), QStringLiteral("Apple")},
        {QStringLiteral("google"), QStringLiteral("Google")},
        {QStringLiteral("kodak"), QStringLiteral("Kodak")},
        {QStringLiteral("minolta"), QStringLiteral("Minolta")},
        {QStringLiteral("konica minolta"), QStringLiteral("Konica Minolta")},
        {QStringLiteral("casio"), QStringLiteral("Casio")},
    };
    for (const auto &[prefix, name] : known)
        if (lower.startsWith(prefix))
            return name;
    // Otherwise its first word: "XIAOMI" -> "Xiaomi", "HTC" kept.
    QString first = make.section(QLatin1Char(' '), 0, 0);
    if (first.size() > 3 && first == first.toUpper())
        first = first.left(1) + first.mid(1).toLower();
    return first;
}

} // namespace

QString prettyCameraName(const QString &rawMake, const QString &rawModel)
{
    const QString make = prettyMake(cleaned(rawMake));
    QString model = cleaned(rawModel);
    // Nikon's Mark II and III bodies: "Z6_3" -> "Z6III".
    static const QRegularExpression markTwo(QStringLiteral("(\\d)_2\\b"));
    static const QRegularExpression markThree(QStringLiteral("(\\d)_3\\b"));
    model.replace(markTwo, QStringLiteral("\\1II"));
    model.replace(markThree, QStringLiteral("\\1III"));
    // The model often repeats the maker ("NIKON D7000", "HP PhotoSmart 315").
    if (!make.isEmpty()) {
        for (const QString &prefix : {make, cleaned(rawMake).section(QLatin1Char(' '), 0, 0)}) {
            if (!prefix.isEmpty() && model.startsWith(prefix + QLatin1Char(' '), Qt::CaseInsensitive)) {
                model = model.mid(prefix.size() + 1);
                break;
            }
        }
    }
    if (model.isEmpty())
        return make;
    return make.isEmpty() ? model : make + QLatin1Char(' ') + model;
}

QString focalText(double millimetres)
{
    if (millimetres <= 0)
        return {};
    return millimetres < 10 ? QStringLiteral("%1 mm").arg(millimetres, 0, 'f', 1)
                            : QStringLiteral("%1 mm").arg(qRound(millimetres));
}

QString exposureText(double seconds)
{
    if (seconds <= 0)
        return {};
    if (seconds >= 0.3) {
        // Whole seconds plainly, else one decimal: "2 s", "0.5 s", "1.3 s".
        const double rounded = std::round(seconds * 10.0) / 10.0;
        return rounded == std::floor(rounded) ? QStringLiteral("%1 s").arg(qint64(rounded))
                                              : QStringLiteral("%1 s").arg(rounded, 0, 'f', 1);
    }
    return QStringLiteral("1/%1 s").arg(qRound(1.0 / seconds));
}

QString apertureText(double fNumber)
{
    if (fNumber <= 0)
        return {};
    const double rounded = std::round(fNumber * 10.0) / 10.0;
    return rounded == std::floor(rounded) ? QStringLiteral("f/%1").arg(qint64(rounded))
                                          : QStringLiteral("f/%1").arg(rounded, 0, 'f', 1);
}

} // namespace pl::scan
