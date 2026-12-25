#include "audioplayer.h"
#include "extrassettings.h"
#include "operatorharness.h"
#include "themes.h"

#include "lumen/core/show/layouts.h"
#include "lumen/core/show/textstyle.h"

#include <QCoreApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <functional>

using namespace lumen;
using core::show::TextStyle;
using lumen::test::OperatorHarness;

// 0.4: the Show advanced options switch, the first-start Extras page, the
// bilingual second-line theme options and the moving-or-still video setting.
// All offscreen.
class TestExtrasSettings : public QObject
{
    Q_OBJECT

    static void forget()
    {
        QSettings s;
        for (const char *key : {"ui/showAdvanced", "firstStart/done", "experimental/timecodeCues", "experimental/ndi",
                                "experimental/draftLanguages", "view/liveVideoPreview"})
            s.remove(QLatin1String(key));
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_extras_settings"));
    }
    void init() { forget(); }

    // 1. Advanced switch.
    void advancedIsOffAndHidesTheExperimentalSettings()
    {
        app::ExtrasSettings extras;
        QVERIFY(!extras.showAdvanced());
        QVERIFY(extras.advancedOptions().isEmpty());
        QCOMPARE(app::ExtrasSettings::allAdvancedOptions().size(), 3);
        for (const QVariant &o : app::ExtrasSettings::allAdvancedOptions()) // all off by default
            QVERIFY(!o.toMap().value(QStringLiteral("on")).toBool());

        QSignalSpy spy(&extras, &app::ExtrasSettings::advancedChanged);
        extras.setShowAdvanced(true);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(extras.advancedOptions().size(), 3);
        extras.setAdvancedOption(QStringLiteral("experimental/ndi"), true);
        extras.setAdvancedOption(QStringLiteral("not/a/setting"), true); // ignored
        QVERIFY(QSettings().value(QStringLiteral("experimental/ndi")).toBool());
        QVERIFY(!QSettings().contains(QStringLiteral("not/a/setting")));
        QVERIFY(app::ExtrasSettings().showAdvanced()); // kept
        extras.setShowAdvanced(false);
        QVERIFY(extras.advancedOptions().isEmpty());
        QVERIFY(QSettings().value(QStringLiteral("experimental/ndi")).toBool()); // choices stay
    }

    void settingsPageShowsAdvancedOnlyWhenSwitchedOn()
    {
        app::ExtrasSettings extras;
        OperatorHarness h;
        h.extras = &extras;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        QVERIFY(h.click(QStringLiteral("planMenuButton")));
        QVERIFY(h.click(QStringLiteral("planSettings")));
        QQuickItem *advanced = h.item(QStringLiteral("settingShowAdvanced"));
        QVERIFY(advanced && advanced->isVisible());
        QVERIFY(!h.item(QStringLiteral("advanced-experimental/ndi")));
        QVERIFY(h.click(QStringLiteral("settingShowAdvanced")));
        QVERIFY(extras.showAdvanced());
        h.settle();
        QQuickItem *ndi = h.item(QStringLiteral("advanced-experimental/ndi"));
        QVERIFY(ndi && ndi->isVisible());
        QVERIFY(h.click(QStringLiteral("advanced-experimental/ndi")));
        QVERIFY(QSettings().value(QStringLiteral("experimental/ndi")).toBool());
        QVERIFY(h.click(QStringLiteral("settingShowAdvanced")));
        h.settle();
        QVERIFY(!h.item(QStringLiteral("advanced-experimental/ndi")));
    }

    // 2. First-start Extras page.
    void extrasPageShowsOnceAndNeverAgain()
    {
        app::ExtrasSettings none; // not allowed: as in every other test
        QVERIFY(!none.firstStart());

        app::ExtrasSettings first;
        first.setFirstStartAllowed(true);
        QVERIFY(first.firstStart());
        {
            OperatorHarness h;
            h.extras = &first;
            QString error;
            QVERIFY2(h.load(false, &error), qPrintable(error));
            QQuickItem *page = h.item(QStringLiteral("extrasPage"));
            QVERIFY(page);
            QTRY_VERIFY(h.item(QStringLiteral("extrasSkip")));
            QSignalSpy chosen(&first, &app::ExtrasSettings::extrasChosen);
            QVERIFY(h.click(QStringLiteral("extrasStage")));
            QVERIFY(h.click(QStringLiteral("extrasContinue")));
            QVERIFY(!first.firstStart());
            QCOMPARE(chosen.count(), 1);
            QCOMPARE(chosen.first(), (QVariantList{false, false, true}));
            h.settle();
            QVERIFY(!h.item(QStringLiteral("extrasSkip")));
        }
        QVERIFY(QSettings().value(QStringLiteral("firstStart/done")).toBool());
        app::ExtrasSettings next; // the next start
        next.setFirstStartAllowed(true);
        QVERIFY(!next.firstStart());
    }

    void skipChoosesNothing()
    {
        app::ExtrasSettings extras;
        extras.setFirstStartAllowed(true);
        QSignalSpy chosen(&extras, &app::ExtrasSettings::extrasChosen);
        extras.skipFirstStart();
        QCOMPARE(chosen.count(), 0);
        QVERIFY(!extras.firstStart());
        app::ExtrasSettings next;
        next.setFirstStartAllowed(true);
        QVERIFY(!next.firstStart());
    }

    void sampleThemesAreAddedOnce()
    {
        auto db = core::data::Database::open(core::data::Database::inMemory());
        QVERIFY(db.ok());
        QVERIFY(app::ensureDefaultThemes(*db.value()).ok());
        const auto before = app::listThemes(*db.value());
        QVERIFY(before.ok());
        const auto added = app::addSampleThemes(*db.value());
        QVERIFY(added.ok());
        QVERIFY(added.value() >= 1);
        QCOMPARE(app::listThemes(*db.value()).value().size(), before.value().size() + size_t(added.value()));
        QCOMPARE(app::addSampleThemes(*db.value()).value(), 0);
    }

    // 3. Bilingual slides: the second line's options.
    void secondLineStyleIsWrittenOnlyWhenNotDefault()
    {
        const TextStyle plain;
        QVERIFY(!plain.toJson().contains(QStringLiteral("secondUppercase")));
        QVERIFY(!plain.toJson().contains(QStringLiteral("secondLineHeight")));
        TextStyle s;
        s.secondUppercase = true;
        s.secondLineHeight = 1.5;
        const QJsonObject json = s.toJson();
        QCOMPARE(json.value("secondUppercase").toBool(), true);
        QCOMPARE(json.value("secondLineHeight").toDouble(), 1.5);
        QCOMPARE(TextStyle::fromJson(json), s);
        QVERIFY(TextStyle::fromJson({{"secondLineHeight", 99.0}}).secondLineHeight == 0.0); // out of range
    }

    void twoLanguageLayoutAppliesThem()
    {
        TextStyle style;
        const QJsonArray normal = core::show::twoLanguageLayout(style, QStringLiteral("Amazing grace"),
                                                                  QStringLiteral("Oore-ofe iyanu"), {});
        QVERIFY(!normal[1].toObject().value("style").toObject().contains(QStringLiteral("uppercase")));
        QCOMPARE(normal[1].toObject().value("style").toObject().value("lineHeight").toDouble(), style.lineHeight);

        style.secondUppercase = true;
        style.secondLineHeight = 1.6;
        const QJsonArray set = core::show::twoLanguageLayout(style, QStringLiteral("Amazing grace"),
                                                              QStringLiteral("Oore-ofe iyanu"), {});
        const QJsonObject second = set[1].toObject().value("style").toObject();
        QCOMPARE(second.value("uppercase").toBool(), true);
        QCOMPARE(second.value("lineHeight").toDouble(), 1.6);
        // The first language is left as it was.
        QVERIFY(!set[0].toObject().value("style").toObject().contains(QStringLiteral("uppercase")));
        QCOMPARE(set[0].toObject().value("style").toObject().value("lineHeight").toDouble(), style.lineHeight);
        // Laid out again for another screen shape, the options stay.
        const auto again = core::show::reflowComposed(set, QSizeF(1440, 1080));
        QVERIFY(again);
        QCOMPARE((*again)[1].toObject().value("style").toObject().value("uppercase").toBool(), true);
    }

    void outputDrawsTheSecondLineInCapitals()
    {
        TextStyle style;
        style.secondUppercase = true;
        const QJsonArray elements = core::show::twoLanguageLayout(style, QStringLiteral("Amazing grace"),
                                                                    QStringLiteral("Oore-ofe iyanu"), {});
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nimport Lumen.Slides\nComposedSlide { width: 960; height: 540 }", QUrl());
        QScopedPointer<QObject> slide(component.create());
        QVERIFY2(slide, qPrintable(component.errorString()));
        slide->setProperty("elements", QVariant::fromValue(elements.toVariantList()));
        auto *root = qobject_cast<QQuickItem *>(slide.data());
        QVERIFY(root);
        QQuickWindow window;
        window.resize(960, 540);
        root->setParentItem(window.contentItem());
        window.show();
        QTest::qWait(50);
        int upper = 0, mixed = 0;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
            // The words themselves (their outline and shadow draw copies).
            if (item->objectName().startsWith(QStringLiteral("elementText")) && item->isVisible()
                && !item->property("text").toString().isEmpty()) {
                if (item->property("font").value<QFont>().capitalization() == QFont::AllUppercase)
                    ++upper;
                else
                    ++mixed;
            }
            for (QQuickItem *child : item->childItems())
                walk(child);
        };
        walk(root);
        QCOMPARE(upper, 1);
        QCOMPARE(mixed, 1);
    }

    void themeEditorSetsTheSecondLine()
    {
        OperatorHarness h;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        h.themes->select(0);
        h.themes->setStyleValue(QStringLiteral("secondUppercase"), true);
        h.themes->setStyleValue(QStringLiteral("secondLineHeight"), 1.33);
        QCOMPARE(h.themes->editing().style.secondUppercase, true);
        QCOMPARE(h.themes->editing().style.secondLineHeight, 1.35); // steps of 0.05
        h.themes->setStyleValue(QStringLiteral("secondLineHeight"), 0);
        QCOMPARE(h.themes->editing().style.secondLineHeight, 0.0);
    }

    // 4. Moving video or a still frame in Preview and Live.
    void videoPreviewDefaultsToMovingAndIsASetting()
    {
        app::ExtrasSettings extras;
        OperatorHarness h;
        h.extras = &extras;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        QVERIFY(h.controller->liveVideoPreview()); // moving by default
        QVERIFY(h.click(QStringLiteral("planMenuButton")));
        QVERIFY(h.click(QStringLiteral("planSettings")));
        QVERIFY(h.click(QStringLiteral("settingVideoPreview")));
        QVERIFY(!h.controller->liveVideoPreview());
        QCOMPARE(QSettings().value(QStringLiteral("view/liveVideoPreview")).toBool(), false);
        QVERIFY(h.click(QStringLiteral("settingVideoPreview")));
        QVERIFY(h.controller->liveVideoPreview());
    }

    // The audio player strip is switched on and off from Settings.
    void audioPlayerSwitchInSettings()
    {
        QSettings().remove(QStringLiteral("audio/enabled"));
        app::AudioPlayer player;
        OperatorHarness h;
        h.audioPlayer = &player;
        QString error;
        QVERIFY2(h.load(false, &error), qPrintable(error));
        QVERIFY(!player.enabled()); // off by default
        QVERIFY(h.click(QStringLiteral("planMenuButton")));
        QVERIFY(h.click(QStringLiteral("planSettings")));
        QVERIFY(h.click(QStringLiteral("settingAudioPlayer")));
        QVERIFY(player.enabled());
        QCOMPARE(QSettings().value(QStringLiteral("audio/enabled")).toBool(), true);
        QTRY_VERIFY(h.item(QStringLiteral("audioStrip")) && h.item(QStringLiteral("audioStrip"))->isVisible());
        player.setEnabled(false);
        QSettings().remove(QStringLiteral("audio/enabled"));
    }
};

QTEST_MAIN(TestExtrasSettings)
#include "tst_extras_settings.moc"
