#include "preservicecheck.h"

#include <QLocale>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QStorageInfo>
#include <QUrl>
#include <QVariantMap>

#include <utility>

namespace lumen::app {

namespace {

QString localPath(const QString &value)
{
    if (value.startsWith(QLatin1String("file:")))
        return QUrl(value).toLocalFile();
    return value;
}

// Every file a piece of composed content points at (file:// URLs).
void collectFiles(const QJsonValue &value, QStringList &out)
{
    if (value.isString()) {
        if (value.toString().startsWith(QLatin1String("file:")))
            out << localPath(value.toString());
    } else if (value.isArray()) {
        for (const QJsonValue &v : value.toArray())
            collectFiles(v, out);
    } else if (value.isObject()) {
        const QJsonObject object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it)
            collectFiles(it.value(), out);
    }
}

bool defaultFontInstalled(const QString &font)
{
    if (font.isEmpty() || font.compare(QLatin1String("Noto Sans"), Qt::CaseInsensitive) == 0
        || font.compare(QLatin1String("Noto Serif"), Qt::CaseInsensitive) == 0)
        return true; // bundled with Lumen
    return QFontDatabase::families().contains(font, Qt::CaseInsensitive);
}

} // namespace

PreServiceCheck::PreServiceCheck(Inputs inputs, QObject *parent) : QObject(parent), m_in(std::move(inputs)) {}

void PreServiceCheck::add(const QString &id, const QString &status, const QString &title, const QString &detail,
                          int itemIndex)
{
    m_results << QVariantMap{{"id", id}, {"status", status}, {"title", title}, {"detail", detail},
                             {"itemIndex", itemIndex}};
    if (status != QLatin1String("ok"))
        ++m_problems;
    if (status == QLatin1String("fail") || (status == QLatin1String("warn") && m_overall != QLatin1String("fail")))
        m_overall = status;
}

void PreServiceCheck::run()
{
    m_results.clear();
    m_problems = 0;
    m_overall = QStringLiteral("ok");
    checkOutputs();
    checkItems();
    checkVideo();
    checkDisk();
    checkBackup();
    checkRender();
    emit changed();
}

void PreServiceCheck::checkOutputs()
{
    if (!m_in.outputs)
        return;
    for (const Output &output : m_in.outputs()) {
        const QString key = output.name.toLower();
        const QString id = QStringLiteral("output-") + key;
        if (!output.on) {
            if (key == QLatin1String("main"))
                add(id, QStringLiteral("warn"), tr("The main output is off"),
                    tr("Nothing will show on the projector. Turn on Output in the toolbar when you are ready."));
            continue;
        }
        if (!output.needsScreen) {
            add(id, QStringLiteral("ok"), tr("%1 output is running").arg(output.name), QString());
        } else if (output.lost) {
            add(id, QStringLiteral("fail"), tr("%1 output: its screen was unplugged").arg(output.name),
                tr("Plug the screen back in. The output comes back by itself."));
        } else if (output.screen < 0) {
            add(id, QStringLiteral("fail"), tr("%1 output has no screen").arg(output.name),
                tr("Connect the screen or projector, then choose it in Screens."));
        } else if (output.onOperatorScreen) {
            add(id, QStringLiteral("warn"), tr("%1 output is on your own screen").arg(output.name),
                tr("The audience would see the whole show on this screen. Choose another screen in Screens."));
        } else {
            add(id, QStringLiteral("ok"), tr("%1 output is on its screen").arg(output.name), QString());
        }
    }
}

void PreServiceCheck::checkItems()
{
    const std::vector<ItemView> *items = m_in.items ? m_in.items() : nullptr;
    if (!items)
        return;
    const auto installed = [this](const QString &font) {
        return m_in.fontInstalled ? m_in.fontInstalled(font) : defaultFontInstalled(font);
    };
    int files = 0, fonts = 0, slides = 0;
    int missingFiles = 0, missingFonts = 0, badSlides = 0;
    for (int index = 0; index < int(items->size()); ++index) {
        const ItemView &item = (*items)[std::size_t(index)];
        if (item.presentationId.isEmpty())
            continue; // a header
        const QString name = item.title;

        // Files: backgrounds, videos, pictures, audio, presentation slides.
        QStringList paths;
        for (const SlideView &slide : item.slides) {
            if (!slide.mediaPath.isEmpty())
                paths << localPath(slide.mediaPath);
            QJsonObject wrap{{QStringLiteral("e"), slide.elements}};
            collectFiles(wrap, paths);
        }
        for (const QString &key : {QStringLiteral("image"), QStringLiteral("video")}) {
            if (const QString value = item.background.value(key).toString(); !value.isEmpty())
                paths << localPath(value);
        }
        if (!item.music.isEmpty())
            paths << localPath(item.music);
        paths.removeDuplicates();
        for (const QString &path : std::as_const(paths)) {
            ++files;
            if (!QFileInfo::exists(path)) {
                ++missingFiles;
                add(QStringLiteral("file-%1-%2").arg(index).arg(missingFiles), QStringLiteral("fail"),
                    tr("\"%1\": a file is missing").arg(name),
                    tr("%1 is not on this computer. Put the file back where it was, or replace it in this item.")
                        .arg(QFileInfo(path).fileName().isEmpty() ? path : QFileInfo(path).fileName()),
                    index);
            }
        }

        // Fonts: a missing one falls back to another, so the look changes.
        if (item.style) {
            ++fonts;
            const QString font = item.style->font;
            if (!font.isEmpty() && !installed(font)) {
                ++missingFonts;
                add(QStringLiteral("font-%1").arg(index), QStringLiteral("warn"),
                    tr("\"%1\": the font %2 is not installed").arg(name, font),
                    tr("Another font will be used, so the words may look different. Install %1, or choose another font in the theme.")
                        .arg(font),
                    index);
            }
        }

        // Songs have slides; scripture passages were found.
        if (item.kind == QLatin1String("SONG") || item.kind == QLatin1String("BIBLE")) {
            ++slides;
            bool empty = item.slides.empty();
            if (item.kind == QLatin1String("BIBLE")) {
                for (const SlideView &slide : item.slides)
                    empty = empty || (slide.text.trimmed().isEmpty() && slide.elements.isEmpty());
            }
            if (empty) {
                ++badSlides;
                add(QStringLiteral("slides-%1").arg(index), QStringLiteral("fail"),
                    item.kind == QLatin1String("SONG") ? tr("\"%1\" has no slides").arg(name)
                                                       : tr("\"%1\": the passage was not found").arg(name),
                    item.kind == QLatin1String("SONG")
                        ? tr("Add the words in the song editor, or take it off the plan.")
                        : tr("Check the book, chapter and verses, and that the Bible is installed, then add it again."),
                    index);
            }
        }
    }
    if (files > 0 && missingFiles == 0)
        add(QStringLiteral("files"), QStringLiteral("ok"), tr("All %1 file(s) in the plan are on disk").arg(files), QString());
    if (fonts > 0 && missingFonts == 0)
        add(QStringLiteral("fonts"), QStringLiteral("ok"), tr("The fonts the plan uses are installed"), QString());
    if (slides > 0 && badSlides == 0)
        add(QStringLiteral("slides"), QStringLiteral("ok"), tr("Every song and passage has its slides"), QString());
}

void PreServiceCheck::checkVideo()
{
    if (!m_in.videoDecode)
        return;
    switch (m_in.videoDecode()) {
    case Diagnostics::VideoDecode::Hardware:
        add(QStringLiteral("video"), QStringLiteral("ok"), tr("Videos are decoded by the graphics card"), QString());
        break;
    case Diagnostics::VideoDecode::Software:
        add(QStringLiteral("video"), QStringLiteral("warn"), tr("Videos are decoded by the processor"),
            tr("Big videos can stutter. Update the graphics driver, or use a smaller video (720p H.264)."));
        break;
    case Diagnostics::VideoDecode::Unknown:
        add(QStringLiteral("video"), QStringLiteral("warn"), tr("Video decoding is not known yet"),
            tr("Play a video once to check."));
        break;
    }
}

void PreServiceCheck::checkDisk()
{
    if (!m_in.libraryFolder)
        return;
    const QString folder = m_in.libraryFolder();
    if (folder.isEmpty())
        return;
    const qint64 free = m_in.freeBytes ? m_in.freeBytes(folder) : QStorageInfo(folder).bytesAvailable();
    if (free < 0)
        return;
    const QString amount = QLocale().formattedDataSize(free);
    if (free < lowDiskBytes) {
        add(QStringLiteral("disk"), QStringLiteral("warn"), tr("Low disk space: %1 free").arg(amount),
            tr("Free up some space where the library is kept, or imports and backups may fail."));
    } else {
        add(QStringLiteral("disk"), QStringLiteral("ok"), tr("%1 free where the library is kept").arg(amount), QString());
    }
}

void PreServiceCheck::checkBackup()
{
    if (!m_in.backupsAvailable || !m_in.backupsAvailable())
        return;
    const QDateTime last = m_in.lastBackup ? m_in.lastBackup() : QDateTime();
    if (!last.isValid()) {
        add(QStringLiteral("backup"), QStringLiteral("warn"), tr("No backup of the library yet"),
            tr("Open Plan, then Backups, and choose Back up now."));
        return;
    }
    const QDateTime now = m_in.now ? m_in.now() : QDateTime::currentDateTimeUtc();
    const qint64 days = last.daysTo(now);
    if (days > staleBackupDays) {
        add(QStringLiteral("backup"), QStringLiteral("warn"), tr("The last backup is %1 day(s) old").arg(days),
            tr("Open Plan, then Backups, and choose Back up now."));
    } else {
        add(QStringLiteral("backup"), QStringLiteral("ok"), tr("The library was backed up recently"), QString());
    }
}

void PreServiceCheck::checkRender()
{
    if (!m_in.renderState)
        return;
    switch (m_in.renderState()) {
    case 1:
        add(QStringLiteral("render"), QStringLiteral("ok"), tr("The output program is running and answering"), QString());
        break;
    case 0:
        add(QStringLiteral("render"), QStringLiteral("fail"), tr("The output program is not answering"),
            tr("Turn Output off and on again in the toolbar. If that does not help, restart Lumen before the service."));
        break;
    default:
        break; // no output running: the Output row says so
    }
}

} // namespace lumen::app
