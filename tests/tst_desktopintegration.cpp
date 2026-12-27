// DesktopIntegration: PhotoLife's icon, and its entry in the applications menu.
#include "app/DesktopIntegration.h"

#include <QTest>

using namespace pl;

class TestDesktopIntegration : public QObject
{
    Q_OBJECT

private slots:
    void theIconHasEverySize();
    void theEntryLaunchesThatCopy();
};

void TestDesktopIntegration::theIconHasEverySize()
{
    const QIcon icon = DesktopIntegration::appIcon();
    QVERIFY(!icon.isNull());
    const QList<QSize> sizes = icon.availableSizes();
    for (const int size : {16, 32, 48, 256, 512})
        QVERIFY2(sizes.contains(QSize(size, size)), qPrintable(QString::number(size)));
    // Drawn, not blank: the corner is clear and the middle isn't.
    const QImage image = icon.pixmap(64, 64).toImage();
    QVERIFY(qAlpha(image.pixel(0, 0)) < 32);
    QVERIFY(qAlpha(image.pixel(32, 50)) > 200);
}

void TestDesktopIntegration::theEntryLaunchesThatCopy()
{
    const QString entry =
        DesktopIntegration::desktopEntry(QStringLiteral("/home/me/My Apps/PhotoLife-1.0 \"x\" $HOME 50%.AppImage"));
    QVERIFY(entry.startsWith(QStringLiteral("[Desktop Entry]\n")));
    // Quoted, with what the spec reserves escaped, and the files it's given.
    QVERIFY2(entry.contains(QStringLiteral(
                 "Exec=\"/home/me/My Apps/PhotoLife-1.0 \\\"x\\\" \\$HOME 50%%.AppImage\" %F\n")),
             qPrintable(entry));
    // Its own name and icon id: a preview build (PHOTOLIFE_PREVIEW) has its
    // own, so it never takes over the real one's menu entry.
    QVERIFY(entry.contains(QStringLiteral("Icon=%1\n").arg(QString::fromLatin1(pl::kDesktopId))));
    QVERIFY(entry.contains(QStringLiteral("Name=%1\n").arg(QString::fromLatin1(pl::kDisplayName))));
    QVERIFY(entry.contains(QStringLiteral("StartupWMClass=PhotoLife\n")));
    QVERIFY(entry.contains(QStringLiteral("X-PhotoLife-Generated=true")));
}

QTEST_MAIN(TestDesktopIntegration)
#include "tst_desktopintegration.moc"
