#include "operatorharness.h"
#include "rowmodel.h"
#include "servicedata.h"
#include "themecontroller.h"
#include "themes.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/textstyle.h"

#include <QRegularExpression>
#include <QSettings>
#include <QTest>

using namespace lumen;
using namespace lumen::core;
using namespace lumen::core::data;
using namespace lumen::core::show;
using lumen::test::OperatorHarness;

// Themes (batch 8): defaults, resolution, footers, fitting, going live, and the
// theme editor.
class TestThemes : public QObject
{
    Q_OBJECT

private:
    static std::unique_ptr<Database> emptyLibrary()
    {
        return std::move(Database::open(Database::inMemory())).value();
    }

    static int countThemes(Database &db, ThemeTarget target, bool defaultsOnly)
    {
        int n = 0;
        const auto themes = Repository<Theme>(db).list();
        for (const Theme &t : themes.value()) {
            if (t.appliesTo == target && (!defaultsOnly || t.isDefault))
                ++n;
        }
        return n;
    }

    static QString media(const char *name) { return QStringLiteral(LUMEN_MEDIA_DIR "/") + QLatin1String(name); }

    // The editor's index of a theme for a kind (the default, or one by id).
    static int themeIndex(app::ThemeController &themes, const char *kind, const QString &id = {})
    {
        const QVariantList list = themes.themes();
        for (int i = 0; i < list.size(); ++i) {
            const QVariantMap t = list[i].toMap();
            if (!id.isEmpty() ? t.value("id").toString() == id
                              : (t.value("appliesTo").toString() == QLatin1String(kind) && t.value("isDefault").toBool()))
                return i;
        }
        return -1;
    }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("LumenTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_themes"));
        QVERIFY(!registerOutputFonts().isEmpty());
    }

    // ---- style and fitting ----------------------------------------------------

    void styleRoundTripsThroughJson()
    {
        TextStyle style;
        style.font = QStringLiteral("Noto Serif");
        style.weight = 400;
        style.maxSize = 80;
        style.minSize = 30;
        style.colour = QColor(0xFF, 0xE7, 0xA3);
        style.align = QStringLiteral("left");
        style.valign = QStringLiteral("bottom");
        style.outline = 4;
        style.shadow = false;
        style.safeArea = QRectF(0.1, 0.2, 0.8, 0.7);
        style.footerPosition = QStringLiteral("above");
        style.footerSize = 20;
        QCOMPARE(TextStyle::fromJson(style.toJson()), style);
        // Missing or bad fields keep defaults.
        QCOMPARE(TextStyle::fromJson({}), TextStyle{});
        QCOMPARE(TextStyle::fromJson({{"minSize", 999}}).minSize, TextStyle{}.maxSize);
        QCOMPARE(TextStyle::fromJson({{"safeArea", QJsonObject{{"x", 0.9}, {"y", 0}, {"w", 0.9}, {"h", 1}}}}).safeArea,
                 TextStyle{}.safeArea);
    }

    void footerAreas()
    {
        TextStyle style;
        const QSizeF size(1920, 1080);
        const TextAreas none = textAreas(style, size, false);
        QCOMPARE(none.body, QRectF(96, 54, 1728, 972));
        QVERIFY(none.footer.isEmpty());

        const TextAreas below = textAreas(style, size, true);
        QVERIFY(below.footer.top() > below.body.bottom());
        QCOMPARE(below.footer.bottom(), 1026.0);

        style.footerPosition = QStringLiteral("above");
        const TextAreas above = textAreas(style, size, true);
        QVERIFY(above.footer.bottom() < above.body.top());
        QCOMPARE(above.footer.top(), 54.0);

        style.footerPosition = QStringLiteral("none");
        QVERIFY(textAreas(style, size, true).footer.isEmpty());
    }

    void fittingShrinksThenSplits()
    {
        TextStyle style;
        const QString shortText = QStringLiteral("Amazing grace! How sweet the sound");
        QCOMPARE(fitText(shortText, style, false).pixelSize, style.maxSize);

        const QString longer = QString(shortText + QStringLiteral(". ")).repeated(16);
        const Fit shrunk = fitText(longer, style, false);
        QVERIFY(shrunk.fits);
        QVERIFY(shrunk.pixelSize < style.maxSize && shrunk.pixelSize >= style.minSize);

        const QString tooLong = QString(shortText + QStringLiteral(". ")).repeated(60);
        QVERIFY(!fitText(tooLong, style, false).fits);
        const QStringList parts = splitToFit(tooLong, style, false);
        QVERIFY(parts.size() > 1);
        for (const QString &part : parts) {
            QVERIFY(fitText(part, style, false).fits);
            QVERIFY(part.endsWith(u'.')); // split at sentence ends
        }
        QCOMPARE(parts.join(u' ').simplified(), tooLong.simplified());
    }

    void lookKeysRoundTripThroughJson()
    {
        // At their defaults the new keys are not written, so old themes are
        // unchanged.
        const QJsonObject plain = TextStyle{}.toJson();
        for (const char *key : {"lineBox", "lineBoxColour", "lineBoxOpacity", "backdropDim", "backdropBlur"})
            QVERIFY(!plain.contains(QLatin1String(key)));
        TextStyle style;
        style.lineBox = true;
        style.lineBoxColour = QColor(0x10, 0x20, 0x30);
        style.lineBoxOpacity = 0.35;
        style.backdropDim = 0.45;
        style.backdropBlur = true;
        QCOMPARE(TextStyle::fromJson(style.toJson()), style);
        QCOMPARE(TextStyle::fromJson({{"backdropDim", 3.0}}).backdropDim, 0.8);
    }

    void newLibrariesStartWithTheEasyWorshipLook()
    {
        auto db = emptyLibrary();
        QVERIFY(app::ensureDefaultThemes(*db).ok());
        for (ThemeTarget target : {ThemeTarget::Song, ThemeTarget::Scripture}) {
            const TextStyle style = app::defaultTheme(*db, target)->style;
            QCOMPARE(app::lookOf(style), QStringLiteral("easyworship"));
            QCOMPARE(style.outline, 4);
            QCOMPARE(style.shadowBlur, 2.0);
            QCOMPARE(style.shadowOpacity, 0.8);
        }
        QCOMPARE(app::defaultTheme(*db, ThemeTarget::LowerThird)->style,
                 app::builtInTheme(ThemeTarget::LowerThird).style);
        // An existing theme keeps its own look.
        auto old = emptyLibrary();
        QVERIFY(Repository<Theme>(*old).create({.name = "Ours", .appliesTo = ThemeTarget::Song}).ok());
        QVERIFY(app::ensureDefaultThemes(*old).ok());
        QCOMPARE(app::defaultTheme(*old, ThemeTarget::Song)->style, app::builtInTheme(ThemeTarget::Song).style);
    }

    void lookButtonsSetTheirSettings()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("libraryTab-4"));
        QTRY_VERIFY(ui.item("themeDialog")->isVisible());
        QVERIFY(ui.click("theme-0"));
        const auto style = [&] { return TextStyle::fromJson(QJsonObject::fromVariantMap(ui.themes->style())); };
        const TextStyle before = style();

        QVERIFY(ui.click("themeLook-off"));
        QCOMPARE(style().readable, QStringLiteral("off"));
        QCOMPARE(style().outline, 0);
        QVERIFY(!style().shadow && !style().lineBox && !style().backdropBlur);
        QCOMPARE(style().backdropDim, 0.0);

        QVERIFY(ui.click("themeLook-easyworship"));
        QCOMPARE(style().outline, 4);
        QCOMPARE(style().outlineColour, QColor(Qt::black));
        QVERIFY(style().shadow);
        QCOMPARE(style().shadowDistance, 4.0);
        QCOMPARE(style().shadowBlur, 2.0);
        QCOMPARE(style().shadowOpacity, 0.8);
        QCOMPARE(style().shadowAngle, 45.0);
        QCOMPARE(style().readable, QStringLiteral("help"));
        QCOMPARE(ui.themes->look(), QStringLiteral("easyworship"));

        QVERIFY(ui.click("themeLook-softShadow"));
        QCOMPARE(style().outline, 0);
        QVERIFY(style().shadow);
        QCOMPARE(style().shadowDistance, 0.0);
        QCOMPARE(style().shadowBlur, 20.0);
        QCOMPARE(style().shadowOpacity, 0.35);
        QCOMPARE(style().readable, QStringLiteral("off")); // a shadow only (docs/decisions.md, 2026-12-25)

        QVERIFY(ui.click("themeLook-box"));
        QVERIFY(style().lineBox && !style().shadow);
        QCOMPARE(style().lineBoxOpacity, 0.8);
        QCOMPARE(style().outline, 0);

        QVERIFY(ui.click("themeLook-dim"));
        QVERIFY(!style().lineBox && style().shadow);
        QCOMPARE(style().backdropDim, 0.45);
        QCOMPARE(style().outline, 2);

        QVERIFY(ui.click("themeLook-blur"));
        QVERIFY(style().backdropBlur);
        QCOMPARE(style().backdropDim, 0.25);
        // Only the edges change.
        QCOMPARE(style().font, before.font);
        QCOMPARE(style().maxSize, before.maxSize);
        QCOMPARE(style().colour, before.colour);

        // The fine settings appear with "More…".
        QVERIFY(!ui.item("themeBackdropDim") || !ui.item("themeBackdropDim")->isVisible());
        QVERIFY(ui.click("themeLooksMore"));
        QTRY_VERIFY(ui.item("themeBackdropDim") && ui.item("themeBackdropDim")->isVisible());
        ui.themes->setStyleValue("backdropDim", 0.30000000001);
        QCOMPARE(style().backdropDim, 0.3);
        QCOMPARE(ui.themes->look(), QString()); // no longer a ready-made one

        // The preview over the bundled busy picture, dimmed behind the words.
        QVERIFY(ui.click("themeBusyPicture"));
        QTRY_VERIFY(ui.item("themePreviewBusy") && ui.item("themePreviewBusy")->isVisible());
        QTRY_COMPARE(ui.item("themePreviewBusy")->property("status").toInt(), 1); // Image.Ready
        QTRY_VERIFY(ui.item("backdropScrim"));
        ui.themes->revert();
    }

    // Scripture is long reading text: at least 40 px, measured semibold.
    void scriptureStyleForLongText()
    {
        TextStyle theme;
        theme.weight = 400;
        theme.minSize = 30;
        const TextStyle style = app::scriptureStyle(theme, QString());
        QVERIFY(style.scripture);
        QCOMPARE(style.minSize, 40);
        QCOMPARE(style.weight, 400); // drawn bolder only over a picture or video
        QVERIFY(TextStyle::fromJson(style.toJson()).scripture);
        QVERIFY(!theme.toJson().contains(QStringLiteral("scripture")));
        TextStyle semibold = style;
        semibold.scripture = false;
        semibold.weight = 600;
        const QString words = QStringLiteral("For whom he did foreknow, he also did predestinate to be conformed");
        QCOMPARE(textHeight(words, style, 60, 900), textHeight(words, semibold, 60, 900));
        // The lower third keeps its smaller band; a small theme stays small.
        QCOMPARE(app::scriptureStyle(theme, QStringLiteral("lowerThird")).minSize, 32);
        // The reference line is not tiny: 36 at least, 30 in the lower third.
        theme.footerSize = 24;
        QCOMPARE(app::scriptureStyle(theme, QString()).footerSize, 36);
        QCOMPARE(app::scriptureStyle(theme, QStringLiteral("lowerThird")).footerSize, 30);
        theme.footerSize = 44;
        QCOMPARE(app::scriptureStyle(theme, QString()).footerSize, 44);
        theme.maxSize = 36;
        theme.minSize = 30;
        QCOMPARE(app::scriptureStyle(theme, QString()).minSize, 36);
    }

    // One button gives every theme this theme's look, and nothing else of it.
    void useThisLookForEveryTheme()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("libraryTab-4"));
        QTRY_VERIFY(ui.item("themeDialog")->isVisible());
        QVERIFY(ui.click("theme-0"));
        const auto listed = [&] { return app::listThemes(*ui.controller->database()).value(); };
        const auto before = listed();
        QVERIFY(before.size() >= 3);

        QVERIFY(ui.click("themeLook-dim"));
        const TextStyle chosen = ui.themes->editing().style;
        ui.themes->setStyleValue("maxSize", 61); // not part of the look
        QVERIFY(ui.click("themeLookForAll"));
        QCOMPARE(listed().front().style, before.front().style); // the first click only asks
        QVERIFY(ui.click("themeLookForAll"));

        const auto after = listed();
        QCOMPARE(after.size(), before.size());
        for (std::size_t i = 0; i < after.size(); ++i) {
            TextStyle expected = before[i].style;
            app::copyLook(chosen, expected);
            QCOMPARE(after[i].style, expected);
            QCOMPARE(after[i].style.backdropDim, 0.45);
            QCOMPARE(after[i].style.maxSize, before[i].style.maxSize);
        }
        // The unsaved size is still there, still unsaved.
        QCOMPARE(ui.themes->editing().style.maxSize, 61);
        ui.themes->revert();
        QCOMPARE(ui.themes->editing().style.backdropDim, 0.45);
    }

    // ---- defaults and resolution ---------------------------------------------------

    void defaultThemesAreCreatedOnce()
    {
        auto db = emptyLibrary();
        QVERIFY(app::ensureDefaultThemes(*db).ok());
        for (ThemeTarget target : {ThemeTarget::Song, ThemeTarget::Scripture, ThemeTarget::LowerThird})
            QCOMPARE(countThemes(*db, target, true), 1);
        QVERIFY(app::ensureDefaultThemes(*db).ok()); // idempotent
        QCOMPARE(Repository<Theme>(*db).list().value().size(), std::size_t(3));

        const auto scripture = app::defaultTheme(*db, ThemeTarget::Scripture);
        QVERIFY(scripture);
        QCOMPARE(scripture->style.font, QStringLiteral("Noto Sans")); // semibold, centred, as the mockups (2026-12-02)
        QCOMPARE(scripture->style.align, QStringLiteral("center"));
        QVERIFY(scripture->style.footerFollowsText); // the reference just under the words
        // A new library: the built-in theme with the EasyWorship look (2026-12-25).
        QCOMPARE(scripture->style, app::newLibraryTheme(ThemeTarget::Scripture).style);
    }

    void anExistingThemeIsAdopted()
    {
        auto db = emptyLibrary();
        const Theme mine = Repository<Theme>(*db).create({.name = "Our songs", .appliesTo = ThemeTarget::Song}).value();
        QVERIFY(app::ensureDefaultThemes(*db).ok());
        QCOMPARE(countThemes(*db, ThemeTarget::Song, false), 1);
        const auto adopted = app::defaultTheme(*db, ThemeTarget::Song);
        QCOMPARE(adopted->id, mine.id);
        QCOMPARE(adopted->name, QStringLiteral("Our songs"));
        QVERIFY(adopted->background.isEmpty()); // the built-in background is none (black)
    }

    void builtInThemesHaveNoBackground()
    {
        QVERIFY(app::builtInTheme(ThemeTarget::Song).background.isEmpty());
        QVERIFY(app::builtInTheme(ThemeTarget::Scripture).background.isEmpty());
    }

    void oldNavyDefaultsBecomeBlackOnce()
    {
        QSettings().remove(QStringLiteral("themes/noDefaultBackground"));
        auto db = emptyLibrary();
        QVERIFY(Repository<Theme>(*db).create({.name = "Lyrics, centred", .appliesTo = ThemeTarget::Song, .background = {{"colour", "#14213D"}}, .isDefault = true}).ok());
        QVERIFY(Repository<Theme>(*db).create({.name = "Scripture", .appliesTo = ThemeTarget::Scripture, .background = {{"colour", "#1B1F2B"}}, .isDefault = true}).ok());
        QVERIFY(Repository<Theme>(*db).create({.name = "Red", .appliesTo = ThemeTarget::Song, .background = {{"colour", "#AA0000"}}}).ok());
        QVERIFY(app::ensureDefaultThemes(*db).ok());
        QVERIFY(app::defaultTheme(*db, ThemeTarget::Song)->background.isEmpty());
        QVERIFY(app::defaultTheme(*db, ThemeTarget::Scripture)->background.isEmpty());
        bool redKept = false;
        const std::vector<Theme> all = Repository<Theme>(*db).list().value(); // a copy: the result is a temporary
        for (const Theme &t : all)
            redKept = redKept || (t.name == QLatin1String("Red") && t.background.value("colour").toString() == QLatin1String("#AA0000"));
        QVERIFY(redKept); // a colour someone chose stays
        // Only once: navy chosen afterwards is kept.
        auto db2 = emptyLibrary();
        QVERIFY(Repository<Theme>(*db2).create({.name = "Navy", .appliesTo = ThemeTarget::Song, .background = {{"colour", "#14213D"}}, .isDefault = true}).ok());
        QVERIFY(app::ensureDefaultThemes(*db2).ok());
        QCOMPARE(app::defaultTheme(*db2, ThemeTarget::Song)->background.value("colour").toString(), QStringLiteral("#14213D"));
    }

    // Whatever the scripture theme (one changed by hand included), the
    // reference sits directly under the verse, or over it for Above.
    void scriptureReferenceAlwaysByTheWords()
    {
        TextStyle mine = app::builtInTheme(ThemeTarget::Scripture).style;
        mine.footerFollowsText = false; // a theme from before, changed by hand
        mine.maxSize = 80;
        mine.outline = 2;
        QVERIFY(app::scriptureStyle(mine, QStringLiteral("below")).footerFollowsText);
        QVERIFY(app::scriptureStyle(mine, QStringLiteral("above")).footerFollowsText);
        QVERIFY(app::scriptureStyle(mine, QString()).footerFollowsText);
    }

    void oldSerifScriptureStyleUpdatedOnce()
    {
        QSettings().remove(QStringLiteral("themes/scriptureSans2"));
        auto db = emptyLibrary();
        app::ThemeView old = app::builtInTheme(ThemeTarget::Scripture);
        old.style.font = QStringLiteral("Noto Serif");
        old.style.weight = 400;
        old.style.align = QStringLiteral("left");
        old.style.footerColour = QColor(0xF2, 0xC3, 0x8B);
        old.style.footerFollowsText = false; // the reference at the bottom, as it was
        old.isDefault = true;
        QVERIFY(app::saveTheme(*db, old).ok());
        app::ThemeView mine = old;
        mine.isDefault = false;
        mine.name = QStringLiteral("Our scripture");
        mine.style.maxSize = 80; // changed by someone: kept
        QVERIFY(app::saveTheme(*db, mine).ok());
        QVERIFY(app::ensureDefaultThemes(*db).ok());
        QCOMPARE(app::defaultTheme(*db, ThemeTarget::Scripture)->style, app::builtInTheme(ThemeTarget::Scripture).style);
        bool kept = false;
        const std::vector<app::ThemeView> themes = app::listThemes(*db).value(); // a copy: the result is a temporary
        for (const app::ThemeView &t : themes)
            kept = kept || (t.name == QLatin1String("Our scripture") && t.style.font == QLatin1String("Noto Serif"));
        QVERIFY(kept);
    }

    void themeForAPresentation()
    {
        auto db = emptyLibrary();
        QVERIFY(app::ensureDefaultThemes(*db).ok());
        const Library library = Repository<Library>(*db).create({.name = "L"}).value();
        app::ThemeView special = app::builtInTheme(ThemeTarget::Song);
        special.name = QStringLiteral("Christmas");
        special.style.colour = Qt::red;
        special = app::saveTheme(*db, special).value();

        auto make = [&](PresentationKind kind, const QString &themeId) {
            return Repository<Presentation>(*db).create(
                {.libraryId = library.id, .kind = kind, .title = "T", .themeId = themeId}).value();
        };
        QCOMPARE(app::themeFor(*db, make(PresentationKind::Song, special.id))->name, QStringLiteral("Christmas"));
        QCOMPARE(app::themeFor(*db, make(PresentationKind::Song, {}))->name, QStringLiteral("Lyrics, centred"));
        QCOMPARE(app::themeFor(*db, make(PresentationKind::Slides, {}))->name, QStringLiteral("Lyrics, centred"));
        QCOMPARE(app::themeFor(*db, make(PresentationKind::Scripture, {}))->name, QStringLiteral("Scripture"));
    }

    void makingADefaultReplacesTheOld()
    {
        auto db = emptyLibrary();
        QVERIFY(app::ensureDefaultThemes(*db).ok());
        app::ThemeView other = app::builtInTheme(ThemeTarget::Song);
        other.name = QStringLiteral("Evening");
        other.isDefault = true;
        QVERIFY(app::saveTheme(*db, other).ok());
        QCOMPARE(countThemes(*db, ThemeTarget::Song, true), 1);
        QCOMPARE(app::defaultTheme(*db, ThemeTarget::Song)->name, QStringLiteral("Evening"));
    }

    // ---- the operator side ------------------------------------------------------

    void songsGetFootersSizesAndBackgrounds()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->selectItem(2); // Amazing Grace
        QVERIFY(ui.controller->goLive(0));

        const Content &slide = ui.show.scene().layer(Layer::Slide).content;
        QVERIFY(!slide.style.isEmpty());
        QCOMPARE(slide.footer, QStringLiteral("Amazing Grace · John Newton · Public domain"));
        const int size = slide.style.value("size").toInt();
        QVERIFY(size >= slide.style.value("minSize").toInt() && size <= slide.style.value("maxSize").toInt());
        // The built-in theme brings no background: black, never navy.
        QVERIFY(ui.show.scene().layer(Layer::Background).content.isEmpty());
        QCOMPARE(ui.controller->liveFooter(), slide.footer);
        QCOMPARE(ui.controller->liveStyle().value("size").toInt(), size);
    }

    void editorSavesAndRestyles()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        app::ThemeController &themes = *ui.themes;
        QCOMPARE(themes.themes().size(), 3);

        int songTheme = -1;
        for (int i = 0; i < themes.themes().size(); ++i) {
            if (themes.themes()[i].toMap().value("appliesTo") == QLatin1String("song"))
                songTheme = i;
        }
        themes.select(songTheme);
        QVERIFY(!themes.dirty());
        themes.setStyleValue("bold", false);
        themes.setStyleValue("maxSize", 60);
        themes.setStyleValue("colour", QColor(0xFF, 0xE7, 0xA3));
        themes.setBackground(QColor(0x2E, 0x1F, 0x3A));
        themes.setStyleValue("margin", 0.1);
        QVERIFY(themes.dirty());
        QCOMPARE(themes.previewStyle().value("weight").toInt(), 400);
        QVERIFY(themes.previewStyle().value("size").toInt() <= 60);

        // Nothing changes for the show until Save.
        ui.controller->selectItem(2);
        QCOMPARE(ui.controller->previewStyle().value("weight").toInt(), 600);

        QVERIFY(themes.save());
        QVERIFY(!themes.dirty());
        QCOMPARE(ui.controller->previewStyle().value("weight").toInt(), 400);
        QCOMPARE(ui.controller->previewStyle().value("maxSize").toInt(), 60);
        QCOMPARE(ui.controller->previewBackground(), QColor(0x2E, 0x1F, 0x3A));
        QCOMPARE(app::defaultTheme(ui.database(), ThemeTarget::Song)->style.safeArea, QRectF(0.1, 0.1, 0.8, 0.8));

        // Revert throws away unsaved changes; Duplicate makes a new theme.
        themes.setStyleValue("align", "left");
        themes.revert();
        QCOMPARE(themes.style().value("align").toString(), QStringLiteral("center"));
        QVERIFY(themes.duplicate());
        QCOMPARE(themes.themes().size(), 4);
        QVERIFY(themes.name().endsWith(QLatin1String("(copy)")));
        QVERIFY(!themes.isDefault());
    }

    // ---- more text options (2026-12-03) -----------------------------------------

    void newTextOptionsRoundTrip()
    {
        TextStyle style;
        style.footerColour = QColor(0xFF, 0xE7, 0xA3);
        style.lineHeight = 1.45;
        style.italic = true;
        style.uppercase = true;
        style.footerFollowsText = true;
        const QJsonObject json = style.toJson();
        QCOMPARE(json.value("uppercase").toBool(), true);
        QCOMPARE(TextStyle::fromJson(json), style);
        // Written only when on, so older files and older Lumens read the same.
        // Shadow and outline settings: defaults not written, others kept.
        TextStyle edged;
        edged.shadowDistance = 8;
        edged.shadowBlur = 0;
        edged.shadowOpacity = 0.5;
        edged.shadowAngle = 90;
        edged.outlineOpacity = 0.8;
        QCOMPARE(TextStyle::fromJson(edged.toJson()), edged);
        for (const char *key : {"shadowDistance", "shadowBlur", "shadowOpacity", "shadowAngle", "outlineOpacity"})
            QVERIFY(!TextStyle{}.toJson().contains(QLatin1String(key)));
        const QJsonObject plain = TextStyle{}.toJson();
        QVERIFY(!plain.contains("uppercase"));
        QVERIFY(!plain.contains("italic"));
        QVERIFY(!plain.contains("footerFollowsText"));
        QJsonObject old = plain;
        old.remove("footerColour");
        old.remove("lineHeight");
        QCOMPARE(TextStyle::fromJson(old), TextStyle{});
    }

    // ALL CAPS is fitted as it is drawn: capitals are wider, so long words
    // come out no bigger (and here smaller) than in mixed case.
    void uppercaseIsFitted()
    {
        TextStyle mixed;
        TextStyle caps = mixed;
        caps.uppercase = true;
        const QString text = QString(QStringLiteral("amazing grace how sweet the sound that saved a wretch like me ")).repeated(8);
        const Fit a = fitText(text, mixed, true);
        const Fit b = fitText(text, caps, true);
        QVERIFY(b.pixelSize <= a.pixelSize);
        QVERIFY2(b.pixelSize < a.pixelSize, qPrintable(QStringLiteral("%1 vs %2").arg(b.pixelSize).arg(a.pixelSize)));
        QVERIFY(textHeight(text, caps, 60, 1600) > textHeight(text, mixed, 60, 1600));
    }

    // The editor's background: none, a colour, a picture or a motion video,
    // shown as it is and never lost by changing something else.
    void backgroundKindsInTheEditor()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png")),
                                    QUrl::fromLocalFile(media("loop-1080p-vp9.webm"))});
        app::ThemeController &themes = *ui.themes;
        themes.select(themeIndex(themes, "song"));
        QCOMPARE(themes.backgroundKind(), QStringLiteral("none"));
        QVERIFY(!themes.hasBackground());

        int pictureRow = -1, videoRow = -1;
        for (const QVariant &v : themes.mediaChoices()) {
            const QVariantMap m = v.toMap();
            if (m.value("title") == QLatin1String("bars-720p"))
                pictureRow = m.value("row").toInt();
            if (m.value("title") == QLatin1String("loop-1080p-vp9"))
                videoRow = m.value("row").toInt();
        }
        QVERIFY(pictureRow >= 0 && videoRow >= 0);

        QVERIFY(themes.setBackgroundMedia(pictureRow));
        QCOMPARE(themes.backgroundKind(), QStringLiteral("image"));
        QVERIFY(themes.hasBackground());
        QVERIFY(!themes.background().isValid());
        QCOMPARE(themes.backgroundName(), QStringLiteral("bars-720p"));
        QCOMPARE(themes.backgroundPicture(), QUrl::fromLocalFile(themes.backgroundPath()));

        themes.setBackgroundColour(QColor(0x2E, 0x1F, 0x3A));
        QCOMPARE(themes.backgroundKind(), QStringLiteral("colour"));
        QCOMPARE(themes.background(), QColor(0x2E, 0x1F, 0x3A));
        QVERIFY(themes.backgroundPath().isEmpty());

        QVERIFY(themes.setBackgroundMedia(videoRow));
        QCOMPARE(themes.backgroundKind(), QStringLiteral("video"));
        QCOMPARE(themes.backgroundName(), QStringLiteral("loop-1080p-vp9"));
        QVERIFY(themes.save());
        QCOMPARE(app::defaultTheme(ui.database(), ThemeTarget::Song)->background.value("video").toString(),
                 themes.backgroundPath());

        // Changing the font (and other words settings) keeps the video.
        themes.setStyleValue("font", QStringLiteral("Noto Serif"));
        themes.setStyleValue("uppercase", true);
        QCOMPARE(themes.backgroundKind(), QStringLiteral("video"));
        QVERIFY(themes.save());
        const auto saved = app::defaultTheme(ui.database(), ThemeTarget::Song);
        QCOMPARE(saved->style.font, QStringLiteral("Noto Serif"));
        QVERIFY(!saved->background.value("video").toString().isEmpty());
        QCOMPARE(themes.backgroundKind(), QStringLiteral("video"));

        themes.clearBackground();
        QCOMPARE(themes.backgroundKind(), QStringLiteral("none"));
        themes.revert();
        QCOMPARE(themes.backgroundKind(), QStringLiteral("video")); // not saved: still there
        // A file not yet in the media library is imported first.
        QVERIFY(themes.setBackgroundFile(QUrl::fromLocalFile(media("clip-360p-h264.mp4"))));
        QCOMPARE(themes.backgroundKind(), QStringLiteral("video"));
        QCOMPARE(themes.backgroundName(), QStringLiteral("clip-360p-h264"));
    }

    // For all songs (the Media tab) sets the song theme's video; the editor
    // shows it, and saving another change keeps it.
    void forAllSongsShownInTheEditor()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm"))});
        int video = -1;
        auto *rows = qobject_cast<app::RowModel *>(ui.controller->media());
        for (int r = 0; r < rows->count(); ++r)
            if (rows->get(r).value("title") == QLatin1String("loop-1080p-vp9"))
                video = r;
        QVERIFY(ui.controller->useForAllSongs(video));
        app::ThemeController &themes = *ui.themes;
        themes.refresh();
        themes.select(themeIndex(themes, "song"));
        QCOMPARE(themes.backgroundKind(), QStringLiteral("video"));
        QCOMPARE(themes.backgroundName(), QStringLiteral("loop-1080p-vp9"));
        themes.setStyleValue("maxSize", 64);
        QVERIFY(themes.save());
        QCOMPARE(ui.controller->backgroundForAll(QStringLiteral("song")), QStringLiteral("loop-1080p-vp9"));
    }

    void newAndDeleteThemes()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        app::ThemeController &themes = *ui.themes;
        const int before = int(themes.themes().size());

        QVERIFY(themes.newTheme(QStringLiteral("scripture")));
        QCOMPARE(int(themes.themes().size()), before + 1);
        QCOMPARE(themes.name(), QStringLiteral("New scripture theme"));
        QCOMPARE(themes.appliesTo(), QStringLiteral("scripture"));
        QVERIFY(!themes.isDefault());
        QCOMPARE(themes.editing().style, app::builtInTheme(ThemeTarget::Scripture).style);
        QVERIFY(themes.canDelete());
        QVERIFY(themes.newTheme(QStringLiteral("scripture")));
        QCOMPARE(themes.name(), QStringLiteral("New scripture theme 2"));
        QVERIFY(themes.deleteTheme());
        QCOMPARE(int(themes.themes().size()), before + 1);
        QCOMPARE(themes.appliesTo(), QStringLiteral("scripture")); // the kind's default is chosen next
        QVERIFY(themes.isDefault());

        // The only theme for lower thirds cannot go.
        themes.select(themeIndex(themes, "lower_third"));
        QVERIFY(!themes.canDelete());
        QVERIFY(!themes.deleteTheme());

        // Deleting the song default: another song theme takes its place, and
        // a song that used the deleted theme falls back to the default.
        themes.select(themeIndex(themes, "song"));
        const QString oldDefault = themes.editing().id;
        QVERIFY(themes.isDefault());
        QVERIFY(!themes.canDelete()); // the only song theme
        QVERIFY(themes.newTheme(QStringLiteral("song")));
        const QString second = themes.editing().id;
        themes.select(themeIndex(themes, "song", oldDefault));
        QVERIFY(themes.canDelete());
        // A song using the old default by name.
        const std::vector<Presentation> all = Repository<Presentation>(ui.database()).list().value(); // a copy: the result is a temporary
        Presentation song;
        for (const Presentation &p : all)
            if (p.kind == PresentationKind::Song)
                song = p;
        QVERIFY(!song.id.isEmpty());
        song.themeId = oldDefault;
        QVERIFY(Repository<Presentation>(ui.database()).update(song).ok());
        QVERIFY(themes.deleteTheme());
        QCOMPARE(app::defaultTheme(ui.database(), ThemeTarget::Song)->id, second);
        QVERIFY(Repository<Presentation>(ui.database()).get(song.id).value().themeId.isEmpty());
        QCOMPARE(app::themeFor(ui.database(), Repository<Presentation>(ui.database()).get(song.id).value())->id, second);
        QCOMPARE(themes.editing().id, second); // the new default is chosen
        QCOMPARE(countThemes(ui.database(), ThemeTarget::Song, true), 1);
    }

    void whatAThemeIsFor()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        app::ThemeController &themes = *ui.themes;
        QStringList kinds;
        for (const QVariant &t : themes.themes())
            kinds << t.toMap().value("appliesTo").toString();
        kinds.sort();
        QCOMPARE(kinds, QStringList({"lower_third", "scripture", "song"}));

        // A default theme stays with its kind.
        themes.select(themeIndex(themes, "song"));
        themes.setAppliesTo(QStringLiteral("scripture"));
        QCOMPARE(themes.appliesTo(), QStringLiteral("song"));
        QVERIFY(!themes.dirty());

        // A new theme can be for something else; still in the built-in look,
        // it takes that kind's look.
        QVERIFY(themes.newTheme(QStringLiteral("song")));
        themes.setAppliesTo(QStringLiteral("lower_third"));
        QCOMPARE(themes.appliesTo(), QStringLiteral("lower_third"));
        QCOMPARE(themes.editing().style, app::builtInTheme(ThemeTarget::LowerThird).style);
        QVERIFY(themes.save());
        QCOMPARE(themes.appliesTo(), QStringLiteral("lower_third"));
        // A look someone changed is kept.
        themes.setStyleValue("maxSize", 40);
        themes.setAppliesTo(QStringLiteral("scripture"));
        QCOMPARE(themes.editing().style.maxSize, 40);

        // Shown in the editor.
        QVERIFY(themes.save());
        QVERIFY(ui.click("libraryTab-4"));
        QTRY_VERIFY(ui.item("themeDialog")->isVisible());
        QVERIFY(ui.item("themeFor-scripture"));
        QCOMPARE(ui.item("themeFor-scripture")->property("variant").toString(), QStringLiteral("primary"));
        QCOMPARE(ui.item("themeFor-song")->property("variant").toString(), QStringLiteral("default"));
        QVERIFY(!ui.item("themeForNote")->isVisible());
        QVERIFY(ui.click("themeFor-song"));
        QCOMPARE(themes.appliesTo(), QStringLiteral("song"));
    }

    // Saving a background on a scripture theme that is not the default asks
    // whether to use it for all scripture (2026-12-08); yes makes it the default.
    // Any colour: More colours opens the picker; a ready colour, a typed
    // #RRGGBB and a recent one each set the theme's text colour.
    void moreColoursInTheEditor()
    {
        OperatorHarness ui;
        QString error;
        qInfo("moreColours step 1");
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        qInfo("moreColours step 2");
        QVERIFY(ui.click("libraryTab-4"));
        qInfo("moreColours step 3");
        QTRY_VERIFY(ui.item("themeDialog")->isVisible());
        app::ThemeController &themes = *ui.themes;
        qInfo("moreColours step 4");
        QVERIFY(themes.newTheme(QStringLiteral("songs")));
        qInfo("moreColours step 5");
        ui.settle();
        const auto colour = [&] { return QColor(themes.style().value("colour").toString()).name().toUpper(); };
        qInfo("moreColours step 6");
        QVERIFY(ui.click("themeColour-more"));
        qInfo("moreColours step 7");
        QTRY_VERIFY(ui.item("colourPicker") && ui.item("colourPicker")->isVisible());
        qInfo("moreColours step 8");
        QVERIFY(ui.click("colourPreset-AB47BC"));
        qInfo("moreColours step 9");
        QTRY_COMPARE(colour(), QStringLiteral("#AB47BC"));
        qInfo("moreColours step 10");
        QTRY_VERIFY(ui.item("themeColour-custom") && ui.item("themeColour-custom")->isVisible()); // not one of the dots: shown ringed
        qInfo("moreColours step 11");
        QQuickItem *hex = ui.item("colourHex");
        qInfo("moreColours step 12");
        QVERIFY(hex);
        qInfo("moreColours step 13");
        hex->setProperty("text", QStringLiteral("123456"));
        qInfo("moreColours step 14");
        QMetaObject::invokeMethod(hex, "accepted");
        qInfo("moreColours step 15");
        QTRY_COMPARE(colour(), QStringLiteral("#123456"));
        qInfo("moreColours step 16");
        QVERIFY(ui.click("colourRecent-AB47BC"));
        qInfo("moreColours step 17");
        QTRY_COMPARE(colour(), QStringLiteral("#AB47BC"));
        qInfo("moreColours step 18");
        QVERIFY(ui.click("colourSave"));
        qInfo("moreColours step 19");
        QTRY_VERIFY(ui.item("colourSaved-AB47BC"));
        qInfo("moreColours step 20");
        ui.settle();
        qInfo("moreColours step 21");
        ui.key(Qt::Key_Escape);
        qInfo("moreColours step 22");
        QTRY_VERIFY(!ui.item("colourPicker") || !ui.item("colourPicker")->isVisible());
        qInfo("moreColours step 23");
        QVERIFY(ui.click("themeColour-FFFFFF"));
        qInfo("moreColours step 24");
        QTRY_COMPARE(colour(), QStringLiteral("#FFFFFF"));
        qInfo("moreColours step 25");
        QQuickItem *custom = ui.item("themeColour-custom");
        qInfo("moreColours step 26");
        QVERIFY(custom);
        qInfo("moreColours step 27");
        QTRY_VERIFY(!custom->isVisible());
    }

    void saveAsksToUseForAll()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(media("loop-1080p-vp9.webm"))});
        QVERIFY(ui.click("libraryTab-4"));
        QTRY_VERIFY(ui.item("themeDialog")->isVisible());
        app::ThemeController &themes = *ui.themes;
        QVERIFY(themes.newTheme(QStringLiteral("scripture")));
        int videoRow = -1;
        for (const QVariant &v : themes.mediaChoices())
            if (v.toMap().value("title") == QLatin1String("loop-1080p-vp9"))
                videoRow = v.toMap().value("row").toInt();
        QVERIFY(videoRow >= 0);
        QVERIFY(themes.setBackgroundMedia(videoRow));
        ui.settle();
        QVERIFY(!ui.item("themeForAllQuestion")->isVisible());
        QVERIFY(ui.click("saveTheme"));
        QTRY_VERIFY(ui.item("themeForAllQuestion")->isVisible());
        QVERIFY(themes.dirty()); // not saved until answered
        QVERIFY(ui.click("themeForAllYes"));
        QTRY_VERIFY(!ui.item("themeForAllQuestion")->isVisible());
        QVERIFY(themes.isDefault());
        QVERIFY(!themes.dirty());
        QCOMPARE(ui.controller->backgroundForAll(QStringLiteral("scripture")), QStringLiteral("loop-1080p-vp9"));

        // Only items I give it: saved, not the default, asked once.
        QVERIFY(themes.newTheme(QStringLiteral("scripture")));
        QVERIFY(themes.setBackgroundMedia(videoRow));
        QVERIFY(ui.click("saveTheme"));
        QTRY_VERIFY(ui.item("themeForAllQuestion")->isVisible());
        QVERIFY(ui.click("themeForAllNo"));
        QVERIFY(!themes.isDefault());
        QVERIFY(!themes.dirty());
        themes.setStyleValue("maxSize", 60);
        QVERIFY(ui.click("saveTheme"));
        QVERIFY(!ui.item("themeForAllQuestion")->isVisible());
        QVERIFY(!themes.dirty());
    }

    // Line spacing, italic, ALL CAPS and the reference / credits line's colour
    // and place: set in the editor, drawn in its preview, used on the output.
    void textOptionsDrawnAndUsed()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("libraryTab-4"));
        QTRY_VERIFY(ui.item("themeDialog")->isVisible());
        app::ThemeController &themes = *ui.themes;
        themes.select(themeIndex(themes, "song"));
        ui.settle();
        QVERIFY(ui.click("themeItalic"));
        QVERIFY(ui.click("themeUppercase"));
        themes.setStyleValue("lineHeight", 1.43); // to the nearest 0.05
        QCOMPARE(themes.editing().style.lineHeight, 1.45);
        QVERIFY(ui.click("themeFooterColour-FFE7A3"));
        QVERIFY(ui.click("themeFollows-on"));
        QVERIFY(themes.editing().style.italic);
        QVERIFY(themes.editing().style.uppercase);
        QCOMPARE(themes.editing().style.footerColour, QColor(0xFF, 0xE7, 0xA3));
        QVERIFY(themes.editing().style.footerFollowsText);
        ui.settle();

        QQuickItem *preview = ui.item("themePreview");
        QQuickItem *body = nullptr;
        QQuickItem *footer = nullptr;
        for (QQuickItem *child : preview->findChildren<QQuickItem *>()) {
            if (child->objectName() == QLatin1String("bodyText"))
                body = child;
            if (child->objectName() == QLatin1String("footerText"))
                footer = child;
        }
        QVERIFY(body && footer);
        const QFont font = body->property("font").value<QFont>();
        QVERIFY(font.italic());
        QCOMPARE(font.capitalization(), QFont::AllUppercase);
        QCOMPARE(body->property("lineHeight").toReal(), 1.45);
        QCOMPARE(footer->property("color").value<QColor>(), QColor(0xFF, 0xE7, 0xA3));
        // Right by the words: the line sits just under the words, not at the
        // bottom of the safe area.
        QVERIFY(footer->y() + footer->height() < preview->height() * 0.9);

        // Saved: a song in the plan uses them.
        QVERIFY(ui.click("saveTheme"));
        ui.controller->selectItem(2);
        const QVariantMap style = ui.controller->previewStyle();
        QCOMPARE(style.value("uppercase").toBool(), true);
        QCOMPARE(style.value("italic").toBool(), true);
        QCOMPARE(style.value("footerFollowsText").toBool(), true);
        QCOMPARE(style.value("lineHeight").toDouble(), 1.45);
        QCOMPARE(QColor::fromString(style.value("footerColour").toString()), QColor(0xFF, 0xE7, 0xA3));

        // Scripture always has the reference by the words.
        themes.select(themeIndex(themes, "scripture"));
        themes.setStyleValue("footerFollowsText", false);
        QVERIFY(themes.previewStyle().value("footerFollowsText").toBool());
    }

    // The preview draws the theme's background and words the operator picks.
    void previewShowsBackgroundAndWords()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png"))});
        QVERIFY(ui.click("libraryTab-4"));
        QTRY_VERIFY(ui.item("themeDialog")->isVisible());
        app::ThemeController &themes = *ui.themes;
        themes.select(themeIndex(themes, "song"));
        ui.settle();
        QQuickItem *preview = ui.item("themePreview");
        QQuickItem *picture = ui.item("themePreviewPicture");
        QVERIFY(preview && picture);
        QVERIFY(!picture->isVisible());
        QCOMPARE(preview->property("color").value<QColor>(), QColor(Qt::black));

        QVERIFY(ui.click("themeBackground-2E1F3A"));
        QCOMPARE(preview->property("color").value<QColor>(), QColor(0x2E, 0x1F, 0x3A));
        QVERIFY(ui.click("themeBackgroundMedia-0"));
        QCOMPARE(themes.backgroundKind(), QStringLiteral("image"));
        QVERIFY(picture->isVisible());
        QCOMPARE(picture->property("source").toUrl(), themes.backgroundPicture());
        QTRY_COMPARE(picture->property("status").toInt(), 1); // Image.Ready
        QVERIFY(ui.item("themeBackgroundName")->property("text").toString().contains("bars-720p"));
        QVERIFY(ui.click("themeBackgroundNone"));
        QCOMPARE(themes.backgroundKind(), QStringLiteral("none"));
        QVERIFY(!picture->isVisible());

        // Words: the sample, songs in the plan, verses.
        const QStringList samples = [&] {
            QStringList out;
            for (const QVariant &v : themes.sampleChoices())
                out << v.toString();
            return out;
        }();
        QVERIFY(samples.contains(QStringLiteral("Amazing Grace")));
        QVERIFY(samples.contains(QStringLiteral("John 3:16")));
        QVERIFY(ui.click(QStringLiteral("themeSample-%1").arg(samples.indexOf(QStringLiteral("John 3:16")))));
        QVERIFY(themes.previewText().startsWith(QLatin1String("For God so loved")));
        QVERIFY(themes.previewFooter().startsWith(QLatin1String("John 3:16")));
        QVERIFY(ui.click("themeSample-0"));
        QVERIFY(themes.previewText().startsWith(QLatin1String("Amazing grace")));
    }

    // New theme and Delete theme from the editor's buttons; Delete asks.
    void newAndDeleteInTheWindow()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("libraryTab-4"));
        QTRY_VERIFY(ui.item("themeDialog")->isVisible());
        const int before = int(ui.themes->themes().size());
        QVERIFY(ui.click("newTheme"));
        QCOMPARE(int(ui.themes->themes().size()), before + 1);
        QVERIFY(!ui.item("deleteThemeNote")->isVisible());
        QVERIFY(ui.click("deleteTheme"));
        QTRY_VERIFY(ui.item("themeDeleteConfirm")->isVisible());
        QVERIFY(ui.click("themeDeleteNo"));
        QTRY_VERIFY(!ui.item("themeDeleteConfirm")->isVisible());
        QCOMPARE(int(ui.themes->themes().size()), before + 1);
        QVERIFY(ui.click("deleteTheme"));
        QTRY_VERIFY(ui.item("themeDeleteConfirm")->isVisible());
        QVERIFY(ui.click("themeDeleteYes"));
        QCOMPARE(int(ui.themes->themes().size()), before);
        // Undo puts it back and chooses it again.
        QVERIFY(ui.click("removalUndo"));
        QCOMPARE(int(ui.themes->themes().size()), before + 1);
        QVERIFY(ui.click("deleteTheme"));
        QTRY_VERIFY(ui.item("themeDeleteConfirm")->isVisible());
        QVERIFY(ui.click("themeDeleteYes"));
        QCOMPARE(int(ui.themes->themes().size()), before);
        // Now on a kind's only theme: Delete does nothing and says why.
        QVERIFY(ui.item("deleteThemeNote")->isVisible());
        QVERIFY(ui.click("deleteTheme"));
        QVERIFY(!ui.item("themeDeleteConfirm")->isVisible());
    }

    // Set LUMEN_SCREENSHOT_DIR to save the window with a themed slide live and
    // the theme editor open.
    void screenshots()
    {
        const QString dir = qEnvironmentVariable("LUMEN_SCREENSHOT_DIR");
        if (dir.isEmpty())
            QSKIP("LUMEN_SCREENSHOT_DIR not set");
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        ui.controller->setOutputConnected(true); // as with a projector (no "Output off" note)
        QVERIFY(ui.click("planItem-2"));
        QVERIFY(ui.click("slide-2"));
        QTest::mouseMove(ui.window, QPoint(2, ui.window->height() - 2)); // off the slides
        ui.settle();
        QTest::qWait(100);
        QVERIFY(ui.window->grabWindow().save(dir + QStringLiteral("/themed-main.png")));
        QVERIFY(ui.click("libraryTab-4"));
        ui.settle();
        QTest::qWait(100);
        QVERIFY(ui.window->grabWindow().save(dir + QStringLiteral("/theme-editor.png")));

        // A song theme with a picture behind it, in ALL CAPS, at 1024x768
        // (less the taskbar and title bar), scrolled to the background and
        // the reference / credits line.
        ui.window->resize(1024, 697);
        ui.controller->importMedia({QUrl::fromLocalFile(media("bars-720p.png")),
                                    QUrl::fromLocalFile(media("loop-1080p-vp9.webm"))});
        ui.themes->select(themeIndex(*ui.themes, "song"));
        ui.themes->setStyleValue("uppercase", true);
        ui.themes->setBackgroundMedia(ui.themes->mediaChoices().value(0).toMap().value("row").toInt());
        ui.settle();
        OperatorHarness::scrollIntoView(ui.item("themeFooterColour-FFE7A3"));
        ui.settle();
        QTest::qWait(300);
        QVERIFY(ui.window->grabWindow().save(dir + QStringLiteral("/theme-editor-background.png")));
        ui.themes->revert();
    }

    void editorInTheWindow()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click("libraryTab-4")); // Themes
        QQuickItem *dialog = ui.item("themeDialog");
        QVERIFY(dialog);
        QTRY_VERIFY(dialog->isVisible());
        QVERIFY(ui.click("theme-0"));
        const bool wasBold = ui.themes->style().value("weight").toInt() >= 600;
        QVERIFY(ui.click("themeBold"));
        QCOMPARE(ui.themes->style().value("weight").toInt() >= 600, !wasBold);
        QVERIFY(ui.themes->dirty());
        QQuickItem *preview = ui.item("themePreview");
        QVERIFY(preview);
        QVERIFY(ui.click("saveTheme"));
        QVERIFY(!ui.themes->dirty());
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!dialog->isVisible());

        // Unsaved changes are never dropped without asking: leaving asks
        // Save / Discard / Keep editing.
        QVERIFY(ui.click("libraryTab-4"));
        QTRY_VERIFY(dialog->isVisible());
        QVERIFY(ui.click("themeBold"));
        QVERIFY(ui.themes->dirty());
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(ui.item("themeUnsaved")->isVisible());
        QVERIFY(dialog->isVisible());
        QVERIFY(ui.click("themeUnsavedKeep"));
        QVERIFY(dialog->isVisible());
        QVERIFY(ui.themes->dirty()); // still there to save
        QVERIFY(ui.click("theme-1")); // another theme: asks too
        QTRY_VERIFY(ui.item("themeUnsaved")->isVisible());
        QCOMPARE(ui.themes->current(), 0);
        QVERIFY(ui.click("themeUnsavedDiscard"));
        QCOMPARE(ui.themes->current(), 1);
        QVERIFY(!ui.themes->dirty());
        QVERIFY(ui.click("themeBold"));
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(ui.item("themeUnsaved")->isVisible());
        QVERIFY(ui.click("themeUnsavedSave"));
        QTRY_VERIFY(!dialog->isVisible());
        QVERIFY(!ui.themes->dirty());

        // The Scripture tab opens quick search.
        QVERIFY(ui.click("libraryTab-1"));
        QTRY_VERIFY(ui.item("scriptureDialog") && ui.item("scriptureDialog")->isVisible());
    }
};

QTEST_MAIN(TestThemes)
#include "tst_themes.moc"
