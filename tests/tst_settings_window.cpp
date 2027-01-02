// The Settings window (Ctrl+,): each section opens, and a setting changed
// there takes effect and is kept.

#include "appearance.h"
#include "extrassettings.h"
#include "operatorharness.h"

#include <QGuiApplication>
#include <QQuickItem>
#include <QSettings>
#include <QStandardPaths>
#include <QTest>

using namespace lumen;
using lumen::test::OperatorHarness;

class TestSettingsWindow : public QObject
{
    Q_OBJECT

    static void forget()
    {
        QSettings s;
        for (const char *key : {"ui/showAdvanced", "experimental/ndi", "view/liveVideoPreview", "ui/appearance",
                                "show/transition"})
            s.remove(QLatin1String(key));
    }
    static bool shows(OperatorHarness &ui, const QString &name)
    {
        ui.settle();
        QQuickItem *item = ui.item(name);
        return item && item->isVisible();
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_settings_window"));
    }
    void init() { forget(); }
    void cleanupTestCase() { forget(); }

    void ctrlCommaOpensItAndEverySectionOpens()
    {
        app::ExtrasSettings extras;
        app::Appearance appearance;
        OperatorHarness ui;
        ui.extras = &extras;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_Comma, Qt::ControlModifier);
        QTRY_VERIFY(shows(ui, QStringLiteral("settingsSection-general")));
        for (const char *section : {"appearance", "outputs", "stage", "slides", "scripture", "songs", "network",
                                    "backups", "advanced", "general"}) {
            QVERIFY(ui.click(QStringLiteral("settingsSection-") + QLatin1String(section)));
            QTRY_VERIFY2(shows(ui, QStringLiteral("settingsPage-") + QLatin1String(section)), section);
        }
    }

    void aChangeTakesEffectAndIsKept()
    {
        app::ExtrasSettings extras;
        app::Appearance appearance;
        OperatorHarness ui;
        ui.extras = &extras;
        ui.appearance = &appearance;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_Comma, Qt::ControlModifier);
        QTRY_VERIFY(shows(ui, QStringLiteral("settingsSection-appearance")));

        QVERIFY(ui.click(QStringLiteral("settingsSection-appearance")));
        QTRY_VERIFY(shows(ui, QStringLiteral("settings-mode-light")));
        QVERIFY(ui.click(QStringLiteral("settings-mode-light")));
        QCOMPARE(appearance.mode(), QStringLiteral("light"));
        QCOMPARE(QSettings().value(QStringLiteral("ui/appearance")).toString(), QStringLiteral("light"));

        QVERIFY(ui.click(QStringLiteral("settingsSection-slides")));
        QTRY_VERIFY(shows(ui, QStringLiteral("settings-videoPreview")));
        QVERIFY(ui.controller->liveVideoPreview());
        QVERIFY(ui.click(QStringLiteral("settings-videoPreview")));
        QVERIFY(!ui.controller->liveVideoPreview());
        QVERIFY(!QSettings().value(QStringLiteral("view/liveVideoPreview"), true).toBool());

        QVERIFY(ui.click(QStringLiteral("settingsSection-advanced")));
        QTRY_VERIFY(shows(ui, QStringLiteral("settings-showAdvanced")));
        QVERIFY(!ui.item(QStringLiteral("settings-experimental/ndi")));
        QVERIFY(ui.click(QStringLiteral("settings-showAdvanced")));
        QTRY_VERIFY(shows(ui, QStringLiteral("settings-experimental/ndi")));
        QVERIFY(ui.click(QStringLiteral("settings-experimental/ndi")));
        QVERIFY(QSettings().value(QStringLiteral("experimental/ndi")).toBool());
    }

    void thePlanMenuLeadsThereAndEscapeCloses()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QVERIFY(ui.click(QStringLiteral("planMenuButton")));
        QVERIFY(ui.click(QStringLiteral("planSettings")));
        QVERIFY(ui.click(QStringLiteral("settingAll")));
        QTRY_VERIFY(shows(ui, QStringLiteral("settingsSection-general")));
        QWindow *settings = ui.item(QStringLiteral("settingsSection-general"))->window();
        QVERIFY(settings && settings != ui.window);
        QTest::keyClick(settings, Qt::Key_Escape);
        QTRY_VERIFY(!settings->isVisible());
    }

    void itOpensThePanelsThatHoldTheControls()
    {
        OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(false, &error), qPrintable(error));
        QTest::keyClick(ui.window, Qt::Key_Comma, Qt::ControlModifier);
        QTRY_VERIFY(shows(ui, QStringLiteral("settingsSection-network")));
        QVERIFY(ui.click(QStringLiteral("settingsSection-network")));
        QTRY_VERIFY(shows(ui, QStringLiteral("settings-remotePanel")));
        QVERIFY(ui.click(QStringLiteral("settings-remotePanel")));
        QTRY_VERIFY(shows(ui, QStringLiteral("remoteToggle")));
    }
};

QTEST_MAIN(TestSettingsWindow)
#include "tst_settings_window.moc"
