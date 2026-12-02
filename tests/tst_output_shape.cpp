#include "outputwindow.h"
#include "rendercheck.h"

#include "lumen/core/show/layouts.h"

#include <QGuiApplication>
#include <QImage>
#include <QJSValue>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

using lumen::render::OutputWindow;
using namespace lumen::core::show;
using namespace lumen::test;

// Outputs that are not 16:9 (a church's 5:4 projector, 1280 x 1024): slides
// use the screen's own shape, never stretched; side by side scripture is laid
// out again for it with large text and readable copyright lines. Pictures
// and videos fit, fill or stretch as the operator chose.
class TestOutputShape : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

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
    static QQuickItem *find(OutputWindow &output, const QString &name)
    {
        return find(output.window()->contentItem(), name);
    }
    // The item's rectangle in the window.
    static QRectF box(QQuickItem *item)
    {
        return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    }
    // The size text is drawn at (after any shrinking to fit).
    static int drawnSize(QQuickItem *text)
    {
        return text->property("fontInfo").value<QJSValue>().property("pixelSize").toInt();
    }

    static TextStyle scriptureStyle()
    {
        TextStyle style;
        style.maxSize = 64;
        style.minSize = 36;
        style.footerSize = 28;
        return style;
    }

    static QJsonArray sideBySide()
    {
        return sideBySideLayout(
            scriptureStyle(),
            QStringLiteral("For God so loved the world, that he gave his only begotten Son, that whosoever believeth in him should not perish, but have everlasting life."),
            QStringLiteral("John 3:16 (KJV)"), QStringLiteral("King James Version. Public domain."),
            QStringLiteral("“Nítorí Ọlọ́run fẹ́ aráyé tó bẹ́ẹ̀ gẹ́ẹ́, tí ó fi ọmọ rẹ̀ kan ṣoṣo fún ni, kí ẹnikẹ́ni tí ó bá gbà á gbọ́, má bà á ṣègbé, ṣùgbọ́n kí ó lè ní ìyè àìnípẹ̀kun."),
            QStringLiteral("Johanu 3:16 (Yorùbá)"),
            QStringLiteral("Yoruba Bible. Copyright © 2009, 2017 Biblica, Inc. CC BY-SA 4.0."));
    }

    static std::unique_ptr<OutputWindow> output(QSize size)
    {
        auto window = std::make_unique<OutputWindow>();
        if (!window->create())
            return nullptr;
        window->place(QGuiApplication::primaryScreen(), false, size);
        if (!QTest::qWaitForWindowExposed(window->window()))
            return nullptr;
        return window;
    }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    // Laid out again for 5:4: the canvas is 1350 x 1080, every caption and
    // credit stays a readable size, and nothing overlaps.
    void sideBySideLaidOutForTheCanvas()
    {
        const QJsonArray wide = sideBySide();
        const auto tall = reflowComposed(wide, canvasFor(QSizeF(1280, 1024)));
        QVERIFY(tall);
        QCOMPARE(canvasFor(QSizeF(1280, 1024)), QSizeF(1350, 1080));
        QCOMPARE(tall->size(), wide.size());
        const auto frame = [](const QJsonArray &e, int i) {
            const QJsonArray f = e.at(i).toObject().value("frame").toArray();
            return QRectF(f[0].toDouble(), f[1].toDouble(), f[2].toDouble(), f[3].toDouble());
        };
        for (int i = 0; i < tall->size(); ++i) {
            QVERIFY2(QRectF(0, 0, 1350, 1080).contains(frame(*tall, i)), qPrintable(QString::number(i)));
            const QJsonObject style = tall->at(i).toObject().value("style").toObject();
            if (i >= 4) // the credits
                QVERIFY(style.value("size").toInt() >= minimumCreditSize && style.value("minSize").toInt() >= minimumCreditSize);
        }
        // Passage, then its reference, then its credit, in each column.
        for (int column : {0, 1}) {
            QVERIFY(frame(*tall, column).bottom() <= frame(*tall, column + 2).top());
            QVERIFY(frame(*tall, column + 2).bottom() <= frame(*tall, column + 4).top() + 0.5);
        }
        // Not made in the editor's way: editor slides are left as designed.
        QVERIFY(!reflowComposed(QJsonArray{QJsonObject{{"type", "shape"}}}, QSizeF(1350, 1080)));
        // An unknown size or credits as before at 1920 x 1080 (the default).
        QCOMPARE(sideBySideLayout(scriptureStyle(), "a", "b", "c", "d", "e", "f"),
                 sideBySideLayout(scriptureStyle(), "a", "b", "c", "d", "e", "f", referenceSize));
    }

    // On the 5:4 output itself: large text that uses the whole screen
    // (bigger than shrinking the 16:9 slide to fit would give), not cut or
    // overlapping, credits at least 22 px (1080p).
    void sideBySideOnA5by4Output()
    {
        auto out = output(QSize(1280, 1024));
        QVERIFY(out);
        QCOMPARE(out->window()->size(), QSize(1280, 1024));
        Scene scene;
        scene.sequence = 1;
        const QJsonArray elements = sideBySide();
        scene.layer(Layer::Slide).content = Content::composed(elements);
        out->setScene(scene);
        QTRY_COMPARE(out->visibleTexts("elementText-").size(), 6);
        const double unit = 1024.0 / 1080.0;
        const int designed = elements.at(0).toObject().value("style").toObject().value("size").toInt();
        for (int column : {0, 1}) {
            QQuickItem *passage = find(*out, QStringLiteral("elementText-%1").arg(column));
            QQuickItem *reference = find(*out, QStringLiteral("elementText-%1").arg(column + 2));
            QQuickItem *credit = find(*out, QStringLiteral("elementText-%1").arg(column + 4));
            QVERIFY(passage && reference && credit);
            // Bigger than the 16:9 slide letterboxed (2/3 of its size).
            QVERIFY2(drawnSize(passage) > designed * 1280.0 / 1920.0 * 1.05,
                     qPrintable(QStringLiteral("%1 vs %2").arg(drawnSize(passage)).arg(designed)));
            // The words fit their box and the reference is under them.
            QVERIFY2(passage->property("contentHeight").toDouble() <= passage->height() + 2,
                     qPrintable(QStringLiteral("%1 > %2").arg(passage->property("contentHeight").toDouble()).arg(passage->height())));
            QVERIFY(box(passage).bottom() <= box(reference).top() + 1);
            QVERIFY(box(reference).bottom() <= box(credit).top() + 1);
            // Copyright lines readable: not below 22 px at 1080p.
            QVERIFY2(drawnSize(credit) >= std::floor(minimumCreditSize * unit),
                     qPrintable(QString::number(drawnSize(credit))));
            QVERIFY(credit->property("contentHeight").toDouble() <= credit->height() + 2);
            QVERIFY(QRectF(0, 0, 1280, 1024).contains(box(credit)));
        }
        // The columns span the screen's width (its own safe area).
        QQuickItem *right = find(*out, QStringLiteral("elementText-1"));
        QVERIFY(box(right).right() > 1280 * 0.9);
        QVERIFY(find(*out, QStringLiteral("elementText-0"))->x() < 1280 * 0.1);
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty()) {
            QTest::qWait(200);
            QVERIFY(out->grab().save(dir + QStringLiteral("/scripture-side-by-side-5x4.png")));
        }
    }

    // A slide made in the editor keeps its design on a 5:4 screen: scaled by
    // one factor (a square stays square), centred; its background covers
    // the whole screen.
    void editorSlideNotStretched()
    {
        auto out = output(QSize(1280, 1024));
        QVERIFY(out);
        const QJsonArray elements{
            QJsonObject{{"type", "shape"}, {"frame", QJsonArray{0, 0, 1920, 1080}},
                        {"style", QJsonObject{{"fill", "#14213D"}, {"role", "background"}}}},
            QJsonObject{{"type", "shape"}, {"frame", QJsonArray{760, 340, 400, 400}}, {"style", QJsonObject{{"fill", "#E0A020"}}}},
            QJsonObject{{"type", "text"}, {"frame", QJsonArray{100, 100, 800, 200}}, {"text", "Welcome"},
                        {"style", QJsonObject{{"size", 96}, {"colour", "#FFFFFF"}}}},
        };
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content = Content::composed(elements);
        out->setScene(scene);
        QTRY_VERIFY(find(*out, QStringLiteral("element-1-shape")));
        const double unit = 1280.0 / 1920.0;
        const QRectF background = box(find(*out, QStringLiteral("element-0-shape")));
        QCOMPARE(background, QRectF(0, 0, 1280, 1024));
        const QRectF square = box(find(*out, QStringLiteral("element-1-shape")));
        QCOMPARE(square.width(), square.height());
        QCOMPARE(square.width(), 400 * unit);
        QCOMPARE(square.center(), QPointF(640, 512)); // centred, as designed
        QQuickItem *text = find(*out, QStringLiteral("elementText-2"));
        QCOMPARE(text->property("font").value<QFont>().pixelSize(), qRound(96 * unit));
        QCOMPARE(box(text).width() / box(text).height(), 800.0 / 200.0);
        // The background colour reaches the top and bottom of the screen.
        const QImage frame = out->grab();
        QVERIFY(near(frame.pixelColor(4, 4), QColor(0x14, 0x21, 0x3D), 4));
        QVERIFY(near(frame.pixelColor(4, frame.height() - 4), QColor(0x14, 0x21, 0x3D), 4));
    }

    // Fit (letterboxed), Fill (cropped) or Stretch, on a square output: a
    // 16:9 picture, red at its left edge, green elsewhere.
    void pictureSizes_data()
    {
        QTest::addColumn<QString>("fit");
        QTest::addColumn<QString>("layer");
        QTest::addColumn<int>("mode");      // the Image's fillMode
        QTest::addColumn<QColor>("corner"); // top left
        const QColor black(Qt::black), red(Qt::red), green(Qt::green);
        QTest::newRow("media, default: fit") << QString() << "media" << int(0 + 1) << black;
        QTest::newRow("background, default: fill") << QString() << "background" << 2 << green;
        QTest::newRow("fit") << "fit" << "media" << 1 << black;
        QTest::newRow("fill") << "fill" << "media" << 2 << green;
        QTest::newRow("stretch") << "stretch" << "media" << 0 << red;
        QTest::newRow("background fit") << "fit" << "background" << 1 << black;
    }
    void pictureSizes()
    {
        QFETCH(QString, fit);
        QFETCH(QString, layer);
        QFETCH(int, mode);
        QFETCH(QColor, corner);
        const QString path = m_dir.filePath(QStringLiteral("wide.png"));
        if (!QFileInfo::exists(path)) {
            QImage picture(1600, 900, QImage::Format_RGB32);
            picture.fill(Qt::green);
            for (int y = 0; y < 900; ++y)
                for (int x = 0; x < 120; ++x)
                    picture.setPixelColor(x, y, Qt::red);
            QVERIFY(picture.save(path));
        }
        auto out = output(QSize(400, 400));
        QVERIFY(out);
        Scene scene;
        scene.sequence = 1;
        Content picture = Content::image(path);
        picture.fit = fit;
        scene.layer(layer == QLatin1String("media") ? Layer::Media : Layer::Background).content = picture;
        out->setScene(scene);
        QQuickItem *image = nullptr;
        QTRY_VERIFY((image = find(*out, QStringLiteral("slideImage"))) && image->property("status").toInt() == 1);
        QCOMPARE(image->property("fillMode").toInt(), mode); // Stretch 0, PreserveAspectFit 1, PreserveAspectCrop 2
        QTRY_VERIFY2(near(out->grab().pixelColor(4, 4), corner, 8),
                     qPrintable(out->grab().pixelColor(4, 4).name()));
    }

    // Changing only the size of a picture on air changes it at once, in
    // place (no second copy fading).
    void sizeChangesInPlace()
    {
        auto out = output(QSize(400, 400));
        QVERIFY(out);
        out->setManualClock(true);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Media).content = Content::image(QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png"));
        scene.layer(Layer::Media).transition = Transition::fade(500);
        out->setScene(scene);
        out->advanceClock(600);
        ++scene.sequence;
        scene.layer(Layer::Media).content.fit = QStringLiteral("stretch");
        out->setScene(scene);
        QQuickItem *image = find(*out, QStringLiteral("slideImage"));
        QVERIFY(image);
        QCOMPARE(image->property("fillMode").toInt(), 0);
        QVERIFY(!find(*out, QStringLiteral("layerPrevious-media"))); // nothing fading out
    }

    void sizeTravelsInTheScene()
    {
        Content video = Content::video(QStringLiteral("/v.mp4"), true, 1.0);
        video.fit = QStringLiteral("stretch");
        const auto back = contentFromJson(contentToJson(video));
        QVERIFY(back);
        QCOMPARE(back->fit, QStringLiteral("stretch"));
        QCOMPARE(*back, video);
        Content image = Content::image(QStringLiteral("/p.png"));
        QVERIFY(!contentToJson(image).contains("fit")); // unset: the layer's way
        QJsonObject odd = contentToJson(image);
        odd.insert("fit", "zoom");
        QCOMPARE(contentFromJson(odd)->fit, QString()); // unknown: the layer's way
    }
};

QTEST_MAIN(TestOutputShape)
#include "tst_output_shape.moc"
