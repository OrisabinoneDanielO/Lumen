#include "appearance.h"
#include "operatorharness.h"
#include "servicedata.h"
#include "songwords.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/songs/songwords.h"

#include <QJsonObject>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::data;
using namespace lumen::core::songs;

// The song words dialog (design/mockups/SongWords.html): reading typed words
// into parts and slides for the preview, adding a new song to the library
// (and plan), editing a song's words with and without the plan following,
// the song's own look, and fitting a 1024 x 768 window.
namespace {

QStringList texts(const WordsSlide &slide)
{
    QStringList out;
    for (const LyricLine &line : slide.lines)
        out << line.text;
    return out;
}

QStringList playedLabels(const SongWords &words)
{
    QStringList out;
    for (const PlayedSlide &p : words.played)
        out << words.trace.parts[std::size_t(p.part)].label;
    return out;
}

const QString sample = QStringLiteral(
    "Verse 1\n"
    "Blessed assurance, Jesus is mine!\n"
    "O what a foretaste of glory divine!\n"
    "Heir of salvation, purchase of God,\n"
    "Born of His Spirit, washed in His blood.\n"
    "\n"
    "Chorus\n"
    "This is my story, this is my song,\n"
    "Praising my Savior all the day long;\n"
    "\n"
    "Perfect submission, perfect delight,\n"
    "Visions of rapture now burst on my sight;\n"
    "Angels descending bring from above\n"
    "Echoes of mercy, whispers of love.\n"
    "\n"
    "Chorus\n"
    "\n"
    "© 1873 Public domain\n"
    "CCLI Song # 22324\n");

QString wordsIn(Database &db, const QString &presentationId)
{
    auto view = loadPresentationView(db, presentationId);
    QStringList out;
    for (const SlideView &s : view.value().slides)
        out << s.text;
    return out.join(u'\n');
}

int playedSlideCount(Database &db, const QString &presentationId)
{
    return int(loadPresentationView(db, presentationId).value().slides.size());
}

} // namespace

class TestSongWords : public QObject
{
    Q_OBJECT

private slots:
    // ---- reading the words (core) ----

    void partsFromLabelsAndBlankLines()
    {
        const SongWords words = readSongWords(sample, 2, {});
        QVERIFY2(words.ok, qPrintable(words.error));
        const auto &parts = words.trace.parts;
        QCOMPARE(int(parts.size()), 4);
        QCOMPARE(parts[0].label, QStringLiteral("Verse 1"));
        QCOMPARE(parts[0].kind, TextPart::Kind::Section);
        QCOMPARE(parts[0].headerLine, 0);
        QCOMPARE(parts[0].firstLine, 0);
        QCOMPARE(parts[0].lastLine, 4);
        QCOMPARE(parts[1].label, QStringLiteral("Chorus"));
        QCOMPARE(parts[1].headerLine, 6);
        // A part with no name: the next verse, named by Lumen.
        QCOMPARE(parts[2].label, QStringLiteral("Verse 2"));
        QVERIFY(parts[2].namedByLumen);
        QCOMPARE(parts[2].headerLine, -1);
        QCOMPARE(parts[2].firstLine, 10);
        // A name alone plays the part again.
        QCOMPARE(parts[3].kind, TextPart::Kind::Repeat);
        QCOMPARE(parts[3].label, QStringLiteral("Chorus"));
        QVERIFY(!parts[3].sameWords);
        // Credits at the bottom are details, not slides.
        QCOMPARE(words.trace.creditLines, (QList<int>{17, 18}));
        QCOMPARE(words.song.copyright, QStringLiteral("1873 Public domain"));
        QCOMPARE(words.song.ccli, QStringLiteral("22324"));
        // The same parts and order the importer stores.
        auto imported = parseTextSong(sample, QStringLiteral("x"));
        QCOMPARE(words.song.order, imported.value().order);
        QCOMPARE(words.song.order, (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus"}));
    }

    void slideNumbersFollowPlayOrder()
    {
        const SongWords words = readSongWords(sample, 2, {});
        // 4 + 2 + 4 + 2 lines at 2 a slide; the repeated chorus keeps counting.
        QCOMPARE(int(words.played.size()), 6);
        QCOMPARE(playedLabels(words), (QStringList{"Verse 1", "Verse 1", "Chorus", "Verse 2", "Verse 2", "Chorus"}));
        QCOMPARE(words.firstPlayed, (std::vector<int>{0, 2, 3, 5}));
        // Each slide knows the line its words start on.
        const auto &verse = words.slides[0];
        QCOMPARE(verse[0].firstLine, 1);
        QCOMPARE(verse[1].firstLine, 3);
        QCOMPARE(verse[1].lastLine, 4);
        QVERIFY(!verse[1].forced);
    }

    void autoSplitTwoFourAndFit()
    {
        const QString six = QStringLiteral("Verse 1\none\ntwo\nthree\nfour\nfive\nsix");
        auto sizes = [](const SongWords &w) {
            QList<int> out;
            for (const WordsSlide &s : w.slides[0])
                out << int(s.lines.size());
            return out;
        };
        QCOMPARE(sizes(readSongWords(six, 2, {})), (QList<int>{2, 2, 2}));
        QCOMPARE(sizes(readSongWords(six, 4, {})), (QList<int>{3, 3}));
        // Fit screen: as many as fit (here 5), then shared evenly.
        const LinesFit fiveFit = [](const QStringList &l) { return l.size() <= 5; };
        QCOMPARE(sizes(readSongWords(six, 0, fiveFit)), (QList<int>{3, 3}));
        const LinesFit allFit = [](const QStringList &l) { return l.size() <= 10; };
        QCOMPARE(sizes(readSongWords(six, 0, allFit)), (QList<int>{6}));
        // The library's split is the same function.
        std::vector<LyricLine> lines;
        for (const QString &t : QStringList{"one", "two", "three", "four", "five", "six"})
            lines.push_back({t, {}});
        QCOMPARE(int(splitLyricLines(lines, 4, {}).size()), 2);
    }

    void typedBreaksStartSlides()
    {
        const QString text = QStringLiteral("Verse 1\nfirst\nsecond\n---\nthird\nfourth\nfifth");
        const SongWords words = readSongWords(text, 2, {});
        QVERIFY(words.ok);
        const auto &slides = words.slides[0];
        QCOMPARE(int(slides.size()), 3); // first second | third fourth | fifth
        QCOMPARE(texts(slides[0]), (QStringList{"first", "second"}));
        QVERIFY(!slides[0].forced);
        QCOMPARE(texts(slides[1]), (QStringList{"third", "fourth"}));
        QVERIFY(slides[1].forced); // the break typed
        QCOMPARE(slides[1].firstLine, 4);
        QVERIFY(!slides[2].forced); // an auto split after it
        QCOMPARE(words.trace.parts[0].lastLine, 6);
    }

    void repeatsAndRepeatedLabels()
    {
        // Words written out again: the chorus, played again.
        const QString written = QStringLiteral("First verse here\nline two\n\nSing it out\nsing it loud\n\n"
                                               "Second verse here\nline two\n\nSing it out\nsing it loud");
        const SongWords again = readSongWords(written, 2, {});
        QCOMPARE(again.song.order, (QStringList{"Verse 1", "Chorus", "Verse 2", "Chorus"}));
        QCOMPARE(again.trace.parts[3].kind, TextPart::Kind::Repeat);
        QVERIFY(again.trace.parts[3].sameWords);
        QCOMPARE(int(again.played.size()), 4);

        // The same name with different words: a new part, numbered (as the
        // importer reads it).
        const QString twice = QStringLiteral("Chorus\nfirst words\n\nChorus\nother words");
        const SongWords numbered = readSongWords(twice, 2, {});
        QCOMPARE(numbered.trace.parts[1].kind, TextPart::Kind::Section);
        QCOMPARE(numbered.trace.parts[1].label, QStringLiteral("Chorus 2"));
        QCOMPARE(numbered.song.order, parseTextSong(twice, "x").value().order);

        // A name alone with nothing to repeat.
        const SongWords missing = readSongWords(QStringLiteral("Verse 1\nwords\n\nBridge"), 2, {});
        QCOMPARE(missing.trace.parts[1].kind, TextPart::Kind::Missing);
        QCOMPARE(missing.trace.parts[1].label, QStringLiteral("Bridge"));
        QCOMPARE(missing.firstPlayed[1], -1);

        // No words yet: not ok, but the trace still says what was typed.
        const SongWords empty = readSongWords(QStringLiteral("Chorus"), 2, {});
        QVERIFY(!empty.ok);
        QCOMPARE(int(empty.trace.parts.size()), 1);
        QVERIFY(empty.played.empty());
    }

    void titleLineAndHeaderNamingTheNextPart()
    {
        // A lone first line before named parts: the title (CCLI layout).
        const QString titled = QStringLiteral("My Song\n\nVerse 1\nhello there\n\nChorus\nsing along");
        const SongWords title = readSongWords(titled, 2, {});
        QCOMPARE(title.trace.titleLine, 0);
        QCOMPARE(title.song.title, QStringLiteral("My Song"));
        QCOMPARE(title.trace.parts[0].firstLine, 2);
        // "Chorus" alone, then words with no name: the name is for them.
        const QString named = QStringLiteral("Verse 1\nhello there\n\nChorus\n\nsing along now");
        const SongWords words = readSongWords(named, 2, {});
        QCOMPARE(int(words.trace.parts.size()), 2);
        QCOMPARE(words.trace.parts[1].label, QStringLiteral("Chorus"));
        QCOMPARE(words.trace.parts[1].kind, TextPart::Kind::Section);
        QCOMPARE(words.trace.parts[1].headerLine, 3);
        QCOMPARE(words.trace.parts[1].firstLine, 3);
        QCOMPARE(words.trace.parts[1].lastLine, 5);
    }

    // ---- the dialog's controller ----

    void previewFollowsTheWords()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        QVERIFY(words);
        QVERIFY(words->openNew());
        QCOMPARE(words->linesPerSlide(), 2); // as the app
        words->setTitle(QStringLiteral("Blessed Assurance"));
        words->setAuthor(QStringLiteral("Fanny Crosby"));
        words->setText(sample);
        words->flush();
        QCOMPARE(words->slides().size(), 6);
        QCOMPARE(words->parts().size(), 4);
        // Credit line on the first and last slide only.
        const auto slide = [&](int i) { return words->slides().at(i).toMap(); };
        QVERIFY(slide(0).value("footer").toString().startsWith("Blessed Assurance · Fanny Crosby"));
        QVERIFY(slide(5).value("footer").toString().contains("Fanny Crosby"));
        for (int i = 1; i < 5; ++i)
            QVERIFY(slide(i).value("footer").toString().isEmpty());
        QCOMPARE(slide(5).value("repeat").toBool(), true);
        QCOMPARE(slide(3).value("number").toInt(), 4);
        QVERIFY(slide(0).value("style").toMap().value("size").toInt() > 0);
        // The gutter's split marker: Verse 1 makes 2 slides.
        QCOMPARE(words->parts().at(0).toMap().value("slideCount").toInt(), 2);
        // The caret's line picks the slide.
        QCOMPARE(words->slideAtLine(1), 0);
        QCOMPARE(words->slideAtLine(4), 1);
        QCOMPARE(words->slideAtLine(5), 1); // blank line: the part above
        QCOMPARE(words->slideAtLine(15), 5);
        QCOMPARE(words->lineOfSlide(1), 3);
        // Slide size.
        words->setLinesPerSlide(4);
        QCOMPARE(words->slides().size(), 4);
        // Marks: credits are not slides.
        QCOMPARE(words->marks().size(), 1);
        // Naming a part and breaking a slide.
        const QVariantMap named = words->insertLabel(QStringLiteral("x\ny\n\nhello\nworld"), 5, QStringLiteral("Verse"));
        QCOMPARE(named.value("text").toString(), QStringLiteral("x\ny\n\nVerse 1\nhello\nworld"));
        const QVariantMap renamed = words->insertLabel(named.value("text").toString(), 0, QStringLiteral("Chorus"));
        QCOMPARE(renamed.value("text").toString(), QStringLiteral("Chorus\nx\ny\n\nVerse 1\nhello\nworld"));
        const QVariantMap again = words->insertLabel(renamed.value("text").toString(), 14, QStringLiteral("Bridge"));
        QCOMPARE(again.value("text").toString(), QStringLiteral("Chorus\nx\ny\n\nBridge\nhello\nworld"));
        const QVariantMap broken = words->insertBreak(QStringLiteral("a\nb\nc"), 3);
        QCOMPARE(broken.value("text").toString(), QStringLiteral("a\n---\nb\nc"));
        QCOMPARE(broken.value("cursor").toInt(), 6);
        words->cancel();
        QVERIFY(!words->isOpen());
    }

    void newSongGoesIntoTheLibraryAndPlan()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        Database &db = *ui.controller->database();
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        const int items = ui.controller->planCount();
        QCOMPARE(ui.controller->currentItem(), 0); // "Pre-service countdown" selected

        // Library > New song.
        QVERIFY(ui.click(QStringLiteral("libraryTab-0")));
        QVERIFY(ui.click(QStringLiteral("newSongButton")));
        QVERIFY(words->isOpen());
        QVERIFY(!words->editing());
        ui.settle();
        QVERIFY(ui.item(QStringLiteral("songWordsBox"))->isVisible());
        QVERIFY(words->addToPlan());
        QCOMPARE(words->addAfter(), QStringLiteral("Pre-service countdown"));
        // Typed into the words box.
        QQuickItem *box = ui.item(QStringLiteral("songWordsText"));
        QVERIFY(box);
        box->setProperty("text", sample);
        QCOMPARE(words->text(), sample);
        QVERIFY(!words->canSave()); // no title yet
        QQuickItem *title = ui.item(QStringLiteral("songWordsTitle"));
        title->forceActiveFocus();
        for (const char c : QByteArray("Blessed Assurance"))
            QTest::keyClick(ui.window, c);
        QCOMPARE(words->title(), QStringLiteral("Blessed Assurance"));
        QTRY_COMPARE(words->slides().size(), 6);
        QVERIFY(ui.click(QStringLiteral("songWordsSave")));
        QVERIFY2(!words->isOpen(), qPrintable(words->message()));

        // In the library, with the credits from the text...
        auto hits = ui.songs->search(QStringLiteral("Blessed Assurance"));
        QCOMPARE(int(hits.value().size()), 1);
        const QString id = hits.value().front().presentationId;
        const Presentation p = Repository<Presentation>(db).get(id).value();
        QCOMPARE(p.metadata.value("copyright").toString(), QStringLiteral("1873 Public domain"));
        QCOMPARE(p.metadata.value("ccliNumber").toString(), QStringLiteral("22324"));
        QCOMPARE(p.metadata.value("creditSlides").toString(), QStringLiteral("firstLast"));
        // ...stored as the preview showed it...
        QCOMPARE(playedSlideCount(db, id), 6);
        auto view = loadPresentationView(db, id).value();
        QVERIFY(!view.slides.front().footer.isEmpty());
        QVERIFY(view.slides[1].footer.isEmpty());
        QVERIFY(!view.slides.back().footer.isEmpty());
        // ...and in the plan after the selected item.
        QCOMPARE(ui.controller->planCount(), items + 1);
        QCOMPARE(qobject_cast<RowModel *>(ui.controller->plan())->get(1).value("title").toString(),
                 QStringLiteral("Blessed Assurance"));

        // Not into the plan when unticked.
        QVERIFY(words->openNew());
        words->setTitle(QStringLiteral("Another Song"));
        words->setText(QStringLiteral("Verse 1\nOnly in the library\nnot in the plan"));
        words->setAddToPlan(false);
        QVERIFY(words->save());
        QCOMPARE(ui.controller->planCount(), items + 1);
        QCOMPARE(int(ui.songs->search(QStringLiteral("Another Song")).value().size()), 1);

        // The same title and words again: refused, nothing added.
        QVERIFY(words->openNew());
        words->setTitle(QStringLiteral("Another Song"));
        words->setText(QStringLiteral("Verse 1\nOnly in the library\nnot in the plan"));
        QVERIFY(!words->save());
        QVERIFY(words->isOpen());
        QVERIFY(words->message().contains(QStringLiteral("already")));
        words->cancel();
    }

    // A chorus written once plays after every verse, as for imported songs.
    void typedSongPlaysTheChorusAfterEveryVerse()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        Database &db = *ui.controller->database();
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        QVERIFY(words->openNew());
        words->setTitle(QStringLiteral("Chorus Test Hymn"));
        words->setText(QStringLiteral("Verse 1\nfirst verse line\nfirst verse end\n\nChorus\nthe chorus line\nthe chorus end\n\n"
                                      "Verse 2\nsecond verse line\nsecond verse end\n\nVerse 3\nthird verse line\nthird verse end"));
        words->setAddToPlan(false);
        // The preview already counts the repeats...
        QTRY_COMPARE(words->slides().size(), 6);
        QVERIFY(words->save());
        // ...and the stored song plays them.
        auto hits = ui.songs->search(QStringLiteral("Chorus Test Hymn"));
        QCOMPARE(int(hits.value().size()), 1);
        const auto view = loadPresentationView(db, hits.value().front().presentationId).value();
        QStringList groups;
        for (const auto &slide : view.slides)
            groups << slide.group;
        QCOMPARE(groups, QStringList({"Verse 1", "Chorus", "Verse 2", "Chorus", "Verse 3", "Chorus"}));
    }

    // A background chosen in the song window shows when the song goes live.
    void backgroundChosenInTheWordsWindowShowsLive()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        ui.controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png"))});
        QVERIFY(words->openPlanItem(2));
        QVERIFY2(!words->backgrounds().isEmpty(), "no pictures or videos to choose");
        words->setBackground(0);
        const QString kind = words->backgrounds().front().toMap().value("kind").toString();
        QVERIFY(words->save());
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->itemHasOwnBackground());
        QVERIFY(ui.controller->goLive(0));
        const auto &bg = ui.show.scene().layer(core::show::Layer::Background).content;
        QCOMPARE(bg.kind, kind == QLatin1String("video") ? core::show::Content::Kind::Video : core::show::Content::Kind::Image);
    }

    // The song window in Light (and Dark): drawn in that look's colours.
    void songWindowInLight()
    {
        app::Appearance appearance;
        appearance.setMode(QStringLiteral("light"));
        appearance.setGlass(false);
        test::OperatorHarness ui;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.window->resize(1280, 953);
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        QVERIFY(words->openPlanItem(2));
        ui.settle();
        QTest::qWait(200);
        const QImage shot = ui.window->grabWindow();
        if (const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR"); !dir.isEmpty())
            QVERIFY(shot.save(dir + QStringLiteral("/song-words-light.png")));
        QQuickItem *box = ui.item(QStringLiteral("songWordsBox"));
        QVERIFY(box);
        // Its panels are light, not dark: the dialog's own background is.
        const QColor fill = box->property("color").value<QColor>();
        QVERIFY2(fill.lightnessF() > 0.8, qPrintable(fill.name()));
        words->cancel();
        appearance.setMode(QStringLiteral("system"));
    }

    void editedWordsReachThePlanWhenTicked()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        Database &db = *ui.controller->database();
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        QVERIFY(words->openPlanItem(2)); // Amazing Grace
        QVERIFY(words->editing());
        QCOMPARE(words->planUses(), 1);
        QCOMPARE(words->title(), QStringLiteral("Amazing Grace"));
        // The stored words, as typed: no breaks where the split makes them.
        QVERIFY(words->text().startsWith(QStringLiteral("Verse 1\nAmazing grace! How sweet the sound\n")));
        QVERIFY(!words->text().contains(QStringLiteral("---")));
        QCOMPARE(words->slides().size(), playedSlideCount(db, words->presentationId()));
        const QString id = words->presentationId();

        words->setText(words->text().replace(QStringLiteral("Amazing grace!"), QStringLiteral("Amazing love!")));
        QVERIFY(words->applyToPlan());
        QVERIFY(words->save());
        QVERIFY(wordsIn(db, id).contains(QStringLiteral("Amazing love!")));
        auto plan = loadPlan(db, ui.controller->planId()).value();
        QCOMPARE(plan.items[2].presentationId, id);
        QVERIFY(plan.items[2].slides.front().text.startsWith(QStringLiteral("Amazing love!")));
        QCOMPARE(int(ui.songs->search(QStringLiteral("Amazing love")).value().size()), 1);
    }

    void editedWordsLeaveThePlanWhenUnticked()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        Database &db = *ui.controller->database();
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        const int songsBefore = int(ui.songs->search(QString()).value().size());
        QVERIFY(words->openPlanItem(2));
        const QString id = words->presentationId();
        words->setText(words->text().replace(QStringLiteral("Amazing grace!"), QStringLiteral("Amazing love!")));
        words->setApplyToPlan(false);
        QVERIFY(words->save());

        // The library has the new words...
        QVERIFY(wordsIn(db, id).contains(QStringLiteral("Amazing love!")));
        // ...the plan keeps the old ones, on a copy the library leaves out.
        auto plan = loadPlan(db, ui.controller->planId()).value();
        QVERIFY(plan.items[2].presentationId != id);
        QVERIFY(plan.items[2].slides.front().text.startsWith(QStringLiteral("Amazing grace!")));
        QCOMPARE(plan.items[2].title, QStringLiteral("Amazing Grace"));
        auto hits = ui.songs->search(QStringLiteral("Amazing"));
        QCOMPARE(int(hits.value().size()), 1);
        QCOMPARE(hits.value().front().presentationId, id);
        QVERIFY(ui.songs->indexMissing().ok()); // the copy stays out of the index
        QCOMPARE(int(ui.songs->search(QStringLiteral("Amazing")).value().size()), 1);
        QCOMPARE(int(ui.songs->search(QString()).value().size()), songsBefore);
    }

    void songsOwnLookStoredAndCleared()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        Database &db = *ui.controller->database();
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        QVERIFY(words->openPlanItem(2));
        const QString id = words->presentationId();
        QVERIFY(!words->ownLook());
        const int themeSize = words->look().value("size").toInt();
        words->setStyle("size", themeSize + 8);
        words->setStyle("italic", true);
        words->setStyle("align", "left");
        words->setStyle("font", "Noto Serif");
        QVERIFY(words->ownLook());
        QVERIFY(words->look().value("sizeOwn").toBool());
        QVERIFY(words->look().value("italicOwn").toBool());
        QVERIFY(!words->look().value("boldOwn").toBool());
        // The preview uses it.
        const QVariantMap style = words->slides().at(0).toMap().value("style").toMap();
        QCOMPARE(style.value("italic").toBool(), true);
        QCOMPARE(style.value("align").toString(), QStringLiteral("left"));
        QVERIFY(words->save());

        // Kept with this song only, over its theme.
        const QJsonObject own = Repository<Presentation>(db).get(id).value().metadata.value("style").toObject();
        QCOMPARE(own.value("maxSize").toInt(), themeSize + 8);
        QCOMPARE(own.value("italic").toBool(), true);
        QCOMPARE(own.value("align").toString(), QStringLiteral("left"));
        QCOMPARE(own.value("font").toString(), QStringLiteral("Noto Serif"));
        QVERIFY(!own.contains("weight"));
        auto view = loadPresentationView(db, id).value();
        QVERIFY(view.style->italic);
        QCOMPARE(view.style->maxSize, themeSize + 8);
        QCOMPARE(view.style->font, QStringLiteral("Noto Serif"));
        // Another song keeps the theme's look.
        auto holy = loadPlan(db, ui.controller->planId()).value().items[3];
        QVERIFY(!holy.style->italic);
        QCOMPARE(holy.style->maxSize, themeSize);

        // Use theme look clears it.
        QVERIFY(words->openPresentation(id));
        QVERIFY(words->ownLook());
        QCOMPARE(words->look().value("size").toInt(), themeSize + 8);
        words->useThemeLook();
        QVERIFY(!words->ownLook());
        QVERIFY(words->save());
        QVERIFY(!Repository<Presentation>(db).get(id).value().metadata.contains("style"));
        QVERIFY(!loadPresentationView(db, id).value().style->italic);
    }

    void dialogFitsSmallScreens_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1024x768") << QSize(1024, 768);
        QTest::newRow("1280x1024 minus taskbar") << QSize(1280, 984);
    }

    void dialogFitsSmallScreens()
    {
        QFETCH(QSize, size);
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.window->resize(size);
        QTRY_COMPARE(ui.window->size(), size);
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        QVERIFY(words->openPlanItem(2));
        ui.settle();
        QQuickItem *box = ui.item(QStringLiteral("songWordsBox"));
        QVERIFY(box && box->isVisible());
        const QRectF window(QPointF(0, 0), QSizeF(size));
        const QRectF dialog = box->mapRectToScene(QRectF(0, 0, box->width(), box->height()));
        QVERIFY2(window.contains(dialog), qPrintable(QStringLiteral("dialog %1x%2").arg(dialog.width()).arg(dialog.height())));
        for (const char *name : {"songWordsTitle", "songWordsCcli", "songWordsToolbar", "songWordsLines-0",
                                 "songWordsText", "songWordsPreview", "songWordsSave", "songWordsCancel",
                                 "songWordsPlanCheck", "songWordsGutter"}) {
            QQuickItem *item = ui.item(QString::fromLatin1(name));
            QVERIFY2(item && item->isVisible(), name);
            const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            // Wholly inside the dialog (the words box may scroll: its top is).
            const QRectF check = QByteArray(name) == "songWordsText" || QByteArray(name) == "songWordsGutter"
                                     ? QRectF(r.topLeft(), QSizeF(r.width(), 40)) : r;
            QVERIFY2(dialog.adjusted(-0.5, -0.5, 0.5, 0.5).contains(check),
                     qPrintable(QStringLiteral("%1 at %2,%3 %4x%5").arg(name).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
        }
        // The words box and preview keep a usable size.
        QVERIFY(ui.item(QStringLiteral("songWordsWordsPane"))->height() >= 200);
        QVERIFY(ui.item(QStringLiteral("songWordsPreview"))->width() >= 280);
        // LUMEN_SONG_WORDS_DUMP=<folder> keeps a picture of the dialog.
        // (LUMEN_SCREENSHOT_DIR, which CI's Windows screenshots use, too.)
        const QString dump = qEnvironmentVariable("LUMEN_SONG_WORDS_DUMP").isEmpty() ? qEnvironmentVariable("LUMEN_SCREENSHOT_DIR")
                                                                                     : qEnvironmentVariable("LUMEN_SONG_WORDS_DUMP");
        if (!dump.isEmpty()) {
            words->setSlide(3);
            ui.settle();
            ui.window->grabWindow().save(QStringLiteral("%1/song-words-%2x%3.png").arg(dump).arg(size.width()).arg(size.height()));
        }
        // Esc cancels.
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QVERIFY(!words->isOpen());
        ui.settle();
        QVERIFY(!ui.item(QStringLiteral("songWordsBox"))->isVisible());
    }

    void planItemMenuOpensTheWords()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        auto *words = qobject_cast<SongWordsController *>(ui.controller->songWords());
        QQuickItem *planItem = ui.item(QStringLiteral("planItem-2"));
        QVERIFY(planItem);
        const QPoint at = planItem->mapToScene(QPointF(planItem->width() / 2, planItem->height() / 2)).toPoint();
        QTest::mouseClick(ui.window, Qt::RightButton, {}, at);
        QVERIFY(ui.click(QStringLiteral("itemEditWords")));
        QVERIFY(words->isOpen());
        QCOMPARE(words->title(), QStringLiteral("Amazing Grace"));
        // Ctrl+Enter saves.
        ui.settle();
        QTest::keyClick(ui.window, Qt::Key_Return, Qt::ControlModifier);
        QVERIFY2(!words->isOpen(), qPrintable(words->message()));
    }
};

QTEST_MAIN(TestSongWords)
#include "tst_song_words.moc"
