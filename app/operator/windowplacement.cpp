#include "windowplacement.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QWindow>

#include <algorithm>
#include <limits>

namespace lumen::app {

namespace {

constexpr auto geometryKey = "ui/windowGeometry";
constexpr auto maximizedKey = "ui/windowMaximized";

QList<QRect> availableAreas(int *primary)
{
    QList<QRect> areas;
    const QList<QScreen *> screens = QGuiApplication::screens();
    *primary = 0;
    for (int i = 0; i < screens.size(); ++i) {
        areas << screens[i]->availableGeometry();
        if (screens[i] == QGuiApplication::primaryScreen())
            *primary = i;
    }
    return areas;
}

} // namespace

QRect fitWindowRect(const QRect &wanted, const QRect &available, const QSize &minimum)
{
    if (available.isEmpty())
        return wanted;
    if (wanted.isEmpty())
        return available;
    QSize size = wanted.size();
    if (minimum.isValid())
        size = size.expandedTo(minimum);
    size = size.boundedTo(available.size());
    QRect rect(wanted.topLeft(), size);
    if (rect.right() > available.right())
        rect.moveRight(available.right());
    if (rect.bottom() > available.bottom())
        rect.moveBottom(available.bottom());
    if (rect.left() < available.left())
        rect.moveLeft(available.left());
    if (rect.top() < available.top())
        rect.moveTop(available.top());
    return rect;
}

int screenForRect(const QRect &saved, const QList<QRect> &available, int primary)
{
    if (available.isEmpty())
        return -1;
    primary = std::clamp(primary, 0, int(available.size()) - 1);
    if (saved.isEmpty())
        return primary;
    int best = -1;
    qint64 bestArea = 0;
    for (int i = 0; i < available.size(); ++i) {
        const QRect overlap = saved.intersected(available[i]);
        const qint64 area = overlap.isEmpty() ? 0 : qint64(overlap.width()) * overlap.height();
        if (area > bestArea) {
            bestArea = area;
            best = i;
        }
    }
    if (best >= 0)
        return best;
    // Off every screen (the screen it was on is gone): the nearest one.
    qint64 nearest = std::numeric_limits<qint64>::max();
    for (int i = 0; i < available.size(); ++i) {
        const QPoint d = available[i].center() - saved.center();
        const qint64 distance = qint64(d.x()) * d.x() + qint64(d.y()) * d.y();
        if (distance < nearest) {
            nearest = distance;
            best = i;
        }
    }
    return best;
}

QRect firstWindowRect(const QSize &defaultSize, const QRect &available, const QMargins &frame)
{
    const QRect inside = available.marginsRemoved(frame);
    if (defaultSize.width() > inside.width() || defaultSize.height() > inside.height())
        return {};
    QRect rect(QPoint(), defaultSize);
    rect.moveCenter(inside.center());
    return rect;
}

void placeWindow(QWindow *window, const QSettings &settings)
{
    if (!window)
        return;
    int primary = 0;
    const QList<QRect> areas = availableAreas(&primary);
    if (areas.isEmpty())
        return;
    const QRect saved = settings.value(QLatin1String(geometryKey)).toRect();
    const bool maximized = settings.value(QLatin1String(maximizedKey), false).toBool();
    const QRect area = areas[screenForRect(saved, areas, primary)];
    // The frame (title bar and borders) is known once the window is shown;
    // before that, allow for a typical title bar.
    QMargins frame = window->frameMargins();
    if (frame.isNull() && !(window->flags() & Qt::FramelessWindowHint)
        && QGuiApplication::platformName() != QLatin1String("offscreen"))
        frame = QMargins(8, 32, 8, 8);
    const QRect inside = area.marginsRemoved(frame);

    // A screen smaller than the window's smallest size: the window shrinks
    // with it rather than run off the screen.
    window->setMinimumSize(window->minimumSize().boundedTo(inside.size()));

    if (!saved.isEmpty()) {
        window->setGeometry(fitWindowRect(saved, inside, window->minimumSize()));
        if (maximized)
            window->showMaximized();
    } else if (const QRect first = firstWindowRect(window->size(), area, frame); !first.isEmpty()) {
        window->setGeometry(first);
    } else {
        // Too big for this screen (a 1280x1024 monitor, a small laptop):
        // maximized, which fills the usable area exactly.
        window->setGeometry(inside);
        window->showMaximized();
    }

    QObject::connect(qApp, &QCoreApplication::aboutToQuit, window, [window] {
        QSettings settings;
        const Qt::WindowStates states = window->windowStates();
        const bool isMaximized = states & Qt::WindowMaximized;
        settings.setValue(QLatin1String(maximizedKey), isMaximized);
        // Maximized: keep the last ordinary size, for when it is restored.
        if (!isMaximized && !(states & (Qt::WindowMinimized | Qt::WindowFullScreen)))
            settings.setValue(QLatin1String(geometryKey), window->geometry());
    });
}

} // namespace lumen::app
