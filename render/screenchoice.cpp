#include "screenchoice.h"

namespace lumen::render {

ScreenChoice chooseOutputScreen(int screenCount, int primaryIndex, std::optional<int> requested)
{
    if (screenCount <= 0)
        return {};
    if (requested && *requested >= 0 && *requested < screenCount)
        return {*requested, true};
    if (primaryIndex < 0 || primaryIndex >= screenCount)
        primaryIndex = 0;
    for (int i = 0; i < screenCount; ++i) {
        if (i != primaryIndex)
            return {i, true};
    }
    return {primaryIndex, false};
}

} // namespace lumen::render

#include <QScreen>

namespace lumen::render {

ScreenKey keyOf(const QScreen *screen)
{
    if (!screen)
        return {};
    return {screen->name(), screen->serialNumber(), screen->model(), screen->geometry()};
}

QScreen *matchScreen(const ScreenKey &key, const QList<QScreen *> &screens)
{
    if (key.isNull())
        return nullptr;
    if (!key.serial.isEmpty()) {
        for (QScreen *screen : screens) {
            if (screen->serialNumber() == key.serial && screen->model() == key.model)
                return screen;
        }
    }
    for (QScreen *screen : screens) {
        if (screen->name() == key.name && !key.name.isEmpty()
            && (key.serial.isEmpty() || screen->serialNumber().isEmpty()))
            return screen;
    }
    if (key.serial.isEmpty()) {
        for (QScreen *screen : screens) {
            if (screen->serialNumber().isEmpty() && screen->geometry() == key.geometry)
                return screen;
        }
    }
    return nullptr;
}

} // namespace lumen::render
