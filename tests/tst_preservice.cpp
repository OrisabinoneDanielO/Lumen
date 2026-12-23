// The pre-service check (Plan menu, "Check before the service"): what it
// finds, how it says it, and the popover (offscreen).

#include "operatorharness.h"
#include "preservicecheck.h"

#include <QFile>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace lumen;
using namespace lumen::app;
using lumen::test::OperatorHarness;

namespace {

QVariantMap find(const QVariantList &results, const QString &idStart)
{
    for (const QVariant &v : results) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString().startsWith(idStart))
            return m;
    }
    return {};
}

ItemView songItem(const QString &title, bool withSlides = true)
{
    ItemView item;
    item.presentationId = title;
    item.kind = QStringLiteral("SONG");
    item.title = title;
    if (withSlides)
        item.slides.push_back(SlideView{});
    return item;
}

} // namespace

class TestPreService : public QObject
{
    Q_OBJECT

    static QString media(const char *name) { return QStringLiteral(LUMEN_MEDIA_DIR "/") + QLatin1String(name); }

    struct Window
    {
        std::unique_ptr<PreServiceCheck> check; // outlives the window
        OperatorHarness h;
    };

    static bool openPopover(Window &w)
    {
        if (!w.h.click(QStringLiteral("planMenuButton")))
            return false;
        if (!w.h.click(QStringLiteral("planPreServiceCheck")))
            return false;
        for (int i = 0; i < 150 && !w.h.item(QStringLiteral("preServicePopover")); ++i)
            QTest::qWait(20);
        w.h.settle();
        return w.h.item(QStringLiteral("preServicePopover")) != nullptr;
    }

private slots:
    void init() { QSettings().clear(); }

    void missingMediaFailsAndRowSelectsTheItem()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString picture = dir.filePath(QStringLiteral("welcome.png"));
        QVERIFY(QFile::copy(media("bars-720p.png"), picture));

        Window w;
        QString error;
        // The window must see the check before it loads, but the check needs the controller:
        // it reads it through a pointer that is filled in after load().
        OperatorController *controller = nullptr;
        PreServiceCheck::Inputs inputs;
        inputs.items = [&controller] { return controller ? controller->planItems() : nullptr; };
        w.check = std::make_unique<PreServiceCheck>(inputs);
        w.h.preServiceCheck = w.check.get();
        QVERIFY2(w.h.load(false, &error), qPrintable(error));
        controller = w.h.controller.get();

        QCOMPARE(controller->importMedia({QUrl::fromLocalFile(picture)}), QStringLiteral("1 imported"));
        int row = -1;
        auto *model = qobject_cast<RowModel *>(controller->media());
        for (int i = 0; i < model->rowCount(); ++i)
            if (model->get(i).value(QStringLiteral("title")).toString() == QLatin1String("welcome"))
                row = i;
        QVERIFY(row >= 0);
        QVERIFY(controller->addMediaToPlan(row));
        const int itemIndex = controller->planCount() - 1;

        // Present: no failure about files.
        w.check->run();
        QVERIFY(find(w.check->results(), QStringLiteral("files")).value(QStringLiteral("status")) == QLatin1String("ok"));

        // The library may keep its own copy: remove the file the item really uses.
        const ItemView &added = controller->planItems()->back();
        QVERIFY(!added.slides.empty());
        QVERIFY(QFile::remove(added.slides.front().mediaPath));
        QVERIFY(QFile::remove(picture) || !QFile::exists(picture));
        QVERIFY(openPopover(w));
        const QVariantMap missing = find(w.check->results(), QStringLiteral("file-"));
        QCOMPARE(missing.value(QStringLiteral("status")).toString(), QStringLiteral("fail"));
        QVERIFY(missing.value(QStringLiteral("title")).toString().contains(QLatin1String("welcome")));
        QCOMPARE(missing.value(QStringLiteral("itemIndex")).toInt(), itemIndex);
        QCOMPARE(w.check->overall(), QStringLiteral("fail"));

        // Clicking its row selects the plan item.
        controller->selectItem(0);
        QCOMPARE(controller->currentItem(), 0);
        int at = -1;
        for (int i = 0; i < w.check->results().size(); ++i)
            if (w.check->results().at(i).toMap().value(QStringLiteral("id")) == missing.value(QStringLiteral("id")))
                at = i;
        QVERIFY(at >= 0);
        QVERIFY(w.h.item(QStringLiteral("preServicePopover")));
        QVERIFY2(w.h.item(QStringLiteral("preServiceRow-%1").arg(at)), qPrintable(QString::number(at)));
        QVERIFY(w.h.click(QStringLiteral("preServiceRowClick-%1").arg(at)));
        QTRY_COMPARE(controller->currentItem(), itemIndex);
    }

    void allPresentIsOk()
    {
        QTemporaryDir dir;
        const QString picture = dir.filePath(QStringLiteral("a.png"));
        QVERIFY(QFile::copy(media("bars-720p.png"), picture));
        std::vector<ItemView> items{songItem(QStringLiteral("Amazing Grace"))};
        SlideView slide;
        slide.mediaKind = QStringLiteral("image");
        slide.mediaPath = picture;
        ItemView pic;
        pic.presentationId = QStringLiteral("p");
        pic.kind = QStringLiteral("MEDIA");
        pic.title = QStringLiteral("Picture");
        pic.slides.push_back(slide);
        items.push_back(pic);

        PreServiceCheck::Inputs in;
        in.items = [&items] { return &items; };
        in.fontInstalled = [](const QString &) { return true; };
        PreServiceCheck check(in);
        check.run();
        QCOMPARE(check.problems(), 0);
        QCOMPARE(check.overall(), QStringLiteral("ok"));
        QCOMPARE(find(check.results(), QStringLiteral("files")).value(QStringLiteral("status")).toString(), QStringLiteral("ok"));
        QCOMPARE(find(check.results(), QStringLiteral("slides")).value(QStringLiteral("status")).toString(), QStringLiteral("ok"));
    }

    void songWithoutSlidesFails()
    {
        std::vector<ItemView> items{songItem(QStringLiteral("Empty"), false)};
        PreServiceCheck::Inputs in;
        in.items = [&items] { return &items; };
        PreServiceCheck check(in);
        check.run();
        const QVariantMap row = find(check.results(), QStringLiteral("slides-"));
        QCOMPARE(row.value(QStringLiteral("status")).toString(), QStringLiteral("fail"));
        QVERIFY(row.value(QStringLiteral("title")).toString().contains(QLatin1String("Empty")));
    }

    void missingFontWarns()
    {
        std::vector<ItemView> items{songItem(QStringLiteral("Grace"))};
        items[0].style = core::show::TextStyle{};
        items[0].style->font = QStringLiteral("Papyrus Deluxe");
        PreServiceCheck::Inputs in;
        in.items = [&items] { return &items; };
        in.fontInstalled = [](const QString &font) { return font != QLatin1String("Papyrus Deluxe"); };
        PreServiceCheck check(in);
        check.run();
        const QVariantMap row = find(check.results(), QStringLiteral("font-"));
        QCOMPARE(row.value(QStringLiteral("status")).toString(), QStringLiteral("warn"));
        QVERIFY(row.value(QStringLiteral("detail")).toString().contains(QLatin1String("Papyrus Deluxe")));
        QCOMPARE(row.value(QStringLiteral("itemIndex")).toInt(), 0);
        QCOMPARE(check.overall(), QStringLiteral("warn"));
    }

    void outputsAndScreens()
    {
        PreServiceCheck::Output main;
        main.name = QStringLiteral("Main");
        main.on = true;
        main.screen = -1;
        PreServiceCheck::Output stage;
        stage.name = QStringLiteral("Stage");
        stage.on = true;
        stage.screen = 0;
        stage.onOperatorScreen = true;
        PreServiceCheck::Output stream;
        stream.name = QStringLiteral("Stream");
        stream.on = true;
        stream.needsScreen = false;
        PreServiceCheck::Inputs in;
        in.outputs = [&] { return QList<PreServiceCheck::Output>{main, stage, stream}; };
        PreServiceCheck check(in);
        check.run();
        QCOMPARE(find(check.results(), QStringLiteral("output-main")).value(QStringLiteral("status")).toString(), QStringLiteral("fail"));
        QCOMPARE(find(check.results(), QStringLiteral("output-stage")).value(QStringLiteral("status")).toString(), QStringLiteral("warn"));
        QCOMPARE(find(check.results(), QStringLiteral("output-stream")).value(QStringLiteral("status")).toString(), QStringLiteral("ok"));

        main.screen = 1;
        main.onOperatorScreen = false;
        main.lost = true;
        check.run();
        QCOMPARE(find(check.results(), QStringLiteral("output-main")).value(QStringLiteral("status")).toString(), QStringLiteral("fail"));
        main.lost = false;
        check.run();
        QCOMPARE(find(check.results(), QStringLiteral("output-main")).value(QStringLiteral("status")).toString(), QStringLiteral("ok"));
    }

    void renderDiskVideoAndBackup()
    {
        int render = 1;
        PreServiceCheck::Inputs in;
        in.renderState = [&render] { return render; };
        in.libraryFolder = [] { return QStringLiteral("/library"); };
        qint64 free = qint64(50) << 30;
        in.freeBytes = [&free](const QString &) { return free; };
        auto decode = Diagnostics::VideoDecode::Hardware;
        in.videoDecode = [&decode] { return decode; };
        in.backupsAvailable = [] { return true; };
        QDateTime last = QDateTime::currentDateTimeUtc().addSecs(-3600);
        in.lastBackup = [&last] { return last; };
        PreServiceCheck check(in);
        check.run();
        QCOMPARE(check.problems(), 0);
        QCOMPARE(find(check.results(), QStringLiteral("render")).value(QStringLiteral("status")).toString(), QStringLiteral("ok"));

        render = 0;
        free = 100 << 20;
        decode = Diagnostics::VideoDecode::Unknown;
        last = QDateTime::currentDateTimeUtc().addDays(-9);
        check.run();
        QCOMPARE(find(check.results(), QStringLiteral("render")).value(QStringLiteral("status")).toString(), QStringLiteral("fail"));
        QCOMPARE(find(check.results(), QStringLiteral("disk")).value(QStringLiteral("status")).toString(), QStringLiteral("warn"));
        QCOMPARE(find(check.results(), QStringLiteral("video")).value(QStringLiteral("status")).toString(), QStringLiteral("warn"));
        QVERIFY(find(check.results(), QStringLiteral("video")).value(QStringLiteral("detail")).toString().contains(QLatin1String("Play a video")));
        QCOMPARE(find(check.results(), QStringLiteral("backup")).value(QStringLiteral("status")).toString(), QStringLiteral("warn"));
    }

    void popoverFitsASmallWindow()
    {
        std::vector<ItemView> items;
        for (int i = 0; i < 40; ++i)
            items.push_back(songItem(QStringLiteral("Song with no words number %1").arg(i), false));
        Window w;
        PreServiceCheck::Inputs in;
        in.items = [&items] { return &items; };
        w.check = std::make_unique<PreServiceCheck>(in);
        w.h.preServiceCheck = w.check.get();
        QString error;
        QVERIFY2(w.h.load(false, &error), qPrintable(error));
        w.h.window->resize(1024, 697);
        QTest::qWait(50);
        QVERIFY(openPopover(w));
        QQuickItem *popover = w.h.item(QStringLiteral("preServicePopover"));
        const QRectF r = popover->mapRectToScene(QRectF(0, 0, popover->width(), popover->height()));
        QVERIFY2(r.left() >= 0 && r.top() >= 0 && r.right() <= 1024 && r.bottom() <= 697,
                 qPrintable(QStringLiteral("popover at %1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
        QQuickItem *list = w.h.item(QStringLiteral("preServiceList"));
        QVERIFY2(list->property("contentHeight").toReal() > list->height(), qPrintable(QStringLiteral("content %1 list %2 popover %3").arg(list->property("contentHeight").toReal()).arg(list->height()).arg(popover->height())));
        // "Check again" and the close button are inside it too.
        for (const char *name : {"preServiceAgain", "preServiceClose"}) {
            QQuickItem *it = w.h.item(QString::fromLatin1(name));
            QVERIFY(it);
            const QRectF b = it->mapRectToScene(QRectF(0, 0, it->width(), it->height()));
            QVERIFY2(b.left() >= 0 && b.right() <= 1024 && b.bottom() <= 697, name);
        }
        QVERIFY(w.h.click(QStringLiteral("preServiceClose")));
        QTRY_VERIFY(!w.h.item(QStringLiteral("preServicePopover")));
    }
};

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
    QGuiApplication::setApplicationName(QStringLiteral("tst_preservice"));
    TestPreService test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_preservice.moc"
