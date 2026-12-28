#include "operatorharness.h"
#include "outputwindow.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/scene.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTime>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::show;
using namespace lumen::core::data;

// 0.3.3: the announcement loop (a plan item that cycles by itself) and the
// operator's private notes (stage display and Live panel only).
class TestLoopNotes : public QObject
{
    Q_OBJECT

    std::unique_ptr<test::OperatorHarness> m_ui;

    QString onAir() const
    {
        const Content &content = m_ui->show.scene().layer(Layer::Slide).content;
        return content.kind == Content::Kind::Text ? content.text : QString();
    }

    void open()
    {
        m_ui = std::make_unique<test::OperatorHarness>();
        QString error;
        QVERIFY2(m_ui->load(false, &error), qPrintable(error));
    }

    // "[Sermon title]" in the sample plan: three slides.
    static constexpr int sermon = 7;
    static constexpr int announcements = 5;

    QString idOf(const QString &title)
    {
        auto all = Repository<Presentation>(m_ui->database()).list();
        for (const Presentation &p : all.ok() ? all.value() : std::vector<Presentation>{})
            if (p.title == title)
                return p.id;
        return {};
    }

    // The announcements' first slide becomes a video (a file in the test data).
    QString addVideoToFirstSlide()
    {
        const QString path = QStringLiteral(LUMEN_MEDIA_DIR "/colours-2s.mp4");
        auto library = Repository<Library>(m_ui->database()).list();
        auto asset = Repository<MediaAsset>(m_ui->database())
                         .create({.libraryId = library.value().front().id, .filePath = path, .durationMs = 2000});
        auto groups = Repository<Group>(m_ui->database()).listChildren(idOf(QStringLiteral("Announcements")));
        auto slides = Repository<Slide>(m_ui->database()).listChildren(groups.value().front().id);
        auto element = Repository<Element>(m_ui->database())
                           .create({.slideId = slides.value().front().id, .type = ElementType::Video,
                                    .frame = QRectF(0, 0, 1920, 1080), .mediaAssetId = asset.value().id});
        m_ui->controller->refreshAfterEdit();
        return path;
    }

    static QJsonObject videoStatus(const QString &path, qint64 position, qint64 duration, bool playing = true)
    {
        return {{"videoPosition", QJsonObject{{"path", path}, {"positionMs", position}, {"durationMs", duration},
                                              {"playing", playing}}}};
    }

private slots:
    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("^(?!Populating font family aliases took |PulseAudioService: ).*"))); }

    // A slide's own transition (the editor's SLIDE TRANSITION) is used when it
    // goes live, however it is sent; one without ("Live panel's choice") uses the
    // Live panel's choice.
    void aSlidesOwnTransitionIsUsed()
    {
        open();
        // The sermon's second slide: fade, as the editor saves it.
        auto groups = Repository<Group>(m_ui->database()).listChildren(idOf(QStringLiteral("[Sermon title]")));
        QVERIFY(groups.ok() && !groups.value().empty());
        std::vector<Slide> all;
        for (const Group &group : groups.value()) {
            const auto found = Repository<Slide>(m_ui->database()).listChildren(group.id);
            QVERIFY(found.ok());
            all.insert(all.end(), found.value().begin(), found.value().end());
        }
        QVERIFY(all.size() >= 3);
        all[1].transition = {{"kind", "fade"}, {"durationMs", 500}};
        QVERIFY(Repository<Slide>(m_ui->database()).update(all[1]).ok());
        m_ui->controller->refreshAfterEdit();

        auto *controller = m_ui->controller.get();
        controller->setTransition(QStringLiteral("cut"));
        const auto slideLayer = [this] { return m_ui->show.scene().layer(Layer::Slide).transition; };
        const auto mediaLayer = [this] { return m_ui->show.scene().layer(Layer::Media).transition; };
        controller->selectItem(sermon);
        QVERIFY(controller->goLive(0));
        QCOMPARE(slideLayer(), Transition::cut());

        QSignalSpy changes(&m_ui->show, &ShowController::sceneChanged);
        QVERIFY(controller->next());
        QCOMPARE(changes.count(), 1); // the slide and its transition together
        QCOMPARE(slideLayer(), Transition::fade(500));
        QCOMPARE(mediaLayer(), Transition::cut());
        QVERIFY(controller->next()); // one without its own
        QCOMPARE(slideLayer(), Transition::cut());
        QVERIFY(controller->previous());
        QCOMPARE(slideLayer(), Transition::fade(500));

        // Clearing is the Live panel's way.
        controller->clearLayer(QStringLiteral("slide"));
        QCOMPARE(slideLayer(), Transition::cut());
        QVERIFY(controller->goLive(1));
        controller->clearAll();
        QCOMPARE(slideLayer(), Transition::cut());

        // And a choice other than Cut comes back after it.
        controller->setTransition(QStringLiteral("wipe"));
        QVERIFY(controller->goLive(1));
        QCOMPARE(slideLayer(), Transition::fade(500));
        QVERIFY(controller->goLive(2));
        QCOMPARE(slideLayer(), Transition::of(TransitionKind::Wipe, controller->transitionMs()));
        controller->setTransition(QStringLiteral("cut"));
    }

    // A loop: 8 s a slide unless the operator chose another, each slide for its
    // time, round and round.
    void loopAdvancesOnTime()
    {
        open();
        m_ui->controller->selectItem(sermon);
        QCOMPARE(m_ui->controller->shownAutoAdvance(), 0);
        QVERIFY(!m_ui->controller->loopRunning());
        QVERIFY(m_ui->controller->startLoop());
        QCOMPARE(m_ui->controller->shownAutoAdvance(), 8); // the default
        QVERIFY(m_ui->controller->loopRunning());
        QCOMPARE(m_ui->controller->loopStatus(), QStringLiteral("Looping · next in 8 s"));
        m_ui->controller->stopLoop();
        QVERIFY(!m_ui->controller->loopRunning());
        QCOMPARE(m_ui->controller->loopStatus(), QString());

        m_ui->controller->setShownAutoAdvance(1);
        QVERIFY(m_ui->controller->startLoop());
        QCOMPARE(onAir(), QStringLiteral("[Sermon title]"));
        QVERIFY(m_ui->controller->loopStatus().startsWith(QStringLiteral("Looping · next in ")));
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Point 1]"), 2500);
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Point 2]"), 2500);
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Sermon title]"), 2500); // round again
        QVERIFY(m_ui->controller->loopRunning());

        // The Live panel shows it, with a Stop button; the Edit-free grid has the toggle.
        m_ui->settle();
        QVERIFY(m_ui->item("liveLoopRow") && m_ui->item("liveLoopRow")->isVisible());
        QVERIFY(m_ui->item("liveLoopStatus")->property("text").toString().startsWith(QLatin1String("Looping")));
        QVERIFY(m_ui->click("liveLoopStop"));
        QVERIFY(!m_ui->controller->loopRunning());
        const QString held = onAir();
        QTest::qWait(1500);
        QCOMPARE(onAir(), held); // stopped: the slide stays
    }

    // A video plays to its end (not for the slide time), then the next slide.
    void videoWaitsForItsEnd()
    {
        open();
        const QString path = addVideoToFirstSlide();
        m_ui->controller->selectItem(announcements);
        m_ui->controller->setShownAutoAdvance(1);
        QVERIFY(m_ui->controller->startLoop());
        const Content media = m_ui->show.scene().layer(Layer::Media).content;
        QCOMPARE(media.kind, Content::Kind::Video);
        QVERIFY(!media.loop); // once, in a loop
        QCOMPARE(m_ui->controller->loopStatus(), QStringLiteral("Looping · video playing"));
        QTest::qWait(1800); // well past the slide time of one second
        QCOMPARE(m_ui->show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        m_ui->controller->setOutputStatus(videoStatus(path, 600, 2000));
        QCOMPARE(m_ui->show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        m_ui->controller->setOutputStatus(videoStatus(path, 900, 2000, false)); // paused part-way
        QCOMPARE(m_ui->show.scene().layer(Layer::Media).content.kind, Content::Kind::Video);
        m_ui->controller->setOutputStatus(videoStatus(path, 1900, 2000)); // at its end
        QCOMPARE(m_ui->show.scene().layer(Layer::Media).content.kind, Content::Kind::Empty);
        QCOMPARE(onAir(), QStringLiteral("[Announcement 2]"));
        QVERIFY(m_ui->controller->loopRunning());
        // ... and round to the video again after that slide's time.
        QTRY_COMPARE_WITH_TIMEOUT(m_ui->show.scene().layer(Layer::Media).content.kind, Content::Kind::Video, 5000);
    }

    // "Stop at" a time of day: it leaves the last slide, or clears it (the
    // corner countdown stays either way).
    void stopsAtTheStopTime()
    {
        open();
        const QTime now = QTime::currentTime();
        if (now.addSecs(20) < now)
            QSKIP("too close to midnight");
        m_ui->controller->selectItem(sermon);
        m_ui->controller->setShownAutoAdvance(1);
        QVERIFY(!m_ui->controller->setShownLoopStopAt(QStringLiteral("25:99"))); // not a time
        QCOMPARE(m_ui->controller->shownLoopStopAt(), QString());
        QCOMPARE(m_ui->controller->shownLoopEnd(), QStringLiteral("last"));

        const QVariantList choices = m_ui->props->timerChoices();
        QVERIFY(m_ui->props->addCountdown(QStringLiteral("Starting soon"), QString(),
                                          choices.first().toMap().value("id").toString(), "topRight", "m"));
        QVERIFY(m_ui->props->show(0));

        // The time taken just before (the set-up above can take seconds on a slow machine).
        QVERIFY(m_ui->controller->setShownLoopStopAt(QTime::currentTime().addSecs(3).toString(QStringLiteral("HH:mm:ss"))));
        QVERIFY(m_ui->controller->startLoop());
        QVERIFY(m_ui->controller->loopStatus().contains(QLatin1String("stops at")));
        QTRY_VERIFY_WITH_TIMEOUT(!m_ui->controller->loopRunning(), 8000);
        const QString held = onAir();
        QVERIFY(!held.isEmpty()); // "last": the slide stays
        QTest::qWait(1300);
        QCOMPARE(onAir(), held);
        QVERIFY(!m_ui->show.scene().layer(Layer::Props).content.isEmpty());

        // Clear instead.
        m_ui->controller->setShownLoopEnd(QStringLiteral("clear"));
        QCOMPARE(m_ui->controller->shownLoopEnd(), QStringLiteral("clear"));
        QVERIFY(m_ui->controller->setShownLoopStopAt(QTime::currentTime().addSecs(3).toString(QStringLiteral("HH:mm:ss"))));
        QVERIFY(m_ui->controller->startLoop());
        QTRY_VERIFY_WITH_TIMEOUT(!m_ui->controller->loopRunning(), 8000);
        QVERIFY(m_ui->show.scene().layer(Layer::Slide).content.isEmpty());
        QVERIFY(!m_ui->show.scene().layer(Layer::Props).content.isEmpty()); // the countdown stays
    }

    // Sending anything else live ends the loop.
    void stopsWhenSomethingElseGoesLive()
    {
        open();
        m_ui->controller->selectItem(sermon);
        m_ui->controller->setShownAutoAdvance(1);
        QVERIFY(m_ui->controller->startLoop());
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Point 1]"), 2500);
        m_ui->controller->selectItem(2); // a song
        QVERIFY(m_ui->controller->goLive(0));
        const QString song = onAir();
        QVERIFY(!m_ui->controller->loopRunning());
        QTest::qWait(1500);
        QCOMPARE(onAir(), song); // the loop did not take the screen back

        // Clear Slide stops it too.
        m_ui->controller->selectItem(sermon);
        QVERIFY(m_ui->controller->startLoop());
        QVERIFY(m_ui->controller->loopRunning());
        m_ui->controller->clearLayer(QStringLiteral("slide"));
        QVERIFY(!m_ui->controller->loopRunning());
        QTest::qWait(1500);
        QVERIFY(onAir().isEmpty());
    }

    // A theme saved while it loops changes the look, not the loop.
    void loopSurvivesAThemeChange()
    {
        open();
        m_ui->controller->selectItem(sermon);
        m_ui->controller->setShownAutoAdvance(1);
        QVERIFY(m_ui->controller->startLoop());
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Point 1]"), 2500);
        m_ui->themes->select(0);
        m_ui->themes->setStyleValue(QStringLiteral("maxSize"), 60);
        m_ui->themes->save();
        m_ui->controller->refreshAfterEdit();
        QVERIFY(m_ui->controller->loopRunning());
        QCOMPARE(m_ui->controller->shownAutoAdvance(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Point 2]"), 2500);
        QTRY_COMPARE_WITH_TIMEOUT(onAir(), QStringLiteral("[Sermon title]"), 2500);
        QVERIFY(m_ui->controller->loopRunning());
    }

    // The settings are kept with the item.
    void loopSettingsPersist()
    {
        open();
        m_ui->controller->selectItem(sermon);
        QVERIFY(m_ui->controller->setShownLoopStopAt(QStringLiteral("12:30")));
        m_ui->controller->setShownLoopEnd(QStringLiteral("clear"));
        m_ui->controller->setShownAutoAdvance(12);
        auto view = loadPresentationView(m_ui->database(), idOf(QStringLiteral("[Sermon title]")), {});
        QVERIFY(view.ok());
        QCOMPARE(view.value().loopStopAt, QStringLiteral("12:30"));
        QCOMPARE(view.value().loopEnd, QStringLiteral("clear"));
        QCOMPARE(view.value().autoAdvance, 12);
    }

    // Notes: edited in the Edit panel's controller, kept, shown on the stage
    // and the Live panel, never in what the outputs get.
    void notesStayPrivate()
    {
        open();
        const QString slideNote = QStringLiteral("Pause and look up before this");
        const QString itemNote = QStringLiteral("Ask for a show of hands");
        QList<QJsonObject> sent;
        m_ui->stage->setSender([&sent](const QJsonObject &state) { sent << state; });
        m_ui->stage->setConnected(true);

        m_ui->controller->selectItem(sermon);
        QVERIFY(m_ui->editor->openPresentation(m_ui->controller->selectedPresentationId()));
        m_ui->editor->selectSlide(1);
        m_ui->editor->setSlideNotes(slideNote);
        QCOMPARE(m_ui->editor->slideNotes(), slideNote);
        m_ui->editor->selectSlide(0);
        QCOMPARE(m_ui->editor->slideNotes(), QString());
        QVERIFY(m_ui->editor->save());
        QVERIFY(m_ui->controller->setSelectedItemNotes(itemNote));
        m_ui->controller->selectItem(sermon);

        // Kept: a fresh read of the library has them.
        auto view = loadPresentationView(m_ui->database(), idOf(QStringLiteral("[Sermon title]")), {});
        QVERIFY(view.ok());
        QCOMPARE(view.value().slides[1].notes, slideNote);
        QCOMPARE(view.value().slides[0].notes, QString());
        QCOMPARE(m_ui->controller->itemNotes(), itemNote);

        // Live on the slide without notes: only the item's.
        QVERIFY(m_ui->controller->goLive(0));
        QCOMPARE(m_ui->controller->liveNotes(), itemNote);
        QVERIFY(m_ui->controller->goLive(1));
        const QString both = slideNote + QLatin1Char('\n') + itemNote;
        QCOMPARE(m_ui->controller->liveNotes(), both);

        // The stage gets them ...
        QVERIFY(!sent.isEmpty());
        QCOMPARE(sent.last().value("notes").toString(), slideNote);
        QVERIFY(sent.last().value("detail").toString().contains(itemNote)); // the plan item's, in the header
        render::OutputWindow stage(render::OutputWindow::Kind::Stage);
        QVERIFY(stage.create());
        stage.place(QGuiApplication::primaryScreen(), false, QSize(1280, 720));
        QVERIFY(QTest::qWaitForWindowExposed(stage.window()));
        stage.setStage(sent.last());
        QCOMPARE(stage.visibleTexts("stage").value("stageNotes").toString(), slideNote);
        QJsonObject without = sent.last();
        without.remove("notes");
        stage.setStage(without);
        QVERIFY(!stage.visibleTexts("stage").contains("stageNotes"));

        // ... and so does the operator's Live panel.
        m_ui->settle();
        QQuickItem *live = m_ui->item("liveNotes");
        QVERIFY(live && live->isVisible());
        QVERIFY(live->property("text").toString().contains(slideNote));
        QVERIFY(live->property("text").toString().contains(itemNote));

        // The main output and the stream get the scene: no notes in it.
        const QByteArray scene = QJsonDocument(toJson(m_ui->show.scene())).toJson();
        QVERIFY(!scene.contains("look up before"));
        QVERIFY(!scene.contains("show of hands"));
        QVERIFY(!scene.contains("notes"));
        QVERIFY(scene.contains("Point 1"));
    }

    // Notes on a scripture item and a song slide are kept the same way.
    void notesOnSongsAndScripture()
    {
        open();
        for (const QString &title : {QStringLiteral("Amazing Grace"), QStringLiteral("John 3:16-18")}) {
            auto groups = Repository<Group>(m_ui->database()).listChildren(idOf(title));
            QVERIFY(groups.ok());
            auto slides = Repository<Slide>(m_ui->database()).listChildren(groups.value().front().id);
            Slide slide = slides.value().front();
            slide.notes = QStringLiteral("Note for ") + title;
            QVERIFY(Repository<Slide>(m_ui->database()).update(slide).ok());
            auto view = loadPresentationView(m_ui->database(), idOf(title), {});
            QVERIFY(view.ok());
            QCOMPARE(view.value().slides.front().notes, QStringLiteral("Note for ") + title);
        }
        // A song's lyrics edited (same number of slides): the notes stay with their slides.
        m_ui->controller->selectItem(2);
        QVERIFY(m_ui->editor->openPresentation(m_ui->controller->selectedPresentationId()));
        m_ui->editor->setLyrics(m_ui->editor->lyrics() + QLatin1Char(' '));
        QVERIFY(m_ui->editor->save());
        auto view = loadPresentationView(m_ui->database(), idOf(QStringLiteral("Amazing Grace")), {});
        QVERIFY(view.ok());
        QCOMPARE(view.value().slides.front().notes, QStringLiteral("Note for Amazing Grace"));
    }
};

QTEST_MAIN(TestLoopNotes)
#include "tst_loop_notes.moc"
