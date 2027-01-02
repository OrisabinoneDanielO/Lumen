// The quick finder's part of the OperatorController (see operatorcontroller.h).

#include "operatorcontroller.h"

#include <algorithm>

namespace lumen::app {

namespace {
constexpr int perGroup = 6;
}

QVariantList OperatorController::quickFind(const QString &query) const
{
    const QStringList words = query.simplified().split(u' ', Qt::SkipEmptyParts);
    if (words.isEmpty())
        return {};
    const auto matches = [&words](const QString &text) {
        return std::all_of(words.begin(), words.end(),
                           [&text](const QString &w) { return text.contains(w, Qt::CaseInsensitive); });
    };
    QVariantList out;
    const auto add = [&out](const QString &kind, const QString &id, int row, const QString &title,
                            const QString &detail) {
        out << QVariantMap{{"kind", kind}, {"id", id}, {"row", row}, {"title", title}, {"detail", detail}};
    };
    if (m_songs) {
        // The library's own search: title, author, CCLI number and lyrics.
        if (const auto hits = m_songs->search(query, perGroup); hits.ok())
            for (const auto &hit : hits.value())
                add(QStringLiteral("song"), hit.presentationId, -1, hit.title, hit.author);
    }
    const auto scan = [&](const RowModel &model, const QString &kind) {
        int found = 0;
        for (int row = 0; row < model.count() && found < perGroup; ++row) {
            const QVariantMap entry = model.get(row);
            const QString title = entry.value(QStringLiteral("title")).toString();
            if (!matches(title))
                continue;
            add(kind, entry.value(QStringLiteral("presentationId")).toString(), row, title, {});
            ++found;
        }
    };
    scan(m_mediaModel, QStringLiteral("media"));
    scan(m_deckModel, QStringLiteral("deck"));
    if (m_plan) {
        int found = 0;
        for (int i = 0; i < int(m_plan->items.size()) && found < perGroup; ++i) {
            const ItemView &view = m_plan->items[std::size_t(i)];
            if (!matches(view.title))
                continue;
            add(QStringLiteral("plan"), view.planItemId, i, view.title, view.subtitle);
            ++found;
        }
    }
    return out;
}

bool OperatorController::quickOpen(const QString &kind, const QString &id, int row, bool live)
{
    const bool send = live && !m_editMode;
    if (kind == QLatin1String("plan")) {
        if (!m_plan || row < 0 || row >= int(m_plan->items.size()))
            return false;
        if (send)
            return playItem(row);
        selectItem(row);
        return m_current == row;
    }
    if (kind == QLatin1String("media")) {
        if (!showMedia(row))
            return false;
    } else if (kind == QLatin1String("deck")) {
        if (!showDeck(row))
            return false;
    } else if (kind == QLatin1String("song")) {
        if (!m_editMode)
            return showSongById(id, send);
        if (!m_db)
            return false;
        auto view = loadPresentationView(*m_db, id);
        return view.ok() && showItem(std::move(view).value());
    } else {
        return false;
    }
    return !send || goLive(0);
}

bool OperatorController::quickAdd(const QString &kind, const QString &id)
{
    if (kind == QLatin1String("plan") || id.isEmpty())
        return false;
    return addPresentationToPlan(id);
}

} // namespace lumen::app
