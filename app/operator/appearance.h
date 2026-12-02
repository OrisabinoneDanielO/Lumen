#pragma once

#include <QObject>
#include <QString>

namespace lumen::app {

// The operator window's appearance (Plan ▾ → Appearance): "system" (follow
// the computer's light/dark setting, the default), "light" or "dark".
// Remembered in QSettings "ui/appearance"; the Theme singleton (app/ui)
// does the colours.
class Appearance : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)

public:
    explicit Appearance(QObject *parent = nullptr);

    QString mode() const { return m_mode; }
    // Unknown values are ignored (the choice stays as it was).
    void setMode(const QString &mode);

    // "system", "light" or "dark"; anything else is "system".
    static QString normalised(const QString &mode);
    static constexpr auto settingsKey = "ui/appearance";

signals:
    void modeChanged();

private:
    QString m_mode;
};

} // namespace lumen::app
