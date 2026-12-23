#include "appearance.h"
#include "framemonitor.h"
#include "operatorharness.h"

#include "lumen/core/scripture/biblestore.h"

#include <QDir>
#include <QQmlEngine>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStyleHints>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTest>
#include <algorithm>
#include <functional>
#include <cmath>

using namespace lumen;
using lumen::test::OperatorHarness;

// Liquid glass Phase 1 (docs/plans/appearance-liquid-glass.md): System,
// Light or Dark (Plan ▾ → Appearance), remembered in "ui/appearance";
// switching repaints the main window and the scripture window at once; and
// every text colour reads on its background (WCAG AA, 4.5:1) in both modes.
//
// LUMEN_SCREENSHOT_DIR: saves the main window and the scripture window in
// each mode (main-dark.png, main-light.png, scripture-dark.png,
// scripture-light.png).
//
// Phase 3 finished and Phase 4 (glass-finish), without a GPU: the slow-frames
// fallback (FrameMonitor fed by hand), reduce motion and high contrast
// (remembered, following the computer, overridden), motion off with reduce
// motion and never on live actions, the focus ring with Tab (and Space still
// Next slide), text contrast on capsules and popovers, the Live/Next/problem
// colours told apart, and high contrast's solid surfaces and stronger borders.
namespace {

double channel(double c)
{
    return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double luminance(const QColor &c)
{
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

// A see-through colour as it shows over an opaque one.
QColor over(const QColor &top, const QColor &under)
{
    const double a = top.alphaF();
    return QColor::fromRgbF(top.redF() * a + under.redF() * (1 - a), top.greenF() * a + under.greenF() * (1 - a),
                            top.blueF() * a + under.blueF() * (1 - a));
}

double contrast(const QColor &a, const QColor &b)
{
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// How far apart two colours' hues are (0..180 degrees).
double hueDistance(const QColor &a, const QColor &b)
{
    const double d = std::abs(a.hsvHueF() - b.hsvHueF()) * 360.0;
    return std::min(d, 360.0 - d);
}

QColor colour(QObject *theme, const char *token)
{
    const QVariant v = theme->property(token);
    if (!v.isValid())
        qFatal("Theme has no token %s", token);
    return v.value<QColor>();
}

} // namespace

class TestAppearance : public QObject
{
    Q_OBJECT

    std::unique_ptr<core::scripture::BibleStore> m_bibles;

    static QObject *themeOf(QQmlEngine &engine)
    {
        return engine.singletonInstance<QObject *>(QStringLiteral("Lumen.Ui"), QStringLiteral("Theme"));
    }

    // Every visible rectangle and word in a window drawn in a colour that
    // only the Dark palette has: something that did not follow Light.
    static void collectDark(QQuickItem *item, const QSet<QRgb> &darkOnly, bool onSlide, QStringList *out)
    {
        if (!item || !item->isVisible() || item->opacity() == 0)
            return;
        const QString kind = QString::fromLatin1(item->metaObject()->className());
        if (item->inherits("QQuickRectangle")) {
            const QColor fill = item->property("color").value<QColor>();
            if (fill.alpha() == 255 && fill.rgb() == qRgb(0, 0, 0))
                onSlide = true; // a slide picture: its own colours
            if (fill.alpha() > 0 && darkOnly.contains(fill.rgba()))
                out->append(QStringLiteral("%1 '%2' fill %3").arg(kind, item->objectName(), fill.name(QColor::HexArgb)));
            const QObject *border = item->property("border").value<QObject *>();
            const QColor stroke = border ? border->property("color").value<QColor>() : QColor();
            if (border && border->property("width").toReal() > 0 && stroke.alpha() > 0 && darkOnly.contains(stroke.rgba()))
                out->append(QStringLiteral("%1 '%2' border %3").arg(kind, item->objectName(), stroke.name(QColor::HexArgb)));
        } else if (item->inherits("QQuickText")) {
            const QColor words = item->property("color").value<QColor>();
            if (!onSlide && !item->property("text").toString().isEmpty() && darkOnly.contains(words.rgba()))
                out->append(QStringLiteral("text '%1' %2").arg(item->property("text").toString().left(30),
                                                               words.name(QColor::HexArgb)));
        }
        for (QQuickItem *child : item->childItems())
            collectDark(child, darkOnly, onSlide, out);
    }

    static QSet<QRgb> darkOnlyColours(QObject *theme)
    {
        const QVariantMap dark = theme->property("darkPalette").toMap();
        const QVariantMap light = theme->property("lightPalette").toMap();
        QSet<QRgb> lightSet;
        for (const QVariant &v : light)
            lightSet.insert(QColor(v.toString()).rgba());
        QSet<QRgb> out;
        for (auto it = dark.cbegin(); it != dark.cend(); ++it) {
            // Feedback veils and scrims only show while pointed at or open.
            if (it.key().contains(QLatin1String("Veil")) || it.key().startsWith(QLatin1String("scrim")))
                continue;
            const QRgb c = QColor(it.value().toString()).rgba();
            if (!lightSet.contains(c))
                out.insert(c);
        }
        return out;
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_appearance"));
        QSettings().remove(QLatin1String(app::Appearance::settingsKey));
        QSettings().remove(QLatin1String(app::Appearance::glassKey));
        qputenv("LUMEN_REDUCE_TRANSPARENCY", "0"); // whatever this computer is set to
        auto store = core::scripture::BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY2(store.ok(), store.ok() ? "" : qPrintable(store.error().message));
        m_bibles = std::move(store).value();
    }

    void choiceIsRemembered()
    {
        QSettings().remove(QLatin1String(app::Appearance::settingsKey));
        app::Appearance first;
        QCOMPARE(first.mode(), QStringLiteral("system")); // the default
        QSignalSpy changed(&first, &app::Appearance::modeChanged);
        first.setMode(QStringLiteral("light"));
        QCOMPARE(changed.count(), 1);
        first.setMode(QStringLiteral("sepia")); // not a mode: ignored
        QCOMPARE(first.mode(), QStringLiteral("light"));
        QCOMPARE(QSettings().value(QLatin1String(app::Appearance::settingsKey)).toString(), QStringLiteral("light"));
        app::Appearance next; // as at the next start
        QCOMPARE(next.mode(), QStringLiteral("light"));
        QSettings().setValue(QLatin1String(app::Appearance::settingsKey), QStringLiteral("nonsense"));
        QCOMPARE(app::Appearance().mode(), QStringLiteral("system"));
        QSettings().remove(QLatin1String(app::Appearance::settingsKey));
    }

    void modesResolve()
    {
        QQmlEngine engine;
        QObject *theme = themeOf(engine);
        QVERIFY(theme);
        QCOMPARE(theme->property("mode").toString(), QStringLiteral("system"));
        theme->setProperty("mode", QStringLiteral("light"));
        QCOMPARE(theme->property("dark").toBool(), false);
        QCOMPARE(colour(theme, "window"), QColor(0xF3, 0xF0, 0xEA));
        theme->setProperty("mode", QStringLiteral("dark"));
        QCOMPARE(theme->property("dark").toBool(), true);
        QCOMPARE(colour(theme, "window"), QColor(0x0F, 0x11, 0x15)); // Dark is today's look
        QCOMPARE(colour(theme, "accent"), QColor(0x39, 0xFF, 0x88)); // neon green
        QCOMPARE(colour(theme, "live"), QColor(0x39, 0xFF, 0x88));   // Live is the neon green too (2026-12-23)
        // System: the computer's setting; Dark when it is not known.
        theme->setProperty("mode", QStringLiteral("system"));
        const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
        QCOMPARE(theme->property("dark").toBool(), scheme != Qt::ColorScheme::Light);
        // Slides do not follow the appearance.
        for (const char *mode : {"light", "dark"}) {
            theme->setProperty("mode", QString::fromLatin1(mode));
            QCOMPARE(colour(theme, "slideBackground"), QColor(Qt::black));
            QCOMPARE(colour(theme, "slideText"), QColor(Qt::white));
        }
    }

    // The computer switching between light and dark is followed at once (where
    // the platform lets a program ask for a scheme: Qt 6.8+, not offscreen).
    void systemIsFollowed()
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        QQmlEngine engine;
        QObject *theme = themeOf(engine);
        theme->setProperty("mode", QStringLiteral("system"));
        QStyleHints *hints = QGuiApplication::styleHints();
        hints->setColorScheme(Qt::ColorScheme::Light);
        if (hints->colorScheme() != Qt::ColorScheme::Light) {
            hints->unsetColorScheme();
            QSKIP("this platform does not let a program choose light or dark");
        }
        QTRY_COMPARE(theme->property("dark").toBool(), false);
        hints->setColorScheme(Qt::ColorScheme::Dark);
        QTRY_COMPARE(theme->property("dark").toBool(), true);
        hints->unsetColorScheme();
#else
        QSKIP("needs Qt 6.8");
#endif
    }

    // WCAG AA (4.5:1) for every text token on each background it is used on,
    // in both modes; words on the accent, live and blue fills included.
    void textContrast_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("dark") << QStringLiteral("dark");
        QTest::newRow("light") << QStringLiteral("light");
    }
    void textContrast()
    {
        QFETCH(QString, mode);
        QQmlEngine engine;
        QObject *theme = themeOf(engine);
        theme->setProperty("mode", mode);
        struct Pair
        {
            const char *text;
            QList<const char *> on;
        };
        const QList<Pair> pairs{
            {"text", {"window", "panel", "raised", "sunken", "selected", "rowSelected"}},
            {"textMuted", {"window", "panel", "raised", "sunken", "selected", "rowSelected"}},
            {"link", {"window", "panel", "raised"}},
            {"accentText", {"window", "panel", "raised", "selected", "sunken"}},
            {"liveText", {"window", "panel", "raised"}},
            {"nextText", {"window", "panel", "raised"}},
            {"chosenText", {"rowSelected", "panel", "raised"}},
            {"textOnAccent", {"accent"}},
            {"textOnLive", {"live"}},
            {"textOnNext", {"next"}},
            {"warnText", {"warnBackground"}},
            {"warnHint", {"warnBackground"}},
            {"textOnBanner", {"problemBanner", "remoteBanner", "remoteProblemBanner"}},
            {"textOnBlackButton", {"blackButton"}},
            {"hintOnBlackButton", {"blackButton"}},
            {"slideCaption", {"slideBackground"}},
            {"textOnSlideButton", {"slideButton"}},
        };
        const QColor window = colour(theme, "window");
        const QColor slide = colour(theme, "slideBackground");
        QStringList failures;
        for (const Pair &pair : pairs) {
            for (const char *bgName : pair.on) {
                // See-through backgrounds as they show: banners and the pencil
                // over a slide, the rest over the window.
                const bool overSlide = QByteArray(bgName).contains("Banner") || QByteArray(bgName) == "slideButton";
                const QColor bg = over(colour(theme, bgName), overSlide ? slide : window);
                const QColor fg = over(colour(theme, pair.text), bg);
                const double ratio = contrast(fg, bg);
                if (ratio < 4.5)
                    failures << QStringLiteral("%1 %2 on %3 %4: %5:1")
                                    .arg(QLatin1String(pair.text), fg.name(), QLatin1String(bgName), bg.name())
                                    .arg(ratio, 0, 'f', 2);
            }
        }
        QVERIFY2(failures.isEmpty(), qPrintable(failures.join(u'\n')));
    }

    // Glass (Phase 3): off by default, remembered in "ui/glass".
    void glassChoiceIsRemembered()
    {
        QSettings().remove(QLatin1String(app::Appearance::glassKey));
        app::Appearance first;
        QCOMPARE(first.glass(), false); // off until the operator turns it on
        QSignalSpy changed(&first, &app::Appearance::glassChanged);
        first.setGlass(true);
        first.setGlass(true);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(QSettings().value(QLatin1String(app::Appearance::glassKey)).toBool(), true);
        QCOMPARE(app::Appearance().glass(), true); // as at the next start
        first.setGlass(false);
        QCOMPARE(app::Appearance().glass(), false);
        QSettings().remove(QLatin1String(app::Appearance::glassKey));
    }

    // Glass is drawn only when it can be: the software renderer (these tests
    // run with it) and the computer's "reduce transparency" turn it off, and
    // the switch keeps the wish and says why.
    void glassFallsBack()
    {
        // The computer's preference, as Lumen reads it (overridable).
        qputenv("LUMEN_REDUCE_TRANSPARENCY", "1");
        QVERIFY(app::Appearance::systemReducesTransparency());
        QVERIFY(app::Appearance().reduceTransparency());
        qputenv("LUMEN_REDUCE_TRANSPARENCY", "0");
        QVERIFY(!app::Appearance::systemReducesTransparency());

        // In Theme: each reason on its own.
        {
            QQmlEngine engine;
            QObject *theme = themeOf(engine);
            QCOMPARE(theme->property("glass").toBool(), false);
            theme->setProperty("glassWanted", true);
            QCOMPARE(theme->property("glass").toBool(), true);
            QCOMPARE(theme->property("glassOffReason").toString(), QString());
            theme->setProperty("reduceTransparency", true);
            QCOMPARE(theme->property("glass").toBool(), false);
            QCOMPARE(theme->property("glassOffReason").toString(), QStringLiteral("transparency"));
            theme->setProperty("reduceTransparency", false);
            theme->setProperty("softwareRenderer", true);
            QCOMPARE(theme->property("glass").toBool(), false);
            QCOMPARE(theme->property("glassOffReason").toString(), QStringLiteral("renderer"));
            // Opaque panels again.
            QCOMPARE(theme->property("panelFill").value<QColor>(), theme->property("panel").value<QColor>());
        }

        // The real window with the software renderer, glass switched on.
        QVERIFY2(qEnvironmentVariable("QT_QUICK_BACKEND") == QLatin1String("software"),
                 "run with QT_QUICK_BACKEND=software");
        QSettings().setValue(QLatin1String(app::Appearance::glassKey), true);
        app::Appearance appearance;
        QVERIFY(appearance.softwareRenderer());
        QVERIFY(appearance.glass());
        OperatorHarness ui;
        ui.bibles = m_bibles.get();
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QObject *theme = themeOf(*ui.engine);
        QCOMPARE(theme->property("glassWanted").toBool(), true);
        QCOMPARE(theme->property("glass").toBool(), false);
        QCOMPARE(theme->property("glassOffReason").toString(), QStringLiteral("renderer"));
        QVERIFY(!ui.item(QStringLiteral("glassBackdrop")));
        QVERIFY(!ui.item(QStringLiteral("glassPanel")));
        QCOMPARE(ui.item(QStringLiteral("servicePlan"))->property("color").value<QColor>(), colour(theme, "panel"));

        // The switch says why, and still turns the wish off and on.
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("planAppearance")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("planAppearance")), "triggered"));
        QTRY_VERIFY(ui.item(QStringLiteral("appearance-glass")));
        QQuickItem *entry = ui.item(QStringLiteral("appearance-glass"));
        QVERIFY(entry->isVisible());
        QCOMPARE(entry->property("text").toString(), QStringLiteral("✓ Glass"));
        QCOMPARE(entry->property("detail").toString(), QStringLiteral("Off: basic graphics"));
        appearance.setReduceTransparency(true); // the renderer is still the reason given first
        QCOMPARE(entry->property("detail").toString(), QStringLiteral("Off: basic graphics"));
        appearance.setReduceTransparency(false);
        QVERIFY(QMetaObject::invokeMethod(entry, "triggered"));
        QCOMPARE(appearance.glass(), false);
        QCOMPARE(QSettings().value(QLatin1String(app::Appearance::glassKey)).toBool(), false);
        QCOMPARE(theme->property("glassOffReason").toString(), QString());
        QSettings().remove(QLatin1String(app::Appearance::glassKey));
    }

    // Words on glass read as well as on the solid panels (WCAG AA, 4.5:1),
    // in Dark glass and Light glass: each glass tint (panels, toolbar) is
    // taken over the backdrop's lightest and darkest points (each gradient
    // stop, and each glow at full strength over each stop: the blur only
    // softens a glow), and every text token drawn straight on a panel must
    // pass on the result.
    void glassTextContrast_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("dark glass") << QStringLiteral("dark");
        QTest::newRow("light glass") << QStringLiteral("light");
    }
    void glassTextContrast()
    {
        QFETCH(QString, mode);
        QQmlEngine engine;
        QObject *theme = themeOf(engine);
        theme->setProperty("mode", mode);
        QList<QColor> backdrop;
        for (const char *stop : {"backdropTop", "backdropBottom"}) {
            const QColor base = colour(theme, stop);
            backdrop << base;
            for (const char *glow : {"backdropGlowA", "backdropGlowB", "backdropGlowC"})
                backdrop << over(colour(theme, glow), base);
        }
        const auto byLuminance = [](const QColor &a, const QColor &b) { return luminance(a) < luminance(b); };
        const QColor darkest = *std::min_element(backdrop.cbegin(), backdrop.cend(), byLuminance);
        const QColor lightest = *std::max_element(backdrop.cbegin(), backdrop.cend(), byLuminance);
        // Glass must look like glass: the tint lets the backdrop through.
        for (const char *tint : {"glassTint", "glassBarTint"}) {
            QVERIFY(colour(theme, tint).alpha() < 255);
            QVERIFY(colour(theme, tint).alpha() > 0);
        }
        const QList<const char *> words{"text", "textMuted", "link", "liveText", "nextText"};
        QStringList failures;
        for (const char *tint : {"glassTint", "glassBarTint"}) {
            for (const QColor &under : {darkest, lightest}) {
                const QColor bg = over(colour(theme, tint), under);
                for (const char *text : words) {
                    const QColor fg = colour(theme, text);
                    const double ratio = contrast(fg, bg);
                    if (ratio < 4.5)
                        failures << QStringLiteral("%1 %2 on %3 over %4 (%5): %6:1")
                                        .arg(QLatin1String(text), fg.name(), QLatin1String(tint), under.name(), bg.name())
                                        .arg(ratio, 0, 'f', 2);
                }
            }
        }
        QVERIFY2(failures.isEmpty(), qPrintable(failures.join(u'\n')));
    }


    // ---- Phase 3: frames get slow ----

    // The monitor, fed by hand (a slow frame source): smooth frames or a
    // few slow ones change nothing; three seconds of slow frames turn it on
    // once, and nothing turns it off again (fast frames, disarming and
    // arming). Idle windows (a frame now and then) are never judged.
    void slowFramesFallback()
    {
        app::FrameMonitor monitor;
        monitor.setRefreshRate(60);
        QCOMPARE(monitor.limitMs(), 25.0);
        QSignalSpy changed(&monitor, &app::FrameMonitor::slowChanged);
        qint64 now = 0;
        const auto feed = [&](double ms, int forMs) {
            const qint64 end = now + forMs;
            while (now < end) {
                now += qint64(std::max(1.0, ms));
                monitor.recordFrame(ms, now);
            }
        };
        // Not armed (glass not drawn): ignored.
        feed(40, 5000);
        QVERIFY(!monitor.slow());
        monitor.setArmed(true);
        feed(16.7, 5000);
        QVERIFY(!monitor.slow());
        // A short burst (opening a window, a shader compiled) is not enough.
        feed(80, 600);
        feed(16.7, 3000);
        QVERIFY(!monitor.slow());
        // Idle: one slow frame a second, for a long time.
        for (int i = 0; i < 20; ++i) {
            now += 1000;
            monitor.recordFrame(60, now);
        }
        QVERIFY(!monitor.slow());
        // Slow for three seconds: on.
        feed(32, 3500);
        QVERIFY(monitor.slow());
        QCOMPARE(changed.count(), 1);
        QVERIFY(monitor.lastMedian() > 25);
        // Never back.
        feed(10, 5000);
        monitor.setArmed(false);
        monitor.setArmed(true);
        feed(10, 5000);
        QVERIFY(monitor.slow());
        QCOMPARE(changed.count(), 1);

        // A 30 Hz screen is not slow at its own pace.
        app::FrameMonitor tv;
        tv.setRefreshRate(30);
        QCOMPARE(tv.limitMs(), 50.0);
        tv.setArmed(true);
        now = 0;
        while (now < 6000) {
            now += 33;
            tv.recordFrame(33.3, now);
        }
        QVERIFY(!tv.slow());

        // Through Appearance and Theme: glass drawn arms the monitor; slow
        // frames turn glass off with its reason.
        app::Appearance appearance;
        QVERIFY(!appearance.slowFrames());
        QVERIFY(!appearance.frameMonitor()->armed());
        appearance.setGlassDrawn(true);
        QVERIFY(appearance.frameMonitor()->armed());
        QSignalSpy slowSpy(&appearance, &app::Appearance::slowFramesChanged);
        now = 0;
        while (now < 5000) {
            now += 40;
            appearance.frameMonitor()->recordFrame(40, now);
        }
        QVERIFY(appearance.slowFrames());
        QCOMPARE(slowSpy.count(), 1);
        QQmlEngine engine;
        QObject *theme = themeOf(engine);
        theme->setProperty("glassWanted", true);
        QVERIFY(theme->property("glass").toBool());
        theme->setProperty("slowFrames", true);
        QCOMPARE(theme->property("glass").toBool(), false);
        QCOMPARE(theme->property("glassOffReason").toString(), QStringLiteral("slow"));
    }

    // ---- Phase 4: reduce motion and high contrast ----

    // Each follows the computer by default (LUMEN_REDUCE_MOTION and
    // LUMEN_HIGH_CONTRAST stand in for it here), can be set on or off, and
    // is remembered.
    void motionAndContrastChoices()
    {
        QSettings().remove(QLatin1String(app::Appearance::reduceMotionKey));
        QSettings().remove(QLatin1String(app::Appearance::highContrastKey));
        qputenv("LUMEN_REDUCE_MOTION", "1");
        qputenv("LUMEN_HIGH_CONTRAST", "1");
        QVERIFY(app::Appearance::systemReducesMotion());
        QVERIFY(app::Appearance::systemAsksHighContrast());
        {
            app::Appearance a;
            QCOMPARE(a.reduceMotionChoice(), QStringLiteral("system"));
            QCOMPARE(a.highContrastChoice(), QStringLiteral("system"));
            QVERIFY(a.reduceMotion());
            QVERIFY(a.highContrast());
            QSignalSpy motion(&a, &app::Appearance::reduceMotionChanged);
            a.setReduceMotionChoice(QStringLiteral("off"));
            a.setReduceMotionChoice(QStringLiteral("off"));
            a.setReduceMotionChoice(QStringLiteral("sideways")); // ignored
            QCOMPARE(motion.count(), 1);
            QVERIFY(!a.reduceMotion());
            a.setHighContrastChoice(QStringLiteral("off"));
            QVERIFY(!a.highContrast());
        }
        qputenv("LUMEN_REDUCE_MOTION", "0");
        qputenv("LUMEN_HIGH_CONTRAST", "0");
        {
            app::Appearance a; // as at the next start
            QCOMPARE(a.reduceMotionChoice(), QStringLiteral("off"));
            QCOMPARE(a.highContrastChoice(), QStringLiteral("off"));
            a.setReduceMotionChoice(QStringLiteral("on"));
            a.setHighContrastChoice(QStringLiteral("on"));
            QVERIFY(a.reduceMotion());
            QVERIFY(a.highContrast());
            a.setReduceMotionChoice(QStringLiteral("system"));
            a.setHighContrastChoice(QStringLiteral("system"));
            QVERIFY(!a.reduceMotion());
            QVERIFY(!a.highContrast());
            // The computer's setting changing while Lumen runs.
            QSignalSpy contrast(&a, &app::Appearance::highContrastChanged);
            a.setSystemHighContrast(true);
            QVERIFY(a.highContrast());
            QCOMPARE(contrast.count(), 1);
            a.setSystemReduceMotion(true);
            QVERIFY(a.reduceMotion());
        }
        QCOMPARE(QSettings().value(QLatin1String(app::Appearance::reduceMotionKey)).toString(), QStringLiteral("system"));
        QSettings().remove(QLatin1String(app::Appearance::reduceMotionKey));
        QSettings().remove(QLatin1String(app::Appearance::highContrastKey));
    }

    // Motion (Motion.qml): 150-250 ms with motion, every duration 0 with
    // reduce motion; buttons press to 97% and popovers grow from their
    // control, both instant with reduce motion and while a window opens;
    // Previous and Next never animate. Through the Appearance menu.
    void motionFollowsReduceMotion()
    {
        QSettings().remove(QLatin1String(app::Appearance::reduceMotionKey));
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("dark"));
        OperatorHarness ui;
        ui.bibles = m_bibles.get();
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->selectItem(2);
        ui.controller->goLive(2);
        QObject *motion = ui.engine->singletonInstance<QObject *>(QStringLiteral("Lumen.Ui"), QStringLiteral("Motion"));
        QVERIFY(motion);
        QTRY_VERIFY(motion->property("enabled").toBool()); // after the window has opened
        QCOMPARE(motion->property("fast").toInt(), 150);
        QCOMPARE(motion->property("normal").toInt(), 200);
        QCOMPARE(motion->property("slow").toInt(), 250);
        ui.settle();

        const auto pressScale = [&](const char *name) {
            QQuickItem *button = ui.item(QString::fromLatin1(name));
            const QPoint centre = button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint();
            QTest::mousePress(ui.window, Qt::LeftButton, {}, centre);
            QTest::qWait(250);
            const qreal scale = button->scale();
            QTest::mouseRelease(ui.window, Qt::LeftButton, {}, centre);
            QTest::qWait(250);
            return scale;
        };
        // Motion on: a button presses to 97%; Previous/Next stay put.
        QVERIFY(std::abs(pressScale("propsButton") - 0.97) < 0.005);
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        QTest::qWait(100);
        QCOMPARE(pressScale("nextSlide"), 1.0);
        QCOMPARE(pressScale("previousSlide"), 1.0);
        // A popover grows from its control.
        QVERIFY(ui.click(QStringLiteral("timersButton")));
        QQuickItem *popover = nullptr;
        QTRY_VERIFY((popover = ui.item(QStringLiteral("timersPopover"))->property("item").value<QQuickItem *>()));
        QVERIFY(popover->scale() < 1.0 || popover->opacity() < 1.0);
        QCOMPARE(int(popover->transformOrigin()), int(QQuickItem::TopRight));
        QTRY_COMPARE(popover->scale(), 1.0);
        QTRY_COMPARE(popover->opacity(), 1.0);
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        // While a window opens: nothing moves.
        QVERIFY(QMetaObject::invokeMethod(motion, "windowOpened"));
        QVERIFY(!motion->property("enabled").toBool());
        QCOMPARE(motion->property("normal").toInt(), 0);
        QVERIFY(ui.click(QStringLiteral("timersButton")));
        QTRY_VERIFY((popover = ui.item(QStringLiteral("timersPopover"))->property("item").value<QQuickItem *>()));
        QCOMPARE(popover->scale(), 1.0);
        QCOMPARE(popover->opacity(), 1.0);
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        QTRY_VERIFY(motion->property("enabled").toBool());

        // Reduce motion, from Plan ▾ → Appearance → Reduce motion → On.
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("planAppearance")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("planAppearance")), "triggered"));
        QTRY_VERIFY(ui.item(QStringLiteral("appearance-motion")));
        QCOMPARE(ui.item(QStringLiteral("appearance-motion"))->property("detail").toString(),
                 QStringLiteral("As the computer: off"));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("appearance-motion")), "triggered"));
        QTRY_VERIFY(ui.item(QStringLiteral("motion-on")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("motion-on")), "triggered"));
        QCOMPARE(appearance.reduceMotionChoice(), QStringLiteral("on"));
        QVERIFY(motion->property("reduce").toBool());
        for (const char *duration : {"fast", "normal", "slow"})
            QCOMPARE(motion->property(duration).toInt(), 0);
        QCOMPARE(pressScale("propsButton"), 1.0);
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        QVERIFY(ui.click(QStringLiteral("timersButton")));
        QTRY_VERIFY((popover = ui.item(QStringLiteral("timersPopover"))->property("item").value<QQuickItem *>()));
        QCOMPARE(popover->scale(), 1.0); // there at once
        QCOMPARE(popover->opacity(), 1.0);
        QVERIFY(QMetaObject::invokeMethod(ui.window, "closePopovers"));
        appearance.setReduceMotionChoice(QStringLiteral("system"));
        QVERIFY(!motion->property("reduce").toBool());
        QSettings().remove(QLatin1String(app::Appearance::reduceMotionKey));
    }

    // Going live, Next, Previous and item changes are instant: after the
    // key, nothing in the window is mid-animation (no scale or opacity off
    // its resting value), with motion on.
    void liveActionsNeverAnimate()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("light"));
        OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->selectItem(2);
        ui.controller->goLive(2);
        QObject *motion = ui.engine->singletonInstance<QObject *>(QStringLiteral("Lumen.Ui"), QStringLiteral("Motion"));
        QTRY_VERIFY(motion->property("enabled").toBool());
        ui.settle();
        const auto moving = [&] {
            QStringList out;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
                if (!item->isVisible())
                    return;
                if (item->scale() != 1.0 || (item->opacity() > 0 && item->opacity() < 1.0
                                             && item->opacity() != 0.45 && item->opacity() != 0.4
                                             && item->opacity() != 0.5))
                    out << QStringLiteral("%1 scale %2 opacity %3").arg(QString::fromLatin1(item->metaObject()->className()),
                                                                        QString::number(item->scale()),
                                                                        QString::number(item->opacity()));
                for (QQuickItem *child : item->childItems())
                    walk(child);
            };
            walk(ui.window->contentItem());
            return out;
        };
        const QStringList resting = moving(); // anything drawn see-through on purpose
        for (const int key : {int(Qt::Key_Space), int(Qt::Key_Right), int(Qt::Key_Left), int(Qt::Key_Down),
                              int(Qt::Key_Space)}) {
            ui.key(key);
            QCoreApplication::processEvents();
            QCOMPARE(moving(), resting);
        }
        ui.controller->selectItem(3); // another item
        QCoreApplication::processEvents();
        QCOMPARE(moving(), resting);
    }

    // The keyboard: Tab reaches the toolbar's buttons, each with a visible
    // ring in the focus colour that stands out (3:1) from what is under it;
    // Space from there is still Next slide; Escape takes the keyboard back.
    void focusRingWithTab_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("dark") << QStringLiteral("dark");
        QTest::newRow("light") << QStringLiteral("light");
    }
    void focusRingWithTab()
    {
        QFETCH(QString, mode);
        app::Appearance appearance;
        appearance.setMode(mode);
        OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->selectItem(2);
        ui.controller->goLive(2);
        ui.settle();
        QObject *theme = themeOf(*ui.engine);
        QQuickItem *keyRoot = ui.item(QStringLiteral("keyRoot"));
        QCOMPARE(ui.window->activeFocusItem(), keyRoot);
        QStringList reached;
        QQuickItem *timers = nullptr;
        for (int i = 0; i < 60 && !timers; ++i) {
            QTest::keyClick(ui.window, Qt::Key_Tab);
            QQuickItem *focus = ui.window->activeFocusItem();
            QVERIFY(focus);
            reached << focus->objectName();
            if (focus->objectName() == QLatin1String("timersButton"))
                timers = focus;
        }
        QVERIFY2(timers, qPrintable(reached.join(u',')));
        QVERIFY(reached.contains(QStringLiteral("showMode"))); // Show/Edit first
        const QList<QQuickItem *> rings = timers->findChildren<QQuickItem *>(QStringLiteral("focusRing"));
        QCOMPARE(rings.size(), 1);
        QVERIFY(rings.constFirst()->isVisible());
        const QColor ring = colour(theme, "focusRing");
        QCOMPARE(rings.constFirst()->property("border").value<QObject *>()->property("color").value<QColor>(), ring);
        QVERIFY(contrast(ring, colour(theme, "panel")) >= 3.0);
        QVERIFY(contrast(ring, colour(theme, "window")) >= 3.0);
        // Only the focused one shows a ring.
        QVERIFY(!ui.item(QStringLiteral("propsButton"))->findChildren<QQuickItem *>(QStringLiteral("focusRing"))
                     .constFirst()->isVisible());
        // Space: Next slide, not the focused button.
        const int before = ui.controller->property("liveSlide").toInt();
        QTest::keyClick(ui.window, Qt::Key_Space);
        QCOMPARE(ui.controller->property("liveSlide").toInt(), before + 1);
        QVERIFY(!ui.item(QStringLiteral("timersPopover"))->property("active").toBool());
        // Enter presses it.
        QTest::keyClick(ui.window, Qt::Key_Return);
        QTRY_VERIFY(ui.item(QStringLiteral("timersPopover"))->property("active").toBool());
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.item(QStringLiteral("timersPopover"))->property("active").toBool());
        QTRY_COMPARE(ui.window->activeFocusItem(), keyRoot);
    }

    // Words on the glass capsules and popovers read (WCAG AA, 4.5:1) in
    // Dark glass and Light glass: the toolbar's capsules over the backdrop,
    // the chosen Show/Edit segment, capsules inside a glass panel (tile
    // sizes, Previous), popovers and menus over the backdrop, and the plan's
    // name straight on the backdrop. The focus ring stands out (3:1) on
    // each.
    void capsuleAndPopoverContrast_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("dark glass") << QStringLiteral("dark");
        QTest::newRow("light glass") << QStringLiteral("light");
    }
    void capsuleAndPopoverContrast()
    {
        QFETCH(QString, mode);
        QQmlEngine engine;
        QObject *theme = themeOf(engine);
        theme->setProperty("mode", mode);
        // The backdrop is one flat colour; both stops are checked anyway.
        QStringList failures;
        const QList<const char *> words{"text", "textMuted", "link", "liveText", "nextText"};
        for (const char *stop : {"backdropTop", "backdropBottom"}) {
            const QColor backdrop = colour(theme, stop);
            const QColor capsule = over(colour(theme, "glassCapsuleTint"), backdrop);
            const QColor segment = over(colour(theme, "glassSegmentOn"), capsule);
            const QColor panel = over(colour(theme, "glassTint"), backdrop);
            const QColor innerCapsule = over(colour(theme, "glassCapsuleTint"), panel);
            const QColor popup = over(colour(theme, "glassPopupTint"), backdrop);
            struct Bg
            {
                const char *name;
                QColor colour;
                QList<const char *> words;
            };
            const QList<Bg> backgrounds{
                {"toolbar capsule", capsule, {"text", "textMuted"}},
                {"Show/Edit chosen", segment, {"text"}},
                {"capsule in a panel", innerCapsule, {"text", "textMuted"}},
                {"popover", popup, words},
                // Words straight on the backdrop (the plan's name beside the
                // capsules): only the colour drawn (one flat colour, the top
                // stop).
                {"backdrop", backdrop,
                 QByteArray(stop) == "backdropTop" ? QList<const char *>{"text", "textMuted"} : QList<const char *>{}},
            };
            for (const Bg &bg : backgrounds) {
                for (const char *text : bg.words) {
                    const double ratio = contrast(colour(theme, text), bg.colour);
                    if (ratio < 4.5)
                        failures << QStringLiteral("%1 on %2 (%3, over %4): %5:1")
                                        .arg(QLatin1String(text), QLatin1String(bg.name), bg.colour.name(),
                                             QLatin1String(stop))
                                        .arg(ratio, 0, 'f', 2);
                }
                const double ring = contrast(colour(theme, "focusRing"), bg.colour);
                if (ring < 3.0)
                    failures << QStringLiteral("focus ring on %1: %2:1").arg(QLatin1String(bg.name)).arg(ring, 0, 'f', 2);
            }
            // Glass must still look like glass: capsules clearer than
            // panels, popovers more opaque.
            QVERIFY(colour(theme, "glassCapsuleTint").alpha() < colour(theme, "glassTint").alpha());
            QVERIFY(colour(theme, "glassPopupTint").alpha() > colour(theme, "glassTint").alpha());
            QVERIFY(colour(theme, "glassPopupTint").alpha() < 255);
        }
        QVERIFY2(failures.isEmpty(), qPrintable(failures.join(u'\n')));
    }

    // The accent is neon green and Live is red, in every palette (the glass
    // looks use the same palettes), and the words on each pass WCAG AA.
    void accentIsGreenAndLiveSharesIt_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("high");
        QTest::newRow("dark") << QStringLiteral("dark") << false;
        QTest::newRow("light") << QStringLiteral("light") << false;
        QTest::newRow("dark high contrast") << QStringLiteral("dark") << true;
        QTest::newRow("light high contrast") << QStringLiteral("light") << true;
    }
    void accentIsGreenAndLiveSharesIt()
    {
        QFETCH(QString, mode);
        QFETCH(bool, high);
        QQmlEngine engine;
        QObject *theme = themeOf(engine);
        theme->setProperty("mode", mode);
        theme->setProperty("highContrast", high);
        for (const char *glass : {"off", "on"}) {
            theme->setProperty("glassWanted", QByteArray(glass) == "on");
            for (const char *name : {"accent", "accentText", "textOnAccent", "accentLine"})
                QVERIFY2(colour(theme, name).isValid() && colour(theme, name).alpha() > 0, name);
            // 2026-12-23, the user's choice: Live is the neon green accent
            // too; problems (warnings, errors, Clear All) stay red.
            const QColor accent = colour(theme, "accent"), live = colour(theme, "live");
            QCOMPARE(live, accent);
            QVERIFY2(accent.hslHue() >= 100 && accent.hslHue() <= 160, "accent is green");
            const QColor problem = colour(theme, "warnText");
            QVERIFY2(problem.hslHue() < 20 || problem.hslHue() > 340, "problems stay red");
            QVERIFY2(hueDistance(live, problem) >= 90, qPrintable(QString::number(hueDistance(live, problem))));
            QVERIFY2(contrast(colour(theme, "textOnAccent"), accent) >= 4.5, "textOnAccent on accent");
            QVERIFY2(contrast(colour(theme, "textOnLive"), live) >= 4.5, "textOnLive on live");
            QVERIFY2(contrast(colour(theme, "accentText"), colour(theme, "panel")) >= 4.5, "accentText on panel");
            QVERIFY2(contrast(colour(theme, "liveText"), colour(theme, "panel")) >= 4.5, "liveText on panel");
        }
    }

    // Live (green), Next (blue) and problems (red banners, warnings) cannot
    // be mistaken for each other, nor lost on the panels, in both modes and
    // with high contrast.
    void stateColoursStandApart_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("high");
        QTest::newRow("dark") << QStringLiteral("dark") << false;
        QTest::newRow("light") << QStringLiteral("light") << false;
        QTest::newRow("dark high contrast") << QStringLiteral("dark") << true;
        QTest::newRow("light high contrast") << QStringLiteral("light") << true;
    }
    void stateColoursStandApart()
    {
        QFETCH(QString, mode);
        QFETCH(bool, high);
        QQmlEngine engine;
        QObject *theme = themeOf(engine);
        theme->setProperty("mode", mode);
        theme->setProperty("highContrast", high);
        const QColor live = colour(theme, "live"), next = colour(theme, "next"), ok = colour(theme, "ok");
        // Live is green (the accent) and Next blue: still told apart. OK (✓)
        // shares Live's green since 2026-12-23; problems stay red, far from both.
        QVERIFY2(hueDistance(live, next) >= 60, qPrintable(QString::number(hueDistance(live, next))));
        QVERIFY2(hueDistance(next, ok) >= 60, qPrintable(QString::number(hueDistance(next, ok))));
        const QColor problem = colour(theme, "warnText");
        QVERIFY2(hueDistance(live, problem) >= 90, qPrintable(QString::number(hueDistance(live, problem))));
        // A problem banner is a much darker red than Live, with white words.
        QVERIFY2(contrast(live, colour(theme, "problemBanner")) >= 1.8,
                 qPrintable(QString::number(contrast(live, colour(theme, "problemBanner")))));
        QStringList failures;
        for (const char *state : {"live", "next", "liveText", "nextText", "warnBorder"}) {
            for (const char *surface : {"window", "panel", "raised"}) {
                const double need = QByteArray(state).endsWith("Text") ? 4.5
                                    : QByteArray(state) == "warnBorder" ? 1.3 : 3.0;
                const double ratio = contrast(colour(theme, state), colour(theme, surface));
                if (ratio < need)
                    failures << QStringLiteral("%1 on %2: %3:1").arg(QLatin1String(state), QLatin1String(surface))
                                    .arg(ratio, 0, 'f', 2);
            }
        }
        QVERIFY2(failures.isEmpty(), qPrintable(failures.join(u'\n')));
    }

    // High contrast: every surface opaque, borders that show (3:1, and
    // stronger than without), words at 7:1; glass is not drawn even when
    // switched on, and the menu says why; in the real window the panels are
    // solid with no glass at all.
    void highContrastIsSolid_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("dark") << QStringLiteral("dark");
        QTest::newRow("light") << QStringLiteral("light");
    }
    void highContrastIsSolid()
    {
        QFETCH(QString, mode);
        {
            QQmlEngine engine;
            QObject *theme = themeOf(engine);
            theme->setProperty("mode", mode);
            const double normalBorder = contrast(colour(theme, "border"), colour(theme, "panel"));
            theme->setProperty("glassWanted", true);
            theme->setProperty("highContrast", true);
            QCOMPARE(theme->property("glass").toBool(), false);
            QCOMPARE(theme->property("glassOffReason").toString(), QStringLiteral("contrast"));
            QStringList failures;
            for (const char *surface : {"window", "panel", "raised", "sunken", "selected", "rowSelected"}) {
                if (colour(theme, surface).alpha() != 255)
                    failures << QStringLiteral("%1 not opaque").arg(QLatin1String(surface));
                const double border = contrast(colour(theme, "border"), colour(theme, surface));
                if (border < 3.0 && QByteArray(surface) != "selected" && QByteArray(surface) != "rowSelected")
                    failures << QStringLiteral("border on %1: %2:1").arg(QLatin1String(surface)).arg(border, 0, 'f', 2);
                for (const char *text : {"text", "textMuted"}) {
                    const double ratio = contrast(colour(theme, text), colour(theme, surface));
                    const double need = QByteArray(text) == "text" ? 7.0 : 4.5;
                    if (ratio < need)
                        failures << QStringLiteral("%1 on %2: %3:1").arg(QLatin1String(text), QLatin1String(surface))
                                        .arg(ratio, 0, 'f', 2);
                }
            }
            QVERIFY(contrast(colour(theme, "border"), colour(theme, "panel")) > normalBorder);
            for (const char *fill : {"panelFill", "popupFill"})
                QCOMPARE(colour(theme, fill).alpha(), 255);
            QVERIFY2(failures.isEmpty(), qPrintable(failures.join(u'\n')));
        }

        // The real window, high contrast from the computer, glass switched on.
        qputenv("LUMEN_HIGH_CONTRAST", "1");
        app::Appearance appearance;
        qputenv("LUMEN_HIGH_CONTRAST", "0");
        appearance.setMode(mode);
        appearance.setGlass(true);
        QVERIFY(appearance.highContrast());
        OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QObject *theme = themeOf(*ui.engine);
        QVERIFY(theme->property("highContrast").toBool());
        QVERIFY(!ui.item(QStringLiteral("glassPanel")));
        QVERIFY(!ui.item(QStringLiteral("glassCapsule")));
        QCOMPARE(ui.item(QStringLiteral("servicePlan"))->property("color").value<QColor>(), colour(theme, "panel"));
        QCOMPARE(colour(theme, "panel").alpha(), 255);
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("planAppearance")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("planAppearance")), "triggered"));
        QTRY_VERIFY(ui.item(QStringLiteral("appearance-contrast")));
        QCOMPARE(ui.item(QStringLiteral("appearance-contrast"))->property("detail").toString(),
                 QStringLiteral("As the computer: on"));
        // (The software renderer is the first reason given for glass.)
        QCOMPARE(ui.item(QStringLiteral("appearance-glass"))->property("detail").toString(),
                 QStringLiteral("Off: basic graphics"));
        // Off from the menu: back to the normal palette.
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("appearance-contrast")), "triggered"));
        QTRY_VERIFY(ui.item(QStringLiteral("contrast-off")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("contrast-off")), "triggered"));
        QVERIFY(!theme->property("highContrast").toBool());
        QSettings().remove(QLatin1String(app::Appearance::highContrastKey));
        QSettings().remove(QLatin1String(app::Appearance::glassKey));
    }

    // Plan ▾ → Appearance → Light repaints the main window and the scripture
    // window at once, is saved, and comes back at the next start.
    void switchingRepaintsEverything()
    {
        QSettings().setValue(QLatin1String(app::Appearance::settingsKey), QStringLiteral("dark"));
        app::Appearance appearance;
        QCOMPARE(appearance.mode(), QStringLiteral("dark"));
        OperatorHarness ui;
        ui.bibles = m_bibles.get();
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QObject *theme = themeOf(*ui.engine);
        QCOMPARE(theme->property("mode").toString(), QStringLiteral("dark"));
        QCOMPARE(ui.window->color(), QColor(0x0F, 0x11, 0x15));

        // The mockup's moment: Amazing Grace, verse 2 live; scripture open.
        ui.controller->selectItem(2);
        ui.controller->goLive(2);
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QQuickWindow *scripture = ui.item("scriptureDialog")->window();
        QVERIFY(scripture != ui.window);
        for (const char c : QByteArray("rom 8 28-30"))
            QTest::keyClick(scripture, c);
        ui.settle();
        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        const auto shoot = [&](const QString &mode) {
            if (dir.isEmpty())
                return;
            QTest::qWait(150);
            QVERIFY(ui.window->grabWindow().save(QDir(dir).filePath(QStringLiteral("main-%1.png").arg(mode))));
            QVERIFY(scripture->grabWindow().save(QDir(dir).filePath(QStringLiteral("scripture-%1.png").arg(mode))));
        };
        shoot(QStringLiteral("dark"));
        // The check below sees the windows' colours: in Dark it finds plenty.
        {
            QStringList inDark;
            collectDark(ui.window->contentItem(), darkOnlyColours(themeOf(*ui.engine)), false, &inDark);
            collectDark(scripture->contentItem(), darkOnlyColours(themeOf(*ui.engine)), false, &inDark);
            QVERIFY2(inDark.size() > 50, qPrintable(QString::number(inDark.size())));
        }

        // Through the plan menu, as the operator does it.
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("planAppearance")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("planAppearance")), "triggered"));
        QTRY_VERIFY(ui.item(QStringLiteral("appearance-light")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("appearance-light")), "triggered"));
        QCOMPARE(appearance.mode(), QStringLiteral("light"));
        QCOMPARE(theme->property("mode").toString(), QStringLiteral("light"));
        QCOMPARE(QSettings().value(QLatin1String(app::Appearance::settingsKey)).toString(), QStringLiteral("light"));
        ui.settle();
        QCOMPARE(ui.window->color(), QColor(0xF3, 0xF0, 0xEA));
        QCOMPARE(scripture->color(), colour(theme, "panel"));

        // Nothing left in a colour only Dark has, in either window.
        const QSet<QRgb> darkOnly = darkOnlyColours(theme);
        QVERIFY(darkOnly.contains(QColor(0x17, 0x1A, 0x20).rgba()));
        QStringList left;
        collectDark(ui.window->contentItem(), darkOnly, false, &left);
        collectDark(scripture->contentItem(), darkOnly, false, &left);
        QVERIFY2(left.isEmpty(), qPrintable(left.join(u'\n')));
        shoot(QStringLiteral("light"));

        // And back, from the menu again.
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QTRY_VERIFY(ui.item(QStringLiteral("planAppearance")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("planAppearance")), "triggered"));
        QTRY_VERIFY(ui.item(QStringLiteral("appearance-dark")));
        QVERIFY(QMetaObject::invokeMethod(ui.item(QStringLiteral("appearance-dark")), "triggered"));
        QCOMPARE(ui.window->color(), QColor(0x0F, 0x11, 0x15));
        QSettings().remove(QLatin1String(app::Appearance::settingsKey));
    }
};

QTEST_MAIN(TestAppearance)
#include "tst_appearance.moc"
