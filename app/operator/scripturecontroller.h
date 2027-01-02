#pragma once

#include "operatorcontroller.h"
#include "servicedata.h"

#include "lumen/core/scripture/biblestore.h"

#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QUrl>
#include <QVariantList>

#include <optional>
#include <vector>

namespace lumen::app {

// Scripture quick search (Ctrl+B), after design/mockups/Scripture.html: type a
// reference, pick a translation, then Show now (Enter) or Add to plan. Each
// slide carries the reference and translation; the translation's copyright
// line is shown with it.
class ScriptureController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QVariantList translations READ translations NOTIFY changed)
    Q_PROPERTY(int translation READ translation WRITE setTranslation NOTIFY changed)
    Q_PROPERTY(QString query READ query NOTIFY changed)
    Q_PROPERTY(QString label READ label NOTIFY changed)        // "John 3:16–18"
    Q_PROPERTY(QString error READ error NOTIFY changed)        // why nothing was found
    Q_PROPERTY(QVariantList verses READ verses NOTIFY changed) // {number, text}
    // 1 or 2 verses on each slide, or 0: as many as fit.
    Q_PROPERTY(int versesPerSlide READ versesPerSlide WRITE setVersesPerSlide NOTIFY changed)
    // Where the reference goes: "below", "above" or "lowerThird" (the text
    // and reference in the bottom third; see scriptureStyle).
    Q_PROPERTY(QString referencePosition READ referencePosition WRITE setReferencePosition NOTIFY changed)
    // A second translation side by side (an index in translations), or -1.
    Q_PROPERTY(int secondTranslation READ secondTranslation WRITE setSecondTranslation NOTIFY changed)
    Q_PROPERTY(QString previewSecondText READ previewSecondText NOTIFY changed)
    // The first slide as the output will draw it (for the window's
    // preview): {text, style (with its fitted size), footer, elements}.
    Q_PROPERTY(QVariantMap previewSlide READ previewSlide NOTIFY changed)
    // The copyright line on the slides. Off: left out for public-domain
    // Bibles; Bibles whose licence asks for credit (CC BY-SA) keep theirs.
    Q_PROPERTY(bool showCopyright READ showCopyright WRITE setShowCopyright NOTIFY changed)
    // How many verses the first slide holds (highlighted in the list).
    Q_PROPERTY(int firstSlideVerses READ firstSlideVerses NOTIFY changed)
    // The passage's slides, {label "v17–18", text}; the one the preview
    // shows; and, while it is on air or in Preview, the live and next ones.
    Q_PROPERTY(QVariantList slideRows READ slideRows NOTIFY slidesChanged)
    Q_PROPERTY(int page READ page NOTIFY changed)
    Q_PROPERTY(int liveSlide READ liveSlide NOTIFY liveChanged)
    Q_PROPERTY(int nextSlide READ nextSlide NOTIFY liveChanged)
    Q_PROPERTY(QString status READ status NOTIFY liveChanged) // "John 3:16–18 · 3 slides · not live"
    // The verses before and after the passage ("John 3:15"), or empty.
    Q_PROPERTY(QString verseBefore READ verseBefore NOTIFY changed)
    Q_PROPERTY(QString verseAfter READ verseAfter NOTIFY changed)
    // Next on a live passage's last slide reads on to the following verse
    // (setting scripture/keepReading; off unless turned on).
    Q_PROPERTY(bool keepReading READ keepReading WRITE setKeepReading NOTIFY changed)
    // Finding verses by their words, in the chosen translation: each result
    // {label "John 13:34", book, chapter, verse, text}; and what was found.
    Q_PROPERTY(QString wordQuery READ wordQuery NOTIFY changed)
    Q_PROPERTY(QVariantList wordResults READ wordResults NOTIFY changed)
    Q_PROPERTY(QString wordSummary READ wordSummary NOTIFY changed)
    Q_PROPERTY(QString copyright READ copyright NOTIFY changed)
    Q_PROPERTY(QString previewText READ previewText NOTIFY changed)
    Q_PROPERTY(QString previewReference READ previewReference NOTIFY changed)
    Q_PROPERTY(QString addSummary READ addSummary NOTIFY changed)
    // Typing ahead (see completeReference): the passage the typing most
    // likely leads to, and what Space turns the typing into.
    Q_PROPERTY(QString suggestion READ suggestion NOTIFY changed)
    // Passages shown, previewed or added lately (newest first, ten), and
    // bookmarked ones (a sermon's readings, set up before the service):
    // [{label, book, chapter, verse}], kept between runs.
    Q_PROPERTY(QVariantList recent READ recent NOTIFY changed)
    // How many times each translation was used, by id (most used first in the window).
    Q_PROPERTY(QVariantMap translationUses READ translationUses NOTIFY changed)
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY changed)
    Q_PROPERTY(bool bookmarked READ bookmarked NOTIFY changed)
    Q_PROPERTY(QString completionStep READ completionStep NOTIFY changed)
    // Emphasis on some words (bold, underline, a colour): on the slide on
    // air while a scripture passage is on the screen, else on this window's
    // preview (the first slide) before it is shown. emphasisText is that
    // slide's words (to select from), emphasisWhere "live", "preview" or ""
    // (nothing to emphasise), emphasisSpans its emphasis.
    Q_PROPERTY(QString emphasisText READ emphasisText NOTIFY emphasisChanged)
    Q_PROPERTY(QString emphasisWhere READ emphasisWhere NOTIFY emphasisChanged)
    Q_PROPERTY(QString emphasisLabel READ emphasisLabel NOTIFY emphasisChanged)
    Q_PROPERTY(QVariantList emphasisSpans READ emphasisSpans NOTIFY emphasisChanged)

public:
    explicit ScriptureController(OperatorController &op, QObject *parent = nullptr);

    // The bundled Bibles (read-only) and the user's added ones; either may be
    // null.
    void setStores(core::scripture::BibleStore *bundled, core::scripture::BibleStore *user);

    bool available() const { return !m_sources.empty(); }
    QVariantList translations() const;
    int translation() const { return m_translation; }
    void setTranslation(int index);
    QString query() const { return m_query; }
    QString label() const { return m_passage ? m_passage->label : QString(); }
    QString error() const { return m_error; }
    QVariantList verses() const;
    int versesPerSlide() const { return m_versesPerSlide; }
    void setVersesPerSlide(int count);
    QString referencePosition() const { return m_referencePosition; }
    void setReferencePosition(const QString &position);
    int secondTranslation() const { return m_second; }
    void setSecondTranslation(int index);
    QString previewSecondText() const;
    QVariantMap previewSlide() const;
    int firstSlideVerses() const { return m_firstSlideVerses; }
    bool showCopyright() const { return m_showCopyright; }
    QString wordQuery() const { return m_wordQuery; }
    QVariantList wordResults() const { return m_wordResults; }
    QString wordSummary() const { return m_wordSummary; }
    // "love one another"; "\"in the beginning\"" for a phrase; "" to stop.
    Q_INVOKABLE void findWords(const QString &query);
    void setShowCopyright(bool show);
    QString copyright() const;
    QString previewText() const;
    QString previewReference() const;
    QString addSummary() const { return m_addSummary; }
    QString suggestion() const { return m_completion.suggestion; }
    QString completionStep() const { return m_completion.step; }

    // The passage as slides: one or two verses each, or as many as fit,
    // themed, with the reference and copyright in the footer. Verses too
    // long for one slide even at the theme's smallest size are split across
    // slides. With a second translation, each slide is two columns.
    const ItemView &item() const { return m_item; }

    Q_INVOKABLE void lookup(const QString &text);
    QVariantMap translationUses() const { return m_uses; }
    QVariantList recent() const { return m_recent; }
    QVariantList bookmarks() const { return m_bookmarks; }
    bool bookmarked() const;
    // The passage shown is bookmarked, or not any more.
    Q_INVOKABLE void toggleBookmark();
    Q_INVOKABLE void removeBookmark(int index);
    // The verse after (+1) or before (-1) the passage, as reference parts
    // {book, chapter, verse} for the window to show; it goes on the screen
    // too if the passage was sent there last. Empty at either end of the Bible.
    Q_INVOKABLE QVariantMap step(int direction);
    // The parts step() would go to, changing nothing.
    QVariantMap peek(int direction) const;
    QString verseBefore() const { return peek(-1).value(QStringLiteral("label")).toString(); }
    QString verseAfter() const { return peek(1).value(QStringLiteral("label")).toString(); }

    QVariantList slideRows() const;
    int page() const { return m_page; }
    int liveSlide() const { return m_op.liveSlideOf(m_item); }
    int nextSlide() const;
    QString status() const;
    bool keepReading() const { return m_keepReading; }
    void setKeepReading(bool on);
    // The preview shows this slide; Preview moves there too if the passage
    // is in it or on air.
    Q_INVOKABLE void selectSlide(int index);
    // Sends that slide of the passage live.
    Q_INVOKABLE bool showSlide(int index);
    // As the operator window's Next and Previous, while this passage is live.
    Q_INVOKABLE bool goNext();
    Q_INVOKABLE bool goPrevious();
    // For a remote (a phone): a reference's verses ("kind": "passage",
    // "label", "verses" [{number, text}], "translation"), or verses with
    // those words ("kind": "words", "results" [{label, text}], "summary"),
    // in a translation (an index; -1: the one chosen here). Changes nothing
    // the operator sees.
    Q_INVOKABLE QJsonObject find(const QString &text, int translation = -1) const;
    // A remote puts a passage in Preview, or on the screen (show): as the
    // operator would here, in that translation (-1: the one chosen here).
    bool showFor(const QString &text, int translation, bool show, QString *error);
    // For the library's search box: true if the text is a Bible reference
    // with a chapter ("john 3:16", "ps 23"), and that passage put in Preview.
    Q_INVOKABLE bool isReference(const QString &text) const;
    Q_INVOKABLE bool previewTyped(const QString &text);
    // The book a typing means, by its name in the chosen translation ("j" ->
    // "John", "1 c" -> "1 Corinthians"); empty if none.
    Q_INVOKABLE QString bookFor(const QString &typed) const;
    Q_INVOKABLE void selectTranslation(int index) { setTranslation(index); }
    // Sends the previewed slide (at first, the first) live and shows the
    // passage in the slide grid.
    Q_INVOKABLE bool showNow();
    // The passage in the slide grid and Preview, not yet on the screen.
    Q_INVOKABLE bool preview();
    // Stores the passage as a scripture presentation and appends it to the plan.
    Q_INVOKABLE bool addToPlan();
    // Adds a Bible from a folder of USFM files or a USFX file.
    Q_INVOKABLE QString addBible(const QUrl &location);

    QString emphasisText() const;
    QString emphasisWhere() const;
    QString emphasisLabel() const;
    QVariantList emphasisSpans() const;
    // how: "bold", "underline" (each on, or off if all of it has it),
    // "colour" (with a colour "#RRGGBB"), or "clear" (length 0: the whole
    // slide). start and length are in emphasisText. Kept with the passage:
    // shown again (or stepped back to) it comes back; added to the plan it
    // is stored with it. False if nothing could take it.
    Q_INVOKABLE bool emphasise(int start, int length, const QString &how, const QString &colour = {});

signals:
    void changed();
    void slidesChanged();
    void liveChanged();
    // Keep reading made the passage shown here longer: its new parts.
    void continued(const QVariantMap &parts);
    void emphasisChanged();

private:
    core::scripture::Completion m_completion;
    struct Source
    {
        core::scripture::BibleStore *store;
        core::scripture::Translation translation;
    };

    void reload();
    void refresh();
    void rebuild();
    void followLive();
    std::optional<core::scripture::Passage> neighbour(const core::scripture::Passage &passage, int direction) const;
    bool continueReading(const ItemView &live);
    // The passage last sent to the slide grid, for Keep reading.
    struct Sent
    {
        QString id;
        core::scripture::Passage passage;
        std::optional<core::scripture::Passage> second;
    };
    std::optional<Sent> m_sent;
    // The verses on each of m_item's slides, {chapter, verse} of the first
    // and the last, and which part of them it is (a long verse is split).
    struct SlideVerses
    {
        std::pair<int, int> first;
        std::pair<int, int> last;
        int part = 0;
    };
    std::vector<SlideVerses> m_slideVerses;
    // The slide holding the verse that `was` began with.
    int slideHolding(const SlideVerses &was) const;
    int m_page = 0;
    int m_lastLive = -1;
    bool m_keepReading = false;
    // The passage was read on: typing the same reference again keeps it as is.
    bool m_continued = false;

    OperatorController &m_op;
    core::scripture::BibleStore *m_bundled = nullptr;
    core::scripture::BibleStore *m_user = nullptr;
    std::vector<Source> m_sources;
    core::scripture::BookNames m_names;

    int m_translation = 0;
    // The translation chosen last (its id; settings scripture/translation),
    // chosen again at the next start.
    QString m_translationId;
    QString m_query;
    QString m_error;
    int m_versesPerSlide = 1;
    QString m_referencePosition = QStringLiteral("below");
    int m_second = -1;
    QString m_secondId; // settings scripture/secondTranslation; empty: not side by side
    int m_firstSlideVerses = 0;
    bool m_showCopyright = true;
    QString m_wordQuery;
    QVariantList m_wordResults;
    QString m_wordSummary;
    // The copyright lines the slides carry, joined. Shown: every Bible's,
    // in full, on every slide. Hidden: only Bibles whose licence asks for
    // credit (CC BY-SA), shortened, on the passage's first slide.
    QString credit(bool firstSlide = true) const;
    // One translation's line (side by side: under its own passage).
    QString creditFor(const core::scripture::Translation &t, bool firstSlide) const;
public:
    // "Yorùbá © Biblica, CC BY-SA 4.0" from "Yoruba Bible. Copyright © 2009,
    // 2017 Biblica, Inc. CC BY-SA 4.0." (the full line if it does not read so).
    static QString shortCredit(const core::scripture::Translation &t);
private:
    std::optional<core::scripture::Passage> m_passage;
    QVariantList m_recent;
    QVariantList m_bookmarks;
    bool m_followLive = false; // shown last (not just previewed): Verse ▶ shows the next
    QVariantMap partsOf(const core::scripture::Passage &passage) const;
    void remember(); // into recent
    std::optional<core::scripture::Passage> m_secondPassage; // the same verses
    ItemView m_item;
    QVariantMap m_uses; // translation id -> times used (settings "scripture/translationUses")
    QString m_addSummary;
    // Emphasis given in this window, by the slide's words (so a passage
    // shown again keeps it), for the session.
    QHash<QString, QJsonArray> m_emphasis;
    // The slide emphasis goes to: the live scripture slide, else the preview.
    const SlideView *emphasisSlide(QString *where = nullptr) const;
};

} // namespace lumen::app
