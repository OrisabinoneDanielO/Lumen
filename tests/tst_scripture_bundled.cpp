#include "operatorharness.h"
#include "livecontrol.h"
#include "remoteserver.h"

#include "lumen/core/scripture/biblestore.h"

#include <QFile>
#include <algorithm>
#include <QElapsedTimer>
#include <QUrl>
#include <QTemporaryDir>
#include <QDir>
#include <QStyleHints>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QTest>
#include <QUrlQuery>

using namespace lumen;
using namespace lumen::core::scripture;
using lumen::test::OperatorHarness;

// Batch 7 "Done when": "jn 3 16-18" shows the right verses in every bundled
// Bible.
//
// Every translation in bibles/manifest.json must be in the built bibles.db.
// For each, "jn 3 16-18" must give John 3:16, 17 and 18, labelled with the
// translation's own book name, starting with that translation's published
// wording of John 3:16, and with its copyright line. Then the same is done
// through the real window: Ctrl+B, type, pick the translation, Enter.
class TestScriptureBundled : public QObject
{
    Q_OBJECT

private:
    struct Expected
    {
        QString book;  // the translation's name for John
        QString start; // how its John 3:16 begins
    };
    QHash<QString, Expected> m_expected{
        {"engwebp", {"John", "For God so loved the world, that he gave his only born Son"}},
        {"eng-kjv2006", {"John", "For God so loved the world, that he gave his only begotten Son"}},
        {"engbsb", {"John", "For God so loved the world that He gave His one and only Son"}},
        {"eng-asv", {"John", "For God so loved the world, that he gave his only begotten Son"}},
        {"yor", {"Johanu", "“Nítorí Ọlọ́run fẹ́ aráyé tó bẹ́ẹ̀ gẹ́ẹ́"}},
        {"hausa", {"Yohanna", "Gama Allah ya ƙaunaci duniya sosai"}},
        {"ibo", {"Jọn", "Nʼihi na Chineke hụrụ ụwa nʼanya"}},
        {"swhonmm", {"Yohana", "“Kwa maana jinsi hii Mungu aliupenda ulimwengu"}},
        {"fraLSG", {"Jean", "Car Dieu a tant aimé le monde qu’il a donné son Fils unique"}},
        {"spaRV1909", {"Juan", "Porque de tal manera amó Dios al mundo, que ha dado á su Hijo unigénito"}},
        // Added 2026-11-27 (bibles/README.md).
        {"engBBE", {"John", "For God had such love for"}},
        {"engDBY", {"John", "For God so loved the world,"}},
        {"engDRA", {"John", "For God so loved the world,"}},
        {"enggnv", {"John", "For God so loued the worlde,"}},
        {"engylt", {"John", "for God did so love the"}},
        {"engwebster", {"John", "For God so loved the world,"}},
        {"eng-rv", {"John", "For God so loved the world,"}},
        {"engmsb", {"John", "For God so loved the world"}},
        {"englsv", {"John", "for God so loved the world"}},
        {"engULB", {"John", "For God so loved the world,"}},
        {"engfbv", {"John", "For God loved the world, and"}},
        {"twi", {"Yohane", "“Na sɛnea Onyankopɔn dɔɔ wiase ni,"}},
        {"twiasante", {"Yohane", "“Na sɛdeɛ Onyankopɔn dɔɔ ewiase nie;"}},
        {"ewe", {"Yohanes", "Elabena Mawu lɔ̃a xexea me ale"}},
        {"swhonen", {"Yohana", "“Kwa maana jinsi hii Mungu aliupenda"}},
        {"lin", {"Yoane", "Pamba te Nzambe alingaki mokili mingi"}},
        {"lug", {"Yokaana", "“Kubanga Katonda bwe yayagala ensi, bw’atyo"}},
        {"nya", {"Yohane", "“Pakuti Mulungu anakonda dziko lapansi, kotero"}},
        {"sna", {"Johani", "“Nokuti Mwari akada nyika nokudaro, kuti"}},
        {"kik", {"Johana", "“Nĩgũkorwo Ngai nĩendire kĩrĩndĩ, akĩruta Mũrũ"}},
        {"luo", {"Johana", "“Nikech Nyasaye nohero piny ahinya, omiyo"}},
        {"nde", {"UJohane", "UNkulunkulu walithanda ilizwe kangaka waze wanikela"}},
        {"porbrbsl", {"João", "Porque Deus amou o mundo de"}},
        {"deu1912", {"Johannes", "Also hat Gott die Welt geliebt,"}},
        {"frajnd", {"Jean", "Car Dieu a tant aimé le"}},
        {"cmn-cu89s", {"约翰福音", "「 神爱世人，甚至将他的独生子赐给他们"}},
        {"cmn-cu89t", {"約翰福音", "「上帝愛世人，甚至將他的獨生子賜給他們"}},
        {"kor", {"요한복음", "하나님이 세상을 이처럼 사랑하사 독생자를 주셨으니"}},
        {"russyn", {"Евангелие от Иоанна", "Ибо так возлюбил Бог мир, что"}},
        {"hin2017", {"यूहन्ना", "“क्योंकि परमेश्वर ने जगत से ऐसा"}},
        {"ita1927", {"Giovanni", "Poiché Iddio ha tanto amato il"}},
        {"nld", {"Johannes", "Want alzo lief heeft God de"}},
        {"vie1934", {"Giăng", "Vì Đức Chúa Trời yêu thương"}},
        {"mal", {"യോഹന്നാന്‍", "തന്‍റെ ഏകജാതനായ പുത്രനിൽ വിശ്വസിക്കുന്ന"}},
    };

    QJsonArray m_manifest;
    std::unique_ptr<BibleStore> m_store;
    BookNames m_names;

    // A translation's button, or (not among the eight quick ones) its row
    // in All translations, found by typing its title in the filter.
    static bool chooseTranslation(OperatorHarness &ui, const QString &id, const QString &title)
    {
        ui.settle();
        QQuickItem *chip = ui.item("translation-" + id);
        if (chip && chip->isVisible())
            return ui.click("translation-" + id);
        if (!ui.click("translationMore"))
            return false;
        QQuickItem *list = ui.item("translationList");
        if (!list || !QTest::qWaitFor([&] { return list->isVisible(); }, 2000))
            return false;
        // As typed (titles may be in any script).
        QQuickItem *filter = ui.item("translationFilter");
        if (!filter || !filter->setProperty("text", title))
            return false;
        if (!QTest::qWaitFor([&] { return ui.item("translationItem-" + id) != nullptr; }, 2000))
            return false;
        ui.settle();
        return ui.click("translationItem-" + id);
    }

    QJsonObject manifestEntry(const QString &id) const
    {
        for (const QJsonValue &value : m_manifest) {
            if (value.toObject().value("id").toString() == id)
                return value.toObject();
        }
        return {};
    }

private slots:
    void initTestCase()
    {
        // Its own settings name: on Windows QSettings keeps nothing without
        // one, and a real Lumen's settings are never touched.
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_scripture_bundled"));
        QFile manifest(QStringLiteral(LUMEN_BIBLES_MANIFEST));
        QVERIFY(manifest.open(QIODevice::ReadOnly));
        m_manifest = QJsonDocument::fromJson(manifest.readAll()).object().value("translations").toArray();
        QCOMPARE(m_manifest.size(), 44); // 10 from batch 7, 34 added 2026-11-27

        auto store = BibleStore::open(QStringLiteral(LUMEN_BIBLES_DB), true);
        QVERIFY2(store.ok(), store.ok() ? "" : qPrintable(store.error().message));
        m_store = std::move(store).value();
        QVERIFY(m_store->addBookNames(m_names).ok());
    }

    void everyManifestTranslationIsBundled()
    {
        const auto translations = m_store->translations();
        QVERIFY(translations.ok());
        QStringList bundled;
        for (const Translation &t : translations.value())
            bundled << t.id;
        QStringList listed;
        for (const QJsonValue &value : m_manifest)
            listed << value.toObject().value("id").toString();
        QCOMPARE(bundled, listed); // same set, same order as the buttons
        for (const Translation &t : translations.value()) {
            const QJsonObject entry = manifestEntry(t.id);
            QCOMPARE(t.copyright, entry.value("copyright").toString());
            QCOMPARE(t.licence, entry.value("licence").toString());
            QVERIFY2(!t.notice.isEmpty(), qPrintable(t.id + ": the package's copyright page is missing"));
        }
    }

    void john3v16to18_data()
    {
        QTest::addColumn<QString>("id");
        for (const QJsonValue &value : m_manifest)
            QTest::newRow(qPrintable(value.toObject().value("id").toString())) << value.toObject().value("id").toString();
    }

    void john3v16to18()
    {
        QFETCH(QString, id);
        QVERIFY2(m_expected.contains(id), qPrintable("no expectation written for " + id));
        const Expected expected = m_expected.value(id);

        auto reference = parseReference(QStringLiteral("jn 3 16-18"), m_names);
        QVERIFY(reference.ok());
        auto passage = m_store->passage(id, reference.value());
        QVERIFY2(passage.ok(), passage.ok() ? "" : qPrintable(passage.error().message));
        const Passage &p = passage.value();

        QCOMPARE(p.label, expected.book + QStringLiteral(" 3:16–18"));
        QCOMPARE(p.verses.size(), std::size_t(3));
        for (int i = 0; i < 3; ++i) {
            QCOMPARE(p.verses[std::size_t(i)].book, QStringLiteral("JHN"));
            QCOMPARE(p.verses[std::size_t(i)].chapter, 3);
            QCOMPARE(p.verses[std::size_t(i)].verse, 16 + i);
            QVERIFY(p.verses[std::size_t(i)].text.size() > 20);
            QVERIFY(!p.verses[std::size_t(i)].text.contains(u'\\')); // no markup left
            QVERIFY(!p.verses[std::size_t(i)].text.contains(u'|'));
        }
        QVERIFY2(p.verses[0].text.startsWith(expected.start), qPrintable(p.verses[0].text));
        QVERIFY(p.verses[0].text != p.verses[1].text);
        QCOMPARE(p.translation.copyright, manifestEntry(id).value("copyright").toString());

        // The translation's own spelling of the book works too.
        auto own = parseReference(expected.book + QStringLiteral(" 3:16-18"), m_names);
        QVERIFY(own.ok());
        QCOMPARE(own.value(), reference.value());
    }

    // Set LUMEN_SCREENSHOT_DIR to save the panel as the mockup shows it.
    void screenshot()
    {
        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        if (dir.isEmpty())
            QSKIP("LUMEN_SCREENSHOT_DIR not set");
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QQuickWindow *window = ui.item("scriptureDialog")->window(); // its own window
        for (const char c : QByteArray("rom 8 28-30"))
            QTest::keyClick(window, c);
        ui.settle();
        QTest::qWait(100);
        QVERIFY(window->grabWindow().save(dir + QStringLiteral("/scripture.png")));
        // A new passage: Up to the book, "j" fills in John.
        QTest::keyClick(window, Qt::Key_Up);
        QTest::keyClick(window, 'j');
        QTest::qWait(100);
        QVERIFY(window->grabWindow().save(dir + QStringLiteral("/scripture-typing.png")));
    }

    // The same through the operator window, for every translation.
    void quickSearchInTheWindow()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));

        for (const QJsonValue &value : m_manifest) {
            const QString id = value.toObject().value("id").toString();
            const Expected expected = m_expected.value(id);

            // Scripture is a window of its own (it stays open beside the
            // operator window); Ctrl+B opens it or brings it forward.
            // Back in the operator window (as clicking it would), Ctrl+B.
            ui.window->requestActivate();
            QTRY_VERIFY(ui.window->activeFocusItem());
            QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
            QTRY_VERIFY(ui.item("scriptureDialog"));
            QQuickItem *dialog = ui.item("scriptureDialog");
            QQuickWindow *scriptureWindow = dialog->window();
            QVERIFY(scriptureWindow != ui.window);
            QTRY_VERIFY(scriptureWindow->isVisible());
            QQuickItem *input = ui.item("scriptureReference");
            QTRY_VERIFY(input->hasActiveFocus());

            // Type it as an operator would.
            for (const char c : QByteArray("jn 3 16-18"))
                QTest::keyClick(scriptureWindow, c);
            QVERIFY2(chooseTranslation(ui, id, value.toObject().value("title").toString()), qPrintable(id));
            QCOMPARE(ui.scripture->label(), expected.book + QStringLiteral(" 3:16–18"));
            QCOMPARE(ui.scripture->verses().size(), 3);
            QTRY_VERIFY(ui.item("verse-2"));
            QCOMPARE(ui.item("scriptureCopyright")->property("text").toString(),
                     value.toObject().value("copyright").toString());

            // Enter: in Preview, not yet on the screen (the user's request:
            // "choosing a scripture should take it to the preview window
            // first"); Shift+Enter: on the screen. The window stays open.
            const QString liveBefore = ui.controller->liveText();
            QTest::keyClick(scriptureWindow, Qt::Key_Return);
            QTRY_VERIFY2(ui.controller->previewText().startsWith(expected.start), qPrintable(ui.controller->previewText()));
            QCOMPARE(ui.controller->liveText(), liveBefore);
            QTest::keyClick(scriptureWindow, Qt::Key_Return, Qt::ShiftModifier);
            QVERIFY(scriptureWindow->isVisible());
            QVERIFY2(ui.controller->liveText().startsWith(expected.start), qPrintable(ui.controller->liveText()));
            // Batch 8: the reference and the translation's copyright line are
            // the slide's footer (they ended the slide text in batch 7).
            const auto &live = ui.show.scene().layer(lumen::core::show::Layer::Slide).content;
            QCOMPARE(live.footer, QStringLiteral("%1 3:16 (%2) · %3")
                                      .arg(expected.book, value.toObject().value("abbreviation").toString(),
                                           value.toObject().value("copyright").toString()));
            QVERIFY(!live.style.isEmpty()); // drawn with the scripture theme
            QCOMPARE(ui.controller->slides()->property("count").toInt(), 3);

            // Enter twice: the first to Preview, the second on the screen.
            ui.controller->clearLayer(QStringLiteral("slide"));
            QVERIFY(ui.controller->liveText().isEmpty());
            QTest::keyClick(scriptureWindow, Qt::Key_Return);
            QVERIFY(ui.controller->liveText().isEmpty());
            QTest::keyClick(scriptureWindow, Qt::Key_Return);
            QTRY_VERIFY2(ui.controller->liveText().startsWith(expected.start), qPrintable(ui.controller->liveText()));
        }
    }

    // The reference stays in three parts: "j" fills in John (the rest
    // highlighted); Space goes on to the chapter and the verse; Left goes
    // back a part at a time, each highlighted to type over; Up goes to the
    // book. Enter: Preview; Shift+Enter: on the screen.
    // design/mockups/Scripture.html: a second translation side by side,
    // Fit to slide, and where the reference goes; kept when added to the plan.
    // A picture as the background of a passage: dropped on Preview while a
    // passage from the Scripture window is there, or used as the background,
    // it shows behind the verses (a real report: it worked for songs only).
    // At its smallest (640 x 420) and its usual size, every control of the
    // Scripture window is inside it and none overlaps another: the options
    // row wraps instead of running off the edge.
    // The translations used most come first in the Scripture window (counted
    // each time one is shown, previewed or added, and kept), taken when the
    // window opens so buttons do not move under the pointer.
    // Each test starts with the bundled order's first translation chosen.
    // (And with the window's other choices at their defaults.)
    void init()
    {
        for (const char *key : {"translation", "versesPerSlide", "referencePosition", "secondTranslation", "showCopyright"})
            QSettings().remove(QStringLiteral("scripture/") + QLatin1String(key));
    }

    // Verses per slide, the reference's place, side by side (and its second
    // translation) and the copyright choice are kept for the next start, too.
    void windowChoicesKeptForNextStart()
    {
        const QString kjvId = QStringLiteral("eng-kjv2006");
        int kjv = -1;
        {
            OperatorHarness ui;
            ui.bibles = m_store.get();
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            const QVariantList list = ui.scripture->translations();
            for (int i = 0; i < list.size(); ++i)
                if (list[i].toMap().value("id").toString() == kjvId)
                    kjv = i;
            QVERIFY(kjv > 0);
            QCOMPARE(ui.scripture->versesPerSlide(), 1);
            QCOMPARE(ui.scripture->referencePosition(), QStringLiteral("below"));
            QCOMPARE(ui.scripture->secondTranslation(), -1);
            QVERIFY(ui.scripture->showCopyright());
            ui.scripture->setVersesPerSlide(2);
            ui.scripture->setReferencePosition(QStringLiteral("lowerThird"));
            ui.scripture->setSecondTranslation(kjv);
            ui.scripture->setShowCopyright(false);
        }
        {
            OperatorHarness ui;
            ui.bibles = m_store.get();
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            QCOMPARE(ui.scripture->versesPerSlide(), 2);
            QCOMPARE(ui.scripture->referencePosition(), QStringLiteral("lowerThird"));
            QCOMPARE(ui.scripture->secondTranslation(), kjv);
            QVERIFY(!ui.scripture->showCopyright());
            ui.scripture->lookup(QStringLiteral("John 3:16"));
            QVERIFY(ui.scripture->preview());
            // Side by side off again is kept as off.
            ui.scripture->setSecondTranslation(-1);
        }
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QCOMPARE(ui.scripture->secondTranslation(), -1);
        QCOMPARE(ui.scripture->versesPerSlide(), 2);
    }

    // The translation chosen last is chosen again at the next start (found
    // in the feature audit, 2026-12-03: KJV was the first button, as the most
    // used, but WEB was chosen after every restart, so Enter showed WEB).
    void chosenTranslationKeptForNextStart()
    {
        QString kjvId = QStringLiteral("eng-kjv2006");
        int kjv = -1;
        {
            OperatorHarness ui;
            ui.bibles = m_store.get();
            QString error;
            QVERIFY2(ui.load(false, &error), qPrintable(error));
            const QVariantList list = ui.scripture->translations();
            for (int i = 0; i < list.size(); ++i)
                if (list[i].toMap().value("id").toString() == kjvId)
                    kjv = i;
            QVERIFY(kjv > 0);
            QCOMPARE(ui.scripture->translation(), 0);
            ui.scripture->selectTranslation(kjv);
        }
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QCOMPARE(ui.scripture->translation(), kjv);
        ui.scripture->lookup(QStringLiteral("John 3:16"));
        QVERIFY(ui.scripture->preview());
        QVERIFY2(ui.controller->previewText().startsWith(QStringLiteral("For God so loved the world, that he gave his only begotten Son")),
                 qPrintable(ui.controller->previewText()));
    }

    void mostUsedTranslationsFirst()
    {
        QSettings().remove(QStringLiteral("scripture/translationUses"));
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        app::ScriptureController &scripture = *ui.scripture;
        const auto indexOf = [&](const QString &id) {
            const QVariantList list = scripture.translations();
            for (int i = 0; i < list.size(); ++i)
                if (list[i].toMap().value("id").toString() == id)
                    return i;
            return -1;
        };
        const int kjv = indexOf(QStringLiteral("eng-kjv2006")), bsb = indexOf(QStringLiteral("engbsb"));
        QVERIFY(kjv >= 0 && bsb >= 0);
        scripture.selectTranslation(bsb);
        scripture.lookup(QStringLiteral("John 3:16"));
        QVERIFY(scripture.showNow());
        scripture.selectTranslation(kjv);
        for (const char *ref : {"John 3:16", "Psalm 23:1", "Romans 8:28"}) {
            scripture.lookup(QString::fromLatin1(ref));
            QVERIFY(scripture.preview());
        }
        QCOMPARE(scripture.translationUses().value(QStringLiteral("eng-kjv2006")).toInt(), 3);
        QCOMPARE(scripture.translationUses().value(QStringLiteral("engbsb")).toInt(), 1);
        // Kept for next time.
        QCOMPARE(QSettings().value(QStringLiteral("scripture/translationUses")).toMap().value(QStringLiteral("eng-kjv2006")).toInt(), 3);

        // The window opens: KJV first, then BSB, then the unused (WEB).
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        ui.settle();
        const auto xOf = [&](const char *id) {
            QQuickItem *chip = ui.item(QStringLiteral("translation-") + QLatin1String(id));
            return chip ? chip->mapToScene(QPointF(0, 0)) : QPointF(-1, -1);
        };
        const QPointF k = xOf("eng-kjv2006"), b = xOf("engbsb"), w = xOf("engwebp");
        QVERIFY(k.x() >= 0 && b.x() >= 0 && w.x() >= 0);
        const auto before = [](QPointF a, QPointF c) { return a.y() < c.y() - 1 || (qAbs(a.y() - c.y()) <= 1 && a.x() < c.x()); };
        QVERIFY2(before(k, b), "KJV (used 3 times) should come before BSB (once)");
        QVERIFY2(before(b, w), "BSB (used once) should come before WEB (not used)");
        QSettings().remove(QStringLiteral("scripture/translationUses"));
    }

    void scriptureWindowFitsSmall()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QQuickWindow *w = ui.item("scriptureDialog")->window();
        ui.scripture->lookup(QStringLiteral("John 3:16"));
        const QStringList names{"versesPerSlide-1", "versesPerSlide-2", "versesPerSlide-0", "referencePosition-below",
                                "referencePosition-above", "referencePosition-lowerThird", "copyrightOn", "copyrightOff",
                                "scriptureSlidePreview"};
        // As it opens: the whole slide preview shows without scrolling.
        {
            ui.settle();
            QQuickItem *preview = ui.item("scripturePreview");
            QQuickItem *column = ui.item("scripturePreviewColumn");
            QVERIFY(preview && column);
            const QRectF p = preview->mapRectToScene(QRectF(0, 0, preview->width(), preview->height()));
            const QRectF c = column->mapRectToScene(QRectF(0, 0, column->width(), column->height()));
            QVERIFY2(c.contains(p), qPrintable(QStringLiteral("the preview (%1..%2) runs past its column (%3..%4)")
                                                   .arg(p.top()).arg(p.bottom()).arg(c.top()).arg(c.bottom())));
        }
        for (const QSize size : {QSize(640, 420), QSize(900, 600), QSize(1280, 984)}) {
            w->resize(size);
            ui.settle();
            QTest::qWait(150);
            QList<QPair<QString, QRectF>> seen;
            for (const QString &name : names) {
                QQuickItem *item = ui.item(name);
                QVERIFY2(item && item->isVisible(), qPrintable(name));
                // In a scrolling column the item may be scrolled away; as a
                // person would, scroll to it first.
                OperatorHarness::scrollIntoView(item);
                const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
                QVERIFY2(QRectF(0, 0, w->width(), w->height()).adjusted(-0.5, -0.5, 0.5, 0.5).contains(r),
                         qPrintable(QStringLiteral("%1 outside the %2x%3 window: %4,%5 %6x%7").arg(name).arg(size.width()).arg(size.height())
                                        .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
                if (name != QLatin1String("scriptureSlidePreview"))
                    for (const auto &other : seen)
                        QVERIFY2(!r.adjusted(0.5, 0.5, -0.5, -0.5).intersects(other.second),
                                 qPrintable(name + QStringLiteral(" overlaps ") + other.first));
                seen.append({name, r});
            }
        }
    }

    void pictureBehindAPassage()
    {
        using lumen::core::show::Content;
        using lumen::core::show::Layer;
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png"))});
        int picture = -1;
        auto *media = qobject_cast<app::RowModel *>(ui.controller->media());
        for (int r = 0; r < media->count(); ++r)
            if (media->get(r).value("title").toString() == QLatin1String("bars-720p"))
                picture = r;
        QVERIFY(picture >= 0);
        app::ScriptureController &scripture = *ui.scripture;
        scripture.lookup(QStringLiteral("John 3:16"));
        QVERIFY(scripture.preview());
        QVERIFY(ui.click(QStringLiteral("libraryTab-2")));
        QTRY_VERIFY(ui.item(QStringLiteral("mediaCard-%1").arg(picture)));
        QVERIFY(ui.drag(QStringLiteral("mediaCard-%1").arg(picture), QStringLiteral("previewFrame")));
        QVERIFY(scripture.showNow());
        QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);
        // Side by side too.
        ui.controller->clearLayer(QStringLiteral("background"));
        QVERIFY(ui.drag(QStringLiteral("mediaCard-%1").arg(picture), QStringLiteral("liveFrame"))); // on screen now
        QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);
        scripture.lookup(QStringLiteral("John 3:17"));
        QVERIFY(scripture.showNow());
        QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image); // stays
    }

    // The operator's steps (2026-12-08): a song with its theme's picture is
    // live, then a passage whose scripture theme has a video: the video comes.
    void scriptureThemeVideoAfterASong()
    {
        using lumen::core::show::Content;
        using lumen::core::show::Layer;
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/bars-720p.png")),
                                    QUrl::fromLocalFile(QStringLiteral(LUMEN_MEDIA_DIR "/loop-1080p-vp9.webm"))});
        app::ThemeController &themes = *ui.themes;
        int picture = -1, video = -1;
        for (const QVariant &v : themes.mediaChoices()) {
            if (v.toMap().value("title") == QLatin1String("bars-720p"))
                picture = v.toMap().value("row").toInt();
            if (v.toMap().value("title") == QLatin1String("loop-1080p-vp9"))
                video = v.toMap().value("row").toInt();
        }
        QVERIFY(picture >= 0 && video >= 0);
        for (int i = 0; i < int(themes.themes().size()); ++i) {
            themes.select(i);
            if (!themes.isDefault())
                continue;
            if (themes.appliesTo() == QLatin1String("song"))
                QVERIFY(themes.setBackgroundMedia(picture));
            else if (themes.appliesTo() == QLatin1String("scripture"))
                QVERIFY(themes.setBackgroundMedia(video));
            else
                continue;
            QVERIFY(themes.save());
        }
        ui.controller->selectItem(2); // Amazing Grace
        QVERIFY(ui.controller->goLive(0));
        QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);
        app::ScriptureController &scripture = *ui.scripture;
        scripture.lookup(QStringLiteral("John 3:16"));
        QVERIFY(scripture.preview());
        QVERIFY(scripture.showNow());
        QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);
        // A background picked from the media for the song stays with the
        // song; the next passage brings the scripture theme's video.
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        int pictureCard = -1;
        auto *cards = qobject_cast<app::RowModel *>(ui.controller->media());
        for (int r = 0; r < cards->count(); ++r)
            if (cards->get(r).value("title").toString() == QLatin1String("bars-720p"))
                pictureCard = r;
        QVERIFY(ui.controller->useAsBackground(pictureCard));
        QVERIFY(ui.controller->goLive(1)); // the same song: the picked picture stays
        QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Image);
        scripture.lookup(QStringLiteral("John 3:17"));
        QVERIFY(scripture.showNow());
        QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);
        // And a Bible reading from the plan.
        ui.controller->selectItem(2);
        QVERIFY(ui.controller->goLive(0));
        auto *plan = qobject_cast<app::RowModel *>(ui.controller->plan());
        for (int r = 0; r < plan->count(); ++r)
            if (plan->get(r).value("kind").toString() == QLatin1String("BIBLE")) {
                ui.controller->selectItem(r);
                QVERIFY(ui.controller->goLive(0));
                QCOMPARE(ui.show.scene().layer(Layer::Background).content.kind, Content::Kind::Video);
            }
    }

    void slideOptions()
    {
        using lumen::core::show::Content;
        using lumen::core::show::Layer;
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QVERIFY(ui.click("translation-engwebp"));
        app::ScriptureController &scripture = *ui.scripture;
        // The window's SLIDE PREVIEW draws the verse, not a black box; a
        // reference that is not understood says why instead.
        // (Regression: "Isaiah 42:16" read as "1 saiah" left it black.)
        scripture.lookup(QStringLiteral("Isaiah 42:16"));
        QVERIFY2(scripture.error().isEmpty(), qPrintable(scripture.error()));
        ui.settle();
        {
            QQuickItem *preview = ui.item("scriptureSlidePreview");
            QVERIFY(preview);
            QVERIFY(preview->width() > 0 && preview->height() > 0);
            // SlideFrame holds two SlideContents (composed and themed text):
            // the themed one's body is the one drawn.
            const QQuickItem *body = nullptr;
            for (const QQuickItem *candidate : preview->findChildren<QQuickItem *>(QStringLiteral("bodyText")))
                body = candidate->isVisible() ? candidate : body;
            QVERIFY(body);
            QVERIFY2(body->property("text").toString().contains(QStringLiteral("blind")),
                     qPrintable(body->property("text").toString()));
            QVERIFY(!ui.item("scripturePreviewEmpty")->isVisible());
            scripture.lookup(QStringLiteral("Hezekiah 1:1"));
            ui.settle();
            QVERIFY(ui.item("scripturePreviewEmpty")->isVisible());
        }
        scripture.lookup(QStringLiteral("jn 3 16-18"));
        QCOMPARE(scripture.item().slides.size(), std::size_t(3));
        QCOMPARE(scripture.firstSlideVerses(), 1);

        // Fit to slide: three short verses share a slide.
        QVERIFY(ui.click("versesPerSlide-0"));
        QCOMPARE(scripture.versesPerSlide(), 0);
        QVERIFY(scripture.item().slides.size() < 3);
        QVERIFY(scripture.firstSlideVerses() >= 2);
        QVERIFY(scripture.item().slides.front().text.contains(QStringLiteral("17 ")));

        // The reference above the text, then the lower third.
        const auto liveStyle = [&] { return ui.show.scene().layer(Layer::Slide).content.style; };
        QVERIFY(ui.click("referencePosition-above"));
        QVERIFY(scripture.showNow());
        QCOMPARE(liveStyle().value("footerPosition").toString(), QStringLiteral("above"));
        QVERIFY(ui.click("referencePosition-lowerThird"));
        QVERIFY(scripture.showNow());
        QCOMPARE(liveStyle().value("valign").toString(), QStringLiteral("bottom"));
        QVERIFY(ui.show.scene().layer(Layer::Slide).content.text.startsWith(QStringLiteral("16 For God so loved")));

        // Side by side with Yoruba: two columns, each with its own reference
        // directly under it (in its own language), and the credits below.
        QVERIFY(ui.click("referencePosition-below"));
        QVERIFY(ui.click("versesPerSlide-1"));
        QVERIFY(ui.click("second-yor"));
        QVERIFY(scripture.secondTranslation() >= 0);
        QVERIFY(scripture.previewSecondText().startsWith(m_expected["yor"].start));
        // The window's preview draws that slide as the output will.
        QCOMPARE(scripture.previewSlide().value("elements").toList().size(), 6);
        QTRY_VERIFY(ui.item("scriptureSlidePreview")->isVisible());
        QVERIFY(scripture.showNow());
        const Content live = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(live.kind, Content::Kind::Composed);
        const auto text = [](const Content &c, int i) { return c.elements[i].toObject().value("text").toString(); };
        const auto frameOf = [](const Content &c, int i) { return c.elements[i].toObject().value("frame").toArray(); };
        QCOMPARE(live.elements.size(), 6); // two passages, two references, two credits
        QVERIFY(text(live, 0).startsWith(m_expected["engwebp"].start));
        QVERIFY(text(live, 1).startsWith(m_expected["yor"].start));
        QCOMPARE(text(live, 2), QStringLiteral("John 3:16 (WEB)"));
        QCOMPARE(text(live, 3), QStringLiteral("Johanu 3:16 (Yorùbá)"));
        for (int column : {0, 1}) {
            const QJsonArray words = frameOf(live, column);
            const QJsonArray reference = frameOf(live, column + 2);
            QCOMPARE(reference[0].toDouble(), words[0].toDouble()); // the same column
            const double gap = reference[1].toDouble() - (words[1].toDouble() + words[3].toDouble());
            QVERIFY2(gap >= 0 && gap < 20, qPrintable(QString::number(gap))); // directly under
        }
        // Placed as a normal slide's text: the passages and references as
        // one block, centred (not pushed to the bottom).
        {
            const QJsonArray words = frameOf(live, 0);
            const QJsonArray reference = frameOf(live, 2);
            const double blockTop = words[1].toDouble();
            const double blockBottom = reference[1].toDouble() + reference[3].toDouble();
            const double middle = (blockTop + blockBottom) / 2;
            QVERIFY2(middle > 420 && middle < 560, qPrintable(QString::number(middle)));
        }
        // Each translation's copyright under its own reference.
        QCOMPARE(text(live, 4), QStringLiteral("World English Bible. Public domain."));
        QVERIFY(text(live, 5).contains(QStringLiteral("Biblica")));
        for (int column : {0, 1}) {
            const QJsonArray reference = frameOf(live, column + 2);
            const QJsonArray credit = frameOf(live, column + 4);
            QCOMPARE(credit[0].toDouble(), reference[0].toDouble());
            QCOMPARE(credit[1].toDouble(), reference[1].toDouble() + reference[3].toDouble());
        }

        // Copyright line hidden: the public-domain WEB's goes; the Yoruba
        // Bible keeps a short credit (CC BY-SA asks for one), on the first
        // slide of the passage only.
        QVERIFY(ui.click("copyrightOff"));
        QVERIFY(!scripture.showCopyright());
        scripture.lookup(QStringLiteral("jn 3 16-17"));
        QVERIFY(scripture.showNow());
        const Content hidden = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(hidden.elements.size(), 5);
        QCOMPARE(text(hidden, 4), QStringLiteral("Yorùbá © Biblica, CC BY-SA 4.0"));
        QCOMPARE(frameOf(hidden, 4)[0].toDouble(), frameOf(hidden, 3)[0].toDouble()); // under the Yoruba
        QVERIFY(ui.controller->goLive(1));
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content.elements.size(), 4); // no credit

        // Added to the plan, it comes back the same.
        QVERIFY(scripture.addToPlan());
        const int last = ui.controller->plan()->property("count").toInt() - 1;
        ui.controller->selectItem(last);
        QVERIFY(ui.controller->itemTitle().contains(QStringLiteral("+")));
        QVERIFY(ui.controller->goLive(1));
        const Content fromPlan = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(fromPlan.kind, Content::Kind::Composed);
        QCOMPARE(fromPlan.elements.size(), 4); // the credit is on slide 1
        QCOMPARE(text(fromPlan, 3), QStringLiteral("Johanu 3:17 (Yorùbá)"));
        QVERIFY(ui.controller->goLive(0));
        const Content firstFromPlan = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(text(firstFromPlan, 4), QStringLiteral("Yorùbá © Biblica, CC BY-SA 4.0"));
        QCOMPARE(frameOf(firstFromPlan, 4)[0].toDouble(), frameOf(firstFromPlan, 3)[0].toDouble()); // still under the Yoruba

        // One public-domain translation with the line hidden: just the
        // reference. Shown again: the copyright is back.
        QVERIFY(ui.click("second-off"));
        QCOMPARE(scripture.secondTranslation(), -1);
        QVERIFY(scripture.showNow());
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content.footer, QStringLiteral("John 3:16 (WEB)"));
        // Yoruba alone, hidden: the short credit on the first slide only,
        // also after a trip through the plan.
        QVERIFY(ui.click("translation-yor"));
        QVERIFY(scripture.showNow());
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content.footer,
                 QStringLiteral("Johanu 3:16 (Yorùbá) · Yorùbá © Biblica, CC BY-SA 4.0"));
        QVERIFY(ui.controller->goLive(1));
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content.footer, QStringLiteral("Johanu 3:17 (Yorùbá)"));
        QVERIFY(scripture.addToPlan());
        ui.controller->selectItem(ui.controller->plan()->property("count").toInt() - 1);
        QVERIFY(ui.controller->goLive(0));
        QVERIFY(ui.show.scene().layer(Layer::Slide).content.footer.endsWith(QStringLiteral("Yorùbá © Biblica, CC BY-SA 4.0")));
        QVERIFY(ui.controller->goLive(1));
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content.footer, QStringLiteral("Johanu 3:17 (Yorùbá)"));
        QVERIFY(ui.click("translation-engwebp"));
        QVERIFY(ui.click("copyrightOn"));
        QVERIFY(scripture.showNow());
        QCOMPARE(ui.show.scene().layer(Layer::Slide).content.footer,
                 QStringLiteral("John 3:16 (WEB) · World English Bible. Public domain."));

        // The reference above, added and reloaded: still above.
        QVERIFY(ui.click("referencePosition-above"));
        QVERIFY(scripture.addToPlan());
        ui.controller->selectItem(ui.controller->plan()->property("count").toInt() - 1);
        QVERIFY(ui.controller->goLive(0));
        QCOMPARE(liveStyle().value("footerPosition").toString(), QStringLiteral("above"));
    }

    // A church brings its own Bible: OpenLP CSV (books.csv and verses.csv),
    // picked by its verses.csv, named after its folder, looked up like any.
    void addOwnBible()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTemporaryDir dir;
        auto user = BibleStore::open(dir.filePath(QStringLiteral("user-bibles.db")), false);
        QVERIFY(user.ok());
        ui.scripture->setStores(m_store.get(), user.value().get());
        const int before = int(ui.scripture->translations().size());
        QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("YorubaBible1900")));
        QFile books(dir.filePath(QStringLiteral("YorubaBible1900/books.csv")));
        QFile verses(dir.filePath(QStringLiteral("YorubaBible1900/verses.csv")));
        QVERIFY(books.open(QIODevice::WriteOnly) && verses.open(QIODevice::WriteOnly));
        books.write("43,2,\"Johanu\",\"Joh\"\n");
        verses.write("Johanu,3,16,\" 16 Nitori Ọlọrun fẹ araiye tobẹ̃ gẹ\"\nJohanu,3,17,\"Nitori Ọlọrun kò rán Ọmọ rẹ̀\"\n");
        books.close();
        verses.close();
        const QString summary = ui.scripture->addBible(QUrl::fromLocalFile(dir.filePath(QStringLiteral("YorubaBible1900/verses.csv"))));
        QVERIFY2(summary.startsWith(QStringLiteral("Added YorubaBible1900")), qPrintable(summary));
        QCOMPARE(int(ui.scripture->translations().size()), before + 1);
        int added = -1;
        for (int i = 0; i < ui.scripture->translations().size(); ++i) {
            if (ui.scripture->translations().at(i).toMap().value("id").toString() == QStringLiteral("user-yorubabible1900"))
                added = i;
        }
        QVERIFY(added >= 0);
        ui.scripture->selectTranslation(added);
        ui.scripture->lookup(QStringLiteral("johanu 3 16"));
        QCOMPARE(ui.scripture->label(), QStringLiteral("Johanu 3:16"));
        QCOMPARE(ui.scripture->previewText(), QStringLiteral("Nitori Ọlọrun fẹ araiye tobẹ̃ gẹ"));
        // The operator is reminded to check its licence (under the preview);
        // the slides never show that reminder (the user's request).
        QVERIFY(ui.scripture->copyright().contains(QStringLiteral("check its licence")));
        QVERIFY(!ui.scripture->previewSlide().value("footer").toString().contains(QStringLiteral("licence")));
        QVERIFY(!ui.scripture->previewSlide().value("footer").toString().contains(QStringLiteral("Added from a file")));
        ui.scripture->setStores(m_store.get(), nullptr);
    }

    // Finding a verse by its words, as in EasyWorship: all the words, a
    // phrase in quotes, without accents; a click puts it in the reference.
    // The library's search box: a Bible reference found there goes to Preview.
    void referenceFromTheLibrarySearch()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        app::ScriptureController &scripture = *ui.scripture;
        QVERIFY(scripture.isReference(QStringLiteral("john 3:16")));
        QVERIFY(scripture.isReference(QStringLiteral("ps 23")));
        QVERIFY(!scripture.isReference(QStringLiteral("amazing grace")));
        QVERIFY(!scripture.isReference(QStringLiteral("john")));
        ui.settle();
        auto *search = ui.item(QStringLiteral("librarySearch"));
        QVERIFY(search);
        search->setProperty("text", QStringLiteral("john 3:16"));
        ui.settle();
        QVERIFY(ui.item(QStringLiteral("matchScripture"))->isVisible());
        QVERIFY(ui.click(QStringLiteral("matchScripture")));
        QVERIFY2(ui.controller->previewText().contains(QStringLiteral("loved the world")), qPrintable(ui.controller->previewText()));
    }

    // The phone remote's Bible tab: a reference's verses or a word search,
    // without changing what the operator sees; then Preview or Show now.
    void scriptureFromThePhone()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        lumen::app::LiveControl control(*ui.controller);
        control.setScripture(ui.scripture.get());
        lumen::app::RemoteServer remote(control, 0);
        remote.setEnabled(true);
        const QString base = QStringLiteral("http://127.0.0.1:%1/api/").arg(remote.port());
        auto http = [&](const QString &path, const QJsonObject *body = nullptr) {
            QNetworkAccessManager network;
            QNetworkRequest request{QUrl(base + path)};
            request.setRawHeader("X-Lumen-Code", remote.code().toUtf8());
            request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            QNetworkReply *reply = body ? network.post(request, QJsonDocument(*body).toJson()) : network.get(request);
            QEventLoop loop;
            QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
            loop.exec();
            const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
            reply->deleteLater();
            return json;
        };
        const QString before = ui.controller->previewText();

        // The translations, with the one chosen here marked.
        const QJsonArray translations = http(QStringLiteral("translations")).value("translations").toArray();
        QVERIFY(translations.size() >= 10);
        int web = -1;
        for (const QJsonValue &t : translations)
            if (t.toObject().value("abbreviation").toString() == QLatin1String("WEB"))
                web = t.toObject().value("index").toInt();
        QVERIFY(web >= 0);

        // A reference: its verses. Nothing changes on the operator's side.
        QJsonObject found = http(QStringLiteral("scripture?q=%1&translation=%2")
                                     .arg(QString::fromLatin1(QUrl::toPercentEncoding(QStringLiteral("john 3:16-17"))))
                                     .arg(web));
        QVERIFY2(found.value("ok").toBool(), qPrintable(found.value("error").toString()));
        QCOMPARE(found.value("kind").toString(), QStringLiteral("passage"));
        QCOMPARE(found.value("verses").toArray().size(), 2);
        QVERIFY(found.value("verses").toArray().first().toObject().value("text").toString().contains(QStringLiteral("loved the world")));
        QCOMPARE(ui.controller->previewText(), before);
        // Words: matching verses.
        found = http(QStringLiteral("scripture?q=%1&translation=%2")
                         .arg(QString::fromLatin1(QUrl::toPercentEncoding(QStringLiteral("love one another")))).arg(web));
        QCOMPARE(found.value("kind").toString(), QStringLiteral("words"));
        QVERIFY(!found.value("results").toArray().isEmpty());
        // Nonsense: a reason.
        found = http(QStringLiteral("scripture?q=%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(QStringLiteral("zzz 99:99")))));
        QVERIFY(!found.value("ok").toBool() || found.value("kind").toString() == QLatin1String("words"));

        // Preview, then Show now.
        QJsonObject body{{"reference", "john 3:16"}, {"show", false}, {"translation", web}};
        QVERIFY(http(QStringLiteral("scripture"), &body).value("ok").toBool());
        QVERIFY2(ui.controller->previewText().contains(QStringLiteral("loved the world")), qPrintable(ui.controller->previewText()));
        body.insert("show", true);
        QVERIFY(http(QStringLiteral("scripture"), &body).value("ok").toBool());
        QVERIFY(ui.show.scene().layer(lumen::core::show::Layer::Slide).content.text.contains(QStringLiteral("loved the world"))
                || !ui.show.scene().layer(lumen::core::show::Layer::Slide).content.elements.isEmpty());
        // Not a reference: refused with a reason.
        body.insert("reference", "love one another");
        const QJsonObject refused = http(QStringLiteral("scripture"), &body);
        QVERIFY(!refused.value("ok").toBool());
        QVERIFY(!refused.value("error").toString().isEmpty());
    }

    // Verse ◀ ▶ (on the screen too once shown), bookmarks for the
    // sermon's readings, and the passages used lately.
    void versesBookmarksAndRecent()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QVERIFY(ui.click("translation-engwebp"));
        app::ScriptureController &scripture = *ui.scripture;
        scripture.lookup(QStringLiteral("john 3:16"));
        // Previewed: Verse ▶ only moves along.
        QVERIFY(scripture.preview());
        QCOMPARE(scripture.recent().first().toMap().value("label").toString(), scripture.label());
        ui.settle();
        QVERIFY(ui.click("verseNext"));
        QCOMPARE(scripture.label(), QStringLiteral("John 3:17"));
        const auto liveText = [&] { return ui.show.scene().layer(lumen::core::show::Layer::Slide).content.text; };
        QVERIFY(!liveText().contains(QStringLiteral("judge the world")));
        // Shown: Verse ▶ shows the next one too.
        QVERIFY(scripture.showNow());
        QVERIFY(liveText().contains(QStringLiteral("judge the world")));
        QVERIFY(ui.click("verseNext"));
        QCOMPARE(scripture.label(), QStringLiteral("John 3:18"));
        QVERIFY2(liveText().contains(QStringLiteral("believes")), qPrintable(liveText()));
        QVERIFY(ui.click("versePrevious"));
        QCOMPARE(scripture.label(), QStringLiteral("John 3:17"));
        QVERIFY2(liveText().contains(QStringLiteral("judge the world")), qPrintable(liveText()));
        QCOMPARE(scripture.recent().first().toMap().value("label").toString(), QStringLiteral("John 3:17"));
        // Across chapters, both ways.
        scripture.lookup(QStringLiteral("john 3:36"));
        QCOMPARE(scripture.step(1).value("label").toString(), QStringLiteral("John 4:1"));
        QCOMPARE(scripture.step(-1).value("label").toString(), QStringLiteral("John 3:36"));
        scripture.lookup(QStringLiteral("rev 22:21"));
        QVERIFY(scripture.step(1).isEmpty()); // the end of the Bible
        scripture.lookup(QStringLiteral("gen 1:1"));
        QVERIFY(scripture.step(-1).isEmpty());
        // A range goes on after its last verse.
        scripture.lookup(QStringLiteral("ps 23:1-3"));
        QCOMPARE(scripture.step(1).value("label").toString(), QStringLiteral("Psalms 23:4"));

        // Bookmarks.
        scripture.lookup(QStringLiteral("rom 8:28"));
        const int before = scripture.bookmarks().size();
        if (scripture.bookmarked())
            scripture.toggleBookmark();
        ui.settle();
        QVERIFY(ui.click("bookmarkToggle"));
        QVERIFY(scripture.bookmarked());
        const int at = int(scripture.bookmarks().size()) - 1;
        QCOMPARE(scripture.bookmarks().at(at).toMap().value("label").toString(), QStringLiteral("Romans 8:28"));
        scripture.lookup(QStringLiteral("john 1:1"));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("bookmark-%1").arg(at)));
        QCOMPARE(scripture.label(), QStringLiteral("Romans 8:28"));
        scripture.removeBookmark(at);
        QVERIFY(!scripture.bookmarked());
        QVERIFY(scripture.bookmarks().size() <= before);
        // Recent: newest first, no repeats, five at most.
        QCOMPARE(scripture.recent().first().toMap().value("label").toString(), QStringLiteral("John 3:17"));
        QVERIFY(scripture.recent().size() <= 5);
        QVERIFY(ui.click("recent-0"));
        QCOMPARE(scripture.label(), QStringLiteral("John 3:17"));
        // Only the last five are kept.
        for (const char *reference : {"ps 23:1", "ps 23:2", "ps 23:3", "ps 23:4", "ps 23:5", "ps 23:6"}) {
            scripture.lookup(QString::fromLatin1(reference));
            QVERIFY(scripture.preview());
        }
        QCOMPARE(scripture.recent().size(), 5);
        QCOMPARE(scripture.recent().first().toMap().value("label").toString(), QStringLiteral("Psalms 23:6"));
        QCOMPARE(scripture.recent().last().toMap().value("label").toString(), QStringLiteral("Psalms 23:2"));
    }

    void findVersesByWords()
    {
        // The store: quick, in Bible order, accents and case ignored.
        QElapsedTimer timer;
        timer.start();
        int total = 0;
        auto hits = m_store->search(QStringLiteral("engwebp"), QStringLiteral("love one another"), 100, &total);
        QVERIFY(hits.ok());
        qInfo("\"love one another\": %d verses in %lld ms", total, timer.elapsed());
        QVERIFY(timer.elapsed() < 1500);
        QVERIFY(total >= 5);
        const auto john = std::find_if(hits.value().begin(), hits.value().end(),
                                       [](const VerseHit &h) { return h.book == QLatin1String("JHN") && h.chapter == 13 && h.verse == 34; });
        QVERIFY(john != hits.value().end());
        QVERIFY(bookOrdinal(hits.value().front().book) <= bookOrdinal(hits.value().back().book));
        auto phrase = m_store->search(QStringLiteral("engwebp"), QStringLiteral("\"In the beginning\""));
        QVERIFY(phrase.ok() && !phrase.value().empty());
        QCOMPARE(phrase.value().front().book, QStringLiteral("GEN"));
        auto yoruba = m_store->search(QStringLiteral("yor"), QStringLiteral("olorun fe araye"));
        QVERIFY(yoruba.ok());
        QVERIFY(std::any_of(yoruba.value().begin(), yoruba.value().end(),
                            [](const VerseHit &h) { return h.book == QLatin1String("JHN") && h.chapter == 3 && h.verse == 16; }));
        QVERIFY(m_store->search(QStringLiteral("engwebp"), QStringLiteral("zzqqxx")).value().empty());

        // In the window.
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QVERIFY(ui.click("translation-engwebp"));
        QVERIFY(ui.click("scriptureFind"));
        QQuickWindow *window = ui.item("scriptureDialog")->window();
        for (const char c : QByteArray("love one another"))
            QTest::keyClick(window, c);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(ui.scripture->wordResults().size() >= 5);
        QVERIFY(ui.scripture->wordSummary().contains(QStringLiteral("WEB")));
        int row = -1;
        for (int i = 0; i < ui.scripture->wordResults().size(); ++i) {
            if (ui.scripture->wordResults().at(i).toMap().value("label").toString() == QStringLiteral("John 13:34"))
                row = i;
        }
        QVERIFY(row >= 0);
        QTRY_VERIFY(ui.item(QStringLiteral("wordResult-%1").arg(row)));
        ui.settle();
        QVERIFY(ui.click(QStringLiteral("wordResult-%1").arg(row)));
        QTRY_COMPARE(ui.scripture->label(), QStringLiteral("John 13:34"));
        QVERIFY(ui.scripture->previewText().contains(QStringLiteral("love one another")));
        // Another translation: the same words searched there.
        QVERIFY(ui.click("translation-eng-kjv2006"));
        QTRY_VERIFY(ui.scripture->wordSummary().contains(QStringLiteral("KJV")));
    }

    void referencePartsInTheWindow()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QQuickWindow *window = ui.item("scriptureDialog")->window();
        QVERIFY(ui.click("translation-engwebp"));
        QQuickItem *book = ui.item("scriptureReference");
        QQuickItem *chapter = ui.item("scriptureChapter");
        QQuickItem *verse = ui.item("scriptureVerse");
        book->forceActiveFocus();
        QTRY_VERIFY(book->hasActiveFocus());
        const auto text = [](QQuickItem *part) { return part->property("text").toString(); };
        const auto selected = [](QQuickItem *part) { return part->property("selectedText").toString(); };

        QTest::keyClick(window, 'j');
        QCOMPARE(text(book), QStringLiteral("John"));
        QCOMPARE(selected(book), QStringLiteral("ohn"));
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(chapter->hasActiveFocus());
        QTest::keyClick(window, '3');
        QCOMPARE(ui.scripture->label(), QStringLiteral("John 3"));
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(verse->hasActiveFocus());
        QTest::keyClick(window, '1');
        QTest::keyClick(window, '6');
        QCOMPARE(ui.scripture->label(), QStringLiteral("John 3:16"));
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(ui.controller->previewText().startsWith(QStringLiteral("For God so loved")));

        // Back with Left: the chapter, then the book, each highlighted.
        QTest::keyClick(window, Qt::Key_Left);
        QVERIFY(chapter->hasActiveFocus());
        QCOMPARE(selected(chapter), QStringLiteral("3"));
        QTest::keyClick(window, Qt::Key_Left);
        QVERIFY(book->hasActiveFocus());
        QCOMPARE(selected(book), QStringLiteral("John"));
        // A new book over it: "ro" is Romans; the chapter and verse stay to
        // be typed over.
        QTest::keyClick(window, 'r');
        QTest::keyClick(window, 'o');
        QCOMPARE(text(book), QStringLiteral("Romans"));
        QTest::keyClick(window, Qt::Key_Space);
        QCOMPARE(selected(chapter), QStringLiteral("3"));
        QTest::keyClick(window, '8');
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(selected(verse), QStringLiteral("16"));
        QTest::keyClick(window, '2');
        QTest::keyClick(window, '8');
        QCOMPARE(ui.scripture->label(), QStringLiteral("Romans 8:28"));
        // Shift+Enter: on the screen now.
        QTest::keyClick(window, Qt::Key_Return, Qt::ShiftModifier);
        QVERIFY(ui.controller->liveText().startsWith(QStringLiteral("We know that all things")));
        // Up: straight to the book.
        QTest::keyClick(window, Qt::Key_Up);
        QVERIFY(book->hasActiveFocus());
        QCOMPARE(selected(book), QStringLiteral("Romans"));

        // Backspace takes back the filled-in rest and keeps the letter typed
        // ("J", not John again).
        QTest::keyClick(window, 'j');
        QTest::keyClick(window, Qt::Key_Backspace);
        QCOMPARE(text(book), QStringLiteral("J"));
        // "j" and Enter: John 1:1.
        verse->setProperty("text", QString());
        chapter->setProperty("text", QString());
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(ui.scripture->label(), QStringLiteral("John 1:1"));
        QVERIFY(ui.controller->previewText().startsWith(QStringLiteral("In the beginning")));

        // The safety keys work from here too: F7 is Black.
        QTest::keyClick(window, Qt::Key_F7);
        QVERIFY(ui.show.scene().black);
        QTest::keyClick(window, Qt::Key_F7);
        QVERIFY(!ui.show.scene().black);
    }

    // The window's list is the passage's slides, and it steps the live one.
    // A click on the reference highlights all of it: typing a new book
    // starts a new passage, with no clearing by hand. In the verses a space
    // means "to".
    void clickSelectsTheWholeReference()
    {
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QQuickWindow *window = ui.item("scriptureDialog")->window();
        QVERIFY(ui.click("translation-engwebp"));
        QQuickItem *book = ui.item("scriptureReference");
        QQuickItem *chapter = ui.item("scriptureChapter");
        QQuickItem *verse = ui.item("scriptureVerse");
        const auto text = [](QQuickItem *part) { return part->property("text").toString(); };

        QVERIFY(ui.click("scriptureReference"));
        QTRY_VERIFY(book->hasActiveFocus());
        for (const char c : QByteArray("jn 3 16 18"))
            QTest::keyClick(window, c);
        QCOMPARE(text(verse), QStringLiteral("16-18"));
        QCOMPARE(ui.scripture->label(), QStringLiteral("John 3:16\u201318"));

        // Sent to Preview, then a click on the verses: all of it highlighted.
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(ui.click("scriptureVerse"));
        QTRY_VERIFY(book->hasActiveFocus());
        QCOMPARE(book->property("selectedText").toString(), QStringLiteral("John"));
        QVERIFY(ui.item("scriptureDialog")->window()->property("wholeSelected").toBool());
        for (const char c : QByteArray("ps 23"))
            QTest::keyClick(window, c);
        QCOMPARE(text(book), QStringLiteral("Psalms"));
        QCOMPARE(text(chapter), QStringLiteral("23"));
        QCOMPARE(text(verse), QString());
        QCOMPARE(ui.scripture->label(), QStringLiteral("Psalms 23"));

        // A second click places the cursor as usual.
        QVERIFY(ui.click("scriptureChapter"));
        QTRY_VERIFY(chapter->hasActiveFocus());

        // "1 john 4 8": a space after the number stays in the book.
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(ui.click("scriptureReference"));
        QTRY_VERIFY(book->hasActiveFocus());
        for (const char c : QByteArray("1 john 4 8"))
            QTest::keyClick(window, c);
        QCOMPARE(text(book), QStringLiteral("1 John"));
        QCOMPARE(ui.scripture->label(), QStringLiteral("1 John 4:8"));
    }

    void versesPerSlideKeepsTheLivePassageLive()
    {
        QSettings().remove(QStringLiteral("scripture/keepReading"));
        QSettings().setValue(QStringLiteral("scripture/versesPerSlide"), 1);
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QVERIFY(ui.click("translation-engwebp"));
        app::ScriptureController &scripture = *ui.scripture;
        app::OperatorController &op = *ui.controller;
        scripture.lookup(QStringLiteral("john 3:16-19"));
        const auto liveText = [&] { return ui.show.scene().layer(lumen::core::show::Layer::Slide).content.text; };
        const auto status = [&] { return ui.item("scriptureStatus")->property("text").toString(); };
        QVERIFY(scripture.showSlide(2)); // v18
        const QString verse18 = liveText();

        // Two on a slide: the slide with verse 18 is now on the screen.
        QVERIFY(ui.click("versesPerSlide-2"));
        QCOMPARE(scripture.liveSlide(), 1);
        QCOMPARE(scripture.page(), 1);
        QVERIFY2(status().endsWith(QStringLiteral("Live: slide 2 (v18\u201319)")), qPrintable(status()));
        QVERIFY2(liveText().contains(QStringLiteral("This is the judgment")), qPrintable(liveText()));
        QCOMPARE(liveText(), scripture.previewText());

        // And back, with another item picked in the main window: it stays there.
        op.selectItem(0);
        const QString title = op.itemTitle();
        QVERIFY(ui.click("versesPerSlide-1"));
        QCOMPARE(scripture.liveSlide(), 2);
        QCOMPARE(liveText(), verse18);
        QCOMPARE(op.itemTitle(), title);
        QVERIFY(scripture.goNext());
        QCOMPARE(scripture.liveSlide(), 3);

        // Cleared: changing the split puts nothing back on the screen.
        op.clearLayer(QStringLiteral("slide"));
        scripture.setVersesPerSlide(2);
        QVERIFY(liveText().isEmpty());
        QVERIFY2(status().endsWith(QStringLiteral("not live")), qPrintable(status()));
        QSettings().setValue(QStringLiteral("scripture/versesPerSlide"), 1);
    }

    void slidesAreListedAndSteppedFromTheWindow()
    {
        QSettings().remove(QStringLiteral("scripture/keepReading"));
        QSettings().setValue(QStringLiteral("scripture/versesPerSlide"), 1);
        OperatorHarness ui;
        ui.bibles = m_store.get();
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(ui.item("scriptureDialog"));
        QVERIFY(ui.click("translation-engwebp"));
        app::ScriptureController &scripture = *ui.scripture;
        app::OperatorController &op = *ui.controller;
        QVERIFY(!scripture.keepReading()); // off unless turned on
        scripture.lookup(QStringLiteral("john 3:16-18"));
        const auto liveText = [&] { return ui.show.scene().layer(lumen::core::show::Layer::Slide).content.text; };
        const auto shown = [&](const char *name) { return ui.item(name)->property("text").toString(); };
        const auto rowLabels = [&] {
            QStringList labels;
            for (const QVariant &row : scripture.slideRows())
                labels << row.toMap().value("label").toString();
            return labels;
        };
        QCOMPARE(rowLabels(), QStringList({"v16", "v17", "v18"}));
        scripture.setVersesPerSlide(2);
        QCOMPARE(rowLabels(), QStringList({QStringLiteral("v16\u201317"), "v18"}));
        scripture.setVersesPerSlide(1);
        QCOMPARE(shown("scriptureStatus"), QStringLiteral("John 3:16\u201318 \u00b7 3 slides \u00b7 not live"));
        QVERIFY(!ui.item("scriptureNext")->isEnabled());

        // The preview pages through the slides.
        QCOMPARE(shown("previewPagePosition"), QStringLiteral("Slide 1 of 3"));
        QVERIFY(ui.click("previewPageForward"));
        QCOMPARE(shown("previewPagePosition"), QStringLiteral("Slide 2 of 3"));
        QVERIFY(scripture.previewText().contains(QStringLiteral("judge the world")));
        QVERIFY(ui.click("previewPageBack"));

        // Click a row: looked at; in Preview, Preview moves with it.
        QVERIFY(ui.click("verse-1"));
        QVERIFY(scripture.previewText().contains(QStringLiteral("judge the world")));
        QVERIFY(ui.click("scripturePreviewButton"));
        QVERIFY(op.previewText().contains(QStringLiteral("judge the world")));
        QVERIFY(shown("scriptureStatus").endsWith(QStringLiteral("in Preview")));
        QVERIFY(ui.click("verse-2"));
        QVERIFY(op.previewText().contains(QStringLiteral("believes")));
        QVERIFY(liveText().isEmpty());

        // Double-click: that slide live.
        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
        QVERIFY(ui.doubleClick("verse-0"));
        QVERIFY2(liveText().contains(QStringLiteral("loved the world")), qPrintable(liveText()));
        QCOMPARE(scripture.liveSlide(), 0);
        QCOMPARE(scripture.nextSlide(), 1);
        QVERIFY(shown("scriptureStatus").endsWith(QStringLiteral("Live: slide 1 (v16)")));

        // The main window's Next (Space) moves the highlight.
        QVERIFY(op.handleKey(Qt::Key_Space, Qt::NoModifier));
        QCOMPARE(scripture.liveSlide(), 1);
        QCOMPARE(scripture.page(), 1);
        QCOMPARE(scripture.nextSlide(), 2);

        // The window's own Previous and Next, and Page Up / Page Down.
        QQuickWindow *window = ui.item("scriptureDialog")->window();
        QVERIFY(ui.click("scriptureNext"));
        QCOMPARE(scripture.liveSlide(), 2);
        QVERIFY(ui.click("scripturePrevious"));
        QCOMPARE(scripture.liveSlide(), 1);
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        QTest::keyClick(window, Qt::Key_PageUp);
        QCOMPARE(scripture.liveSlide(), 0);
        QTest::keyClick(window, Qt::Key_PageDown);
        QTest::keyClick(window, Qt::Key_PageDown);
        QCOMPARE(scripture.liveSlide(), 2);

        // Another item picked in the main window: the window still steps the passage.
        op.selectItem(0);
        QVERIFY(ui.click("scripturePrevious"));
        QCOMPARE(scripture.liveSlide(), 1);
        QVERIFY(op.next());
        QCOMPARE(scripture.liveSlide(), 2);

        // Keep reading off: nothing after the last slide.
        const QString last = liveText();
        QVERIFY(!op.next());
        QCOMPARE(liveText(), last);
        QVERIFY(ui.click("keepReading"));
        QVERIFY(scripture.keepReading());
        QVERIFY(op.handleKey(Qt::Key_Space, Qt::NoModifier));
        QVERIFY2(liveText().contains(QStringLiteral("This is the judgment")), qPrintable(liveText()));
        QCOMPARE(scripture.label(), QStringLiteral("John 3:16\u201319"));
        QCOMPARE(rowLabels(), QStringList({"v16", "v17", "v18", "v19"}));
        QCOMPARE(scripture.liveSlide(), 3);
        QVERIFY(ui.click("scripturePrevious"));
        QCOMPARE(liveText(), last);
        scripture.setKeepReading(false);

        // The jump buttons say where they go.
        QCOMPARE(shown("versePrevious"), QStringLiteral("\u25c0 John 3:15"));
        QCOMPARE(shown("verseNext"), QStringLiteral("John 3:20 \u25b6"));
        QVERIFY(ui.click("verseNext"));
        QCOMPARE(scripture.label(), QStringLiteral("John 3:20"));
        scripture.lookup(QStringLiteral("gen 1:1"));
        QVERIFY(!ui.item("versePrevious")->isEnabled());
        scripture.lookup(QStringLiteral("rev 22:21"));
        QVERIFY(!ui.item("verseNext")->isEnabled());
    }
};

QTEST_MAIN(TestScriptureBundled)
#include "tst_scripture_bundled.moc"
