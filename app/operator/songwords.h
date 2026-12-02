#pragma once

#include "lumen/core/data/database.h"
#include "lumen/core/result.h"
#include "lumen/core/show/textstyle.h"
#include "lumen/core/songs/songwords.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

namespace lumen::app {

class OperatorController;

// The song words dialog (design/mockups/SongWords.html): a new song typed or
// pasted in, or an existing song's words edited, with the parts Lumen reads
// shown beside the words and a live preview of each slide in the song's
// theme. Slide design (boxes, pictures, timing) stays in Edit mode.
//
// The words are read by the plain-text importer's rules and split into
// slides as the library stores them (core/songs/songwords.h), so what the
// preview shows is what Save stores. Toolbar changes (font, size, bold,
// italic, alignment, background) are this song's own look, kept in its
// metadata ("style", "background") over its theme; Use theme look clears
// them. Saved songs credit themselves on the first and last slide only
// ("creditSlides": "firstLast").
class SongWordsController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(bool editing READ editing NOTIFY openChanged) // false: a new song
    Q_PROPERTY(QString presentationId READ presentationId NOTIFY openChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY detailsChanged)
    Q_PROPERTY(QString author READ author WRITE setAuthor NOTIFY detailsChanged)
    Q_PROPERTY(QString copyright READ copyright WRITE setCopyright NOTIFY detailsChanged)
    Q_PROPERTY(QString ccli READ ccli WRITE setCcli NOTIFY detailsChanged)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    // 2 or 4 lines a slide, or 0: as many as fit the screen.
    Q_PROPERTY(int linesPerSlide READ linesPerSlide WRITE setLinesPerSlide NOTIFY lookChanged)
    Q_PROPERTY(QVariantList themes READ themes NOTIFY openChanged) // [{id, name}]
    Q_PROPERTY(int theme READ theme WRITE setTheme NOTIFY lookChanged)
    // Pictures and videos from the media library: [{name, kind, path, thumbnail}].
    Q_PROPERTY(QVariantList backgrounds READ backgrounds NOTIFY openChanged)
    Q_PROPERTY(int background READ background WRITE setBackground NOTIFY lookChanged) // -1: the theme's
    // What the preview draws behind the words: {colour, image}.
    Q_PROPERTY(QVariantMap backgroundView READ backgroundView NOTIFY lookChanged)
    Q_PROPERTY(QString backgroundName READ backgroundName NOTIFY lookChanged)
    // The look in effect: {font, size, bold, italic, align} and, for each,
    // whether it is the song's own (fontOwn, sizeOwn, ...).
    Q_PROPERTY(QVariantMap look READ look NOTIFY lookChanged)
    Q_PROPERTY(bool ownLook READ ownLook NOTIFY lookChanged)
    Q_PROPERTY(QStringList fonts READ fonts CONSTANT)
    // What the words make (updated a moment after typing stops):
    //  parts: [{kind (section|repeat|missing), label, colour, textColour,
    //           firstLine, lastLine, headerLine, sameWords, namedByLumen,
    //           chords, slideCount, firstSlide, slides: [{number, line, forced}]}]
    //  slides: in play order, [{number, part, label, colour, textColour,
    //           text, footer, style, repeat, index, of, firstLine, forced, tooFull}]
    //  marks: lines that are not slides, [{line, label}] (title, credits)
    //  lineStarts: where each line of the text starts (characters)
    Q_PROPERTY(QVariantList parts READ parts NOTIFY analysisChanged)
    Q_PROPERTY(QVariantList slides READ slides NOTIFY analysisChanged)
    Q_PROPERTY(QVariantList marks READ marks NOTIFY analysisChanged)
    Q_PROPERTY(QVariantList lineStarts READ lineStarts NOTIFY analysisChanged)
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY analysisChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY analysisChanged)
    Q_PROPERTY(int slide READ slide WRITE setSlide NOTIFY slideChanged) // the one previewed
    Q_PROPERTY(bool canSave READ canSave NOTIFY detailsChanged)
    // Editing: the open plan's items using the song follow the new words
    // (else they keep the old ones). New: the song goes into the plan after
    // the selected item.
    Q_PROPERTY(bool applyToPlan READ applyToPlan WRITE setApplyToPlan NOTIFY optionsChanged)
    Q_PROPERTY(int planUses READ planUses NOTIFY openChanged)
    Q_PROPERTY(bool addToPlan READ addToPlan WRITE setAddToPlan NOTIFY optionsChanged)
    Q_PROPERTY(QString addAfter READ addAfter NOTIFY openChanged) // the selected item's title
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

public:
    explicit SongWordsController(OperatorController &op, QObject *parent = nullptr);

    bool isOpen() const { return m_open; }
    bool editing() const { return !m_presentationId.isEmpty(); }
    QString presentationId() const { return m_presentationId; }
    QString title() const { return m_title; }
    void setTitle(const QString &value);
    QString author() const { return m_author; }
    void setAuthor(const QString &value);
    QString copyright() const { return m_copyright; }
    void setCopyright(const QString &value);
    QString ccli() const { return m_ccli; }
    void setCcli(const QString &value);
    QString text() const { return m_text; }
    void setText(const QString &value);
    int linesPerSlide() const { return m_linesPerSlide; }
    void setLinesPerSlide(int lines);
    QVariantList themes() const;
    int theme() const { return m_theme; }
    void setTheme(int index);
    QVariantList backgrounds() const { return m_backgrounds; }
    int background() const { return m_background; }
    void setBackground(int index);
    QVariantMap backgroundView() const;
    QString backgroundName() const;
    QVariantMap look() const;
    bool ownLook() const { return !ownStyle().isEmpty(); }
    QStringList fonts() const;
    QVariantList parts() const { return m_parts; }
    QVariantList slides() const { return m_slides; }
    QVariantList marks() const { return m_marks; }
    QVariantList lineStarts() const { return m_lineStarts; }
    QStringList warnings() const { return m_warnings; }
    QString summary() const { return m_summary; }
    int slide() const { return m_slide; }
    void setSlide(int index);
    bool canSave() const { return m_open && !m_title.trimmed().isEmpty(); }
    bool applyToPlan() const { return m_applyToPlan; }
    void setApplyToPlan(bool on);
    int planUses() const { return m_planUses; }
    bool addToPlan() const { return m_addToPlan; }
    void setAddToPlan(bool on);
    QString addAfter() const { return m_addAfter; }
    QString message() const { return m_message; }

    // A new, empty song.
    Q_INVOKABLE bool openNew();
    // A song's words: from the song list (row), a plan item (index), or by id.
    Q_INVOKABLE bool openSong(int row);
    Q_INVOKABLE bool openPlanItem(int index);
    Q_INVOKABLE bool openPresentation(const QString &presentationId);
    // Saves (adds a new song) and closes; false (with a message) if it could not.
    Q_INVOKABLE bool save();
    Q_INVOKABLE void cancel();
    // Reads the words now rather than after the typing pause.
    Q_INVOKABLE void flush();

    // The slide shown for the caret on a line, and the line a slide starts on.
    Q_INVOKABLE int slideAtLine(int line) const;
    Q_INVOKABLE int lineOfSlide(int index) const;

    // Toolbar: "font", "size", "bold", "italic", "align"; the song's own
    // look. useThemeLook() drops it (and its own background).
    Q_INVOKABLE void setStyle(const QString &key, const QVariant &value);
    Q_INVOKABLE void useThemeLook();

    // Editing helpers for the words box; each returns {text, cursor}.
    // Names the part the cursor is in (replacing its name if it has one;
    // "Verse" is numbered after the verses above).
    Q_INVOKABLE QVariantMap insertLabel(const QString &text, int cursor, const QString &label) const;
    // A "---" slide break on the cursor's line.
    Q_INVOKABLE QVariantMap insertBreak(const QString &text, int cursor) const;

    // The words of a stored song as this dialog shows them: parts in play
    // order, a part that plays again by its name alone, and "---" only
    // where the stored slides break other than the split would.
    static QString wordsOf(core::data::Database &db, const QString &presentationId, int linesPerSlide,
                           const core::songs::LinesFit &fits);

signals:
    void openChanged();
    void detailsChanged();
    void textChanged();
    void lookChanged();
    void analysisChanged();
    void slideChanged();
    void optionsChanged();
    void messageChanged();

private:
    void reset();
    bool start(const QString &presentationId);
    void loadChoices(const QString &themeId);
    void analyse();
    void schedule();
    core::show::TextStyle themeStyle() const;
    core::show::TextStyle effectiveStyle() const;
    QJsonObject ownStyle() const; // only what differs from the theme
    QJsonObject ownBackground() const;
    QJsonObject themeBackground() const;
    core::songs::LinesFit fitCheck() const;
    QString credit() const;
    void setMessage(const QString &message);
    core::Status storeLook(const QString &presentationId);
    core::Result<QString> copyForPlan(const QString &presentationId, QHash<QString, QString> &arrangementIds);

    OperatorController &m_op;
    bool m_open = false;
    QString m_presentationId;
    QString m_originalThemeId;
    bool m_isPlanCopy = false;
    QString m_title, m_author, m_copyright, m_ccli;
    QString m_text;
    int m_linesPerSlide = 2;
    struct ThemeChoice
    {
        QString id;
        QString name;
        core::show::TextStyle style;
        QJsonObject background;
    };
    std::vector<ThemeChoice> m_themes;
    QString m_defaultThemeId;
    int m_theme = -1;
    QVariantList m_backgrounds;
    int m_background = -1;
    QJsonObject m_keptBackground; // the song's own when opened, if not in the media list
    QJsonObject m_own;            // own look: font, weight, maxSize, italic, align
    QTimer m_debounce;
    core::songs::SongWords m_words;
    QVariantList m_parts, m_slides, m_marks, m_lineStarts;
    QStringList m_warnings;
    QString m_summary;
    int m_slide = 0;
    bool m_applyToPlan = true;
    int m_planUses = 0;
    bool m_addToPlan = false;
    QString m_addAfter;
    QString m_message;
};

} // namespace lumen::app
