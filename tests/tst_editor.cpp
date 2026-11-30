#include "operatorharness.h"
#include "outputwindow.h"
#include "rendercheck.h"
#include "servicedata.h"
#include "themes.h"

#include "lumen/core/data/repository.h"

#include <QJsonObject>
#include <QUrl>
#include <QFile>
#include <QTemporaryDir>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::data;
using namespace lumen::core::show;

// Batch 16 "Done when": every element type can be added, styled and saved.
// Also: composed slides on the output and in Preview, the lyrics editor for
// songs, Cancel, slides, backgrounds, and that Edit mode never goes live.
namespace {

const QString picture = QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png");
const QString video = QStringLiteral(LUMEN_MEDIA_DIR "/clip-360p-h264.mp4");

std::vector<Element> storedElements(Database &db, const QString &presentationId, int slideIndex = 0)
{
    std::vector<Slide> all;
    const auto groups = Repository<Group>(db).listChildren(presentationId);
    for (const Group &g : groups.value()) {
        const auto slides = Repository<Slide>(db).listChildren(g.id);
        all.insert(all.end(), slides.value().begin(), slides.value().end());
    }
    if (slideIndex >= int(all.size()))
        return {};
    auto elements = Repository<Element>(db).listChildren(all[size_t(slideIndex)].id).value();
    std::sort(elements.begin(), elements.end(), [](const Element &a, const Element &b) { return a.zOrder < b.zOrder; });
    return elements;
}

int slideCount(Database &db, const QString &presentationId)
{
    int count = 0;
    const auto groups = Repository<Group>(db).listChildren(presentationId);
    for (const Group &g : groups.value())
        count += int(Repository<Slide>(db).listChildren(g.id).value().size());
    return count;
}

} // namespace

class TestEditor : public QObject
{
    Q_OBJECT

private slots:
    void everyElementTypeAddedStyledAndSaved()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        EditorController &editor = *ui.editor;
        QVERIFY(editor.newPresentation(QStringLiteral("Announcements")));
        QVERIFY(editor.isOpen() && editor.canInsert());
        const QString presentationId = editor.presentationId();
        QCOMPARE(ui.controller->selectedPresentationId(), presentationId); // selected in the plan too

        // Add each type and style it.
        QVERIFY(editor.addElement("text"));
        editor.setText(QStringLiteral("Youth camp\nSign up by Sunday"));
        editor.setStyle("size", 96);
        editor.setStyle("colour", "#F2C38B");
        editor.setStyle("align", "left");
        editor.setFrame(editor.element(), 120, 80, 1200, 400);

        QVERIFY(editor.addElement("shape"));
        editor.setStyle("fill", "#5B8DEF");
        editor.setStyle("shape", "ellipse");

        QVERIFY(!editor.addElement("image")); // needs a file
        QVERIFY(editor.addElement("image", QUrl::fromLocalFile(picture)));
        editor.setStyle("fit", "cover");

        QVERIFY(editor.addElement("video", QUrl::fromLocalFile(video)));
        editor.setStyle("loop", false);

        QVERIFY(editor.addElement("clock"));
        editor.setStyle("format", "h:mm AP");

        QVERIFY(editor.addElement("timer"));
        editor.setTimerName(QStringLiteral("Sermon"));
        editor.setStyle("colour", "#E5484D");

        QVERIFY(editor.dirty());
        QVERIFY(editor.save());
        QVERIFY(!editor.dirty());

        // Stored, in order, with their styles.
        Database &db = ui.database();
        const auto elements = storedElements(db, presentationId);
        QCOMPARE(int(elements.size()), 6);
        QCOMPARE(elements[0].type, ElementType::Text);
        QCOMPARE(elements[0].content, QStringLiteral("Youth camp\nSign up by Sunday"));
        QCOMPARE(elements[0].style.value("size").toInt(), 96);
        QCOMPARE(elements[0].style.value("colour").toString(), QStringLiteral("#F2C38B"));
        QCOMPARE(elements[0].frame, QRectF(120, 80, 1200, 400));
        QCOMPARE(elements[1].type, ElementType::Shape);
        QCOMPARE(elements[1].style.value("shape").toString(), QStringLiteral("ellipse"));
        QCOMPARE(elements[2].type, ElementType::Image);
        QCOMPARE(elements[2].style.value("fit").toString(), QStringLiteral("cover"));
        QCOMPARE(Repository<MediaAsset>(db).get(elements[2].mediaAssetId).value().filePath, picture);
        QCOMPARE(elements[3].type, ElementType::Video);
        QCOMPARE(Repository<MediaAsset>(db).get(elements[3].mediaAssetId).value().filePath, video);
        QCOMPARE(elements[4].type, ElementType::Clock);
        QCOMPARE(elements[4].style.value("format").toString(), QStringLiteral("h:mm AP"));
        QCOMPARE(elements[5].type, ElementType::Timer);
        QCOMPARE(elements[5].content, QStringLiteral("Sermon"));

        // Reopened, the draft is the same.
        QVERIFY(editor.openPresentation(presentationId));
        QCOMPARE(editor.elements().size(), 6);
        QCOMPARE(editor.title(), QStringLiteral("Announcements"));

        // The new presentation is in the plan; sent live it is composed, with
        // the countdown's timer resolved for the renderer.
        ui.controller->setMode(QStringLiteral("show"));
        auto *plan = qobject_cast<RowModel *>(ui.controller->plan());
        ui.controller->selectItem(plan->rowCount() - 1);
        QCOMPARE(ui.controller->itemTitle(), QStringLiteral("Announcements"));
        QCOMPARE(plan->get(plan->rowCount() - 1).value("kind").toString(), QStringLiteral("SLIDES")); // not TIMER
        QCOMPARE(ui.controller->previewElements().size(), 6);
        QVERIFY(ui.controller->goLive(0));
        const Content live = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(live.kind, Content::Kind::Composed);
        QCOMPARE(live.elements.size(), 6);
        QCOMPARE(live.elements[5].toObject().value("timer").toObject().value("mode").toString(), QStringLiteral("countdown"));
        QVERIFY(live.elements[2].toObject().value("image").toString().startsWith(QStringLiteral("file://")));
        QCOMPARE(ui.controller->liveElements().size(), 6);
    }

    void outputDrawsComposedSlides()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        output.setManualClock(true);
        const qint64 wall = QDateTime(QDate::currentDate(), QTime(9, 41)).toMSecsSinceEpoch();
        output.setWallClock(wall);
        const QJsonArray elements{
            QJsonObject{{"type", "shape"}, {"frame", QJsonArray{0, 0, 960, 1080}}, {"style", QJsonObject{{"fill", "#5B8DEF"}}}},
            QJsonObject{{"type", "text"}, {"frame", QJsonArray{1000, 100, 800, 300}}, {"text", "Youth camp"},
                        {"style", QJsonObject{{"size", 96}, {"colour", "#FFFFFF"}}}},
            QJsonObject{{"type", "image"}, {"frame", QJsonArray{1000, 500, 400, 225}}, {"style", QJsonObject{{"fit", "cover"}}},
                        {"image", QUrl::fromLocalFile(picture).toString()}},
            QJsonObject{{"type", "clock"}, {"frame", QJsonArray{1500, 40, 380, 100}}, {"style", QJsonObject{{"format", "hh:mm"}}}},
            QJsonObject{{"type", "timer"}, {"frame", QJsonArray{1000, 800, 800, 200}}, {"style", QJsonObject{{"size", 120}}},
                        {"timer", QJsonObject{{"mode", "countdown"}, {"endsAtMs", wall + 90 * 1000}}}},
        };
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content = Content::composed(elements);
        output.setScene(scene);
        QImage frame;
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, 0.25, 0.5), QColor(0x5B, 0x8D, 0xEF), 6)));
        const QVariantMap texts = output.visibleTexts("elementText-");
        QCOMPARE(texts.value("elementText-1").toString(), QStringLiteral("Youth camp"));
        QCOMPARE(texts.value("elementText-3").toString(), QStringLiteral("09:41"));
        QCOMPARE(texts.value("elementText-4").toString(), QStringLiteral("1:30"));
        // The picture is drawn (not the black output behind it); it loads
        // in the background.
        QTRY_VERIFY((frame = output.grab(), !test::near(test::colourAt(frame, 0.6, 0.6), Qt::black, 30)));
        output.advanceClock(31 * 1000);
        QCOMPARE(output.visibleTexts("elementText-").value("elementText-4").toString(), QStringLiteral("0:59"));
    }

    // Scripture side by side on the output: each translation with its own
    // reference under it, the credit small below (LUMEN_SCREENSHOT_DIR: a
    // picture of it).
    void sideBySideScriptureOnTheOutput()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        const auto theme = builtInTheme(ThemeTarget::Scripture);
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content = Content::composed(sideBySideElements(
            theme.style,
            QStringLiteral("For God so loved the world, that he gave his only begotten Son, that whosoever believeth in him should not perish, but have everlasting life."),
            QStringLiteral("John 3:16 (KJV)"),
            QStringLiteral("King James Version. Public domain."),
            QStringLiteral("“Nítorí Ọlọ́run fẹ́ aráyé tó bẹ́ẹ̀ gẹ́ẹ́, tí ó fi ọmọ rẹ̀ kan ṣoṣo fún ni, kí ẹnikẹ́ni tí ó bá gbà á gbọ́, má bà á ṣègbé, ṣùgbọ́n kí ó lè ní ìyè àìnípẹ̀kun."),
            QStringLiteral("Johanu 3:16 (Yorùbá)"),
            QStringLiteral("Yoruba Bible. Copyright © 2009, 2017 Biblica, Inc. CC BY-SA 4.0.")));
        output.setScene(scene);
        // Each passage with its reference and its copyright under it.
        QTRY_COMPARE(output.visibleTexts("elementText-").size(), 6);
        const QVariantMap texts = output.visibleTexts("elementText-");
        QCOMPARE(texts.value("elementText-2").toString(), QStringLiteral("John 3:16 (KJV)"));
        QCOMPARE(texts.value("elementText-3").toString(), QStringLiteral("Johanu 3:16 (Yorùbá)"));
        QCOMPARE(texts.value("elementText-4").toString(), QStringLiteral("King James Version. Public domain."));
        QVERIFY(texts.value("elementText-5").toString().startsWith(QStringLiteral("Yoruba Bible.")));
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty()) {
            QTest::qWait(200);
            QVERIFY(output.grab().save(dir + QStringLiteral("/scripture-side-by-side.png")));
        }
    }

    // A side by side slide stored in an earlier layout (one footer naming
    // both) comes back in the current one: each reference and credit under
    // its own passage.
    void olderSideBySideSlidesAreLaidOutAgain()
    {
        const auto theme = builtInTheme(ThemeTarget::Scripture);
        app::SlideView slide;
        slide.elements = QJsonArray{
            QJsonObject{{"type", "text"}, {"text", "Therefore said some of the Pharisees"}},
            QJsonObject{{"type", "text"}, {"text", "Nítorí náà àwọn kan nínú àwọn Farisi"}},
            QJsonObject{{"type", "text"},
                        {"text", "John 9:16 (KJV · Yorùbá) · King James Version. Public domain. · Yoruba Bible. Copyright © 2009, 2017 Biblica, Inc. CC BY-SA 4.0."}}};
        const QJsonObject meta{{"secondTranslation", "yor"}, {"secondAbbreviation", "Yorùbá"},
                               {"secondCopyright", "Yoruba Bible. Copyright © 2009, 2017 Biblica, Inc. CC BY-SA 4.0."}};
        QVERIFY(app::relayoutSideBySide(slide, theme.style, meta));
        const auto text = [&](int i) { return slide.elements.at(i).toObject().value("text").toString(); };
        QCOMPARE(slide.elements.size(), 6);
        QCOMPARE(text(2), QStringLiteral("John 9:16 (KJV)"));
        QCOMPARE(text(3), QStringLiteral("John 9:16 (Yorùbá)"));
        QCOMPARE(text(4), QStringLiteral("King James Version. Public domain."));
        QVERIFY(text(5).startsWith(QStringLiteral("Yoruba Bible.")));
        // Not side by side scripture: left alone.
        app::SlideView other;
        other.elements = QJsonArray{QJsonObject{{"type", "shape"}}};
        QVERIFY(!app::relayoutSideBySide(other, theme.style, meta));
    }

    void slidesBackgroundTransitionAndCancel()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        EditorController &editor = *ui.editor;
        QVERIFY(editor.newPresentation(QStringLiteral("Notices")));
        const QString id = editor.presentationId();
        QVERIFY(editor.addElement("text"));
        editor.addSlide();
        QCOMPARE(editor.slide(), 1);
        QVERIFY(editor.setBackground(QUrl::fromLocalFile(picture)));
        QVERIFY(editor.addElement("text"));
        editor.setTransition("cut");
        editor.duplicateSlide();
        QCOMPARE(editor.slides()->property("count").toInt(), 3);
        QVERIFY(editor.save());
        Database &db = ui.database();
        QCOMPARE(slideCount(db, id), 3);
        const auto second = storedElements(db, id, 1);
        QCOMPARE(int(second.size()), 2);
        QCOMPARE(second[0].style.value("role").toString(), QStringLiteral("background")); // at the bottom
        QCOMPARE(second[0].frame, QRectF(0, 0, 1920, 1080));

        // Cancel throws changes away.
        editor.selectSlide(0);
        QVERIFY(editor.removeSlide());
        QVERIFY(editor.addElement("shape"));
        QVERIFY(editor.dirty());
        editor.cancel();
        QVERIFY(!editor.dirty());
        QCOMPARE(editor.slides()->property("count").toInt(), 3);
        QCOMPARE(slideCount(db, id), 3);

        // Arranging: forward, back, delete.
        editor.selectSlide(1);
        editor.selectElement(1);
        editor.lower();
        QCOMPARE(editor.element(), 0);
        QCOMPARE(editor.selected().value("type").toString(), QStringLiteral("text"));
        QVERIFY(editor.removeElement());
        QCOMPARE(editor.elements().size(), 1);
    }

    void songLyrics()
    {
        const QString lyrics = QStringLiteral("[Verse 1]\nAmazing grace! How sweet the sound\nThat saved a wretch like me!\n\n"
                                              "I once was lost, but now am found;\nWas blind, but now I see.\n\n"
                                              "[Chorus]\nMy chains are gone\nI've been set free");
        const QString text = EditorController::toSongText(lyrics);
        QVERIFY2(text.contains(QStringLiteral("me!\n---\nI once was lost")), qPrintable(text));

        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->selectItem(2); // Amazing Grace
        EditorController &editor = *ui.editor;
        QVERIFY(editor.openSelected());
        QVERIFY(editor.isSong());
        QVERIFY(!editor.canInsert());
        QVERIFY(!editor.addElement("text")); // songs are edited as lyrics
        QVERIFY(editor.lyrics().startsWith(QStringLiteral("[Verse 1]\nAmazing grace")));
        const QString id = ui.controller->selectedPresentationId();
        editor.setLyrics(lyrics);
        QVERIFY(editor.save());
        Database &db = ui.database();
        const auto groups = Repository<Group>(db).listChildren(id).value();
        QCOMPARE(int(groups.size()), 2);
        QCOMPARE(groups[0].label, QStringLiteral("Verse 1"));
        QCOMPARE(groups[1].label, QStringLiteral("Chorus"));
        QCOMPARE(slideCount(db, id), 3); // two slides of Verse 1, one of the chorus
        // The plan shows the new lyrics, with the rebuilt arrangement.
        QCOMPARE(ui.controller->itemTitle(), QStringLiteral("Amazing Grace"));
        QCOMPARE(ui.controller->slides()->property("count").toInt(), 3);
        QCOMPARE(ui.controller->arrangement().size(), 2);
        // Search finds the new words.
        auto hits = ui.songs->search(QStringLiteral("chains"));
        QVERIFY(hits.ok() && !hits.value().empty());
    }

    // A song in two languages: Amazing Grace paired with its Yoruba version;
    // each slide shows its lines and the matching Yoruba lines under them.
    void songInTwoLanguages()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("Oore-ofe.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("Title: Oore-ofe iyanu\n\n[Verse 1]\nOore-ofe iyanu, bi o ti dun to\nTo gba elese bi emi\n---\n"
                   "Mo ti sonu ri, sugbon o ri mi\nMo foju, sugbon mo riran\n\n"
                   "[Verse 2]\nOore-ofe lo ko okan mi ni beru\nOore-ofe si mu beru lo\n");
        file.close();
        QCOMPARE(ui.controller->importSongs({QUrl::fromLocalFile(file.fileName())}), QStringLiteral("1 imported"));
        ui.controller->setMode(QStringLiteral("show"));
        ui.controller->searchSongs(QStringLiteral("Amazing Grace"));
        auto *songs = qobject_cast<app::RowModel *>(ui.controller->songs());
        QVERIFY(songs->count() >= 1);
        ui.controller->showSong(0);
        ui.settle();
        QVERIFY(ui.click("secondLanguageButton"));
        ui.settle();
        QVERIFY(ui.item("pairCurrent")->property("text").toString().contains(QStringLiteral("on its own")));
        ui.item("pairSearch")->setProperty("text", QStringLiteral("oore"));
        ui.settle();
        QVERIFY(ui.click("pairChoice-0"));
        QCOMPARE(ui.controller->secondLanguageOf(0), QStringLiteral("Oore-ofe iyanu"));
        QVERIFY(ui.item("pairCurrent")->property("text").toString().contains(QStringLiteral("Oore-ofe iyanu")));

        // In the plan: Verse 1's slides with the Yoruba Verse 1, slide by
        // slide; Verse 2 with Verse 2; a part the Yoruba lacks on its own.
        ui.controller->selectItem(2);
        const auto *view = ui.controller->selectedView();
        QVERIFY(view);
        QCOMPARE(view->slides[0].secondLanguage, QStringLiteral("Oore-ofe iyanu, bi o ti dun to\nTo gba elese bi emi"));
        QCOMPARE(view->slides[1].secondLanguage, QStringLiteral("Mo ti sonu ri, sugbon o ri mi\nMo foju, sugbon mo riran"));
        QVERIFY(view->slides[2].secondLanguage.startsWith(QStringLiteral("Oore-ofe lo ko")));
        QVERIFY(view->slides.back().secondLanguage.isEmpty()); // the Tag: no Yoruba
        // Drawn as both: the first language, then the second (smaller).
        const QJsonArray elements = view->slides[0].elements;
        QVERIFY(elements.size() >= 2);
        QCOMPARE(elements[0].toObject().value("text").toString(), view->slides[0].text);
        QCOMPARE(elements[1].toObject().value("text").toString(), view->slides[0].secondLanguage);
        QVERIFY(elements[1].toObject().value("style").toObject().value("size").toInt()
                < elements[0].toObject().value("style").toObject().value("size").toInt());
        QVERIFY(ui.controller->goLive(0));
        QCOMPARE(ui.show.scene().layer(lumen::core::show::Layer::Slide).content.kind, lumen::core::show::Content::Kind::Composed);
        // LUMEN_SCREENSHOT_DIR: the slide as the output draws it.
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty()) {
            ui.settle();
            QTest::qWait(200);
            QVERIFY(ui.item("liveFrame")->window()->grabWindow().save(dir + QStringLiteral("/two-languages.png")));
        }

        // On its own again.
        ui.controller->searchSongs(QStringLiteral("Amazing Grace"));
        ui.controller->showSong(0);
        QVERIFY(ui.controller->setSecondLanguage(0, QString()));
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->selectedView()->slides[0].elements.isEmpty());
        QVERIFY(!ui.controller->setSecondLanguage(0, QStringLiteral("nope")));
    }

    // Find & replace in the Songs tab: the songs with the words, ticked;
    // one left out; replaced in the rest; the plan shows the new words.
    void findAndReplaceFromTheLibrary()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.settle();
        QVERIFY(ui.click("findReplaceButton"));
        ui.settle();
        QVERIFY(ui.item("findReplace")->isVisible());
        ui.item("findText")->setProperty("text", QStringLiteral("grace"));
        ui.item("replaceText")->setProperty("text", QStringLiteral("mercy"));
        QVERIFY(ui.click("findGo"));
        ui.settle();
        const QVariantList results = ui.item("findReplace")->property("results").toList();
        QVERIFY(!results.isEmpty());
        QVERIFY(ui.item("findResult-0"));
        QVERIFY(ui.click("replaceGo"));
        QVERIFY(ui.controller->findInLyrics(QStringLiteral("grace"), false, true).isEmpty());
        QVERIFY(!ui.controller->findInLyrics(QStringLiteral("mercy"), false, true).isEmpty());
        ui.controller->selectItem(2); // Amazing Grace in the plan: the new words
        const QStringList words = ui.songs->lyricLines(ui.controller->selectedPresentationId()).value();
        QVERIFY2(words.join(u' ').contains(QStringLiteral("mercy"), Qt::CaseInsensitive), qPrintable(words.join(u'|')));
        QVERIFY(ui.controller->previewText().contains(QStringLiteral("mercy"), Qt::CaseInsensitive));
    }

    // Slide size: 2 or 4 lines, or what fits the screen; Auto-split and
    // saving follow it.
    void slideSizes()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->selectItem(2); // Amazing Grace
        EditorController &editor = *ui.editor;
        QVERIFY(editor.openSelected());
        ui.controller->setMode(QStringLiteral("edit"));
        ui.settle();
        editor.setLyrics(QStringLiteral("[Verse 1]\none\ntwo\nthree\nfour\nfive\nsix\nseven\neight"));
        const auto slideLines = [&] {
            QList<int> out;
            for (const QString &slide : editor.lyrics().split(QStringLiteral("\n\n")))
                out << int(slide.split(u'\n').size()) - (slide.startsWith(u'[') ? 1 : 0);
            return out;
        };
        QVERIFY(ui.click("slideSize-4"));
        QCOMPARE(editor.linesPerSlide(), 4);
        QVERIFY(ui.click("autoSplit"));
        QCOMPARE(slideLines(), (QList<int>{4, 4}));
        QVERIFY(editor.save());
        QCOMPARE(ui.controller->slides()->property("count").toInt(), 2); // saving keeps 4-line slides
        // Fit: by what fits (here, 3 lines a slide).
        ui.songs->setFitCheck([](const QStringList &l) { return l.size() <= 3; });
        QVERIFY(ui.click("slideSize-0"));
        QCOMPARE(editor.linesPerSlide(), 0);
        QVERIFY(ui.click("autoSplit"));
        QCOMPARE(slideLines(), (QList<int>{3, 3, 2}));
        QVERIFY(ui.click("slideSize-2"));
        QVERIFY(ui.click("autoSplit"));
        QCOMPARE(slideLines(), (QList<int>{2, 2, 2, 2}));
    }

    // One song imported (a Word document, say): it opens in the editor to
    // check its parts, and the + Verse / + Chorus buttons mark where each
    // part starts.
    void importedSongOpensToArrange()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("Unlabelled Hymn.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("Holy, holy, holy\nLord God almighty\n\nEarly in the morning\nour song shall rise\n");
        file.close();
        QCOMPARE(ui.controller->importSongs({QUrl::fromLocalFile(file.fileName())}), QStringLiteral("1 imported"));
        QCOMPARE(ui.controller->mode(), QStringLiteral("edit"));
        QCOMPARE(ui.controller->itemTitle(), QStringLiteral("Unlabelled Hymn"));
        EditorController &editor = *ui.editor;
        QVERIFY(editor.openSelected());
        QVERIFY(editor.isSong());
        ui.settle();

        auto *lyrics = ui.item("editorLyrics");
        QVERIFY(lyrics);
        // Imported as Verse 1 and Verse 2; the cursor in the second part
        // makes it the chorus, and the first stays Verse 1.
        const QString text = lyrics->property("text").toString();
        QVERIFY(text.contains(QLatin1String("[Verse 2]")));
        lyrics->setProperty("cursorPosition", int(text.indexOf(QLatin1String("our song"))));
        QVERIFY(ui.click("insertSection-Chorus"));
        lyrics->setProperty("cursorPosition", 3);
        QVERIFY(ui.click("insertSection-Verse"));
        QCOMPARE(editor.lyrics(), QStringLiteral("[Verse 1]\nHoly, holy, holy\nLord God almighty\n\n"
                                                 "[Chorus]\nEarly in the morning\nour song shall rise"));
        QVERIFY(editor.save());
        QCOMPARE(ui.controller->arrangement().size(), 2);

        // Several songs at once (a folder, a library): no editor.
        ui.controller->setMode(QStringLiteral("show"));
        QFile other(dir.filePath(QStringLiteral("Second.txt")));
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write("Another song\n");
        other.close();
        QFile third(dir.filePath(QStringLiteral("Third.txt")));
        QVERIFY(third.open(QIODevice::WriteOnly));
        third.write("A third song\n");
        third.close();
        ui.controller->importSongs({QUrl::fromLocalFile(other.fileName()), QUrl::fromLocalFile(third.fileName())});
        QCOMPARE(ui.controller->mode(), QStringLiteral("show"));
    }

    // design/mockups/Editor.html: Auto-split slides and Edit arrangement.
    // The order set by hand is kept when the lyrics change (before, any
    // lyrics save rebuilt it from the lyrics, dropping a repeated chorus).
    void songArrangementAndAutoSplit()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->selectItem(2); // Amazing Grace
        EditorController &editor = *ui.editor;
        const QString id = ui.controller->selectedPresentationId();
        Database &db = ui.database();
        const auto storedOrder = [&] {
            QHash<QString, QString> labels;
            const auto groups = Repository<Group>(db).listChildren(id);
            for (const Group &g : groups.value())
                labels.insert(g.id, g.label);
            QStringList order;
            const auto arrangements = Repository<Arrangement>(db).listChildren(id);
            for (const Arrangement &a : arrangements.value()) {
                if (a.isDefault) {
                    for (const QString &groupId : a.groupIds)
                        order << labels.value(groupId);
                }
            }
            return order;
        };

        // In the window: the buttons under the lyrics.
        QVERIFY(ui.click("editMode"));
        QTRY_VERIFY(ui.item("editor")->isVisible());
        QTRY_VERIFY(editor.isOpen() && editor.isSong());
        editor.setLyrics(QStringLiteral("[Verse 1]\nOne\nTwo\nThree\n\nFour\n\n[Chorus]\nFive"));
        QVERIFY(ui.click("autoSplit"));
        QCOMPARE(editor.lyrics(), QStringLiteral("[Verse 1]\nOne\nTwo\n\nThree\nFour\n\n[Chorus]\nFive"));
        QCOMPARE(editor.arrangement(), (QStringList{"Verse 1", "Chorus"}));
        QVERIFY(!editor.arrangementCustom());

        QVERIFY(!ui.item("arrangementBox")->isVisible());
        QVERIFY(ui.click("editArrangement"));
        QTRY_VERIFY(ui.item("arrangementBox")->isVisible());
        QVERIFY(ui.click("orderAdd-Chorus"));
        QTRY_COMPARE(editor.arrangement(), (QStringList{"Verse 1", "Chorus", "Chorus"}));
        QVERIFY(editor.arrangementCustom());
        QTRY_VERIFY(ui.item("orderEarlier-1"));
        QVERIFY(ui.click("orderEarlier-1"));
        QTRY_COMPARE(editor.arrangement(), (QStringList{"Chorus", "Verse 1", "Chorus"}));
        // LUMEN_SCREENSHOT_DIR: the editor with the play order open.
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty()) {
            ui.settle();
            QVERIFY(ui.window->grabWindow().save(dir + QStringLiteral("/editor-arrangement.png")));
        }
        QVERIFY(editor.save());
        QCOMPARE(storedOrder(), (QStringList{"Chorus", "Verse 1", "Chorus"}));
        QCOMPARE(ui.controller->slides()->property("count").toInt(), 4); // 1 + 2 + 1

        // Reopened: the order is still set by hand; a lyrics change keeps it.
        QVERIFY(editor.openSelected());
        QCOMPARE(editor.arrangement(), (QStringList{"Chorus", "Verse 1", "Chorus"}));
        QVERIFY(editor.arrangementCustom());
        editor.setLyrics(editor.lyrics().replace(QStringLiteral("Five"), QStringLiteral("Five, six")));
        QVERIFY(editor.save());
        QCOMPARE(storedOrder(), (QStringList{"Chorus", "Verse 1", "Chorus"}));

        // A group removed from the lyrics drops out; As written goes back.
        editor.setLyrics(QStringLiteral("[Verse 1]\nOne\n\n[Bridge]\nSix"));
        QCOMPARE(editor.arrangement(), (QStringList{"Verse 1"}));
        editor.removeFromArrangement(0); // the last group stays
        QCOMPARE(editor.arrangement().size(), 1);
        QTRY_VERIFY(ui.item("orderReset")->isEnabled());
        QVERIFY(ui.click("orderReset"));
        QCOMPARE(editor.arrangement(), (QStringList{"Verse 1", "Bridge"}));
        QVERIFY(!editor.arrangementCustom());
        QVERIFY(editor.save());
        QCOMPARE(storedOrder(), (QStringList{"Verse 1", "Bridge"}));
    }

    // Chords typed in the lyrics stay off the audience's text, come back in
    // the editor, and reach the stage display's Chords layout, transposed.
    void chordsInLyricsAndTransposition()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->selectItem(2); // Amazing Grace, key of G
        EditorController &editor = *ui.editor;
        QVERIFY(editor.openSelected());
        const QString id = ui.controller->selectedPresentationId();
        editor.setLyrics(QStringLiteral("[Verse 1]\n[G]Amazing [C]grace\nThat [D]saved a wretch\n\n[Chorus]\nNo chords here"));
        QVERIFY(editor.save());
        Database &db = ui.database();
        const auto groups = Repository<Group>(db).listChildren(id).value();
        const auto slides = Repository<Slide>(db).listChildren(groups.front().id).value();
        QCOMPARE(slides.front().chords, QStringLiteral("[G]Amazing [C]grace\nThat [D]saved a wretch"));
        QCOMPARE(storedElements(db, id).front().content, QStringLiteral("Amazing grace\nThat saved a wretch"));
        QVERIFY(editor.openSelected());
        QVERIFY(editor.lyrics().startsWith(QStringLiteral("[Verse 1]\n[G]Amazing [C]grace")));
        QVERIFY(editor.lyrics().contains(QStringLiteral("[Chorus]\nNo chords here")));

        // Show mode: up a tone, from the buttons above the slides.
        QVERIFY(ui.click("showMode"));
        ui.controller->selectItem(2);
        ui.settle();
        QVERIFY(ui.item("transposeRow")->isVisible());
        QCOMPARE(ui.controller->shownKey(), QStringLiteral("G"));
        QVERIFY(ui.click("transposeUp"));
        QVERIFY(ui.click("transposeUp"));
        QCOMPARE(ui.controller->shownTranspose(), 2);
        QCOMPARE(ui.controller->shownKey(), QStringLiteral("A"));
        QTRY_COMPARE(ui.item("shownKey")->property("text").toString(), QStringLiteral("Key A (+2)"));
        const auto kept = Repository<Presentation>(db).get(id);
        QCOMPARE(kept.value().metadata.value("transpose").toInt(), 2);

        QVERIFY(ui.controller->goLive(0));
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content.text, QStringLiteral("Amazing grace\nThat saved a wretch"));
        const QJsonObject stage = ui.controller->stageState();
        QVERIFY2(stage.value("nowChords").toString().contains(QStringLiteral(">A</font>")), qPrintable(stage.value("nowChords").toString()));
        QVERIFY(stage.value("nowChords").toString().contains(QStringLiteral(">D</font>")));
        QVERIFY(stage.value("nowChords").toString().contains(QStringLiteral(">E</font>")));
        QVERIFY(stage.value("detail").toString().contains(QStringLiteral("Key of A (written in G)")));
        QCOMPARE(stage.value("now").toString(), QStringLiteral("Amazing grace\nThat saved a wretch"));
        // A song with no chords on that slide: nothing for the band's view.
        QVERIFY(ui.controller->goLive(1));
        QVERIFY(!ui.controller->stageState().contains("nowChords"));
        // Not a song: no transposition.
        ui.controller->selectItem(1);
        QVERIFY(!ui.controller->shownIsSong());
        ui.controller->transposeShown(1);
        QCOMPARE(ui.controller->shownTranspose(), 0);
    }

    // Unsaved changes are never dropped without asking: choosing another item
    // asks Save / Discard / Keep editing; the editor follows library songs too.
    void unsavedChangesAreKept()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->selectItem(2); // Amazing Grace
        QVERIFY(ui.click("editMode"));
        QTRY_VERIFY(ui.item("editor")->isVisible());
        QTRY_COMPARE(ui.editor->title(), QStringLiteral("Amazing Grace"));
        const QString grace = ui.editor->presentationId();
        ui.editor->setTitle(QStringLiteral("Amazing Grace (edited)"));
        QVERIFY(ui.editor->dirty());

        ui.controller->selectItem(3); // another item, while the draft is dirty
        QTRY_VERIFY(ui.item("editorUnsaved")->isVisible());
        QCOMPARE(ui.editor->presentationId(), grace); // nothing dropped
        QVERIFY(ui.click("editorUnsavedKeep"));
        QTRY_VERIFY(!ui.item("editorUnsaved")->isVisible());
        QVERIFY(ui.editor->dirty());

        ui.controller->selectItem(4);
        QTRY_VERIFY(ui.item("editorUnsaved")->isVisible());
        QVERIFY(ui.click("editorUnsavedDiscard"));
        QTRY_VERIFY(!ui.editor->dirty());
        QCOMPARE(ui.editor->presentationId(), ui.controller->selectedPresentationId());
        QCOMPARE(Repository<Presentation>(ui.database()).get(grace).value().title, QStringLiteral("Amazing Grace"));

        // Save: kept, then the new item opens.
        ui.controller->selectItem(2);
        QTRY_COMPARE(ui.editor->presentationId(), grace);
        ui.editor->setTitle(QStringLiteral("Amazing Grace (saved)"));
        ui.controller->selectItem(3);
        QTRY_VERIFY(ui.item("editorUnsaved")->isVisible());
        QVERIFY(ui.click("editorUnsavedSave"));
        QTRY_COMPARE(ui.editor->presentationId(), ui.controller->selectedPresentationId());
        QCOMPARE(Repository<Presentation>(ui.database()).get(grace).value().title, QStringLiteral("Amazing Grace (saved)"));

        // Library songs one after another: the editor follows.
        QVERIFY(ui.controller->showSong(0));
        QTRY_COMPARE(ui.editor->presentationId(), ui.controller->selectedPresentationId());
        QVERIFY(ui.controller->showSong(1));
        QTRY_COMPARE(ui.editor->presentationId(), ui.controller->selectedPresentationId());
    }

    void editorWindow()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        const quint64 sequence = ui.show.scene().sequence;
        QVERIFY(ui.click("editMode"));
        QTRY_VERIFY(ui.item("editor")->isVisible());
        QVERIFY(ui.click("editorNew"));
        QTRY_VERIFY(ui.editor->canInsert());
        QVERIFY(ui.click("editorInsert-text"));
        QCOMPARE(ui.editor->elements().size(), 1);
        QVERIFY(ui.click("editorInsert-shape"));
        QVERIFY(ui.click("editorInsert-clock"));
        QVERIFY(ui.click("editorInsert-timer"));
        QCOMPARE(ui.editor->elements().size(), 4);

        // Select the text box on the canvas and drag it.
        ui.settle();
        QQuickItem *box = ui.item("editorElement-0");
        QVERIFY(box);
        // A point only the text box covers (x 300 of 1920; the others are
        // further right).
        const QPoint from = box->mapToScene(QPointF(box->width() * (300.0 - 192) / 1536, box->height() / 2)).toPoint();
        const QVariantMap before = ui.editor->selected();
        QTest::mousePress(ui.window, Qt::LeftButton, {}, from);
        for (int step = 1; step <= 5; ++step)
            QTest::mouseMove(ui.window, from + QPoint(step * 8, step * 4));
        QTest::mouseRelease(ui.window, Qt::LeftButton, {}, from + QPoint(40, 20));
        QCOMPARE(ui.editor->element(), 0);
        QVERIFY(ui.editor->selected().value("x").toDouble() > 192); // moved right of where it was added
        Q_UNUSED(before);

        // Style it from the panel.
        QVERIFY(ui.click("editorSizeUp"));
        QCOMPARE(ui.editor->selected().value("style").toMap().value("size").toInt(), 76);
        QVERIFY(ui.click("editorAlign-left"));
        QCOMPARE(ui.editor->selected().value("style").toMap().value("align").toString(), QStringLiteral("left"));
        QVERIFY(ui.click("editorSave"));
        QVERIFY2(!ui.editor->dirty(), qPrintable(ui.editor->message()));
        // LUMEN_EDITOR_DUMP=<file.png> keeps a picture of the editor.
        if (const QString dump = qEnvironmentVariable("LUMEN_EDITOR_DUMP"); !dump.isEmpty())
            ui.window->grabWindow().save(dump);
        // Nothing reached the screen from Edit mode.
        QCOMPARE(ui.show.scene().sequence, sequence);
    }
};

QTEST_MAIN(TestEditor)
#include "tst_editor.moc"
