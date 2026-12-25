#pragma once

#include "cuerunner.h"
#include "lumen/core/show/scene.h"

#include <QColor>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QObject>
#include <QUrl>
#include <QVariantMap>

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace lumen::render {

using core::show::Content;
using core::show::Scene;
using core::show::Transition;

// One piece of content, as QML sees it.
class ContentModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    Q_PROPERTY(QColor colour READ colour NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QUrl image READ image NOTIFY changed)
    // True if it hides everything beneath it (an opaque colour fill).
    Q_PROPERTY(bool opaque READ opaque NOTIFY changed)
    Q_PROPERTY(QVariantMap style READ style NOTIFY changed)
    Q_PROPERTY(QString footer READ footer NOTIFY changed)
    Q_PROPERTY(QUrl video READ video NOTIFY changed)
    Q_PROPERTY(bool loop READ loop NOTIFY changed)
    Q_PROPERTY(double volume READ volume NOTIFY changed)
    Q_PROPERTY(qint64 trimInMs READ trimInMs NOTIFY changed)
    Q_PROPERTY(qint64 trimOutMs READ trimOutMs NOTIFY changed)
    // Pictures and videos: "fit", "fill", "stretch" or "" (the layer's way).
    Q_PROPERTY(QString fit READ fit NOTIFY changed)
    Q_PROPERTY(QVariantMap timer READ timer NOTIFY changed)
    Q_PROPERTY(QVariantMap prop READ prop NOTIFY changed)
    Q_PROPERTY(QVariantList elements READ elements NOTIFY changed)
    // Text: emphasis on some words (spans; see lumen/core/show/emphasis.h).
    Q_PROPERTY(QVariantList emphasis READ emphasis NOTIFY changed)
    // When it was put up, on the render clock (a ticker scrolls from then).
    Q_PROPERTY(qint64 shownMs READ shownMs NOTIFY changed)

public:
    using QObject::QObject;

    void set(const Content &content);
    void set(const Content &content, qint64 shownMs);
    qint64 shownMs() const { return m_shownMs; }
    const Content &content() const { return m_content; }

    QString kind() const;
    QColor colour() const { return m_content.colour; }
    QString text() const { return m_content.text; }
    QUrl image() const;
    bool opaque() const;
    QVariantMap style() const { return m_content.style.toVariantMap(); }
    QString footer() const { return m_content.footer; }
    QUrl video() const;
    bool loop() const { return m_content.loop; }
    double volume() const { return m_content.volume; }
    qint64 trimInMs() const { return m_content.trimInMs; }
    qint64 trimOutMs() const { return m_content.trimOutMs; }
    QString fit() const { return m_content.fit; }
    QVariantMap timer() const { return m_content.timer.toVariantMap(); }
    QVariantMap prop() const { return m_content.prop.toVariantMap(); }
    QVariantList elements() const { return m_content.elements.toVariantList(); }
    QVariantList emphasis() const { return m_content.emphasis.toVariantList(); }

signals:
    void changed();

private:
    Content m_content;
    qint64 m_shownMs = 0;
};

// One layer: what it showed before, what it shows now, and how far the
// transition between them has got (1 = finished).
class LayerModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int index READ index CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QObject *previous READ previous CONSTANT)
    Q_PROPERTY(QObject *current READ current CONSTANT)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    // How the change in progress looks: a TransitionKind name ("cut",
    // "fade", "push", "dipBlack", ...; see scene.h).
    Q_PROPERTY(QString transition READ transition NOTIFY progressChanged)

public:
    LayerModel(int index, QObject *parent = nullptr);
    QString transition() const { return m_transition; }

    int index() const { return m_index; }
    QString name() const;
    QObject *previous() { return &m_previous; }
    QObject *current() { return &m_current; }
    double progress() const { return m_progress; }

    // Starts a transition to content (no-op if it is already the content).
    void show(const Content &content, const Transition &transition, qint64 nowMs);
    void update(qint64 nowMs);

signals:
    void progressChanged();

private:
    void setProgress(double progress);

    int m_index;
    ContentModel m_previous;
    ContentModel m_current;
    qint64 m_startMs = 0;
    int m_durationMs = 0;
    double m_progress = 1.0;
    QString m_transition = QStringLiteral("cut");
};

// A level that moves linearly from one value to a target over a duration.
class Fader
{
public:
    double level() const { return m_level; }
    // Returns true if the level changed.
    bool setTarget(double target, int durationMs, qint64 nowMs);
    bool update(qint64 nowMs);

private:
    double m_level = 0.0;
    double m_from = 0.0;
    double m_target = 0.0;
    qint64 m_startMs = 0;
    int m_durationMs = 0;
};

// The whole output: six layers plus the Logo and Black overrides.
class SceneModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QList<QObject *> layers READ layers CONSTANT)
    Q_PROPERTY(QObject *logo READ logo CONSTANT)
    // Sound beside the slides (the scene's audio).
    Q_PROPERTY(QObject *audio READ audio CONSTANT)
    Q_PROPERTY(double logoLevel READ logoLevel NOTIFY levelsChanged)
    Q_PROPERTY(double blackLevel READ blackLevel NOTIFY levelsChanged)
    // Videos opened ahead of use (the item in Preview), newest last.
    Q_PROPERTY(QList<QUrl> preloads READ preloads NOTIFY preloadsChanged)
    // Wall-clock time for timers (ms since 1970 UTC), from this process's own
    // clock; changes every 100 ms.
    Q_PROPERTY(qint64 wallMs READ wallMs NOTIFY wallChanged)
    // The render clock now (ms), every frame: a ticker's place is worked out
    // from it, so it moves at its speed on any machine (and on the tests'
    // manual clock).
    Q_PROPERTY(qint64 frameMs READ frameMs NOTIFY frameChanged)
    // The stage display's state (stage windows, batch 13).
    Q_PROPERTY(QVariantMap stage READ stage NOTIFY stageChanged)
    // The stream's lyrics as a lower third (2026-12-14): {"on", "bandColour",
    // "bandOpacity", "size", "position", "showFooter", "style" (TextStyle)}.
    Q_PROPERTY(QVariantMap lyrics READ lyrics NOTIFY lyricsChanged)
    // While the operator sets up the screens: a large label naming this
    // screen ({number, name, role}), drawn above everything; empty otherwise.
    Q_PROPERTY(QVariantMap identify READ identify NOTIFY identifyChanged)

public:
    explicit SceneModel(QObject *parent = nullptr);

    QList<QObject *> layers() const;
    QObject *logo() { return &m_logo; }
    QObject *audio() { return &m_audio; }
    double logoLevel() const { return m_logoFader.level(); }
    double blackLevel() const { return m_blackFader.level(); }

    const Scene &scene() const { return m_scene; }
    void apply(const Scene &scene, qint64 nowMs);
    void update(qint64 nowMs);

    QList<QUrl> preloads() const { return m_preloads; }

    // A video on screen or opened ahead could not be played: kept (by local
    // path) for "status" until that video is no longer used.
    Q_INVOKABLE void reportVideoError(const QString &path, const QString &message);
    QJsonArray videoErrors() const;
    // The Media layer's video: pause, play or seek it (protocol "video").
    void videoControl(const QString &action, qint64 positionMs) { emit videoCommand(action, positionMs); }
    // Where it is, from its player (path: a file:// URL or local path).
    Q_INVOKABLE void reportVideoPosition(const QString &path, qint64 positionMs, qint64 durationMs, bool playing);
    // {"path", "positionMs", "durationMs", "playing"}, or empty when no
    // video is on the Media layer.
    QJsonObject videoPosition() const;
    void preload(const QString &path);

    qint64 wallMs() const { return m_wallShownMs; }
    qint64 frameMs() const { return m_frameMs; }
    // Tests: makes the wall clock read wallMs at clock time nowMs.
    void setWallClock(qint64 wallMs, qint64 nowMs);
    // What is behind the words: area (fractions of the picture) is measured
    // as at most 96x54 cells of relative luminance (WCAG, 0..1):
    //   luma   their mean,
    //   bright their 95th percentile (the brightest twentieth: rays, a glow,
    //          a cross, which a mean hides),
    //   dark   their 5th percentile,
    //   busy   local contrast 0..0.5: the spread (standard deviation) within
    //          a letter-sized window (13x13 cells) round each cell, averaged.
    //          Fine detail and small bright points count; a smooth gradient
    //          does not.
    Q_INVOKABLE static QVariantMap backdropStats(const QVariant &image, const QRectF &area);
    // The one luminance SlideContent judges the words against (backdropLuma),
    // from backdropStats' result: the part of the backdrop hardest on these
    // words. Light words: bright. Dark words: dark. choose (Lumen picks white
    // or near-black): the side is that of the mean (or stats "side", "light"
    // or "dark", if given), and the value is kept on that side of the point
    // where the pick changes (0.19 white, 0.195 near-black), where the words
    // no longer reach 4.5 to 1 and so are helped. -1 if nothing was measured.
    Q_INVOKABLE static double backdropForWords(const QVariantMap &stats, const QColor &words, bool choose);
    // The same for a picture file, read small once (and remembered): known
    // as the picture goes up, so nothing changes after it is shown.
    Q_INVOKABLE QVariantMap pictureStats(const QString &path, const QRectF &area);
    // Tests: the system time the wall clock follows (instead of the real one).
    void setSystemClock(std::function<qint64()> clock) { m_systemClock = std::move(clock); }
    Q_INVOKABLE QString timerText(const QVariantMap &timer, qint64 wallMs) const;

    // The render clock, for cue runners (set by the output window).
    void setClock(std::function<qint64()> clock) { m_clock = std::move(clock); }
    // Cued content (batch 20): where its timeline is, for status.
    QJsonObject timelineStatus(qint64 nowMs) const;
    // MIDI bytes for the timelines that follow timecode (tests feed them
    // here; MtcInput feeds each runner itself).
    void feedMidi(const QByteArray &bytes, qint64 nowMs);

    QVariantMap identify() const { return m_identify.toVariantMap(); }
    void setIdentify(const QJsonObject &identify)
    {
        if (identify == m_identify)
            return;
        m_identify = identify;
        emit identifyChanged();
    }

    QVariantMap stage() const { return m_stage.toVariantMap(); }
    void setStage(const QJsonObject &stage)
    {
        if (stage == m_stage)
            return;
        m_stage = stage;
        emit stageChanged();
    }

    QVariantMap lyrics() const { return m_lyrics.toVariantMap(); }
    void setLyrics(const QJsonObject &lyrics)
    {
        if (lyrics == m_lyrics)
            return;
        m_lyrics = lyrics;
        emit lyricsChanged();
    }
    // The text in parts that each fit the band (core packIntoBand) at `size`
    // (1080p pixels) with the theme's `style`, two lines at most.
    Q_INVOKABLE QStringList lowerThirdParts(const QString &text, const QVariantMap &style, int size) const;
    // The band's height in 1080p pixels for that size and style (footer: room for it).
    Q_INVOKABLE double lowerThirdBandHeight(const QVariantMap &style, int size, bool footer) const;

signals:
    void lyricsChanged();
    void videoCommand(const QString &action, qint64 positionMs);
    void identifyChanged();
    void levelsChanged();
    void preloadsChanged();
    void wallChanged();
    void frameChanged();
    void stageChanged();

private:
    Scene m_scene;
    std::vector<std::unique_ptr<LayerModel>> m_layers;
    ContentModel m_logo;
    ContentModel m_audio;
    Fader m_logoFader;
    Fader m_blackFader;
    QList<QUrl> m_preloads;
    qint64 m_wallBaseMs = -1; // wall clock minus render clock
    bool m_wallFixed = false;
    QHash<QString, QImage> m_smallPictures; // pictureStats: path -> 192x108
    std::function<qint64()> m_systemClock; // tests: stands in for the system time
    qint64 m_wallShownMs = 0;
    qint64 m_frameMs = 0;
    QJsonObject m_identify;
    QHash<QString, QString> m_videoErrors; // local path -> message
    QJsonObject m_videoPosition;
    void forgetUnusedVideoErrors();
    QJsonObject m_stage;
    QJsonObject m_lyrics;
    std::array<std::unique_ptr<CueRunner>, core::show::layerCount> m_cueRunners;
    std::function<qint64()> m_clock;
};

} // namespace lumen::render
