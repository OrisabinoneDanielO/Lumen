#pragma once

#include "rowmodel.h"

#include "lumen/core/data/audioplaylists.h"
#include "lumen/core/data/database.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QUrl>

#include <random>
#include <vector>

class QAudioOutput;
class QMediaPlayer;

namespace lumen::app {

// Which track plays next: in order or shuffled, with repeat. No audio here,
// so the rules are tested alone. Shuffle plays every track once before any
// repeats; "repeat all" then reshuffles (never starting with the track that
// just ended, when there is a choice).
class PlayOrder
{
public:
    enum class Repeat { Off, All, One };

    void setCount(int count);
    void setShuffle(bool on);
    void setRepeat(Repeat repeat) { m_repeat = repeat; }
    void seed(unsigned value) { m_random.seed(value); }
    bool shuffle() const { return m_shuffle; }
    Repeat repeat() const { return m_repeat; }
    int count() const { return m_count; }

    // The track playing now, or -1.
    int current() const;
    // Starts at a track (a click on it); shuffle then orders the rest.
    int start(int index);
    // The operator's Next: the next track; past the last, the first when
    // repeating all, else -1 (nothing; the player stops).
    int next();
    // The operator's Previous: the one before; at the first, the first
    // again (or the last, when repeating all).
    int previous();
    // The track ended by itself: repeat-one plays it again, otherwise as Next.
    int ended();
    // The order the tracks will be played in (current first when shuffled).
    const std::vector<int> &order() const { return m_order; }

private:
    void build(int first);

    int m_count = 0;
    bool m_shuffle = false;
    Repeat m_repeat = Repeat::Off;
    std::vector<int> m_order;
    int m_pos = -1;
    std::mt19937 m_random{std::random_device{}()};
};

// A fade out over a time: the volume goes from full to nothing in a straight
// line. Fed elapsed milliseconds, so the timing is tested without a clock.
class Fade
{
public:
    void start(int durationMs);
    void cancel() { m_active = false; }
    bool active() const { return m_active; }
    // Moves on by `ms`; returns the factor to multiply the volume by (1 to 0).
    double advance(int ms);
    double factor() const { return m_factor; }
    bool finished() const { return m_finished; }

private:
    bool m_active = false;
    bool m_finished = false;
    int m_duration = 0;
    int m_elapsed = 0;
    double m_factor = 1.0;
};

// The audio player strip (0.4): background music before the service and
// walk-in music, from playlists kept in the library. It is not part of the
// show: slides, Clear and Black never touch it, and it plays on the audio
// output chosen here (any the computer has), not on the output windows.
// Off unless the setting audio/enabled is on.
class AudioPlayer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(bool fading READ fading NOTIFY stateChanged)
    Q_PROPERTY(QString title READ title NOTIFY stateChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY positionChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY modeChanged)
    Q_PROPERTY(QString repeat READ repeat WRITE setRepeat NOTIFY modeChanged)
    Q_PROPERTY(int fadeSeconds READ fadeSeconds WRITE setFadeSeconds NOTIFY modeChanged)
    Q_PROPERTY(QString playlistId READ playlistId NOTIFY playlistChanged)
    Q_PROPERTY(QObject *playlists READ playlists CONSTANT)
    Q_PROPERTY(QObject *tracks READ tracks CONSTANT)
    Q_PROPERTY(QObject *devices READ devices CONSTANT)
    Q_PROPERTY(int deviceIndex READ deviceIndex NOTIFY deviceChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

public:
    // useAudio false: no sound device is touched (tests; the timing and the
    // order are the same).
    explicit AudioPlayer(bool useAudio = true, QObject *parent = nullptr);
    ~AudioPlayer() override;

    void attach(core::data::Database &db);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool playing() const { return m_playing; }
    bool fading() const { return m_fade.active(); }
    QString title() const;
    qint64 positionMs() const { return m_position; }
    qint64 durationMs() const { return m_duration; }
    double volume() const { return m_volume; }
    void setVolume(double volume);
    bool shuffle() const { return m_order.shuffle(); }
    void setShuffle(bool on);
    QString repeat() const;
    void setRepeat(const QString &repeat);
    int fadeSeconds() const { return m_fadeSeconds; }
    void setFadeSeconds(int seconds);
    QString playlistId() const { return m_playlist.id; }
    QObject *playlists() { return &m_playlistModel; }
    QObject *tracks() { return &m_trackModel; }
    QObject *devices() { return &m_deviceModel; }
    int deviceIndex() const { return m_deviceIndex; }
    QString message() const { return m_message; }
    // The volume the output is set to right now (volume times the fade).
    double outputVolume() const;
    int currentTrack() const { return m_order.current(); }

    Q_INVOKABLE bool createPlaylist(const QString &name);
    Q_INVOKABLE bool renamePlaylist(const QString &name);
    Q_INVOKABLE bool removePlaylist();
    Q_INVOKABLE void selectPlaylist(const QString &id);
    Q_INVOKABLE bool addFiles(const QList<QUrl> &files);
    Q_INVOKABLE bool removeTrack(int row);
    Q_INVOKABLE bool moveTrack(int row, int newRow);

    // Moves the playing track to a time (the seek bar).
    Q_INVOKABLE void seek(qint64 ms);
    // Reads the length of each track of the playlist that is not known yet
    // (the playlist panel calls this when it opens).
    Q_INVOKABLE void loadDurations();

    Q_INVOKABLE void play();
    Q_INVOKABLE void playTrack(int row);
    Q_INVOKABLE void pause();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    // Fades to nothing over fadeSeconds, then pauses and puts the volume back.
    Q_INVOKABLE void fadeOut();
    Q_INVOKABLE void chooseDevice(int row);
    Q_INVOKABLE void refreshDevices();

    // Moves the fade on by `ms` (a timer does this while fading; tests call it).
    void advanceFade(int ms);
    // The current track reached its end (the backend's signal; tests call it).
    void trackEnded();
    // Where the current track is and how long it is (the backend's signals;
    // tests call it).
    void reportPosition(qint64 position, qint64 duration);

signals:
    void enabledChanged();
    void stateChanged();
    void volumeChanged();
    void modeChanged();
    void playlistChanged();
    void deviceChanged();
    void messageChanged();
    void positionChanged();

private:
    void loadPlaylists();
    void loadPlaylist(const QString &id);
    void startTrack(int index);
    void stopSound(bool rewind);
    void applyVolume();
    void setMessage(const QString &text);
    void ensureBackend();
    void refreshTracks();
    void probeNext();

    bool m_useAudio;
    bool m_enabled = false;
    bool m_playing = false;
    double m_volume = 0.8;
    int m_fadeSeconds = 3;
    core::data::Database *m_db = nullptr;
    core::data::AudioPlaylist m_playlist;
    PlayOrder m_order;
    Fade m_fade;
    QTimer m_fadeTimer;
    QElapsedTimer m_fadeClock;
    RowModel m_playlistModel{{"id", "name"}};
    RowModel m_trackModel{{"title", "current", "duration"}};
    qint64 m_position = 0;
    qint64 m_duration = 0;
    QHash<QString, qint64> m_durations; // by file path, in milliseconds
    QMediaPlayer *m_probe = nullptr;
    QStringList m_probeQueue;
    RowModel m_deviceModel{{"name"}};
    std::vector<QByteArray> m_deviceIds;
    int m_deviceIndex = 0;
    QString m_message;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_output = nullptr;
};

} // namespace lumen::app
