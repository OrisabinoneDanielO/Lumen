#include "slidelayout.h"

#include "lumen/core/show/emphasis.h"
#include "lumen/core/show/layouts.h"

#include <QJsonArray>

#include <cmath>

namespace lumen::slides {

QVariantMap SlideLayout::reflow(const QVariantList &elements, double width, double height) const
{
    using namespace lumen::core::show;
    if (elements.isEmpty() || width <= 0 || height <= 0)
        return {};
    // 16:9 (within 1%): drawn as laid out.
    const double aspect = width / height;
    const double reference = referenceSize.width() / referenceSize.height();
    if (std::abs(aspect / reference - 1.0) < 0.01)
        return {};
    const QSizeF canvas = canvasFor(QSizeF(width, height));
    const auto laidOut = reflowComposed(QJsonArray::fromVariantList(elements), canvas);
    if (!laidOut)
        return {};
    return {{QStringLiteral("canvas"), QVariantList{canvas.width(), canvas.height()}},
            {QStringLiteral("elements"), laidOut->toVariantList()}};
}

QString SlideLayout::emphasised(const QString &text, const QVariantList &spans, bool colours) const
{
    return lumen::core::show::emphasisMarkup(text, QJsonArray::fromVariantList(spans), colours);
}

} // namespace lumen::slides
