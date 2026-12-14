#pragma once

#include <functional>

namespace lumen::render {

// Keeps the screens on (no display sleep, no screen saver, no system sleep)
// while an output is showing. On Windows this is SetThreadExecutionState
// (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED) on the thread
// that owns the object, which Windows drops by itself when the process ends.
// macOS: IOPMAssertionCreateWithName (no display sleep, no idle system
// sleep), released by the system when the process ends. Linux: Inhibit and
// UnInhibit on org.freedesktop.ScreenSaver over QtDBus (compiled out when
// QtDBus is not there; the bus drops it when the process ends).
//
// One per render process, held by its output window, so the screens stay on
// as long as the audience sees something, even if the operator UI crashed.
class KeepAwake
{
public:
    // The system call; replaceable for tests. Takes whether to keep awake.
    using Apply = std::function<void(bool)>;

    KeepAwake();
    explicit KeepAwake(Apply apply);
    ~KeepAwake();
    KeepAwake(const KeepAwake &) = delete;
    KeepAwake &operator=(const KeepAwake &) = delete;

    void setActive(bool active);
    bool active() const { return m_active; }

    // Whether any KeepAwake in this process is on (tests, status).
    static bool isInhibiting();

    // Whether this build has a way to keep the screens on.
    static bool supported();

private:
    Apply m_apply;
    bool m_active = false;
};

} // namespace lumen::render
