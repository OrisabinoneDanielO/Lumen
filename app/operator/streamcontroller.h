#pragma once

#include <QJsonObject>
#include <QObject>
#include <QVariantList>
#include <QString>

namespace lumen::app {

// The stream output's settings (batch 15): Slide and Props on transparency,
// drawn by a render process of its own and sent as key and fill and/or NDI.
// The app starts and stops that process when asked (toggleRequested and
// restartRequested); this only holds the choices and the state.
class StreamController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool keyFill READ keyFill WRITE setKeyFill NOTIFY changed)
    Q_PROPERTY(bool ndiAvailable READ ndiAvailable CONSTANT) // experimental/ndi
    Q_PROPERTY(bool ndi READ ndi WRITE setNdi NOTIFY changed)
    Q_PROPERTY(QString ndiName READ ndiName WRITE setNdiName NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    // Lyrics and scripture as a lower third on the stream (2026-12-14); off by
    // default. The main output is not affected.
    Q_PROPERTY(bool lyricsLowerThird READ lyricsLowerThird WRITE setLyricsLowerThird NOTIFY lyricsChanged)
    Q_PROPERTY(QString themeId READ themeId WRITE setThemeId NOTIFY lyricsChanged)
    Q_PROPERTY(QVariantList themes READ themes NOTIFY lyricsChanged) // [{"id", "name"}], the lower third themes
    Q_PROPERTY(QString themeName READ themeName NOTIFY lyricsChanged)
    Q_PROPERTY(QString bandColour READ bandColour WRITE setBandColour NOTIFY lyricsChanged)
    Q_PROPERTY(int bandOpacity READ bandOpacity WRITE setBandOpacity NOTIFY lyricsChanged) // percent
    Q_PROPERTY(int textSize READ textSize WRITE setTextSize NOTIFY lyricsChanged)        // 1080p pixels
    Q_PROPERTY(QString position READ position WRITE setPosition NOTIFY lyricsChanged)    // bottom | top
    Q_PROPERTY(bool showReference READ showReference WRITE setShowReference NOTIFY lyricsChanged)

public:
    explicit StreamController(bool ndiAvailable, QObject *parent = nullptr);

    bool connected() const { return m_connected; }
    bool keyFill() const { return m_keyFill; }
    bool ndiAvailable() const { return m_ndiAvailable; }
    bool ndi() const { return m_ndi && m_ndiAvailable; }
    QString ndiName() const { return m_ndiName; }
    QString status() const { return m_status; }

    void setKeyFill(bool on);
    void setNdi(bool on);
    void setNdiName(const QString &name);
    void setConnected(bool connected, const QString &status = {});

    // The arguments for lumen-render --stream that match the choices.
    QStringList renderArguments() const;

    bool lyricsLowerThird() const { return m_lyrics; }
    QString themeId() const { return m_themeId; }
    QVariantList themes() const { return m_themes; }
    QString themeName() const;
    QString bandColour() const { return m_bandColour; }
    int bandOpacity() const { return m_bandOpacity; }
    int textSize() const { return m_textSize; }
    QString position() const { return m_position; }
    bool showReference() const { return m_showReference; }
    void setLyricsLowerThird(bool on);
    void setThemeId(const QString &id);
    void setThemes(const QVariantList &themes);
    void setBandColour(const QString &colour);
    void setBandOpacity(int percent);
    void setTextSize(int size);
    void setPosition(const QString &position);
    void setShowReference(bool on);
    // The "lyrics" message for the stream renderer: the choices and the
    // chosen theme's text style (TextStyle JSON).
    QJsonObject lyricsOptions(const QJsonObject &themeStyle) const;
    Q_INVOKABLE void nextTheme(); // the next lower third theme, round the list

    Q_INVOKABLE void toggle() { emit toggleRequested(!m_connected); }

signals:
    void changed();
    void lyricsChanged(); // any lyrics choice (the stream is told live, no restart)
    void toggleRequested(bool on);
    void restartRequested(); // a choice changed while the stream runs

private:
    void choiceChanged();

    bool m_ndiAvailable;
    bool m_connected = false;
    bool m_keyFill = true;
    bool m_ndi = false;
    QString m_ndiName = QStringLiteral("Lumen Presenter");
    QString m_status;
    bool m_lyrics = false;
    QString m_themeId;
    QVariantList m_themes;
    QString m_bandColour = QStringLiteral("#000000");
    int m_bandOpacity = 60;
    int m_textSize = 44;
    QString m_position = QStringLiteral("bottom");
    bool m_showReference = true;
};

} // namespace lumen::app
