#pragma once

#include <QList>
#include <QMargins>
#include <QRect>
#include <QSize>

class QSettings;
class QWindow;

namespace lumen::app {

// Where the operator window opens: always inside the usable part of a screen
// (QScreen::availableGeometry, which leaves out the Windows taskbar, the
// macOS menu bar and dock, and Linux panels), so nothing runs under the
// taskbar or off the edge of a small monitor.
//
// The window's last size and place are kept (QSettings "ui/windowGeometry",
// "ui/windowMaximized") and brought back at the next start, moved and shrunk
// onto the screen if that screen is smaller now or gone.

// The rect for a window's contents that wanted `wanted`, made to fit inside
// `available` (the screen's usable area less the window frame): shrunk to
// fit, then moved in. An empty `wanted` fills `available`. `minimum` is the
// window's smallest size; a screen smaller than that still wins (the window
// must stay on screen).
QRect fitWindowRect(const QRect &wanted, const QRect &available, const QSize &minimum = {});

// Which of the screens' usable areas a saved window rect belongs on: the
// one it overlaps most, else (its screen is gone) the one whose centre is
// nearest; `primary` when the saved rect is empty; -1 with no screens.
int screenForRect(const QRect &saved, const QList<QRect> &available, int primary = 0);

// The rect a window first opens at (nothing saved): its default size,
// centred, if that fits the usable area with the frame; empty if it does
// not, meaning "open maximized".
QRect firstWindowRect(const QSize &defaultSize, const QRect &available, const QMargins &frame = {});

// Places `window` (already created) from the saved settings or, the first
// time, at its default size or maximized, and saves its place when the app
// quits.
void placeWindow(QWindow *window, const QSettings &settings);

} // namespace lumen::app
