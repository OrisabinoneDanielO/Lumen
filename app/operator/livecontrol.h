#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

namespace lumen::app {

class OperatorController;
class ScriptureController;

// The live actions other devices can ask for (batch 19): the phone remote
// (HTTP), OSC and MIDI all come through here, so they do exactly what the
// keyboard and the window do (and, like them, never send anything live in
// Edit mode).
//
// Commands (with arguments in a JSON object):
//   next, previous, nextItem, previousItem
//   item {"index"}         select a plan item (0-based)
//   slide {"index"}        send a slide of the selected item live
//   section {"number"}     the Nth section (1-based), as the number keys
//   group {"label"}        the next section starting with a label, e.g. "Chorus"
//   clear {"layer"}        background, slide, props, messages
//   clearAll, logo, black
//   message {"text"}, hideMessage
//   song {"id", "show": bool, "addToPlan": bool}
//                          a library song in Preview, on the screen, or into the plan
//   scripture {"reference", "show": bool, "translation": index}
//                          a passage in Preview, or on the screen (show)
class LiveControl : public QObject
{
    Q_OBJECT

public:
    explicit LiveControl(OperatorController &op, QObject *parent = nullptr);

    static QStringList commands();

    // Runs a command; false (with *error) if it is unknown or did nothing.
    bool run(const QString &command, const QJsonObject &arguments = {}, QString *error = nullptr);

    // What a remote shows: the plan, the selected item's slides, what is
    // live and what is next.
    QJsonObject state() const;

    // The Bibles, for scripture from a remote (none: those commands refuse).
    void setScripture(ScriptureController *scripture) { m_scripture = scripture; }
    // A reference's verses or a word search (ScriptureController::find).
    QJsonObject findScripture(const QString &text, int translation) const;
    // Library songs whose title, words or author match (all when empty):
    // [{id, title, author}], at most 40.
    QJsonArray findSongs(const QString &query) const;
    // The translations to choose from: [{index, abbreviation, title, language}].
    QJsonArray translations() const;

signals:
    // A command came from a device (for the operator's status line).
    void ran(const QString &command, const QString &from);

private:
    OperatorController &m_op;
    ScriptureController *m_scripture = nullptr;
};

} // namespace lumen::app
