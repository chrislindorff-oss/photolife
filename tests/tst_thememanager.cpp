// ThemeManager: the style sheet comes out whole and Qt parses it, the
// theme swaps live and says so once, the older theme functions follow it.
// SHOT_OUT=<dir> also saves a gallery of widgets in each look, to inspect.

#include "settings/Appearance.h"
#include "ui/Theme.h"
#include "ui/NavRail.h"
#include "ui/ThemeManager.h"
#include "ui/ThemeTokens.h"

#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtTest>

using namespace pl;

namespace {

QStringList g_messages;
QtMessageHandler g_previous = nullptr;

void collect(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    g_messages << message;
    if (g_previous)
        g_previous(type, context, message);
}

AppearancePrefs prefsFor(ThemeMode mode, AccentPreset accent = AccentPreset::Forest)
{
    AppearancePrefs p;
    p.themeMode = mode;
    p.accent = accent;
    return p;
}

// One of everything the style sheet styles.
QWidget *makeGallery()
{
    auto *root = new QWidget;
    root->resize(840, 520);
    auto *sides = new QHBoxLayout(root);
    sides->setContentsMargins(0, 0, 0, 0);
    // The nav rail, as down the main window's edge.
    auto *rail = new NavRail(root);
    auto *views = new QActionGroup(rail);
    for (const auto &[icon, name] : {std::pair{icons::Id::Tree, QStringLiteral("Tree")},
                                     std::pair{icons::Id::Library, QStringLiteral("Library")},
                                     std::pair{icons::Id::Review, QStringLiteral("Review")},
                                     std::pair{icons::Id::Organise, QStringLiteral("Organise")}}) {
        auto *a = new QAction(name, rail);
        a->setCheckable(true);
        views->addAction(a);
        rail->addView(a, icon, name);
        if (icon == icons::Id::Tree)
            a->setChecked(true);
    }
    auto *guide = new QAction(QStringLiteral("Getting Started"), rail);
    guide->setCheckable(true);
    rail->addFootToggle(guide, icons::Id::Guide, QStringLiteral("Guide"));
    rail->setCatalogueVisible(true);
    rail->catalogueTile()->setCatalogue(false, QStringLiteral("Local"), currentThemeColors().secondaryAccent,
                                        QStringLiteral("Local catalogue"));
    sides->addWidget(rail);
    auto *body = new QWidget(root);
    sides->addWidget(body, 1);
    auto *outer = new QVBoxLayout(body);

    auto *buttons = new QHBoxLayout;
    auto *plain = new QPushButton(QStringLiteral("Button"));
    auto *def = new QPushButton(QStringLiteral("Default"));
    def->setDefault(true);
    auto *toggle = new QPushButton(QStringLiteral("On"));
    toggle->setCheckable(true);
    toggle->setChecked(true);
    auto *disabled = new QPushButton(QStringLiteral("Disabled"));
    disabled->setEnabled(false);
    auto *tool = new QToolButton;
    tool->setText(QStringLiteral("Tool"));
    auto *chip = new QToolButton;
    chip->setText(QStringLiteral("Chip"));
    chip->setProperty("chip", true);
    chip->setCheckable(true);
    chip->setChecked(true);
    for (QWidget *w : {static_cast<QWidget *>(plain), static_cast<QWidget *>(def), static_cast<QWidget *>(toggle),
                       static_cast<QWidget *>(disabled), static_cast<QWidget *>(tool), static_cast<QWidget *>(chip)})
        buttons->addWidget(w);
    outer->addLayout(buttons);

    auto *inputs = new QHBoxLayout;
    auto *focused = new QLineEdit(QStringLiteral("Focused"));
    focused->setObjectName(QStringLiteral("focusedEdit"));
    inputs->addWidget(focused);
    inputs->addWidget(new QLineEdit(QStringLiteral("Line edit")));
    auto *combo = new QComboBox;
    combo->addItems({QStringLiteral("Combo"), QStringLiteral("Two")});
    inputs->addWidget(combo);
    auto *selector = new QComboBox;
    selector->setObjectName(QStringLiteral("referenceTreeSelector"));
    selector->addItem(QStringLiteral("Birds of Australia"));
    inputs->addWidget(selector);
    inputs->addWidget(new QSpinBox);
    outer->addLayout(inputs);

    auto *checks = new QHBoxLayout;
    auto *on = new QCheckBox(QStringLiteral("Ticked"));
    on->setChecked(true);
    checks->addWidget(on);
    checks->addWidget(new QCheckBox(QStringLiteral("Not ticked")));
    auto *radio = new QRadioButton(QStringLiteral("Radio"));
    radio->setChecked(true);
    checks->addWidget(radio);
    auto *banner = new QLabel(QStringLiteral("Showing 12 of 840 taxa"));
    banner->setObjectName(QStringLiteral("treeFilterBanner"));
    checks->addWidget(banner);
    outer->addLayout(checks);

    auto *tabs = new QTabWidget;
    auto *tree = new QTreeWidget;
    tree->setHeaderLabels({QStringLiteral("Taxon"), QStringLiteral("Photos")});
    auto *aves = new QTreeWidgetItem(tree, {QStringLiteral("Aves"), QStringLiteral("412")});
    new QTreeWidgetItem(aves, {QStringLiteral("Passeriformes"), QStringLiteral("230")});
    new QTreeWidgetItem(aves, {QStringLiteral("Accipitriformes"), QStringLiteral("31")});
    new QTreeWidgetItem(tree, {QStringLiteral("Mammalia"), QStringLiteral("38")});
    tree->expandAll();
    tree->setCurrentItem(aves);
    tabs->addTab(tree, QStringLiteral("Library"));
    tabs->addTab(new QListWidget, QStringLiteral("Review"));
    outer->addWidget(tabs, 1);

    auto *group = new QGroupBox(QStringLiteral("Coverage"));
    auto *groupLayout = new QVBoxLayout(group);
    auto *progress = new QProgressBar;
    progress->setValue(62);
    groupLayout->addWidget(progress);
    auto *muted = new QLabel(QStringLiteral("Muted note"));
    muted->setStyleSheet(QStringLiteral("color: %1;").arg(currentThemeColors().textMuted.name()));
    groupLayout->addWidget(muted);
    outer->addWidget(group);
    return root;
}

} // namespace

class TestThemeManager : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // System mode decides by this, not the machine running the tests.
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
        g_previous = qInstallMessageHandler(collect);
    }

    void cleanupTestCase() { qInstallMessageHandler(g_previous); }

    // Every token in every look is filled; every part is found.
    void styleSheetIsComplete()
    {
        for (const ThemeVariant v : {ThemeVariant::Light, ThemeVariant::Dark}) {
            for (const Density d : {Density::Comfortable, Density::Compact}) {
                AppearancePrefs p;
                p.density = d;
                QStringList unknown;
                const QString qss = ThemeManager::buildStyleSheet(theme::resolveTokens(v, p), &unknown);
                QVERIFY2(unknown.isEmpty(), qPrintable(unknown.join(", ")));
                QVERIFY(!qss.contains(QStringLiteral("@include")));
                QVERIFY(qss.contains(QStringLiteral("QPushButton")));        // base.qss
                QVERIFY(qss.contains(QStringLiteral("QHeaderView::section"))); // views.qss
                QVERIFY(qss.contains(QStringLiteral("QGroupBox")));          // dialogs.qss
                QVERIFY(qss.contains(QStringLiteral("treeFilterBanner")));
                QVERIFY(!qss.contains(QStringLiteral("2F6FED"), Qt::CaseInsensitive)); // the old blue
            }
        }
    }

    // Qt parses it: no "Could not parse" when widgets are styled with it.
    void qtParsesIt()
    {
        g_messages.clear();
        for (const ThemeMode mode : {ThemeMode::Light, ThemeMode::Dark}) {
            AppearancePrefs p = prefsFor(mode, AccentPreset::Ochre);
            p.density = Density::Compact;
            ThemeManager::instance().apply(*qApp, p);
            QWidget *w = makeGallery();
            w->show();
            QCoreApplication::processEvents();
            w->grab();
            delete w;
        }
        for (const QString &m : std::as_const(g_messages))
            QVERIFY2(!m.contains(QStringLiteral("parse"), Qt::CaseInsensitive)
                         && !m.contains(QStringLiteral("unknown style sheet"), Qt::CaseInsensitive),
                     qPrintable(m));
    }

    void swapsLiveAndSaysSoOnce()
    {
        ThemeManager &tm = ThemeManager::instance();
        tm.apply(*qApp, prefsFor(ThemeMode::Light));
        QSignalSpy spy(&tm, &ThemeManager::themeChanged);

        tm.apply(*qApp, prefsFor(ThemeMode::Light));   // the same again: quiet
        QCOMPARE(spy.count(), 0);

        tm.apply(*qApp, prefsFor(ThemeMode::Dark));
        QCOMPARE(spy.count(), 1);
        QVERIFY(tm.isDark());
        QCOMPARE(qApp->palette().color(QPalette::Window), tm.colors().canvas);
        QVERIFY(qApp->styleSheet().contains(tm.colors().canvas.name(), Qt::CaseInsensitive));

        AppearancePrefs plum = prefsFor(ThemeMode::Dark, AccentPreset::Plum);
        tm.apply(*qApp, plum);
        QCOMPARE(spy.count(), 2);
        QCOMPARE(tm.colors().accent, theme::presetAccent(AccentPreset::Plum, ThemeVariant::Dark));

        // Text size: the app font scales from where it started, not cumulatively.
        const double base = qApp->font().pointSizeF();
        plum.fontScale = 1.25;
        tm.apply(*qApp, plum);
        tm.apply(*qApp, plum);
        QCOMPARE(spy.count(), 3);
        if (base > 0)
            QVERIFY(qAbs(qApp->font().pointSizeF() - base * 1.25) < 0.01);
        plum.fontScale = 1.0;
        tm.apply(*qApp, plum);
        if (base > 0)
            QVERIFY(qAbs(qApp->font().pointSizeF() - base) < 0.01);
    }

    // The older functions the rest of PhotoLife calls follow the manager.
    void olderFunctionsForward()
    {
        ThemeManager &tm = ThemeManager::instance();
        tm.apply(*qApp, prefsFor(ThemeMode::Dark, AccentPreset::Teal));
        QCOMPARE(currentThemeVariant(), ThemeVariant::Dark);
        QCOMPARE(themeColors(ThemeVariant::Dark).primaryAccent,
                 theme::presetAccent(AccentPreset::Teal, ThemeVariant::Dark));
        QCOMPARE(currentThemeColors().canvas, tm.colors().canvas);

        applyTheme(*qApp, ThemeVariant::Light);
        QCOMPARE(currentThemeVariant(), ThemeVariant::Light);
        QCOMPARE(tm.prefs().themeMode, ThemeMode::Light);
        QCOMPARE(tm.prefs().accent, AccentPreset::Teal);   // the rest kept
    }

    void systemModeResolves()
    {
        ThemeManager &tm = ThemeManager::instance();
        qputenv("PHOTOLIFE_SYSTEM_THEME", "dark");
        tm.apply(*qApp, prefsFor(ThemeMode::System));
        QVERIFY(tm.isDark());
        QCOMPARE(tm.prefs().themeMode, ThemeMode::System);

        QSignalSpy spy(&tm, &ThemeManager::themeChanged);
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
        tm.reapply(*qApp);   // the system changed its mind
        QCOMPARE(spy.count(), 1);
        QVERIFY(!tm.isDark());

        qunsetenv("PHOTOLIFE_SYSTEM_THEME");
        const ThemeVariant v = tm.systemVariant();   // whatever this machine says, without hanging
        QVERIFY(v == ThemeVariant::Light || v == ThemeVariant::Dark);
        qputenv("PHOTOLIFE_SYSTEM_THEME", "light");
    }

    void customAccentAdjustedIsReported()
    {
        ThemeManager &tm = ThemeManager::instance();
        AppearancePrefs p = prefsFor(ThemeMode::Light, AccentPreset::Custom);
        p.customAccentHex = QStringLiteral("#FFFF00");
        tm.apply(*qApp, p);
        QVERIFY(tm.accentAdjusted());
        QVERIFY(theme::contrastRatio(tm.colors().accent, tm.colors().surface) >= 4.5);
        p.customAccentHex = QStringLiteral("#2E6B4F");
        tm.apply(*qApp, p);
        QVERIFY(!tm.accentAdjusted());
    }

    // SHOT_OUT=<dir>: a picture of each look.
    void gallery_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<int>("accent");
        QTest::addColumn<QString>("hex");
        QTest::addColumn<int>("density");
        QTest::addColumn<double>("scale");
        QTest::newRow("light") << int(ThemeMode::Light) << int(AccentPreset::Forest) << QString()
                               << int(Density::Comfortable) << 1.0;
        QTest::newRow("dark") << int(ThemeMode::Dark) << int(AccentPreset::Forest) << QString()
                              << int(Density::Comfortable) << 1.0;
        QTest::newRow("dark-ochre-compact-125") << int(ThemeMode::Dark) << int(AccentPreset::Ochre) << QString()
                                                << int(Density::Compact) << 1.25;
        QTest::newRow("light-ochre-compact-125") << int(ThemeMode::Light) << int(AccentPreset::Ochre) << QString()
                                                 << int(Density::Compact) << 1.25;
        QTest::newRow("light-custom-ffff00") << int(ThemeMode::Light) << int(AccentPreset::Custom)
                                             << QStringLiteral("#FFFF00") << int(Density::Comfortable) << 1.0;
        QTest::newRow("dark-plum") << int(ThemeMode::Dark) << int(AccentPreset::Plum) << QString()
                                   << int(Density::Comfortable) << 1.0;
    }

    void gallery()
    {
        const QString out = qEnvironmentVariable("SHOT_OUT");
        if (out.isEmpty())
            QSKIP("SHOT_OUT not set");
        QFETCH(int, mode);
        QFETCH(int, accent);
        QFETCH(QString, hex);
        QFETCH(int, density);
        QFETCH(double, scale);
        AppearancePrefs p;
        p.themeMode = ThemeMode(mode);
        p.accent = AccentPreset(accent);
        p.customAccentHex = hex;
        p.density = Density(density);
        p.fontScale = scale;
        ThemeManager::instance().apply(*qApp, p);

        QWidget *w = makeGallery();
        w->show();
        QCoreApplication::processEvents();
        if (auto *focused = w->findChild<QLineEdit *>(QStringLiteral("focusedEdit"))) {
            w->activateWindow();
            focused->setFocus(Qt::TabFocusReason);
        }
        QCoreApplication::processEvents();
        QDir().mkpath(out);
        QVERIFY(w->grab().save(out + QLatin1Char('/') + QString::fromLatin1(QTest::currentDataTag()) + ".png"));
        delete w;
    }
};

QTEST_MAIN(TestThemeManager)
#include "tst_thememanager.moc"
