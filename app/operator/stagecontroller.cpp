#include "stagecontroller.h"

#include "operatorcontroller.h"
#include "timercontroller.h"

#include <algorithm>
#include <QJsonDocument>

namespace lumen::app {

namespace {

struct Place
{
    const char *id;
    int x, y, w, h;
};

struct Preset
{
    const char *key;
    std::vector<Place> places;
};

// Built-in placements, in per cent of the screen (x, y the top-left).
const std::vector<Preset> &presets()
{
    static const std::vector<Preset> all{
        {"speaker", {{"clock", 4, 4, 44, 26}, {"timer", 52, 4, 44, 26}, {"now", 4, 36, 92, 42}, {"message", 4, 82, 92, 14}}},
        {"band", {{"clock", 4, 3, 20, 10}, {"now", 4, 16, 60, 70}, {"next", 68, 16, 28, 40}, {"message", 4, 88, 92, 9}}},
        {"notes", {{"timer", 70, 3, 26, 14}, {"now", 4, 4, 62, 56}, {"notes", 4, 64, 92, 24}, {"message", 4, 90, 92, 8}}},
    };
    return all;
}

QString elementName(const QString &id)
{
    if (id == QLatin1String("now"))
        return QObject::tr("Current slide");
    if (id == QLatin1String("next"))
        return QObject::tr("Next slide");
    if (id == QLatin1String("clock"))
        return QObject::tr("Clock");
    if (id == QLatin1String("timer"))
        return QObject::tr("Timer");
    if (id == QLatin1String("notes"))
        return QObject::tr("Notes");
    if (id == QLatin1String("chords"))
        return QObject::tr("Chords");
    return QObject::tr("Message");
}

QJsonObject placed(const QString &id, bool on, int x, int y, int w, int h)
{
    w = std::clamp(w, 5, 100);
    h = std::clamp(h, 5, 100);
    x = std::clamp(x, 0, 100 - w);
    y = std::clamp(y, 0, 100 - h);
    return {{"id", id}, {"on", on}, {"x", x}, {"y", y}, {"w", w}, {"h", h}};
}

} // namespace

bool StageController::elementsShow(const QJsonArray &elements, const QString &id)
{
    for (const QJsonValue &e : elements)
        if (e.toObject().value("id").toString() == id)
            return true;
    return false;
}

QStringList StageController::elementIds()
{
    return {QStringLiteral("now"), QStringLiteral("next"), QStringLiteral("clock"), QStringLiteral("timer"),
            QStringLiteral("notes"), QStringLiteral("chords"), QStringLiteral("message")};
}

StageController::StageController(OperatorController &op, TimerController &timers, QObject *parent)
    : QObject(parent), m_op(op), m_timers(timers)
{
    retranslate();
    connect(&m_op, &OperatorController::stateChanged, this, &StageController::push);
    connect(&m_timers, &TimerController::statesChanged, this, &StageController::push);
}

void StageController::retranslate()
{
    rebuildRows();
    publishDraft();
}

void StageController::rebuildRows()
{
    const QString keep = layoutKey();
    // The first four are drawn by the renderer itself; the next are
    // placements of elements, and then the operator's own.
    QList<QVariantMap> rows{
        {{"name", tr("Default")}, {"key", "default"},
         {"description", tr("Now and next, arrangement, timer, clock and message")}, {"custom", false}},
        {{"name", tr("Lyrics")}, {"key", "lyrics"}, {"description", tr("Now and next, large, for singers")}, {"custom", false}},
        {{"name", tr("Clock")}, {"key", "clock"}, {"description", tr("Time and timer, large, for the speaker")}, {"custom", false}},
        {{"name", tr("Chords")}, {"key", "chords"}, {"description", tr("Now and next with chords, for the band")}, {"custom", false}},
        {{"name", tr("Speaker")}, {"key", "speaker"}, {"description", tr("Clock and timer large, with the slide and message")}, {"custom", false}},
        {{"name", tr("Band")}, {"key", "band"}, {"description", tr("The slide large, next beside it, a small clock")}, {"custom", false}},
        {{"name", tr("Notes")}, {"key", "notes"}, {"description", tr("The slide, your notes and the timer")}, {"custom", false}},
    };
    for (const QJsonValue &layout : m_custom) {
        const QString name = layout.toObject().value("name").toString();
        rows << QVariantMap{{"name", name}, {"key", "custom:" + name}, {"description", tr("Your own layout")}, {"custom", true}};
    }
    m_layouts.setRows(rows);
    if (keep.isEmpty())
        return;
    m_layout = 0; // a layout that is gone: back to Default
    for (int i = 0; i < rows.size(); ++i)
        if (rows.at(i).value("key").toString() == keep)
            m_layout = i;
}

QString StageController::layoutKey() const
{
    return m_layouts.get(m_layout).value("key").toString();
}

bool StageController::layoutIsCustom() const
{
    return m_layouts.get(m_layout).value("custom").toBool();
}

void StageController::setLayoutKey(const QString &key)
{
    for (int i = 0; i < m_layouts.rowCount(); ++i)
        if (m_layouts.get(i).value("key").toString() == key) {
            setLayout(i);
            return;
        }
}

// The elements of a placed layout (only the ones that are shown).
QJsonArray StageController::elementsOf(const QString &key) const
{
    QJsonArray out;
    const auto add = [&out](const QString &id, int x, int y, int w, int h) {
        const QJsonObject e = placed(id, true, x, y, w, h);
        out.append(QJsonObject{{"id", id}, {"x", e.value("x")}, {"y", e.value("y")}, {"w", e.value("w")}, {"h", e.value("h")}});
    };
    for (const Preset &preset : presets())
        if (key == QLatin1String(preset.key))
            for (const Place &p : preset.places)
                add(QString::fromLatin1(p.id), p.x, p.y, p.w, p.h);
    if (key.startsWith(QLatin1String("custom:")))
        for (const QJsonValue &layout : m_custom)
            if (layout.toObject().value("name").toString() == key.mid(7))
                for (const QJsonValue &e : layout.toObject().value("elements").toArray()) {
                    const QJsonObject o = e.toObject();
                    add(o.value("id").toString(), o.value("x").toInt(), o.value("y").toInt(), o.value("w").toInt(), o.value("h").toInt());
                }
    return out;
}

void StageController::startDraft()
{
    QString key = layoutKey();
    QJsonArray shown = elementsOf(key);
    if (shown.isEmpty()) // a layout the renderer draws itself: start from the Band
        shown = elementsOf(QStringLiteral("band"));
    m_draftElements = {};
    int row = 0;
    for (const QString &id : elementIds()) {
        QJsonObject e;
        for (const QJsonValue &v : shown)
            if (v.toObject().value("id").toString() == id)
                e = placed(id, true, v.toObject().value("x").toInt(), v.toObject().value("y").toInt(),
                           v.toObject().value("w").toInt(), v.toObject().value("h").toInt());
        if (e.isEmpty()) // not shown: a place to start from when it is turned on
            e = placed(id, false, 10 + 5 * row, 10 + 5 * row, 40, 30);
        m_draftElements.append(e);
        ++row;
    }
    publishDraft();
}

void StageController::publishDraft()
{
    QList<QVariantMap> rows;
    for (const QJsonValue &v : m_draftElements) {
        const QJsonObject e = v.toObject();
        rows << QVariantMap{{"elementId", e.value("id").toString()}, {"name", elementName(e.value("id").toString())},
                            {"on", e.value("on").toBool()}, {"px", e.value("x").toInt()}, {"py", e.value("y").toInt()},
                            {"pw", e.value("w").toInt()}, {"ph", e.value("h").toInt()}};
    }
    m_draft.updateRows(rows);
}

void StageController::setDraftShown(const QString &id, bool shown)
{
    for (int i = 0; i < m_draftElements.size(); ++i) {
        QJsonObject e = m_draftElements.at(i).toObject();
        if (e.value("id").toString() == id) {
            e.insert("on", shown);
            m_draftElements.replace(i, e);
        }
    }
    publishDraft();
}

void StageController::setDraftPlace(const QString &id, int x, int y, int w, int h)
{
    for (int i = 0; i < m_draftElements.size(); ++i) {
        const QJsonObject old = m_draftElements.at(i).toObject();
        if (old.value("id").toString() == id)
            m_draftElements.replace(i, placed(id, old.value("on").toBool(), x, y, w, h));
    }
    publishDraft();
}

bool StageController::saveDraft(const QString &rawName)
{
    const QString name = rawName.simplified();
    QJsonArray shown;
    for (const QJsonValue &v : m_draftElements)
        if (v.toObject().value("on").toBool())
            shown.append(v);
    if (name.isEmpty() || shown.isEmpty())
        return false;
    const QJsonObject layout{{"name", name}, {"elements", shown}};
    bool replaced = false;
    for (int i = 0; i < m_custom.size(); ++i)
        if (m_custom.at(i).toObject().value("name").toString() == name) {
            m_custom.replace(i, layout);
            replaced = true;
        }
    if (!replaced)
        m_custom.append(layout);
    m_layout = -1; // the rows are rebuilt; select the saved one below
    rebuildRows();
    m_layout = 0;
    setLayoutKey("custom:" + name);
    emit changed();
    push();
    emit customLayoutsChanged();
    return true;
}

bool StageController::deleteLayout(int index)
{
    const QVariantMap row = m_layouts.get(index);
    if (!row.value("custom").toBool())
        return false;
    const QString name = row.value("name").toString();
    for (int i = 0; i < m_custom.size(); ++i)
        if (m_custom.at(i).toObject().value("name").toString() == name) {
            m_custom.removeAt(i);
            break;
        }
    const bool wasSelected = index == m_layout;
    rebuildRows();
    if (wasSelected)
        m_layout = 0;
    emit changed();
    push();
    emit customLayoutsChanged();
    return true;
}

QByteArray StageController::customLayoutsJson() const
{
    return QJsonDocument(m_custom).toJson(QJsonDocument::Compact);
}

void StageController::setCustomLayoutsJson(const QByteArray &json)
{
    m_custom = {};
    for (const QJsonValue &v : QJsonDocument::fromJson(json).array()) {
        const QJsonObject o = v.toObject();
        QJsonArray elements;
        for (const QJsonValue &e : o.value("elements").toArray()) {
            const QJsonObject eo = e.toObject();
            if (elementIds().contains(eo.value("id").toString()))
                elements.append(placed(eo.value("id").toString(), true, eo.value("x").toInt(), eo.value("y").toInt(),
                                       eo.value("w").toInt(), eo.value("h").toInt()));
        }
        if (!o.value("name").toString().isEmpty() && !elements.isEmpty())
            m_custom.append(QJsonObject{{"name", o.value("name").toString()}, {"elements", elements}});
    }
    rebuildRows();
    emit changed();
    push();
}

void StageController::setLayout(int index)
{
    if (index < 0 || index >= m_layouts.rowCount() || index == m_layout)
        return;
    m_layout = index;
    emit changed();
    push();
}

void StageController::setShowProps(bool on)
{
    if (on == m_showProps)
        return;
    m_showProps = on;
    emit changed();
    push();
}

void StageController::setShowChords(bool on)
{
    if (on == m_showChords)
        return;
    m_showChords = on;
    emit changed();
    push();
}

void StageController::setShowBugs(bool on)
{
    if (on == m_showBugs)
        return;
    m_showBugs = on;
    emit changed();
    push();
}

bool StageController::showMessage(const QString &text)
{
    const QString line = text.simplified();
    if (line.isEmpty())
        return false;
    m_message = line;
    emit changed();
    push();
    return true;
}

void StageController::clearMessage()
{
    m_message.clear();
    emit changed();
    push();
}

void StageController::setSender(std::function<void(const QJsonObject &)> sender)
{
    m_sender = std::move(sender);
    m_sent = {};
    push();
}

void StageController::setConnected(bool connected)
{
    if (connected == m_connected)
        return;
    m_connected = connected;
    if (connected)
        m_sent = {}; // a new stage renderer gets the whole state
    emit changed();
    push();
}

QJsonObject StageController::state() const
{
    QJsonObject state = m_op.stageState();
    if (!m_showProps)
        state.remove("propCountdown");
    if (!m_showBugs)
        state.remove("propBug");
    const QString key = layoutKey();
    const QJsonArray elements = elementsOf(key);
    if (elements.isEmpty()) {
        state.insert("layout", key);
    } else {
        // Placed by the operator: the renderer draws only these elements.
        state.insert("layout", QStringLiteral("custom"));
        state.insert("elements", elements);
    }
    // Chords above the words on Now and Next: by the option, and always in
    // the Band layout. The audience's outputs never get them.
    const bool chordsOn = m_showChords || key == QLatin1String("band");
    state.insert("chordsOn", chordsOn);
    if (!chordsOn && !elementsShow(elements, QStringLiteral("chords"))) {
        state.remove("nowChordLines");
        state.remove("nextChordLines");
    }
    if (!m_message.isEmpty())
        state.insert("message", m_message);
    if (const auto timer = m_timers.stageTimer())
        state.insert("timer", *timer);
    return state;
}

// Sends the state when it differs from what the stage shows.
void StageController::push()
{
    if (!m_sender || !m_connected)
        return;
    const QJsonObject now = state();
    if (now == m_sent)
        return;
    m_sent = now;
    m_sender(now);
}

} // namespace lumen::app
