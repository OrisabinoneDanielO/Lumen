#include "outputwindow.h"
#include "rendercheck.h"
#include "scenemodel.h"

#include "lumen/core/show/layouts.h"
#include "lumen/core/show/textstyle.h"

#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJSValue>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QScreen>
#include <QTemporaryDir>
#include <QTest>

using lumen::render::OutputWindow;
using namespace lumen::core::show;
using namespace lumen::test;

// Outputs on large TVs (a 55" set, 1080p or 4K, driven over HDMI from a PC
// that may scale the screen by 150% or 200%) are drawn at the screen's own
// pixels: the picture, its text and its pictures are never drawn smaller
// and scaled up. Run three times by CTest, with QT_SCALE_FACTOR 1, 1.5 and 2
// (the device pixel ratio Windows gives a TV at 100%, 150% and 200%), on two
// virtual screens: a 1080p TV and a 4K TV.
namespace {

const char *const screensFile = "lumen-clarity-screens.json";

// Romans 8:28-30 (King James): a long passage.
const char *const romans =
    "28 And we know that all things work together for good to them that love God, to them who are the "
    "called according to his purpose. 29 For whom he did foreknow, he also did predestinate to be "
    "conformed to the image of his Son, that he might be the firstborn among many brethren. 30 Moreover "
    "whom he did predestinate, them he also called: and whom he called, them he also justified: and whom "
    "he justified, them he also glorified.";

void writeScreens()
{
    QFile config(QString::fromLatin1(screensFile));
    if (!config.open(QIODevice::WriteOnly | QIODevice::Truncate))
        qFatal("cannot write %s", screensFile);
    config.write(R"({"screens": [
        {"name": "TV-1080p", "x": 0, "y": 0, "width": 1920, "height": 1080, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1},
        {"name": "TV-4K", "x": 1920, "y": 0, "width": 3840, "height": 2160, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}
    ]})");
}

} // namespace

class TestOutputClarity : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString m_photo; // a 4000 x 3000 picture

    static QQuickItem *find(QQuickItem *item, const QString &name)
    {
        if (!item)
            return nullptr;
        if (item->objectName() == name && item->isVisible())
            return item;
        for (QQuickItem *child : item->childItems()) {
            if (QQuickItem *found = find(child, name))
                return found;
        }
        return nullptr;
    }
    static QRectF box(QQuickItem *item) { return item->mapRectToScene(QRectF(0, 0, item->width(), item->height())); }
    static int drawnSize(QQuickItem *text)
    {
        return text->property("fontInfo").value<QJSValue>().property("pixelSize").toInt();
    }

    // Every visible item that draws through an offscreen texture (a layer,
    // a ShaderEffectSource) smaller than its own size in physical pixels.
    static void lowResolutionTextures(QQuickItem *item, qreal dpr, QStringList &found)
    {
        if (!item || !item->isVisible())
            return;
        const QSize physical = (QSizeF(item->width(), item->height()) * dpr).toSize();
        const QString className = QString::fromLatin1(item->metaObject()->className());
        if (className.contains(QLatin1String("ShaderEffectSource"))) {
            const QSize size = item->property("textureSize").toSize();
            if (!size.isEmpty() && (size.width() < physical.width() || size.height() < physical.height()))
                found << className + QLatin1Char(' ') + item->objectName();
        }
        if (QObject *layer = item->property("layer").value<QObject *>(); layer && layer->property("enabled").toBool()) {
            const QSize size = layer->property("textureSize").toSize();
            // A layer without a textureSize is drawn at the item's size in
            // logical pixels times the window's ratio (fine); a fixed one must
            // be at least the physical size.
            if (!size.isEmpty() && (size.width() < physical.width() || size.height() < physical.height()))
                found << QStringLiteral("layer on ") + className + QLatin1Char(' ') + item->objectName();
        }
        for (QQuickItem *child : item->childItems())
            lowResolutionTextures(child, dpr, found);
    }

    static QScreen *screenNamed(const QString &name)
    {
        for (QScreen *screen : QGuiApplication::screens()) {
            if (screen->name() == name)
                return screen;
        }
        return nullptr;
    }

    static std::unique_ptr<OutputWindow> fullscreenOn(QScreen *screen)
    {
        auto window = std::make_unique<OutputWindow>();
        if (!window->create())
            return nullptr;
        window->setManualClock(true);
        window->place(screen, true);
        if (!QTest::qWaitForWindowExposed(window->window()))
            return nullptr;
        return window;
    }

    static QJsonObject songStyle(int size, int minSize = 40)
    {
        TextStyle style;
        style.maxSize = 72;
        style.minSize = minSize;
        style.outline = 2;
        style.shadow = true;
        QJsonObject json = style.toJson();
        json.insert("size", size);
        return json;
    }

    static qreal scaleFactor() { return qEnvironmentVariableIsSet("QT_SCALE_FACTOR") ? qEnvironmentVariable("QT_SCALE_FACTOR").toDouble() : 1.0; }

private slots:
    // Keeping words readable: the brightness measure, then the band and the
    // chosen colour on a real output as the background changes.
    void readableText()
    {
        QImage white(32, 18, QImage::Format_RGB32), black(32, 18, QImage::Format_RGB32), checker(32, 18, QImage::Format_RGB32);
        white.fill(Qt::white);
        black.fill(Qt::black);
        for (int y = 0; y < 18; ++y)
            for (int x = 0; x < 32; ++x)
                checker.setPixel(x, y, (x + y) % 2 ? 0xFFFFFFFF : 0xFF000000);
        const QRectF all(0, 0, 1, 1);
        QVERIFY(qAbs(lumen::render::SceneModel::backdropStats(white, all).value("luma").toDouble() - 1.0) < 0.01);
        QVERIFY(lumen::render::SceneModel::backdropStats(black, all).value("luma").toDouble() < 0.01);
        QVERIFY(lumen::render::SceneModel::backdropStats(checker, all).value("busy").toDouble() > 0.4);
        QVERIFY(lumen::render::SceneModel::backdropStats(white, all).value("busy").toDouble() < 0.01);

        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(480, 270));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        QQuickItem *root = output.window()->contentItem();
        // Pictures (a plain colour is left as chosen, see below).
        const QString whitePng = m_dir.filePath(QStringLiteral("white.png")), blackPng = m_dir.filePath(QStringLiteral("black.png"));
        const QString busyPng = m_dir.filePath(QStringLiteral("busy.png"));
        QVERIFY(white.scaled(320, 180).save(whitePng));
        QVERIFY(black.scaled(320, 180).save(blackPng));
        // Big black and white squares (a blur when scaled must not hide them).
        QImage busy(320, 180, QImage::Format_RGB32);
        for (int y = 0; y < 180; ++y)
            for (int x = 0; x < 320; ++x)
                busy.setPixel(x, y, (x / 40 + y / 45) % 2 ? 0xFFFFFFFF : 0xFF000000);
        QVERIFY(busy.save(busyPng));
        const auto show = [&](const QString &background, const QString &readable) {
            static int sequence = 0;
            QJsonObject style = songStyle(72);
            style.insert("colour", "#FFFFFFFF");
            style.insert("outline", 0); // the theme's own outline would always show
            if (!readable.isEmpty())
                style.insert("readable", readable);
            Scene scene;
            scene.sequence = ++sequence;
            scene.layer(Layer::Background).content =
                background.startsWith(u'#') ? Content::fill(QColor(background)) : Content::image(background);
            scene.layer(Layer::Slide).content = Content::styledText(QStringLiteral("Amazing grace"), style);
            output.setScene(scene);
        };
        // White words on a white picture: a thick dark outline (Help is the
        // default), no band (the picture is not busy).
        show(whitePng, {});
        QTRY_VERIFY(find(root, QStringLiteral("readableHalo")));
        QVERIFY(!find(root, QStringLiteral("readableBand")));
        // Over any picture, dark ones too (bright light in them averaged as
        // "fine"): outline and shadow always.
        show(blackPng, {});
        QTest::qWait(300);
        QVERIFY(find(root, QStringLiteral("readableHalo")));
        QVERIFY(find(root, QStringLiteral("readableShadow")));
        QVERIFY(!find(root, QStringLiteral("readableBand")));
        // A busy picture: the outline and a soft band.
        show(busyPng, {});
        QTRY_VERIFY(find(root, QStringLiteral("readableHalo")));
        QTRY_VERIFY(find(root, QStringLiteral("readableBand")));
        // A plain white colour behind: left as chosen.
        show(QStringLiteral("#FFFFFF"), {});
        QTRY_VERIFY(!find(root, QStringLiteral("readableHalo")));
        // Off: never, the colour as chosen.
        show(whitePng, QStringLiteral("off"));
        QTest::qWait(1200);
        QVERIFY(!find(root, QStringLiteral("readableHalo")));
        QVERIFY(!find(root, QStringLiteral("readableBand")));
        // Choose for me: dark words on white, no band needed.
        show(whitePng, QStringLiteral("auto"));
        QTRY_VERIFY(find(root, QStringLiteral("bodyText")) &&
                    find(root, QStringLiteral("bodyText"))->property("color").value<QColor>().lightnessF() < 0.2);
        QTest::qWait(1200);
        QVERIFY(find(root, QStringLiteral("readableHalo"))); // over a picture, always
        QVERIFY(!find(root, QStringLiteral("readableBand")));
    }

    // A box behind each line, and the picture darkened or blurred behind the
    // words only.
    void looksBehindTheWords()
    {
        QImage sky(320, 180, QImage::Format_RGB32);
        sky.fill(QColor(0xC0, 0xD0, 0xE0));
        const QString png = m_dir.filePath(QStringLiteral("sky.png"));
        QVERIFY(sky.save(png));
        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        QQuickItem *root = output.window()->contentItem();
        const QString words = QStringLiteral("Amazing grace, how sweet the sound that saved a wretch like me, "
                                             "I once was lost but now am found\nWas blind but now I see");
        int sequence = 0;
        const auto show = [&](const QJsonObject &extra) {
            QJsonObject style = songStyle(72);
            for (auto it = extra.begin(); it != extra.end(); ++it)
                style.insert(it.key(), it.value());
            Scene scene;
            scene.sequence = ++sequence;
            scene.layer(Layer::Background).content = Content::image(png);
            scene.layer(Layer::Slide).content = Content::styledText(words, style);
            output.setScene(scene);
            QTest::qWait(1000);
        };
        const auto body = [&] { return find(root, QStringLiteral("bodyText")); };

        // A theme without the keys: no box, no scrim.
        show({});
        QVERIFY(body());
        QVERIFY(!find(root, QStringLiteral("lineBox-0")));
        QVERIFY(!find(root, QStringLiteral("backdropScrim")));
        const int lines = body()->property("lineCount").toInt();
        const double height = body()->property("contentHeight").toDouble();
        const int size = drawnSize(body());
        QVERIFY(lines >= 3);

        show({{"lineBox", true}, {"outline", 0}, {"shadow", false}});
        QCOMPARE(body()->property("lineCount").toInt(), lines); // wraps as before
        QCOMPARE(body()->property("contentHeight").toDouble(), height);
        QCOMPARE(drawnSize(body()), size);
        QRectF previous;
        double widest = 0;
        for (int i = 0; i < lines; ++i) {
            QQuickItem *line = find(root, QStringLiteral("lineBox-%1").arg(i));
            QVERIFY2(line, qPrintable(QString::number(i)));
            const QRectF r = box(line);
            QVERIFY(r.intersects(box(body())));
            if (i > 0)
                QVERIFY(r.top() >= previous.bottom() - 0.01); // no two overlap
            previous = r;
            widest = qMax(widest, r.width());
        }
        QVERIFY(!find(root, QStringLiteral("lineBox-%1").arg(lines)));
        const double contentWidth = body()->property("contentWidth").toDouble();
        QVERIFY2(qAbs(widest - contentWidth - 0.5 * size) < 3, qPrintable(QString::number(widest - contentWidth)));
        QVERIFY(!find(root, QStringLiteral("readableHalo"))); // the box is enough, nothing added

        show({{"backdropDim", 0.45}});
        QQuickItem *scrim = find(root, QStringLiteral("backdropScrim"));
        QVERIFY(scrim);
        const QRectF dimmed = box(scrim);
        QVERIFY(dimmed.width() >= contentWidth);
        QVERIFY(dimmed.height() >= height);
        // Under the words, not over the whole screen.
        QVERIFY(dimmed.height() < root->height() * 0.9);
        QVERIFY(dimmed.top() > 0);
        QVERIFY(qAbs(dimmed.center().y() - box(body()).center().y()) < 3);

        // Blur: without shader effects it is dimmed instead.
        show({{"backdropBlur", true}});
        QQuickWindow *window = output.window();
        if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
            QVERIFY(find(root, QStringLiteral("backdropScrim")));
        else
            QVERIFY(find(root, QStringLiteral("backdropBlur")));
    }

    // While a transition moves the words, the patch blurred behind them is of
    // what is behind them now, not of where they will settle.
    void blurFollowsTheWords_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *kind : {"push", "pushUp", "pushLeft", "pushDown", "slideOver", "zoom"})
            QTest::newRow(kind) << QString::fromLatin1(kind);
    }
    void blurFollowsTheWords()
    {
        QFETCH(QString, kind);
        QImage sky(320, 180, QImage::Format_RGB32);
        sky.fill(QColor(0xC0, 0xD0, 0xE0));
        const QString png = m_dir.filePath(QStringLiteral("moving-sky.png"));
        QVERIFY(sky.save(png));
        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        QQuickItem *root = output.window()->contentItem();
        QJsonObject style = songStyle(72);
        style.insert(QStringLiteral("backdropBlur"), true);
        style.insert(QStringLiteral("backdropDim"), 0.25);
        Scene scene;
        const auto show = [&](const QString &words) {
            ++scene.sequence;
            scene.layer(Layer::Background).content = Content::image(png);
            scene.layer(Layer::Slide).content = Content::styledText(words, style);
            output.setScene(scene);
        };
        show(QStringLiteral("Amazing grace"));
        scene.layer(Layer::Slide).transition = Transition::of(*transitionKindFromName(kind), 1000);
        show(QStringLiteral("How sweet the sound"));
        output.advanceClock(400);
        for (const char *name : {"layerCurrent-slide", "layerPrevious-slide"}) {
            QQuickItem *slide = find(root, QLatin1String(name));
            QVERIFY(slide);
            if (!slide->isVisible())
                continue;
            QTRY_VERIFY(find(slide, QStringLiteral("backdropScrim")));
            QQuickItem *patch = find(slide, QStringLiteral("backdropScrim"))->parentItem();
            const QRectF core = patch->property("core").toRectF();
            const QRectF there = patch->mapRectToItem(find(root, QStringLiteral("layerStack")), core);
            const QRectF sample = patch->property("sample").toRectF();
            QVERIFY2(qAbs(sample.x() - there.x()) < 0.5 && qAbs(sample.y() - there.y()) < 0.5
                         && qAbs(sample.width() - there.width()) < 0.5 && qAbs(sample.height() - there.height()) < 0.5,
                     name);
        }
    }

    // A slide designed by hand: its words are helped over a picture unless
    // the element says "off"; over a plain colour nothing changes.
    void designedSlidesAreHelped()
    {
        QImage sky(320, 180, QImage::Format_RGB32);
        sky.fill(QColor(0xC0, 0xD0, 0xE0));
        const QString png = m_dir.filePath(QStringLiteral("designed-sky.png"));
        QVERIFY(sky.save(png));
        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1920, 1080));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        QQuickItem *root = output.window()->contentItem();
        const double unit = output.window()->height() / 1080.0;
        int sequence = 0;
        const auto show = [&](const QString &readable, int outline, const QString &background) {
            QJsonObject style{{"size", 80}, {"colour", "#FFFFFF"}};
            if (!readable.isEmpty())
                style.insert("readable", readable);
            if (outline > 0)
                style.insert("outline", outline);
            Scene scene;
            scene.sequence = ++sequence;
            scene.layer(Layer::Background).content =
                background.startsWith(u'#') ? Content::fill(QColor(background)) : Content::image(background);
            scene.layer(Layer::Slide).content = Content::composed(QJsonArray{QJsonObject{
                {"type", "text"}, {"frame", QJsonArray{200, 300, 1500, 400}}, {"style", style}, {"text", "Welcome"}}});
            output.setScene(scene);
            QTest::qWait(1000);
        };
        const auto edges = [&] { return find(root, QStringLiteral("elementEdges-0")); };
        const auto px = [&] { return edges() ? edges()->property("outlinePx").toDouble() : -1.0; };

        show({}, 0, png);
        QVERIFY(edges());
        QVERIFY(find(edges(), QStringLiteral("readableHalo")));
        QVERIFY(find(edges(), QStringLiteral("readableShadow")));
        QVERIFY(qAbs(px() - 4.5 * unit) < 0.01);
        show({}, 6, png); // its own, wider outline stays
        QVERIFY(qAbs(px() - 9 * unit) < 0.01);
        show(QStringLiteral("off"), 0, png);
        QCOMPARE(px(), 0.0);
        QVERIFY(!find(edges(), QStringLiteral("readableHalo")));
        QVERIFY(!find(edges(), QStringLiteral("readableShadow")));
        show({}, 0, QStringLiteral("#101030"));
        QCOMPARE(px(), 0.0);
        QVERIFY(!find(edges(), QStringLiteral("readableShadow")));
    }

    // Side by side scripture over a picture: the theme's outline width and a
    // shadow on every text, as on a normal slide.
    void composedReadable()
    {
        QImage dark(320, 180, QImage::Format_RGB32);
        dark.fill(QColor(0x10, 0x10, 0x30));
        const QString png = m_dir.filePath(QStringLiteral("dark.png"));
        QVERIFY(dark.save(png));
        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1920, 1080));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        QQuickItem *root = output.window()->contentItem();
        const double unit = output.window()->height() / 1080.0;

        int sequence = 0;
        const auto show = [&](int outline, bool shadow, const QString &readable, const QString &background) {
            TextStyle style;
            style.maxSize = 72;
            style.outline = outline;
            style.shadow = shadow;
            style.readable = readable;
            style.shadowDistance = 10;
            Scene scene;
            scene.sequence = ++sequence;
            scene.layer(Layer::Background).content =
                background.startsWith(u'#') ? Content::fill(QColor(background)) : Content::image(background);
            scene.layer(Layer::Slide).content = Content::composed(sideBySideLayout(
                style, QStringLiteral("For God so loved the world"), QStringLiteral("John 3:16"), {},
                QStringLiteral("Nitori Olorun fe araye"), QStringLiteral("Johanu 3:16"), {}, referenceSize));
            output.setScene(scene);
            QTest::qWait(1000); // past the change of slides
        };
        // The new content's component (the outgoing one is hidden by now).
        const auto edges = [&](int i) { return find(root, QStringLiteral("elementEdges-%1").arg(i)); };
        const auto px = [&](int i) { return edges(i) ? edges(i)->property("outlinePx").toDouble() : -1.0; };
        const auto shadowOn = [&](int i) { return edges(i) && edges(i)->property("shadowOn").toBool(); };

        for (const int outline : {4, 6}) {
            show(outline, true, QStringLiteral("help"), png);
            for (int i = 0; i < 4; ++i) {
                QVERIFY(edges(i));
                QVERIFY(find(edges(i), QStringLiteral("readableHalo")));
                QVERIFY(find(edges(i), QStringLiteral("readableShadow")));
            }
            QVERIFY2(qAbs(px(0) - outline * 1.5 * unit) < 0.01, qPrintable(QString::number(px(0))));
            QVERIFY(qAbs(edges(0)->property("shadowDistancePx").toDouble() - 10 * unit) < 0.01);
        }
        // Help over a picture: even a theme with neither gets both.
        show(0, false, QStringLiteral("help"), png);
        QVERIFY(qAbs(px(0) - 3 * 1.5 * unit) < 0.01);
        QVERIFY(shadowOn(0));
        // Off: exactly the theme's own, nothing added.
        show(0, false, QStringLiteral("off"), png);
        QCOMPARE(px(0), 0.0);
        QVERIFY(!shadowOn(0));
        QVERIFY(!find(edges(0), QStringLiteral("readableHalo")));
        show(2, false, QStringLiteral("off"), png);
        QVERIFY(qAbs(px(0) - 2 * 1.5 * unit) < 0.01);
        QVERIFY(!shadowOn(0));
        // A plain colour behind is not a picture.
        show(0, false, QStringLiteral("help"), QStringLiteral("#101030"));
        QCOMPARE(px(0), 0.0);
        QVERIFY(!shadowOn(0));
    }

    // Long words over a moving video (scripture above all) get a soft dim
    // behind them and an outline that grows with them; still pictures, short
    // words and "off" are as before (the user's report after 0.4.2).
    void longWordsOverVideo()
    {
        QImage dark(320, 180, QImage::Format_RGB32);
        dark.fill(QColor(0x10, 0x10, 0x30));
        const QString png = m_dir.filePath(QStringLiteral("video-still.png"));
        QVERIFY(dark.save(png));
        const QString video = QStringLiteral(LUMEN_BACKDROP_DIR "/dark-rays.mp4");
        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1920, 1080));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        QQuickItem *root = output.window()->contentItem();
        const double unit = output.window()->height() / 1080.0;

        int sequence = 0;
        const auto show = [&](const Content &behind, const Content &words) {
            Scene scene;
            scene.sequence = ++sequence;
            scene.layer(Layer::Background).content = behind;
            scene.layer(Layer::Slide).content = words;
            output.setScene(scene);
            QTest::qWait(1200);
        };
        const Content moving = Content::video(video, true, 0.0);
        const Content still = Content::image(png);
        const auto themed = [](const QString &text, bool scripture, const QString &readable = QStringLiteral("help")) {
            TextStyle style; // an old library's theme: no outline, no shadow
            style.weight = 400;
            style.maxSize = 72;
            style.shadow = false;
            style.readable = readable;
            style.scripture = scripture;
            QJsonObject json = style.toJson();
            json.insert("size", scripture ? 64 : 72);
            return Content::styledText(text, json);
        };
        const QString passage = QString::fromLatin1(romans);
        const auto body = [&] { return find(root, QStringLiteral("bodyText")); };
        const auto edges = [&] { return find(root, QStringLiteral("bodyEdges")); };
        // The theme-value outline (the drawn radius is 1.5 times it).
        const auto outline = [&] { return edges()->property("themeOutline").toDouble(); };
        const auto weight = [&] { return body()->property("font").value<QFont>().weight(); };

        show(moving, themed(passage, true));
        QVERIFY(body() && edges());
        QVERIFY(find(root, QStringLiteral("backdropScrim")));
        QCOMPARE(edges()->property("strongDim").toDouble(), 0.35);
        const double scaled = std::min(6.0, std::max(3.0, drawnSize(body()) / unit * 0.06));
        QVERIFY2(outline() >= scaled - 0.01 && scaled > 3.0, qPrintable(QString::number(outline())));
        QVERIFY(find(edges(), QStringLiteral("readableShadow")));
        QCOMPARE(weight(), QFont::DemiBold);

        // A song with many words is long too.
        show(moving, themed(passage, false));
        QVERIFY(find(root, QStringLiteral("backdropScrim")));

        // Short, large words over the video: as before.
        show(moving, themed(QStringLiteral("Amazing grace"), false));
        QVERIFY(!find(root, QStringLiteral("backdropScrim")));
        QCOMPARE(outline(), 3.0);
        QCOMPARE(weight(), QFont::Normal);

        // A calm still picture, long scripture: no dim, the usual outline.
        show(still, themed(passage, true));
        QVERIFY(!find(root, QStringLiteral("backdropScrim")));
        QCOMPARE(outline(), 3.0);
        QCOMPARE(weight(), QFont::DemiBold);

        // Off: nothing added at all.
        show(moving, themed(passage, true, QStringLiteral("off")));
        QVERIFY(!find(root, QStringLiteral("backdropScrim")));
        QCOMPARE(outline(), 0.0);
        QVERIFY(!find(edges(), QStringLiteral("readableShadow")));
        QCOMPARE(weight(), QFont::Normal);

        // Side by side: the same, for the passages.
        const auto pair = [&](const QString &readable) {
            TextStyle style;
            style.weight = 400;
            style.maxSize = 64;
            style.shadow = false;
            style.readable = readable;
            style.scripture = true;
            return Content::composed(sideBySideLayout(style, passage, QStringLiteral("Romans 8:28-30"), {}, passage,
                                                      QStringLiteral("Romans 8:28-30"), {}, referenceSize));
        };
        const auto text = [&](int i) { return find(root, QStringLiteral("elementText-%1").arg(i)); };
        show(moving, pair(QStringLiteral("help")));
        QVERIFY(find(root, QStringLiteral("backdropScrim")));
        QVERIFY(text(0));
        QCOMPARE(text(0)->property("font").value<QFont>().weight(), QFont::DemiBold);
        show(still, pair(QStringLiteral("help")));
        QVERIFY(!find(root, QStringLiteral("backdropScrim")));
        show(moving, pair(QStringLiteral("off")));
        QVERIFY(!find(root, QStringLiteral("backdropScrim")));
        QCOMPARE(text(0)->property("font").value<QFont>().weight(), QFont::Normal);
    }

    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        if (!qEnvironmentVariableIsSet("LUMEN_GALLERY_DISPLAY"))
            QCOMPARE(QGuiApplication::screens().size(), 2);
        // A photo larger than 4K, with a fine checker in one corner (it
        // shows if the picture were ever loaded smaller).
        QImage photo(4000, 3000, QImage::Format_RGB32);
        photo.fill(QColor(0x20, 0x60, 0x40));
        QPainter p(&photo);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                p.fillRect(x * 2, y * 2, 2, 2, (x + y) % 2 ? Qt::white : Qt::black);
        p.end();
        m_photo = m_dir.filePath(QStringLiteral("photo.png"));
        QVERIFY(photo.save(m_photo));
    }

    void nativeResolution_data()
    {
        QTest::addColumn<QString>("screen");
        QTest::addColumn<QSize>("physical");
        QTest::newRow("1080p TV") << QStringLiteral("TV-1080p") << QSize(1920, 1080);
        QTest::newRow("4K TV") << QStringLiteral("TV-4K") << QSize(3840, 2160);
    }

    // Fullscreen covers the screen exactly, the window's ratio is the
    // screen's (1.5 not rounded), and a frame is the screen's own pixels.
    void nativeResolution()
    {
        QFETCH(QString, screen);
        QFETCH(QSize, physical);
        QScreen *target = screenNamed(screen);
        QVERIFY(target);
        const qreal dpr = scaleFactor();
        QCOMPARE(target->devicePixelRatio(), dpr);
        auto out = fullscreenOn(target);
        QVERIFY(out);
        QQuickWindow *window = out->window();
        QCOMPARE(window->screen(), target);
        QCOMPARE(window->geometry(), target->geometry());
        QVERIFY(window->flags().testFlag(Qt::FramelessWindowHint));
        QCOMPARE(window->devicePixelRatio(), dpr);
        QCOMPARE((QSizeF(window->size()) * dpr).toSize(), physical);

        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(QColor(0x10, 0x20, 0x30));
        scene.layer(Layer::Slide).content = Content::styledText(QStringLiteral("Amazing grace, how sweet the sound"), songStyle(72),
                                                                QStringLiteral("John Newton"));
        out->setScene(scene);
        QTRY_VERIFY(find(window->contentItem(), QStringLiteral("bodyText")));
        const QImage frame = out->grab();
        // (The grabbed picture's own devicePixelRatio tag differs between
        // renderers; its size is what counts.)
        QCOMPARE(frame.size(), physical);
        // Drawn into every pixel (not a logical-size picture in a corner).
        QVERIFY(backgroundIs(frame, QColor(0x10, 0x20, 0x30)));
        QVERIFY(near(frame.pixelColor(frame.width() - 3, frame.height() - 3), QColor(0x10, 0x20, 0x30), 2));
        QVERIFY(textPixels(frame) > 0);
    }

    void textScalesWithTheScreen_data() { nativeResolution_data(); }

    // Text is laid out for the screen's height: a 72 px (1080p) line is
    // 72 physical pixels on 1080p and 144 on 4K, whatever the scaling. No
    // part of the picture goes through a texture smaller than the screen,
    // also in the middle of a transition.
    void textScalesWithTheScreen()
    {
        QFETCH(QString, screen);
        QFETCH(QSize, physical);
        const qreal dpr = scaleFactor();
        auto out = fullscreenOn(screenNamed(screen));
        QVERIFY(out);
        QQuickItem *root = out->window()->contentItem();

        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content = Content::styledText(QStringLiteral("Amazing grace"), songStyle(72), QStringLiteral("John Newton"));
        out->setScene(scene);
        QTRY_VERIFY(find(root, QStringLiteral("bodyText")));
        QQuickItem *body = find(root, QStringLiteral("bodyText"));
        const double expected = 72.0 * physical.height() / 1080.0;
        QVERIFY2(qAbs(drawnSize(body) * dpr - expected) <= 1.5 * dpr,
                 qPrintable(QStringLiteral("%1 x %2 vs %3").arg(drawnSize(body)).arg(dpr).arg(expected)));
        // Large text uses the very high quality glyphs (sharp corners at
        // 100 to 300 px on the GPU renderer).
        QCOMPARE(body->property("renderTypeQuality").toInt(), 208);
        QStringList low;
        lowResolutionTextures(root, dpr, low);
        QVERIFY2(low.isEmpty(), qPrintable(low.join(", ")));

        // Mid-fade and mid-zoom: still drawn directly.
        for (TransitionKind kind : {TransitionKind::Fade, TransitionKind::Zoom}) {
            scene.sequence += 1;
            scene.layer(Layer::Slide).transition = Transition::of(kind, 1000);
            scene.layer(Layer::Slide).content = Content::styledText(QStringLiteral("How sweet the sound %1").arg(scene.sequence),
                                                                    songStyle(72), QStringLiteral("John Newton"));
            out->setScene(scene);
            out->advanceClock(500);
            QTest::qWait(50);
            low.clear();
            lowResolutionTextures(root, dpr, low);
            QVERIFY2(low.isEmpty(), qPrintable(low.join(", ")));
            QCOMPARE(out->grab().size(), physical);
            out->advanceClock(600);
        }

        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty() && physical.height() == 2160) {
            scene.sequence += 1;
            scene.layer(Layer::Slide).transition = Transition::of(TransitionKind::Cut, 0);
            scene.layer(Layer::Background).content = Content::image(m_photo);
            scene.layer(Layer::Slide).content = Content::styledText(
                QStringLiteral("Amazing grace, how sweet the sound\nThat saved a wretch like me"), songStyle(72),
                QStringLiteral("Amazing Grace · John Newton · Public domain"));
            out->setScene(scene);
            QTest::qWait(300);
            QVERIFY(out->grab().save(dir + QStringLiteral("/output-4k-dpr%1.png").arg(dpr)));
        }
    }

    void picturesAtFullResolution_data() { nativeResolution_data(); }

    // A background photo is loaded at its own size (larger than the
    // screen), smoothed and mipmapped, never capped to a small size.
    void picturesAtFullResolution()
    {
        QFETCH(QString, screen);
        QFETCH(QSize, physical);
        auto out = fullscreenOn(screenNamed(screen));
        QVERIFY(out);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::image(m_photo);
        out->setScene(scene);
        QQuickItem *root = out->window()->contentItem();
        QTRY_VERIFY(find(root, QStringLiteral("slideImage")));
        QQuickItem *image = find(root, QStringLiteral("slideImage"));
        QTRY_COMPARE(image->property("status").toInt(), 1); // Image.Ready
        const QSize loaded = image->property("sourceSize").toSize();
        QCOMPARE(loaded, QSize(4000, 3000));
        QVERIFY(loaded.width() >= physical.width() && loaded.height() >= physical.height());
        QVERIFY(image->property("smooth").toBool());
        QVERIFY(image->property("mipmap").toBool());
        QCOMPARE((box(image).size() * scaleFactor()).toSize(), physical);
    }

    void overscanInsetsThePicture_data() { nativeResolution_data(); }

    // Overscan margin: the whole slide moves in by that share of each side
    // (black around it), laid out again in the smaller area at the screen's
    // own pixels, not scaled down.
    void overscanInsetsThePicture()
    {
        QFETCH(QString, screen);
        QFETCH(QSize, physical);
        const qreal dpr = scaleFactor();
        auto out = fullscreenOn(screenNamed(screen));
        QVERIFY(out);
        QQuickItem *root = out->window()->contentItem();
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Background).content = Content::fill(QColor(0x30, 0x50, 0x90));
        scene.layer(Layer::Slide).content = Content::styledText(QStringLiteral("Amazing grace"), songStyle(72));
        out->setScene(scene);
        QTRY_VERIFY(find(root, QStringLiteral("bodyText")));
        const QSizeF logical = out->window()->size();
        QCOMPARE(box(find(root, QStringLiteral("outputPicture"))), QRectF(QPointF(0, 0), logical));

        out->setOverscan(5);
        QCOMPARE(out->overscan(), 5.0);
        const QRectF inset = box(find(root, QStringLiteral("outputPicture")));
        QCOMPARE(inset.x(), std::round(logical.width() * 0.05));
        QCOMPARE(inset.y(), std::round(logical.height() * 0.05));
        QCOMPARE(inset.right(), logical.width() - inset.x());
        QCOMPARE(inset.bottom(), logical.height() - inset.y());
        // The text is sized for the inset area, drawn at its own pixels.
        QQuickItem *body = find(root, QStringLiteral("bodyText"));
        const double expected = 72.0 * inset.height() / 1080.0 * dpr;
        QVERIFY2(qAbs(drawnSize(body) * dpr - expected) <= 1.5 * dpr,
                 qPrintable(QStringLiteral("%1 vs %2").arg(drawnSize(body) * dpr).arg(expected)));
        QTest::qWait(50);
        const QImage frame = out->grab();
        QCOMPARE(frame.size(), physical);
        QVERIFY(near(frame.pixelColor(2, 2), Qt::black, 2)); // the margin
        QVERIFY(near(colourAt(frame, 0.08, 0.08), QColor(0x30, 0x50, 0x90), 2)); // the picture
        QStringList low;
        lowResolutionTextures(root, dpr, low);
        QVERIFY2(low.isEmpty(), qPrintable(low.join(", ")));

        // Out of range: kept to 0 to 5.
        out->setOverscan(9);
        QCOMPARE(out->overscan(), 5.0);
        out->setOverscan(-1);
        QCOMPARE(out->overscan(), 0.0);
        QCOMPARE(box(find(root, QStringLiteral("outputPicture"))), QRectF(QPointF(0, 0), logical));
    }

    // Text that must shrink to fit never goes below a readable size for
    // the screen: body text 24 px and credits 22 px at 1080p (twice that on
    // 4K), even when a theme allows smaller; text designed smaller is drawn
    // as designed.
    void readableFloors()
    {
        auto out = fullscreenOn(screenNamed(QStringLiteral("TV-4K")));
        QVERIFY(out);
        const qreal dpr = scaleFactor();
        const double unit = out->window()->height() / 1080.0;
        QQuickItem *root = out->window()->contentItem();
        QString longText;
        for (int i = 0; i < 40; ++i)
            longText += QStringLiteral("Amazing grace how sweet the sound that saved a wretch like me ");
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content = Content::styledText(longText, songStyle(72, 8), QStringLiteral("A reference"));
        out->setScene(scene);
        QTRY_VERIFY(find(root, QStringLiteral("bodyText")));
        QQuickItem *body = find(root, QStringLiteral("bodyText"));
        QVERIFY2(drawnSize(body) >= std::round(24 * unit),
                 qPrintable(QStringLiteral("%1 < %2").arg(drawnSize(body)).arg(24 * unit)));
        QVERIFY(drawnSize(body) * dpr >= 48 - dpr); // 4K physical pixels

        // Designed at 16 px: drawn at 16 (the floor does not enlarge it).
        scene.sequence = 2;
        scene.layer(Layer::Slide).content = Content::styledText(QStringLiteral("Small"), songStyle(16, 8));
        out->setScene(scene);
        QTRY_COMPARE(drawnSize(find(root, QStringLiteral("bodyText"))), int(std::round(16 * unit)));

        // Editor slides: a text box too small shrinks to 22 px, not to 12.
        scene.sequence = 3;
        scene.layer(Layer::Slide).content = Content::composed(QJsonArray{
            QJsonObject{{"type", "text"}, {"frame", QJsonArray{100, 100, 300, 60}}, {"text", longText},
                        {"style", QJsonObject{{"size", 64}}}}});
        out->setScene(scene);
        QTRY_VERIFY(find(root, QStringLiteral("elementText-0")));
        QCOMPARE(drawnSize(find(root, QStringLiteral("elementText-0"))), int(std::round(22 * unit)));
    }
    // LUMEN_SCREENSHOT_DIR: every ready-made look over the hard backgrounds
    // (tests/data/backdrops), and two translations side by side, at 1920x1080,
    // to compare with EasyWorship by eye.
    void looksGallery()
    {
        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        if (dir.isEmpty())
            QSKIP("set LUMEN_SCREENSHOT_DIR to save them");
        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(1920, 1080));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        const QString words = QStringLiteral("Spirit of our God, descending,\nfill our hearts with heavenly joy,\n"
                                             "love with every passion blending,\npleasure that can never cloy");
        const QList<std::pair<const char *, QJsonObject>> looks{
            {"easyworship", {{"outline", 4}, {"shadow", true}, {"shadowDistance", 4}, {"shadowBlur", 2}, {"shadowOpacity", 0.8}, {"readable", "help"}}},
            {"soft", {{"outline", 0}, {"shadow", true}, {"shadowDistance", 0}, {"shadowBlur", 20}, {"shadowOpacity", 0.35}, {"readable", "off"}}},
            {"box", {{"lineBox", true}, {"outline", 0}, {"shadow", false}, {"readable", "help"}}},
            {"dim", {{"backdropDim", 0.45}, {"outline", 2}, {"shadow", true}, {"shadowDistance", 0}, {"shadowBlur", 20}, {"shadowOpacity", 0.35}, {"readable", "help"}}},
            {"blur", {{"backdropBlur", true}, {"backdropDim", 0.25}, {"outline", 2}, {"shadow", true}, {"shadowDistance", 0}, {"shadowBlur", 20}, {"shadowOpacity", 0.35}, {"readable", "help"}}},
            {"off", {{"outline", 0}, {"shadow", false}, {"readable", "off"}}},
        };
        int sequence = 0;
        for (const char *picture : {"cross-glow", "dark-rays", "white-sky", "fireworks"}) {
            const QString png = QStringLiteral(LUMEN_BACKDROP_DIR "/%1.png").arg(QLatin1String(picture));
            for (const auto &[name, extra] : looks) {
                QJsonObject style = songStyle(72);
                style.insert("weight", 700);
                for (auto it = extra.begin(); it != extra.end(); ++it)
                    style.insert(it.key(), it.value());
                Scene scene;
                scene.sequence = ++sequence;
                scene.layer(Layer::Background).content = Content::image(png);
                scene.layer(Layer::Slide).content = Content::styledText(words, style);
                output.setScene(scene);
                QTest::qWait(1200);
                QVERIFY(output.window()->grabWindow().save(
                    QStringLiteral("%1/look-%2-%3.png").arg(dir, QLatin1String(picture), QLatin1String(name))));
            }
            // Two translations side by side, with the theme's Thick outline and a shadow.
            TextStyle style;
            style.maxSize = 72;
            style.outline = 4;
            style.shadow = true;
            style.readable = QStringLiteral("help");
            Scene scene;
            scene.sequence = ++sequence;
            scene.layer(Layer::Background).content = Content::image(png);
            scene.layer(Layer::Slide).content = Content::composed(sideBySideLayout(
                style, QStringLiteral("For God so loved the world, that he gave his only begotten Son"),
                QStringLiteral("John 3:16 (KJV)"), {},
                QStringLiteral("Nitori Olorun fe araye tobẹẹ gẹẹ, ti o fi Ọmọ bibi rẹ kan ṣoṣo funni"),
                QStringLiteral("Johanu 3:16 (Yorùbá)"), {}, referenceSize));
            output.setScene(scene);
            QTest::qWait(1200);
            QVERIFY(output.window()->grabWindow().save(
                QStringLiteral("%1/look-%2-side-by-side.png").arg(dir, QLatin1String(picture))));
        }
        // Scripture as an existing library shows it: its theme has no outline
        // and no shadow, only the default "help".
        TextStyle old;
        old.weight = 400;
        old.maxSize = 64;
        old.minSize = 40;
        old.lineHeight = 1.3;
        old.shadow = false;
        old.scripture = true;
        const QString passage = QString::fromLatin1(romans);
        const QString reference = QStringLiteral("Romans 8:28-30 (KJV)");
        QJsonObject one = old.toJson();
        one.insert("footerFollowsText", true);
        one.insert("size", fitText(passage, old, true).pixelSize);
        const std::pair<const char *, Content> behinds[]{
            {"dark-rays-video",
             Content::video(QStringLiteral(LUMEN_BACKDROP_DIR "/dark-rays.mp4"), true, 0.0)},
            {"cross-glow", Content::image(QStringLiteral(LUMEN_BACKDROP_DIR "/cross-glow.png"))}};
        for (const auto &[name, behind] : behinds) {
            const std::pair<const char *, Content> slides[]{
                {"scripture", Content::styledText(passage, one, reference)},
                {"scripture-side-by-side",
                 Content::composed(sideBySideLayout(old, passage, reference, {}, passage, reference, {}, referenceSize))}};
            for (const auto &[slide, words_] : slides) {
                Scene scene;
                scene.sequence = ++sequence;
                scene.layer(Layer::Background).content = behind;
                scene.layer(Layer::Slide).content = words_;
                output.setScene(scene);
                QTest::qWait(2500);
                QVERIFY(output.window()->grabWindow().save(
                    QStringLiteral("%1/%2-%3.png").arg(dir, QLatin1String(slide), QLatin1String(name))));
            }
        }
    }

};

int main(int argc, char *argv[])
{
    writeScreens();
    // A relative path: Qt splits platform options at ':' (Windows drive letters).
    // LUMEN_GALLERY_DISPLAY: keep this PC's display and graphics card, for
    // "looksGallery" alone (the software renderer draws no video frames).
    if (!qEnvironmentVariableIsSet("LUMEN_GALLERY_DISPLAY"))
        qputenv("QT_QPA_PLATFORM", QByteArray("offscreen:configfile=") + screensFile);
    QGuiApplication app(argc, argv);
    TestOutputClarity test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_output_clarity.moc"
