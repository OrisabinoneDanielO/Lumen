#pragma once

#include <optional>

namespace lumen::render {

struct ScreenChoice
{
    int index = -1;          // into QGuiApplication::screens(); -1: no screen
    bool fullscreen = false; // false: an ordinary window the operator can move

    bool operator==(const ScreenChoice &) const = default;
};

// Picks where the output window goes.
// - A valid requested screen is used fullscreen, as asked.
// - Otherwise the first screen that is not the operator's (primary) screen.
// - With only one screen, a window on it instead, so the output never covers
//   the operator UI.
ScreenChoice chooseOutputScreen(int screenCount, int primaryIndex, std::optional<int> requested);

} // namespace lumen::render

#include <QList>
#include <QRect>
#include <QString>

class QScreen;

namespace lumen::render {

// A screen as remembered across unplugging: its name, and its serial number
// and model where the system gives them, and where it was.
struct ScreenKey
{
    QString name;
    QString serial;
    QString model;
    QRect geometry;

    bool isNull() const { return name.isEmpty() && serial.isEmpty() && geometry.isNull(); }
};

ScreenKey keyOf(const QScreen *screen);

// The screen that is the remembered one, or nullptr: the same serial and
// model; else (when either has no serial) the same name; else (when neither
// has a serial) the same place. A screen with a different serial is a
// different monitor, even on the same port.
QScreen *matchScreen(const ScreenKey &key, const QList<QScreen *> &screens);

} // namespace lumen::render
