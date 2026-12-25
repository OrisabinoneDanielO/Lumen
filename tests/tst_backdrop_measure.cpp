#include "gpuprobe.h"
#include "outputwindow.h"
#include "scenemodel.h"

#include "lumen/core/show/textstyle.h"

#include <QImage>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QTest>

using lumen::render::OutputWindow;
using lumen::render::SceneModel;
using namespace lumen::core::show;

// "Keep readable" on hard backgrounds (tests/data/backdrops, drawn by
// make_backdrops.py there): what is behind the words is measured so that
// bright rays, a cross, clouds and fireworks count against white words,
// which a mean luminance of the whole picture hid.
namespace {

QString backdrop(const char *name) { return QStringLiteral(LUMEN_BACKDROP_DIR "/") + QLatin1String(name); }

// SlideContent's rule for white words needing help (its "readable" judge).
bool whiteWordsNeedHelp(double luma, double busy) { return 1.05 / (luma + 0.05) < 4.5 || busy > 0.18; }

QVariantMap stats(const QImage &image, const QRectF &area)
{
    return SceneModel::backdropStats(QVariant::fromValue(image), area);
}

double value(const QVariantMap &map, const char *key) { return map.value(QLatin1String(key)).toDouble(); }

QQuickItem *find(QQuickItem *item, const QString &name)
{
    if (!item || item->objectName() == name)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *found = find(child, name))
            return found;
    }
    return nullptr;
}

const QRectF words(0.05, 0.05, 0.9, 0.9);

} // namespace

class TestBackdropMeasure : public QObject
{
    Q_OBJECT

    static QImage black()
    {
        QImage image(960, 540, QImage::Format_RGB32);
        image.fill(Qt::black);
        return image;
    }

    static Scene sceneWith(const Content &background, const QRectF &area)
    {
        static int sequence = 0;
        TextStyle style;
        style.safeArea = area;
        QJsonObject json = style.toJson();
        json.insert("size", 72);
        json.insert("colour", "#FFFFFFFF");
        Scene scene;
        scene.sequence = ++sequence;
        scene.layer(Layer::Background).content = background;
        scene.layer(Layer::Slide).content = Content::styledText(QStringLiteral("Amazing grace"), json);
        return scene;
    }

private slots:
    // A white stripe on black: bright when it is behind the words, nothing
    // when it is outside their area.
    void onlyBehindTheWords()
    {
        QImage image = black();
        QPainter(&image).fillRect(0, 380, 960, 60, Qt::white);
        const QRectF lower(0.05, 0.6, 0.9, 0.3); // rows 324 to 486
        const QVariantMap behind = stats(image, lower);
        QVERIFY(value(behind, "bright") > 0.9);
        QVERIFY(value(behind, "luma") < 0.5); // the mean alone would hide it
        QVERIFY(value(behind, "dark") < 0.01);
        QVERIFY(whiteWordsNeedHelp(SceneModel::backdropForWords(behind, Qt::white, false), value(behind, "busy")));

        const QVariantMap outside = stats(image, QRectF(0.05, 0.05, 0.9, 0.4));
        QVERIFY(value(outside, "bright") < 0.01);
        QVERIFY(value(outside, "busy") < 0.01);
        QVERIFY(!whiteWordsNeedHelp(SceneModel::backdropForWords(outside, Qt::white, false), value(outside, "busy")));
    }

    // Busy is local contrast: fine detail counts, a smooth ramp does not.
    void busyIsLocal()
    {
        QImage ramp(256, 144, QImage::Format_RGB32), checker(96, 54, QImage::Format_RGB32);
        for (int y = 0; y < ramp.height(); ++y)
            for (int x = 0; x < ramp.width(); ++x)
                ramp.setPixel(x, y, qRgb(x, x, x));
        for (int y = 0; y < checker.height(); ++y)
            for (int x = 0; x < checker.width(); ++x)
                checker.setPixel(x, y, (x / 2 + y / 2) % 2 ? 0xFFFFFFFF : 0xFF000000);
        QVERIFY(value(stats(ramp, {0, 0, 1, 1}), "busy") < 0.08);
        QVERIFY(value(stats(checker, {0, 0, 1, 1}), "busy") > 0.4);
    }

    // The one number SlideContent judges: the part hardest on these words.
    void theSideThatMatters()
    {
        const QVariantMap mixed{{"luma", 0.1}, {"bright", 0.7}, {"dark", 0.02}, {"busy", 0.1}};
        QCOMPARE(SceneModel::backdropForWords(mixed, Qt::white, false), 0.7);
        QCOMPARE(SceneModel::backdropForWords(mixed, QColor("#FFE066"), false), 0.7); // yellow is light
        QCOMPARE(SceneModel::backdropForWords(mixed, Qt::black, false), 0.02);
        // Choose for me, mostly dark: stays on white's side, and too close
        // to it to pass, so the words are helped.
        const double chosen = SceneModel::backdropForWords(mixed, Qt::white, true);
        QCOMPARE(chosen, 0.19);
        QVERIFY(whiteWordsNeedHelp(chosen, 0));
        const QVariantMap pale{{"luma", 0.8}, {"bright", 0.95}, {"dark", 0.05}, {"busy", 0.1}};
        QCOMPARE(SceneModel::backdropForWords(pale, Qt::white, true), 0.195);
        const QVariantMap night{{"luma", 0.02}, {"bright", 0.05}, {"dark", 0.0}, {"busy", 0.0}};
        QCOMPARE(SceneModel::backdropForWords(night, Qt::white, true), 0.05);
        QCOMPARE(SceneModel::backdropForWords({}, Qt::white, true), -1.0);
    }

    void hardBackgrounds_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<bool>("help");
        QTest::newRow("dark with bright rays") << backdrop("dark-rays.png") << true;
        QTest::newRow("cross and glow on purple and blue") << backdrop("cross-glow.png") << true;
        QTest::newRow("near white sky with clouds") << backdrop("white-sky.png") << true;
        QTest::newRow("fireworks") << backdrop("fireworks.png") << true;
        QTest::newRow("plain dark") << backdrop("plain-dark.png") << false;
    }

    // Through pictureStats, as a picture goes up, and on a real output.
    void hardBackgrounds()
    {
        QFETCH(QString, file);
        QFETCH(bool, help);
        QVERIFY(QImage(file).width() > 0);
        SceneModel model;
        const QVariantMap measured = model.pictureStats(file, words);
        const double luma = SceneModel::backdropForWords(measured, Qt::white, false);
        const double busy = value(measured, "busy");
        qInfo("mean %.3f bright %.3f dark %.3f busy %.3f", value(measured, "luma"), value(measured, "bright"),
              value(measured, "dark"), busy);
        QCOMPARE(whiteWordsNeedHelp(luma, busy), help);

        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(480, 270));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setScene(sceneWith(Content::image(file), words));
        QQuickItem *stack = find(output.window()->contentItem(), QStringLiteral("layerStack"));
        QVERIFY(stack);
        QTRY_COMPARE(stack->property("backdropLuma").toDouble(), luma);
        QCOMPARE(stack->property("backdropBusy").toDouble(), busy);
    }

    // A video is sampled behind the words only, twice a second.
    void videoBehindTheWords()
    {
        QString why;
        if (!lumen::test::gpuRendererAvailable(&why))
            QSKIP(qPrintable(why));
        OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(480, 270));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setScene(sceneWith(Content::video(backdrop("dark-rays.mp4"), true, 0.0), words));
        QQuickItem *stack = find(output.window()->contentItem(), QStringLiteral("layerStack"));
        QVERIFY(stack);
        // The rays, not the dark mean.
        QTRY_VERIFY_WITH_TIMEOUT(stack->property("backdropBright").toDouble() > 0.3, 10000);
        QVERIFY(whiteWordsNeedHelp(stack->property("backdropLuma").toDouble(),
                                   stack->property("backdropBusy").toDouble()));
        // Straight below the source, between two rays, it is dark: words there need
        // nothing, so only their own area was measured.
        output.setScene(sceneWith(Content::video(backdrop("dark-rays.mp4"), true, 0.0), QRectF(0.535, 0.8, 0.03, 0.2)));
        QTRY_VERIFY_WITH_TIMEOUT(stack->property("backdropBright").toDouble() < 0.18, 10000);
    }
};

QTEST_MAIN(TestBackdropMeasure)
#include "tst_backdrop_measure.moc"
