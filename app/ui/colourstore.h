#pragma once

#include <QObject>
#include <QSettings>
#include <QtQml/qqmlregistration.h>

namespace lumen::ui {

// The colour picker's recent and saved colours, kept in the app's settings
// (category "colours") from C++ like every other setting. (QtCore's QML
// Settings type crashed on macOS when the picker was first made.)
class ColourStore : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;
    // A JSON list of "#RRGGBB" strings ("[]" when none).
    Q_INVOKABLE QString read(const QString &key) const
    {
        return QSettings().value(QStringLiteral("colours/") + key, QStringLiteral("[]")).toString();
    }
    Q_INVOKABLE void write(const QString &key, const QString &json)
    {
        QSettings().setValue(QStringLiteral("colours/") + key, json);
    }
};

} // namespace lumen::ui
