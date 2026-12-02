#include "appearance.h"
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
        QCOMPARE(colour(theme, "live"), QColor(0xF2, 0x68, 0x5A));   // Coral, not orange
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
    // in both modes; words on the Coral and blue fills included.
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
            {"liveText", {"window", "panel", "raised"}},
            {"nextText", {"window", "panel", "raised"}},
            {"chosenText", {"rowSelected", "panel", "raised"}},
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
