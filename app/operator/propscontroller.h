#pragma once

#include "rowmodel.h"

#include "lumen/core/data/database.h"
#include "lumen/core/data/entities.h"

#include <QObject>
#include <QUrl>

namespace lumen::core::show {
class ShowController;
struct Scene;
}

namespace lumen::app {

class TimerController;

// Props (batch 14): overlays on the Props layer that stay up while slides
// change: a lower third (a name and a title, e.g. for the speaker) and a bug
// (a logo in a corner), and a corner countdown (a picture, a heading and a
// live timer, e.g. "Countdown to the New Year"). One of each can be up at a
// time, shown and hidden independently; Clear Props (F3) and Clear All take both down, and nothing
// else touches them.
//
// The props themselves are kept in the library; what is up is read back from
// the scene, so this always agrees with the output.
class PropsController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *props READ props CONSTANT)
    // Why the last add did nothing; empty after one that worked.
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    // The timers a corner countdown can show: [{"id", "name", "mode"}].
    Q_PROPERTY(QVariantList timerChoices READ timerChoices NOTIFY timerChoicesChanged)
    // Full screen (2026-12-03): a centre text and a lower third together as
    // one card over the whole picture. canFullScreen: there is one of each;
    // fullScreenShown: the card is up.
    Q_PROPERTY(bool canFullScreen READ canFullScreen NOTIFY fullScreenChanged)
    Q_PROPERTY(bool fullScreenShown READ fullScreenShown NOTIFY fullScreenChanged)

public:
    explicit PropsController(core::show::ShowController &show, QObject *parent = nullptr);

    void attach(core::data::Database &db);
    // Where corner pictures are copied when added, so moving or deleting
    // the original does not break a prop; empty: the original is used.
    void setPictureFolder(const QString &folder) { m_pictureFolder = folder; }
    QObject *props() { return &m_model; }
    // Where corner countdowns find their timers; their time on the output
    // follows the timer (started, paused, reset) at once.
    void setTimers(TimerController *timers);
    QVariantList timerChoices() const;

    Q_INVOKABLE bool show(int row);
    Q_INVOKABLE bool hide(int row);
    Q_INVOKABLE bool toggle(int row);
    // A lower third; returns false if line1 is empty.
    // size "s", "m" or "l"; side "left" or "right"; logo: a picture beside the words (or none).
    Q_INVOKABLE bool addLowerThird(const QString &line1, const QString &line2, const QString &size = QStringLiteral("m"),
                                   const QString &side = QStringLiteral("left"), const QUrl &logo = QUrl());
    Q_INVOKABLE bool setSide(int row, const QString &side);            // a lower third: "left" or "right"
    Q_INVOKABLE bool setCountdownTimer(int row, const QString &timerId); // a corner countdown's timer
    Q_INVOKABLE bool setLogo(int row, const QUrl &logo);      // a lower third's logo; empty: none
    // A prop's words, kept and shown at once if it is up: a lower third's
    // line1 (the name, never empty) and line2 (the title); a centre text's
    // heading (the topic) and text (not both empty); a corner countdown's
    // heading. The prop's name in the list follows (as when it was added).
    Q_INVOKABLE bool setText(int row, const QString &key, const QString &value);
    // Which corner a corner picture or corner countdown sits in (as for addBug).
    Q_INVOKABLE bool setCorner(int row, const QString &corner);
    // Where a centre text sits: "top", "middle" or "bottom".
    Q_INVOKABLE bool setPlace(int row, const QString &place);
    // A new picture for a corner picture (never none) or a corner countdown
    // (empty: none): a file:// URL or a local path, copied as when added.
    Q_INVOKABLE bool setPicture(int row, const QString &picture);
    // A library path or a file:// URL as a file URL (for addBug).
    Q_INVOKABLE QUrl fileUrl(const QString &pathOrUrl) const;
    QString message() const { return m_message; }
    // A corner picture ("bug": a logo in a corner) from a picture file;
    // corner: topLeft, topRight, bottomLeft, bottomRight; size "s", "m" or
    // "l" (8, 12 or 18% of the screen's height; older ones keep a number).
    Q_INVOKABLE bool addBug(const QUrl &image, const QString &corner, const QString &size = QStringLiteral("m"));
    // A corner countdown: a heading ("Countdown to the New Year"), a live
    // timer (a timer's id, see timerChoices) and a picture (optional: a
    // file:// URL or a local path, empty for none), in a corner (as for
    // addBug), size "s", "m" or "l". Returns false (and says why in
    // message) if there is no timer.
    Q_INVOKABLE bool addCountdown(const QString &heading, const QString &picture, const QString &timerId,
                                  const QString &corner, const QString &size);
    // A centre text: a topic (heading) over some text, in a box centred
    // across the screen; place "top", "middle" or "bottom", size "s", "m"
    // or "l". It can be up with a lower third (bottom left: a centre text at
    // the bottom sits above it), a corner picture and a corner countdown.
    // Returns false (and says why in message) if both are empty.
    Q_INVOKABLE bool addCentre(const QString &heading, const QString &text, const QString &place, const QString &size);
    Q_INVOKABLE bool remove(int row);
    // A prop's colour, kept with it and shown at once if it is up. A lower
    // third has boxColour (the band), accentColour (the bar), textColour
    // (the name) and titleColour (the title); a corner picture has
    // boxColour (a plate behind it, none by default); a corner countdown has
    // boxColour (its plate), titleColour (the heading) and textColour (the
    // time); a centre text has all four (boxColour, accentColour, the
    // bar over it, titleColour, the topic, and textColour, the text).
    // colour: a colour name
    // or #RRGGBB / #AARRGGBB; empty goes back to the default.
    Q_INVOKABLE bool setColour(int row, const QString &key, const QString &colour);
    // How solid a prop's box is: 100 (solid), 75, 50 or 25 percent.
    Q_INVOKABLE bool setBoxOpacity(int row, int percent);
    // S, M or L for any prop (a corner picture too).
    Q_INVOKABLE bool setSize(int row, const QString &size);
    static QStringList colourKeys(core::data::PropKind kind);

    // Full screen: the sermon (a centre text's topic and text) first, then
    // the minister (a lower third's name, title and logo), centred and bold
    // over a darkening scrim, the background still showing through. It uses
    // the centre text and lower third that are up, else the first of each in
    // the list, and replaces the props that were up; hiding it puts those
    // back. Clear Props takes it down; showing any prop ends it.
    bool canFullScreen() const;
    bool fullScreenShown() const;
    Q_INVOKABLE bool showFullScreen();
    Q_INVOKABLE bool hideFullScreen();
    Q_INVOKABLE bool toggleFullScreen() { return fullScreenShown() ? hideFullScreen() : showFullScreen(); }

signals:
    void messageChanged();
    void timerChoicesChanged();
    void fullScreenChanged();

private:
    bool store(const core::data::Prop &prop);
    QJsonObject lowerThirdData(const QString &line1, const QString &line2, const QString &size, const QString &side,
                               const QUrl &logo) const;
    void load();
    void refresh();
    QJsonObject partFor(const core::data::Prop &prop) const;
    static QString partName(core::data::PropKind kind);
    QString copyPicture(const QString &path) const;
    void timersChanged(); // a timer started, paused, was added or removed
    QString timerName(const QString &id) const;
    static QString localPath(const QString &pathOrUrl);
    bool fail(const QString &why);

    core::show::ShowController &m_show;
    core::data::Database *m_db = nullptr;
    QString m_pictureFolder;
    TimerController *m_timers = nullptr;
    std::vector<core::data::Prop> m_props;
    RowModel m_model{{"name", "kind", "summary", "shown", "textColour", "titleColour", "boxColour", "accentColour", "boxOpacity", "size", "side", "logo", "timerId",
                            "line1", "line2", "heading", "text", "corner", "place", "picture", "propId"}};
    QString m_message;
    QJsonObject m_beforeFullScreen; // the props up before the card, put back after it
    QJsonObject fullScreenPart(const QString &centreId, const QString &lowerId) const;
    int pick(core::data::PropKind kind) const;
};

} // namespace lumen::app
