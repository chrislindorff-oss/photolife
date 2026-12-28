#include <QtTest>

#include <QBuffer>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>

#include "scan/Exif.h"

using namespace pl::scan;

namespace {

void putU16(QByteArray &b, quint16 v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
}

void putU32(QByteArray &b, quint32 v)
{
    for (int i = 0; i < 4; ++i)
        b.append(char((v >> (8 * i)) & 0xFF));
}

void putEntry(QByteArray &b, quint16 tag, quint16 type, quint32 count, quint32 value)
{
    putU16(b, tag);
    putU16(b, type);
    putU32(b, count);
    putU32(b, value);
}

// An ASCII entry whose value fits inline (<=4 bytes), so the value field holds
// the raw text itself rather than a pointer.
void putEntryInlineAscii(QByteArray &b, quint16 tag, const QByteArray &text)
{
    putU16(b, tag);
    putU16(b, 2);   // ASCII
    putU32(b, quint32(text.size()));
    QByteArray padded = text;
    while (padded.size() < 4)
        padded.append('\0');
    b.append(padded.left(4));
}

void putRational(QByteArray &b, quint32 num, quint32 den)
{
    putU32(b, num);
    putU32(b, den);
}

// A little-endian TIFF blob (the bytes that follow "Exif\0\0"): IFD0 carries
// Make + an Exif-IFD pointer; the Exif IFD carries DateTimeOriginal.
QByteArray sampleTiff()
{
    const QByteArray make = QByteArrayLiteral("Nikon\0");             // 6 bytes
    const QByteArray dto = QByteArrayLiteral("2020:09:28 07:31:00\0"); // 20 bytes

    const quint32 kMakeAt = 38;
    const quint32 kExifIfdAt = 44;
    const quint32 kDtoAt = 62;

    QByteArray b;
    b.append("II");
    putU16(b, 0x002A);
    putU32(b, 8);                       // IFD0 at offset 8

    putU16(b, 2);                       // IFD0: 2 entries
    putEntry(b, 0x010F, 2, make.size(), kMakeAt);
    putEntry(b, 0x8769, 4, 1, kExifIfdAt);
    putU32(b, 0);                       // no IFD1
    Q_ASSERT(b.size() == int(kMakeAt));
    b.append(make);

    Q_ASSERT(b.size() == int(kExifIfdAt));
    putU16(b, 1);                       // Exif IFD: 1 entry
    putEntry(b, 0x9003, 2, dto.size(), kDtoAt);
    putU32(b, 0);
    Q_ASSERT(b.size() == int(kDtoAt));
    b.append(dto);

    return b;
}

// Like sampleTiff(), but IFD0 also points at a GPS IFD carrying
// GPSLatitude(Ref)/GPSLongitude(Ref). latRef/lonRef select the hemisphere
// ("S"/"N" and "W"/"E") to exercise the sign logic in both directions.
QByteArray sampleTiffWithGps(const QByteArray &latRef, const QByteArray &lonRef)
{
    const QByteArray make = QByteArrayLiteral("Nikon\0");
    const QByteArray dto = QByteArrayLiteral("2020:09:28 07:31:00\0");

    const quint32 kMakeAt = 50;
    const quint32 kExifIfdAt = 56;
    const quint32 kDtoAt = 74;
    const quint32 kGpsIfdAt = 94;
    const quint32 kGpsLatAt = 148;
    const quint32 kGpsLonAt = 172;

    QByteArray b;
    b.append("II");
    putU16(b, 0x002A);
    putU32(b, 8);                       // IFD0 at offset 8

    putU16(b, 3);                       // IFD0: 3 entries
    putEntry(b, 0x010F, 2, make.size(), kMakeAt);
    putEntry(b, 0x8769, 4, 1, kExifIfdAt);
    putEntry(b, 0x8825, 4, 1, kGpsIfdAt);
    putU32(b, 0);                       // no IFD1
    Q_ASSERT(b.size() == int(kMakeAt));
    b.append(make);

    Q_ASSERT(b.size() == int(kExifIfdAt));
    putU16(b, 1);                       // Exif IFD: 1 entry
    putEntry(b, 0x9003, 2, dto.size(), kDtoAt);
    putU32(b, 0);
    Q_ASSERT(b.size() == int(kDtoAt));
    b.append(dto);

    Q_ASSERT(b.size() == int(kGpsIfdAt));
    putU16(b, 4);                                    // GPS IFD: 4 entries
    putEntryInlineAscii(b, 0x0001, latRef);          // GPSLatitudeRef
    putEntry(b, 0x0002, 5, 3, kGpsLatAt);            // GPSLatitude
    putEntryInlineAscii(b, 0x0003, lonRef);          // GPSLongitudeRef
    putEntry(b, 0x0004, 5, 3, kGpsLonAt);            // GPSLongitude
    putU32(b, 0);
    Q_ASSERT(b.size() == int(kGpsLatAt));
    putRational(b, 10, 1);   // 10 deg
    putRational(b, 30, 1);   // 30 min
    putRational(b, 0, 1);    // 0 sec  -> 10.5 degrees
    Q_ASSERT(b.size() == int(kGpsLonAt));
    putRational(b, 20, 1);   // 20 deg
    putRational(b, 15, 1);   // 15 min
    putRational(b, 0, 1);    // 0 sec  -> 20.25 degrees

    return b;
}

// Like sampleTiffWithGps(), but with the GPS IFD ~300 KB in, past a big
// maker note, as Nikon writes a NEF.
QByteArray sampleTiffWithFarGps()
{
    QByteArray b = sampleTiffWithGps("S", "E");
    const quint32 shift = 300000;
    auto setU32 = [&b](int at, quint32 v) { qToLittleEndian(v, b.data() + at); };
    setU32(8 + 2 + 2 * 12 + 8, 94 + shift);     // IFD0's GPS pointer
    setU32(94 + 2 + 1 * 12 + 8, 148 + shift);   // GPSLatitude's values
    setU32(94 + 2 + 3 * 12 + 8, 172 + shift);   // GPSLongitude's values
    b.insert(94, QByteArray(int(shift), '\0'));
    return b;
}

// IFD0 points at an Exif IFD carrying ExposureTime 1/250, FNumber 5.6,
// ISO 400 (an inline SHORT) and LensModel.
QByteArray sampleTiffWithExposure()
{
    const QByteArray lens = QByteArrayLiteral("RF100-500mm F4.5-7.1 L IS USM\0");
    const quint32 kExifIfdAt = 26;
    const quint32 kExposureAt = 80;
    const quint32 kFNumberAt = 88;
    const quint32 kLensAt = 96;

    QByteArray b;
    b.append("II");
    putU16(b, 0x002A);
    putU32(b, 8);
    putU16(b, 1);                                   // IFD0: the Exif pointer
    putEntry(b, 0x8769, 4, 1, kExifIfdAt);
    putU32(b, 0);
    Q_ASSERT(b.size() == int(kExifIfdAt));
    putU16(b, 4);
    putEntry(b, 0x829A, 5, 1, kExposureAt);
    putEntry(b, 0x829D, 5, 1, kFNumberAt);
    putEntry(b, 0x8827, 3, 1, 400);
    putEntry(b, 0xA434, 2, quint32(lens.size()), kLensAt);
    putU32(b, 0);
    Q_ASSERT(b.size() == int(kExposureAt));
    putRational(b, 1, 250);
    putRational(b, 56, 10);
    Q_ASSERT(b.size() == int(kLensAt));
    b.append(lens);
    return b;
}

QByteArray wrapAsJpeg(const QByteArray &tiff)
{
    QByteArray payload = QByteArrayLiteral("Exif\0\0") + tiff;
    QByteArray jpeg;
    jpeg.append('\xFF').append('\xD8');                   // SOI
    jpeg.append('\xFF').append('\xE1');                   // APP1
    putU16(jpeg, quint16(payload.size() + 2));            // big-endian segment length
    // putU16 is little-endian; JPEG segment length is big-endian, so fix it:
    jpeg[jpeg.size() - 2] = char((payload.size() + 2) >> 8);
    jpeg[jpeg.size() - 1] = char((payload.size() + 2) & 0xFF);
    jpeg.append(payload);
    jpeg.append('\xFF').append('\xD9');                   // EOI
    return jpeg;
}

} // namespace

class TestExif : public QObject
{
    Q_OBJECT

private slots:
    void parsesDateAndMakeFromSegment();
    void parsesFromJpegFraming();
    void nonJpegYieldsEmpty();
    void jpegWithoutExifYieldsEmpty();
    void truncatedSegmentDoesNotCrash();
    void parsesGpsSouthWest();
    void parsesGpsNorthEast();
    void readsATiffRawsHeaderAndAFarGpsDirectory();
    void parsesFocalLength();
    void readPhotoExifReadsAJpeg();
    void prettyCameraNames_data();
    void prettyCameraNames();
    void focalTexts();
    void parsesExposure();
    void exposureAndApertureTexts();
};

namespace {

// sampleTiff() with a FocalLength (300 mm, as 3000/10) beside the date.
QByteArray sampleTiffWithFocal()
{
    const QByteArray make = QByteArrayLiteral("Nikon\0");
    const QByteArray dto = QByteArrayLiteral("2020:09:28 07:31:00\0");
    const quint32 kMakeAt = 38, kExifIfdAt = 44, kDtoAt = 74, kFocalAt = 94;
    QByteArray b;
    b.append("II");
    putU16(b, 0x002A);
    putU32(b, 8);
    putU16(b, 2);
    putEntry(b, 0x010F, 2, make.size(), kMakeAt);
    putEntry(b, 0x8769, 4, 1, kExifIfdAt);
    putU32(b, 0);
    Q_ASSERT(b.size() == int(kMakeAt));
    b.append(make);
    Q_ASSERT(b.size() == int(kExifIfdAt));
    putU16(b, 2);
    putEntry(b, 0x9003, 2, dto.size(), kDtoAt);
    putEntry(b, 0x920A, 5, 1, kFocalAt);
    putU32(b, 0);
    Q_ASSERT(b.size() == int(kDtoAt));
    b.append(dto);
    Q_ASSERT(b.size() == int(kFocalAt));
    putRational(b, 3000, 10);
    return b;
}

} // namespace

void TestExif::parsesFocalLength()
{
    const ExifData e = parseExifSegment(sampleTiffWithFocal());
    QVERIFY(e.focalLength.has_value());
    QCOMPARE(*e.focalLength, 300.0);
    QVERIFY(e.hasDate());
    QVERIFY(!parseExifSegment(sampleTiff()).focalLength.has_value());
}

void TestExif::readPhotoExifReadsAJpeg()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("a.jpg"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(wrapAsJpeg(sampleTiffWithFocal()));
    f.close();
    const ExifData e = readPhotoExif(path);
    QCOMPARE(e.cameraMake, QStringLiteral("Nikon"));
    QCOMPARE(e.focalLength.value_or(0), 300.0);
    QVERIFY(!readPhotoExif(dir.filePath(QStringLiteral("missing.jpg"))).focalLength);
}

void TestExif::prettyCameraNames_data()
{
    QTest::addColumn<QString>("make");
    QTest::addColumn<QString>("model");
    QTest::addColumn<QString>("expected");
    QTest::newRow("nikon") << "NIKON CORPORATION" << "NIKON D7000" << "Nikon D7000";
    QTest::newRow("nikon d70") << "NIKON CORPORATION" << "NIKON D70" << "Nikon D70";
    QTest::newRow("z6 iii") << "NIKON CORPORATION" << "NIKON Z6_3" << "Nikon Z6III";
    QTest::newRow("z7 ii") << "NIKON CORPORATION" << "NIKON Z 7_2" << "Nikon Z 7II";
    QTest::newRow("coolpix") << "NIKON" << "COOLPIX P330" << "Nikon COOLPIX P330";
    QTest::newRow("pixel") << "Google" << "Pixel 9a" << "Google Pixel 9a";
    QTest::newRow("samsung lower") << "samsung" << "GT-I9100T" << "Samsung GT-I9100T";
    QTest::newRow("samsung upper") << "SAMSUNG" << "GT-I9100T" << "Samsung GT-I9100T";
    QTest::newRow("hp") << "Hewlett-Packard Company" << "HP PhotoSmart 315" << "HP PhotoSmart 315";
    QTest::newRow("canon") << "Canon" << "Canon EOS R5" << "Canon EOS R5";
    QTest::newRow("olympus") << "OLYMPUS IMAGING CORP." << "E-M1MarkII" << "Olympus E-M1MarkII";
    QTest::newRow("unknown maker") << "XIAOMI" << "Redmi Note 8" << "Xiaomi Redmi Note 8";
    QTest::newRow("nul junk") << QString(7, QChar(0)) + " " + QString(7, QChar(0)) << QString(3, QChar(0)) << "";
    QTest::newRow("model only") << "" << "DSC-RX10" << "DSC-RX10";
    QTest::newRow("empty") << "" << "" << "";
}

void TestExif::prettyCameraNames()
{
    QFETCH(QString, make);
    QFETCH(QString, model);
    QFETCH(QString, expected);
    QCOMPARE(prettyCameraName(make, model), expected);
}

void TestExif::focalTexts()
{
    QCOMPARE(focalText(300.0), QStringLiteral("300 mm"));
    QCOMPARE(focalText(18.0), QStringLiteral("18 mm"));
    QCOMPARE(focalText(4.53), QStringLiteral("4.5 mm"));
    QCOMPARE(focalText(0), QString());
}

void TestExif::parsesExposure()
{
    const ExifData e = parseExifSegment(sampleTiffWithExposure());
    QVERIFY(e.exposureTime.has_value());
    QCOMPARE(*e.exposureTime, 1.0 / 250.0);
    QVERIFY(e.fNumber.has_value());
    QCOMPARE(*e.fNumber, 5.6);
    QCOMPARE(e.iso.value_or(0), 400);
    QCOMPARE(e.lensModel, QStringLiteral("RF100-500mm F4.5-7.1 L IS USM"));
    // Older samples have none of them.
    const ExifData plain = parseExifSegment(sampleTiff());
    QVERIFY(!plain.exposureTime && !plain.fNumber && !plain.iso);
    QVERIFY(plain.lensModel.isEmpty());
}

void TestExif::exposureAndApertureTexts()
{
    QCOMPARE(exposureText(1.0 / 250.0), QStringLiteral("1/250 s"));
    QCOMPARE(exposureText(1.0 / 8.0), QStringLiteral("1/8 s"));
    QCOMPARE(exposureText(0.5), QStringLiteral("0.5 s"));
    QCOMPARE(exposureText(2.0), QStringLiteral("2 s"));
    QCOMPARE(exposureText(0), QString());
    QCOMPARE(apertureText(5.6), QStringLiteral("f/5.6"));
    QCOMPARE(apertureText(11.0), QStringLiteral("f/11"));
    QCOMPARE(apertureText(0), QString());
}

void TestExif::parsesDateAndMakeFromSegment()
{
    const ExifData e = parseExifSegment(sampleTiff());
    QVERIFY(e.hasDate());
    QCOMPARE(e.dateTimeOriginal.date(), QDate(2020, 9, 28));
    QCOMPARE(e.dateTimeOriginal.time(), QTime(7, 31, 0));
    QCOMPARE(e.cameraMake, QStringLiteral("Nikon"));
}

void TestExif::parsesFromJpegFraming()
{
    QByteArray jpeg = wrapAsJpeg(sampleTiff());
    QBuffer buf(&jpeg);
    QVERIFY(buf.open(QIODevice::ReadOnly));
    const ExifData e = readJpegExif(buf);
    QCOMPARE(e.dateTimeOriginal.date(), QDate(2020, 9, 28));
}

void TestExif::nonJpegYieldsEmpty()
{
    QByteArray png = QByteArrayLiteral("\x89PNG\r\n\x1a\n and then some");
    QBuffer buf(&png);
    QVERIFY(buf.open(QIODevice::ReadOnly));
    QVERIFY(!readJpegExif(buf).hasDate());
}

void TestExif::jpegWithoutExifYieldsEmpty()
{
    QByteArray jpeg;
    jpeg.append('\xFF').append('\xD8').append('\xFF').append('\xD9');
    QBuffer buf(&jpeg);
    QVERIFY(buf.open(QIODevice::ReadOnly));
    QVERIFY(!readJpegExif(buf).hasDate());
}

void TestExif::truncatedSegmentDoesNotCrash()
{
    QByteArray tiff = sampleTiff();
    for (int cut = tiff.size(); cut > 0; cut -= 3)
        (void)parseExifSegment(tiff.left(cut));  // must not crash or hang
    QVERIFY(true);

    const QByteArray withGps = sampleTiffWithGps("S", "W");
    for (int cut = withGps.size(); cut > 0; cut -= 3)
        (void)parseExifSegment(withGps.left(cut));
    QVERIFY(true);
}

void TestExif::parsesGpsSouthWest()
{
    const ExifData e = parseExifSegment(sampleTiffWithGps("S", "W"));
    QVERIFY(e.hasGps());
    QVERIFY(qAbs(e.latitude.value() - (-10.5)) < 1e-6);
    QVERIFY(qAbs(e.longitude.value() - (-20.25)) < 1e-6);
}

void TestExif::parsesGpsNorthEast()
{
    const ExifData e = parseExifSegment(sampleTiffWithGps("N", "E"));
    QVERIFY(e.hasGps());
    QVERIFY(qAbs(e.latitude.value() - 10.5) < 1e-6);
    QVERIFY(qAbs(e.longitude.value() - 20.25) < 1e-6);
}

void TestExif::readsATiffRawsHeaderAndAFarGpsDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray tiff = sampleTiffWithFarGps();
    // The first read alone doesn't reach the GPS...
    QVERIFY(!parseExifSegment(tiff.left(64 * 1024)).hasGps());
    const QString nef = dir.filePath(QStringLiteral("DSC_0001.NEF"));
    {
        QFile f(nef);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(tiff);
        f.write(QByteArray(1024 * 1024, '\x55'));   // the picture
    }
    // ...so it reads on to it.
    const ExifData e = readTiffExif(nef);
    QCOMPARE(e.dateTimeOriginal, QDateTime(QDate(2020, 9, 28), QTime(7, 31, 0)));
    QVERIFY(e.hasGps());
    QVERIFY(qAbs(e.latitude.value() - (-10.5)) < 1e-6);
    QVERIFY(qAbs(e.longitude.value() - 20.25) < 1e-6);

    // Not a TIFF (a CR3, a JPEG...): nothing.
    const QString other = dir.filePath(QStringLiteral("IMG_0001.CR3"));
    {
        QFile f(other);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray("\0\0\0\x18" "ftypcrx ") + QByteArray(4096, '\0'));
    }
    QVERIFY(!readTiffExif(other).hasDate());
}

QTEST_APPLESS_MAIN(TestExif)
#include "tst_exif.moc"
