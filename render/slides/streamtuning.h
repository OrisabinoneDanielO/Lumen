#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace lumen::slides {

// Network cameras: asks the video player for low-latency streaming (less
// buffering, so the picture lags less) where Qt offers it (6.10 and newer);
// elsewhere it does nothing.
class StreamTuning : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;
    // `player` is a MediaPlayer; true if the low-latency mode was set.
    Q_INVOKABLE bool lowLatency(QObject *player) const;
};

} // namespace lumen::slides
