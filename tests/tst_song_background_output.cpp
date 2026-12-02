#include "operatorharness.h"

#include "lumen/core/render/renderlink.h"
#include "lumen/core/show/outputbridge.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

using namespace lumen;
using namespace lumen::core::render;
using namespace lumen::core::show;
using lumen::test::OperatorHarness;

// A picture dragged onto a song shows behind its words on the real output
// (a report from a real test: "setting backgrounds for songs did not work",
// the projector stayed black). The real operator window drives a real
// lumen-render process; the output's own picture is checked.
class TestSongBackgroundOutput : public QObject
{
    Q_OBJECT

    static int mediaRow(app::OperatorController &controller, const QString &title)
    {
        auto *model = qobject_cast<app::RowModel *>(controller.media());
        for (int row = 0; row < model->count(); ++row)
            if (model->get(row).value(QStringLiteral("title")).toString() == title)
                return row;
        return -1;
    }

    static bool near(QColor a, QColor b) { return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) < 40; }

private slots:
    void pictureDraggedOntoASongIsOnTheOutput()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));

        RenderLink::Options options;
        options.serverName = QStringLiteral("lumen-test-") + QUuid::createUuid().toString(QUuid::Id128).left(12);
        options.executable = QStringLiteral(LUMEN_RENDER_PATH);
        options.arguments = {QStringLiteral("--windowed"), QStringLiteral("--test-mode")};
        RenderLink link(options);
        auto started = link.start();
        QVERIFY2(started.ok(), started.ok() ? "" : qPrintable(started.error().message));
        OutputBridge bridge(ui.show, link);
        QVERIFY(bridge.attach().ok());

        // Named as people's pictures are: spaces, a date, brackets, an accent.
        QTemporaryDir pictures;
        const QString named = pictures.filePath(QStringLiteral("Screenshot From 2026-11-28 11-35-43 (Ẹ #1).png"));
        QVERIFY(QFile::copy(QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png"), named));
        ui.controller->importMedia({QUrl::fromLocalFile(named)});
        const int picture = mediaRow(*ui.controller, QStringLiteral("Screenshot From 2026-11-28 11-35-43 (Ẹ #1)"));
        QVERIFY(picture >= 0);
        QVERIFY(ui.click(QStringLiteral("planItem-2"))); // Amazing Grace
        QTRY_VERIFY(ui.item(QStringLiteral("slide-0")));
        QVERIFY(ui.click(QStringLiteral("libraryTab-2"))); // the Media tab
        QTRY_VERIFY(ui.item(QStringLiteral("mediaCard-%1").arg(picture)));
        // Dropped on the song's slides (where people drop it), then on Preview.
        QVERIFY(ui.drag(QStringLiteral("mediaCard-%1").arg(picture), QStringLiteral("slide-1")));
        QVERIFY2(ui.controller->itemHasOwnBackground(), "dropping on the song's slides set no background");
        QVERIFY(ui.controller->clearItemBackground());
        QVERIFY(ui.drag(QStringLiteral("mediaCard-%1").arg(picture), QStringLiteral("previewFrame")));
        QVERIFY(ui.controller->itemHasOwnBackground());
        QVERIFY(ui.controller->goLive(0));
        QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);

        // Wait until the output has drawn this scene, then look at it.
        const quint64 sequence = ui.show.scene().sequence;
        QDeadlineTimer deadline(5000);
        bool presented = false;
        while (!deadline.hasExpired() && !presented) {
            auto status = link.request({{"cmd", "status"}}, 1000);
            presented = status.ok() && quint64(status.value().value(QStringLiteral("presentedSequence")).toInteger()) >= sequence;
            if (!presented)
                QTest::qWait(50);
        }
        QVERIFY2(presented, "the output never drew the slide");
        QTest::qWait(300); // the picture loads asynchronously
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("output.png"));
        QImage frame;
        for (int attempt = 0; attempt < 10; ++attempt) {
            auto grabbed = link.request({{"cmd", "grab"}, {"path", path}}, 3000);
            QVERIFY2(grabbed.ok(), grabbed.ok() ? "" : qPrintable(grabbed.error().message));
            frame = QImage(path);
            if (!frame.isNull() && near(frame.pixelColor(int(frame.width() * 0.05), int(frame.height() * 0.3)), QColor(0xBE, 0xBE, 0xBE)))
                break;
            QTest::qWait(200);
        }
        QVERIFY(!frame.isNull());
        const QColor left = frame.pixelColor(int(frame.width() * 0.05), int(frame.height() * 0.3));
        const QColor right = frame.pixelColor(int(frame.width() * 0.95), int(frame.height() * 0.3));
        QVERIFY2(near(left, QColor(0xBE, 0xBE, 0xBE)), qPrintable(QStringLiteral("left %1").arg(left.name())));
        QVERIFY2(near(right, QColor(0x00, 0x00, 0xBF)), qPrintable(QStringLiteral("right %1").arg(right.name())));
        (void)link.quit();
    }
};

QTEST_MAIN(TestSongBackgroundOutput)
#include "tst_song_background_output.moc"
