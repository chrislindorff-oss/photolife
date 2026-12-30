// PhotoLife's drawn icons: every one draws something at every size, in the
// theme's colours as they are when drawn.

#include "settings/Appearance.h"
#include "ui/Icons.h"
#include "ui/ThemeManager.h"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QtTest>

using namespace pl;

namespace {

const QList<icons::Id> kAll = {icons::Id::Tree,  icons::Id::Library, icons::Id::Review,    icons::Id::Inat,
                               icons::Id::Organise, icons::Id::Plan, icons::Id::Guide, icons::Id::Catalogue, icons::Id::Server};

// The most common opaque colour drawn, and how many pixels are drawn at all.
std::pair<QRgb, int> ink(const QImage &image)
{
    QHash<QRgb, int> counts;
    int drawn = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const QRgb px = image.pixel(x, y);
            if (qAlpha(px) == 255) {
                ++counts[px & 0xFFFFFF];
                ++drawn;
            } else if (qAlpha(px) > 0) {
                ++drawn;
            }
        }
    QRgb best = 0;
    int most = 0;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it)
        if (it.value() > most) {
            most = it.value();
            best = it.key();
        }
    return {best, drawn};
}

} // namespace

class TestIcons : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { qputenv("PHOTOLIFE_SYSTEM_THEME", "light"); }

    void everyIconDrawsAtEverySize()
    {
        for (const ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
            AppearancePrefs p;
            p.themeMode = mode;
            ThemeManager::instance().apply(*qApp, p);
            for (const icons::Id id : kAll) {
                const QIcon icon = icons::icon(id);
                QVERIFY(!icon.isNull());
                for (const int side : {16, 24, 48}) {
                    const QImage image = icon.pixmap(side, side).toImage();
                    QCOMPARE(image.width(), side);
                    const int drawn = ink(image).second;
                    QVERIFY2(drawn > side * side / 20, qPrintable(QStringLiteral("icon %1 at %2px").arg(int(id)).arg(side)));
                    QVERIFY2(drawn < side * side * 3 / 4, "an outline, not a block");
                }
            }
        }
    }

    // Muted normally, the accent when on; and both follow a theme change.
    void coloursFollowTheTheme()
    {
        AppearancePrefs p;
        p.themeMode = ThemeMode::Light;
        ThemeManager::instance().apply(*qApp, p);
        const QIcon icon = icons::icon(icons::Id::Library);   // made once, before the change
        const QColor lightMuted = ThemeManager::instance().colors().textMuted;
        QCOMPARE(QColor(ink(icon.pixmap(48, 48).toImage()).first), QColor(lightMuted.rgb() & 0xFFFFFF));
        const QColor accent = ThemeManager::instance().colors().accent;
        QCOMPARE(QColor(ink(icon.pixmap(48, 48, QIcon::Normal, QIcon::On).toImage()).first),
                 QColor(accent.rgb() & 0xFFFFFF));

        p.themeMode = ThemeMode::Dark;
        ThemeManager::instance().apply(*qApp, p);
        const QColor darkMuted = ThemeManager::instance().colors().textMuted;
        QVERIFY(darkMuted != lightMuted);
        QCOMPARE(QColor(ink(icon.pixmap(48, 48).toImage()).first), QColor(darkMuted.rgb() & 0xFFFFFF));
    }

    // SHOT_OUT=<dir>: every icon at 48, 24 and 16 px, light then dark (the
    // first of each row as when on).
    void sheet()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        QImage sheet(8 * 56 + 8, 6 * 56 + 8, QImage::Format_ARGB32);
        QPainter p(&sheet);
        int band = 0;
        for (const ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
            AppearancePrefs prefs;
            prefs.themeMode = mode;
            ThemeManager::instance().apply(*qApp, prefs);
            p.fillRect(0, band * 3 * 56, sheet.width(), 3 * 56 + 8, ThemeManager::instance().colors().surface);
            for (int s = 0; s < 3; ++s) {
                const int side = s == 0 ? 48 : s == 1 ? 24 : 16;
                for (int i = 0; i < kAll.size(); ++i)
                    p.drawPixmap(8 + i * 56, 8 + (band * 3 + s) * 56,
                                 icons::icon(kAll.at(i)).pixmap(side, side, QIcon::Normal, i == 0 ? QIcon::On : QIcon::Off));
            }
            ++band;
        }
        p.end();
        QDir().mkpath(out);
        QVERIFY(sheet.save(out + QStringLiteral("/icons.png")));
    }
};

QTEST_MAIN(TestIcons)
#include "tst_icons.moc"
