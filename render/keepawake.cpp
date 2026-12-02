#include "keepawake.h"

#include <QtGlobal>

#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace lumen::render {

namespace {

void applySystem(bool active)
{
#ifdef Q_OS_WIN
    // ES_CONTINUOUS keeps the request until it is changed; without the other
    // flags it clears it.
    SetThreadExecutionState(active ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED) : ES_CONTINUOUS);
#else
    Q_UNUSED(active);
#endif
}

} // namespace

KeepAwake::KeepAwake() : m_apply(applySystem) {}

KeepAwake::KeepAwake(Apply apply) : m_apply(std::move(apply)) {}

KeepAwake::~KeepAwake()
{
    setActive(false);
}

void KeepAwake::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    if (m_apply)
        m_apply(active);
}

bool KeepAwake::supported()
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

} // namespace lumen::render
