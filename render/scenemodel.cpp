#include "scenemodel.h"

#include "lumen/core/show/textstyle.h"

#include <QDateTime>
#include <QImage>
#include <QImageReader>
#include <QUrl>

#include <array>
#include <cmath>
#include <cstdlib>
#include <QJsonObject>

#include <algorithm>
#include <vector>

namespace lumen::render {

using core::show::layerCount;

// ---- ContentModel ---------------------------------------------------------

void ContentModel::set(const Content &content)
{
    if (content == m_content)
        return;
    m_content = content;
    emit changed();
}

void ContentModel::set(const Content &content, qint64 shownMs)
{
    if (content == m_content && shownMs == m_shownMs)
        return;
    m_content = content;
    m_shownMs = shownMs;
    emit changed();
}

QString ContentModel::kind() const
{
    switch (m_content.kind) {
    case Content::Kind::Colour: return QStringLiteral("colour");
    case Content::Kind::Text: return QStringLiteral("text");
    case Content::Kind::Image: return QStringLiteral("image");
    case Content::Kind::Video: return QStringLiteral("video");
    case Content::Kind::Timer: return QStringLiteral("timer");
    case Content::Kind::Prop: return QStringLiteral("prop");
    case Content::Kind::Composed: return QStringLiteral("composed");
    case Content::Kind::Cued: return QStringLiteral("cued");
    case Content::Kind::Empty: break;
    }
    return QStringLiteral("empty");
}

QUrl ContentModel::image() const
{
    // An image, or a video's poster picture.
    return m_content.imagePath.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_content.imagePath);
}

QUrl ContentModel::video() const
{
    if (m_content.kind != Content::Kind::Video)
        return {};
    // A live camera ("camera:<name>"): shown by the output, not played as a file.
    if (m_content.videoPath.startsWith(QLatin1String("camera:")))
        return QUrl(QStringLiteral("camera:") + QString::fromLatin1(QUrl::toPercentEncoding(m_content.videoPath.mid(7))));
    // A network camera (rtsp://, http://...): played from its address.
    static const QStringList schemes{"rtsp", "rtsps", "rtmp", "http", "https", "srt", "udp", "rtp"};
    const qsizetype colon = m_content.videoPath.indexOf(QLatin1String("://"));
    if (colon > 0 && schemes.contains(m_content.videoPath.left(colon).toLower()))
        return QUrl(m_content.videoPath);
    return QUrl::fromLocalFile(m_content.videoPath);
}

bool ContentModel::opaque() const
{
    return m_content.kind == Content::Kind::Colour && m_content.colour.alpha() == 255;
}

// ---- LayerModel -----------------------------------------------------------

LayerModel::LayerModel(int index, QObject *parent) : QObject(parent), m_index(index) {}

QString LayerModel::name() const
{
    return core::show::layerName(core::show::Layer(m_index));
}

void LayerModel::show(const Content &content, const Transition &transition, qint64 nowMs)
{
    if (content == m_current.content())
        return;
    // Only how a picture or video fills the screen changed: in place, at
    // once (a transition would start a second copy of the video).
    Content same = content;
    same.fit = m_current.content().fit;
    same.volume = m_current.content().volume; // louder or softer: in place too
    if (m_progress >= 1.0 && same == m_current.content()) {
        m_current.set(content);
        return;
    }
    // A change during a fade starts the new fade from what is now fully in.
    m_previous.set(m_current.content(), m_current.shownMs());
    m_current.set(content, nowMs);
    m_startMs = nowMs;
    m_durationMs = transition.effectiveMs();
    m_transition = core::show::transitionKindName(transition.kind);
    if (m_durationMs == 0) {
        m_previous.set(Content::empty());
        setProgress(1.0);
    } else {
        setProgress(0.0);
    }
}

void LayerModel::update(qint64 nowMs)
{
    if (m_progress >= 1.0)
        return;
    const double progress =
        std::clamp(double(nowMs - m_startMs) / double(m_durationMs), 0.0, 1.0);
    if (progress >= 1.0)
        m_previous.set(Content::empty());
    setProgress(progress);
}

void LayerModel::setProgress(double progress)
{
    if (qFuzzyCompare(progress + 1.0, m_progress + 1.0))
        return;
    m_progress = progress;
    emit progressChanged();
}

// ---- Fader ----------------------------------------------------------------

bool Fader::setTarget(double target, int durationMs, qint64 nowMs)
{
    if (qFuzzyCompare(target + 1.0, m_target + 1.0))
        return false;
    m_from = m_level;
    m_target = target;
    m_startMs = nowMs;
    m_durationMs = durationMs;
    return update(nowMs);
}

bool Fader::update(qint64 nowMs)
{
    if (qFuzzyCompare(m_level + 1.0, m_target + 1.0))
        return false;
    // A partial fade back takes proportionally less time.
    const double distance = std::abs(m_target - m_from);
    const double total = double(m_durationMs) * distance;
    const double t = total <= 0.0 ? 1.0 : std::clamp(double(nowMs - m_startMs) / total, 0.0, 1.0);
    m_level = m_from + (m_target - m_from) * t;
    return true;
}

// ---- SceneModel -----------------------------------------------------------

SceneModel::SceneModel(QObject *parent) : QObject(parent)
{
    for (int i = 0; i < layerCount; ++i)
        m_layers.push_back(std::make_unique<LayerModel>(i));
    m_logo.set(m_scene.logoContent);
}

QList<QObject *> SceneModel::layers() const
{
    QList<QObject *> list;
    for (const auto &layer : m_layers)
        list << layer.get();
    return list;
}

void SceneModel::apply(const Scene &scene, qint64 nowMs)
{
    m_scene = scene;
    forgetUnusedVideoErrors();
    for (int i = 0; i < layerCount; ++i) {
        const auto &state = scene.layers[std::size_t(i)];
        auto &runner = m_cueRunners[std::size_t(i)];
        if (state.content.kind == Content::Kind::Cued) {
            // A backing track with cues: shown cue by cue (batch 20).
            if (!runner || !runner->sameRun(state.content.timeline))
                runner = std::make_unique<CueRunner>(state.content.timeline,
                                                     m_clock ? m_clock : std::function<qint64()>([nowMs] { return nowMs; }));
            int cue = -1;
            runner->update(nowMs, &cue);
            m_layers[std::size_t(i)]->show(runner->content(runner->cueAt(runner->positionMs(nowMs))), state.transition, nowMs);
            continue;
        }
        runner.reset();
        m_layers[std::size_t(i)]->show(state.content, state.transition, nowMs);
    }
    m_logo.set(scene.logoContent);
    m_audio.set(scene.audio);
    const int overrideMs = scene.overrideTransition.effectiveMs();
    const bool logoMoved = m_logoFader.setTarget(scene.logo ? 1.0 : 0.0, overrideMs, nowMs);
    const bool blackMoved = m_blackFader.setTarget(scene.black ? 1.0 : 0.0, overrideMs, nowMs);
    if (logoMoved || blackMoved)
        emit levelsChanged();
}

void SceneModel::reportVideoError(const QString &path, const QString &message)
{
    const QUrl url(path);
    const QString local = url.isLocalFile() ? url.toLocalFile() : path;
    if (local.isEmpty())
        return;
    qWarning("lumen-render: video %s could not be played: %s", qPrintable(local), qPrintable(message));
    m_videoErrors.insert(local, message.isEmpty() ? QStringLiteral("could not be played") : message);
}

void SceneModel::reportVideoPosition(const QString &path, qint64 positionMs, qint64 durationMs, bool playing)
{
    const QUrl url(path);
    m_videoPosition = {{"path", url.isLocalFile() ? url.toLocalFile() : path},
                       {"positionMs", positionMs},
                       {"durationMs", durationMs},
                       {"playing", playing}};
}

QJsonObject SceneModel::videoPosition() const
{
    // Only while that video is still on the Media layer.
    const Content &media = m_scene.layer(core::show::Layer::Media).content;
    if (media.kind != Content::Kind::Video || m_videoPosition.value("path").toString() != media.videoPath)
        return {};
    return m_videoPosition;
}

QJsonArray SceneModel::videoErrors() const
{
    QJsonArray list;
    for (auto it = m_videoErrors.cbegin(); it != m_videoErrors.cend(); ++it)
        list.append(QJsonObject{{QStringLiteral("path"), it.key()}, {QStringLiteral("message"), it.value()}});
    return list;
}

void SceneModel::forgetUnusedVideoErrors()
{
    if (m_videoErrors.isEmpty())
        return;
    QSet<QString> used;
    for (const auto &layer : m_scene.layers)
        used.insert(layer.content.videoPath);
    used.insert(m_scene.audio.videoPath);
    for (const QUrl &url : m_preloads)
        used.insert(url.toLocalFile());
    for (auto it = m_videoErrors.begin(); it != m_videoErrors.end();)
        it = used.contains(it.key()) ? std::next(it) : m_videoErrors.erase(it);
}

void SceneModel::preload(const QString &path)
{
    const QUrl url = QUrl::fromLocalFile(path);
    m_preloads.removeAll(url);
    m_preloads.append(url);
    while (m_preloads.size() > 2)
        m_preloads.removeFirst();
    emit preloadsChanged();
}

namespace {

// An sRGB channel made linear, as in WCAG's relative luminance.
double linearChannel(int c)
{
    static const auto table = [] {
        std::array<double, 256> t{};
        for (int i = 0; i < 256; ++i) {
            const double v = i / 255.0;
            t[std::size_t(i)] = v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        }
        return t;
    }();
    return table[std::size_t(c)];
}

double relativeLuminance(QRgb p)
{
    return 0.2126 * linearChannel(qRed(p)) + 0.7152 * linearChannel(qGreen(p)) + 0.0722 * linearChannel(qBlue(p));
}

// Where Lumen's pick between white and #111111 words changes.
constexpr double wordsPickPoint = 0.1916;

} // namespace

QVariantMap SceneModel::backdropStats(const QVariant &image, const QRectF &area)
{
    QImage picture = image.value<QImage>().convertToFormat(QImage::Format_RGB32);
    if (picture.isNull())
        return {};
    const QRect r = QRectF(area.x() * picture.width(), area.y() * picture.height(), area.width() * picture.width(),
                           area.height() * picture.height())
                        .toAlignedRect()
                        .intersected(picture.rect());
    if (r.isEmpty())
        return {};
    // Only behind the words, made smaller (never larger) to at most 96x54.
    const QSize cells(std::min(r.width(), 96), std::min(r.height(), 54));
    picture = picture.copy(r);
    if (picture.size() != cells)
        picture = picture.scaled(cells, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                      .convertToFormat(QImage::Format_RGB32);
    const int w = picture.width(), h = picture.height();
    const std::size_t n = std::size_t(w) * std::size_t(h);
    std::vector<double> lumas(n);
    // Summed area tables of the luminance and its square.
    std::vector<double> sums(std::size_t(w + 1) * std::size_t(h + 1), 0.0), squares = sums;
    const auto at = [w](int x, int y) { return std::size_t(y) * std::size_t(w + 1) + std::size_t(x); };
    double total = 0;
    for (int y = 0; y < h; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(picture.constScanLine(y));
        double row = 0, rowSquares = 0;
        for (int x = 0; x < w; ++x) {
            const double l = relativeLuminance(line[x]);
            lumas[std::size_t(y) * std::size_t(w) + std::size_t(x)] = l;
            total += l;
            row += l;
            rowSquares += l * l;
            sums[at(x + 1, y + 1)] = sums[at(x + 1, y)] + row;
            squares[at(x + 1, y + 1)] = squares[at(x + 1, y)] + rowSquares;
        }
    }
    constexpr int reach = 6; // a 13x13 window
    double spread = 0;
    for (int y = 0; y < h; ++y) {
        const int top = std::max(0, y - reach), bottom = std::min(h, y + reach + 1);
        for (int x = 0; x < w; ++x) {
            const int left = std::max(0, x - reach), right = std::min(w, x + reach + 1);
            const double count = double(right - left) * (bottom - top);
            const auto window = [&](const std::vector<double> &t) {
                return t[at(right, bottom)] - t[at(left, bottom)] - t[at(right, top)] + t[at(left, top)];
            };
            const double mean = window(sums) / count;
            spread += std::sqrt(std::max(0.0, window(squares) / count - mean * mean));
        }
    }
    const auto percentile = [&lumas, n](double share) {
        const auto nth = lumas.begin() + std::ptrdiff_t(share * double(n - 1));
        std::nth_element(lumas.begin(), nth, lumas.end());
        return *nth;
    };
    const double bright = percentile(0.95);
    const double dark = percentile(0.05);
    return {{"luma", total / double(n)}, {"bright", bright}, {"dark", dark}, {"busy", spread / double(n)}};
}

double SceneModel::backdropForWords(const QVariantMap &stats, const QColor &words, bool choose)
{
    if (!stats.contains(QStringLiteral("luma")))
        return -1;
    const double bright = stats.value(QStringLiteral("bright")).toDouble();
    const double dark = stats.value(QStringLiteral("dark")).toDouble();
    if (!choose)
        return relativeLuminance(words.rgb()) > wordsPickPoint ? bright : dark;
    const QString side = stats.value(QStringLiteral("side")).toString();
    const bool light = side.isEmpty() ? stats.value(QStringLiteral("luma")).toDouble() <= wordsPickPoint
                                      : side == QLatin1String("light");
    return light ? std::min(bright, 0.19) : std::max(dark, 0.195);
}

QVariantMap SceneModel::pictureStats(const QString &path, const QRectF &area)
{
    const QString file = path.startsWith(QLatin1String("file:")) ? QUrl(path).toLocalFile() : path;
    auto found = m_smallPictures.find(file);
    if (found == m_smallPictures.end()) {
        QImageReader reader(file);
        reader.setAutoTransform(true);
        reader.setScaledSize(QSize(192, 108)); // as stretched over the output (good enough to judge)
        if (m_smallPictures.size() > 64)
            m_smallPictures.clear();
        found = m_smallPictures.insert(file, reader.read());
    }
    return backdropStats(QVariant::fromValue(found.value()), area);
}

void SceneModel::setWallClock(qint64 wallMs, qint64 nowMs)
{
    m_wallBaseMs = wallMs - nowMs;
    m_wallFixed = true;
    update(nowMs);
}

void SceneModel::feedMidi(const QByteArray &bytes, qint64 nowMs)
{
    for (const auto &runner : m_cueRunners) {
        if (runner && runner->followsTimecode())
            runner->feedMidi(bytes, nowMs);
    }
}

QJsonObject SceneModel::timelineStatus(qint64 nowMs) const
{
    for (int i = 0; i < layerCount; ++i) {
        const auto &runner = m_cueRunners[std::size_t(i)];
        if (!runner)
            continue;
        const qint64 position = runner->positionMs(nowMs);
        return {{"layer", core::show::layerName(core::show::Layer(i))},
                {"positionMs", position},
                {"cue", runner->cueAt(position)},
                {"cues", runner->cueCount()},
                {"audio", runner->audioState()},
                {"audioPositionMs", runner->audioPositionMs()},
                {"worstSyncMs", runner->worstSyncMs()},
                {"audioStepMs", runner->audioStepMs()},
                {"switches", runner->switches()},
                {"timecode", runner->timecodeText(nowMs)}};
    }
    return {};
}

namespace {

// The theme's style for a band two lines tall: the text in that body at
// exactly `size`, so "fits" means "fits the band".
core::show::TextStyle bandStyle(const QVariantMap &style, int size)
{
    auto text = core::show::TextStyle::fromJson(QJsonObject::fromVariantMap(style));
    size = qBound(12, size, 200);
    text.maxSize = text.minSize = size;
    text.footerPosition = QStringLiteral("none");
    text.safeArea = QRectF(0.05, 0.0, 0.9, 2.0 * size * text.lineHeight / core::show::referenceHeight);
    return text;
}

} // namespace

QStringList SceneModel::lowerThirdParts(const QString &text, const QVariantMap &style, int size) const
{
    return core::show::packIntoBand(text, bandStyle(style, size));
}

double SceneModel::lowerThirdBandHeight(const QVariantMap &style, int size, bool footer) const
{
    const auto text = bandStyle(style, size);
    return 2.0 * text.maxSize * text.lineHeight + 0.9 * text.maxSize + (footer ? 0.9 * text.maxSize : 0.0);
}

QString SceneModel::timerText(const QVariantMap &timer, qint64 wallMs) const
{
    return core::show::timerText(QJsonObject::fromVariantMap(timer), wallMs);
}

void SceneModel::update(qint64 nowMs)
{
    // The wall clock follows the system time, read again every frame: after
    // sleep or a time correction, clocks and countdowns on the output stay
    // right (a quarter second of jitter is ignored, so seconds tick evenly).
    if (!m_wallFixed) {
        const qint64 base = (m_systemClock ? m_systemClock() : QDateTime::currentMSecsSinceEpoch()) - nowMs;
        if (m_wallBaseMs < 0 || std::abs(base - m_wallBaseMs) > 250)
            m_wallBaseMs = base;
    }
    if (nowMs != m_frameMs) {
        m_frameMs = nowMs;
        emit frameChanged();
    }
    const qint64 wall = (m_wallBaseMs + nowMs) / 100 * 100;
    if (wall != m_wallShownMs) {
        m_wallShownMs = wall;
        emit wallChanged();
    }
    // Cues come up on the first frame at or after their time, with a cut.
    for (int i = 0; i < layerCount; ++i) {
        int cue = -1;
        if (auto &runner = m_cueRunners[std::size_t(i)]; runner && runner->update(nowMs, &cue))
            m_layers[std::size_t(i)]->show(runner->content(cue), Transition::cut(), nowMs);
    }
    for (auto &layer : m_layers)
        layer->update(nowMs);
    const bool logoMoved = m_logoFader.update(nowMs);
    const bool blackMoved = m_blackFader.update(nowMs);
    if (logoMoved || blackMoved)
        emit levelsChanged();
}

} // namespace lumen::render
