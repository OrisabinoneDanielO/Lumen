#pragma once

#include "rowmodel.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>

#include <functional>

namespace lumen::app {

class OperatorController;
class TimerController;

// The stage display (batch 13): what the musicians and the speaker see on a
// confidence monitor. It runs in a render process of its own
// (lumen-render --stage), so it can never disturb the audience output.
//
// This keeps the stage state (see protocol.h) up to date from the operator
// window and the timers, adds the chosen layout and the message to the stage,
// and sends it whenever it changes. The clock and timer are counted by the
// stage renderer.
class StageController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *layouts READ layouts CONSTANT)
    Q_PROPERTY(int layout READ layout WRITE setLayout NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool showProps READ showProps WRITE setShowProps NOTIFY changed)
    Q_PROPERTY(bool showBugs READ showBugs WRITE setShowBugs NOTIFY changed)
    Q_PROPERTY(bool showChords READ showChords WRITE setShowChords NOTIFY changed)
    // Custom layouts (0.4): the layout being edited (rows: elementId, name, on, px, py,
    // pw, ph; places in per cent of the screen) and the selected layout's key.
    Q_PROPERTY(QObject *draft READ draft CONSTANT)
    Q_PROPERTY(QString layoutKey READ layoutKey WRITE setLayoutKey NOTIFY changed)
    Q_PROPERTY(bool layoutIsCustom READ layoutIsCustom NOTIFY changed)

public:
    StageController(OperatorController &op, TimerController &timers, QObject *parent = nullptr);
    // The layouts' names in the current language.
    void retranslate();

    QObject *layouts() { return &m_layouts; }
    int layout() const { return m_layout; }
    void setLayout(int index);
    QString message() const { return m_message; }
    bool connected() const { return m_connected; }
    // "Show props on stage": the corner countdown on the output is shown on
    // the stage too (on by default). showBugs adds the corner picture (a
    // logo; off by default).
    bool showProps() const { return m_showProps; }
    void setShowProps(bool on);
    bool showBugs() const { return m_showBugs; }
    void setShowBugs(bool on);
    // Chords above the words on the current and next slide (off by default;
    // the Band layout always has them). Never on an audience output.
    bool showChords() const { return m_showChords; }
    void setShowChords(bool on);

    // The elements a custom layout is made of, in order.
    static QStringList elementIds();
    QString layoutKey() const;
    void setLayoutKey(const QString &key); // an unknown key is ignored
    bool layoutIsCustom() const;

    // The layout editor. startDraft copies the selected layout's elements;
    // the others change the copy; saveDraft stores it under a name (a name
    // already used is replaced), selects it and returns false when the name
    // is empty or nothing is shown. deleteLayout removes a custom layout
    // (not a built-in one); the stage goes back to Default.
    QObject *draft() { return &m_draft; }
    Q_INVOKABLE void startDraft();
    Q_INVOKABLE void setDraftShown(const QString &id, bool shown);
    Q_INVOKABLE void setDraftPlace(const QString &id, int x, int y, int w, int h);
    Q_INVOKABLE bool saveDraft(const QString &name);
    Q_INVOKABLE bool deleteLayout(int index);
    // The custom layouts as JSON ([{name, elements: [{id, x, y, w, h}]}]),
    // kept in the settings by the app; set before the first layout is chosen.
    QByteArray customLayoutsJson() const;
    void setCustomLayoutsJson(const QByteArray &json);

    // A note to the stage only ("Repeat the last verse"); the audience
    // never sees it.
    Q_INVOKABLE bool showMessage(const QString &text);
    Q_INVOKABLE void clearMessage();
    // The toolbar's Stage light: asks for the stage output on or off.
    Q_INVOKABLE void toggle() { emit toggleRequested(!m_connected); }

    // Where the state goes (the stage renderer's link), and whether it is up.
    void setSender(std::function<void(const QJsonObject &)> sender);
    void setConnected(bool connected);

    QJsonObject state() const;

signals:
    void changed();
    void toggleRequested(bool on);
    // The custom layouts changed (to be saved).
    void customLayoutsChanged();

private:
    static bool elementsShow(const QJsonArray &elements, const QString &id);
    void push();
    void rebuildRows();
    QJsonArray elementsOf(const QString &key) const;
    void publishDraft();

    OperatorController &m_op;
    TimerController &m_timers;
    RowModel m_layouts{{"name", "key", "description", "custom"}};
    RowModel m_draft{{"elementId", "name", "on", "px", "py", "pw", "ph"}};
    QJsonArray m_custom;      // [{name, elements}]
    QJsonArray m_draftElements; // [{id, on, x, y, w, h}]
    int m_layout = 0;
    QString m_message;
    bool m_connected = false;
    bool m_showProps = true;
    bool m_showBugs = false;
    bool m_showChords = false;
    std::function<void(const QJsonObject &)> m_sender;
    QJsonObject m_sent;
};

} // namespace lumen::app
