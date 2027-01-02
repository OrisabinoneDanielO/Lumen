#pragma once

#include "keymap.h"
#include "medialibrary.h"
#include "presentationlibrary.h"
#include "backups.h"
#include "rowmodel.h"
#include "servicedata.h"
#include "usagelog.h"

#include <memory>

#include "lumen/core/show/showcontroller.h"
#include "lumen/core/songs/songlibrary.h"

#include <QJsonArray>
#include "lumen/core/data/removal.h"

#include <QObject>
#include <QUrl>
#include <QElapsedTimer>
#include <QTimer>
#include <QVariantList>

#include <functional>
#include <optional>

namespace lumen::app {

// What the operator window shows and does. QML binds to its properties and
// calls its methods; every live change goes through the ShowController.
//
// Terms: the *selected* item is the one whose slides the grid shows. The
// *live* item and slide are what is on the Slide layer. *Preview* is the slide
// that Space (or "Next slide") will send live: the one after the live slide,
// or the selected item's first slide if that item is not live.
class OperatorController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *plan READ plan CONSTANT)
    Q_PROPERTY(QObject *slides READ slides CONSTANT)
    Q_PROPERTY(QObject *songs READ songs CONSTANT)
    // The song words dialog (songwords.h): typing in a new song, or a
    // song's words.
    Q_PROPERTY(QObject *songWords READ songWords CONSTANT)
    Q_PROPERTY(QObject *media READ media CONSTANT)
    Q_PROPERTY(int selectedMedia READ selectedMedia NOTIFY stateChanged)
    Q_PROPERTY(QString mediaSummary READ mediaSummary NOTIFY stateChanged)
    Q_PROPERTY(bool mediaAvailable READ mediaAvailable NOTIFY stateChanged)
    // Imported slide decks (batch 10).
    Q_PROPERTY(QObject *decks READ decks CONSTANT)
    Q_PROPERTY(int selectedDeck READ selectedDeck NOTIFY stateChanged)
    Q_PROPERTY(QString deckSummary READ deckSummary NOTIFY stateChanged)
    Q_PROPERTY(QString deckDetails READ deckDetails NOTIFY stateChanged)
    Q_PROPERTY(bool decksAvailable READ decksAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool decksBusy READ decksBusy NOTIFY stateChanged)
    // Plans, .lumen files and backups (batch 11).
    Q_PROPERTY(QObject *savedPlans READ savedPlans CONSTANT)
    Q_PROPERTY(QObject *planTemplates READ planTemplates CONSTANT)
    Q_PROPERTY(QObject *backups READ backups CONSTANT)
    Q_PROPERTY(QString planMessage READ planMessage NOTIFY stateChanged)
    // The plan's length at the foot of the list: "Total 1:05:00 · ends at
    // 11:35" (the end only when a start time is set); empty without lengths.
    Q_PROPERTY(QString planTotal READ planTotal NOTIFY stateChanged)
    // True when the plan runs past the end time set for it.
    Q_PROPERTY(bool planOverrun READ planOverrun NOTIFY stateChanged)
    Q_PROPERTY(QString planStart READ planStart NOTIFY stateChanged)
    Q_PROPERTY(QString planEnd READ planEnd NOTIFY stateChanged)
    Q_PROPERTY(QString planId READ planId NOTIFY stateChanged)
    Q_PROPERTY(QString lastBackup READ lastBackup NOTIFY stateChanged)
    Q_PROPERTY(bool backupsAvailable READ backupsAvailable NOTIFY stateChanged)
    // Scheduled backups (0.4.1): "daily", "weekly" (default) or "off"; an
    // optional second folder; and whether media files are copied too.
    Q_PROPERTY(QString backupInterval READ backupInterval WRITE setBackupInterval NOTIFY stateChanged)
    Q_PROPERTY(QString backupIntervalText READ backupIntervalText NOTIFY stateChanged)
    Q_PROPERTY(QString backupFolder READ backupFolder WRITE setBackupFolder NOTIFY stateChanged)
    Q_PROPERTY(bool backupIncludeMedia READ backupIncludeMedia WRITE setBackupIncludeMedia NOTIFY stateChanged)
    Q_PROPERTY(QString backupWarning READ backupWarning NOTIFY stateChanged)
    // Timers on Preview and Live (countdown slides), updated as they tick.
    Q_PROPERTY(QString previewTimerText READ previewTimerText NOTIFY timersTicked)
    Q_PROPERTY(QString liveTimerText READ liveTimerText NOTIFY timersTicked)
    // Slides made in the editor (batch 16), for the Preview and Live frames.
    Q_PROPERTY(QVariantList previewElements READ previewElements NOTIFY stateChanged)
    Q_PROPERTY(QVariantList liveElements READ liveElements NOTIFY stateChanged)
    // Messages (batch 12): the banner on the Messages layer.
    Q_PROPERTY(QString messageShown READ messageShown NOTIFY stateChanged)
    Q_PROPERTY(QStringList recentMessages READ recentMessages NOTIFY stateChanged)
    // How messages look, remembered for next time (settings messages/...):
    // {"place": "top" | "bottom", "size": "s" | "m" | "l", "textColour",
    // "boxColour" ("" for the default), "boxOpacity": 100, 75, 50, 25 or 0
    // (none), "ticker": scroll instead of standing still, "speed": "slow" |
    // "normal" | "fast" (a ticker)}.
    Q_PROPERTY(QVariantMap messageOptions READ messageOptions NOTIFY messageOptionsChanged)
    // The alert queue: urgent messages shown one at a time over everything.
    Q_PROPERTY(QStringList alertQueue READ alertQueue NOTIFY alertsChanged)
    // The alert on the screen now ("" in the gaps and when the queue is empty),
    // and how many times it has been shown so far.
    Q_PROPERTY(bool alertOnScreen READ alertOnScreen NOTIFY alertsChanged)
    Q_PROPERTY(int alertShownTimes READ alertShownTimes NOTIFY alertsChanged)
    Q_PROPERTY(int alertRepeat READ alertRepeat WRITE setAlertRepeat NOTIFY alertsChanged)
    Q_PROPERTY(int alertSeconds READ alertSeconds WRITE setAlertSeconds NOTIFY alertsChanged)
    // Pictures for the Preview and Live frames when they show media.
    Q_PROPERTY(QUrl previewPoster READ previewPoster NOTIFY stateChanged)
    Q_PROPERTY(QUrl livePoster READ livePoster NOTIFY stateChanged)
    Q_PROPERTY(QString planName READ planName NOTIFY stateChanged)
    Q_PROPERTY(QString planDetail READ planDetail NOTIFY stateChanged)
    Q_PROPERTY(int currentItem READ currentItem NOTIFY stateChanged)
    Q_PROPERTY(QString itemTitle READ itemTitle NOTIFY stateChanged)
    Q_PROPERTY(QString itemDetail READ itemDetail NOTIFY stateChanged)
    Q_PROPERTY(QVariantList arrangement READ arrangement NOTIFY stateChanged)
    Q_PROPERTY(int liveItem READ liveItem NOTIFY stateChanged)
    Q_PROPERTY(bool onAir READ onAir NOTIFY stateChanged) // something of the show is live (a library song too)
    Q_PROPERTY(bool shownIsVideo READ shownIsVideo NOTIFY stateChanged)
    Q_PROPERTY(QString selectedPresentationId READ selectedPresentationId NOTIFY stateChanged)
    // How slides and full-screen media change: a TransitionKind name (scene.h:
    // "cut", "fade", "push", "dipBlack", ...), over transitionMs (remembered).
    Q_PROPERTY(QString transition READ transition WRITE setTransition NOTIFY transitionChanged)
    Q_PROPERTY(int transitionMs READ transitionMs WRITE setTransitionMs NOTIFY transitionChanged)
    // The slide grid's tile width in pixels, as the operator picked it
    // (Small 150 to Extra large 420; remembered).
    Q_PROPERTY(bool itemHasOwnBackground READ itemHasOwnBackground NOTIFY stateChanged)
    Q_PROPERTY(bool canUndoPlan READ canUndoPlan NOTIFY stateChanged)
    Q_PROPERTY(bool canRedoPlan READ canRedoPlan NOTIFY stateChanged)
    // "Undo: remove Amazing Grace": what the next Undo or Redo does.
    Q_PROPERTY(QString undoPlanText READ undoPlanText NOTIFY stateChanged)
    Q_PROPERTY(QString redoPlanText READ redoPlanText NOTIFY stateChanged)
    // Something just removed from the library can be put back for a while:
    // "Removed "Harvest"", empty once the time is up.
    Q_PROPERTY(QString removalNotice READ removalNotice NOTIFY stateChanged)
    Q_PROPERTY(bool canUndoRemoval READ canUndoRemoval NOTIFY stateChanged)
    Q_PROPERTY(QString undoRemovalText READ undoRemovalText NOTIFY stateChanged)
    // Song collections: every name, and the one the Songs list shows ("": all).
    Q_PROPERTY(QStringList songCollections READ songCollections NOTIFY stateChanged)
    // How many songs each collection holds: {name: count}.
    Q_PROPERTY(QVariantMap collectionCounts READ collectionCounts NOTIFY stateChanged)
    // The library search also finds videos, pictures and presentations by
    // name: [{kind: "media" | "deck", row, title}], at most 8.
    Q_PROPERTY(QVariantList otherMatches READ otherMatches NOTIFY stateChanged)
    Q_PROPERTY(QString songCollection READ songCollection WRITE setSongCollection NOTIFY stateChanged)
    Q_PROPERTY(int itemTextScale READ itemTextScale NOTIFY stateChanged)
    Q_PROPERTY(int slideTileWidth READ slideTileWidth WRITE setSlideTileWidth NOTIFY slideTileWidthChanged)
    // Videos play (silent) in the Live frame; off: their posters show, and
    // the operator's computer decodes nothing (setting view/liveVideoPreview,
    // on by default).
    // Volume of the video or audio item on air, 0..1 (setting view/liveVolume,
    // 1 by default): goes to the output with the content and takes effect at
    // once, without restarting what plays. liveSound: such media is on air.
    Q_PROPERTY(double liveVolume READ liveVolume WRITE setLiveVolume NOTIFY liveVolumeChanged)
    Q_PROPERTY(bool liveSound READ liveSound NOTIFY stateChanged)
    Q_PROPERTY(bool liveVideoPreview READ liveVideoPreview WRITE setLiveVideoPreview NOTIFY liveVideoPreviewChanged)
    // The library's video, picture and presentation cards (S 120 to L 300; remembered).
    Q_PROPERTY(int mediaTileWidth READ mediaTileWidth WRITE setMediaTileWidth NOTIFY mediaTileWidthChanged)
    Q_PROPERTY(QVariantList transitions READ transitions NOTIFY stateChanged) // {key, name}
    Q_PROPERTY(bool shownVideoLoops READ shownVideoLoops WRITE setShownVideoLoops NOTIFY stateChanged)
    // The shown picture or video: how it fills the screen, "fit"
    // (letterboxed), "fill" (cropped) or "stretch"; "" if it is not one.
    Q_PROPERTY(QString shownMediaFit READ shownMediaFit WRITE setShownMediaFit NOTIFY stateChanged)
    // The shown video's start and end points ("m:ss"; end empty: the end).
    // A song: its key as the band plays it, and how far it is transposed.
    Q_PROPERTY(bool shownIsSong READ shownIsSong NOTIFY stateChanged)
    // Audio (music beside the slides): the shown item is one; what plays.
    Q_PROPERTY(bool shownIsAudio READ shownIsAudio NOTIFY stateChanged)
    Q_PROPERTY(QString liveAudio READ liveAudio NOTIFY stateChanged)
    // Seconds each slide of the shown item stays up before the next, round
    // and round (announcement loops); 0: by hand.
    Q_PROPERTY(int shownAutoAdvance READ shownAutoAdvance NOTIFY stateChanged)
    Q_PROPERTY(bool canAutoAdvance READ canAutoAdvance NOTIFY stateChanged)
    // The announcement loop: the live item cycling by itself (see
    // docs/decisions.md, 2026-12-14). loopStatus: "Looping · next in 5 s".
    Q_PROPERTY(bool loopRunning READ loopRunning NOTIFY loopChanged)
    Q_PROPERTY(QString loopStatus READ loopStatus NOTIFY loopChanged)
    Q_PROPERTY(QString shownLoopStopAt READ shownLoopStopAt NOTIFY stateChanged)
    Q_PROPERTY(QString shownLoopEnd READ shownLoopEnd NOTIFY stateChanged)
    Q_PROPERTY(QString shownKey READ shownKey NOTIFY stateChanged)
    Q_PROPERTY(int shownTranspose READ shownTranspose NOTIFY stateChanged)
    Q_PROPERTY(int shownCapo READ shownCapo NOTIFY stateChanged)
    Q_PROPERTY(QString shownVideoStart READ shownVideoStart NOTIFY stateChanged)
    Q_PROPERTY(QString shownVideoEnd READ shownVideoEnd NOTIFY stateChanged)
    // The video on the screen now (the Media layer), as its output reports.
    Q_PROPERTY(bool liveVideo READ liveVideo NOTIFY stateChanged)
    Q_PROPERTY(QString logoMedia READ logoMedia NOTIFY stateChanged)
    // Live goes to another computer's screen (its name), or "".
    Q_PROPERTY(QString remoteScreen READ remoteScreen NOTIFY stateChanged)
    Q_PROPERTY(QString remoteScreenProblem READ remoteScreenProblem NOTIFY stateChanged)
    Q_PROPERTY(double liveVideoPositionMs READ liveVideoPositionMs NOTIFY videoPositionChanged)
    Q_PROPERTY(double liveVideoDurationMs READ liveVideoDurationMs NOTIFY videoPositionChanged)
    Q_PROPERTY(bool liveVideoPlaying READ liveVideoPlaying NOTIFY videoPositionChanged)
    Q_PROPERTY(int liveSlide READ liveSlide NOTIFY stateChanged)       // in the grid, or -1
    Q_PROPERTY(int previewSlide READ previewSlide NOTIFY stateChanged) // in the grid, or -1
    Q_PROPERTY(int selectedSlide READ selectedSlide NOTIFY stateChanged) // Edit mode
    Q_PROPERTY(QString liveText READ liveText NOTIFY stateChanged)
    Q_PROPERTY(QString previewText READ previewText NOTIFY stateChanged)
    Q_PROPERTY(QString liveLabel READ liveLabel NOTIFY stateChanged)
    // The operator's private notes on what is live (slide and plan item).
    Q_PROPERTY(QString liveNotes READ liveNotes NOTIFY stateChanged)
    // The chosen plan item's notes, edited in the Edit panel.
    Q_PROPERTY(QString itemNotes READ itemNotes NOTIFY stateChanged)
    Q_PROPERTY(bool canEditItemNotes READ canEditItemNotes NOTIFY stateChanged)
    // How the Preview and Live frames draw their slides (batch 8 themes).
    Q_PROPERTY(QVariantMap previewStyle READ previewStyle NOTIFY stateChanged)
    Q_PROPERTY(QString previewFooter READ previewFooter NOTIFY stateChanged)
    Q_PROPERTY(QColor previewBackground READ previewBackground NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap liveStyle READ liveStyle NOTIFY stateChanged)
    Q_PROPERTY(QString liveFooter READ liveFooter NOTIFY stateChanged)
    Q_PROPERTY(QColor liveBackground READ liveBackground NOTIFY stateChanged)
    // What the Live frame draws under and over the slide, as on the output:
    // the Background and Media layers ({kind: empty | colour | image | video,
    // colour, image (a picture, or a video's poster), video (a file URL, or
    // empty when the frame must not open it: cameras, network streams),
    // loop, trimInMs, trimOutMs, fit}) and the Props layer (its prop JSON, or
    // empty). The Preview frame gets the next item's own background.
    Q_PROPERTY(QVariantMap liveBackgroundContent READ liveBackgroundContent NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap liveMediaContent READ liveMediaContent NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap liveProps READ liveProps NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap previewBackgroundContent READ previewBackgroundContent NOTIFY stateChanged)
    Q_PROPERTY(QVariantList layers READ layers NOTIFY stateChanged)
    Q_PROPERTY(bool logoOn READ logoOn NOTIFY stateChanged)
    Q_PROPERTY(bool blackOn READ blackOn NOTIFY stateChanged)
    Q_PROPERTY(bool outputConnected READ outputConnected NOTIFY stateChanged)
    // A video on Live, or the next one in Preview, that the output could not
    // play: what is wrong, for the operator (empty when all is well).
    Q_PROPERTY(QString liveProblem READ liveProblem NOTIFY stateChanged)
    Q_PROPERTY(QString previewProblem READ previewProblem NOTIFY stateChanged)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY stateChanged)
    Q_PROPERTY(bool editAvailable READ editAvailable CONSTANT)
    Q_PROPERTY(bool libraryAvailable READ libraryAvailable NOTIFY stateChanged)
    Q_PROPERTY(int selectedSong READ selectedSong NOTIFY stateChanged)
    // The song row chosen in the library (a single click: previewed beside
    // the table only) or shown in the grid; -1 for none.
    Q_PROPERTY(int chosenSong READ chosenSong NOTIFY stateChanged)
    // The library item previewed beside the table: { kind, title, slides: [
    // { group, colour, text, footer, style, elements, thumbnail } ], background }.
    Q_PROPERTY(QVariantMap libraryPreview READ libraryPreview NOTIFY libraryPreviewChanged)
    // "N of M songs": the rows shown, and all the songs in the library.
    Q_PROPERTY(int songTotal READ songTotal NOTIFY stateChanged)
    // Song table order: column 0 Title, 1 Author, 2 Copyright, 3 Key; -1 as found.
    Q_PROPERTY(int songSortColumn READ songSortColumn NOTIFY stateChanged)
    Q_PROPERTY(bool songSortDescending READ songSortDescending NOTIFY stateChanged)
    Q_PROPERTY(QString importSummary READ importSummary NOTIFY stateChanged)
    Q_PROPERTY(QString importDetails READ importDetails NOTIFY stateChanged)
    Q_PROPERTY(QString importReport READ importReport NOTIFY stateChanged)

public:
    OperatorController(core::show::ShowController &show, bool editAvailable,
                       QObject *parent = nullptr);
    ~OperatorController() override;

    // Shows a plan (or none). Selects its first item; nothing goes live.
    void setPlan(std::optional<PlanView> plan);
    void setSongs(const std::vector<SongRow> &songs);
    void setOutputConnected(bool connected);
    // The output's "status" reply (polled): its video errors.
    void setOutputStatus(const QJsonObject &status);
    QString liveProblem() const;
    QString previewProblem() const;
    // Turns on search, import, showing songs and Add to plan.
    void attachLibrary(core::data::Database &db, core::songs::SongLibrary &songs);

    QObject *plan() { return &m_planModel; }
    QObject *slides() { return &m_slideModel; }
    QObject *songs() { return &m_songModel; }
    QObject *songWords(); // made on first use (songwords.cpp)
    QObject *media() { return &m_mediaModel; }
    int selectedMedia() const { return m_selectedMedia; }
    QString mediaSummary() const { return m_mediaSummary; }
    bool mediaAvailable() const { return m_mediaLibrary != nullptr; }
    QObject *decks() { return &m_deckModel; }
    int selectedDeck() const { return m_selectedDeck; }
    QString deckSummary() const { return m_deckSummary; }
    QString deckDetails() const { return m_deckDetails; }
    bool decksAvailable() const { return m_decks != nullptr; }
    bool decksBusy() const { return m_decksBusy; }
    QObject *savedPlans() { return &m_savedPlansModel; }
    QObject *planTemplates() { return &m_templatesModel; }
    QObject *backups() { return &m_backupModel; }
    QString planMessage() const { return m_planMessage; }
    QString planTotal() const;
    bool planOverrun() const;
    // The service's start and end time for this plan as typed ("10:30"),
    // kept on this computer; empty when not set.
    QString planStart() const;
    QString planEnd() const;
    // Sets them (each empty or a time); false, nothing changed, for a time
    // that cannot be read.
    Q_INVOKABLE bool setPlanTimes(const QString &start, const QString &end);
    QString lastBackup() const;
    bool backupsAvailable() const { return m_backups != nullptr; }
    QString backupInterval() const;
    void setBackupInterval(const QString &name);
    QString backupIntervalText() const;
    QString backupFolder() const;
    void setBackupFolder(const QString &folder); // a path or a file: URL; empty clears
    bool backupIncludeMedia() const;
    void setBackupIncludeMedia(bool on);
    QString backupWarning() const;
    QString planId() const { return m_plan ? m_plan->id : QString(); }
    QString previewTimerText() const;
    QString liveTimerText() const;
    QVariantList previewElements() const;
    QVariantList liveElements() const;
    QJsonArray resolveTimers(const QJsonArray &elements) const;
    // The editor (batch 16): what it opens, and reloading after it saves.
    QString selectedPresentationId() const { return selected() ? selected()->presentationId : QString(); }
    void refreshAfterEdit();
    // Something arrived in the library (sharing, batch 18): plans, songs,
    // media and decks are listed again.
    void refreshLibrary();
    // What a slide of an item looks like on the Slide layer (cues, batch 20).
    core::show::Content slideContent(const ItemView &view, int index) const;
    const ItemView *selectedItem() const { return selected(); }
    // Plays the selected item's cues with its backing track on the output
    // (batch 20), or stops it.
    bool playCues(const QJsonObject &timeline, qint64 offsetMs = 0);
    void stopCues();
    bool cuesPlaying() const;
    QString messageShown() const;
    QStringList recentMessages() const { return m_recentMessages; }

    // Where countdown slides get their timer (set by the TimerController).
    using TimerSource = std::function<std::optional<QJsonObject>(const QString &name)>;
    void setTimerSource(TimerSource source) { m_timerSource = std::move(source); }

    // What the stage display shows (batch 13): the item and slide on air, the
    // slide Space sends next, the arrangement with the current part marked,
    // and the item's key and notes. See protocol.h for the fields.
    QJsonObject stageState() const;

    // Messages: a line of text in the banner, without touching the slide.
    // ticker: scroll across the banner (batch 14) instead of standing still.
    // The rest of its look comes from messageOptions.
    Q_INVOKABLE bool showMessage(const QString &text, bool ticker = false);
    Q_INVOKABLE void hideMessage();
    // The alert queue. An added alert waits its turn (the first one starts at
    // once); each is shown alertRepeat times for alertSeconds with a short gap
    // between, on the Messages layer (over the slide, props and any video),
    // then leaves the queue and the next one starts. A message the operator
    // shows meanwhile is replaced by the next showing.
    Q_INVOKABLE bool addAlert(const QString &text);
    // Removes one (the one on the screen too: it goes away and the next starts).
    Q_INVOKABLE void removeAlert(int index);
    Q_INVOKABLE void clearAlerts();
    QStringList alertQueue() const { return m_alerts; }
    bool alertOnScreen() const { return m_alertOn; }
    int alertShownTimes() const { return m_alertShown; }
    int alertRepeat() const;
    void setAlertRepeat(int times);
    int alertSeconds() const;
    void setAlertSeconds(int seconds);
    // Tests: shorter showings and gaps (ms); 0 means the settings' seconds and the default gap.
    void setAlertTiming(int showMs, int gapMs);
    QVariantMap messageOptions() const;
    // Sets one of messageOptions (kept for next time); false if the key or
    // value is not one of the choices. A message on the screen keeps its look
    // until shown again.
    Q_INVOKABLE bool setMessageOption(const QString &key, const QVariant &value);
    // The style a message carries to the output (see scene.h).
    static QJsonObject messageStyle(const QVariantMap &options, bool ticker);
    // The Main output light in the toolbar turns the output on and off.
    Q_INVOKABLE void toggleOutput() { emit outputToggleRequested(!m_outputConnected); }
    QUrl previewPoster() const;
    QUrl livePoster() const;

    // Turns on the Media tab (batch 9).
    void attachMedia(MediaLibrary &media);
    Q_INVOKABLE QString importMedia(const QList<QUrl> &urls);
    Q_INVOKABLE bool showMedia(int row);       // in the slide grid, ready to send live
    // A video or picture from the library double-clicked: live at once (a
    // video starts playing); in Edit mode only shown, as everything there.
    Q_INVOKABLE bool playMedia(int row);
    // The output opens a library video ahead of a click (pointed at).
    Q_INVOKABLE void preloadMedia(int row);
    // A plan item double-clicked: its first slide live at once (a click only
    // shows it, in the slide grid and Preview).
    Q_INVOKABLE bool playItem(int index);
    // The item shown is a video: whether it loops until cleared or plays
    // once and stops (kept with the video in the library).
    bool shownIsVideo() const;
    bool shownVideoLoops() const;
    bool shownIsSong() const;
    bool shownIsAudio() const;
    QString liveAudio() const; // its name, or ""
    Q_INVOKABLE void clearAudio();
    int shownAutoAdvance() const;
    bool canAutoAdvance() const; // an item with several slides (not a video)
    Q_INVOKABLE void setShownAutoAdvance(int seconds);
    bool loopRunning() const;
    QString loopStatus() const;
    QString shownLoopStopAt() const;
    QString shownLoopEnd() const; // "last" or "clear"
    // Starts the selected item looping (8 s a slide if it had no time) from its
    // first slide, or from where it is if it is the one on air; stops it.
    Q_INVOKABLE bool startLoop();
    Q_INVOKABLE void stopLoop();
    // "HH:mm" (or ""): when a running loop stops by itself; "last" or "clear":
    // what it leaves on the screen.
    Q_INVOKABLE bool setShownLoopStopAt(const QString &time);
    Q_INVOKABLE void setShownLoopEnd(const QString &end);

    // Scripture emphasis (lumen/core/show/emphasis.h): the emphasis on the
    // words in Preview and on air, for the operator's frames.
    Q_PROPERTY(QVariantList previewEmphasis READ previewEmphasis NOTIFY stateChanged)
    Q_PROPERTY(QVariantList liveEmphasis READ liveEmphasis NOTIFY stateChanged)
    QVariantList previewEmphasis() const;
    QVariantList liveEmphasis() const;
    // The scripture item on air (kind BIBLE, its slide still up), and its
    // live slide; null if none.
    const ItemView *liveScripture(int *slide = nullptr) const;
    // Sets the emphasis on slide `index` of every copy of a presentation
    // (plan items, the item shown from outside the plan), keeps it with a
    // stored presentation (metadata "emphasis": {slide id: spans}), and
    // puts it on the output and stage display at once if that slide is on
    // air. Slides laid out by position (side by side) take none. False if
    // no slide took it.
    bool setSlideEmphasis(const QString &presentationId, int index, const QJsonArray &spans);

    // Reading a passage verse by verse: Auto-advance moves the scripture
    // item on air to its next slide after readingSlideSeconds, and stops at
    // the last slide or when the operator takes over (Next, Previous, a
    // slide or another item, Clear, Black). Pace: seconds per slide, 5 to
    // 60, or 0: by the slide's length (readingSecondsFor). Only the
    // operator sees how it goes; nothing of it is on the output.
    Q_PROPERTY(bool readingCanStart READ readingCanStart NOTIFY stateChanged)
    Q_PROPERTY(bool readingOn READ readingOn NOTIFY readingChanged)
    Q_PROPERTY(bool readingPaused READ readingPaused NOTIFY readingChanged)
    Q_PROPERTY(int readingPace READ readingPace WRITE setReadingPace NOTIFY readingChanged)
    Q_PROPERTY(int readingSlideSeconds READ readingSlideSeconds NOTIFY readingChanged)
    Q_PROPERTY(QString readingStatus READ readingStatus NOTIFY readingChanged)
    bool readingCanStart() const;
    bool readingOn() const { return m_readingOn; }
    bool readingPaused() const { return m_readingPaused; }
    int readingPace() const { return m_readingPace; }
    void setReadingPace(int seconds);
    int readingSlideSeconds() const;
    QString readingStatus() const;
    Q_INVOKABLE bool startReading();
    Q_INVOKABLE void pauseReading();
    Q_INVOKABLE void resumeReading();
    Q_INVOKABLE void stopReading();
    // How far through the current slide's time (0 to 1).
    Q_INVOKABLE double readingProgress() const;
    // Seconds a slide is read in: its words at 2.5 a second, rounded, 5 to 60.
    static int readingSecondsFor(const QString &text);
    // Tests: every slide's time in milliseconds instead (0: as set).
    void setReadingIntervalForTesting(int ms) { m_readingTestMs = ms; }
    QString shownKey() const;
    int shownTranspose() const;
    // Moves the shown song's chords (and key) up or down by semitones, for
    // the stage display; kept with the song. Within an octave either way.
    Q_INVOKABLE void transposeShown(int semitones);
    // The capo (0..9) the shown song's chord shapes are for; saved with it.
    int shownCapo() const;
    Q_INVOKABLE void setShownCapo(int fret);
    // Sets the transposition outright (-11..11), saved with the song.
    Q_INVOKABLE void setShownTranspose(int semitones);
    // ChordPro lines as styled text for the stage: chords in colour before
    // their syllable, transposed.
    static QString chordsForStage(const QString &chordPro, int transpose, const QString &key, int capo = 0);
    // The same lines for the stage's chord drawing: [{text, chords: [{at, name}]}].
    static QJsonArray chordLinesForStage(const QString &chordPro, int transpose, const QString &key, int capo);
    QString shownVideoStart() const;
    QString shownVideoEnd() const;
    // Sets the shown video's start and end ("1:05", "65", "1:05.5"; an empty
    // end: play to the end). False (with a plan message) if unreadable.
    Q_INVOKABLE bool setShownVideoTrim(const QString &start, const QString &end);
    bool liveVideo() const;
    QString remoteScreen() const { return m_remoteScreen; }
    void setRemoteScreen(const QString &name, const QString &problem = {})
    {
        if (name == m_remoteScreen && problem == m_remoteScreenProblem)
            return;
        m_remoteScreen = name;
        m_remoteScreenProblem = problem;
        emit stateChanged();
    }
    // Why what goes live here is not reaching that screen (empty: it is).
    QString remoteScreenProblem() const { return m_remoteScreenProblem; }
    double liveVideoPositionMs() const { return liveVideo() ? double(m_livePositionMs) : 0.0; }
    double liveVideoDurationMs() const { return liveVideo() ? double(m_liveDurationMs) : 0.0; }
    bool liveVideoPlaying() const { return liveVideo() && m_livePlaying; }
    Q_INVOKABLE void toggleVideoPlaying();
    Q_INVOKABLE void seekVideo(double positionMs);
    // "1:05" from 65000; parses "1:05", "65" or "1:05.5" (-1: unreadable).
    static QString formatTime(qint64 ms);
    static qint64 parseTime(const QString &text);
    Q_INVOKABLE void setShownVideoLoops(bool loops);
    // Kept with the picture or video (in the library and every plan); what
    // is on air takes it at once. Unset, a picture fits full screen and
    // fills as a background.
    QString shownMediaFit() const;
    Q_INVOKABLE void setShownMediaFit(const QString &fit);

    QString transition() const { return m_transition; }
    void setTransition(const QString &kind);
    int transitionMs() const { return m_transitionMs; }
    int slideTileWidth() const { return m_slideTileWidth; }
    bool itemHasOwnBackground() const;
    QStringList songCollections() const;
    QVariantMap collectionCounts() const;
    QVariantList otherMatches() const;
    QString songCollection() const { return m_songCollection; }
    void setSongCollection(const QString &name);
    bool canUndoPlan() const { return !m_planUndo.empty() && m_plan && m_planUndo.back().planId == m_plan->id; }
    bool canRedoPlan() const { return !m_planRedo.empty() && m_plan && m_planRedo.back().planId == m_plan->id; }
    QString undoPlanText() const;
    QString redoPlanText() const;
    QString removalNotice() const;
    bool canUndoRemoval() const { return !m_removals.empty(); }
    QString undoRemovalText() const;
    int itemTextScale() const;
    void setSlideTileWidth(int width);
    int mediaTileWidth() const { return m_mediaTileWidth; }
    void setMediaTileWidth(int width);
    double liveVolume() const { return m_liveVolume; }
    void setLiveVolume(double volume);
    bool liveSound() const;
    bool liveVideoPreview() const { return m_liveVideoPreview; }
    void setLiveVideoPreview(bool on);
    void setTransitionMs(int ms);
    QVariantList transitions() const;
    // A library song double-clicked: its first slide live at once.
    Q_INVOKABLE bool playSong(int row);
    Q_INVOKABLE bool useAsBackground(int row); // a looping, silent motion background
    // The selected song's (or presentation's) own background: a library
    // picture or video dropped on Preview or the slide grid. Kept with the
    // song; shown with it, over its theme's. On screen at once if it is live.
    Q_INVOKABLE bool setItemBackground(int mediaRow);
    // A picture or video for every song, or every passage (the default song
    // or scripture theme's background); songs with their own keep theirs.
    Q_INVOKABLE bool useForAllSongs(int mediaRow);
    Q_INVOKABLE bool useForAllScriptures(int mediaRow);
    Q_INVOKABLE bool clearBackgroundForAll(const QString &kind); // "song" or "scripture"
    Q_INVOKABLE QString backgroundForAll(const QString &kind) const; // its name, or ""
    bool setThemeBackground(core::data::ThemeTarget target, const QJsonObject &background);
    static bool isScriptureWindowItem(const ItemView &item);
    Q_INVOKABLE bool clearItemBackground();
    // The selected item's text bigger (+1) or smaller (-1), 10% a step
    // (50% to 200%), or back to as fitted (0); kept with the song. A live
    // slide changes at once.
    Q_INVOKABLE bool changeTextSize(int step);
    // Quick fix of one slide's words from the slide grid (a typo spotted in
    // the service): its text with inline chords, and saving it. Plain text
    // slides only (videos, pictures and editor-made slides open the editor).
    // A live slide shows the new words at once.
    Q_INVOKABLE QString slideTextForEdit(int index) const;
    Q_INVOKABLE bool editSlideText(int index, const QString &text);
    // A picture or video (looping, silent) as the Logo (F6), kept for next
    // time; resetLogo goes back to Lumen's own.
    Q_INVOKABLE bool useAsLogo(int row);
    Q_INVOKABLE void resetLogo();
    void setLogoMedia(const QString &path); // at start-up: the one kept
    QString logoMedia() const { return m_logoMedia; }
    // Takes a video or picture out of the library (and its plans); the file
    // stays on disk.
    Q_INVOKABLE bool removeMedia(int row);
    // A song out of the library, and out of the plans it is in (Undo puts it
    // back). What is on screen stays: a removed song that is live stays up,
    // with its slides, until something else goes live. Not in Edit mode.
    Q_INVOKABLE bool removeSong(int row);
    Q_INVOKABLE bool addMediaToPlan(int row);
    // Turns on the Presentations tab (batch 10).
    void attachPresentations(PresentationLibrary &decks, DeckImporter::Options options = {});
    // Draws the slides on another thread (an office conversion can take a
    // while); decksImported() follows. Returns false if an import is running.
    Q_INVOKABLE bool importPresentations(const QList<QUrl> &urls);
    Q_INVOKABLE bool showDeck(int row); // in the slide grid, ready to send live
    Q_INVOKABLE bool addDeckToPlan(int row);
    // Plans (batch 11). Each change is saved at once.
    Q_INVOKABLE void refreshSavedPlans();
    // The language changed: words made here are made again.
    void refreshTexts();
    Q_INVOKABLE bool newPlan(const QString &name);
    Q_INVOKABLE bool openPlan(int row);       // in savedPlans
    bool openPlanById(const QString &planId);
    Q_INVOKABLE bool duplicatePlan();         // the open plan, dated today
    Q_INVOKABLE bool renamePlan(const QString &name);
    Q_INVOKABLE bool deletePlan(int row);     // in savedPlans
    Q_INVOKABLE bool deleteCurrentPlan();     // the open plan (its songs stay in the library)
    Q_INVOKABLE bool addHeader(const QString &text); // after the selected item
    Q_INVOKABLE bool removeItem(int index);
    Q_INVOKABLE bool moveItem(int from, int to);
    // Dropped on the plan: a library song ("song"), video or picture
    // ("media") or presentation ("deck"), put in at position `at` (the end
    // if out of range).
    Q_INVOKABLE bool addToPlanAt(const QString &source, int row, int at);
    Q_INVOKABLE bool setItemNotes(int index, const QString &notes);
    // Undo the last change to the open plan (an item added, removed or
    // moved, a header, notes): up to 30 steps, until another plan opens.
    Q_INVOKABLE bool undoPlanChange();
    Q_INVOKABLE bool redoPlanChange();
    // A plan change made outside this class: nothing is left to redo.
    void forgetPlanRedo() { m_planRedo.clear(); }
    // Ctrl+Z: a removal made since the plan last changed, else the plan.
    Q_INVOKABLE bool undoLast();
    // Keeps what was removed from the library so it can be put back.
    // `action` names it in the Undo tip ("remove theme Warm").
    void addRemoval(core::data::RemovedRows rows, const QString &notice, const QString &action,
                    const QStringList &thumbnails = {});
    Q_INVOKABLE bool undoRemoval();
    // The Undo bar closed or its time is up: the removals are final.
    Q_INVOKABLE void dismissRemovals();
    void setRemovalWindow(int milliseconds) { m_removalTimer.setInterval(milliseconds); }
    // A library song into or out of a collection (a new name makes one).
    Q_INVOKABLE bool setSongInCollection(int row, const QString &name, bool in);
    Q_INVOKABLE QStringList collectionsOfSong(int row) const;
    // A library song shown with the same song in another language under it
    // (each slide: its lines, then the paired song's matching lines).
    Q_INVOKABLE QString secondLanguageOf(int row) const;           // the paired song's title, or empty
    Q_INVOKABLE bool setSecondLanguage(int row, const QString &pairedId); // empty: on its own again
    Q_INVOKABLE QVariantList songsToPair(int row, const QString &query) const; // [{id, title, author}]
    // Find and replace in every song's words: [{presentationId, title,
    // count, sample}], then replace in the songs chosen (how many places).
    Q_INVOKABLE QVariantList findInLyrics(const QString &text, bool matchCase, bool wholeWords) const;
    Q_INVOKABLE int replaceInLyrics(const QStringList &presentationIds, const QString &text, const QString &with,
                                    bool matchCase, bool wholeWords);
    // A picture or video dropped on a plan item: that item's own background.
    Q_INVOKABLE bool setItemBackgroundAt(int index, int mediaRow);
    // A live camera (a webcam, a capture card) as the background, by name;
    // the cameras this computer has, when asked.
    Q_INVOKABLE QStringList cameras() const;
    Q_INVOKABLE bool useCameraAsBackground(const QString &name);
    // A network camera (RTSP, HTTP, SRT...) on this network as the
    // background, by its address; addresses outside the local network are
    // refused (Lumen uses no internet). Used ones are offered again.
    Q_INVOKABLE bool useStreamAsBackground(const QString &address);
    Q_PROPERTY(QStringList recentStreams READ recentStreams NOTIFY stateChanged)
    QStringList recentStreams() const;
    Q_PROPERTY(QString streamProblem READ streamProblem NOTIFY stateChanged)
    QString streamProblem() const { return m_streamProblem; }
    // rtsp://, http:// ... to a local-network address.
    static bool isLocalStream(const QString &address, QString *why = nullptr);
    // A camera is the background now; Stop camera takes it off (the
    // item's own or theme background comes back with the next slide).
    Q_PROPERTY(bool cameraBackground READ cameraBackground NOTIFY stateChanged)
    bool cameraBackground() const;
    Q_INVOKABLE void stopCamera();
    // Live camera input (setting advanced/liveCameraInput, off by default):
    // a camera shown Live on the Media layer (over the background, under the
    // words) by the render process. With the setting off none of this shows
    // and showCameraLive refuses. No such camera: false, and
    // liveCameraMessage says so (never a crash, never another camera).
    Q_PROPERTY(bool liveCameraInput READ liveCameraInput WRITE setLiveCameraInput NOTIFY liveCameraChanged)
    bool liveCameraInput() const { return m_liveCameraInput; }
    void setLiveCameraInput(bool on);
    Q_PROPERTY(bool liveCameraShown READ liveCameraShown NOTIFY stateChanged)
    bool liveCameraShown() const;
    Q_PROPERTY(QString liveCameraMessage READ liveCameraMessage NOTIFY liveCameraChanged)
    QString liveCameraMessage() const { return m_liveCameraMessage; }
    Q_INVOKABLE bool showCameraLive(const QString &name);
    Q_INVOKABLE void stopCameraLive();
    Q_INVOKABLE bool exportPlan(const QUrl &file);
    // A .lumen file, or a service order made elsewhere (planimport.h:
    // OpenLP .osz/.osj, a .txt or .csv list): a new plan, its songs matched
    // in the library by title, its scripture looked up; what is not found
    // becomes a header and is named in the plan's message line.
    Q_INVOKABLE bool importPlan(const QUrl &file);
    bool importPlanFile(const QString &path) { return importPlan(QUrl::fromLocalFile(path)); }
    // Scripture for imported plans: adds the passage a reference names to
    // the open plan (the scripture controller sets this); false if it is
    // not a reference or not found.
    void setScriptureAdder(std::function<bool(const QString &reference)> adder) { m_scriptureAdder = std::move(adder); }

    // The slide of this item on the screen now, or -1. The item is one made
    // outside the plan (a passage in the Scripture window); its slides must
    // be laid out as the ones sent.
    int liveSlideOf(const ItemView &item) const;
    // Is this item, laid out so, the one in the slide grid and Preview?
    bool isShown(const ItemView &item) const;
    // The item on air from outside the plan, its slides laid out anew: it
    // takes the old one's place and slide `index` goes on the screen. The
    // main window stays on what it was showing. False if it is not on air
    // (or in Edit, which never changes the screen).
    bool resendLive(ItemView item, int index);
    // Preview (what Next sends) is this slide of the item in the grid,
    // until something goes live or another item is picked.
    Q_INVOKABLE bool previewSlideAt(int index);
    // Called by Next on the last slide of a passage from the Scripture
    // window ("Keep reading"); true if it put a further slide on the screen.
    void setPassageContinuer(std::function<bool(const ItemView &live)> continuer)
    {
        m_passageContinuer = std::move(continuer);
    }

    // Plan templates (planstore.h): the open plan's items saved under a
    // name, and new plans made from them.
    Q_INVOKABLE void refreshTemplates();
    Q_INVOKABLE bool saveAsTemplate(const QString &name);
    Q_INVOKABLE bool newFromTemplate(int row); // in planTemplates; opens the new plan
    Q_INVOKABLE bool renameTemplate(int row, const QString &name);
    Q_INVOKABLE bool deleteTemplate(int row);
    // An item's planned length ("5", "4:30", "5 min"; empty: none), for the
    // run sheet. False if it is not a length.
    Q_INVOKABLE bool setItemLength(int index, const QString &length);
    // What a length being typed means ("1 min 30 s"), for the input's hint.
    Q_INVOKABLE QString lengthHint(const QString &length) const;
    Q_INVOKABLE QString itemLength(int index) const;
    // The run sheet (planprint.h) as "pdf" or "text" to `file`. startTime:
    // "10:30" or empty. A PDF then opens to print.
    Q_INVOKABLE bool exportRunSheet(const QUrl &file, const QString &format, const QString &startTime);
    bool exportRunSheetTo(const QString &path, const QString &format, const QString &startTime = {})
    {
        return exportRunSheet(QUrl::fromLocalFile(path), format, startTime);
    }

    // Backups: where they go, and where imported media is copied.
    void attachBackups(Backups &backups, const QString &libraryPath, const QString &importFolder);
    Q_INVOKABLE bool backUpNow();
    void refreshBackups();
    // Records the restore and asks the app to restart (restartRequested).
    Q_INVOKABLE bool restoreBackup(int row);
    // What the open library holds now ("12 items · 2 plans"), to compare
    // with a backup before restoring it.
    Q_INVOKABLE QString currentLibraryContents() const;
    static QString libraryContents(const QString &path);

    // Which plan and item are open, saved every 30 seconds and on each
    // change of plan (in "<library>.session.json"), so a restart after a
    // crash reopens them.
    void saveSession();
    // Reopens the saved plan and item; false if there is none.
    bool restoreSession();

    // The video Space would send next, if any (the renderer preloads it).
    QString previewVideo() const;
    QString planName() const;
    QString planDetail() const;
    int currentItem() const { return m_current; }
    QString itemTitle() const;
    QString itemDetail() const;
    QVariantList arrangement() const;
    int liveItem() const { return m_onAir ? m_positionItem : -1; }
    bool onAir() const { return m_onAir; }
    int liveSlide() const;
    int previewSlide() const;
    int selectedSlide() const { return m_selected; }
    QString liveText() const;
    QString previewText() const;
    QString liveLabel() const;
    QString liveNotes() const;
    QString itemNotes() const;
    bool canEditItemNotes() const;
    Q_INVOKABLE bool setSelectedItemNotes(const QString &notes);
    static QString notesOf(const ItemView &view, const SlideView &slide);
    QVariantMap previewStyle() const;
    QString previewFooter() const;
    QColor previewBackground() const;
    QVariantMap liveStyle() const;
    QString liveFooter() const;
    QColor liveBackground() const;
    QVariantMap liveBackgroundContent() const;
    QVariantMap liveMediaContent() const;
    QVariantMap liveProps() const;
    QVariantMap previewBackgroundContent() const;
    // A layer's content as the operator's frames draw it (see above).
    static QVariantMap frameContent(const core::show::Content &content);
    QVariantList layers() const;
    bool logoOn() const { return m_show.scene().logo; }
    bool blackOn() const { return m_show.scene().black; }
    bool outputConnected() const { return m_outputConnected; }
    QString mode() const { return m_editMode ? QStringLiteral("edit") : QStringLiteral("show"); }
    void setMode(const QString &mode);
    bool editAvailable() const { return m_editAvailable; }
    bool libraryAvailable() const { return m_songs != nullptr; }
    core::songs::SongLibrary *songLibrary() const { return m_songs; }
    // The open plan's items (null with no plan), for the pre-service check.
    const std::vector<ItemView> *planItems() const { return m_plan ? &m_plan->items : nullptr; }
    int planCount() const { return m_plan ? int(m_plan->items.size()) : 0; }
    const ItemView *selectedView() const { return item(m_current); } // the item shown in the grid
    const ItemView *planItemView(int index) const { return index >= 0 ? item(index) : nullptr; }
    // CCLI reporting: the songs shown live in the last `months` months (0:
    // all), as a CSV file. Says how many in the plan's message line.
    Q_INVOKABLE bool exportSongUsage(const QUrl &file, int months);
    // The open plan on paper, as a PDF: "order" (order of service),
    // "lyrics" or "chords" (chord charts). Then opens it to print.
    Q_INVOKABLE bool printPlan(const QUrl &file, const QString &what);
    int selectedSong() const { return m_selectedSong; }
    int chosenSong() const { return m_chosenSong; }
    QVariantMap libraryPreview() const { return m_libraryPreview; }
    int songTotal() const;
    int songSortColumn() const { return m_songSortColumn; }
    bool songSortDescending() const { return m_songSortDescending; }
    // Click on a column header: sorts by it, again to reverse.
    Q_INVOKABLE void sortSongsBy(int column);
    // Previews a library item beside the table (kind "song", "media" or
    // "deck"; the row in that list) without touching Preview or Live.
    // A song row is also the chosen one (Edit words, Collections).
    Q_INVOKABLE bool previewLibraryItem(const QString &kind, int row);
    QString importSummary() const { return m_importSummary; }
    QString importDetails() const { return m_importDetails; }
    QString importReport() const { return m_importReport; }
    // EasyWorship libraries in a folder, or (none given) where EasyWorship
    // keeps them on this computer: {profile, folder, url, songs}.
    Q_INVOKABLE QVariantList findEasyWorship(const QUrl &folder = {}) const;

    // The song list shows the songs matching query (all songs if empty).
    Q_INVOKABLE void searchSongs(const QString &query);
    // The quick finder (Ctrl+K, quickfind.cpp): songs (title, author, lyrics),
    // media and presentations by name, and plan items matching every word:
    // [{kind: "song" | "media" | "deck" | "plan", id, row, title, detail}],
    // a few of each. Changes nothing.
    Q_INVOKABLE QVariantList quickFind(const QString &query) const;
    // Puts a result in the slide grid and Preview; live: on the screen too
    // (never in Edit mode).
    Q_INVOKABLE bool quickOpen(const QString &kind, const QString &id, int row, bool live);
    Q_INVOKABLE bool quickAdd(const QString &kind, const QString &id);
    // Shows a song from the list in the slide grid, ready to send live,
    // without adding it to the plan.
    Q_INVOKABLE bool showSong(int row);
    // A library song by its id (a remote's choice): in Preview, or live.
    bool showSongById(const QString &presentationId, bool live);
    // Appends a song from the list to the plan (creating today's plan if
    // there is none).
    Q_INVOKABLE bool addSongToPlan(int row);
    // Appends any stored presentation to the plan (creating today's plan).
    bool addPresentationToPlan(const QString &presentationId);
    // Shows an item that is not in the plan or song list (e.g. a scripture
    // passage) in the slide grid, ready to send live.
    bool showItem(ItemView item);
    // Re-applies themes to every item after a theme changed (what is on
    // screen now is left alone; the next slide sent uses the new look).
    void refreshThemes();
    core::data::Database *database() const { return m_db; }
    // Imports song files and folders; returns the summary line.
    Q_INVOKABLE QString importSongs(const QList<QUrl> &urls);

    Q_INVOKABLE void selectItem(int index);
    // Show mode: sends a slide of the selected item live. Edit mode: selects
    // it for editing and sends nothing.
    Q_INVOKABLE void activateSlide(int index);
    Q_INVOKABLE bool goLive(int index);
    Q_INVOKABLE bool next();
    Q_INVOKABLE bool previous();
    // Page Down / Page Up: the next or previous plan item with slides
    // (headers are skipped). From a library song, scripture or deck: back to
    // the plan, after (or before) the item that was live.
    Q_INVOKABLE void nextItem() { stepItem(1); }
    Q_INVOKABLE void previousItem() { stepItem(-1); }
    Q_INVOKABLE bool jumpToGroup(const QString &labelPrefix);
    Q_INVOKABLE bool jumpToVerse(int number);
    Q_INVOKABLE bool jumpToSection(int number);
    Q_INVOKABLE void clearLayer(const QString &layerName);
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE void toggleLogo();
    Q_INVOKABLE void toggleBlack();

    // Routes a key press through the key map. Returns true if it was used.
    Q_INVOKABLE bool handleKey(int key, int modifiers);

signals:
    void importFinished(); // a library moved over, or failures: show the report
    void loopChanged();
    void libraryPreviewChanged();
    void slideTileWidthChanged();
    void mediaTileWidthChanged();
    void liveVideoPreviewChanged();
    void liveVolumeChanged();
    void liveCameraChanged();
    void transitionChanged();
    void stateChanged();
    void messageOptionsChanged();
    void alertsChanged();
    void scriptureRequested(); // Ctrl+B
    void previewVideoChanged(const QString &path);
    void videoPositionChanged();
    void logoMediaChanged(const QString &path); // to remember it
    void openFileRequested(const QUrl &file);   // in the system's viewer
    // For the outputs: pause, play or seek the video on the Media layer.
    void videoControlRequested(const QString &action, qint64 positionMs);
    void decksImported(const QString &summary);
    void slideSentLive(int index); // a slide of the selected item (cue recording, batch 20)
    void restartRequested();
    void removalUndone();
    void timersTicked();
    void outputToggleRequested(bool on);
    void readingChanged();

private:
    void saveShownChordSetting(const QString &name, int value);
    void stepItem(int direction);
    static constexpr int libraryItem = -2; // m_current when showing a library song
    static constexpr int removedItem = -3; // a song removed from the library while live

    const ItemView *item(int index) const;
    void showSelected();
    void takeScriptureBackground(ItemView &item) const;
    // Identifies an item across plan reloads and library browsing.
    static QString keyOf(const ItemView &item);
    // True if the live position belongs to the item the grid shows.
    bool positionIsSelected() const;
    const ItemView *selected() const { return item(m_current); }
    int firstSlideOfGroupFrom(const std::vector<int> &candidates) const;

    core::show::ShowController &m_show;
    bool m_editAvailable;
    bool m_editMode = false;
    bool m_outputConnected = false;

    core::data::Database *m_db = nullptr;
    core::songs::SongLibrary *m_songs = nullptr;
    std::unique_ptr<UsageLog> m_usage; // songs shown live (CCLI reporting)
    QString m_search;
    int m_selectedSong = -1;
    int m_chosenSong = -1;
    int m_songTotal = -1;
    int m_songSortColumn = -1;
    bool m_songSortDescending = false;
    QVariantMap m_libraryPreview;
    QString m_importSummary;
    QString m_importDetails;
    QString m_importReport;
    std::optional<ItemView> m_librarySong;
    std::optional<ItemView> m_removedLive; // see removedItem
    int m_removedAt = -1; // the plan index of the item after it, if it was in the plan
    QString m_transition = QStringLiteral("fade");
    QHash<QString, QString> m_videoErrors; // local path -> why the output could not play it
    QString m_livePath; // the video the last status was about
    QString m_remoteScreen;
    QString m_remoteScreenProblem;
    QString m_logoMedia;
    QTimer m_advanceTimer; // auto-advance of the live item
    QTimer m_loopStopTimer; // the loop's "stop at" time of day
    QTimer m_loopTick;      // once a second while looping: "next in 5 s"
    bool m_loopOn = false;  // the live item is looping (see loopRunning())
    bool m_loopWaitsForVideo = false;
    void stopLoopAt(); // its time came
    void updateLoopMeta(const QString &key, const QJsonValue &value);
    // Reading auto-advance (scripture).
    QTimer m_readingTimer;
    QElapsedTimer m_readingClock; // since the slide's time (re)started
    bool m_readingOn = false;
    bool m_readingPaused = false;
    bool m_readingStep = false; // going live by auto-advance, not the operator
    int m_readingPace = 0;
    int m_readingIntervalMs = 0; // the current slide's time
    int m_readingDoneMs = 0;     // of it, before a pause
    int m_readingTestMs = 0;
    void readingNext();
    void scheduleReading(int doneMs = 0);
    // goLive's work for any item: the selected one, or (auto-advance) the
    // one on air while another is selected.
    bool goLiveFrom(const ItemView &view, int itemIndex, int index);
    const ItemView *liveView() const; // the item on air, if it is still there
    void advanceLive();
    int m_chosenPreview = -1; // see previewSlideAt
    QString m_chosenKey;
    std::function<bool(const ItemView &)> m_passageContinuer;
    void restartAdvance(const ItemView &view);
    bool videoEnded() const; // the loop's video has played to its end
    qint64 m_livePositionMs = 0;
    qint64 m_liveDurationMs = 0;
    bool m_livePlaying = false;
    QString problemFor(const QString &path) const;
    int m_transitionMs = 600;
    bool setPresentationBackground(const QJsonObject &background);
    bool setPresentationMeta(const QString &key, const QJsonValue &value); // removed if undefined
    int m_slideTileWidth = 200;
    bool m_liveVideoPreview = true;
    double m_liveVolume = 1.0;
    bool m_liveCameraInput = false;
    QString m_liveCameraMessage;
    int m_mediaTileWidth = 168;
    // Plan undo and redo: the plan's items before (undo) or after (redo) each
    // change, and what the change was.
    struct PlanStep
    {
        QString planId;
        std::vector<core::data::PlanItem> items;
        QString label;
    };
    std::vector<PlanStep> m_planUndo;
    std::vector<PlanStep> m_planRedo;
    int m_planSerial = 0; // counts plan changes
    struct Removal
    {
        core::data::RemovedRows rows;
        QString notice;
        QString action;
        QStringList thumbnails;
        int planSerial = 0;
        QString songId; // a song removal
        QString liveKey; // and the song's position key, if it was live then
    };
    std::vector<Removal> m_removals;
    QTimer m_removalTimer;
    bool m_undoGrouped = false;
    QString m_songCollection;
    QString m_streamProblem; // inside one change made of several (add, then move)
    void rememberPlan(const QString &label = {});
    // The song list and the plan again after a song was removed or put back,
    // keeping `current` (or, for a plan item, the item with `key`) shown.
    void reloadSongsAndPlan(int current, const QString &key);
    bool stepPlan(std::vector<PlanStep> &from, std::vector<PlanStep> &to, const QString &failed);
    QString itemTitle(int index) const;
    void applyTransition();
    // The Live panel's choice, and a slide's own over it.
    core::show::Transition liveTransition() const;
    core::show::Transition slideTransition(const SlideView &slide) const;

    std::optional<PlanView> m_plan;
    int m_current = -1;
    int m_selected = 0;

    // The slide last sent live (kept after Clear Slide, so Space carries on).
    int m_positionItem = -1;
    QString m_positionKey; // which item that was (the grid slot may change)
    int m_positionSlide = -1;
    QString m_positionLabel; // "Verse 2 · slide 3", fixed when it went live
    bool m_onAir = false;

    KeyMap m_keys;
    bool m_versePending = false;
    QTimer m_verseTimeout;

    void refreshMedia();
    void refreshDecks();
    void reloadPlan(int select);
    QList<QVariantMap> planRows() const;
    bool planFailed(const core::Status &status, const QString &what);
    QString backupKindText(Backups::Kind kind) const;

    QString m_planMessage;
    TimerSource m_timerSource;
    QTimer m_timerTick;
    QStringList m_recentMessages;
    void alertStep();
    void alertHide();
    QStringList m_alerts;
    QTimer m_alertTimer;
    bool m_alertOn = false;
    int m_alertShown = 0;
    int m_alertShowMs = 0;
    int m_alertGapMs = 0;
    // messageOptions, read from the settings once and written through (kept
    // for the session even where settings cannot be saved).
    mutable QVariantMap m_messageOptions;
    Backups *m_backups = nullptr;
    QString m_libraryPath;
    QString m_importFolder;
    QTimer m_sessionTimer;
    RowModel m_savedPlansModel{{"planId", "name", "date", "items", "open"}};
    RowModel m_templatesModel{{"templateId", "name", "items"}};
    std::function<bool(const QString &)> m_scriptureAdder;
    bool importPlanList(const QString &path);
    RowModel m_backupModel{{"path", "made", "size", "contents", "kind"}};

    PresentationLibrary *m_decks = nullptr;
    DeckImporter::Options m_deckOptions;
    int m_selectedDeck = -1;
    QString m_deckSummary;
    QString m_deckDetails;
    bool m_decksBusy = false;
    void updatePreviewVideo();

    MediaLibrary *m_mediaLibrary = nullptr;
    int m_selectedMedia = -1;
    QString m_mediaSummary;
    QString m_previewVideo;
    // The operator chose a background (e.g. a motion loop); themes leave it.
    bool m_manualBackground = false;
    core::show::Content m_itemBackground; // the background the last item or theme brought

    RowModel m_planModel{{"kind", "title", "subtitle", "notes", "header", "length"}};
    RowModel m_mediaModel{{"title", "kind", "duration", "thumbnail", "presentationId", "path", "loop", "fit", "missing"}};
    RowModel m_deckModel{{"title", "slides", "thumbnail", "presentationId", "method"}};
    RowModel m_slideModel{{"group", "colour", "text", "thumbnail", "elements"}};
    RowModel m_songModel{{"title", "author", "copyright", "key", "presentationId"}};
};

} // namespace lumen::app
