#include "operatorharness.h"
#include "outputwindow.h"
#include "themes.h"

#include "lumen/core/show/textstyle.h"

#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace lumen;
using namespace lumen::core::show;
using lumen::render::OutputWindow;
using lumen::test::OperatorHarness;

// 0.3.2: fonts installed on this PC in themes, and files in folders with
// spaces, accents and non-Latin letters (and Windows-style paths).
class TestFontsPaths : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<OutputWindow> m_output;
    quint64 m_sequence = 0;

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

    static QString systemFamily()
    {
        for (const QString &family : QFontDatabase::families()) {
            if (!family.startsWith(u'.') && !family.startsWith(QLatin1String("Noto Sans"))
                && !family.startsWith(QLatin1String("Noto Serif")))
                return family;
        }
        return {};
    }

    QString bodyFamily(const TextStyle &style)
    {
        Scene scene;
        scene.sequence = ++m_sequence;
        scene.layer(Layer::Background).content = Content::fill(Qt::black);
        scene.layer(Layer::Slide).content = Content::styledText(QStringLiteral("Hello"), app::styleWithSize(style, 72), QString());
        m_output->setScene(scene);
        QQuickTest::qWaitForPolish(m_output->window());
        m_output->grab();
        QQuickItem *body = nullptr;
        for (int i = 0; i < 40 && !body; ++i) {
            QTest::qWait(50);
            body = find(m_output->window()->contentItem(), QStringLiteral("bodyText"));
        }
        return body ? body->property("font").value<QFont>().family() : QString();
    }

    static QString copyTo(const QString &folder, const QString &name, const QString &from)
    {
        QDir().mkpath(folder);
        const QString to = folder + u'/' + name;
        QFile::remove(to);
        return QFile::copy(from, to) ? to : QString();
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_fonts_paths"));
        QSettings().remove(QStringLiteral("camera"));
        registerOutputFonts();
    }
    void init()
    {
        m_output = std::make_unique<OutputWindow>();
        QVERIFY(m_output->create());
        m_output->place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(m_output->window()));
    }
    void cleanup() { m_output.reset(); }

    void fontListHasBundledFirstThenThisPc()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        const QStringList fonts = h.themes->fonts();
        QCOMPARE(fonts.value(0), QStringLiteral("Noto Sans"));
        QCOMPARE(fonts.value(1), QStringLiteral("Noto Serif"));
        QCOMPARE(fonts.count(QStringLiteral("Noto Sans")), 1);
        QCOMPARE(QSet<QString>(fonts.begin(), fonts.end()).size(), fonts.size());
        for (const QString &f : fonts)
            QVERIFY(!f.startsWith(u'.'));
        const QString system = systemFamily();
        if (system.isEmpty())
            QSKIP("no system font installed");
        QVERIFY2(fonts.contains(system), qPrintable(system));
        const QVariantList rows = h.themes->fontList();
        QCOMPARE(rows.value(0).toMap().value("group").toString(), QStringLiteral("bundled"));
        QCOMPARE(rows.value(2).toMap().value("group").toString(), QStringLiteral("system"));
    }

    void pickingASystemFontStylesTheOutput()
    {
        const QString system = systemFamily();
        if (system.isEmpty())
            QSKIP("no system font installed");
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.themes->select(0);
        h.themes->setStyleValue("font", system);
        QCOMPARE(h.themes->style().value("font").toString(), system);
        QVERIFY(!h.themes->fontMissing());
        QCOMPARE(bodyFamily(h.themes->editing().style), system);
    }

    void missingFontWarnsAndFallsBackToNotoSans()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        QVERIFY(h.click("libraryTab-4"));
        QVERIFY(h.click("theme-0"));
        h.themes->setStyleValue("font", QStringLiteral("Zzyzx Imaginary Sans"));
        QVERIFY(h.themes->fontMissing());
        h.settle();
        QQuickItem *warning = h.item("themeFontMissing");
        QVERIFY(warning);
        QTRY_VERIFY(warning->isVisible());
        QVERIFY(warning->property("text").toString().contains(QLatin1String("Zzyzx Imaginary Sans")));
        QCOMPARE(bodyFamily(h.themes->editing().style), QStringLiteral("Noto Sans"));
    }

    void songPictureAndVideoFromOddPaths()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString folder = tmp.filePath(QStringLiteral("Música Ñandú/詩篇 23"));
        QDir().mkpath(folder);
        {
            QFile song(folder + QStringLiteral("/詩篇 23.txt"));
            QVERIFY(song.open(QIODevice::WriteOnly));
            song.write("Title: \xE8\xA9\xA9\xE7\xAF\x87 23\n\nThe Lord is my shepherd\nI shall not want\n");
        }
        const QString dir = QStringLiteral(LUMEN_MEDIA_DIR);
        const QString picture = copyTo(folder, QStringLiteral("Foto Árbol.png"), dir + QStringLiteral("/bars-720p.png"));
        const QString clip = copyTo(folder, QStringLiteral("Vídeo こんにちは.mp4"),
                                    dir + QStringLiteral("/clip-360p-h264.mp4"));
        QVERIFY(!picture.isEmpty() && !clip.isEmpty());

        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));

        // Song, from the folder as Windows would hand it over.
        const auto report = h.songs->importFiles({QDir::toNativeSeparators(folder)});
        QVERIFY2(report.imported == 1, qPrintable(report.messages.join(u'\n')));

        // Picture and video: imported, thumbnails made, length read.
        QCOMPARE(h.controller->importMedia({QUrl::fromLocalFile(picture), QUrl::fromLocalFile(clip)}),
                 QStringLiteral("2 imported"));
        const auto rows = h.media->list();
        QVERIFY(rows.ok());
        QCOMPARE(rows.value().size(), std::size_t(2));
        for (const auto &row : rows.value()) {
            QVERIFY2(QFile::exists(row.thumbnail), qPrintable(row.title));
            QVERIFY(QFile::exists(row.path));
            if (row.kind == QLatin1String("video"))
                QVERIFY2(std::abs(row.durationMs - 3000) < 200, qPrintable(QString::number(row.durationMs)));
        }

        // The output shows the picture and plays the video from those paths.
        Scene scene;
        scene.sequence = ++m_sequence;
        scene.layer(Layer::Background).content = Content::image(picture);
        m_output->setScene(scene);
        QQuickTest::qWaitForPolish(m_output->window());
        QTest::qWait(300);
        const QImage frame = m_output->grab();
        QVERIFY(!frame.isNull());
        QSet<QRgb> colours;
        for (int y = 0; y < frame.height(); y += 20) {
            for (int x = 0; x < frame.width(); x += 20)
                colours.insert(frame.pixel(x, y));
        }
        QVERIFY2(colours.size() > 3, "the picture was not drawn");

        scene.sequence = ++m_sequence;
        scene.layer(Layer::Background).content = Content::fill(Qt::black);
        scene.layer(Layer::Media).content = Content::video(clip, false, 0.0);
        m_output->setScene(scene);
        QTRY_VERIFY_WITH_TIMEOUT(m_output->videoPosition().value("playing").toBool()
                                     && m_output->videoPosition().value("positionMs").toInteger() > 100,
                                 8000);
        QVERIFY(m_output->videoErrors().isEmpty());
        QCOMPARE(m_output->videoPosition().value("path").toString(), clip);
    }
};

QTEST_MAIN(TestFontsPaths)
#include "tst_fonts_paths.moc"
