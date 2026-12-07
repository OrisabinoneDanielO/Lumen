#pragma once

// Messages between the operator UI and the render process (lumen-render).
//
// Each message is one line of compact JSON over a local socket that only the
// same user can open. Every request gets exactly one reply line, in order. A
// request may carry an "id", which its reply echoes.
//
// (Examples show v2; the current version is protocolVersion.)
//   {"v":2,"cmd":"scene","scene":{...}}  -> {"v":2,"ok":true}
//       The whole on-air scene (lumen/core/show/scene.h). Snapshots with a
//       sequence lower than the one on screen are refused as stale.
//   {"v":2,"cmd":"getScene"}  -> {"v":2,"ok":true,"scene":{...}}
//   {"v":2,"cmd":"status"}    -> {"v":2,"ok":true,"frames":123,"pid":4567,
//                                 "presentedSequence":12}  (scene in the last frame)
//   {"v":2,"cmd":"quit"}      -> {"v":2,"ok":true}, then the renderer exits
//   {"v":10,"cmd":"identify","identify":{"number":2,"name":"DELL U2720Q","role":"Main output"}}
//       shows a large label naming this screen above everything ({}: hides it)
//   {"v":10,"cmd":"screen","index":2}  -> moves the window, fullscreen, to that
//       screen (or {"windowed":true}: a window on the operator's screen)
//   {"v":14,"cmd":"overscan","percent":2.5}  -> insets the picture (0 to 5)
//   {"v":4,"cmd":"preload","video":"/path"}  -> opens a video ahead of use
//       (the item in Preview), so it starts at once when sent live
//   "status" also reports "video": {frames, dropped, loops, stalls,
//       maxGapMs, gpuFrames, startMs, starts, playing} for the videos on screen
//   and "timing": {tickMaxGapMs, tickStalls, swapMaxGapMs, swapStalls}: gaps
//       over 100 ms in the render process's own main loop and frame swaps
//   Only with --test-mode:
//   {"v":2,"cmd":"grab","path":"/tmp/f.png"}
//   {"v":2,"cmd":"clock","mode":"manual"|"real"}
//   {"v":2,"cmd":"clock","advanceMs":250}   (manual clock only)
//   {"v":5,"cmd":"clock","wallMs":1795440000000}  sets the wall clock timers use (test mode)
//
// Failures reply {"v":2,"ok":false,"error":"..."}. If the UI disconnects
// without "quit" (for example it crashed), the renderer keeps showing the
// last frame and finishes any fade in progress.

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <optional>

namespace lumen::core::render {

// v3 (batch 8): text content may carry a theme style and a footer.
// v4 (batch 9): video content; "preload"; video statistics in "status".
// v5 (batch 12): timer content; "clock" takes "wallMs".
// v6 (batch 13): stage displays (lumen-render --stage): "stage" with the
//     stage state; "texts" (test mode); "status" reports "kind" and "screen".
// v7 (batch 15): stream outputs (lumen-render --stream): "status" kind
//     "stream" and "stream" (where its frames go).
// v8 (batch 16): composed content (positioned elements from the editor).
// v9 (batch 20): cued content (slides following a backing track); "status"
//     reports "timeline".
// v10: the screen setup: "identify" labels and "screen" moves an output;
//     "status" reports "identify". Cued content may follow MIDI timecode
//     ("source": "mtc", "mtcDevice", "mtcStart"); its status reports
//     "timecode".
// v11: video trim ("trimInMs", "trimOutMs"); "video" pauses, plays or seeks
//     the video on the Media layer ("action": "pause" | "play" | "seek",
//     "positionMs"); "status" reports "videoPosition" ({"path",
//     "positionMs", "durationMs", "playing"}, or empty).
// v12: sound beside the slides: the scene's "audio" (a video content of an
//     audio file, or empty), played by the audience output only.
// v13: pictures and videos say how they fill the screen ("fit": "fit" | "fill"
//     | "stretch"); composed text slides may say how they were laid out
//     ("layout", on the first element) to be laid out again for the output.
// v14: "overscan" ({"percent": 0 to 5}) insets the whole picture of an
//     audience output or stage display by that share of each side (TVs that
//     crop the edges of HDMI); "status" reports "overscan" (per cent).
// v15: timers may count down to a date and time ("mode":
//     "countdownToDateTime", days shown in front, optional "finishText");
//     props may carry a "countdown" (a corner countdown: picture, heading
//     and a live timer).
// v16: props may carry a "centre" (a centre text: a heading and some text
//     in a box centred across the screen); a text on the Messages layer may
//     carry its look in "style": "place" ("top" | "bottom"), "textSize"
//     ("s" | "m" | "l"), "textColour", "boxColour", "boxOpacity" (0 to 100)
//     and, for a ticker, "speed" ("slow" | "normal" | "fast").
// v17: a corner picture ("bug") may give its "size" as "s" | "m" | "l"
//     (8, 12 or 18% of the height) as well as a fraction of the height.
//     Props may carry a "fullScreen" card instead of the other parts: a
//     centre text's "heading" and "text" over a lower third's "line1",
//     "line2" and "logo", centred over a scrim ("boxColour", "boxOpacity";
//     colours "titleColour", "textColour", "nameColour", "roleColour").
// v18: more transition kinds in a layer's "transition": "pushLeft",
//     "pushDown", "wipeLeft", "wipeUp", "wipeDown", "dipBlack", "dipWhite",
//     "zoomOut", "slideOver" (the older kinds are unchanged).
// v19: text content may carry "emphasis": spans over its words, each
//     {"start", "length", "bold", "underline", "colour": "#RRGGBB"}
//     (lumen/core/show/emphasis.h), drawn bold, underlined or coloured; the
//     stage state may carry "nowEmphasis" (the same spans over "now").
// v20: a prop part may carry "layout" {"x", "y", "w"} (its top-left and
//     width as shares of the output; drawn there instead of its preset
//     place), "scale" (0.5 to 2) and "stayPut" (never steps aside from
//     the words).
inline constexpr int protocolVersion = 20;

// Longest line either side accepts, to bound memory use.
inline constexpr qsizetype maxLineBytes = 1024 * 1024;

// Adds the protocol version and encodes the message as one line.
QByteArray encode(QJsonObject message);

// Parses one line (with or without the trailing newline). Returns nothing if
// it is not a JSON object.
std::optional<QJsonObject> decode(const QByteArray &line);

// Replies.
QJsonObject okReply(QJsonObject fields = {});
QJsonObject errorReply(const QString &message);

// Local socket name for this user's renderer.
QString defaultServerName();

} // namespace lumen::core::render
