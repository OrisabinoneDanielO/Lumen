#include "propscontroller.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/showcontroller.h"

#include <QColor>
#include <QFileInfo>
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
    return kind == PropKind::Bug ? QStringLiteral("bug") : QStringLiteral("lowerThird");
}

QJsonObject PropsController::partFor(const Prop &prop) const
{
    QJsonObject part = prop.data;
    part.insert("id", prop.id);
    if (prop.kind == PropKind::Bug)
        part.insert("image", QUrl::fromLocalFile(prop.data.value("image").toString()).toString());
    return part;
}

void PropsController::refresh()
{
    const Content &layer = m_show.scene().layer(Layer::Props).content;
    QList<QVariantMap> rows;
    for (const Prop &p : m_props) {
        const bool shown = layer.kind == Content::Kind::Prop
                           && layer.prop.value(partName(p.kind)).toObject().value("id").toString() == p.id;
        const QString summary = p.kind == PropKind::Bug
                                    ? tr("Corner picture · %1").arg(QFileInfo(p.data.value("image").toString()).fileName())
                                    : p.data.value("line2").toString();
        rows << QVariantMap{{"name", p.name}, {"kind", partName(p.kind)}, {"summary", summary}, {"shown", shown},
                            {"textColour", p.data.value("textColour").toString()},
                            {"titleColour", p.data.value("titleColour").toString()},
                            {"boxColour", p.data.value("boxColour").toString()},
                            {"accentColour", p.data.value("accentColour").toString()}};
    }
    m_model.updateRows(rows);
}

bool PropsController::show(int row)
{
    if (row < 0 || row >= int(m_props.size()))
        return false;
    const Prop &prop = m_props[size_t(row)];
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

bool PropsController::addLowerThird(const QString &line1, const QString &line2)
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
                                                   .data = {{"line1", line1.trimmed()}, {"line2", line2.trimmed()}}});
    if (!created.ok())
        return false;
    load();
    return true;
}

bool PropsController::addBug(const QUrl &image, const QString &corner)
{
    const QString path = image.isLocalFile() ? image.toLocalFile() : image.toString();
    static const QStringList corners{"topLeft", "topRight", "bottomLeft", "bottomRight"};
    if (!m_db || !QFileInfo(path).isFile() || !corners.contains(corner))
        return false;
    QString stored = QFileInfo(path).absoluteFilePath();
    if (!m_pictureFolder.isEmpty() && QDir().mkpath(m_pictureFolder)) {
        const QString copy = QDir(m_pictureFolder).filePath(
            QStringLiteral("%1-%2").arg(QUuid::createUuid().toString(QUuid::Id128).left(8), QFileInfo(path).fileName()));
        if (QFile::copy(path, copy))
            stored = copy;
        else
            qWarning("Corner picture not copied to %s; the original is used", qPrintable(copy));
    }
    auto created = Repository<Prop>(*m_db).create({.name = QFileInfo(path).completeBaseName(),
                                                   .kind = PropKind::Bug,
                                                   .data = {{"image", stored},
                                                            {"corner", corner},
                                                            {"size", 0.12}}});
    if (!created.ok())
        return false;
    load();
    return true;
}

QStringList PropsController::colourKeys(PropKind kind)
{
    if (kind == PropKind::Bug)
        return {QStringLiteral("boxColour")};
    return {QStringLiteral("boxColour"), QStringLiteral("accentColour"), QStringLiteral("textColour"), QStringLiteral("titleColour")};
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
    if (!Repository<Prop>(*m_db).update(prop).ok())
        return false;
    const Content &layer = m_show.scene().layer(Layer::Props).content;
    const bool shown = layer.kind == Content::Kind::Prop
                       && layer.prop.value(partName(prop.kind)).toObject().value("id").toString() == prop.id;
    load();
    if (shown) { // up now: the output changes at once
        for (size_t i = 0; i < m_props.size(); ++i)
            if (m_props[i].id == prop.id)
                show(int(i));
    }
    return true;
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
