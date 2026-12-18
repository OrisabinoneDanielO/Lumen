#include "extrassettings.h"

#include <QCoreApplication>
#include <QSettings>
#include <QVariantMap>

namespace lumen::app {

namespace {

struct Advanced
{
    const char *key;
    const char *label;
    const char *detail;
};

// Off by default; each is read once at start.
const Advanced advancedList[] = {
    {"experimental/timecodeCues", QT_TRANSLATE_NOOP("ExtrasSettings", "Timecode cues"),
     QT_TRANSLATE_NOOP("ExtrasSettings", "Cues fired from a timecode")},
    {"experimental/ndi", QT_TRANSLATE_NOOP("ExtrasSettings", "NDI output"),
     QT_TRANSLATE_NOOP("ExtrasSettings", "Untested; needs the NDI Runtime")},
    {"experimental/draftLanguages", QT_TRANSLATE_NOOP("ExtrasSettings", "Unfinished translations"),
     QT_TRANSLATE_NOOP("ExtrasSettings", "Also list languages not fully translated")},
};

} // namespace

ExtrasSettings::ExtrasSettings(QObject *parent) : QObject(parent)
{
    m_showAdvanced = QSettings().value(QLatin1String(showAdvancedKey), false).toBool();
}

void ExtrasSettings::setShowAdvanced(bool on)
{
    if (on == m_showAdvanced)
        return;
    m_showAdvanced = on;
    QSettings().setValue(QLatin1String(showAdvancedKey), on);
    emit showAdvancedChanged();
    emit advancedChanged();
}

QVariantList ExtrasSettings::allAdvancedOptions()
{
    QVariantList list;
    for (const Advanced &a : advancedList) {
        list << QVariantMap{{QStringLiteral("key"), QString::fromLatin1(a.key)},
                            {QStringLiteral("label"), QCoreApplication::translate("ExtrasSettings", a.label)},
                            {QStringLiteral("detail"), QCoreApplication::translate("ExtrasSettings", a.detail)},
                            {QStringLiteral("on"), advancedValue(QString::fromLatin1(a.key))}};
    }
    return list;
}

QVariantList ExtrasSettings::advancedOptions() const
{
    return m_showAdvanced ? allAdvancedOptions() : QVariantList();
}

bool ExtrasSettings::advancedValue(const QString &key)
{
    return QSettings().value(key, false).toBool();
}

void ExtrasSettings::setAdvancedOption(const QString &key, bool on)
{
    for (const Advanced &a : advancedList) {
        if (key == QLatin1String(a.key)) {
            QSettings().setValue(key, on);
            emit advancedChanged();
            return;
        }
    }
}

void ExtrasSettings::setFirstStartAllowed(bool allowed)
{
    const bool show = allowed && !QSettings().value(QLatin1String(firstStartKey), false).toBool();
    if (show == m_firstStart)
        return;
    m_firstStart = show;
    emit firstStartChanged();
}

void ExtrasSettings::finishFirstStart(bool bibles, bool samples, bool stage)
{
    if (!m_firstStart)
        return;
    QSettings().setValue(QLatin1String(firstStartKey), true);
    m_firstStart = false;
    emit firstStartChanged();
    if (bibles || samples || stage)
        emit extrasChosen(bibles, samples, stage);
}

void ExtrasSettings::skipFirstStart()
{
    finishFirstStart(false, false, false);
}

} // namespace lumen::app
