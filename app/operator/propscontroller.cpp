#include "propscontroller.h"

#include "timercontroller.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/showcontroller.h"

#include <QColor>
#include <QFileInfo>
#include <QHash>
#include <QUuid>
#include <QFile>
#include <QDir>
#include <QUrl>

namespace lumen::app {

using namespace core::data;
using core::show::Content;
using core::show::Layer;

PropsController::PropsController(core::show::ShowController &show, QObject *parent) : QObject(parent), m_show(show)
{
    // Clear Props, Clear All or any other change of the layer shows here.
    connect(&m_show, &core::show::ShowController::sceneChanged, this, &PropsController::refresh);
}

void PropsController::attach(Database &db)
{
    m_db = &db;
    load();
}

void PropsController::load()
{
    m_props.clear();
    if (m_db) {
        if (auto all = Repository<Prop>(*m_db).list(); all.ok())
            m_props = all.value();
    }
    refresh();
}

QString PropsController::partName(PropKind kind)
{
    switch (kind) {
    case PropKind::Bug: return QStringLiteral("bug");
    case PropKind::Countdown: return QStringLiteral("countdown");
    case PropKind::Centre: return QStringLiteral("centre");
    case PropKind::LowerThird: break;
    }
    return QStringLiteral("lowerThird");
}

QJsonObject PropsController::partFor(const Prop &prop) const
{
    QJsonObject part = prop.data;
    part.insert("id", prop.id);
    if (prop.kind == PropKind::Bug)
        part.insert("image", QUrl::fromLocalFile(prop.data.value("image").toString()).toString());
    if (prop.kind == PropKind::LowerThird && !prop.data.value("logo").toString().isEmpty())
        part.insert("logo", QUrl::fromLocalFile(prop.data.value("logo").toString()).toString());
    if (prop.kind == PropKind::Countdown) {
        const QString image = prop.data.value("image").toString();
        part.insert("image", image.isEmpty() ? QString() : QUrl::fromLocalFile(image).toString());
        // The timer as wall-clock times: the output counts it on its own.
        part.remove("timerId");
        part.insert("timer", m_timers ? m_timers->specFor(prop.data.value("timerId").toString()) : QJsonObject());
    }
    return part;
}

void PropsController::setTimers(TimerController *timers)
{
    if (m_timers)
        disconnect(m_timers, nullptr, this, nullptr);
    m_timers = timers;
    if (m_timers)
        connect(m_timers, &TimerController::statesChanged, this, &PropsController::timersChanged);
    emit timerChoicesChanged();
    refresh();
}

QVariantList PropsController::timerChoices() const
{
    QVariantList choices;
    if (m_timers) {
        static const QHash<TimerMode, QString> modes{{TimerMode::Countdown, "countdown"},
                                                     {TimerMode::CountdownToTime, "countdownToTime"},
                                                     {TimerMode::Elapsed, "elapsed"},
                                                     {TimerMode::CountdownToDateTime, "countdownToDateTime"}};
        for (const Timer &t : m_timers->timerList())
            choices << QVariantMap{{"id", t.id}, {"name", t.name}, {"mode", modes.value(t.mode)}};
    }
    return choices;
}

QString PropsController::timerName(const QString &id) const
{
    if (m_timers) {
        for (const Timer &t : m_timers->timerList())
            if (t.id == id)
                return t.name;
    }
    return {};
}

// A countdown that is up follows its timer: started, paused or reset there,
// it changes on the output at once; its timer removed, it comes down.
void PropsController::timersChanged()
{
    emit timerChoicesChanged();
    const Content &layer = m_show.scene().layer(Layer::Props).content;
    if (layer.kind == Content::Kind::Prop && layer.prop.contains("countdown")) {
        const QString id = layer.prop.value("countdown").toObject().value("id").toString();
        for (size_t i = 0; i < m_props.size(); ++i) {
            if (m_props[i].id != id)
                continue;
            if (timerName(m_props[i].data.value("timerId").toString()).isEmpty())
                hide(int(i));
            else if (partFor(m_props[i]) != layer.prop.value("countdown").toObject())
                show(int(i));
        }
    }
    refresh();
}

namespace {
// A prop's size as S, M or L. A corner picture added before it had sizes
// keeps a share of the screen's height (0.12): the nearest of the three.
QString sizeOf(const Prop &p)
{
    const QJsonValue size = p.data.value("size");
    if (size.isDouble()) {
        const double share = size.toDouble();
        return share < 0.10 ? QStringLiteral("s") : share < 0.15 ? QStringLiteral("m") : QStringLiteral("l");
    }
    return size.toString(QStringLiteral("m"));
}
} // namespace

void PropsController::refresh()
{
    const Content &layer = m_show.scene().layer(Layer::Props).content;
    QList<QVariantMap> rows;
    for (const Prop &p : m_props) {
        const bool shown = layer.kind == Content::Kind::Prop
                           && layer.prop.value(partName(p.kind)).toObject().value("id").toString() == p.id;
        QString summary = p.data.value("line2").toString();
        if (p.kind == PropKind::Bug)
            summary = tr("Corner picture · %1").arg(QFileInfo(p.data.value("image").toString()).fileName());
        else if (p.kind == PropKind::Countdown) {
            const QString timer = timerName(p.data.value("timerId").toString());
            summary = timer.isEmpty() ? tr("Corner countdown · no timer") : tr("Corner countdown · %1").arg(timer);
        } else if (p.kind == PropKind::Centre) {
            summary = p.data.value("text").toString().simplified();
        }
        rows << QVariantMap{{"name", p.name}, {"kind", partName(p.kind)}, {"summary", summary}, {"shown", shown},
                            {"textColour", p.data.value("textColour").toString()},
                            {"titleColour", p.data.value("titleColour").toString()},
                            {"boxColour", p.data.value("boxColour").toString()},
                            {"accentColour", p.data.value("accentColour").toString()},
                            // How much of the box shows: 100 solid, down to 25
                            // (a picture or video behind shows through).
                            {"boxOpacity", p.data.value("boxOpacity").toInt(100)},
                            // S, M or L (every kind; a corner picture added
                            // before sizes keeps a share of the height).
                            {"size", sizeOf(p)},
                            {"side", p.data.value("side").toString(QStringLiteral("left"))},
                            {"logo", QFileInfo(p.data.value("logo").toString()).fileName()},
                            {"timerId", p.data.value("timerId").toString()},
                            // The words, to edit them; where it sits; its picture's file name.
                            {"line1", p.data.value("line1").toString()},
                            {"line2", p.data.value("line2").toString()},
                            {"heading", p.data.value("heading").toString()},
                            {"text", p.data.value("text").toString()},
                            {"corner", p.data.value("corner").toString(QStringLiteral("topRight"))},
                            {"place", p.data.value("place").toString(QStringLiteral("bottom"))},
                            {"picture", QFileInfo(p.data.value("image").toString()).fileName()},
                            // Which prop (the list is in name order: renaming one can move it).
                            {"propId", p.id}};
    }
    m_model.updateRows(rows);
}

bool PropsController::show(int row)
{
    if (row < 0 || row >= int(m_props.size()))
        return false;
    const Prop &prop = m_props[size_t(row)];
    // A corner countdown whose timer was removed has no time to show: say
    // how to give it one rather than put up a heading alone.
    if (prop.kind == PropKind::Countdown && timerName(prop.data.value("timerId").toString()).isEmpty()) {
        m_message = tr("This countdown's timer was removed: choose one under Edit → Timer");
        emit messageChanged();
        return false;
    }
    const Content &layer = m_show.scene().layer(Layer::Props).content;
    // The other part (a bug under a new lower third, say) stays up.
    QJsonObject composed = layer.kind == Content::Kind::Prop ? layer.prop : QJsonObject();
    composed.insert(partName(prop.kind), partFor(prop));
    m_show.setContent(Layer::Props, Content::propContent(composed));
    return true;
}

bool PropsController::hide(int row)
{
    if (row < 0 || row >= int(m_props.size()))
        return false;
    const Prop &prop = m_props[size_t(row)];
    const Content &layer = m_show.scene().layer(Layer::Props).content;
    if (layer.kind != Content::Kind::Prop
        || layer.prop.value(partName(prop.kind)).toObject().value("id").toString() != prop.id)
        return false;
    QJsonObject composed = layer.prop;
    composed.remove(partName(prop.kind));
    m_show.setContent(Layer::Props, composed.isEmpty() ? Content::empty() : Content::propContent(composed));
    return true;
}

bool PropsController::toggle(int row)
{
    return m_model.get(row).value("shown").toBool() ? hide(row) : show(row);
}

bool PropsController::addLowerThird(const QString &line1, const QString &line2, const QString &size,
                                    const QString &side, const QUrl &logo)
{
    if (!m_db || line1.trimmed().isEmpty()) {
        m_message = tr("Type a name for the lower third");
        emit messageChanged();
        return false;
    }
    m_message.clear();
    emit messageChanged();
    auto created = Repository<Prop>(*m_db).create({.name = line1.trimmed(),
                                                   .kind = PropKind::LowerThird,
                                                   .data = lowerThirdData(line1, line2, size, side, logo)});
    if (!created.ok())
        return false;
    load();
    return true;
}

// A lower third's data: its two lines, and (when chosen) its size, its side
// (left or right) and a logo beside the words (a copy, kept with the props).
QJsonObject PropsController::lowerThirdData(const QString &line1, const QString &line2, const QString &size,
                                            const QString &side, const QUrl &logo) const
{
    QJsonObject data{{"line1", line1.trimmed()}, {"line2", line2.trimmed()}};
    if (size == QLatin1String("s") || size == QLatin1String("l"))
        data.insert("size", size);
    if (side == QLatin1String("right"))
        data.insert("side", side);
    const QString path = logo.isLocalFile() ? logo.toLocalFile() : logo.toString();
    if (!path.isEmpty() && QFileInfo(path).isFile())
        data.insert("logo", copyPicture(path));
    return data;
}

bool PropsController::setCountdownTimer(int row, const QString &timerId)
{
    if (!m_db || row < 0 || row >= int(m_props.size()) || timerName(timerId).isEmpty())
        return false;
    Prop prop = m_props[size_t(row)];
    if (prop.kind != PropKind::Countdown)
        return false;
    prop.data.insert(QStringLiteral("timerId"), timerId);
    m_message.clear();
    emit messageChanged();
    return store(prop);
}

bool PropsController::setSide(int row, const QString &side)
{
    if (!m_db || row < 0 || row >= int(m_props.size()) || (side != QLatin1String("left") && side != QLatin1String("right")))
        return false;
    Prop prop = m_props[size_t(row)];
    if (prop.kind != PropKind::LowerThird)
        return false;
    if (side == QLatin1String("left"))
        prop.data.remove(QStringLiteral("side"));
    else
        prop.data.insert(QStringLiteral("side"), side);
    return store(prop);
}

bool PropsController::setLogo(int row, const QUrl &logo)
{
    if (!m_db || row < 0 || row >= int(m_props.size()))
        return false;
    Prop prop = m_props[size_t(row)];
    if (prop.kind != PropKind::LowerThird)
        return false;
    const QString path = logo.isLocalFile() ? logo.toLocalFile() : logo.toString();
    if (path.isEmpty())
        prop.data.remove(QStringLiteral("logo")); // no logo
    else if (QFileInfo(path).isFile())
        prop.data.insert(QStringLiteral("logo"), copyPicture(path));
    else
        return false;
    return store(prop);
}

QString PropsController::copyPicture(const QString &path) const
{
    QString stored = QFileInfo(path).absoluteFilePath();
    if (!m_pictureFolder.isEmpty() && QDir().mkpath(m_pictureFolder)) {
        const QString copy = QDir(m_pictureFolder).filePath(
            QStringLiteral("%1-%2").arg(QUuid::createUuid().toString(QUuid::Id128).left(8), QFileInfo(path).fileName()));
        if (QFile::copy(path, copy))
            stored = copy;
        else
            qWarning("Corner picture not copied to %s; the original is used", qPrintable(copy));
    }
    return stored;
}

bool PropsController::addBug(const QUrl &image, const QString &corner, const QString &size)
{
    const QString path = image.isLocalFile() ? image.toLocalFile() : image.toString();
    static const QStringList corners{"topLeft", "topRight", "bottomLeft", "bottomRight"};
    static const QStringList sizes{"s", "m", "l"};
    if (!m_db || !corners.contains(corner) || !sizes.contains(size))
        return false;
    if (path.isEmpty())
        return fail(tr("Choose a picture for the corner"));
    if (!QFileInfo(path).isFile())
        return fail(tr("The picture could not be found"));
    m_message.clear();
    emit messageChanged();
    const QString stored = copyPicture(path);
    auto created = Repository<Prop>(*m_db).create({.name = QFileInfo(path).completeBaseName(),
                                                   .kind = PropKind::Bug,
                                                   .data = {{"image", stored},
                                                            {"corner", corner},
                                                            {"size", size}}});
    if (!created.ok())
        return false;
    load();
    return true;
}

bool PropsController::addCountdown(const QString &heading, const QString &picture, const QString &timerId,
                                   const QString &corner, const QString &size)
{
    static const QStringList corners{"topLeft", "topRight", "bottomLeft", "bottomRight"};
    static const QStringList sizes{"s", "m", "l"};
    const QString timer = timerName(timerId);
    if (!m_db || !corners.contains(corner) || !sizes.contains(size))
        return false;
    if (timer.isEmpty())
        return fail(tr("Choose the timer the countdown shows"));
    // A picture is optional: from the media library (a file:// URL) or a file.
    const QString path = localPath(picture);
    if (!path.isEmpty() && !QFileInfo(path).isFile())
        return fail(tr("The picture could not be found"));
    m_message.clear();
    emit messageChanged();
    const QString title = heading.trimmed();
    auto created = Repository<Prop>(*m_db).create({.name = title.isEmpty() ? timer : title,
                                                   .kind = PropKind::Countdown,
                                                   .data = {{"heading", title},
                                                            {"image", path.isEmpty() ? QString() : copyPicture(path)},
                                                            {"timerId", timerId},
                                                            {"corner", corner},
                                                            {"size", size}}});
    if (!created.ok())
        return false;
    load();
    return true;
}

bool PropsController::addCentre(const QString &heading, const QString &text, const QString &place, const QString &size)
{
    static const QStringList places{"top", "middle", "bottom"};
    static const QStringList sizes{"s", "m", "l"};
    if (!m_db || !places.contains(place) || !sizes.contains(size))
        return false;
    const QString title = heading.trimmed();
    // Line breaks typed in the text are kept; spaces around it are not.
    const QString body = text.trimmed();
    if (title.isEmpty() && body.isEmpty()) {
        m_message = tr("Type a topic or some text for the centre text");
        emit messageChanged();
        return false;
    }
    m_message.clear();
    emit messageChanged();
    auto created = Repository<Prop>(*m_db).create({.name = title.isEmpty() ? body.section(u'\n', 0, 0).left(60) : title,
                                                   .kind = PropKind::Centre,
                                                   .data = {{"heading", title},
                                                            {"text", body},
                                                            {"place", place},
                                                            {"size", size}}});
    if (!created.ok())
        return false;
    load();
    return true;
}

QStringList PropsController::colourKeys(PropKind kind)
{
    if (kind == PropKind::Bug)
        return {QStringLiteral("boxColour")};
    if (kind == PropKind::Countdown)
        return {QStringLiteral("boxColour"), QStringLiteral("titleColour"), QStringLiteral("textColour")};
    return {QStringLiteral("boxColour"), QStringLiteral("accentColour"), QStringLiteral("textColour"), QStringLiteral("titleColour")};
}

bool PropsController::setSize(int row, const QString &size)
{
    if (!m_db || row < 0 || row >= int(m_props.size())
        || (size != QLatin1String("s") && size != QLatin1String("m") && size != QLatin1String("l")))
        return false;
    Prop prop = m_props[size_t(row)];
    prop.data.insert(QStringLiteral("size"), size); // a corner picture's old number goes
    return store(prop);
}

bool PropsController::fail(const QString &why)
{
    m_message = why;
    emit messageChanged();
    return false;
}

QString PropsController::localPath(const QString &pathOrUrl)
{
    return pathOrUrl.startsWith(QLatin1String("file:")) ? QUrl(pathOrUrl).toLocalFile() : pathOrUrl.trimmed();
}

QUrl PropsController::fileUrl(const QString &pathOrUrl) const
{
    const QString path = localPath(pathOrUrl);
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

bool PropsController::setText(int row, const QString &key, const QString &value)
{
    if (!m_db || row < 0 || row >= int(m_props.size()))
        return false;
    Prop prop = m_props[size_t(row)];
    const QStringList keys = prop.kind == PropKind::LowerThird ? QStringList{"line1", "line2"}
                             : prop.kind == PropKind::Centre   ? QStringList{"heading", "text"}
                             : prop.kind == PropKind::Countdown ? QStringList{"heading"}
                                                                : QStringList();
    if (!keys.contains(key))
        return false;
    // Line breaks typed in a centre text are kept; spaces around the words are not.
    const QString words = value.trimmed();
    if (prop.data.value(key).toString() == words)
        return true; // nothing changed
    prop.data.insert(key, words);
    if (prop.kind == PropKind::LowerThird) {
        if (prop.data.value("line1").toString().isEmpty())
            return fail(tr("Type a name for the lower third"));
        prop.name = prop.data.value("line1").toString();
    } else if (prop.kind == PropKind::Centre) {
        const QString title = prop.data.value("heading").toString();
        const QString body = prop.data.value("text").toString();
        if (title.isEmpty() && body.isEmpty())
            return fail(tr("Type a topic or some text for the centre text"));
        prop.name = title.isEmpty() ? body.section(u'\n', 0, 0).left(60) : title;
    } else {
        // A countdown without a heading is named after its timer.
        const QString timer = timerName(prop.data.value("timerId").toString());
        prop.name = !words.isEmpty() ? words : !timer.isEmpty() ? timer : prop.name;
    }
    m_message.clear();
    emit messageChanged();
    return store(prop);
}

bool PropsController::setCorner(int row, const QString &corner)
{
    static const QStringList corners{"topLeft", "topRight", "bottomLeft", "bottomRight"};
    if (!m_db || row < 0 || row >= int(m_props.size()) || !corners.contains(corner))
        return false;
    Prop prop = m_props[size_t(row)];
    if (prop.kind != PropKind::Bug && prop.kind != PropKind::Countdown)
        return false;
    prop.data.insert(QStringLiteral("corner"), corner);
    return store(prop);
}

bool PropsController::setPlace(int row, const QString &place)
{
    static const QStringList places{"top", "middle", "bottom"};
    if (!m_db || row < 0 || row >= int(m_props.size()) || !places.contains(place))
        return false;
    Prop prop = m_props[size_t(row)];
    if (prop.kind != PropKind::Centre)
        return false;
    prop.data.insert(QStringLiteral("place"), place);
    return store(prop);
}

bool PropsController::setPicture(int row, const QString &picture)
{
    if (!m_db || row < 0 || row >= int(m_props.size()))
        return false;
    Prop prop = m_props[size_t(row)];
    if (prop.kind != PropKind::Bug && prop.kind != PropKind::Countdown)
        return false;
    const QString path = localPath(picture);
    if (path.isEmpty()) {
        if (prop.kind == PropKind::Bug)
            return false; // a corner picture is its picture
        prop.data.insert(QStringLiteral("image"), QString());
    } else if (!QFileInfo(path).isFile()) {
        return fail(tr("The picture could not be found"));
    } else {
        prop.data.insert(QStringLiteral("image"), copyPicture(path));
        if (prop.kind == PropKind::Bug)
            prop.name = QFileInfo(path).completeBaseName();
    }
    m_message.clear();
    emit messageChanged();
    return store(prop);
}


bool PropsController::setBoxOpacity(int row, int percent)
{
    if (!m_db || row < 0 || row >= int(m_props.size()) || percent < 25 || percent > 100)
        return false;
    Prop prop = m_props[size_t(row)];
    if (percent == 100)
        prop.data.remove(QStringLiteral("boxOpacity"));
    else
        prop.data.insert(QStringLiteral("boxOpacity"), percent);
    return store(prop);
}

// Saves a prop's data; if it is up, the output changes at once.
bool PropsController::store(const Prop &prop)
{
    if (!Repository<Prop>(*m_db).update(prop).ok())
        return false;
    const Content &layer = m_show.scene().layer(Layer::Props).content;
    const bool shown = layer.kind == Content::Kind::Prop
                       && layer.prop.value(partName(prop.kind)).toObject().value("id").toString() == prop.id;
    load();
    if (shown) {
        for (size_t i = 0; i < m_props.size(); ++i)
            if (m_props[i].id == prop.id)
                show(int(i));
    }
    return true;
}

bool PropsController::setColour(int row, const QString &key, const QString &colour)
{
    if (!m_db || row < 0 || row >= int(m_props.size()))
        return false;
    Prop prop = m_props[size_t(row)];
    if (!colourKeys(prop.kind).contains(key))
        return false;
    const QString value = colour.trimmed();
    if (value.isEmpty()) {
        prop.data.remove(key);
    } else {
        const QColor parsed = QColor::fromString(value);
        if (!parsed.isValid())
            return false;
        prop.data.insert(key, parsed.alpha() == 255 ? parsed.name(QColor::HexRgb).toUpper()
                                                    : parsed.name(QColor::HexArgb).toUpper());
    }
    return store(prop);
}

bool PropsController::remove(int row)
{
    if (!m_db || row < 0 || row >= int(m_props.size()))
        return false;
    hide(row); // off the screen first
    if (!Repository<Prop>(*m_db).remove(m_props[size_t(row)].id).ok())
        return false;
    load();
    return true;
}

} // namespace lumen::app
