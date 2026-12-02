.pragma library

// What a timer shows at wall-clock time nowMs: the same rules as
// core::show::timerText (scene.cpp), for composed slides drawn in QML.
// Countdowns stop at 0:00 and round up; count-up clocks round down.
function timerText(timer, nowMs) {
    if (!timer || !timer.mode)
        return ""
    let ms
    if (timer.pausedMs !== undefined)
        ms = timer.pausedMs
    else if (timer.mode === "elapsed")
        ms = nowMs - (timer.startedAtMs !== undefined ? timer.startedAtMs : nowMs)
    else
        ms = (timer.endsAtMs !== undefined ? timer.endsAtMs : nowMs) - nowMs
    ms = Math.max(0, ms)
    const toDate = timer.mode === "countdownToDateTime"
    // Over: the finish text ("Happy New Year!") if it has one.
    if (toDate && ms === 0 && timer.finishText)
        return timer.finishText
    const countdown = timer.mode !== "elapsed"
    const seconds = countdown ? Math.floor((ms + 999) / 1000) : Math.floor(ms / 1000)
    const h = Math.floor(seconds / 3600), m = Math.floor(seconds / 60) % 60, s = seconds % 60
    const two = n => (n < 10 ? "0" : "") + n
    // A countdown to a date: whole days in front, "12d 04:31:09".
    if (toDate && h >= 24)
        return Math.floor(h / 24) + "d " + two(h % 24) + ":" + two(m) + ":" + two(s)
    return h > 0 ? h + ":" + two(m) + ":" + two(s) : m + ":" + two(s)
}
