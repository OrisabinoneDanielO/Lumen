#include "streamtuning.h"

#include <QMediaPlayer>
#include <QtGlobal>

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
#include <QPlaybackOptions>
#endif

namespace lumen::slides {

bool StreamTuning::lowLatency(QObject *player) const
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    if (auto *media = qobject_cast<QMediaPlayer *>(player)) {
        QPlaybackOptions options = media->playbackOptions();
        options.setPlaybackIntent(QPlaybackOptions::PlaybackIntent::LowLatencyStreaming);
        media->setPlaybackOptions(options);
        return true;
    }
#else
    Q_UNUSED(player);
#endif
    return false;
}

} // namespace lumen::slides
