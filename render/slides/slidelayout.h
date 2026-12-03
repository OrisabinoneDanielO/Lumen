#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace lumen::slides {

// Text slides laid out again for the shape of the screen they are shown on
// (side by side scripture, songs in two languages; see
// lumen/core/show/layouts.h), so a 5:4 or 4:3 output uses all of its area.
class SlideLayout : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;
    // {"canvas": [w, h], "elements": [...]} for an output of width x height
    // if the elements say how they were made and the output is not 16:9;
    // otherwise an empty map (draw them as they are).
    Q_INVOKABLE QVariantMap reflow(const QVariantList &elements, double width, double height) const;
    // A slide's words with their emphasis (spans) as escaped styled text
    // (lumen/core/show/emphasis.h); without colours for a shadow.
    Q_INVOKABLE QString emphasised(const QString &text, const QVariantList &spans, bool colours = true) const;
};

} // namespace lumen::slides
