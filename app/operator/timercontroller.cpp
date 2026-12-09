#include "timercontroller.h"

#include "operatorcontroller.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/showcontroller.h"

#include <QDateTime>
#include <QJsonObject>
#include <QLocale>
#include <QUrl>

namespace lumen::app {

using namespace core::data;
using core::show::Content;
using core::show::Layer;

namespace {

QString modeName(TimerMode mode)
{
    switch (mode) {
    case TimerMode::Countdown: return QStringLiteral("countdown");
    case TimerMode::CountdownToTime: return QStringLiteral("countdownToTime");
    case TimerMode::Elapsed: return QStringLiteral("elapsed");
    case TimerMode::CountdownToDateTime: return QStringLiteral("countdownToDateTime");
    }
    return {};
}

QString clockText(qint64 ms)
{
    return core::show::timerText(QJsonObject{{"mode", "countdown"}, {"pausedMs", ms}}, 0);
}

// Countdowns to a time of day or a date always count; nobody starts them.
bool alwaysCounting(TimerMode mode)
{
    return mode == TimerMode::CountdownToTime || mode == TimerMode::CountdownToDateTime;
}

} // namespace

TimerController::TimerController(OperatorController &op, core::show::ShowController &show, QObject *parent)
    : QObject(parent), m_op(op), m_show(show), m_now([] { return QDateTime::currentMSecsSinceEpoch(); })
{
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        rollOver();
        refresh();
    });
    m_tick.start();
}

void TimerController::attach(Database &db)
{
    m_db = &db;
    auto existing = Repository<Timer>(db).list();
    if (existing.ok() && existing.value().empty()) {
        // Three to start with; the operator can add more.
        (void)db.inTransaction([&]() -> core::Status {
            for (const Timer &t : {Timer{.name = tr("Service start"), .mode = TimerMode::CountdownToTime, .targetTime = QTime(10, 0)},
                                   Timer{.name = tr("Sermon"), .mode = TimerMode::Countdown, .durationMs = 30 * 60 * 1000},
                                   Timer{.name = tr("Elapsed"), .mode = TimerMode::Elapsed}}) {
                if (auto created = Repository<Timer>(db).create(t); !created.ok())
                    return created.error();
            }
            return core::success();
        });
    }
    load();
    m_op.setTimerSource([this](const QString &name) { return spec(name); });
}

void TimerController::load()
{
    m_timers.clear();
    if (m_db) {
        if (auto all = Repository<Timer>(*m_db).list(); all.ok())
            m_timers = all.value();
    }
    for (const Timer &t : m_timers) {
        if (!m_states.contains(t.id))
            m_states.insert(t.id, initialState(t));
    }
    refresh();
}

TimerController::State TimerController::initialState(const Timer &timer) const
{
    State state;
    if (timer.mode == TimerMode::Countdown)
        state.pausedMs = timer.durationMs;
    return state;
}

QString TimerController::idAt(int row) const
{
    return row >= 0 && row < int(m_timers.size()) ? m_timers[size_t(row)].id : QString();
}

QJsonObject TimerController::specFor(const QString &id) const
{
    const auto timer = std::find_if(m_timers.begin(), m_timers.end(), [&](const Timer &t) { return t.id == id; });
    if (timer == m_timers.end())
        return {};
    QJsonObject spec{{"id", id}, {"mode", modeName(timer->mode)}};
    if (timer->mode == TimerMode::CountdownToDateTime) {
        // A fixed moment, as milliseconds since 1970 UTC: the output counts
        // to it on its own clock, across days and summer time changes.
        spec.insert("endsAtMs", timer->targetDateTime ? timer->targetDateTime->toMSecsSinceEpoch() : m_now());
        if (!timer->finishText.isEmpty())
            spec.insert("finishText", timer->finishText);
        return spec;
    }
    if (timer->mode == TimerMode::CountdownToTime) {
        // The time of day it counts to (nextTimeOfDay): just past shows 0:00,
        // never a jump to tomorrow, so a late start or a slide sent again
        // after 10:30 does not show "23:59".
        const QDateTime ends = nextTimeOfDay(timer->targetTime.value_or(QTime(0, 0)),
                                             QDateTime::fromMSecsSinceEpoch(m_now()));
        spec.insert("endsAtMs", ends.toMSecsSinceEpoch());
        return spec;
    }
    const State state = m_states.value(id);
    if (!state.running)
        spec.insert("pausedMs", state.pausedMs);
    else if (timer->mode == TimerMode::Countdown)
        spec.insert("endsAtMs", state.endsAtMs);
    else
        spec.insert("startedAtMs", state.startedAtMs);
    return spec;
}

std::optional<QJsonObject> TimerController::spec(const QString &name) const
{
    for (const Timer &t : m_timers) {
        if (!name.isEmpty() && t.name.compare(name, Qt::CaseInsensitive) == 0)
            return specFor(t.id);
    }
    for (const Timer &t : m_timers) {
        if (t.mode == TimerMode::CountdownToTime)
            return specFor(t.id);
    }
    return m_timers.empty() ? std::nullopt : std::optional<QJsonObject>(specFor(m_timers.front().id));
}

bool TimerController::start(int row)
{
    const QString id = idAt(row);
    const Timer &timer = m_timers[size_t(std::max(row, 0))];
    if (id.isEmpty() || alwaysCounting(timer.mode) || m_states[id].running)
        return false;
    State &state = m_states[id];
    const qint64 now = m_now();
    state.running = true;
    if (timer.mode == TimerMode::Countdown)
        state.endsAtMs = now + state.pausedMs;
    else
        state.startedAtMs = now - state.pausedMs;
    updateOnScreen(id);
    return true;
}

bool TimerController::pause(int row)
{
    const QString id = idAt(row);
    if (id.isEmpty() || !m_states[id].running)
        return false;
    State &state = m_states[id];
    const qint64 now = m_now();
    state.running = false;
    state.pausedMs = m_timers[size_t(row)].mode == TimerMode::Countdown ? std::max<qint64>(0, state.endsAtMs - now)
                                                                         : now - state.startedAtMs;
    updateOnScreen(id);
    return true;
}

bool TimerController::reset(int row)
{
    const QString id = idAt(row);
    if (id.isEmpty())
        return false;
    m_states[id] = initialState(m_timers[size_t(row)]);
    updateOnScreen(id);
    return true;
}

bool TimerController::show(int row)
{
    const QString id = idAt(row);
    if (id.isEmpty())
        return false;
    m_shownId = id; // the stage display picks it up (stageTimer)
    refresh();
    emit statesChanged();
    return true;
}

void TimerController::hide()
{
    m_shownId.clear();
    refresh();
    emit statesChanged();
}

QDateTime TimerController::nextTimeOfDay(QTime target, const QDateTime &now)
{
    // Local time. The service it counts to may have just started: a time up
    // to 3 hours ago (yesterday's, just after midnight) is that one, at 0:00.
    // Otherwise the next one, except that a morning time typed for this
    // afternoon ("3:30" at 3:09 pm) means the afternoon one within 3 hours.
    constexpr qint64 window = 3 * 3600;
    const QDate today = now.date();
    for (const QDate day : {today.addDays(-1), today, today.addDays(1)}) {
        const QDateTime at(day, target);
        if (at.addSecs(window) < now)
            continue;
        if (at > now && target.hour() < 12) {
            const QDateTime afternoon = at.addSecs(-12 * 3600);
            if (afternoon > now && afternoon <= now.addSecs(window))
                return afternoon;
        }
        return at;
    }
    return QDateTime(today.addDays(1), target);
}

QTime TimerController::parseTimeOfDay(const QString &text)
{
    // "10:30", "15:30", "3:30 pm", "3:30pm", "3pm"
    const QString t = text.trimmed().toLower().remove(u' ').replace(u'.', u':');
    for (const char *format : {"H:mm", "h:mmap", "hap", "H"}) {
        const QTime time = QLocale::c().toTime(t, QLatin1String(format));
        if (time.isValid())
            return time;
    }
    return {};
}

QDateTime TimerController::parseDateTime(const QString &date, const QString &time, const QDateTime &now)
{
    const QTime at = time.trimmed().isEmpty() ? QTime(0, 0) : parseTimeOfDay(time);
    if (!at.isValid())
        return {};
    const QString d = date.trimmed().toLower().remove(u' ');
    // Without a year: this year's, or next year's if this year's has passed.
    const auto next = [&](int month, int day) {
        QDateTime candidate(QDate(now.date().year(), month, day), at);
        if (candidate.isValid() && candidate <= now)
            candidate = QDateTime(QDate(now.date().year() + 1, month, day), at);
        return candidate;
    };
    if (d == QLatin1String("newyear"))
        return next(1, 1);
    if (d == QLatin1String("christmas"))
        return next(12, 25);
    // Day first, as written in most of the world: 31/12/2026, 31.12.26,
    // 31-12; or the year first: 2026-12-31.
    const QStringList parts = QString(d).replace(u'.', u'/').replace(u'-', u'/').split(u'/');
    QList<int> n;
    for (const QString &part : parts) {
        bool ok = false;
        n << part.toInt(&ok);
        if (!ok || part.isEmpty() || part.size() > 4)
            return {};
    }
    if (n.size() == 2) {
        if (!QDate(2000, n[1], n[0]).isValid()) // 2000: a leap year, so 29/2 is allowed
            return {};
        return next(n[1], n[0]);
    }
    if (n.size() == 3) {
        const bool yearFirst = parts[0].size() == 4;
        int year = yearFirst ? n[0] : n[2];
        if (!yearFirst && parts[2].size() <= 2)
            year += 2000;
        const QDate day = yearFirst ? QDate(year, n[1], n[2]) : QDate(year, n[1], n[0]);
        if (day.isValid())
            return QDateTime(day, at);
    }
    return {};
}

bool TimerController::addDateTime(const QString &name, const QString &date, const QString &time, const QString &finishText)
{
    if (!m_db || name.trimmed().isEmpty())
        return false;
    const QDateTime now = QDateTime::fromMSecsSinceEpoch(m_now());
    const QDateTime target = parseDateTime(date, time, now);
    if (!target.isValid() || target <= now)
        return false;
    Timer timer{.name = name.trimmed(), .mode = TimerMode::CountdownToDateTime};
    timer.targetDateTime = target;
    timer.finishText = finishText.trimmed();
    if (!Repository<Timer>(*m_db).create(timer).ok())
        return false;
    load();
    emit statesChanged();
    return true;
}

bool TimerController::add(const QString &name, const QString &mode, const QString &value)
{
    if (!m_db || name.trimmed().isEmpty())
        return false;
    Timer timer{.name = name.trimmed()};
    if (mode == QLatin1String("countdown")) {
        bool ok = false;
        const double minutes = value.toDouble(&ok);
        if (!ok || minutes <= 0 || minutes > 24 * 60)
            return false;
        timer.mode = TimerMode::Countdown;
        timer.durationMs = qint64(minutes * 60000);
    } else if (mode == QLatin1String("countdownToTime")) {
        const QTime time = parseTimeOfDay(value);
        if (!time.isValid())
            return false;
        timer.mode = TimerMode::CountdownToTime;
        timer.targetTime = time;
    } else if (mode == QLatin1String("elapsed")) {
        timer.mode = TimerMode::Elapsed;
    } else {
        return false;
    }
    if (!Repository<Timer>(*m_db).create(timer).ok())
        return false;
    load();
    emit statesChanged();
    return true;
}

bool TimerController::addPreServiceCountdown(const QString &startTime, const QString &videoPath,
                                             const QString &posterPath, const QString &musicPath, bool show)
{
    const QTime time = parseTimeOfDay(startTime);
    if (!m_db || !time.isValid() || !m_op.songLibrary())
        return false;
    const QString hhmm = time.toString(QStringLiteral("HH:mm"));
    // Its timer: a countdown to that time (one per start time, reused).
    const QString timerName = tr("Service starts %1").arg(hhmm);
    bool haveTimer = false;
    if (auto timers = Repository<Timer>(*m_db).list(); timers.ok())
        for (const Timer &t : timers.value())
            haveTimer = haveTimer || t.name == timerName;
    if (!haveTimer && !add(timerName, QStringLiteral("countdownToTime"), hhmm))
        return false;
    auto library = m_op.songLibrary()->defaultLibraryId();
    if (!library.ok())
        return false;
    QJsonObject metadata{{"subtitle", tr("Countdown to %1").arg(hhmm)}};
    if (!videoPath.isEmpty()) {
        const QUrl poster(posterPath); // a file:// URL from the media list, or a path
        metadata.insert(QStringLiteral("background"),
                        QJsonObject{{"video", videoPath}, {"poster", poster.isLocalFile() ? poster.toLocalFile() : posterPath}});
    }
    if (!musicPath.isEmpty())
        metadata.insert(QStringLiteral("music"), musicPath);
    QString presentationId;
    const core::Status stored = m_db->inTransaction([&]() -> core::Status {
        auto p = Repository<Presentation>(*m_db).create({.libraryId = library.value(), .kind = PresentationKind::Slides,
                                                         .title = tr("Before the service"), .metadata = metadata});
        if (!p.ok())
            return p.error();
        presentationId = p.value().id;
        auto group = Repository<Group>(*m_db).create({.presentationId = presentationId, .label = tr("Countdown")});
        if (!group.ok())
            return group.error();
        auto slide = Repository<Slide>(*m_db).create({.groupId = group.value().id});
        if (!slide.ok())
            return slide.error();
        if (auto text = Repository<Element>(*m_db).create({.slideId = slide.value().id, .type = ElementType::Text,
                                                           .frame = QRectF(96, 96, 1728, 888),
                                                           .content = tr("The service starts in")});
            !text.ok())
            return text.error();
        if (auto timer = Repository<Element>(*m_db).create({.slideId = slide.value().id, .type = ElementType::Timer,
                                                            .zOrder = 1, .content = timerName});
            !timer.ok())
            return timer.error();
        auto arrangement = Repository<Arrangement>(*m_db).create(
            {.presentationId = presentationId, .name = "Default", .isDefault = true, .groupIds = {group.value().id}});
        return arrangement.ok() ? core::success() : core::Status(arrangement.error());
    });
    if (!stored.ok() || !m_op.addPresentationToPlan(presentationId))
        return false;
    // First in the plan, where a service starts.
    const int last = m_op.planCount() - 1;
    if (last > 0)
        m_op.moveItem(last, 0);
    m_op.selectItem(0);
    if (show)
        return m_op.goLive(0);
    return true;
}

bool TimerController::remove(int row)
{
    const QString id = idAt(row);
    if (!m_db || id.isEmpty() || !Repository<Timer>(*m_db).remove(id).ok())
        return false;
    // Off the screen too.
    for (Layer layer : {Layer::Messages, Layer::Slide}) {
        const Content &content = m_show.scene().layer(layer).content;
        if (content.kind == Content::Kind::Timer && content.timer.value("id").toString() == id)
            m_show.setContent(layer, Content::empty());
    }
    m_states.remove(id);
    if (m_shownId == id)
        m_shownId.clear();
    load();
    emit statesChanged();
    return true;
}

// A timer on screen (banner or countdown slide) changes there at once.
std::optional<QJsonObject> TimerController::stageTimer() const
{
    const QString &shown = m_shownId;
    const Timer *pick = nullptr;
    for (const Timer &t : m_timers)
        pick = !pick && t.id == shown ? &t : pick;
    for (const Timer &t : m_timers)
        pick = !pick && !alwaysCounting(t.mode) && m_states.value(t.id).running ? &t : pick;
    for (const Timer &t : m_timers)
        pick = !pick && t.mode == TimerMode::CountdownToTime ? &t : pick;
    for (const Timer &t : m_timers)
        pick = !pick && t.mode == TimerMode::CountdownToDateTime ? &t : pick;
    if (!pick)
        return std::nullopt;
    return QJsonObject{{"label", pick->name}, {"spec", specFor(pick->id)}};
}

void TimerController::updateOnScreen(const QString &id)
{
    for (Layer layer : {Layer::Messages, Layer::Slide}) {
        const Content &content = m_show.scene().layer(layer).content;
        if (content.kind == Content::Kind::Timer && content.timer.value("id").toString() == id)
            m_show.setContent(layer, Content::timerContent(specFor(id), content.text));
    }
    refresh();
    emit statesChanged();
}

// A countdown to a time of day moves to the next day 3 hours after its time:
// what shows it (banner, countdown slide, stage, corner prop) is sent again.
void TimerController::rollOver()
{
    QString targets;
    for (const Timer &t : m_timers)
        if (t.mode == TimerMode::CountdownToTime)
            targets += QString::number(specFor(t.id).value("endsAtMs").toInteger()) + u' ';
    const bool changed = !m_timeOfDayTargets.isNull() && targets != m_timeOfDayTargets;
    m_timeOfDayTargets = targets;
    if (!changed)
        return;
    for (const Timer &t : m_timers)
        if (t.mode == TimerMode::CountdownToTime)
            for (Layer layer : {Layer::Messages, Layer::Slide}) {
                const Content &content = m_show.scene().layer(layer).content;
                if (content.kind == Content::Kind::Timer && content.timer.value("id").toString() == t.id)
                    m_show.setContent(layer, Content::timerContent(specFor(t.id), content.text));
            }
    emit statesChanged();
}

void TimerController::refresh()
{
    const qint64 now = m_now();
    const QString &shown = m_shownId;
    QList<QVariantMap> rows;
    QString summary;
    for (const Timer &t : m_timers) {
        const QJsonObject spec = specFor(t.id);
        const bool running = !spec.contains("pausedMs");
        QString setting;
        if (t.mode == TimerMode::Countdown)
            setting = clockText(t.durationMs);
        else if (t.mode == TimerMode::CountdownToTime)
            setting = tr("to %1").arg(QLocale().toString(t.targetTime.value_or(QTime(0, 0)), QLocale::ShortFormat));
        else if (t.mode == TimerMode::CountdownToDateTime)
            setting = tr("to %1").arg(QLocale().toString(t.targetDateTime.value_or(QDateTime()).toLocalTime(),
                                                          QLocale::ShortFormat));
        else
            setting = tr("count up");
        const QString display = core::show::timerText(spec, now);
        rows << QVariantMap{{"name", t.name}, {"mode", modeName(t.mode)}, {"setting", setting},
                            {"display", display}, {"running", running}, {"shown", t.id == shown}};
        // The toolbar shows the first started timer (countdowns to a time
        // always count, so they show only if nothing else runs).
        if (summary.isEmpty() && running && !alwaysCounting(t.mode))
            summary = QStringLiteral("%1 %2").arg(t.name, display);
    }
    m_model.updateRows(rows);
    if (summary != m_summary) {
        m_summary = summary;
        emit changed();
    }
}

} // namespace lumen::app
