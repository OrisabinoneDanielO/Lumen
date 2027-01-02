#pragma once

#include "operatorcontroller.h"
#include "themes.h"

#include <QColor>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

namespace lumen::app {

// The theme editor (Library > Themes): pick a theme, change what it is for,
// its font, sizes, colours, line spacing, alignment, background (none, a
// colour, a picture or a motion video), safe area and reference / credits
// line with a live preview, then save. Saving updates every item that uses
// the theme. New theme and Delete theme add and remove themes.
class ThemeController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList themes READ themes NOTIFY changed)
    Q_PROPERTY(int current READ current NOTIFY changed)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(QString appliesTo READ appliesTo NOTIFY changed)
    Q_PROPERTY(bool isDefault READ isDefault NOTIFY changed)
    Q_PROPERTY(bool canDelete READ canDelete NOTIFY changed)
    Q_PROPERTY(QVariantMap style READ style NOTIFY changed)
    // The background: kind "none", "colour", "image" or "video"; for a
    // colour, `background` is it (else invalid); for a picture or video, its
    // file, a picture to show for it (the picture, or the video's poster) and
    // its name.
    // The ready-made look the style has exactly ("easyworship", "softShadow",
    // "box", "dim", "blur", "off"), or empty.
    Q_PROPERTY(QString look READ look NOTIFY changed)
    Q_PROPERTY(QString backgroundKind READ backgroundKind NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(bool hasBackground READ hasBackground NOTIFY changed)
    Q_PROPERTY(QString backgroundPath READ backgroundPath NOTIFY changed)
    Q_PROPERTY(QUrl backgroundPicture READ backgroundPicture NOTIFY changed)
    Q_PROPERTY(QString backgroundName READ backgroundName NOTIFY changed)
    // The media library's pictures and videos to choose from:
    // {row, title, kind, path, thumbnail}.
    Q_PROPERTY(QVariantList mediaChoices READ mediaChoices NOTIFY mediaChanged)
    Q_PROPERTY(QVariantMap previewStyle READ previewStyle NOTIFY changed)
    Q_PROPERTY(QString previewText READ previewText NOTIFY changed)
    Q_PROPERTY(QString previewFooter READ previewFooter NOTIFY changed)
    // Words for the preview: the built-in sample, songs in the plan, verses.
    Q_PROPERTY(QVariantList sampleChoices READ sampleChoices NOTIFY changed)
    Q_PROPERTY(int sample READ sample WRITE setSample NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(QStringList fonts READ fonts CONSTANT)
    Q_PROPERTY(QVariantList fontList READ fontList CONSTANT)
    Q_PROPERTY(bool fontMissing READ fontMissing NOTIFY changed)
    Q_PROPERTY(QString fontName READ fontName NOTIFY changed)

public:
    explicit ThemeController(OperatorController &op, QObject *parent = nullptr);

    void attach(core::data::Database &db);

    QVariantList themes() const;
    int current() const { return m_current; }
    QString name() const { return m_edit.name; }
    void setName(const QString &name);
    QString appliesTo() const;
    bool isDefault() const { return m_edit.isDefault; }
    bool canDelete() const;
    QVariantMap style() const { return m_edit.style.toJson().toVariantMap(); }
    QString look() const { return m_current < 0 ? QString() : lookOf(m_edit.style); }
    QString backgroundKind() const;
    QColor background() const;
    bool hasBackground() const { return backgroundKind() != QLatin1String("none"); }
    QString backgroundPath() const;
    QUrl backgroundPicture() const;
    QString backgroundName() const;
    QVariantList mediaChoices() const;
    QVariantMap previewStyle() const;
    QString previewText() const;
    QString previewFooter() const;
    QVariantList sampleChoices() const;
    int sample() const { return m_sample; }
    void setSample(int index);
    bool dirty() const { return m_dirty; }
    // Bundled fonts first, then the families installed on this PC (sorted, no
    // private or symbol-only fonts, no duplicates). fontList has {name, group}
    // rows ("bundled" / "system") for the editor's searchable list.
    QStringList fonts() const;
    QVariantList fontList() const;
    QString fontName() const { return m_edit.style.font; }
    bool fontMissing() const; // the theme's font is not installed here

    const ThemeView &editing() const { return m_edit; }

    // Reads the themes again (another part of the window may have changed a
    // theme, e.g. For all songs), keeping the one being edited; does nothing
    // while there are unsaved changes.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void select(int index);
    // Style fields by TextStyle JSON name ("font", "maxSize", "align",
    // "lineHeight", "italic", "uppercase", "footerColour",
    // "footerFollowsText", ...); also "bold" (true/false) and "margin" (safe
    // area inset, 0.02-0.15).
    Q_INVOKABLE void setStyleValue(const QString &key, const QVariant &value);
    // Sets every setting of a ready-made look at once (see themes.h).
    Q_INVOKABLE void applyLook(const QString &look);
    // Gives every theme the look (outline, shadow, keep readable, box, dim
    // and blur) of the one being edited, and saves them; their other settings
    // and any unsaved changes here stay as they are.
    Q_INVOKABLE bool useLookForAll();
    // What the theme is for: "song", "scripture" or "lower_third". Not for a
    // default theme (each kind keeps its default). A theme still in the
    // built-in look takes the new kind's built-in look.
    Q_INVOKABLE void setAppliesTo(const QString &target);
    Q_INVOKABLE void setBackgroundColour(const QColor &colour); // invalid or transparent: none
    Q_INVOKABLE void setBackground(const QColor &colour) { setBackgroundColour(colour); }
    Q_INVOKABLE bool setBackgroundMedia(int mediaRow);  // a picture or video from the media library
    Q_INVOKABLE bool setBackgroundFile(const QUrl &file); // imported into the media library first
    Q_INVOKABLE void clearBackground();
    Q_INVOKABLE void makeDefault();
    Q_INVOKABLE bool save();
    Q_INVOKABLE void revert();
    Q_INVOKABLE bool duplicate(); // a new theme copied from this one
    // A new theme in the built-in look for "song", "scripture" or
    // "lower_third" (empty: the kind of the theme chosen now), saved and chosen.
    Q_INVOKABLE bool newTheme(const QString &target = {});
    Q_INVOKABLE bool deleteTheme(); // the chosen theme (see canDelete)

signals:
    void changed();
    void mediaChanged();

private:
    void reload(const QString &selectId = {});
    void setBackgroundJson(const QJsonObject &background);
    struct Sample
    {
        QString name;
        QString text;
        QString footer;
    };
    std::vector<Sample> samples() const;
    Sample currentSample() const;

    OperatorController &m_op;
    core::data::Database *m_db = nullptr;
    std::vector<ThemeView> m_themes;
    int m_current = -1;
    ThemeView m_edit;
    bool m_dirty = false;
    QStringList m_restorable; // themes deleted here, which Undo may bring back
    int m_sample = 0;
};

} // namespace lumen::app
