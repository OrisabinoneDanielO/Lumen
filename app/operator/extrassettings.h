#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

namespace lumen::app {

// Two small things the operator can choose (0.4):
//
// 1. "Show advanced options" (Plan > Settings, off by default). Off, the
//    settings list is short. On, it also lists the experimental settings
//    ("experimental/*" in QSettings: timecode cues, NDI output, unfinished
//    translations), each off by default, in one place. They apply the next
//    time Lumen starts (main.cpp reads them while it builds the window).
//
// 2. The first-start Extras page: on the very first launch only, a short page
//    offering optional extras (more Bible translations, sample songs and
//    themes, the stage display) with Skip. Whatever is chosen, the page is
//    never shown again ("firstStart/done"). It is only offered when the
//    program says so (setFirstStartAllowed): never in tests, check runs, or
//    for a library that has been used before.
class ExtrasSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool showAdvanced READ showAdvanced WRITE setShowAdvanced NOTIFY showAdvancedChanged)
    // The experimental settings: [{key, label, detail, on}], empty unless
    // showAdvanced is on.
    Q_PROPERTY(QVariantList advancedOptions READ advancedOptions NOTIFY advancedChanged)
    Q_PROPERTY(bool firstStart READ firstStart NOTIFY firstStartChanged)

public:
    explicit ExtrasSettings(QObject *parent = nullptr);

    bool showAdvanced() const { return m_showAdvanced; }
    void setShowAdvanced(bool on);

    QVariantList advancedOptions() const;
    // Every experimental option whatever the switch says (for the program and tests).
    static QVariantList allAdvancedOptions();
    Q_INVOKABLE void setAdvancedOption(const QString &key, bool on);
    static bool advancedValue(const QString &key);

    // Whether the Extras page is showing now.
    bool firstStart() const { return m_firstStart; }
    // Said by main.cpp before the window loads: true only for a first launch
    // (no "firstStart/done" yet). Does nothing once the page was done.
    void setFirstStartAllowed(bool allowed);
    // The page's buttons. Skip chooses nothing; Continue says which extras.
    Q_INVOKABLE void skipFirstStart();
    Q_INVOKABLE void finishFirstStart(bool bibles, bool samples, bool stage);

    static constexpr auto showAdvancedKey = "ui/showAdvanced";
    static constexpr auto firstStartKey = "firstStart/done";

signals:
    void showAdvancedChanged();
    void advancedChanged();
    void firstStartChanged();
    // Sent once, after the page is closed, for each extra that was ticked.
    void extrasChosen(bool bibles, bool samples, bool stage);

private:
    bool m_showAdvanced = false;
    bool m_firstStart = false;
};

} // namespace lumen::app
