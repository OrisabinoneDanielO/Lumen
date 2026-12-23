#include "audioplayer.h"

#include "lumen/core/data/audioplaylists.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QFileInfo>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QSettings>

#include <algorithm>
#include <numeric>

namespace lumen::app {

using namespace core::data;

// ---- PlayOrder ----------------------------------------------------------

void PlayOrder::build(int first)
{
    m_order.resize(size_t(std::max(m_count, 0)));
    std::iota(m_order.begin(), m_order.end(), 0);
    if (m_shuffle) {
        std::shuffle(m_order.begin(), m_order.end(), m_random);
        if (first >= 0 && first < m_count) {
            auto it = std::find(m_order.begin(), m_order.end(), first);
            std::iter_swap(m_order.begin(), it);
        }
        m_pos = m_count > 0 ? 0 : -1;
    } else {
        m_pos = (first >= 0 && first < m_count) ? first : (m_count > 0 ? 0 : -1);
    }
}

void PlayOrder::setCount(int count)
{
    m_count = std::max(count, 0);
    m_pos = -1;
    build(-1);
    m_pos = -1; // nothing is playing until start()
}

void PlayOrder::setShuffle(bool on)
{
    if (on == m_shuffle)
        return;
    const int now = current();
    m_shuffle = on;
    build(now);
    if (now < 0)
        m_pos = -1;
}

int PlayOrder::current() const
{
    return m_pos >= 0 && m_pos < int(m_order.size()) ? m_order[size_t(m_pos)] : -1;
}

int PlayOrder::start(int index)
{
    if (index < 0 || index >= m_count)
        return -1;
    build(index);
    return current();
}

int PlayOrder::next()
{
    if (m_count == 0)
        return -1;
    if (m_pos < 0) {
        build(-1);
        return current();
    }
    if (m_pos + 1 < m_count) {
        ++m_pos;
        return current();
    }
    if (m_repeat == Repeat::All) {
        const int last = current();
        build(-1);
        if (m_shuffle && m_count > 1 && m_order.front() == last)
            std::swap(m_order[0], m_order[1]);
        return current();
    }
    m_pos = -1;
    return -1;
}

int PlayOrder::previous()
{
    if (m_pos < 0)
        return -1;
    if (m_pos > 0)
        --m_pos;
    else if (m_repeat == Repeat::All && m_count > 1)
        m_pos = m_count - 1;
    return current();
}

int PlayOrder::ended()
{
    return m_repeat == Repeat::One && current() >= 0 ? current() : next();
}

// ---- Fade ---------------------------------------------------------------

void Fade::start(int durationMs)
{
    m_active = true;
    m_finished = false;
    m_duration = std::max(durationMs, 0);
    m_elapsed = 0;
    m_factor = 1.0;
    if (m_duration == 0) {
        m_active = false;
        m_finished = true;
        m_factor = 0.0;
    }
}

double Fade::advance(int ms)
{
    if (!m_active)
        return m_factor;
    m_elapsed += std::max(ms, 0);
    if (m_elapsed >= m_duration) {
        m_active = false;
        m_finished = true;
        m_factor = 0.0;
    } else {
        m_factor = 1.0 - double(m_elapsed) / double(m_duration);
    }
    return m_factor;
}

// ---- AudioPlayer --------------------------------------------------------

namespace {

bool isAudioFile(const QString &path)
{
    static const QStringList known{"mp3", "wav", "flac", "ogg", "oga", "opus", "m4a", "aac", "wma", "aif", "aiff", "mka"};
    return known.contains(QFileInfo(path).suffix().toLower());
}

} // namespace

AudioPlayer::AudioPlayer(bool useAudio, QObject *parent) : QObject(parent), m_useAudio(useAudio)
{
    QSettings settings;
    m_enabled = settings.value(QStringLiteral("audio/enabled"), false).toBool();
    m_volume = std::clamp(settings.value(QStringLiteral("audio/volume"), 0.8).toDouble(), 0.0, 1.0);
    m_fadeSeconds = std::clamp(settings.value(QStringLiteral("audio/fadeSeconds"), 3).toInt(), 0, 30);
    m_order.setShuffle(settings.value(QStringLiteral("audio/shuffle"), false).toBool());
    setRepeat(settings.value(QStringLiteral("audio/repeat"), QStringLiteral("off")).toString());
    m_fadeTimer.setInterval(50);
    connect(&m_fadeTimer, &QTimer::timeout, this, [this] { advanceFade(int(m_fadeClock.restart())); });
    refreshDevices();
}

AudioPlayer::~AudioPlayer()
{
    if (m_player)
        m_player->stop();
}

void AudioPlayer::attach(Database &db)
{
    m_db = &db;
    loadPlaylists();
    const QString saved = QSettings().value(QStringLiteral("audio/playlist")).toString();
    auto all = AudioPlaylists(db).list();
    if (all.ok() && !all.value().empty()) {
        const auto found = std::find_if(all.value().begin(), all.value().end(), [&](const auto &p) { return p.id == saved; });
        loadPlaylist(found != all.value().end() ? saved : all.value().front().id);
    }
    const QByteArray device = QSettings().value(QStringLiteral("audio/device")).toByteArray();
    const auto it = std::find(m_deviceIds.begin(), m_deviceIds.end(), device);
    if (!device.isEmpty() && it != m_deviceIds.end())
        chooseDevice(int(it - m_deviceIds.begin()));
}

void AudioPlayer::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    QSettings().setValue(QStringLiteral("audio/enabled"), on);
    if (!on)
        pause();
    emit enabledChanged();
}

QString AudioPlayer::title() const
{
    const int now = m_order.current();
    return now >= 0 && now < int(m_playlist.tracks.size()) ? m_playlist.tracks[size_t(now)].title : QString();
}

void AudioPlayer::setVolume(double volume)
{
    volume = std::clamp(volume, 0.0, 1.0);
    if (qFuzzyCompare(volume + 1, m_volume + 1))
        return;
    m_volume = volume;
    QSettings().setValue(QStringLiteral("audio/volume"), volume);
    applyVolume();
    emit volumeChanged();
}

void AudioPlayer::setShuffle(bool on)
{
    if (on == m_order.shuffle())
        return;
    m_order.setShuffle(on);
    QSettings().setValue(QStringLiteral("audio/shuffle"), on);
    emit modeChanged();
}

QString AudioPlayer::repeat() const
{
    switch (m_order.repeat()) {
    case PlayOrder::Repeat::All: return QStringLiteral("all");
    case PlayOrder::Repeat::One: return QStringLiteral("one");
    default: return QStringLiteral("off");
    }
}

void AudioPlayer::setRepeat(const QString &repeat)
{
    const auto mode = repeat == QLatin1String("all") ? PlayOrder::Repeat::All
                    : repeat == QLatin1String("one") ? PlayOrder::Repeat::One
                                                     : PlayOrder::Repeat::Off;
    if (mode == m_order.repeat())
        return;
    m_order.setRepeat(mode);
    QSettings().setValue(QStringLiteral("audio/repeat"), this->repeat());
    emit modeChanged();
}

void AudioPlayer::setFadeSeconds(int seconds)
{
    seconds = std::clamp(seconds, 0, 30);
    if (seconds == m_fadeSeconds)
        return;
    m_fadeSeconds = seconds;
    QSettings().setValue(QStringLiteral("audio/fadeSeconds"), seconds);
    emit modeChanged();
}

double AudioPlayer::outputVolume() const
{
    return m_volume * (m_fade.active() ? m_fade.factor() : 1.0);
}

void AudioPlayer::setMessage(const QString &text)
{
    if (text == m_message)
        return;
    m_message = text;
    emit messageChanged();
}

// ---- playlists ----------------------------------------------------------

void AudioPlayer::loadPlaylists()
{
    QList<QVariantMap> rows;
    if (m_db) {
        auto all = AudioPlaylists(*m_db).list();
        if (all.ok())
            for (const auto &p : all.value())
                rows.append({{"id", p.id}, {"name", p.name}});
    }
    m_playlistModel.setRows(rows);
}

void AudioPlayer::loadPlaylist(const QString &id)
{
    if (!m_db)
        return;
    auto playlist = AudioPlaylists(*m_db).get(id);
    if (!playlist.ok()) {
        setMessage(playlist.error().message);
        return;
    }
    stopSound(true);
    m_playlist = std::move(playlist).value();
    m_order.setCount(int(m_playlist.tracks.size()));
    QSettings().setValue(QStringLiteral("audio/playlist"), id);
    refreshTracks();
    emit playlistChanged();
    emit stateChanged();
}

void AudioPlayer::refreshTracks()
{
    QList<QVariantMap> rows;
    const int now = m_order.current();
    for (size_t i = 0; i < m_playlist.tracks.size(); ++i)
        rows.append({{"title", m_playlist.tracks[i].title},
                     {"current", int(i) == now},
                     {"duration", m_durations.value(m_playlist.tracks[i].path, 0)}});
    m_trackModel.setRows(rows);
}

bool AudioPlayer::createPlaylist(const QString &name)
{
    if (!m_db)
        return false;
    auto created = AudioPlaylists(*m_db).create(name);
    if (!created.ok()) {
        setMessage(created.error().message);
        return false;
    }
    loadPlaylists();
    loadPlaylist(created.value().id);
    return true;
}

bool AudioPlayer::renamePlaylist(const QString &name)
{
    if (!m_db || m_playlist.id.isEmpty())
        return false;
    if (auto s = AudioPlaylists(*m_db).rename(m_playlist.id, name); !s.ok()) {
        setMessage(s.error().message);
        return false;
    }
    m_playlist.name = name.trimmed();
    loadPlaylists();
    emit playlistChanged();
    return true;
}

bool AudioPlayer::removePlaylist()
{
    if (!m_db || m_playlist.id.isEmpty())
        return false;
    stopSound(true);
    if (auto s = AudioPlaylists(*m_db).remove(m_playlist.id); !s.ok()) {
        setMessage(s.error().message);
        return false;
    }
    m_playlist = {};
    m_order.setCount(0);
    loadPlaylists();
    auto all = AudioPlaylists(*m_db).list();
    if (all.ok() && !all.value().empty())
        loadPlaylist(all.value().front().id);
    else {
        refreshTracks();
        emit playlistChanged();
        emit stateChanged();
    }
    return true;
}

void AudioPlayer::selectPlaylist(const QString &id)
{
    if (id != m_playlist.id)
        loadPlaylist(id);
}

bool AudioPlayer::addFiles(const QList<QUrl> &files)
{
    if (!m_db || m_playlist.id.isEmpty()) {
        setMessage(tr("Make a playlist first"));
        return false;
    }
    const int playing = m_order.current();
    int added = 0, skipped = 0;
    for (const QUrl &url : files) {
        const QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
        if (!isAudioFile(path)) {
            ++skipped;
            continue;
        }
        if (AudioPlaylists(*m_db).addTrack(m_playlist.id, path).ok())
            ++added;
    }
    auto reloaded = AudioPlaylists(*m_db).get(m_playlist.id);
    if (reloaded.ok()) {
        m_playlist = std::move(reloaded).value();
        m_order.setCount(int(m_playlist.tracks.size()));
        if (playing >= 0)
            m_order.start(playing); // the order restarts around what is playing
        refreshTracks();
        emit stateChanged();
    }
    setMessage(skipped > 0 ? tr("%n file(s) are not audio and were skipped", "", skipped) : QString());
    return added > 0;
}

bool AudioPlayer::removeTrack(int row)
{
    if (!m_db || row < 0 || row >= int(m_playlist.tracks.size()))
        return false;
    const int playing = m_order.current();
    if (auto s = AudioPlaylists(*m_db).removeTrack(m_playlist.tracks[size_t(row)].id); !s.ok()) {
        setMessage(s.error().message);
        return false;
    }
    if (row == playing)
        stopSound(true);
    auto reloaded = AudioPlaylists(*m_db).get(m_playlist.id);
    if (!reloaded.ok())
        return false;
    m_playlist = std::move(reloaded).value();
    m_order.setCount(int(m_playlist.tracks.size()));
    if (playing >= 0 && row != playing)
        m_order.start(row < playing ? playing - 1 : playing);
    refreshTracks();
    emit stateChanged();
    return true;
}

bool AudioPlayer::moveTrack(int row, int newRow)
{
    if (!m_db || row < 0 || row >= int(m_playlist.tracks.size()))
        return false;
    const int playing = m_order.current();
    const QString playingId = playing >= 0 ? m_playlist.tracks[size_t(playing)].id : QString();
    if (auto s = AudioPlaylists(*m_db).moveTrack(m_playlist.tracks[size_t(row)].id, newRow); !s.ok()) {
        setMessage(s.error().message);
        return false;
    }
    auto reloaded = AudioPlaylists(*m_db).get(m_playlist.id);
    if (!reloaded.ok())
        return false;
    m_playlist = std::move(reloaded).value();
    m_order.setCount(int(m_playlist.tracks.size()));
    for (size_t i = 0; i < m_playlist.tracks.size(); ++i)
        if (m_playlist.tracks[i].id == playingId)
            m_order.start(int(i));
    refreshTracks();
    emit stateChanged();
    return true;
}

// ---- playing ------------------------------------------------------------

void AudioPlayer::ensureBackend()
{
    if (!m_useAudio || m_player)
        return;
    m_player = new QMediaPlayer(this);
    m_output = new QAudioOutput(this);
    m_player->setAudioOutput(m_output);
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia)
            trackEnded();
    });
    connect(m_player, &QMediaPlayer::positionChanged, this,
            [this](qint64 position) { reportPosition(position, m_player->duration()); });
    connect(m_player, &QMediaPlayer::durationChanged, this,
            [this](qint64 duration) { reportPosition(m_player->position(), duration); });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &text) {
        setMessage(tr("Cannot play %1: %2").arg(title(), text));
        if (m_playing)
            trackEnded();
    });
    chooseDevice(m_deviceIndex);
    applyVolume();
}

void AudioPlayer::applyVolume()
{
    if (m_output)
        m_output->setVolume(float(QtAudio::convertVolume(float(outputVolume()), QtAudio::LogarithmicVolumeScale,
                                                          QtAudio::LinearVolumeScale)));
}

void AudioPlayer::startTrack(int index)
{
    if (index < 0 || index >= int(m_playlist.tracks.size())) {
        stopSound(true);
        return;
    }
    m_fade.cancel();
    m_fadeTimer.stop();
    m_playing = true;
    m_position = 0;
    m_duration = m_durations.value(m_playlist.tracks[size_t(index)].path, 0);
    emit positionChanged();
    setMessage({});
    ensureBackend();
    applyVolume();
    if (m_player) {
        m_player->setSource(QUrl::fromLocalFile(m_playlist.tracks[size_t(index)].path));
        m_player->play();
    }
    refreshTracks();
    emit stateChanged();
}

void AudioPlayer::stopSound(bool rewind)
{
    m_fade.cancel();
    m_fadeTimer.stop();
    const bool was = m_playing;
    m_playing = false;
    if (m_player) {
        if (rewind)
            m_player->stop();
        else
            m_player->pause();
    }
    if (rewind && m_position != 0) {
        m_position = 0;
        emit positionChanged();
    }
    applyVolume();
    if (was || rewind) {
        refreshTracks();
        emit stateChanged();
    }
}

void AudioPlayer::play()
{
    if (m_playlist.tracks.empty()) {
        setMessage(tr("Add songs to the playlist first"));
        return;
    }
    if (m_order.current() >= 0 && !m_playing && m_player && m_player->source().isValid()) {
        m_fade.cancel();
        m_fadeTimer.stop();
        m_playing = true;
        applyVolume();
        m_player->play();
        emit stateChanged();
        return;
    }
    if (m_playing)
        return;
    startTrack(m_order.current() >= 0 ? m_order.current() : m_order.next());
}

void AudioPlayer::playTrack(int row)
{
    startTrack(m_order.start(row));
}

void AudioPlayer::pause()
{
    stopSound(false);
}

void AudioPlayer::toggle()
{
    if (m_playing)
        pause();
    else
        play();
}

void AudioPlayer::next()
{
    if (m_playlist.tracks.empty())
        return;
    const int target = m_order.next();
    if (target < 0)
        stopSound(true);
    else
        startTrack(target);
}

void AudioPlayer::previous()
{
    if (m_playlist.tracks.empty())
        return;
    const int target = m_order.previous();
    if (target >= 0)
        startTrack(target);
}

void AudioPlayer::trackEnded()
{
    const int target = m_order.ended();
    if (target < 0)
        stopSound(true);
    else
        startTrack(target);
}

void AudioPlayer::reportPosition(qint64 position, qint64 duration)
{
    position = std::max<qint64>(position, 0);
    duration = std::max<qint64>(duration, 0);
    const int now = m_order.current();
    if (duration > 0 && now >= 0 && now < int(m_playlist.tracks.size())) {
        qint64 &known = m_durations[m_playlist.tracks[size_t(now)].path];
        if (known != duration) {
            known = duration;
            refreshTracks();
        }
    }
    if (position == m_position && duration == m_duration)
        return;
    m_position = position;
    m_duration = duration;
    emit positionChanged();
}

void AudioPlayer::seek(qint64 ms)
{
    if (m_order.current() < 0)
        return;
    ms = std::clamp<qint64>(ms, 0, m_duration > 0 ? m_duration : std::max<qint64>(ms, 0));
    if (m_player)
        m_player->setPosition(ms); // its positionChanged reports it
    else
        reportPosition(ms, m_duration);
}

void AudioPlayer::loadDurations()
{
    m_probeQueue.clear();
    for (const auto &track : m_playlist.tracks)
        if (!m_durations.contains(track.path) && !m_probeQueue.contains(track.path))
            m_probeQueue.append(track.path);
    if (!m_useAudio || m_probeQueue.isEmpty())
        return;
    if (!m_probe) {
        m_probe = new QMediaPlayer(this); // no audio output: it only reads the length
        connect(m_probe, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
            if (m_probeQueue.isEmpty())
                return;
            if (status == QMediaPlayer::LoadedMedia) {
                m_durations[m_probeQueue.front()] = std::max<qint64>(m_probe->duration(), 0);
            } else if (status != QMediaPlayer::InvalidMedia) {
                return;
            } else {
                m_durations[m_probeQueue.front()] = 0;
            }
            m_probeQueue.pop_front();
            refreshTracks();
            probeNext();
        });
    }
    probeNext();
}

void AudioPlayer::probeNext()
{
    if (m_probe && !m_probeQueue.isEmpty())
        m_probe->setSource(QUrl::fromLocalFile(m_probeQueue.front()));
}

void AudioPlayer::fadeOut()
{
    if (!m_playing || m_fade.active())
        return;
    if (m_fadeSeconds == 0) {
        pause();
        return;
    }
    m_fade.start(m_fadeSeconds * 1000);
    m_fadeClock.start();
    m_fadeTimer.start();
    emit stateChanged();
}

void AudioPlayer::advanceFade(int ms)
{
    if (!m_fade.active())
        return;
    m_fade.advance(ms);
    if (m_fade.finished()) {
        pause(); // pauses, then puts the volume back for the next Play
        return;
    }
    applyVolume();
}

// ---- output device ------------------------------------------------------

void AudioPlayer::refreshDevices()
{
    QList<QVariantMap> rows;
    m_deviceIds.clear();
    m_deviceIds.push_back({});
    rows.append({{"name", tr("System default")}});
    for (const QAudioDevice &device : QMediaDevices::audioOutputs()) {
        m_deviceIds.push_back(device.id());
        rows.append({{"name", device.description()}});
    }
    m_deviceModel.setRows(rows);
    if (m_deviceIndex >= int(m_deviceIds.size()))
        m_deviceIndex = 0;
}

void AudioPlayer::chooseDevice(int row)
{
    if (row < 0 || row >= int(m_deviceIds.size()))
        return;
    m_deviceIndex = row;
    QSettings().setValue(QStringLiteral("audio/device"), m_deviceIds[size_t(row)]);
    if (m_output) {
        QAudioDevice chosen = QMediaDevices::defaultAudioOutput();
        if (row > 0)
            for (const QAudioDevice &device : QMediaDevices::audioOutputs())
                if (device.id() == m_deviceIds[size_t(row)])
                    chosen = device;
        m_output->setDevice(chosen);
    }
    emit deviceChanged();
}

} // namespace lumen::app
