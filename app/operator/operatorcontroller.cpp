#include "operatorcontroller.h"
#include "planprint.h"

#include <QRegularExpression>

#include "lumen/core/songs/chords.h"
#include "lumen/core/songs/foreignimport.h"

#include "lumenfile.h"
#include "planimport.h"
#include "planstore.h"
#include "lumen/core/textfold.h"

#include "themes.h"

#include "lumen/core/data/repository.h"
#include "lumen/core/show/emphasis.h"
#include <cmath>

#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QFileInfo>
#include <QStandardPaths>
#include <QLocale>
#include <QJsonArray>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QCameraDevice>
#include <QHostAddress>
#include <QMediaDevices>
#include <QScopeGuard>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QThread>

#include <memory>

namespace lumen::app {

using namespace core::show;

OperatorController::OperatorController(ShowController &show, bool editAvailable, QObject *parent)
    : QObject(parent), m_show(show), m_editAvailable(editAvailable)
{
    m_removalTimer.setSingleShot(true);
    m_removalTimer.setInterval(10000);
    connect(&m_removalTimer, &QTimer::timeout, this, &OperatorController::dismissRemovals);
    m_advanceTimer.setSingleShot(true);
    connect(&m_advanceTimer, &QTimer::timeout, this, &OperatorController::advanceLive);
    m_loopStopTimer.setSingleShot(true);
    connect(&m_loopStopTimer, &QTimer::timeout, this, &OperatorController::stopLoopAt);
    m_loopTick.setInterval(1000);
    connect(&m_loopTick, &QTimer::timeout, this, [this] {
        if (loopRunning())
            emit loopChanged();
        else
            m_loopTick.stop();
    });
    m_readingTimer.setSingleShot(true);
    connect(&m_readingTimer, &QTimer::timeout, this, &OperatorController::readingNext);
    m_alertTimer.setSingleShot(true);
    connect(&m_alertTimer, &QTimer::timeout, this, [this] {
        if (m_alertOn) {
            // Shown long enough: down, and either again after a gap or on to the next.
            alertHide();
            if (m_alertShown >= alertRepeat()) {
                m_alerts.removeFirst();
                m_alertShown = 0;
                if (m_alerts.isEmpty()) {
                    emit alertsChanged();
                    return;
                }
            }
            emit alertsChanged();
            m_alertTimer.start(m_alertGapMs > 0 ? m_alertGapMs : 1000);
        } else {
            alertStep();
        }
    });
    m_readingPace = QSettings().value(QStringLiteral("scripture/readingPace"), 0).toInt();
    if (m_readingPace != 0)
        m_readingPace = std::clamp(m_readingPace, 5, 60);
    connect(&m_show, &ShowController::sceneChanged, this, [this] {
        // Something else (e.g. Clear Slide) took the slide off air.
        const auto &scene = m_show.scene();
        if (scene.layer(Layer::Slide).content.isEmpty() && scene.layer(Layer::Media).content.isEmpty())
            m_onAir = false;
        // Reading on its own stops once the operator clears or blacks out.
        if (m_readingOn && (scene.black || scene.layer(Layer::Slide).content.isEmpty() || !liveScripture()))
            stopReading();
        if (scene.layer(Layer::Background).content.isEmpty())
            m_manualBackground = false;
        emit stateChanged();
    });
    connect(this, &OperatorController::stateChanged, this, &OperatorController::updatePreviewVideo);
    // The transition chosen last time.
    const QSettings settings;
    const QString kind = settings.value(QStringLiteral("show/transition"), QStringLiteral("fade")).toString();
    if (core::show::transitionKindFromName(kind))
        m_transition = kind;
    m_transitionMs = std::clamp(settings.value(QStringLiteral("show/transitionMs"), 600).toInt(), 100, 3000);
    applyTransition();
    m_slideTileWidth = std::clamp(settings.value(QStringLiteral("view/slideTileWidth"), 200).toInt(), 150, 420);
    m_mediaTileWidth = std::clamp(settings.value(QStringLiteral("view/mediaTileWidth"), 168).toInt(), 120, 300);
    m_liveVideoPreview = settings.value(QStringLiteral("view/liveVideoPreview"), true).toBool();
    m_liveVolume = qBound(0.0, settings.value(QStringLiteral("view/liveVolume"), 1.0).toDouble(), 1.0);
    m_liveCameraInput = settings.value(QStringLiteral("advanced/liveCameraInput"), false).toBool();
    m_verseTimeout.setSingleShot(true);
    m_verseTimeout.setInterval(1500);
    connect(&m_verseTimeout, &QTimer::timeout, this, [this] { m_versePending = false; });

    // Autosave: the open plan and item every 30 seconds (plan contents are
    // saved as they change).
    m_sessionTimer.setInterval(30000);
    connect(&m_sessionTimer, &QTimer::timeout, this, &OperatorController::saveSession);
    m_sessionTimer.start();

    // Timers shown in Preview and Live tick here too (the output counts on
    // its own).
    // ...and drop the timer when the slide changes to one without.
    connect(this, &OperatorController::stateChanged, this, &OperatorController::timersTicked);
    m_timerTick.setInterval(250);
    connect(&m_timerTick, &QTimer::timeout, this, [this] {
        if (!liveTimerText().isEmpty() || !previewTimerText().isEmpty())
            emit timersTicked();
    });
    m_timerTick.start();
}

QList<QVariantMap> OperatorController::planRows() const
{
    QList<QVariantMap> rows;
    if (m_plan) {
        for (const ItemView &item : m_plan->items)
            rows << QVariantMap{{"kind", item.kind}, {"title", item.title}, {"subtitle", item.subtitle},
                                {"notes", item.notes}, {"header", item.presentationId.isEmpty()},
                                {"length", lengthText(item.durationSeconds)}};
    }
    return rows;
}

void OperatorController::rememberPlan(const QString &label)
{
    using namespace core::data;
    if (m_undoGrouped || !m_db || !m_plan)
        return;
    auto items = Repository<PlanItem>(*m_db).listChildren(m_plan->id);
    if (!items.ok())
        return;
    m_planUndo.push_back({m_plan->id, items.value(), label});
    if (m_planUndo.size() > 30)
        m_planUndo.erase(m_planUndo.begin());
    m_planRedo.clear();
    ++m_planSerial;
}

// Puts the plan as the last step of `from` had it, keeping how it is now in `to`.
bool OperatorController::stepPlan(std::vector<PlanStep> &from, std::vector<PlanStep> &to, const QString &failed)
{
    using namespace core::data;
    const PlanStep step = from.back();
    from.pop_back();
    std::vector<PlanItem> current;
    const core::Status restored = m_db->inTransaction([&]() -> core::Status {
        auto now = Repository<PlanItem>(*m_db).listChildren(step.planId);
        if (!now.ok())
            return now.error();
        current = now.value();
        for (const PlanItem &item : current)
            if (auto removed = Repository<PlanItem>(*m_db).remove(item.id); !removed.ok())
                return removed;
        for (PlanItem item : step.items) {
            // Removed from the library since: left out of the plan.
            if (!item.presentationId.isEmpty() && !Repository<Presentation>(*m_db).get(item.presentationId).ok())
                continue;
            if (!item.arrangementId.isEmpty() && !Repository<Arrangement>(*m_db).get(item.arrangementId).ok())
                item.arrangementId.clear();
            if (auto created = Repository<PlanItem>(*m_db).create(item); !created.ok())
                return created.error();
        }
        return core::success();
    });
    if (planFailed(restored, failed))
        return false;
    to.push_back({step.planId, current, step.label});
    ++m_planSerial;
    reloadPlan(std::min(m_current, int(step.items.size()) - 1));
    return true;
}

bool OperatorController::undoPlanChange()
{
    return canUndoPlan() && stepPlan(m_planUndo, m_planRedo, tr("The change could not be undone"));
}

bool OperatorController::redoPlanChange()
{
    return canRedoPlan() && stepPlan(m_planRedo, m_planUndo, tr("The change could not be redone"));
}

QString OperatorController::undoPlanText() const
{
    if (!canUndoPlan() || m_planUndo.back().label.isEmpty())
        return tr("Undo");
    return tr("Undo: %1").arg(m_planUndo.back().label);
}

QString OperatorController::redoPlanText() const
{
    if (!canRedoPlan() || m_planRedo.back().label.isEmpty())
        return tr("Redo");
    return tr("Redo: %1").arg(m_planRedo.back().label);
}

QString OperatorController::itemTitle(int index) const
{
    const ItemView *view = item(index);
    return view ? view->title : QString();
}

bool OperatorController::undoLast()
{
    if (canUndoRemoval() && m_removals.back().planSerial == m_planSerial)
        return undoRemoval();
    if (canUndoPlan())
        return undoPlanChange();
    return undoRemoval();
}

void OperatorController::addRemoval(core::data::RemovedRows rows, const QString &notice, const QString &action,
                                    const QStringList &thumbnails)
{
    m_removals.push_back({std::move(rows), notice, action, thumbnails, m_planSerial, {}, {}});
    m_removalTimer.start();
    emit stateChanged();
}

QString OperatorController::removalNotice() const
{
    return m_removals.empty() ? QString() : m_removals.back().notice;
}

QString OperatorController::undoRemovalText() const
{
    return m_removals.empty() ? QString() : tr("Undo: %1").arg(m_removals.back().action);
}

bool OperatorController::undoRemoval()
{
    if (!m_db || m_removals.empty())
        return false;
    const Removal removal = m_removals.back();
    const int shown = m_current;
    const QString shownKey = selected() ? keyOf(*selected()) : QString();
    if (auto restored = core::data::restoreRemoved(*m_db, removal.rows); !restored.ok()) {
        qWarning("Not restored: %s", qPrintable(restored.error().message));
        m_mediaSummary = tr("Could not undo: %1").arg(restored.error().message);
        emit stateChanged();
        return false;
    }
    m_removals.pop_back();
    if (m_removals.empty())
        m_removalTimer.stop();
    else
        m_removalTimer.start();
    const bool inOpenPlan = m_plan && removal.rows.planIds().contains(m_plan->id);
    // Steps taken since do not know of the restored items and would drop them.
    if (inOpenPlan && removal.planSerial != m_planSerial) {
        m_planUndo.clear();
        m_planRedo.clear();
    }
    m_mediaSummary.clear();
    refreshMedia();
    if (!removal.songId.isEmpty()) {
        int current = shown;
        // Still on screen since it was removed: it takes its place back.
        if (m_onAir && m_positionItem == removedItem && m_removedLive && m_removedLive->presentationId == removal.songId) {
            if (removal.liveKey.startsWith(QLatin1String("plan:")) && inOpenPlan) {
                m_positionKey = removal.liveKey; // reloadPlan finds it
                if (current == removedItem)
                    current = 0;
            } else {
                m_librarySong = m_removedLive;
                m_positionItem = libraryItem;
                if (current == removedItem)
                    current = libraryItem;
            }
            m_removedLive.reset();
        }
        const bool back = shown == removedItem && !m_removedLive;
        reloadSongsAndPlan(current, back && current != libraryItem ? removal.liveKey : shownKey);
    } else if (inOpenPlan) {
        reloadPlan(m_current);
    }
    refreshSavedPlans();
    refreshThemes();
    emit removalUndone();
    emit stateChanged();
    return true;
}

void OperatorController::dismissRemovals()
{
    m_removalTimer.stop();
    if (m_removals.empty())
        return;
    if (m_mediaLibrary) {
        for (const Removal &removal : m_removals)
            m_mediaLibrary->purgeThumbnails(removal.thumbnails);
    }
    m_removals.clear();
    emit stateChanged();
}

OperatorController::~OperatorController()
{
    // On the way out the removals are final (their thumbnails go).
    if (m_mediaLibrary) {
        for (const Removal &removal : m_removals)
            m_mediaLibrary->purgeThumbnails(removal.thumbnails);
    }
}

bool OperatorController::setItemBackgroundAt(int index, int mediaRow)
{
    if (!item(index))
        return false;
    selectItem(index);
    return setItemBackground(mediaRow);
}

void OperatorController::setPlan(std::optional<PlanView> plan)
{
    m_planUndo.clear();
    m_planRedo.clear();
    m_plan = std::move(plan);
    m_planModel.setRows(planRows());
    m_positionItem = m_positionSlide = -1;
    m_onAir = false;
    m_current = -1;
    selectItem(0);
    emit stateChanged();
}

void OperatorController::setSongs(const std::vector<SongRow> &songs)
{
    QList<QVariantMap> rows;
    for (const SongRow &song : songs) {
        rows << QVariantMap{{"title", song.title}, {"author", song.author},
                            {"copyright", song.copyright}, {"key", song.key},
                            {"presentationId", song.presentationId}};
    }
    if (m_songSortColumn >= 0) {
        static const char *const columns[] = {"title", "author", "copyright", "key"};
        const QString name = QLatin1String(columns[std::min(m_songSortColumn, 3)]);
        const bool down = m_songSortDescending;
        std::stable_sort(rows.begin(), rows.end(), [&](const QVariantMap &a, const QVariantMap &b) {
            const int order = QString::localeAwareCompare(a.value(name).toString(), b.value(name).toString());
            return down ? order > 0 : order < 0;
        });
    }
    m_songModel.setRows(rows);
    m_selectedSong = -1;
    m_chosenSong = -1;
    emit stateChanged();
}

int OperatorController::songTotal() const
{
    return std::max(m_songTotal, m_songModel.rowCount());
}

void OperatorController::sortSongsBy(int column)
{
    if (column < 0 || column > 3)
        return;
    if (column == m_songSortColumn)
        m_songSortDescending = !m_songSortDescending;
    else {
        m_songSortColumn = column;
        m_songSortDescending = false;
    }
    searchSongs(m_search);
}

bool OperatorController::previewLibraryItem(const QString &kind, int row)
{
    QVariantMap preview{{"kind", kind}, {"row", row}};
    QVariantList slides;
    QString title;
    QColor background(Qt::black);
    if (kind == QLatin1String("media")) {
        const QVariantMap media = m_mediaModel.get(row);
        if (media.isEmpty())
            return false;
        title = media.value(QStringLiteral("title")).toString();
        slides << QVariantMap{{"group", media.value(QStringLiteral("kind")).toString()}, {"text", QString()},
                              {"thumbnail", media.value(QStringLiteral("thumbnail"))}};
    } else {
        const RowModel &model = kind == QLatin1String("deck") ? m_deckModel : m_songModel;
        const QString id = model.get(row).value(QStringLiteral("presentationId")).toString();
        if (!m_db || id.isEmpty())
            return false;
        auto view = loadPresentationView(*m_db, id);
        if (!view.ok())
            return false;
        const ItemView &v = view.value();
        title = v.title;
        if (const auto bg = backgroundContent(v.background); bg && bg->kind == Content::Kind::Colour)
            background = bg->colour;
        for (const SlideView &slide : v.slides) {
            slides << QVariantMap{{"group", slide.group}, {"colour", slide.colour}, {"text", slide.text},
                                  {"footer", slide.footer},
                                  {"style", v.style ? styleWithSize(*v.style, slide.fontSize).toVariantMap() : QVariantMap()},
                                  {"elements", slide.elements.toVariantList()},
                                  {"thumbnail", slide.thumbnail.isEmpty() ? QUrl() : QUrl::fromLocalFile(slide.thumbnail)}};
        }
        if (kind == QLatin1String("song"))
            m_chosenSong = row;
    }
    preview.insert(QStringLiteral("title"), title);
    preview.insert(QStringLiteral("slides"), slides);
    preview.insert(QStringLiteral("background"), background);
    m_libraryPreview = preview;
    emit libraryPreviewChanged();
    emit stateChanged();
    return true;
}

void OperatorController::attachLibrary(core::data::Database &db, core::songs::SongLibrary &songs)
{
    m_db = &db;
    m_songs = &songs;
    m_usage = std::make_unique<UsageLog>(db);
    searchSongs(m_search);
    refreshSavedPlans();
    refreshTemplates();
}

void OperatorController::refreshTexts()
{
    m_planMessage.clear(); // it was in the old language
    refreshSavedPlans();
    emit stateChanged();
}

bool OperatorController::printPlan(const QUrl &file, const QString &what)
{
    if (!m_plan)
        return false;
    const PrintKind kind = what == QLatin1String("lyrics")   ? PrintKind::Lyrics
                           : what == QLatin1String("chords") ? PrintKind::ChordCharts
                                                             : PrintKind::ServiceOrder;
    const auto written = writePlanPdf(*m_plan, kind, file.toLocalFile());
    m_planMessage = written.ok() ? tr("Saved %1; it opens to print").arg(QFileInfo(file.toLocalFile()).fileName())
                                 : tr("Not saved: %1").arg(written.error().message);
    emit stateChanged();
    if (written.ok())
        emit openFileRequested(file);
    return written.ok();
}

bool OperatorController::exportSongUsage(const QUrl &file, int months)
{
    if (!m_usage)
        return false;
    const QDate to = QDate::currentDate();
    const QDate from = months > 0 ? to.addMonths(-months).addDays(1) : QDate(2000, 1, 1);
    const auto rows = m_usage->report(from, to);
    const auto saved = rows.ok() ? m_usage->exportCsv(file.toLocalFile(), from, to) : core::Status(rows.error());
    if (!saved.ok()) {
        m_planMessage = tr("Song usage not saved: %1").arg(saved.error().message);
    } else {
        int uses = 0;
        for (const auto &row : rows.value())
            uses += row.uses;
        m_planMessage = rows.value().empty() ? tr("Song usage saved: no songs were shown in that time")
                                             : tr("Song usage saved: %1, %2")
                                                   .arg(rows.value().size() == 1 ? tr("1 song") : tr("%1 songs").arg(rows.value().size()),
                                                        uses == 1 ? tr("1 use") : tr("%1 uses").arg(uses));
    }
    emit stateChanged();
    return saved.ok();
}

void OperatorController::searchSongs(const QString &query)
{
    m_search = query;
    if (!m_songs)
        return;
    auto hits = m_songs->search(query);
    if (!hits.ok()) {
        qWarning("Song search failed: %s", qPrintable(hits.error().message));
        return;
    }
    // A collection chosen: its songs only.
    QStringList members;
    if (!m_songCollection.isEmpty()) {
        auto in = m_songs->collectionMembers(m_songCollection);
        members = in.ok() ? in.value() : QStringList();
    }
    if (query.simplified().isEmpty() && m_songCollection.isEmpty())
        m_songTotal = int(hits.value().size());
    else if (m_songTotal < 0) {
        auto all = m_songs->search(QString());
        m_songTotal = all.ok() ? int(all.value().size()) : 0;
    }
    std::vector<SongRow> rows;
    for (const auto &hit : hits.value())
        if (m_songCollection.isEmpty() || members.contains(hit.presentationId))
            rows.push_back({hit.title, hit.author, hit.copyright, hit.key, hit.presentationId});
    setSongs(rows);
}

QVariantList OperatorController::otherMatches() const
{
    const QStringList words = m_search.simplified().split(u' ', Qt::SkipEmptyParts);
    if (words.isEmpty())
        return {};
    QVariantList out;
    auto scan = [&](const RowModel &model, const QString &kind) {
        for (int row = 0; row < model.count() && out.size() < 8; ++row) {
            const QString title = model.get(row).value(QStringLiteral("title")).toString();
            if (std::all_of(words.begin(), words.end(), [&](const QString &w) { return title.contains(w, Qt::CaseInsensitive); }))
                out << QVariantMap{{"kind", kind}, {"row", row}, {"title", title}};
        }
    };
    scan(m_mediaModel, QStringLiteral("media"));
    scan(m_deckModel, QStringLiteral("deck"));
    return out;
}

QStringList OperatorController::songCollections() const
{
    if (!m_songs)
        return {};
    auto names = m_songs->collections();
    return names.ok() ? names.value() : QStringList();
}

QVariantMap OperatorController::collectionCounts() const
{
    QVariantMap counts;
    if (!m_songs)
        return counts;
    for (const QString &name : songCollections()) {
        const auto members = m_songs->collectionMembers(name);
        counts.insert(name, members.ok() ? int(members.value().size()) : 0);
    }
    return counts;
}

void OperatorController::setSongCollection(const QString &name)
{
    if (name == m_songCollection)
        return;
    m_songCollection = name;
    searchSongs(m_search);
    emit stateChanged();
}

bool OperatorController::setSongInCollection(int row, const QString &name, bool in)
{
    const QString id = m_songModel.get(row).value(QStringLiteral("presentationId")).toString();
    if (!m_songs || id.isEmpty() || !m_songs->setInCollection(id, name, in).ok())
        return false;
    // Taken out of the collection being shown: it leaves the list.
    if (!in && name.compare(m_songCollection, Qt::CaseInsensitive) == 0)
        searchSongs(m_search);
    emit stateChanged();
    return true;
}

QVariantList OperatorController::findInLyrics(const QString &text, bool matchCase, bool wholeWords) const
{
    QVariantList out;
    if (!m_songs)
        return out;
    auto found = m_songs->findInLyrics(text, {matchCase, wholeWords});
    if (!found.ok())
        return out;
    for (const auto &m : found.value())
        out << QVariantMap{{"presentationId", m.presentationId}, {"title", m.title}, {"count", m.count}, {"sample", m.sample}};
    return out;
}

int OperatorController::replaceInLyrics(const QStringList &presentationIds, const QString &text, const QString &with,
                                        bool matchCase, bool wholeWords)
{
    if (!m_songs || m_editMode)
        return 0;
    auto changed = m_songs->replaceInLyrics(presentationIds, text, with, {matchCase, wholeWords});
    if (!changed.ok()) {
        m_planMessage = tr("Not replaced: %1").arg(changed.error().message);
        emit stateChanged();
        return 0;
    }
    if (changed.value() > 0) {
        refreshAfterEdit(); // plans and Preview show the new words
        searchSongs(m_search);
    }
    return changed.value();
}

QString OperatorController::secondLanguageOf(int row) const
{
    using namespace core::data;
    const QString id = m_songModel.get(row).value(QStringLiteral("presentationId")).toString();
    if (!m_db || id.isEmpty())
        return {};
    auto p = Repository<Presentation>(*m_db).get(id);
    if (!p.ok())
        return {};
    const QString paired = p.value().metadata.value(QStringLiteral("secondLanguage")).toString();
    if (paired.isEmpty())
        return {};
    auto other = Repository<Presentation>(*m_db).get(paired);
    return other.ok() ? other.value().title : QString();
}

bool OperatorController::setSecondLanguage(int row, const QString &pairedId)
{
    using namespace core::data;
    const QString id = m_songModel.get(row).value(QStringLiteral("presentationId")).toString();
    if (!m_db || id.isEmpty() || pairedId == id || m_editMode)
        return false;
    auto p = Repository<Presentation>(*m_db).get(id);
    if (!p.ok())
        return false;
    if (!pairedId.isEmpty()) {
        auto other = Repository<Presentation>(*m_db).get(pairedId);
        if (!other.ok() || other.value().kind != PresentationKind::Song)
            return false;
    }
    Presentation song = p.value();
    if (pairedId.isEmpty())
        song.metadata.remove(QStringLiteral("secondLanguage"));
    else
        song.metadata.insert(QStringLiteral("secondLanguage"), pairedId);
    if (!Repository<Presentation>(*m_db).update(song).ok())
        return false;
    refreshAfterEdit(); // plans and Preview show both languages
    emit stateChanged();
    return true;
}

QVariantList OperatorController::songsToPair(int row, const QString &query) const
{
    QVariantList out;
    const QString id = m_songModel.get(row).value(QStringLiteral("presentationId")).toString();
    if (!m_songs)
        return out;
    auto hits = m_songs->search(query, 30);
    if (!hits.ok())
        return out;
    for (const auto &hit : hits.value())
        if (hit.presentationId != id)
            out << QVariantMap{{"id", hit.presentationId}, {"title", hit.title}, {"author", hit.author}};
    return out;
}

QStringList OperatorController::collectionsOfSong(int row) const
{
    const QString id = m_songModel.get(row).value(QStringLiteral("presentationId")).toString();
    if (!m_songs || id.isEmpty())
        return {};
    auto names = m_songs->collectionsOf(id);
    return names.ok() ? names.value() : QStringList();
}

bool OperatorController::showSong(int row)
{
    const QString id = m_songModel.get(row).value(QStringLiteral("presentationId")).toString();
    if (!m_db || id.isEmpty())
        return false;
    auto view = loadPresentationView(*m_db, id);
    if (!view.ok()) {
        qWarning("Song not shown: %s", qPrintable(view.error().message));
        m_planMessage = tr("The song could not be opened: %1").arg(view.error().message);
        emit stateChanged();
        return false;
    }
    m_librarySong = std::move(view).value();
    m_selectedSong = row;
    m_chosenSong = row;
    m_current = libraryItem;
    showSelected();
    previewLibraryItem(QStringLiteral("song"), row);
    return true;
}

void OperatorController::attachMedia(MediaLibrary &media)
{
    m_mediaLibrary = &media;
    refreshMedia();
}

void OperatorController::refreshMedia()
{
    if (!m_mediaLibrary)
        return;
    auto rows = m_mediaLibrary->list();
    const auto loopChosen = [this](const QString &presentationId) {
        if (!m_db)
            return false;
        const auto p = core::data::Repository<core::data::Presentation>(*m_db).get(presentationId);
        return p.ok() && p.value().metadata.value(QStringLiteral("videoLoop")).toBool();
    };
    const auto fitChosen = [this](const QString &presentationId) {
        if (!m_db)
            return QString();
        const auto p = core::data::Repository<core::data::Presentation>(*m_db).get(presentationId);
        return p.ok() ? p.value().metadata.value(QStringLiteral("mediaFit")).toString() : QString();
    };
    QList<QVariantMap> list;
    if (rows.ok()) {
        for (const MediaRow &row : rows.value()) {
            list << QVariantMap{{"title", row.title},
                                {"kind", row.kind},
                                {"duration", row.kind == QLatin1String("video") || row.kind == QLatin1String("audio")
                                                 ? clockLengthText(row.durationMs)
                                                 : QString()},
                                {"thumbnail", row.thumbnail.isEmpty() ? QUrl() : QUrl::fromLocalFile(row.thumbnail)},
                                {"presentationId", row.presentationId},
                                {"path", row.path},
                                {"missing", !row.path.isEmpty() && !QFileInfo::exists(row.path)},
                                // Shown as "Loop" on the card: the operator's choice.
                                {"loop", loopChosen(row.presentationId)},
                                // Fit, Fill or Stretch ("": the layer's way).
                                {"fit", fitChosen(row.presentationId)}};
        }
    }
    m_mediaModel.setRows(list);
    m_selectedMedia = -1;
    emit stateChanged();
}

QString OperatorController::importMedia(const QList<QUrl> &urls)
{
    if (!m_mediaLibrary)
        return {};
    QStringList paths;
    for (const QUrl &url : urls)
        paths << (url.isLocalFile() ? url.toLocalFile() : url.toString());
    const MediaImportReport report = m_mediaLibrary->importFiles(paths);
    m_mediaSummary = report.summary();
    refreshMedia();
    return m_mediaSummary;
}

bool OperatorController::showMedia(int row)
{
    const QString id = m_mediaModel.get(row).value(QStringLiteral("presentationId")).toString();
    if (!m_db || id.isEmpty())
        return false;
    auto view = loadPresentationView(*m_db, id);
    if (!view.ok() || !showItem(std::move(view).value()))
        return false;
    m_selectedMedia = row;
    emit stateChanged();
    return true;
}

bool OperatorController::playMedia(int row)
{
    if (!showMedia(row))
        return false;
    return m_editMode || goLive(0);
}

void OperatorController::preloadMedia(int row)
{
    const QVariantMap media = m_mediaModel.get(row);
    if (media.value(QStringLiteral("kind")) == QLatin1String("video"))
        emit previewVideoChanged(media.value(QStringLiteral("path")).toString());
}

bool OperatorController::shownIsVideo() const
{
    const ItemView *view = selected();
    // Audio too: Play once or Loop is chosen the same way.
    return view && !view->slides.empty()
           && (view->slides.front().mediaKind == QLatin1String("video") || view->slides.front().mediaKind == QLatin1String("audio"));
}

bool OperatorController::liveVideo() const
{
    const Content &media = m_show.scene().layer(Layer::Media).content;
    return media.kind == Content::Kind::Video && media.videoPath == m_livePath;
}

void OperatorController::toggleVideoPlaying()
{
    if (!liveVideo())
        return;
    m_livePlaying = !m_livePlaying; // at once; the next status confirms it
    emit videoControlRequested(m_livePlaying ? QStringLiteral("play") : QStringLiteral("pause"), 0);
    emit videoPositionChanged();
}

void OperatorController::seekVideo(double positionMs)
{
    if (!liveVideo())
        return;
    m_livePositionMs = qBound<qint64>(0, qint64(positionMs), m_liveDurationMs);
    emit videoControlRequested(QStringLiteral("seek"), m_livePositionMs);
    emit videoPositionChanged();
}

QString OperatorController::formatTime(qint64 ms)
{
    const qint64 seconds = qMax<qint64>(0, ms) / 1000;
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

qint64 OperatorController::parseTime(const QString &text)
{
    const QString t = text.trimmed();
    if (t.isEmpty())
        return 0;
    static const QRegularExpression form(QStringLiteral(R"(^(?:(\d+):)?(\d+(?:\.\d+)?)$)"));
    const auto m = form.match(t);
    if (!m.hasMatch())
        return -1;
    const double seconds = m.captured(1).toDouble() * 60 + m.captured(2).toDouble();
    if (!m.captured(1).isEmpty() && m.captured(2).toDouble() >= 60)
        return -1;
    return qint64(seconds * 1000 + 0.5);
}

bool OperatorController::shownIsSong() const
{
    const ItemView *view = selected();
    return view && view->kind == QLatin1String("SONG");
}

int OperatorController::shownTranspose() const
{
    return shownIsSong() ? selected()->transpose : 0;
}

QString OperatorController::shownKey() const
{
    if (!shownIsSong() || selected()->key.isEmpty())
        return {};
    return core::songs::transposeKey(selected()->key, selected()->transpose);
}

int OperatorController::shownCapo() const
{
    return shownIsSong() ? selected()->capo : 0;
}

void OperatorController::transposeShown(int semitones)
{
    if (shownIsSong() && semitones != 0)
        setShownTranspose(selected()->transpose + semitones);
}

void OperatorController::setShownTranspose(int semitones)
{
    if (!shownIsSong() || !m_db)
        return;
    saveShownChordSetting(QStringLiteral("transpose"), std::clamp(semitones, -11, 11));
}

void OperatorController::setShownCapo(int fret)
{
    if (!shownIsSong() || !m_db)
        return;
    saveShownChordSetting(QStringLiteral("capo"), std::clamp(fret, 0, 9));
}

// Stores "transpose" or "capo" with the song and updates every view of it.
void OperatorController::saveShownChordSetting(const QString &name, int value)
{
    const QString presentationId = selected()->presentationId;
    using core::data::Presentation;
    using core::data::Repository;
    if (auto p = Repository<Presentation>(*m_db).get(presentationId); p.ok()) {
        p.value().metadata.insert(name, value);
        if (auto updated = Repository<Presentation>(*m_db).update(p.value()); !updated.ok())
            qWarning("Chord setting not saved: %s", qPrintable(updated.error().message));
    }
    const auto apply = [&](ItemView &view) {
        if (view.presentationId != presentationId)
            return;
        (name == QLatin1String("capo") ? view.capo : view.transpose) = value;
    };
    if (m_plan) {
        for (ItemView &item : m_plan->items)
            apply(item);
    }
    if (m_librarySong)
        apply(*m_librarySong);
    emit stateChanged();
}

QJsonArray OperatorController::chordLinesForStage(const QString &chordPro, int transpose, const QString &key, int capo)
{
    QJsonArray lines;
    if (chordPro.isEmpty())
        return lines;
    const QString moved = core::songs::chordsForBand(chordPro, transpose, capo, key);
    for (const QString &line : moved.split(u'\n')) {
        const auto parsed = core::songs::parseChordLine(line);
        QJsonArray chords;
        for (const auto &mark : parsed.chords)
            chords.append(QJsonObject{{"at", mark.at}, {"name", mark.name}});
        lines.append(QJsonObject{{"text", parsed.text}, {"chords", chords}});
    }
    return lines;
}

QString OperatorController::chordsForStage(const QString &chordPro, int transpose, const QString &key, int capo)
{
    if (chordPro.isEmpty())
        return {};
    const QString moved = core::songs::chordsForBand(chordPro, transpose, capo, key);
    static const QRegularExpression chord(QStringLiteral(R"(\[([^\[\]\s]{1,12})\])"));
    QStringList lines;
    for (const QString &line : moved.split(u'\n')) {
        QString html;
        qsizetype from = 0;
        auto it = chord.globalMatch(line);
        while (it.hasNext()) {
            const auto m = it.next();
            if (!core::songs::isChord(m.captured(1)))
                continue;
            html += line.mid(from, m.capturedStart() - from).toHtmlEscaped();
            html += QStringLiteral("<font color=\"#F2C38B\">%1</font>\u2009").arg(m.captured(1).toHtmlEscaped());
            from = m.capturedEnd();
        }
        lines << html + line.mid(from).toHtmlEscaped();
    }
    return lines.join(QStringLiteral("<br>"));
}

QString OperatorController::shownVideoStart() const
{
    return shownIsVideo() ? formatTime(selected()->slides.front().trimInMs) : QString();
}

QString OperatorController::shownVideoEnd() const
{
    if (!shownIsVideo() || selected()->slides.front().trimOutMs <= 0)
        return {};
    return formatTime(selected()->slides.front().trimOutMs);
}

bool OperatorController::setShownVideoTrim(const QString &start, const QString &end)
{
    if (!shownIsVideo() || !m_db)
        return false;
    const qint64 in = parseTime(start);
    const qint64 out = parseTime(end);
    if (in < 0 || out < 0 || (out > 0 && out <= in)) {
        m_planMessage = tr("Start and end are times like 1:05, and the end comes after the start");
        emit stateChanged();
        return false;
    }
    const QString presentationId = selected()->presentationId;
    const QString path = selected()->slides.front().mediaPath;
    using core::data::Presentation;
    using core::data::Repository;
    if (auto p = Repository<Presentation>(*m_db).get(presentationId); p.ok()) {
        p.value().metadata.insert(QStringLiteral("trimInMs"), in);
        p.value().metadata.insert(QStringLiteral("trimOutMs"), out);
        if (auto updated = Repository<Presentation>(*m_db).update(p.value()); !updated.ok())
            qWarning("Start and end not saved: %s", qPrintable(updated.error().message));
    }
    const auto apply = [&](ItemView &view) {
        if (view.presentationId != presentationId)
            return;
        for (SlideView &slide : view.slides) {
            slide.trimInMs = in;
            slide.trimOutMs = out;
        }
    };
    if (m_plan) {
        for (ItemView &item : m_plan->items)
            apply(item);
    }
    if (m_librarySong)
        apply(*m_librarySong);
    // Playing now: it takes the points at once.
    const Content &onAir = m_show.scene().layer(Layer::Media).content;
    if (onAir.kind == Content::Kind::Video && onAir.videoPath == path) {
        Content changed = onAir;
        changed.trimInMs = in;
        changed.trimOutMs = out;
        m_show.setContent(Layer::Media, changed);
    }
    m_planMessage.clear();
    emit stateChanged();
    return true;
}

QString OperatorController::shownMediaFit() const
{
    const ItemView *view = selected();
    if (!view || view->slides.empty())
        return {};
    const SlideView &slide = view->slides.front();
    if (slide.mediaKind != QLatin1String("video") && slide.mediaKind != QLatin1String("image"))
        return {};
    // Unset: full screen media fit (a background fills).
    return slide.mediaFit.isEmpty() ? QStringLiteral("fit") : slide.mediaFit;
}

void OperatorController::setShownMediaFit(const QString &fit)
{
    if (fit != QLatin1String("fit") && fit != QLatin1String("fill") && fit != QLatin1String("stretch"))
        return;
    const QString current = shownMediaFit();
    if (current.isEmpty() || !m_db || (current == fit && !selected()->slides.front().mediaFit.isEmpty()))
        return;
    const QString presentationId = selected()->presentationId;
    const QString path = selected()->slides.front().mediaPath;
    // Kept with the picture's or video's presentation: in the library and
    // every plan.
    using core::data::Presentation;
    using core::data::Repository;
    if (auto p = Repository<Presentation>(*m_db).get(presentationId); p.ok()) {
        p.value().metadata.insert(QStringLiteral("mediaFit"), fit);
        if (auto updated = Repository<Presentation>(*m_db).update(p.value()); !updated.ok())
            qWarning("Size setting not saved: %s", qPrintable(updated.error().message));
    }
    const auto apply = [&](ItemView &view) {
        if (view.presentationId != presentationId)
            return;
        for (SlideView &slide : view.slides)
            slide.mediaFit = fit;
    };
    if (m_plan) {
        for (ItemView &item : m_plan->items)
            apply(item);
    }
    if (m_librarySong)
        apply(*m_librarySong);
    QList<QVariantMap> rows;
    for (int i = 0; i < m_mediaModel.count(); ++i) {
        QVariantMap row = m_mediaModel.get(i);
        if (row.value(QStringLiteral("presentationId")).toString() == presentationId)
            row.insert(QStringLiteral("fit"), fit);
        rows << row;
    }
    m_mediaModel.updateRows(rows);
    // On air now (full screen or as the background): it changes at once.
    for (const Layer layer : {Layer::Media, Layer::Background}) {
        const Content &onAir = m_show.scene().layer(layer).content;
        const bool same = (onAir.kind == Content::Kind::Video && onAir.videoPath == path)
                          || (onAir.kind == Content::Kind::Image && onAir.imagePath == path);
        if (same && !path.isEmpty() && onAir.fit != fit) {
            Content changed = onAir;
            changed.fit = fit;
            m_show.setContent(layer, changed);
        }
    }
    emit stateChanged();
}

bool OperatorController::shownVideoLoops() const
{
    return shownIsVideo() && selected()->slides.front().mediaLoop;
}

void OperatorController::setShownVideoLoops(bool loops)
{
    if (!shownIsVideo() || !m_db || shownVideoLoops() == loops)
        return;
    const QString presentationId = selected()->presentationId;
    const QString path = selected()->slides.front().mediaPath;
    // Kept with the video's presentation: in the library and every plan.
    using core::data::Presentation;
    using core::data::Repository;
    if (auto p = Repository<Presentation>(*m_db).get(presentationId); p.ok()) {
        p.value().metadata.insert(QStringLiteral("videoLoop"), loops);
        if (auto updated = Repository<Presentation>(*m_db).update(p.value()); !updated.ok())
            qWarning("Loop setting not saved: %s", qPrintable(updated.error().message));
    }
    const auto apply = [&](ItemView &view) {
        if (view.presentationId != presentationId)
            return;
        for (SlideView &slide : view.slides)
            slide.mediaLoop = loops;
    };
    if (m_plan) {
        for (ItemView &item : m_plan->items)
            apply(item);
    }
    if (m_librarySong)
        apply(*m_librarySong);
    // The card's badge.
    QList<QVariantMap> rows;
    for (int i = 0; i < m_mediaModel.count(); ++i) {
        QVariantMap row = m_mediaModel.get(i);
        if (row.value(QStringLiteral("presentationId")).toString() == presentationId)
            row.insert(QStringLiteral("loop"), loops);
        rows << row;
    }
    m_mediaModel.updateRows(rows);
    // Playing now: it takes the setting at once (from where it is).
    const Content &onAir = m_show.scene().layer(Layer::Media).content;
    if (onAir.kind == Content::Kind::Video && onAir.videoPath == path) {
        Content changed = onAir;
        changed.loop = loops;
        m_show.setContent(Layer::Media, changed);
    }
    if (m_show.scene().audio.videoPath == path && !path.isEmpty()) {
        Content changed = m_show.scene().audio;
        changed.loop = loops;
        m_show.setAudio(changed);
    }
    emit stateChanged();
}

QVariantList OperatorController::transitions() const
{
    // Grouped as the menu shows them (two columns: like kinds side by side).
    return {QVariantMap{{"key", "cut"}, {"name", tr("Cut")}},
            QVariantMap{{"key", "fade"}, {"name", tr("Fade")}},
            QVariantMap{{"key", "dipBlack"}, {"name", tr("Dip to black")}},
            QVariantMap{{"key", "dipWhite"}, {"name", tr("Dip to white")}},
            QVariantMap{{"key", "push"}, {"name", tr("Push from right")}},
            QVariantMap{{"key", "pushLeft"}, {"name", tr("Push from left")}},
            QVariantMap{{"key", "pushUp"}, {"name", tr("Push up")}},
            QVariantMap{{"key", "pushDown"}, {"name", tr("Push down")}},
            QVariantMap{{"key", "wipe"}, {"name", tr("Wipe left to right")}},
            QVariantMap{{"key", "wipeLeft"}, {"name", tr("Wipe right to left")}},
            QVariantMap{{"key", "wipeUp"}, {"name", tr("Wipe up")}},
            QVariantMap{{"key", "wipeDown"}, {"name", tr("Wipe down")}},
            QVariantMap{{"key", "zoom"}, {"name", tr("Zoom")}},
            QVariantMap{{"key", "zoomOut"}, {"name", tr("Zoom out")}},
            QVariantMap{{"key", "slideOver"}, {"name", tr("Slide over")}}};
}

void OperatorController::setTransition(const QString &kind)
{
    if (kind == m_transition || !core::show::transitionKindFromName(kind))
        return;
    m_transition = kind;
    QSettings().setValue(QStringLiteral("show/transition"), kind);
    applyTransition();
    emit transitionChanged();
}

void OperatorController::setTransitionMs(int ms)
{
    ms = std::clamp(ms, 100, 3000);
    if (ms == m_transitionMs)
        return;
    m_transitionMs = ms;
    QSettings().setValue(QStringLiteral("show/transitionMs"), ms);
    applyTransition();
    emit transitionChanged();
}

void OperatorController::setSlideTileWidth(int width)
{
    width = std::clamp(width, 150, 420);
    if (width == m_slideTileWidth)
        return;
    m_slideTileWidth = width;
    QSettings().setValue(QStringLiteral("view/slideTileWidth"), width);
    emit slideTileWidthChanged();
}

bool OperatorController::liveSound() const
{
    return liveVideo() || m_show.scene().audio.kind == Content::Kind::Video;
}

void OperatorController::setLiveVolume(double volume)
{
    volume = qBound(0.0, volume, 1.0);
    if (qFuzzyCompare(volume + 1.0, m_liveVolume + 1.0))
        return;
    m_liveVolume = volume;
    QSettings().setValue(QStringLiteral("view/liveVolume"), volume);
    // What plays now takes it in place (the output does not restart it).
    const Content &media = m_show.scene().layer(Layer::Media).content;
    if (media.kind == Content::Kind::Video && !media.videoPath.startsWith(QLatin1String("camera:"))) {
        Content changed = media;
        changed.volume = volume;
        m_show.setContent(Layer::Media, changed);
    }
    if (m_show.scene().audio.kind == Content::Kind::Video) {
        Content changed = m_show.scene().audio;
        changed.volume = volume;
        m_show.setAudio(changed);
    }
    emit liveVolumeChanged();
}

void OperatorController::setLiveVideoPreview(bool on)
{
    if (on == m_liveVideoPreview)
        return;
    m_liveVideoPreview = on;
    QSettings().setValue(QStringLiteral("view/liveVideoPreview"), on);
    emit liveVideoPreviewChanged();
}

void OperatorController::setMediaTileWidth(int width)
{
    width = std::clamp(width, 120, 300);
    if (width == m_mediaTileWidth)
        return;
    m_mediaTileWidth = width;
    QSettings().setValue(QStringLiteral("view/mediaTileWidth"), width);
    emit mediaTileWidthChanged();
}

void OperatorController::applyTransition()
{
    // Only a real change is a change of scene (a cut at start sends nothing).
    const auto transition = liveTransition();
    for (const Layer layer : {Layer::Slide, Layer::Media}) {
        if (m_show.scene().layer(layer).transition != transition)
            m_show.setTransition(layer, transition);
    }
}

core::show::Transition OperatorController::liveTransition() const
{
    const auto kind = *core::show::transitionKindFromName(m_transition);
    return kind == core::show::TransitionKind::Cut ? core::show::Transition::cut()
                                                   : core::show::Transition::of(kind, m_transitionMs);
}

core::show::Transition OperatorController::slideTransition(const SlideView &slide) const
{
    const auto kind = core::show::transitionKindFromName(slide.transition.value(QStringLiteral("kind")).toString());
    if (!kind)
        return liveTransition();
    if (*kind == core::show::TransitionKind::Cut)
        return core::show::Transition::cut();
    const int ms = slide.transition.value(QStringLiteral("durationMs")).toInt(500);
    return core::show::Transition::of(*kind, std::clamp(ms, 100, 3000));
}

void OperatorController::stepItem(int direction)
{
    if (!m_plan || m_plan->items.empty())
        return;
    // Where to step from: the plan item shown, else (a library song or
    // scripture is shown) the one that was live, else the start.
    int from = m_current >= 0 ? m_current : m_positionItem >= 0 ? m_positionItem : (direction > 0 ? -1 : int(m_plan->items.size()));
    // On from where a removed live song was in the plan.
    if (m_current < 0 && m_positionItem == removedItem && m_removedAt >= 0)
        from = direction > 0 ? m_removedAt - 1 : m_removedAt;
    for (int index = from + direction; index >= 0 && index < int(m_plan->items.size()); index += direction) {
        if (!m_plan->items[std::size_t(index)].slides.empty()) {
            selectItem(index);
            return;
        }
    }
}

bool OperatorController::playItem(int index)
{
    selectItem(index);
    const ItemView *view = selected();
    if (m_editMode || m_current != index || !view || view->slides.empty())
        return false;
    return goLive(0);
}

bool OperatorController::showSongById(const QString &presentationId, bool live)
{
    if (!m_db || presentationId.isEmpty() || m_editMode)
        return false;
    auto view = loadPresentationView(*m_db, presentationId);
    if (!view.ok() || view.value().kind != QLatin1String("SONG"))
        return false;
    m_librarySong = std::move(view).value();
    m_selectedSong = -1;
    for (int row = 0; row < m_songModel.rowCount(); ++row)
        if (m_songModel.get(row).value(QStringLiteral("presentationId")).toString() == presentationId)
            m_selectedSong = row;
    m_current = libraryItem;
    showSelected();
    return !live || goLive(0);
}

bool OperatorController::playSong(int row)
{
    if (!showSong(row))
        return false;
    return m_editMode || goLive(0);
}

bool OperatorController::useAsBackground(int row)
{
    // Edit mode never changes the screen.
    if (m_editMode)
        return false;
    const QVariantMap media = m_mediaModel.get(row);
    if (media.isEmpty() || media.value(QStringLiteral("kind")) == QLatin1String("audio"))
        return false;
    const QString path = media.value(QStringLiteral("path")).toString();
    Content background = media.value(QStringLiteral("kind")) == QLatin1String("video")
                             ? Content::video(path, true, 0.0, media.value("thumbnail").toUrl().toLocalFile())
                             : Content::image(path);
    background.fit = media.value(QStringLiteral("fit")).toString();
    m_manualBackground = true;
    m_show.setContent(Layer::Background, background);
    m_selectedMedia = row;
    emit stateChanged();
    return true;
}

bool OperatorController::itemHasOwnBackground() const
{
    const ItemView *view = selected();
    return view && view->ownBackground;
}

bool OperatorController::setItemBackground(int mediaRow)
{
    const QVariantMap media = m_mediaModel.get(mediaRow);
    const QString kind = media.value(QStringLiteral("kind")).toString();
    if (media.isEmpty() || (kind != QLatin1String("video") && kind != QLatin1String("image")))
        return false;
    QJsonObject background{{kind, media.value(QStringLiteral("path")).toString()}};
    if (kind == QLatin1String("video"))
        background.insert(QStringLiteral("poster"), media.value(QStringLiteral("thumbnail")).toUrl().toLocalFile());
    return setPresentationBackground(background);
}

bool OperatorController::clearItemBackground()
{
    return setPresentationBackground({});
}

bool OperatorController::isScriptureWindowItem(const ItemView &item)
{
    return item.presentationId.startsWith(QLatin1String("scripture:"));
}

bool OperatorController::setThemeBackground(core::data::ThemeTarget target, const QJsonObject &background)
{
    if (!m_db || m_editMode || !ensureDefaultThemes(*m_db).ok())
        return false;
    auto theme = defaultTheme(*m_db, target);
    if (!theme)
        return false;
    theme->background = background;
    if (!saveTheme(*m_db, *theme).ok())
        return false;
    refreshThemes();
    // What is live now follows, if it is of that kind and has no background
    // of its own.
    if (m_onAir) {
        const ItemView *live = item(m_positionItem);
        const bool scripture = live && live->kind == QLatin1String("BIBLE");
        const bool matches = live && !live->ownBackground
                             && (target == core::data::ThemeTarget::Scripture ? scripture : !scripture);
        if (matches) {
            const auto content = backgroundContent(background);
            m_manualBackground = false;
            m_show.setContent(Layer::Background, content ? *content : Content::empty());
        }
    }
    emit stateChanged();
    return true;
}

bool OperatorController::useForAllSongs(int mediaRow)
{
    const QJsonObject background = backgroundOfMedia(m_mediaModel.get(mediaRow));
    return !background.isEmpty() && setThemeBackground(core::data::ThemeTarget::Song, background);
}

bool OperatorController::useForAllScriptures(int mediaRow)
{
    const QJsonObject background = backgroundOfMedia(m_mediaModel.get(mediaRow));
    return !background.isEmpty() && setThemeBackground(core::data::ThemeTarget::Scripture, background);
}

bool OperatorController::clearBackgroundForAll(const QString &kind)
{
    return setThemeBackground(kind == QLatin1String("scripture") ? core::data::ThemeTarget::Scripture
                                                                 : core::data::ThemeTarget::Song, {});
}

QString OperatorController::backgroundForAll(const QString &kind) const
{
    if (!m_db)
        return {};
    const auto theme = defaultTheme(*m_db, kind == QLatin1String("scripture") ? core::data::ThemeTarget::Scripture
                                                                              : core::data::ThemeTarget::Song);
    if (!theme)
        return {};
    const QString path = theme->background.value(QStringLiteral("image")).toString(
        theme->background.value(QStringLiteral("video")).toString());
    return path.isEmpty() ? QString() : QFileInfo(path).completeBaseName();
}

bool OperatorController::setPresentationBackground(const QJsonObject &background)
{
    // A passage from the Scripture window is not kept in the library: a
    // picture dropped on it is the background of every passage (the
    // scripture theme's).
    if (const ItemView *view = selected(); view && isScriptureWindowItem(*view)) {
        if (!setThemeBackground(core::data::ThemeTarget::Scripture, background))
            return false;
        if (m_current == libraryItem && m_librarySong) {
            m_librarySong->background = background;
            if (m_onAir && m_positionItem == m_current) {
                const auto content = backgroundContent(background);
                m_manualBackground = false;
                m_show.setContent(Layer::Background, content ? *content : Content::empty());
            }
        }
        emit stateChanged();
        return true;
    }
    if (!setPresentationMeta(QStringLiteral("background"), background.isEmpty() ? QJsonValue() : QJsonValue(background)))
        return false;
    // Live now: the screen follows at once.
    if (m_onAir && m_positionItem == m_current) {
        if (const ItemView *now = selected()) {
            if (const auto content = backgroundContent(now->background)) {
                m_manualBackground = false;
                m_show.setContent(Layer::Background, *content);
            }
        }
    }
    emit stateChanged();
    return true;
}

QString OperatorController::slideTextForEdit(int index) const
{
    const ItemView *view = selected();
    if (!view || index < 0 || index >= int(view->slides.size()))
        return {};
    const SlideView &slide = view->slides[std::size_t(index)];
    if (!slide.mediaKind.isEmpty() || !slide.elements.isEmpty() || slide.hasTimer)
        return {};
    return slide.chords.contains(u'[') ? slide.chords : slide.text;
}

bool OperatorController::editSlideText(int index, const QString &text)
{
    using namespace core::data;
    const ItemView *view = selected();
    if (!m_db || !view || index < 0 || index >= int(view->slides.size()) || m_editMode)
        return false;
    const SlideView &slide = view->slides[std::size_t(index)];
    if (!slide.mediaKind.isEmpty() || !slide.elements.isEmpty() || slide.hasTimer || slide.slideId.isEmpty())
        return false;
    // The words, and the chords if any were typed ("[G]Amazing").
    QStringList words;
    bool hasChords = false;
    for (const QString &line : text.trimmed().split(u'\n')) {
        const auto split = core::songs::splitChords(line);
        words << split.text;
        hasChords = hasChords || split.chordPro.contains(u'[');
    }
    if (words.join(QString()).trimmed().isEmpty())
        return false;
    const QString presentationId = view->presentationId;
    const bool live = m_onAir && m_positionItem == m_current && m_positionSlide == index;
    const core::Status saved = m_db->inTransaction([&]() -> core::Status {
        auto stored = Repository<Slide>(*m_db).get(slide.slideId);
        if (!stored.ok())
            return stored.error();
        Slide s = stored.value();
        s.chords = hasChords ? text.trimmed() : QString();
        if (auto updated = Repository<Slide>(*m_db).update(s); !updated.ok())
            return updated;
        auto elements = Repository<Element>(*m_db).listChildren(slide.slideId);
        if (!elements.ok())
            return elements.error();
        bool first = true;
        for (Element e : elements.value()) {
            if (e.type != ElementType::Text)
                continue;
            if (first) {
                e.content = words.join(u'\n');
                if (auto updated = Repository<Element>(*m_db).update(e); !updated.ok())
                    return updated;
                first = false;
            } else if (auto removed = Repository<Element>(*m_db).remove(e.id); !removed.ok()) {
                return removed;
            }
        }
        return core::success();
    });
    if (!saved.ok()) {
        m_planMessage = tr("The slide could not be saved: %1").arg(saved.error().message);
        emit stateChanged();
        return false;
    }
    if (m_songs && view->kind == QLatin1String("SONG"))
        if (const auto indexed = m_songs->reindex(presentationId); !indexed.ok())
            qWarning("Song not reindexed: %s", qPrintable(indexed.error().message));
    refreshAfterEdit();
    if (live)
        goLive(index);
    emit stateChanged();
    return true;
}

int OperatorController::itemTextScale() const
{
    const ItemView *view = selected();
    return view ? view->textScale : 100;
}

bool OperatorController::changeTextSize(int step)
{
    const ItemView *view = selected();
    if (!view)
        return false;
    const int scale = step == 0 ? 100 : std::clamp(view->textScale + 10 * step, 50, 200);
    if (scale == view->textScale)
        return false;
    const bool live = m_onAir && m_positionItem == m_current;
    const int liveSlideIndex = m_positionSlide;
    if (!setPresentationMeta(QStringLiteral("textScale"), scale == 100 ? QJsonValue() : QJsonValue(scale)))
        return false;
    if (live && liveSlideIndex >= 0)
        goLive(liveSlideIndex);
    emit stateChanged();
    return true;
}

bool OperatorController::setPresentationMeta(const QString &key, const QJsonValue &value)
{
    using namespace core::data;
    const ItemView *view = selected();
    if (!m_db || !view || view->presentationId.isEmpty() || m_editMode)
        return false;
    auto presentation = Repository<Presentation>(*m_db).get(view->presentationId);
    if (!presentation.ok())
        return false;
    Presentation p = presentation.value();
    if (value.isUndefined() || value.isNull())
        p.metadata.remove(key);
    else
        p.metadata.insert(key, value);
    if (auto updated = Repository<Presentation>(*m_db).update(p); !updated.ok()) {
        m_planMessage = tr("Not kept: %1").arg(updated.error().message);
        emit stateChanged();
        return false;
    }
    refreshAfterEdit();
    return true;
}

QStringList OperatorController::cameras() const
{
    QStringList names;
    for (const QCameraDevice &device : QMediaDevices::videoInputs())
        names << device.description();
    return names;
}

bool OperatorController::useCameraAsBackground(const QString &name)
{
    if (m_editMode || name.trimmed().isEmpty())
        return false;
    m_manualBackground = true;
    m_show.setContent(Layer::Background, Content::video(QStringLiteral("camera:") + name, true, 0.0));
    emit stateChanged();
    return true;
}

bool OperatorController::cameraBackground() const
{
    const Content &background = m_show.scene().layer(Layer::Background).content;
    return background.kind == Content::Kind::Video
           && (background.videoPath.startsWith(QLatin1String("camera:")) || isLocalStream(background.videoPath));
}

bool OperatorController::isLocalStream(const QString &address, QString *why)
{
    const auto refuse = [why](const QString &reason) {
        if (why)
            *why = reason;
        return false;
    };
    const QUrl url(address.trimmed());
    static const QStringList schemes{"rtsp", "rtsps", "rtmp", "http", "https", "srt", "udp", "rtp"};
    if (!url.isValid() || !schemes.contains(url.scheme().toLower()) || url.host().isEmpty())
        return refuse(tr("Give the camera's address, e.g. rtsp://192.168.1.50/stream"));
    const QString host = url.host().toLower();
    const QHostAddress ip(host);
    if (!ip.isNull()) {
        const bool local = ip.isLoopback() || ip.isLinkLocal() || ip.isUniqueLocalUnicast() || ip.isPrivateUse()
                           || ip.isInSubnet(QHostAddress(QStringLiteral("10.0.0.0")), 8)
                           || ip.isInSubnet(QHostAddress(QStringLiteral("172.16.0.0")), 12)
                           || ip.isInSubnet(QHostAddress(QStringLiteral("192.168.0.0")), 16)
                           || ip.isInSubnet(QHostAddress(QStringLiteral("169.254.0.0")), 16);
        if (!local)
            return refuse(tr("Lumen only shows cameras on this network, not from the internet"));
        return true;
    }
    // A name: this network's own (camera.local, or a plain name with no dots).
    if (host.endsWith(QLatin1String(".local")) || host.endsWith(QLatin1String(".lan")) || host.endsWith(QLatin1String(".home.arpa"))
        || !host.contains(u'.'))
        return true;
    return refuse(tr("Lumen only shows cameras on this network, not from the internet"));
}

bool OperatorController::useStreamAsBackground(const QString &address)
{
    QString why;
    if (m_editMode || !isLocalStream(address, &why)) {
        m_streamProblem = why;
        emit stateChanged();
        return false;
    }
    m_streamProblem.clear();
    const QString url = address.trimmed();
    m_manualBackground = true;
    m_show.setContent(Layer::Background, Content::video(url, true, 0.0));
    QStringList recent = recentStreams();
    recent.removeAll(url);
    recent.prepend(url);
    QSettings().setValue(QStringLiteral("camera/streams"), QStringList(recent.mid(0, 5)));
    emit stateChanged();
    return true;
}

QStringList OperatorController::recentStreams() const
{
    return QSettings().value(QStringLiteral("camera/streams")).toStringList();
}

void OperatorController::stopCamera()
{
    if (cameraBackground())
        clearLayer(QStringLiteral("background"));
}

void OperatorController::setLiveCameraInput(bool on)
{
    if (on == m_liveCameraInput)
        return;
    m_liveCameraInput = on;
    QSettings().setValue(QStringLiteral("advanced/liveCameraInput"), on);
    if (!on)
        stopCameraLive();
    m_liveCameraMessage.clear();
    emit liveCameraChanged();
}

bool OperatorController::liveCameraShown() const
{
    const Content &media = m_show.scene().layer(Layer::Media).content;
    return media.kind == Content::Kind::Video && media.videoPath.startsWith(QLatin1String("camera:"));
}

bool OperatorController::showCameraLive(const QString &name)
{
    const auto refuse = [this](const QString &why) {
        m_liveCameraMessage = why;
        emit liveCameraChanged();
        return false;
    };
    if (!m_liveCameraInput)
        return refuse(tr("Turn on Live camera input first"));
    if (m_editMode || name.trimmed().isEmpty())
        return refuse(tr("Choose a camera"));
    if (!cameras().contains(name))
        return refuse(tr("%1 is not connected. Plug it in and press Camera again.").arg(name));
    m_liveCameraMessage.clear();
    m_show.setContent(Layer::Media, Content::video(QStringLiteral("camera:") + name, true, 0.0));
    emit liveCameraChanged();
    emit stateChanged();
    return true;
}

void OperatorController::stopCameraLive()
{
    if (liveCameraShown())
        clearLayer(QStringLiteral("media"));
}

void OperatorController::setLogoMedia(const QString &path)
{
    using core::show::Content;
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        m_logoMedia.clear();
        m_show.setLogoContent(core::show::Scene{}.logoContent);
    } else {
        m_logoMedia = path;
        m_show.setLogoContent(MediaLibrary::isVideo(path) ? Content::video(path, true, 0.0) : Content::image(path));
    }
    emit stateChanged();
}

bool OperatorController::useAsLogo(int row)
{
    const QString path = m_mediaModel.get(row).value(QStringLiteral("path")).toString();
    if (path.isEmpty())
        return false;
    setLogoMedia(path);
    emit logoMediaChanged(m_logoMedia);
    return true;
}

void OperatorController::resetLogo()
{
    setLogoMedia({});
    emit logoMediaChanged({});
}

bool OperatorController::removeMedia(int row)
{
    const QVariantMap media = m_mediaModel.get(row);
    const QString id = media.value(QStringLiteral("presentationId")).toString();
    if (!m_mediaLibrary || id.isEmpty())
        return false;
    // Off the screen first if it is up there.
    const QString path = media.value(QStringLiteral("path")).toString();
    for (const Layer layer : {Layer::Media, Layer::Background}) {
        const Content &content = m_show.scene().layer(layer).content;
        if (!path.isEmpty() && (content.videoPath == path || content.imagePath == path))
            m_show.setContent(layer, Content::empty());
    }
    core::data::RemovedRows rows;
    QStringList thumbnails;
    const auto removed = m_mediaLibrary->remove(id, &rows, &thumbnails);
    if (!removed.ok()) {
        m_mediaSummary = tr("Not removed: %1").arg(removed.error().message);
        emit stateChanged();
        return false;
    }
    m_mediaSummary = removed.value() > 0
                         ? tr("Removed \"%1\" from the library and %2 plan item(s)").arg(media.value(QStringLiteral("title")).toString()).arg(removed.value())
                         : tr("Removed \"%1\" from the library (the file is still on disk)").arg(media.value(QStringLiteral("title")).toString());
    const QString title = media.value(QStringLiteral("title")).toString();
    addRemoval(std::move(rows), tr("Removed \"%1\"").arg(title), tr("remove %1").arg(title), thumbnails);
    if (m_selectedMedia == row)
        m_selectedMedia = -1;
    if (m_librarySong && m_librarySong->presentationId == id) {
        m_librarySong.reset();
        if (m_current == libraryItem)
            m_current = -1;
    }
    refreshMedia();
    if (m_plan && removed.value() > 0)
        reloadPlan(m_current < int(m_plan->items.size()) ? m_current : -1);
    emit stateChanged();
    return true;
}

void OperatorController::reloadSongsAndPlan(int current, const QString &key)
{
    m_songTotal = -1;
    searchSongs(m_search);
    if (m_libraryPreview.value(QStringLiteral("kind")) == QLatin1String("song")) {
        m_libraryPreview.clear(); // its row is another song's now
        emit libraryPreviewChanged();
    }
    // A song shown from the library may have gained or lost its second language.
    if (m_librarySong && m_librarySong->kind == QLatin1String("SONG")) {
        if (auto view = loadPresentationView(*m_db, m_librarySong->presentationId); view.ok())
            m_librarySong = std::move(view).value();
    }
    if (m_plan)
        reloadPlan(std::max(current, 0));
    if (current == libraryItem || current == removedItem) {
        m_current = current;
        showSelected();
    } else if (m_plan) {
        for (int i = 0; i < int(m_plan->items.size()); ++i) {
            if (keyOf(m_plan->items[std::size_t(i)]) == key)
                selectItem(i);
        }
    } else {
        showSelected();
    }
}

bool OperatorController::removeSong(int row)
{
    const QVariantMap song = m_songModel.get(row);
    const QString id = song.value(QStringLiteral("presentationId")).toString();
    const QString title = song.value(QStringLiteral("title")).toString();
    if (!m_db || !m_songs || id.isEmpty() || m_editMode)
        return false;

    std::optional<ItemView> live;
    if (const ItemView *view = liveView(); view && m_positionItem != removedItem && view->presentationId == id)
        live = *view;
    const int shown = m_current;
    const QString shownKey = selected() ? keyOf(*selected()) : QString();
    const bool shownRemoved = selected() && selected()->presentationId == id;
    // How many of the plan's items stay before an index.
    const auto keptBefore = [&](int index) {
        int kept = 0;
        for (int i = 0; m_plan && i < index && i < int(m_plan->items.size()); ++i)
            kept += m_plan->items[std::size_t(i)].presentationId != id;
        return kept;
    };
    const int shownAt = keptBefore(shown);
    const int liveAt = live && m_positionItem >= 0 ? keptBefore(m_positionItem) : -1;

    core::data::RemovedRows rows;
    const auto removed = m_songs->remove(id, &rows);
    if (!removed.ok()) {
        m_importSummary = tr("Not removed: %1").arg(removed.error().message);
        emit stateChanged();
        return false;
    }

    // Nothing is sent to the output. A live song's slides are kept so that
    // Next, Previous and the stage display carry on with what is up.
    QString liveKey;
    if (live) {
        liveKey = m_positionKey;
        live->planItemId.clear();
        m_removedLive = std::move(live);
        m_removedAt = liveAt;
        m_positionItem = removedItem;
        m_positionKey = keyOf(*m_removedLive);
    }
    if (m_librarySong && m_librarySong->presentationId == id)
        m_librarySong.reset();

    int current = shown;
    QString key = shownKey;
    if (shownRemoved && m_removedLive && m_removedLive->presentationId == id) {
        current = removedItem;
    } else if (shownRemoved) {
        // The next item in its place (the live one, from a library song).
        current = shown >= 0 ? shownAt : std::max(m_positionItem, 0);
        key.clear();
    }

    const QString notice = removed.value() > 0
                               ? tr("Removed \"%1\" from the library and %2 plan item(s)").arg(title).arg(removed.value())
                               : tr("Removed \"%1\"").arg(title);
    addRemoval(std::move(rows), notice, tr("remove %1").arg(title));
    m_removals.back().songId = id;
    m_removals.back().liveKey = liveKey;
    m_selectedSong = -1;
    m_chosenSong = -1;
    reloadSongsAndPlan(current, key);
    refreshSavedPlans();
    emit stateChanged();
    return true;
}

bool OperatorController::addMediaToPlan(int row)
{
    return addPresentationToPlan(m_mediaModel.get(row).value(QStringLiteral("presentationId")).toString());
}

void OperatorController::attachPresentations(PresentationLibrary &decks, DeckImporter::Options options)
{
    m_decks = &decks;
    m_deckOptions = options;
    refreshDecks();
}

void OperatorController::refreshDecks()
{
    if (!m_decks)
        return;
    auto rows = m_decks->list();
    QList<QVariantMap> list;
    if (rows.ok()) {
        for (const DeckRow &row : rows.value()) {
            list << QVariantMap{{"title", row.title},
                                {"slides", row.slides},
                                {"thumbnail", row.thumbnail.isEmpty() ? QUrl() : QUrl::fromLocalFile(row.thumbnail)},
                                {"presentationId", row.presentationId},
                                {"method", row.method}};
        }
    }
    m_deckModel.setRows(list);
    m_selectedDeck = -1;
    emit stateChanged();
}

bool OperatorController::importPresentations(const QList<QUrl> &urls)
{
    if (!m_decks || m_decksBusy)
        return false;
    QStringList paths;
    for (const QUrl &url : urls)
        paths << (url.isLocalFile() ? url.toLocalFile() : url.toString());
    m_decksBusy = true;
    m_deckSummary = tr("Importing…");
    emit stateChanged();

    // Drawing runs on a worker thread; storing happens back here, on the
    // database's thread.
    auto rendered = std::make_shared<std::vector<PresentationLibrary::Rendered>>();
    QThread *worker = QThread::create([rendered, paths, known = m_decks->knownHashes(),
                                       folder = m_decks->slideFolder(), options = m_deckOptions] {
        *rendered = PresentationLibrary::render(paths, known, folder, options);
    });
    connect(worker, &QThread::finished, this, [this, worker, rendered] {
        worker->deleteLater();
        const DeckImportReport report = m_decks->store(*rendered);
        m_decksBusy = false;
        m_deckSummary = report.summary();
        m_deckDetails = report.messages.join(u'\n');
        refreshDecks();
        emit decksImported(m_deckSummary);
    });
    worker->start();
    return true;
}

bool OperatorController::showDeck(int row)
{
    const QString id = m_deckModel.get(row).value(QStringLiteral("presentationId")).toString();
    if (!m_db || id.isEmpty())
        return false;
    auto view = loadPresentationView(*m_db, id);
    if (!view.ok() || !showItem(std::move(view).value()))
        return false;
    m_selectedDeck = row;
    emit stateChanged();
    return true;
}

bool OperatorController::addDeckToPlan(int row)
{
    return addPresentationToPlan(m_deckModel.get(row).value(QStringLiteral("presentationId")).toString());
}

QString OperatorController::previewVideo() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    if (!view || index < 0)
        return {};
    const SlideView &slide = view->slides[std::size_t(index)];
    return slide.mediaKind == QLatin1String("video") ? slide.mediaPath : QString();
}

void OperatorController::updatePreviewVideo()
{
    const QString path = previewVideo();
    if (path == m_previewVideo)
        return;
    m_previewVideo = path;
    if (!path.isEmpty())
        emit previewVideoChanged(path);
}

QUrl OperatorController::previewPoster() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    if (!view || index < 0 || view->slides[std::size_t(index)].thumbnail.isEmpty())
        return {};
    return QUrl::fromLocalFile(view->slides[std::size_t(index)].thumbnail);
}

void OperatorController::setOutputStatus(const QJsonObject &status)
{
    const QJsonObject video = status.value(QStringLiteral("videoPosition")).toObject();
    const QString path = video.value(QStringLiteral("path")).toString();
    const qint64 position = video.value(QStringLiteral("positionMs")).toInteger();
    const qint64 duration = video.value(QStringLiteral("durationMs")).toInteger();
    const bool playing = video.value(QStringLiteral("playing")).toBool();
    if (path != m_livePath || position != m_livePositionMs || duration != m_liveDurationMs || playing != m_livePlaying) {
        const bool otherVideo = path != m_livePath; // liveVideo may change
        m_livePath = path;
        m_livePositionMs = position;
        m_liveDurationMs = duration;
        m_livePlaying = playing;
        emit videoPositionChanged();
        if (otherVideo)
            emit stateChanged();
    }
    // A video in a loop: on to the next slide when it ends (the operator's
    // pause, before the end, holds it).
    if (m_loopOn && m_loopWaitsForVideo && videoEnded())
        advanceLive();

    QHash<QString, QString> errors;
    for (const QJsonValue &v : status.value(QStringLiteral("videoErrors")).toArray())
        errors.insert(v.toObject().value(QStringLiteral("path")).toString(), v.toObject().value(QStringLiteral("message")).toString());
    if (errors == m_videoErrors)
        return;
    m_videoErrors = errors;
    emit stateChanged();
}

QString OperatorController::problemFor(const QString &path) const
{
    const auto it = m_videoErrors.constFind(path);
    if (path.isEmpty() || it == m_videoErrors.cend())
        return {};
    return tr("\"%1\" cannot be played: %2").arg(QFileInfo(path).fileName(), it.value());
}

QString OperatorController::liveProblem() const
{
    for (const Layer layer : {Layer::Media, Layer::Background}) {
        const Content &content = m_show.scene().layer(layer).content;
        if (content.kind == Content::Kind::Video) {
            if (const QString problem = problemFor(content.videoPath); !problem.isEmpty())
                return problem;
        }
    }
    return {};
}

QString OperatorController::previewProblem() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    if (!view || index < 0 || index >= int(view->slides.size()))
        return {};
    const SlideView &slide = view->slides[std::size_t(index)];
    return slide.mediaKind == QLatin1String("video") ? problemFor(slide.mediaPath) : QString();
}

QUrl OperatorController::livePoster() const
{
    const Content &media = m_show.scene().layer(Layer::Media).content;
    if (media.kind == Content::Kind::Image)
        return QUrl::fromLocalFile(media.imagePath);
    if (media.kind == Content::Kind::Video && !media.imagePath.isEmpty())
        return QUrl::fromLocalFile(media.imagePath);
    return {};
}

bool OperatorController::showItem(ItemView item)
{
    if (item.slides.empty())
        return false;
    takeScriptureBackground(item);
    m_librarySong = std::move(item);
    m_selectedSong = -1;
    m_current = libraryItem;
    showSelected();
    return true;
}

// A passage from the Scripture window takes the scripture theme's background
// as it is now (it may have changed since the passage was made).
void OperatorController::takeScriptureBackground(ItemView &item) const
{
    if (isScriptureWindowItem(item) && !item.ownBackground && m_db) {
        if (const auto theme = defaultTheme(*m_db, core::data::ThemeTarget::Scripture))
            item.background = theme->background;
    }
}

bool OperatorController::resendLive(ItemView item, int index)
{
    if (m_editMode || !m_onAir || m_positionItem != libraryItem || keyOf(item) != m_positionKey || index < 0
        || index >= int(item.slides.size()))
        return false;
    takeScriptureBackground(item);
    m_librarySong = std::move(item);
    m_selectedSong = -1;
    // Reading on its own goes on, from the start of the new slide.
    const bool reading = m_readingOn && !m_readingPaused;
    m_readingStep = true;
    const bool sent = goLiveFrom(*m_librarySong, libraryItem, index);
    m_readingStep = false;
    if (sent && reading)
        scheduleReading();
    if (m_current == libraryItem)
        showSelected();
    return sent;
}

void OperatorController::refreshThemes()
{
    if (!m_db)
        return;
    auto restyle = [this](ItemView &item) {
        // A passage (in the plan or from the Scripture window) without a
        // background of its own takes the scripture theme's as it is now.
        if (item.presentationId.startsWith(QLatin1String("scripture:"))) {
            if (!item.ownBackground) {
                if (const auto theme = defaultTheme(*m_db, core::data::ThemeTarget::Scripture))
                    item.background = theme->background;
            }
            return;
        }
        if (item.presentationId.isEmpty())
            return;
        auto presentation = core::data::Repository<core::data::Presentation>(*m_db).get(item.presentationId);
        if (!presentation.ok())
            return;
        if (const auto theme = themeFor(*m_db, presentation.value())) {
            const QJsonObject own = item.background; // a background of its own stays
            applyTheme(item, theme->style, theme->background);
            if (item.ownBackground)
                item.background = own;
        }
    };
    if (m_plan) {
        for (ItemView &item : m_plan->items)
            restyle(item);
    }
    if (m_librarySong)
        restyle(*m_librarySong);
    emit stateChanged();
}

bool OperatorController::addSongToPlan(int row)
{
    return addPresentationToPlan(m_songModel.get(row).value(QStringLiteral("presentationId")).toString());
}

bool OperatorController::addPresentationToPlan(const QString &id)
{
    using namespace core::data;
    if (!m_db || id.isEmpty())
        return false;
    rememberPlan();
    // Named for the Undo tip (unless the change is part of a larger one).
    if (!m_planUndo.empty() && m_planUndo.back().label.isEmpty()) {
        if (auto presentation = Repository<Presentation>(*m_db).get(id); presentation.ok())
            m_planUndo.back().label = tr("add %1").arg(presentation.value().title);
    }

    PlanItem added;
    const auto stored = m_db->inTransaction([&]() -> core::Status {
        if (!m_plan) {
            auto plan = Repository<Plan>(*m_db).create({.name = tr("Sunday Service"), .date = QDate::currentDate()});
            if (!plan.ok())
                return plan.error();
            m_plan = PlanView{plan.value().id, plan.value().name, plan.value().date, {}};
        }
        auto item = Repository<PlanItem>(*m_db).create(
            {.planId = m_plan->id, .position = int(m_plan->items.size()), .presentationId = id});
        if (!item.ok())
            return item.error();
        added = item.value();
        return core::success();
    });
    if (!stored.ok()) {
        qWarning("Song not added to the plan: %s", qPrintable(stored.error().message));
        m_planMessage = tr("Not added to the plan: %1").arg(stored.error().message);
        emit stateChanged();
        return false;
    }
    auto view = loadPresentationView(*m_db, id);
    if (!view.ok())
        return false;
    view.value().planItemId = added.id;
    m_plan->items.push_back(std::move(view).value());

    m_planModel.setRows(planRows());
    refreshSavedPlans();
    if (m_current == -1)
        selectItem(0);
    emit stateChanged();
    return true;
}

QString OperatorController::importSongs(const QList<QUrl> &urls)
{
    if (!m_songs)
        return {};
    QStringList paths;
    for (const QUrl &url : urls)
        paths << (url.isLocalFile() ? url.toLocalFile() : url.toString());
    const auto report = m_songs->importFiles(paths);
    QStringList summary{tr("%n imported", nullptr, report.imported)};
    if (report.skipped > 0)
        summary << tr("%n skipped", nullptr, report.skipped);
    if (report.failed > 0)
        summary << tr("%n failed", nullptr, report.failed);
    m_importSummary = summary.join(QStringLiteral(", "));
    m_importDetails = report.messages.join(u'\n');
    // The whole result in words, with why for each one left out.
    QStringList whole{tr("%n song(s) added", nullptr, report.imported),
                      tr("%n already in the library, not added again", nullptr, report.skipped),
                      tr("%n could not be imported", nullptr, report.failed)};
    const auto list = [&whole](const QString &heading, const QStringList &lines) {
        if (!lines.isEmpty())
            whole << QString() << heading << lines;
    };
    list(tr("Could not be imported:"), report.failures);
    list(tr("Already in the library:"), report.duplicates);
    list(tr("To check:"), report.warnings);
    m_importReport = whole.join(u'\n');
    searchSongs(m_search);
    // One song: open it in the editor, to check its verses and choruses and
    // set the order (a Word document's labels are not always clear).
    if (report.presentationIds.size() == 1 && m_db) {
        const QString id = report.presentationIds.first();
        if (auto view = loadPresentationView(*m_db, id); view.ok()) {
            m_librarySong = std::move(view).value();
            m_selectedSong = -1;
            for (int row = 0; row < m_songModel.rowCount(); ++row)
                if (m_songModel.get(row).value(QStringLiteral("presentationId")).toString() == id)
                    m_selectedSong = row;
            m_current = libraryItem;
            showSelected();
            setMode(QStringLiteral("edit"));
        }
    }
    emit stateChanged();
    // Moving a library over from another program, or files that could not be
    // read among several: show the report. Otherwise the summary says it
    // (click it for the report).
    if (report.imported + report.skipped + report.failed > 1 && (report.fromOtherProgram || report.failed > 0))
        emit importFinished();
    return m_importSummary;
}

QVariantList OperatorController::findEasyWorship(const QUrl &folder) const
{
    QStringList roots;
    if (!folder.isEmpty()) {
        roots << (folder.isLocalFile() ? folder.toLocalFile() : folder.toString());
    } else {
#ifdef Q_OS_WIN
        // EasyWorship keeps its profiles in the public Documents folder.
        if (const QString shared = qEnvironmentVariable("PUBLIC"); !shared.isEmpty())
            roots << QDir::fromNativeSeparators(shared) + QStringLiteral("/Documents/Softouch");
        roots << QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/Softouch");
#endif
    }
    QVariantList out;
    for (const QString &root : std::as_const(roots)) {
        for (const auto &library : core::songs::findEasyWorshipLibraries(root))
            out << QVariantMap{{QStringLiteral("profile"), library.profile},
                               {QStringLiteral("folder"), QDir::toNativeSeparators(QFileInfo(library.songsDb).path())},
                               {QStringLiteral("url"), QUrl::fromLocalFile(library.songsDb)},
                               {QStringLiteral("songs"), library.songs}};
    }
    return out;
}

void OperatorController::setOutputConnected(bool connected)
{
    if (connected == m_outputConnected)
        return;
    m_outputConnected = connected;
    emit stateChanged();
}

const ItemView *OperatorController::item(int index) const
{
    if (index == libraryItem)
        return m_librarySong ? &*m_librarySong : nullptr;
    if (index == removedItem)
        return m_removedLive ? &*m_removedLive : nullptr;
    if (!m_plan || index < 0 || index >= int(m_plan->items.size()))
        return nullptr;
    return &m_plan->items[std::size_t(index)];
}

QString OperatorController::planName() const
{
    return m_plan ? m_plan->name : tr("No service plan");
}

QString OperatorController::planDetail() const
{
    if (!m_plan)
        return tr("Create or open a plan to begin");
    const QString date = m_plan->date.isValid()
                             ? QLocale().toString(m_plan->date, QLocale::ShortFormat)
                             : tr("No date");
    const int items = int(m_plan->items.size());
    if (items == 1)
        return tr("%1 · 1 item").arg(date);
    return tr("%1 · %n item(s)", nullptr, int(items)).arg(date);
}

QString OperatorController::itemTitle() const
{
    const ItemView *view = selected();
    return view ? view->title : QString();
}

QString OperatorController::itemDetail() const
{
    const ItemView *view = selected();
    return view ? view->detail : QString();
}

QVariantList OperatorController::arrangement() const
{
    QVariantList chips;
    if (const ItemView *view = selected()) {
        for (const ArrangementChip &chip : view->chips) {
            chips << QVariantMap{{"label", chip.label},
                                 {"background", chip.background},
                                 {"foreground", chip.foreground}};
        }
    }
    return chips;
}

QString OperatorController::keyOf(const ItemView &item)
{
    return item.planItemId.isEmpty() ? QStringLiteral("song:") + item.presentationId
                                     : QStringLiteral("plan:") + item.planItemId;
}

bool OperatorController::positionIsSelected() const
{
    const ItemView *view = selected();
    return view && m_positionItem == m_current && keyOf(*view) == m_positionKey;
}

int OperatorController::liveSlide() const
{
    return m_onAir && positionIsSelected() ? m_positionSlide : -1;
}

int OperatorController::previewSlide() const
{
    const ItemView *view = selected();
    if (!view || view->slides.empty())
        return -1;
    if (m_chosenPreview >= 0 && m_chosenPreview < int(view->slides.size()) && keyOf(*view) == m_chosenKey)
        return m_chosenPreview;
    if (positionIsSelected() && m_positionSlide >= 0) {
        const int next = m_positionSlide + 1;
        return next < int(view->slides.size()) ? next : -1;
    }
    return 0;
}

QString OperatorController::liveText() const
{
    const Content &content = m_show.scene().layer(Layer::Slide).content;
    // A countdown slide's text is its label.
    return content.kind == Content::Kind::Text || content.kind == Content::Kind::Timer ? content.text : QString();
}

QString OperatorController::previewText() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    return view && index >= 0 ? view->slides[std::size_t(index)].text : QString();
}

QVariantMap OperatorController::previewStyle() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    if (!view || index < 0 || !view->style)
        return {};
    return styleWithSize(*view->style, view->slides[std::size_t(index)].fontSize).toVariantMap();
}

QString OperatorController::previewFooter() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    return view && index >= 0 ? view->slides[std::size_t(index)].footer : QString();
}

QColor OperatorController::previewBackground() const
{
    const ItemView *view = selected();
    if (view) {
        if (const auto background = backgroundContent(view->background); background && background->kind == Content::Kind::Colour)
            return background->colour;
    }
    return QColor(Qt::black);
}

QVariantMap OperatorController::liveStyle() const
{
    return m_show.scene().layer(Layer::Slide).content.style.toVariantMap();
}

QString OperatorController::liveFooter() const
{
    return m_show.scene().layer(Layer::Slide).content.footer;
}

QColor OperatorController::liveBackground() const
{
    const Content &background = m_show.scene().layer(Layer::Background).content;
    return background.kind == Content::Kind::Colour ? background.colour : QColor(Qt::black);
}

QVariantMap OperatorController::frameContent(const Content &content)
{
    QString kind = QStringLiteral("empty");
    QUrl video;
    switch (content.kind) {
    case Content::Kind::Colour: kind = QStringLiteral("colour"); break;
    case Content::Kind::Image: kind = QStringLiteral("image"); break;
    case Content::Kind::Video:
        kind = QStringLiteral("video");
        // A camera or a network stream stays with the output: opening it a
        // second time here could take the device away from it. A missing
        // file is not tried (the output says what is wrong).
        if (!content.videoPath.startsWith(QLatin1String("camera:")) && !content.videoPath.contains(QLatin1String("://"))
            && QFileInfo::exists(content.videoPath))
            video = QUrl::fromLocalFile(content.videoPath);
        break;
    default: break;
    }
    return {{"kind", kind},
            {"colour", content.kind == Content::Kind::Colour ? content.colour : QColor(Qt::black)},
            {"image", content.imagePath.isEmpty() ? QUrl() : QUrl::fromLocalFile(content.imagePath)},
            {"video", video},
            {"loop", content.loop},
            {"trimInMs", double(content.trimInMs)},
            {"trimOutMs", double(content.trimOutMs)},
            {"fit", content.fit}};
}

QVariantMap OperatorController::liveBackgroundContent() const
{
    return frameContent(m_show.scene().layer(Layer::Background).content);
}

QVariantMap OperatorController::liveMediaContent() const
{
    return frameContent(m_show.scene().layer(Layer::Media).content);
}

QVariantMap OperatorController::liveProps() const
{
    const Content &props = m_show.scene().layer(Layer::Props).content;
    return props.kind == Content::Kind::Prop ? props.prop.toVariantMap() : QVariantMap();
}

QVariantMap OperatorController::previewBackgroundContent() const
{
    const ItemView *view = selected();
    if (view) {
        if (const auto background = backgroundContent(view->background)) {
            QVariantMap content = frameContent(*background);
            content.insert(QStringLiteral("video"), QUrl()); // its poster: one decoder (Live's) is enough
            return content;
        }
    }
    return frameContent(Content::empty());
}

QString OperatorController::liveLabel() const
{
    return m_onAir ? m_positionLabel : tr("Nothing live");
}

QVariantList OperatorController::layers() const
{
    auto describe = [this](Layer layer) -> QVariantMap {
        const Content &content = m_show.scene().layer(layer).content;
        QString value;
        switch (content.kind) {
        case Content::Kind::Empty: value = tr("Off"); break;
        case Content::Kind::Colour: value = tr("Colour %1").arg(content.colour.name().toUpper()); break;
        case Content::Kind::Image: value = QFileInfo(content.imagePath).fileName(); break;
        case Content::Kind::Video:
            value = content.videoPath.startsWith(QLatin1String("camera:"))
                        ? tr("Camera: %1").arg(content.videoPath.mid(7))
                    : isLocalStream(content.videoPath) ? tr("Network camera: %1").arg(QUrl(content.videoPath).host())
                        : (content.loop ? tr("Motion loop: %1") : tr("Video: %1")).arg(QFileInfo(content.videoPath).completeBaseName());
            break;
        case Content::Kind::Text:
            value = (layer == Layer::Slide && m_onAir) ? liveLabel() : content.text.section(u'\n', 0, 0);
            break;
        case Content::Kind::Timer:
            value = content.text.isEmpty() ? tr("Timer") : tr("Timer: %1").arg(content.text.section(u'\n', 0, 0));
            break;
        case Content::Kind::Cued:
            value = tr("Following the backing track");
            break;
        case Content::Kind::Composed:
            value = (layer == Layer::Slide && m_onAir) ? liveLabel() : tr("Slide");
            break;
        case Content::Kind::Prop: {
            QStringList parts;
            if (content.prop.contains("lowerThird"))
                parts << tr("Lower third: %1").arg(content.prop.value("lowerThird").toObject().value("line1").toString());
            if (content.prop.contains("bug"))
                parts << tr("Logo");
            if (content.prop.contains("fullScreen"))
                parts << tr("Full screen: %1").arg(content.prop.value("fullScreen").toObject().value("heading").toString());
            if (content.prop.contains("centre"))
                parts << tr("Centre text: %1").arg(content.prop.value("centre").toObject().value("heading").toString());
            value = parts.join(QStringLiteral(" + "));
            break;
        }
        }
        return {{"name", layerName(layer).replace(0, 1, layerName(layer).at(0).toUpper())},
                {"value", value},
                {"active", !content.isEmpty()},
                {"key", layerName(layer)}};
    };
    // Top to bottom, as in the mockup.
    QVariantList list{describe(Layer::Messages), describe(Layer::Props), describe(Layer::Slide),
            describe(Layer::Media), describe(Layer::Background)};
    // Sound beside the slides (not a layer; Stop or Clear All ends it).
    const Content &audio = m_show.scene().audio;
    list << QVariantMap{{"name", tr("Audio")},
                        {"value", audio.isEmpty() ? tr("Off") : (audio.loop ? tr("Looping: %1") : tr("Playing: %1")).arg(QFileInfo(audio.videoPath).completeBaseName())},
                        {"active", !audio.isEmpty()},
                        {"key", "audio"}};
    return list;
}

void OperatorController::setMode(const QString &mode)
{
    const bool edit = mode == QLatin1String("edit") && m_editAvailable;
    if (edit == m_editMode)
        return;
    m_editMode = edit;
    m_selected = qMax(0, liveSlide());
    emit stateChanged();
}

void OperatorController::selectItem(int index)
{
    if (!item(index)) {
        // Nothing to select (a new or emptied plan): the slide grid empties
        // too, rather than keep the last item's slides.
        if (m_current == -1)
            showSelected();
        return;
    }
    if (index == m_current)
        return;
    m_current = index;
    showSelected();
}

int OperatorController::liveSlideOf(const ItemView &item) const
{
    const int index = m_positionSlide;
    if (!m_onAir || keyOf(item) != m_positionKey || index < 0 || index >= int(item.slides.size())
        || m_show.scene().layer(Layer::Slide).content.isEmpty())
        return -1;
    const QString &group = item.slides[std::size_t(index)].group;
    return m_positionLabel == tr("%1 · slide %2").arg(group).arg(index + 1) ? index : -1;
}

bool OperatorController::isShown(const ItemView &item) const
{
    const ItemView *view = selected();
    return view && keyOf(*view) == keyOf(item) && view->slides.size() == item.slides.size()
           && std::equal(view->slides.begin(), view->slides.end(), item.slides.begin(),
                         [](const SlideView &a, const SlideView &b) { return a.group == b.group; });
}

bool OperatorController::previewSlideAt(int index)
{
    const ItemView *view = selected();
    if (!view || index < 0 || index >= int(view->slides.size()))
        return false;
    // The slide on air: Next goes on from it as usual.
    m_chosenPreview = index == liveSlide() ? -1 : index;
    m_chosenKey = keyOf(*view);
    emit stateChanged();
    return true;
}

void OperatorController::showSelected()
{
    m_selected = 0;
    m_chosenPreview = -1;
    QList<QVariantMap> rows;
    if (const ItemView *view = selected()) {
        for (const SlideView &slide : view->slides) {
            rows << QVariantMap{{"group", slide.group}, {"colour", slide.colour}, {"text", slide.text},
                                {"thumbnail", slide.thumbnail.isEmpty() ? QUrl() : QUrl::fromLocalFile(slide.thumbnail)},
                                // Slides laid out by position (editor slides, scripture
                                // side by side): the card draws them as they are.
                                {"elements", slide.elements.toVariantList()}};
        }
    }
    m_slideModel.setRows(rows);
    emit stateChanged();
}

void OperatorController::activateSlide(int index)
{
    if (m_editMode) {
        const ItemView *view = selected();
        if (view && index >= 0 && index < int(view->slides.size())) {
            m_selected = index;
            emit stateChanged();
        }
        return;
    }
    goLive(index);
}

bool OperatorController::goLive(int index)
{
    const ItemView *view = selected();
    return view && goLiveFrom(*view, m_current, index);
}

const ItemView *OperatorController::liveView() const
{
    if (!m_onAir)
        return nullptr;
    const ItemView *view = item(m_positionItem);
    return view && keyOf(*view) == m_positionKey ? view : nullptr;
}

namespace {
QTime loopTime(const QString &text)
{
    QTime time = QTime::fromString(text, QStringLiteral("HH:mm:ss"));
    return time.isValid() ? time : QTime::fromString(text, QStringLiteral("HH:mm"));
}
} // namespace

// The announcement loop (the item's "Auto" time): each slide for its time,
// a video until it ends, round and round until the "stop at" time (today's,
// if still ahead) or until the operator sends something else.
void OperatorController::restartAdvance(const ItemView &view)
{
    m_advanceTimer.stop();
    m_loopStopTimer.stop();
    m_loopWaitsForVideo = false;
    const bool wasOn = m_loopOn;
    m_loopOn = view.autoAdvance > 0 && view.slides.size() > 1;
    if (m_loopOn) {
        const bool video = m_positionSlide >= 0 && m_positionSlide < int(view.slides.size())
                           && view.slides[std::size_t(m_positionSlide)].mediaKind == QLatin1String("video");
        if (video) {
            m_loopWaitsForVideo = true;
            m_livePositionMs = 0; // until the output reports this video
        } else {
            m_advanceTimer.start(view.autoAdvance * 1000);
        }
        if (const QTime stop = loopTime(view.loopStopAt); stop.isValid()) {
            if (const qint64 ms = QTime::currentTime().msecsTo(stop); ms > 0)
                m_loopStopTimer.start(int(ms));
        }
        m_loopTick.start();
    } else {
        m_loopTick.stop();
    }
    if (wasOn || m_loopOn)
        emit loopChanged();
}

bool OperatorController::loopRunning() const
{
    const ItemView *view = liveView();
    return m_loopOn && view && view->autoAdvance > 0 && !m_editMode
           && !(m_show.scene().layer(Layer::Slide).content.isEmpty() && m_show.scene().layer(Layer::Media).content.isEmpty());
}

QString OperatorController::loopStatus() const
{
    if (!loopRunning())
        return {};
    QString text = m_loopWaitsForVideo ? tr("Looping · video playing")
                                       : tr("Looping · next in %1 s").arg(std::max(0, (m_advanceTimer.remainingTime() + 500) / 1000));
    if (m_loopStopTimer.isActive()) {
        const ItemView *view = liveView();
        text += tr(" · stops at %1").arg(loopTime(view->loopStopAt).toString(QStringLiteral("HH:mm")));
    }
    return text;
}

void OperatorController::stopLoop()
{
    m_advanceTimer.stop();
    m_loopStopTimer.stop();
    m_loopTick.stop();
    m_loopWaitsForVideo = false;
    if (m_loopOn) {
        m_loopOn = false;
        emit loopChanged();
    }
}

void OperatorController::stopLoopAt()
{
    const ItemView *view = liveView();
    const bool clear = view && view->loopEnd == QLatin1String("clear");
    const bool running = loopRunning();
    stopLoop();
    if (running && clear)
        clearLayer(QStringLiteral("slide")); // (the props, such as a countdown, stay)
}

// The loop's video has played to its end (as the output reports it).
bool OperatorController::videoEnded() const
{
    const ItemView *view = liveView();
    const Content &media = m_show.scene().layer(Layer::Media).content;
    if (!view || media.kind != Content::Kind::Video || media.videoPath != m_livePath || m_liveDurationMs <= 0)
        return false;
    const qint64 end = media.trimOutMs > 0 ? std::min(media.trimOutMs, m_liveDurationMs) : m_liveDurationMs;
    return m_livePositionMs >= end - 300;
}

bool OperatorController::startLoop()
{
    const ItemView *view = selected();
    if (!view || !canAutoAdvance() || m_editMode)
        return false;
    if (view->autoAdvance <= 0)
        setShownAutoAdvance(8);
    const ItemView *live = liveView();
    const bool sameItem = live && live->presentationId == view->presentationId && m_positionSlide >= 0
                          && m_current == m_positionItem;
    return goLive(sameItem ? m_positionSlide : 0);
}

QString OperatorController::shownLoopStopAt() const
{
    const ItemView *view = selected();
    return view ? view->loopStopAt : QString();
}

QString OperatorController::shownLoopEnd() const
{
    const ItemView *view = selected();
    return view && view->loopEnd == QLatin1String("clear") ? QStringLiteral("clear") : QStringLiteral("last");
}

void OperatorController::updateLoopMeta(const QString &key, const QJsonValue &value)
{
    const ItemView *view = selected();
    if (!view || !m_db || view->presentationId.isEmpty())
        return;
    const QString presentationId = view->presentationId;
    using core::data::Presentation;
    using core::data::Repository;
    if (auto p = Repository<Presentation>(*m_db).get(presentationId); p.ok()) {
        p.value().metadata.insert(key, value);
        if (auto updated = Repository<Presentation>(*m_db).update(p.value()); !updated.ok())
            qWarning("Loop setting not saved: %s", qPrintable(updated.error().message));
    }
    const auto apply = [&](ItemView &v) {
        if (v.presentationId != presentationId)
            return;
        (key == QLatin1String("loopStopAt") ? v.loopStopAt : v.loopEnd) = value.toString();
    };
    if (m_plan) {
        for (ItemView &v : m_plan->items)
            apply(v);
    }
    if (m_librarySong)
        apply(*m_librarySong);
    if (const ItemView *live = liveView(); live && live->presentationId == presentationId && m_loopOn) {
        // The stop time may have changed: its timer is set again, the slide's
        // own time left running.
        m_loopStopTimer.stop();
        if (const QTime stop = loopTime(live->loopStopAt); stop.isValid()) {
            if (const qint64 ms = QTime::currentTime().msecsTo(stop); ms > 0)
                m_loopStopTimer.start(int(ms));
        }
        emit loopChanged();
    }
    emit stateChanged();
}

bool OperatorController::setShownLoopStopAt(const QString &time)
{
    const QString trimmed = time.trimmed();
    if (!trimmed.isEmpty() && !loopTime(trimmed).isValid())
        return false;
    if (!selected())
        return false;
    updateLoopMeta(QStringLiteral("loopStopAt"), trimmed);
    return true;
}

void OperatorController::setShownLoopEnd(const QString &end)
{
    updateLoopMeta(QStringLiteral("loopEnd"), end == QLatin1String("clear") ? QStringLiteral("clear") : QStringLiteral("last"));
}

void OperatorController::advanceLive()
{
    // Only while that item is still up (not cleared, not replaced).
    const ItemView *view = liveView();
    if (!view || view->autoAdvance <= 0 || m_editMode
        || (m_show.scene().layer(Layer::Slide).content.isEmpty() && m_show.scene().layer(Layer::Media).content.isEmpty())) {
        stopLoop();
        return;
    }
    const int next = (m_positionSlide + 1) % int(view->slides.size()); // round and round
    goLiveFrom(*view, m_positionItem, next);
}

bool OperatorController::goLiveFrom(const ItemView &item, int itemIndex, int index)
{
    // Edit mode can never change what is on screen.
    const ItemView *view = &item;
    if (m_editMode || index < 0 || index >= int(view->slides.size()))
        return false;
    // Audio plays beside the slides: they, and where Next goes, stay put.
    if (view->slides[std::size_t(index)].mediaKind == QLatin1String("audio")) {
        const SlideView &track = view->slides[std::size_t(index)];
        m_show.setAudio(Content::video(track.mediaPath, track.mediaLoop, m_liveVolume));
        emit stateChanged();
        return true;
    }
    // CCLI reporting: a song counts once a day.
    if (m_usage && view->kind == QLatin1String("SONG")) {
        if (const auto recorded = m_usage->record(view->presentationId); !recorded.ok())
            qWarning("Song usage not recorded: %s", qPrintable(recorded.error().message));
    }
    // The operator took over: reading on its own stops.
    if (m_readingOn && !m_readingStep)
        stopReading();
    // A background picked from the media for the moment lasts while this
    // item is up; another item brings its own or its theme's (2026-12-08).
    if (m_manualBackground && m_onAir && keyOf(*view) != m_positionKey)
        m_manualBackground = false;
    m_positionItem = itemIndex;
    m_positionKey = keyOf(*view);
    m_positionSlide = index;
    m_chosenPreview = -1;
    m_positionLabel = tr("%1 · slide %2").arg(view->slides[std::size_t(index)].group).arg(index + 1);
    m_onAir = true;
    const SlideView &slide = view->slides[std::size_t(index)];

    std::vector<std::pair<Layer, Content>> changes;
    if (!slide.mediaKind.isEmpty()) {
        // A video or picture fills the Media layer; the slide text goes.
        // (slideContent: a video with its start and end points.)
        const Content media = slideContent(*view, index);
        changes = {{Layer::Media, media}, {Layer::Slide, Content::empty()}};
    } else {
        changes = {{Layer::Slide, slideContent(*view, index)}};
        // Full-screen media gives way to the next slide.
        if (!m_show.scene().layer(Layer::Media).content.isEmpty())
            changes.push_back({Layer::Media, Content::empty()});
        // A themed item brings its background, unless the operator chose
        // one; a song's own background always comes with it. An item with
        // none (its theme's is cleared) shows none: the last item's
        // background does not stay behind it.
        if (const auto background = backgroundContent(view->background); !m_manualBackground || view->ownBackground) {
            if (background) {
                changes.push_back({Layer::Background, *background});
                m_itemBackground = *background;
            } else if (!m_itemBackground.isEmpty() && m_show.scene().layer(Layer::Background).content == m_itemBackground) {
                // (A background picked from the media stays behind an item
                // with none of its own: only another item's own or theme
                // background replaces it.)
                changes.push_back({Layer::Background, Content::empty()}); // only what an item brought; never the operator's own
                m_itemBackground = {};
            }
        }
    }

    const quint64 before = m_show.scene().sequence;
    // The Slide layer changes the way this slide asks (a media slide only
    // clears it, the Live panel's way); Media always the Live panel's way.
    m_show.setContents(changes, {{Layer::Slide, slide.mediaKind.isEmpty() ? slideTransition(slide) : liveTransition()},
                                 {Layer::Media, liveTransition()}});
    // Its music (a pre-service countdown's), looping, unless already playing.
    if (!view->music.isEmpty() && m_show.scene().audio.videoPath != view->music && QFileInfo::exists(view->music))
        m_show.setAudio(Content::video(view->music, true, 1.0));
    if (m_show.scene().sequence == before)
        emit stateChanged(); // same text, new position (e.g. a repeated chorus)
    restartAdvance(*view);
    emit slideSentLive(index);
    return true;
}

bool OperatorController::shownIsAudio() const
{
    const ItemView *view = selected();
    return view && !view->slides.empty() && view->slides.front().mediaKind == QLatin1String("audio");
}

QString OperatorController::liveAudio() const
{
    const Content &audio = m_show.scene().audio;
    return audio.isEmpty() ? QString() : QFileInfo(audio.videoPath).completeBaseName();
}

void OperatorController::clearAudio()
{
    m_show.setAudio(Content::empty());
}

bool OperatorController::canAutoAdvance() const
{
    const ItemView *view = selected();
    return view && view->slides.size() > 1 && view->kind != QLatin1String("BIBLE");
}

int OperatorController::shownAutoAdvance() const
{
    const ItemView *view = selected();
    return view ? view->autoAdvance : 0;
}

void OperatorController::setShownAutoAdvance(int seconds)
{
    const ItemView *view = selected();
    seconds = std::clamp(seconds, 0, 600);
    if (!view || !m_db || view->presentationId.isEmpty() || seconds == view->autoAdvance)
        return;
    const QString presentationId = view->presentationId;
    using core::data::Presentation;
    using core::data::Repository;
    if (auto p = Repository<Presentation>(*m_db).get(presentationId); p.ok()) {
        p.value().metadata.insert(QStringLiteral("autoAdvance"), seconds);
        if (auto updated = Repository<Presentation>(*m_db).update(p.value()); !updated.ok())
            qWarning("Auto-advance not saved: %s", qPrintable(updated.error().message));
    }
    const auto apply = [&](ItemView &v) {
        if (v.presentationId == presentationId)
            v.autoAdvance = seconds;
    };
    if (m_plan) {
        for (ItemView &v : m_plan->items)
            apply(v);
    }
    if (m_librarySong)
        apply(*m_librarySong);
    // On air now: it starts (or stops) at once.
    if (const ItemView *live = liveView(); live && live->presentationId == presentationId)
        restartAdvance(*live);
    emit stateChanged();
}

QVariantList OperatorController::previewEmphasis() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    return view && index >= 0 ? view->slides[std::size_t(index)].emphasis.toVariantList() : QVariantList();
}

QVariantList OperatorController::liveEmphasis() const
{
    return m_show.scene().layer(Layer::Slide).content.emphasis.toVariantList();
}

const ItemView *OperatorController::liveScripture(int *slide) const
{
    const ItemView *view = liveView();
    if (!view || view->kind != QLatin1String("BIBLE") || m_positionSlide < 0
        || m_positionSlide >= int(view->slides.size()) || m_show.scene().layer(Layer::Slide).content.isEmpty())
        return nullptr;
    if (slide)
        *slide = m_positionSlide;
    return view;
}

bool OperatorController::setSlideEmphasis(const QString &presentationId, int index, const QJsonArray &spans)
{
    if (presentationId.isEmpty() || index < 0)
        return false;
    bool taken = false;
    QString slideId;
    QJsonArray stored;
    const auto apply = [&](ItemView &v) {
        if (v.presentationId != presentationId || index >= int(v.slides.size()))
            return;
        SlideView &slide = v.slides[std::size_t(index)];
        if (!slide.elements.isEmpty() || !slide.mediaKind.isEmpty())
            return;
        slide.emphasis = core::show::normalisedEmphasis(spans, int(slide.text.size()));
        stored = slide.emphasis;
        slideId = slide.slideId;
        taken = true;
    };
    if (m_plan) {
        for (ItemView &v : m_plan->items)
            apply(v);
    }
    if (m_librarySong)
        apply(*m_librarySong);
    if (!taken)
        return false;
    // Kept with a stored presentation (a passage added to the plan).
    if (m_db && !slideId.isEmpty() && !presentationId.startsWith(QLatin1String("scripture:"))) {
        using core::data::Presentation;
        using core::data::Repository;
        if (auto p = Repository<Presentation>(*m_db).get(presentationId); p.ok()) {
            QJsonObject all = p.value().metadata.value(QStringLiteral("emphasis")).toObject();
            if (stored.isEmpty())
                all.remove(slideId);
            else
                all.insert(slideId, stored);
            if (all.isEmpty())
                p.value().metadata.remove(QStringLiteral("emphasis"));
            else
                p.value().metadata.insert(QStringLiteral("emphasis"), all);
            if (auto updated = Repository<Presentation>(*m_db).update(p.value()); !updated.ok())
                qWarning("Emphasis not saved: %s", qPrintable(updated.error().message));
        }
    }
    // On air: the output and stage display show it at once.
    int slide = -1;
    if (const ItemView *live = liveScripture(&slide); live && live->presentationId == presentationId && slide == index
        && m_show.scene().layer(Layer::Slide).content.kind == Content::Kind::Text) {
        const quint64 before = m_show.scene().sequence;
        m_show.setContents({{Layer::Slide, slideContent(*live, index)}});
        if (m_show.scene().sequence != before)
            return true; // sceneChanged said so
    }
    emit stateChanged();
    return true;
}

int OperatorController::readingSecondsFor(const QString &text)
{
    const auto words = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).size();
    return std::clamp(int(std::lround(double(words) / 2.5)), 5, 60);
}

bool OperatorController::readingCanStart() const
{
    int slide = -1;
    const ItemView *live = liveScripture(&slide);
    return live && !m_show.scene().black && slide + 1 < int(live->slides.size());
}

int OperatorController::readingSlideSeconds() const
{
    if (m_readingPace > 0)
        return m_readingPace;
    int slide = -1;
    const ItemView *live = liveScripture(&slide);
    return readingSecondsFor(live ? live->slides[std::size_t(slide)].text : QString());
}

QString OperatorController::readingStatus() const
{
    int slide = -1;
    const ItemView *live = liveScripture(&slide);
    if (!m_readingOn || !live)
        return {};
    const int count = int(live->slides.size());
    return m_readingPaused ? tr("Paused on slide %1 of %2").arg(slide + 1).arg(count)
                           : tr("Slide %1 of %2: next in %3 s")
                                 .arg(slide + 1)
                                 .arg(count)
                                 .arg(qMax(0, int(std::ceil((m_readingIntervalMs - m_readingDoneMs - m_readingClock.elapsed()) / 1000.0))));
}

void OperatorController::setReadingPace(int seconds)
{
    seconds = seconds <= 0 ? 0 : std::clamp(seconds, 5, 60);
    if (seconds == m_readingPace)
        return;
    m_readingPace = seconds;
    QSettings().setValue(QStringLiteral("scripture/readingPace"), seconds);
    // Reading now: the slide on air takes the new time (what has passed counts).
    if (m_readingOn && !m_readingPaused)
        scheduleReading(m_readingDoneMs + int(m_readingClock.elapsed()));
    emit readingChanged();
}

void OperatorController::scheduleReading(int doneMs)
{
    m_readingIntervalMs = m_readingTestMs > 0 ? m_readingTestMs : readingSlideSeconds() * 1000;
    m_readingDoneMs = qMin(doneMs, m_readingIntervalMs);
    m_readingClock.start();
    m_readingTimer.start(m_readingIntervalMs - m_readingDoneMs);
    emit readingChanged();
}

bool OperatorController::startReading()
{
    if (m_editMode || !readingCanStart())
        return false;
    m_readingOn = true;
    m_readingPaused = false;
    scheduleReading();
    return true;
}

void OperatorController::pauseReading()
{
    if (!m_readingOn || m_readingPaused)
        return;
    m_readingDoneMs = qMin(m_readingIntervalMs, m_readingDoneMs + int(m_readingClock.elapsed()));
    m_readingTimer.stop();
    m_readingPaused = true;
    emit readingChanged();
}

void OperatorController::resumeReading()
{
    if (!m_readingOn || !m_readingPaused)
        return;
    m_readingPaused = false;
    scheduleReading(m_readingDoneMs);
}

void OperatorController::stopReading()
{
    m_readingTimer.stop();
    if (!m_readingOn)
        return;
    m_readingOn = false;
    m_readingPaused = false;
    m_readingDoneMs = 0;
    emit readingChanged();
}

double OperatorController::readingProgress() const
{
    if (!m_readingOn || m_readingIntervalMs <= 0)
        return 0.0;
    const qint64 done = m_readingDoneMs + (m_readingPaused ? 0 : m_readingClock.elapsed());
    return std::clamp(double(done) / m_readingIntervalMs, 0.0, 1.0);
}

void OperatorController::readingNext()
{
    int slide = -1;
    const ItemView *live = liveScripture(&slide);
    if (!m_readingOn || m_readingPaused || !live || m_show.scene().black || slide + 1 >= int(live->slides.size())) {
        stopReading();
        return;
    }
    const int next = slide + 1;
    m_readingStep = true;
    const bool moved = goLiveFrom(*live, m_positionItem, next);
    m_readingStep = false;
    // At the last slide it stops (and stays there).
    if (!moved || next + 1 >= int(live->slides.size()))
        stopReading();
    else
        scheduleReading();
}

Content OperatorController::slideContent(const ItemView &view, int index) const
{
    const SlideView &slide = view.slides[std::size_t(index)];
    if (slide.mediaKind == QLatin1String("video")) {
        // In a loop a video plays once, to its end, then the next slide.
        const bool inLoop = view.autoAdvance > 0 && view.slides.size() > 1;
        Content video = Content::video(slide.mediaPath, slide.mediaLoop && !inLoop, m_liveVolume, slide.thumbnail);
        video.trimInMs = slide.trimInMs;
        video.trimOutMs = slide.trimOutMs;
        video.fit = slide.mediaFit;
        return video;
    }
    if (slide.mediaKind == QLatin1String("image")) {
        Content image = Content::image(slide.mediaPath);
        image.fit = slide.mediaFit;
        return image;
    }
    // A countdown slide shows its timer, counted by the renderer.
    const std::optional<QJsonObject> timer = slide.hasTimer && m_timerSource ? m_timerSource(slide.timerName) : std::nullopt;
    if (slide.elements.isEmpty() && !timer && view.style) {
        Content text = Content::styledText(slide.text, styleWithSize(*view.style, slide.fontSize), slide.footer);
        text.emphasis = slide.emphasis; // words the operator emphasised
        return text;
    }
    return !slide.elements.isEmpty() ? Content::composed(resolveTimers(slide.elements))
           : timer                   ? Content::timerContent(*timer, slide.text)
                                     : Content::textContent(slide.text);
}

bool OperatorController::next()
{
    const int index = previewSlide();
    if (index >= 0)
        return goLive(index);
    // Past the last slide of a passage: the Scripture window may read on.
    int live = -1;
    const ItemView *passage = liveScripture(&live);
    if (!passage || !m_passageContinuer || !positionIsSelected() || !isScriptureWindowItem(*passage)
        || live + 1 != int(passage->slides.size()))
        return false;
    const ItemView copy = *passage; // replaced by what is read on
    return m_passageContinuer(copy);
}

bool OperatorController::previous()
{
    if (m_positionSlide <= 0)
        return false;
    if (positionIsSelected())
        return goLive(m_positionSlide - 1);
    // The next item is shown while another plan item is live: back to the
    // live item, a slide earlier (what the audience sees is what Previous
    // is about).
    if (m_positionItem >= 0 && item(m_positionItem)) {
        const int slide = m_positionSlide - 1;
        selectItem(m_positionItem);
        return goLive(slide);
    }
    return false;
}

// Picks the first candidate after the live slide, wrapping round, so pressing
// C again moves to the next chorus.
int OperatorController::firstSlideOfGroupFrom(const std::vector<int> &candidates) const
{
    if (candidates.empty())
        return -1;
    const int after = liveSlide();
    for (int candidate : candidates) {
        if (candidate > after)
            return candidate;
    }
    return candidates.front();
}

bool OperatorController::jumpToGroup(const QString &labelPrefix)
{
    const ItemView *view = selected();
    if (!view)
        return false;
    std::vector<int> starts; // first slide of each occurrence of the group
    QString previousGroup;
    for (int i = 0; i < int(view->slides.size()); ++i) {
        const QString &group = view->slides[std::size_t(i)].group;
        if (group != previousGroup && group.startsWith(labelPrefix, Qt::CaseInsensitive))
            starts.push_back(i);
        previousGroup = group;
    }
    return goLive(firstSlideOfGroupFrom(starts));
}

bool OperatorController::jumpToVerse(int number)
{
    const ItemView *view = selected();
    if (!view)
        return false;
    const QString wanted = QStringLiteral("verse %1").arg(number);
    std::vector<int> starts;
    QString previousGroup;
    for (int i = 0; i < int(view->slides.size()); ++i) {
        const QString &group = view->slides[std::size_t(i)].group;
        if (group != previousGroup && group.compare(wanted, Qt::CaseInsensitive) == 0)
            starts.push_back(i);
        previousGroup = group;
    }
    return goLive(firstSlideOfGroupFrom(starts));
}

bool OperatorController::jumpToSection(int number)
{
    // Sections are the groups in play order, numbered from 1.
    const ItemView *view = selected();
    if (!view || number < 1)
        return false;
    int section = 0;
    QString previousGroup;
    for (int i = 0; i < int(view->slides.size()); ++i) {
        const QString &group = view->slides[std::size_t(i)].group;
        if (i == 0 || group != previousGroup) {
            if (++section == number)
                return goLive(i);
        }
        previousGroup = group;
    }
    return false;
}

void OperatorController::clearLayer(const QString &name)
{
    const auto layer = layerFromName(name);
    if (!layer)
        return;
    // Clear Slide also stops full-screen media (videos sent as slides).
    if (*layer == Layer::Slide) {
        stopLoop();
        // Clearing is the Live panel's way, not the last slide's.
        m_show.setContents({{Layer::Slide, Content::empty()}, {Layer::Media, Content::empty()}},
                           {{Layer::Slide, liveTransition()}});
    } else {
        m_show.clear(*layer);
    }
}

void OperatorController::clearAll()
{
    stopLoop();
    applyTransition(); // not the last slide's own
    m_show.clearAll();
}

void OperatorController::toggleLogo()
{
    m_show.toggleLogo();
}

void OperatorController::toggleBlack()
{
    m_show.toggleBlack();
}

bool OperatorController::handleKey(int key, int modifiers)
{
    const auto binding = m_keys.lookup(key, Qt::KeyboardModifiers(modifiers));
    const bool versePending = m_versePending;
    m_versePending = false;
    if (!binding)
        return false;

    switch (binding->action) {
    case KeyAction::OpenScripture: emit scriptureRequested(); return true;
    // Safety controls work in both modes: they only ever take things away.
    case KeyAction::ClearBackground: m_show.clear(Layer::Background); return true;
    case KeyAction::ClearSlide: clearLayer(QStringLiteral("slide")); return true;
    case KeyAction::ClearProps: m_show.clear(Layer::Props); return true;
    case KeyAction::ClearMessages: m_show.clear(Layer::Messages); return true;
    case KeyAction::ClearAll: applyTransition(); m_show.clearAll(); return true;
    case KeyAction::Logo: m_show.toggleLogo(); return true;
    case KeyAction::Black: m_show.toggleBlack(); return true;
    default: break;
    }

    if (m_editMode)
        return false; // nothing else may reach the screen while editing

    switch (binding->action) {
    case KeyAction::NextSlide: next(); return true;
    case KeyAction::PreviousSlide: previous(); return true;
    case KeyAction::NextItem: nextItem(); return true;
    case KeyAction::PreviousItem: previousItem(); return true;
    case KeyAction::JumpToGroup: jumpToGroup(binding->group); return true;
    case KeyAction::VersePrefix:
        m_versePending = true;
        m_verseTimeout.start();
        return true;
    case KeyAction::JumpToSection:
        versePending ? jumpToVerse(binding->section) : jumpToSection(binding->section);
        return true;
    default: return false;
    }
}

} // namespace lumen::app

namespace lumen::app {

// ---- Plans (batch 11) ----

bool OperatorController::planFailed(const core::Status &status, const QString &what)
{
    if (status.ok())
        return false;
    m_planMessage = QStringLiteral("%1: %2").arg(what, status.error().message);
    emit stateChanged();
    return true;
}

void OperatorController::refreshSavedPlans()
{
    QList<QVariantMap> rows;
    if (m_db) {
        if (auto all = plans::list(*m_db); all.ok()) {
            for (const plans::PlanSummary &plan : all.value()) {
                rows << QVariantMap{{"planId", plan.id},
                                    {"name", plan.name},
                                    {"date", plan.date.isValid() ? QLocale().toString(plan.date, QLocale::ShortFormat) : QString()},
                                    {"items", plan.items},
                                    {"open", m_plan && m_plan->id == plan.id}};
            }
        }
    }
    m_savedPlansModel.setRows(rows);
}

// Reloads the open plan from the library after a change, keeping track of
// the item on screen (by its plan item id) and selecting `select`.
void OperatorController::reloadPlan(int select)
{
    if (!m_db || !m_plan)
        return;
    auto loaded = loadPlan(*m_db, m_plan->id);
    if (!loaded.ok()) {
        planFailed(loaded.error(), tr("The plan could not be loaded"));
        return;
    }
    m_plan = std::move(loaded).value();
    m_planModel.setRows(planRows());
    if (m_positionKey.startsWith(QLatin1String("plan:"))) {
        m_positionItem = -1;
        for (int i = 0; i < int(m_plan->items.size()); ++i) {
            if (keyOf(m_plan->items[size_t(i)]) == m_positionKey)
                m_positionItem = i;
        }
    }
    m_current = -1;
    selectItem(std::clamp(select, 0, std::max(0, int(m_plan->items.size()) - 1)));
    refreshSavedPlans();
    emit stateChanged();
}

bool OperatorController::openPlanById(const QString &planId)
{
    if (!m_db)
        return false;
    auto loaded = loadPlan(*m_db, planId);
    if (!loaded.ok())
        return !planFailed(loaded.error(), tr("The plan could not be opened"));
    // What is on screen stays there; the new plan starts with nothing live.
    setPlan(std::move(loaded).value());
    m_planMessage.clear();
    refreshSavedPlans();
    saveSession();
    emit stateChanged();
    return true;
}

bool OperatorController::newPlan(const QString &name)
{
    if (!m_db)
        return false;
    auto created = plans::create(*m_db, name.trimmed().isEmpty() ? tr("Sunday Service") : name, QDate::currentDate());
    if (!created.ok())
        return !planFailed(created.error(), tr("The plan could not be created"));
    return openPlanById(created.value().id);
}

bool OperatorController::openPlan(int row)
{
    return openPlanById(m_savedPlansModel.get(row).value(QStringLiteral("planId")).toString());
}

bool OperatorController::duplicatePlan()
{
    if (!m_db || !m_plan)
        return false;
    auto copy = plans::duplicate(*m_db, m_plan->id, tr("%1 (copy)").arg(m_plan->name), QDate::currentDate());
    if (!copy.ok())
        return !planFailed(copy.error(), tr("The plan could not be duplicated"));
    return openPlanById(copy.value().id);
}

bool OperatorController::renamePlan(const QString &name)
{
    if (!m_db || !m_plan)
        return false;
    if (planFailed(plans::rename(*m_db, m_plan->id, name, m_plan->date), tr("The plan could not be renamed")))
        return false;
    reloadPlan(m_current);
    return true;
}

bool OperatorController::deletePlan(int row)
{
    const QString id = m_savedPlansModel.get(row).value(QStringLiteral("planId")).toString();
    if (!m_db || id.isEmpty())
        return false;
    if (planFailed(plans::remove(*m_db, id), tr("The plan could not be deleted")))
        return false;
    if (m_plan && m_plan->id == id) {
        auto latest = loadLatestPlan(*m_db);
        setPlan(latest.ok() ? latest.value() : std::nullopt);
        saveSession();
    }
    refreshSavedPlans();
    emit stateChanged();
    return true;
}

bool OperatorController::deleteCurrentPlan()
{
    if (!m_plan)
        return false;
    for (int row = 0; row < m_savedPlansModel.count(); ++row) {
        if (m_savedPlansModel.get(row).value(QStringLiteral("planId")).toString() == m_plan->id)
            return deletePlan(row);
    }
    return false;
}

bool OperatorController::addHeader(const QString &text)
{
    rememberPlan(tr("add %1").arg(text));
    if (!m_db)
        return false;
    if (!m_plan && !newPlan(QString()))
        return false;
    const int at = m_current >= 0 ? m_current + 1 : int(m_plan->items.size());
    auto header = plans::addHeader(*m_db, m_plan->id, at, text);
    if (!header.ok())
        return !planFailed(header.error(), tr("The header could not be added"));
    reloadPlan(at);
    return true;
}

bool OperatorController::removeItem(int index)
{
    if (!m_db || !m_plan || !item(index))
        return false;
    rememberPlan(tr("remove %1").arg(itemTitle(index)));
    if (planFailed(plans::removeItem(*m_db, m_plan->id, index), tr("The item could not be removed")))
        return false;
    reloadPlan(m_current > index ? m_current - 1 : m_current);
    return true;
}

bool OperatorController::addToPlanAt(const QString &source, int row, int at)
{
    rememberPlan();
    m_undoGrouped = true; // the add and the move undo as one
    const auto ungroup = qScopeGuard([this] { m_undoGrouped = false; });
    bool added = false;
    if (source == QLatin1String("song"))
        added = addSongToPlan(row);
    else if (source == QLatin1String("media"))
        added = addMediaToPlan(row);
    else if (source == QLatin1String("deck"))
        added = addDeckToPlan(row);
    if (!added || !m_plan)
        return added;
    const int last = int(m_plan->items.size()) - 1;
    if (at >= 0 && at < last)
        moveItem(last, at);
    return true;
}

bool OperatorController::moveItem(int from, int to)
{
    if (!m_db || !m_plan || from == to)
        return false;
    rememberPlan(tr("move %1").arg(itemTitle(from)));
    if (planFailed(plans::moveItem(*m_db, m_plan->id, from, to), tr("The item could not be moved")))
        return false;
    // The selection follows the item it was on.
    int select = m_current;
    if (m_current == from)
        select = to;
    else if (from < m_current && to >= m_current)
        --select;
    else if (from > m_current && to <= m_current)
        ++select;
    reloadPlan(select);
    return true;
}

bool OperatorController::setItemNotes(int index, const QString &notes)
{
    if (!m_db || !m_plan)
        return false;
    rememberPlan(tr("notes of %1").arg(itemTitle(index)));
    if (planFailed(plans::setNotes(*m_db, m_plan->id, index, notes), tr("The notes could not be saved")))
        return false;
    reloadPlan(m_current);
    return true;
}

bool OperatorController::exportPlan(const QUrl &file)
{
    if (!m_db || !m_plan)
        return false;
    QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    if (!path.endsWith(QLatin1String(".lumen"), Qt::CaseInsensitive))
        path += QStringLiteral(".lumen");
    if (planFailed(lumenfile::exportPlan(*m_db, m_plan->id, path), tr("Export failed")))
        return false;
    m_planMessage = tr("Exported to %1").arg(QFileInfo(path).fileName());
    emit stateChanged();
    return true;
}

bool OperatorController::importPlan(const QUrl &file)
{
    if (!m_db)
        return false;
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    if (!path.endsWith(QLatin1String(".lumen"), Qt::CaseInsensitive)) {
        static const QStringList lists{QStringLiteral("osz"), QStringLiteral("osj"), QStringLiteral("txt"),
                                       QStringLiteral("csv")};
        if (lists.contains(QFileInfo(path).suffix().toLower()))
            return importPlanList(path);
    }
    const QString folder = m_importFolder.isEmpty() ? QFileInfo(path).absolutePath() : m_importFolder;
    auto report = lumenfile::importFile(*m_db, path, folder);
    if (!report.ok())
        return !planFailed(report.error(), tr("Import failed"));
    openPlanById(report.value().planId);
    m_planMessage = report.value().summary();
    if (!report.value().messages.isEmpty())
        m_planMessage += QStringLiteral(". ") + report.value().messages.join(QStringLiteral(". "));
    refreshMedia();
    refreshDecks();
    emit stateChanged();
    return true;
}

bool OperatorController::importPlanList(const QString &path)
{
    using namespace core::data;
    using planimport::Entry;
    auto read = planimport::readFile(path);
    if (!read.ok())
        return !planFailed(read.error(), tr("Import failed"));
    const QString name = read.value().name.trimmed().isEmpty() ? tr("Imported plan") : read.value().name.trimmed();
    auto created = plans::create(*m_db, name, QDate::currentDate());
    if (!created.ok())
        return !planFailed(created.error(), tr("Import failed"));
    if (!openPlanById(created.value().id))
        return false;
    const QString planId = created.value().id;

    // Library songs by folded title ("amazing grace"); the first of a title wins.
    QHash<QString, QString> songs;
    if (auto all = Repository<Presentation>(*m_db).list(); all.ok()) {
        for (const Presentation &p : all.value()) {
            if (p.kind == PresentationKind::Song && !songs.contains(core::foldForSearch(p.title)))
                songs.insert(core::foldForSearch(p.title), p.id);
        }
    }
    static const QRegularExpression bracketed(QStringLiteral("\\s*[\\(\\[][^\\)\\]]*[\\)\\]]\\s*$"));
    static const QRegularExpression digit(QStringLiteral("\\d"));
    const auto findSong = [&](const QString &title) {
        QString id = songs.value(core::foldForSearch(title));
        if (id.isEmpty())
            id = songs.value(core::foldForSearch(QString(title).remove(bracketed)));
        return id;
    };
    // "John 3:16-18", "John 3:16-18 (KJV)", "John 3:16-18 KJV".
    const auto addScripture = [&](const QString &text) {
        if (!m_scriptureAdder || !text.contains(digit))
            return false;
        QStringList tries{text.trimmed(), QString(text).remove(bracketed).trimmed()};
        static const QRegularExpression version(QStringLiteral("\\s+[A-Z][A-Za-z0-9]{1,7}$"));
        tries << QString(tries.last()).remove(version).trimmed();
        tries.removeDuplicates();
        for (const QString &reference : tries) {
            if (m_scriptureAdder(reference))
                return true;
        }
        return false;
    };

    rememberPlan(tr("import a list"));
    m_undoGrouped = true;
    const auto ungroup = qScopeGuard([this] { m_undoGrouped = false; });
    QStringList missingSongs, missingScripture, leftOut;
    int brought = 0;
    for (const Entry &entry : read.value().entries) {
        bool added = false;
        const bool anything = entry.kind == Entry::Kind::Line || entry.kind == Entry::Kind::Item;
        if (entry.kind == Entry::Kind::Song || anything) {
            const QString id = findSong(entry.text);
            if (!id.isEmpty())
                added = addPresentationToPlan(id);
        }
        if (!added && (entry.kind == Entry::Kind::Scripture || anything))
            added = addScripture(entry.text);
        if (added) {
            ++brought;
            const int at = int(m_plan->items.size()) - 1;
            if (!entry.notes.isEmpty())
                (void)plans::setNotes(*m_db, planId, at, entry.notes);
            if (entry.seconds > 0)
                (void)plans::setDuration(*m_db, planId, at, entry.seconds);
            continue;
        }
        // Not found (or a header, or not something Lumen brings in): a
        // header keeps its place in the order.
        if (entry.kind == Entry::Kind::Song || (entry.kind == Entry::Kind::Line && !entry.text.contains(digit)))
            missingSongs << entry.text;
        else if (entry.kind == Entry::Kind::Scripture || entry.kind == Entry::Kind::Line)
            missingScripture << entry.text;
        else if (entry.kind == Entry::Kind::Other)
            leftOut << entry.text;
        auto header = plans::addHeader(*m_db, planId, int(m_plan->items.size()), entry.text);
        if (!header.ok())
            continue;
        if (!entry.notes.isEmpty())
            (void)plans::setNotes(*m_db, planId, header.value().position, entry.notes);
        if (entry.seconds > 0)
            (void)plans::setDuration(*m_db, planId, header.value().position, entry.seconds);
        reloadPlan(0);
    }
    reloadPlan(0);

    QStringList message{tr("Imported \"%1\": %n item(s) found", nullptr, brought).arg(name)};
    if (!missingSongs.isEmpty())
        message << tr("Not in the library (added as headers): %1").arg(missingSongs.join(QStringLiteral(", ")));
    if (!missingScripture.isEmpty())
        message << tr("Scripture not found (added as headers): %1").arg(missingScripture.join(QStringLiteral(", ")));
    if (!leftOut.isEmpty())
        message << tr("Add from the library: %1").arg(leftOut.join(QStringLiteral(", ")));
    m_planMessage = message.join(QStringLiteral(". "));
    emit stateChanged();
    return true;
}

void OperatorController::refreshTemplates()
{
    QList<QVariantMap> rows;
    if (m_db) {
        if (auto all = plans::listTemplates(*m_db); all.ok()) {
            for (const plans::TemplateSummary &t : all.value())
                rows << QVariantMap{{"templateId", t.id}, {"name", t.name}, {"items", t.items}};
        }
    }
    m_templatesModel.setRows(rows);
}

bool OperatorController::saveAsTemplate(const QString &name)
{
    if (!m_db || !m_plan)
        return false;
    const QString chosen = name.trimmed().isEmpty() ? m_plan->name : name.trimmed();
    auto saved = plans::saveTemplate(*m_db, m_plan->id, chosen);
    if (!saved.ok())
        return !planFailed(saved.error(), tr("The template could not be saved"));
    refreshTemplates();
    m_planMessage = tr("Saved as the template \"%1\"").arg(chosen);
    emit stateChanged();
    return true;
}

bool OperatorController::newFromTemplate(int row)
{
    const QVariantMap t = m_templatesModel.get(row);
    if (!m_db || t.isEmpty())
        return false;
    auto made = plans::newFromTemplate(*m_db, t.value(QStringLiteral("templateId")).toString(),
                                       t.value(QStringLiteral("name")).toString(), QDate::currentDate());
    if (!made.ok())
        return !planFailed(made.error(), tr("The plan could not be made"));
    if (!openPlanById(made.value().plan.id))
        return false;
    m_planMessage = made.value().skipped > 0
                        ? tr("New plan from \"%1\"; %n item(s) no longer in the library", nullptr, made.value().skipped)
                              .arg(t.value(QStringLiteral("name")).toString())
                        : tr("New plan from \"%1\"").arg(t.value(QStringLiteral("name")).toString());
    emit stateChanged();
    return true;
}

bool OperatorController::renameTemplate(int row, const QString &name)
{
    const QString id = m_templatesModel.get(row).value(QStringLiteral("templateId")).toString();
    if (!m_db || id.isEmpty())
        return false;
    if (planFailed(plans::renameTemplate(*m_db, id, name), tr("The template could not be renamed")))
        return false;
    refreshTemplates();
    return true;
}

bool OperatorController::deleteTemplate(int row)
{
    const QString id = m_templatesModel.get(row).value(QStringLiteral("templateId")).toString();
    if (!m_db || id.isEmpty())
        return false;
    if (planFailed(plans::removeTemplate(*m_db, id), tr("The template could not be deleted")))
        return false;
    refreshTemplates();
    return true;
}

QString OperatorController::lengthHint(const QString &length) const
{
    return lumen::app::lengthHint(length);
}

bool OperatorController::setItemLength(int index, const QString &length)
{
    if (!m_db || !m_plan)
        return false;
    const int seconds = parseLength(length);
    if (seconds < 0) {
        m_planMessage = tr("\"%1\" is not a length: type minutes (5) or minutes and seconds (4:30)").arg(length);
        emit stateChanged();
        return false;
    }
    rememberPlan(tr("length of %1").arg(itemTitle(index)));
    if (planFailed(plans::setDuration(*m_db, m_plan->id, index, seconds), tr("The length could not be saved")))
        return false;
    reloadPlan(m_current);
    return true;
}

QString OperatorController::itemLength(int index) const
{
    const ItemView *view = planItemView(index);
    return view ? lengthText(view->durationSeconds) : QString();
}

namespace {
QTime parseClockTime(const QString &text)
{
    for (const char *pattern : {"H:mm", "H.mm", "h:mm AP", "h:mmAP", "h:mm ap", "h AP", "H"}) {
        const QTime time = QTime::fromString(text.trimmed(), QLatin1String(pattern));
        if (time.isValid())
            return time;
    }
    return {};
}
} // namespace

QString OperatorController::planStart() const
{
    return m_plan ? QSettings().value(QStringLiteral("plans/%1/start").arg(m_plan->id)).toString() : QString();
}

QString OperatorController::planEnd() const
{
    return m_plan ? QSettings().value(QStringLiteral("plans/%1/end").arg(m_plan->id)).toString() : QString();
}

bool OperatorController::setPlanTimes(const QString &start, const QString &end)
{
    if (!m_plan)
        return false;
    for (const QString &text : {start, end}) {
        if (!text.trimmed().isEmpty() && !parseClockTime(text).isValid())
            return false;
    }
    QSettings settings;
    for (const auto &[key, text] : {std::pair{QStringLiteral("start"), start.trimmed()}, std::pair{QStringLiteral("end"), end.trimmed()}}) {
        const QString name = QStringLiteral("plans/%1/%2").arg(m_plan->id, key);
        if (text.isEmpty())
            settings.remove(name);
        else
            settings.setValue(name, text);
    }
    emit stateChanged();
    return true;
}

namespace {
int planSeconds(const PlanView &plan)
{
    int total = 0;
    for (const ItemView &item : plan.items)
        total += item.durationSeconds;
    return total;
}
} // namespace

QString OperatorController::planTotal() const
{
    const int total = m_plan ? planSeconds(*m_plan) : 0;
    if (total <= 0)
        return {};
    QString text = tr("Total %1").arg(lengthText(total));
    if (const QTime start = parseClockTime(planStart()); start.isValid())
        text += tr(" · ends at %1").arg(QLocale().toString(start.addSecs(total), QLocale::ShortFormat));
    return text;
}

bool OperatorController::planOverrun() const
{
    const int total = m_plan ? planSeconds(*m_plan) : 0;
    const QTime start = parseClockTime(planStart());
    const QTime end = parseClockTime(planEnd());
    if (total <= 0 || !start.isValid() || !end.isValid())
        return false;
    // Minutes from the start to the end time, the next day if it is earlier.
    int allowed = start.secsTo(end);
    if (allowed < 0)
        allowed += 86400;
    return total > allowed;
}

bool OperatorController::exportRunSheet(const QUrl &file, const QString &format, const QString &startTime)
{
    if (!m_plan)
        return false;
    QTime start;
    if (!startTime.trimmed().isEmpty()) {
        start = parseClockTime(startTime);
        if (!start.isValid()) {
            m_planMessage = tr("\"%1\" is not a time: type it like 10:30").arg(startTime);
            emit stateChanged();
            return false;
        }
    }
    const bool pdf = format == QLatin1String("pdf");
    QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    const QString suffix = pdf ? QStringLiteral(".pdf") : QStringLiteral(".txt");
    if (!path.endsWith(suffix, Qt::CaseInsensitive))
        path += suffix;
    const auto written = writeRunSheet(*m_plan, path, pdf ? QStringLiteral("pdf") : QStringLiteral("text"), start);
    m_planMessage = !written.ok() ? tr("Not saved: %1").arg(written.error().message)
                    : pdf        ? tr("Saved %1; it opens to print").arg(QFileInfo(path).fileName())
                                 : tr("Saved %1").arg(QFileInfo(path).fileName());
    emit stateChanged();
    if (written.ok() && pdf)
        emit openFileRequested(QUrl::fromLocalFile(path));
    return written.ok();
}

// ---- Backups and session ----

void OperatorController::attachBackups(Backups &backups, const QString &libraryPath, const QString &importFolder)
{
    m_backups = &backups;
    m_libraryPath = libraryPath;
    m_importFolder = importFolder;
    backups.setMediaFolder(importFolder);
    refreshBackups();
}

// What a library file holds, read without changing it: "12 items · 2 plans".
QString OperatorController::libraryContents(const QString &path)
{
    const QString name = QStringLiteral("lumen-peek-%1").arg(quintptr(&path));
    QString text;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(path);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (db.open()) {
            QSqlQuery q(db);
            const auto count = [&q](const QString &table) {
                return q.exec(QStringLiteral("SELECT COUNT(*) FROM ") + table) && q.next() ? q.value(0).toInt() : 0;
            };
            text = tr("%n item(s)", nullptr, count(QStringLiteral("presentations"))) + QStringLiteral(" · ")
                   + tr("%n plan(s)", nullptr, count(QStringLiteral("plans")));
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return text;
}

QString OperatorController::currentLibraryContents() const
{
    return m_db ? libraryContents(m_db->path()) : QString();
}

void OperatorController::refreshBackups()
{
    QList<QVariantMap> rows;
    if (m_backups) {
        for (const Backups::Entry &entry : m_backups->list()) {
            rows << QVariantMap{{"path", entry.path},
                                {"made", QLocale().toString(entry.made.toLocalTime(), QLocale::ShortFormat)},
                                {"size", QLocale().formattedDataSize(entry.bytes)},
                                {"contents", libraryContents(entry.path)},
                                {"kind", backupKindText(entry.kind)}};
        }
    }
    m_backupModel.setRows(rows);
    emit stateChanged();
}

QString OperatorController::backupKindText(Backups::Kind kind) const
{
    switch (kind) {
    case Backups::Kind::Auto:
        return tr("Automatic");
    case Backups::Kind::Manual:
        return tr("Manual");
    case Backups::Kind::BeforeUpgrade:
        return tr("Before an update");
    case Backups::Kind::BeforeRestore:
        return tr("Before a restore");
    }
    return {};
}

// "2 days ago", "just now".
static QString ageText(qint64 seconds)
{
    if (seconds < 90)
        return OperatorController::tr("just now");
    if (seconds < 90 * 60)
        return OperatorController::tr("%n minute(s) ago", nullptr, int((seconds + 30) / 60));
    if (seconds < 36 * 3600)
        return OperatorController::tr("%n hour(s) ago", nullptr, int((seconds + 1800) / 3600));
    return OperatorController::tr("%n day(s) ago", nullptr, int((seconds + 43200) / 86400));
}

QString OperatorController::lastBackup() const
{
    const QDateTime last = m_backups ? m_backups->lastBackup() : QDateTime();
    if (!last.isValid())
        return tr("No backups yet");
    return tr("Last backup: %1").arg(ageText(last.secsTo(QDateTime::currentDateTimeUtc())));
}

QString OperatorController::backupInterval() const
{
    return m_backups ? Backups::intervalName(m_backups->interval()) : QStringLiteral("weekly");
}

void OperatorController::setBackupInterval(const QString &name)
{
    if (!m_backups)
        return;
    m_backups->setInterval(Backups::intervalFromName(name, m_backups->interval()));
    QSettings().setValue(QStringLiteral("backups/interval"), backupInterval());
    emit stateChanged();
}

QString OperatorController::backupIntervalText() const
{
    const QString name = backupInterval();
    return name == QLatin1String("daily") ? tr("Daily") : name == QLatin1String("off") ? tr("Off") : tr("Weekly");
}

QString OperatorController::backupFolder() const
{
    return m_backups ? m_backups->extraFolder() : QString();
}

void OperatorController::setBackupFolder(const QString &folder)
{
    if (!m_backups)
        return;
    const QUrl url(folder);
    const QString path = url.isLocalFile() ? url.toLocalFile() : folder;
    m_backups->setExtraFolder(path);
    QSettings().setValue(QStringLiteral("backups/extraFolder"), path);
    emit stateChanged();
}

bool OperatorController::backupIncludeMedia() const
{
    return m_backups && m_backups->includeMedia();
}

void OperatorController::setBackupIncludeMedia(bool on)
{
    if (!m_backups)
        return;
    m_backups->setIncludeMedia(on);
    QSettings().setValue(QStringLiteral("backups/includeMedia"), on);
    emit stateChanged();
}

QString OperatorController::backupWarning() const
{
    return m_backups ? m_backups->warning() : QString();
}

bool OperatorController::backUpNow()
{
    if (!m_backups)
        return false;
    auto made = m_backups->backUpNow();
    if (!made.ok())
        return !planFailed(made.error(), tr("Backup failed"));
    m_planMessage = tr("Backed up to %1").arg(QDir::toNativeSeparators(made.value().path));
    refreshBackups();
    emit stateChanged();
    return true;
}

bool OperatorController::restoreBackup(int row)
{
    const QString path = m_backupModel.get(row).value(QStringLiteral("path")).toString();
    if (!m_backups || path.isEmpty() || m_libraryPath.isEmpty())
        return false;
    // The library as it is now is saved first, whatever happens next.
    if (auto safety = m_backups->backUpNow(Backups::Kind::BeforeRestore); !safety.ok())
        return !planFailed(safety.error(), tr("Restore failed: the current library could not be saved first"));
    if (planFailed(Backups::scheduleRestore(m_libraryPath, path), tr("Restore failed")))
        return false;
    m_planMessage = tr("Restarting to restore the backup…");
    emit stateChanged();
    emit restartRequested();
    return true;
}

void OperatorController::saveSession()
{
    if (m_libraryPath.isEmpty())
        return;
    // Beside the library, written whole or not at all.
    QSaveFile file(m_libraryPath + QStringLiteral(".session.json"));
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(QJsonObject{{"planId", m_plan ? m_plan->id : QString()}, {"item", m_current}}).toJson());
    file.commit();
}

bool OperatorController::restoreSession()
{
    if (!m_db || m_libraryPath.isEmpty())
        return false;
    QFile file(m_libraryPath + QStringLiteral(".session.json"));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject session = QJsonDocument::fromJson(file.readAll()).object();
    const QString planId = session.value(QStringLiteral("planId")).toString();
    if (planId.isEmpty())
        return false;
    auto loaded = loadPlan(*m_db, planId);
    if (!loaded.ok())
        return false;
    setPlan(std::move(loaded).value());
    selectItem(session.value(QStringLiteral("item")).toInt());
    refreshSavedPlans();
    return true;
}

} // namespace lumen::app

namespace lumen::app {

// ---- Timers and messages (batch 12) ----

QString OperatorController::liveTimerText() const
{
    const Content &content = m_show.scene().layer(Layer::Slide).content;
    if (content.kind != Content::Kind::Timer)
        return {};
    return core::show::timerText(content.timer, QDateTime::currentMSecsSinceEpoch());
}

QString OperatorController::previewTimerText() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    if (!view || index < 0 || !view->slides[size_t(index)].hasTimer || !m_timerSource)
        return {};
    const auto timer = m_timerSource(view->slides[size_t(index)].timerName);
    return timer ? core::show::timerText(*timer, QDateTime::currentMSecsSinceEpoch()) : QString();
}

QString OperatorController::messageShown() const
{
    const Content &content = m_show.scene().layer(Layer::Messages).content;
    return content.kind == Content::Kind::Text ? content.text : QString();
}

bool OperatorController::showMessage(const QString &text, bool ticker)
{
    const QString line = text.simplified();
    if (line.isEmpty())
        return false;
    Content content = Content::textContent(line);
    content.style = messageStyle(messageOptions(), ticker);
    m_show.setContent(Layer::Messages, content);
    m_recentMessages.removeAll(line);
    m_recentMessages.prepend(line);
    while (m_recentMessages.size() > 8)
        m_recentMessages.removeLast();
    emit stateChanged();
    return true;
}

namespace {

// Message options: each key's choices (the first is the default), or empty
// for a colour.
const QHash<QString, QStringList> &messageChoices()
{
    static const QHash<QString, QStringList> choices{
        {QStringLiteral("place"), {QStringLiteral("top"), QStringLiteral("bottom")}},
        {QStringLiteral("size"), {QStringLiteral("m"), QStringLiteral("s"), QStringLiteral("l")}},
        {QStringLiteral("speed"), {QStringLiteral("normal"), QStringLiteral("slow"), QStringLiteral("fast")}},
        {QStringLiteral("boxOpacity"), {QStringLiteral("75"), QStringLiteral("100"), QStringLiteral("50"), QStringLiteral("25"), QStringLiteral("0")}},
        {QStringLiteral("textColour"), {}},
        {QStringLiteral("boxColour"), {}},
        {QStringLiteral("ticker"), {QStringLiteral("false"), QStringLiteral("true")}},
    };
    return choices;
}

QString settingsKeyFor(const QString &option)
{
    return QStringLiteral("messages/") + option;
}

// A colour as stored: "#RRGGBB" (or "#AARRGGBB"), or "" for the default.
QString colourText(const QString &value)
{
    const QColor colour = QColor::fromString(value.trimmed());
    if (!colour.isValid())
        return {};
    return colour.alpha() == 255 ? colour.name(QColor::HexRgb).toUpper() : colour.name(QColor::HexArgb).toUpper();
}

} // namespace

QVariantMap OperatorController::messageOptions() const
{
    if (!m_messageOptions.isEmpty())
        return m_messageOptions;
    const QSettings settings;
    QVariantMap options;
    for (auto it = messageChoices().cbegin(); it != messageChoices().cend(); ++it) {
        const QString stored = settings.value(settingsKeyFor(it.key())).toString();
        if (it.value().isEmpty())
            options.insert(it.key(), colourText(stored));
        else
            options.insert(it.key(), it.value().contains(stored) ? stored : it.value().constFirst());
    }
    options.insert(QStringLiteral("boxOpacity"), options.value(QStringLiteral("boxOpacity")).toInt());
    options.insert(QStringLiteral("ticker"), options.value(QStringLiteral("ticker")).toString() == QLatin1String("true"));
    m_messageOptions = options;
    return options;
}

bool OperatorController::setMessageOption(const QString &key, const QVariant &value)
{
    if (!messageChoices().contains(key))
        return false;
    const QStringList &choices = messageChoices().value(key);
    QString text = value.typeId() == QMetaType::Bool ? (value.toBool() ? QStringLiteral("true") : QStringLiteral("false"))
                                                     : value.toString().trimmed();
    if (choices.isEmpty()) {
        if (!text.isEmpty()) {
            text = colourText(text);
            if (text.isEmpty())
                return false; // not a colour
        }
    } else if (!choices.contains(text)) {
        return false;
    }
    QVariantMap options = messageOptions();
    const QVariant stored = key == QLatin1String("boxOpacity") ? QVariant(text.toInt())
                            : key == QLatin1String("ticker") ? QVariant(text == QLatin1String("true"))
                                                             : QVariant(text);
    QSettings().setValue(settingsKeyFor(key), text);
    if (options.value(key) == stored)
        return true;
    options.insert(key, stored);
    m_messageOptions = options;
    emit messageOptionsChanged();
    return true;
}

QJsonObject OperatorController::messageStyle(const QVariantMap &options, bool ticker)
{
    QJsonObject style{{"place", options.value("place", QStringLiteral("top")).toString()},
                      // Not "size": that key marks themed text.
                      {"textSize", options.value("size", QStringLiteral("m")).toString()},
                      {"boxOpacity", options.value("boxOpacity", 75).toInt()}};
    for (const char *key : {"textColour", "boxColour"}) {
        const QString colour = options.value(QLatin1String(key)).toString();
        if (!colour.isEmpty())
            style.insert(QLatin1String(key), colour);
    }
    if (ticker) {
        style.insert("ticker", true);
        style.insert("speed", options.value("speed", QStringLiteral("normal")).toString());
    }
    return style;
}

void OperatorController::hideMessage()
{
    // Hide on an alert that is showing sends that alert away.
    if (m_alertOn && !m_alerts.isEmpty()) {
        removeAlert(0);
        return;
    }
    if (!m_show.scene().layer(Layer::Messages).content.isEmpty())
        m_show.setContent(Layer::Messages, Content::empty());
    emit stateChanged();
}

// ---- Alert queue (0.3.3) ----

int OperatorController::alertRepeat() const
{
    return std::clamp(QSettings().value(QStringLiteral("alerts/repeat"), 2).toInt(), 1, 10);
}

void OperatorController::setAlertRepeat(int times)
{
    QSettings().setValue(QStringLiteral("alerts/repeat"), std::clamp(times, 1, 10));
    emit alertsChanged();
}

int OperatorController::alertSeconds() const
{
    return std::clamp(QSettings().value(QStringLiteral("alerts/seconds"), 8).toInt(), 2, 60);
}

void OperatorController::setAlertSeconds(int seconds)
{
    QSettings().setValue(QStringLiteral("alerts/seconds"), std::clamp(seconds, 2, 60));
    emit alertsChanged();
}

void OperatorController::setAlertTiming(int showMs, int gapMs)
{
    m_alertShowMs = showMs;
    m_alertGapMs = gapMs;
}

bool OperatorController::addAlert(const QString &text)
{
    const QString line = text.simplified();
    if (line.isEmpty())
        return false;
    m_alerts.append(line);
    if (m_alerts.size() == 1) {
        m_alertShown = 0;
        alertStep();
    }
    emit alertsChanged();
    return true;
}

void OperatorController::removeAlert(int index)
{
    if (index < 0 || index >= m_alerts.size())
        return;
    m_alerts.removeAt(index);
    if (index == 0) {
        m_alertTimer.stop();
        alertHide();
        m_alertShown = 0;
        if (!m_alerts.isEmpty())
            alertStep();
    }
    emit alertsChanged();
}

void OperatorController::clearAlerts()
{
    m_alerts.clear();
    m_alertTimer.stop();
    alertHide();
    m_alertShown = 0;
    emit alertsChanged();
}

// Takes the Messages layer back from an alert (a message the operator showed
// in the meantime is left alone).
void OperatorController::alertHide()
{
    if (m_alertOn && m_show.scene().layer(Layer::Messages).content.style.value(QStringLiteral("alert")).toBool()) {
        m_show.setContent(Layer::Messages, Content::empty());
        emit stateChanged();
    }
    m_alertOn = false;
}

// One tick of the queue: show the first alert, or take it down (a gap), or move on.
void OperatorController::alertStep()
{
    if (m_alerts.isEmpty())
        return;
    Content content = Content::textContent(m_alerts.constFirst());
    // The look is the message look, but large, white on red, never scrolling, so it stands out.
    QVariantMap options = messageOptions();
    options.insert(QStringLiteral("size"), QStringLiteral("l"));
    options.insert(QStringLiteral("boxOpacity"), 100);
    options.insert(QStringLiteral("textColour"), QStringLiteral("#FFFFFF"));
    options.insert(QStringLiteral("boxColour"), QStringLiteral("#B3261E"));
    content.style = messageStyle(options, false);
    content.style.insert(QStringLiteral("alert"), true);
    m_show.setContent(Layer::Messages, content);
    m_alertOn = true;
    ++m_alertShown;
    m_alertTimer.start(m_alertShowMs > 0 ? m_alertShowMs : alertSeconds() * 1000);
    emit stateChanged();
    emit alertsChanged();
}

} // namespace lumen::app

namespace lumen::app {

// ---- Stage display (batch 13) ----

QString OperatorController::notesOf(const ItemView &view, const SlideView &slide)
{
    QStringList notes;
    if (!slide.notes.trimmed().isEmpty())
        notes << slide.notes.trimmed();
    if (!view.notes.trimmed().isEmpty())
        notes << view.notes.trimmed();
    return notes.join(QStringLiteral("\n"));
}

QString OperatorController::itemNotes() const
{
    const ItemView *view = selected();
    return view ? view->notes : QString();
}

bool OperatorController::canEditItemNotes() const
{
    return m_db && m_plan && m_current >= 0 && m_current < int(m_plan->items.size());
}

bool OperatorController::setSelectedItemNotes(const QString &notes)
{
    return canEditItemNotes() && notes != itemNotes() && setItemNotes(m_current, notes);
}

QString OperatorController::liveNotes() const
{
    const ItemView *live = liveView();
    if (!live || m_positionSlide < 0 || m_positionSlide >= int(live->slides.size()))
        return {};
    return notesOf(*live, live->slides[size_t(m_positionSlide)]);
}

QJsonObject OperatorController::stageState() const
{
    QJsonObject state;
    // On air: the item and slide last sent live, while something shows.
    const ItemView *live = m_onAir ? item(m_positionItem) : nullptr;
    if (live && keyOf(*live) != m_positionKey)
        live = nullptr;
    const bool slideShowing = !m_show.scene().layer(Layer::Slide).content.isEmpty()
                              || !m_show.scene().layer(Layer::Media).content.isEmpty();
    if (live && slideShowing && m_positionSlide >= 0 && m_positionSlide < int(live->slides.size())) {
        const SlideView &slide = live->slides[size_t(m_positionSlide)];
        state.insert("item", live->title);
        QStringList detail;
        if (!live->key.isEmpty() && live->transpose != 0)
            detail << tr("Key of %1 (written in %2)").arg(core::songs::transposeKey(live->key, live->transpose), live->key);
        else if (!live->key.isEmpty())
            detail << tr("Key of %1").arg(live->key);
        if (live->capo > 0 && !live->key.isEmpty())
            detail << tr("Capo %1 (shapes in %2)").arg(live->capo).arg(core::songs::capoKey(live->key, live->transpose, live->capo));
        else if (live->capo > 0)
            detail << tr("Capo %1").arg(live->capo);
        if (!live->notes.isEmpty())
            detail << live->notes; // the plan item's notes, in the header
        state.insert("detail", detail.join(QStringLiteral(" · ")));
        // The slide's private notes: only here and (with the item's) on the
        // operator's Live panel, never in the output's scene.
        if (!slide.notes.trimmed().isEmpty())
            state.insert("notes", slide.notes.trimmed());
        state.insert("group", slide.group);
        QString now = slide.text;
        if (now.isEmpty() && slide.mediaKind == QLatin1String("video"))
            now = tr("[Video] %1").arg(live->title);
        else if (now.isEmpty() && slide.mediaKind == QLatin1String("image"))
            now = tr("[Picture] %1").arg(live->title);
        state.insert("now", now);
        if (!slide.emphasis.isEmpty() && now == slide.text)
            state.insert("nowEmphasis", slide.emphasis);
        // A countdown on the slide (a timer element) counts on the stage too.
        if (slide.hasTimer && m_timerSource) {
            if (const auto timer = m_timerSource(slide.timerName))
                state.insert("nowTimer", *timer);
        }
        for (const QJsonValue &value : resolveTimers(slide.elements)) {
            if (state.contains("nowTimer"))
                break;
            const QJsonObject element = value.toObject();
            if (element.contains("timer")) {
                state.insert("nowTimer", element.value("timer"));
                break;
            }
        }
        // For the band (the Chords layout): the same lines with chords.
        if (!slide.chords.isEmpty())
        {
            state.insert("nowChords", chordsForStage(slide.chords, live->transpose, live->key, live->capo));
            state.insert("nowChordLines", chordLinesForStage(slide.chords, live->transpose, live->key, live->capo));
        }
        // The arrangement, with the part on air marked: each change of group
        // in play order is the next chip.
        int chip = 0;
        for (int i = 1; i <= m_positionSlide; ++i)
            chip += live->slides[size_t(i)].group != live->slides[size_t(i - 1)].group ? 1 : 0;
        QJsonArray chips;
        for (int i = 0; i < int(live->chips.size()); ++i)
            chips.append(QJsonObject{{"label", live->chips[size_t(i)].label}, {"current", i == chip}});
        if (chips.size() > 1)
            state.insert("arrangement", chips);
    }
    // Next: what Space sends.
    if (const ItemView *view = selected(); view && previewSlide() >= 0) {
        const SlideView &next = view->slides[size_t(previewSlide())];
        state.insert("next", next.text.isEmpty() && !next.mediaKind.isEmpty() ? view->title : next.text);
        state.insert("nextGroup", next.group);
        if (!next.chords.isEmpty()) {
            state.insert("nextChords", chordsForStage(next.chords, view->transpose, view->key, view->capo));
            state.insert("nextChordLines", chordLinesForStage(next.chords, view->transpose, view->key, view->capo));
        }
    }
    // Corner props on the output: the stage may show them too (its own
    // switches decide). The countdown carries the timer's wall-clock times,
    // so it reads the same as on the output.
    const Content &props = m_show.scene().layer(Layer::Props).content;
    if (props.kind == Content::Kind::Prop) {
        if (props.prop.contains("countdown")) {
            const QJsonObject c = props.prop.value("countdown").toObject();
            state.insert("propCountdown", QJsonObject{{"heading", c.value("heading")}, {"timer", c.value("timer")},
                                                      {"corner", c.value("corner")}});
        }
        if (props.prop.contains("bug")) {
            const QJsonObject b = props.prop.value("bug").toObject();
            state.insert("propBug", QJsonObject{{"image", b.value("image")}, {"corner", b.value("corner")}});
        }
    }
    return state;
}

} // namespace lumen::app

namespace lumen::app {

// ---- Composed slides (batch 16) ----

// Timer elements name their timer; on air they carry its spec, so the
// renderer counts them.
QJsonArray OperatorController::resolveTimers(const QJsonArray &elements) const
{
    QJsonArray out;
    for (const QJsonValue &value : elements) {
        QJsonObject element = value.toObject();
        if (element.value("type").toString() == QLatin1String("timer") && m_timerSource) {
            if (const auto spec = m_timerSource(element.value("timerName").toString()))
                element.insert("timer", *spec);
        }
        out.append(element);
    }
    return out;
}

QVariantList OperatorController::previewElements() const
{
    const ItemView *view = selected();
    const int index = previewSlide();
    if (!view || index < 0)
        return {};
    return resolveTimers(view->slides[size_t(index)].elements).toVariantList();
}

QVariantList OperatorController::liveElements() const
{
    const Content &content = m_show.scene().layer(Layer::Slide).content;
    return content.kind == Content::Kind::Composed ? content.elements.toVariantList() : QVariantList();
}

} // namespace lumen::app

namespace lumen::app {

void OperatorController::refreshAfterEdit()
{
    if (m_librarySong && m_db) {
        if (auto view = loadPresentationView(*m_db, m_librarySong->presentationId); view.ok())
            m_librarySong = std::move(view).value();
    }
    // The song shown from the library (or removed while live) stays shown.
    const int outside = m_current == libraryItem || m_current == removedItem ? m_current : -1;
    if (m_plan)
        reloadPlan(outside != -1 ? 0 : m_current);
    if (outside != -1)
        m_current = outside;
    showSelected();
    refreshDecks();
    refreshMedia();
    emit stateChanged();
}

} // namespace lumen::app

namespace lumen::app {

void OperatorController::refreshLibrary()
{
    searchSongs(m_search);
    refreshSavedPlans();
    refreshTemplates();
    refreshMedia();
    refreshDecks();
    emit stateChanged();
}

} // namespace lumen::app

namespace lumen::app {

// ---- Timecode cues (batch 20) ----

bool OperatorController::playCues(const QJsonObject &timeline, qint64 offsetMs)
{
    // timeline: the item's {"audio", "cues": [{"ms", "slide"}]}, or with
    // "source": "mtc", "mtcDevice" and "mtcStart" to follow MIDI timecode.
    const ItemView *view = selected();
    if (m_editMode || !view)
        return false;
    QJsonArray cues;
    for (const QJsonValue &v : timeline.value("cues").toArray()) {
        const int slide = v.toObject().value("slide").toInt(-1);
        if (slide < 0 || slide >= int(view->slides.size()))
            continue;
        cues.append(QJsonObject{{"ms", v.toObject().value("ms").toInteger()},
                                {"content", core::show::contentToJson(slideContent(*view, slide))}});
    }
    if (cues.isEmpty())
        return false;
    static int runs = 0;
    QJsonObject live{{"id", QStringLiteral("%1-%2").arg(view->presentationId).arg(++runs)},
                     {"audio", timeline.value("audio").toString()},
                     {"playing", true},
                     {"offsetMs", offsetMs},
                     {"delayMs", timeline.value("delayMs").toInteger()},
                     {"cues", cues}};
    const bool timecode = timeline.value("source").toString() == QLatin1String("mtc");
    if (timecode) {
        live.insert("source", QStringLiteral("mtc"));
        live.insert("mtcDevice", timeline.value("mtcDevice").toString());
        live.insert("mtcStart", timeline.value("mtcStart").toString());
        live.remove("audio");
    }
    std::vector<std::pair<Layer, Content>> changes{{Layer::Slide, Content::cued(live)}};
    if (!m_show.scene().layer(Layer::Media).content.isEmpty())
        changes.push_back({Layer::Media, Content::empty()});
    if (const auto background = backgroundContent(view->background); background && !m_manualBackground)
        changes.push_back({Layer::Background, *background});
    stopLoop(); // the cues take the screen
    m_positionItem = m_current;
    m_positionKey = keyOf(*view);
    m_positionSlide = -1;
    m_positionLabel = timecode ? tr("Following MIDI timecode") : tr("Following the backing track");
    m_onAir = true;
    applyTransition(); // cues are not the last slide: the Live panel's way
    m_show.setContents(changes);
    return true;
}

void OperatorController::stopCues()
{
    if (cuesPlaying()) {
        applyTransition();
        m_show.setContent(Layer::Slide, Content::empty());
    }
}

bool OperatorController::cuesPlaying() const
{
    return m_show.scene().layer(Layer::Slide).content.kind == Content::Kind::Cued;
}

} // namespace lumen::app
