#include "operatorharness.h"

#include "lumen/core/show/scene.h"

#include <QCoreApplication>
#include <QSettings>

using namespace lumen;
using namespace lumen::core::show;

// 0.4: live camera input as a media source (setting "Live camera input",
// off by default). Must pass with no camera on the machine.
class TestCamera : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_camera"));
        QSettings().remove(QStringLiteral("advanced"));
    }

    void cleanupTestCase() { QSettings().remove(QStringLiteral("advanced")); }

    void offByDefaultAndHidesTheUi()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        QVERIFY(!h.controller->liveCameraInput());
        // Refused with the setting off: nothing reaches the Media layer.
        QVERIFY(!h.controller->showCameraLive(QStringLiteral("Front camera")));
        QVERIFY(!h.controller->liveCameraMessage().isEmpty());
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());
        // A camera already on the Media layer: its Stop button stays hidden while off.
        h.show.setContent(Layer::Media, Content::video(QStringLiteral("camera:Front camera"), true, 0.0));
        QVERIFY(h.controller->liveCameraShown());
        h.settle();
        QQuickItem *stop = h.item(QStringLiteral("liveCameraStop"));
        QVERIFY(!stop || !stop->isVisible());
        h.controller->stopCameraLive();
        QVERIFY(!h.controller->liveCameraShown());
    }

    void noCameraGivesAMessage()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        // None on CI (the list is empty); a machine with a real camera still has no "Front camera".
        QVERIFY(!h.controller->cameras().contains(QStringLiteral("Front camera")));
        h.controller->setLiveCameraInput(true);
        QVERIFY(h.controller->liveCameraInput());
        QCOMPARE(QSettings().value(QStringLiteral("advanced/liveCameraInput")).toBool(), true);
        QVERIFY(!h.controller->showCameraLive(QStringLiteral("Front camera")));
        QVERIFY(h.controller->liveCameraMessage().contains(QStringLiteral("not connected")));
        QVERIFY(!h.controller->showCameraLive(QString()));
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());
        h.controller->setLiveCameraInput(false);
        QCOMPARE(QSettings().value(QStringLiteral("advanced/liveCameraInput")).toBool(), false);
    }

    void commandRoundTripsThroughSceneJson()
    {
        test::OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.controller->setLiveCameraInput(true);
        h.show.setContent(Layer::Media, Content::video(QStringLiteral("camera:Front camera"), true, 0.0));
        QVERIFY(h.controller->liveCameraShown());
        const auto round = sceneFromJson(toJson(h.show.scene()));
        QVERIFY(round.has_value());
        const Content &media = round->layer(Layer::Media).content;
        QCOMPARE(media.kind, Content::Kind::Video);
        QCOMPARE(media.videoPath, QStringLiteral("camera:Front camera"));
        QCOMPARE(media.volume, 0.0);
        QVERIFY(round->layer(Layer::Background).content.isEmpty());
        h.controller->stopCameraLive();
        QVERIFY(h.show.scene().layer(Layer::Media).content.isEmpty());
        h.controller->setLiveCameraInput(false);
    }
};

QTEST_MAIN(TestCamera)
#include "tst_camera.moc"
