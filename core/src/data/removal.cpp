#include "lumen/core/data/removal.h"

#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>

namespace lumen::core::data {

namespace {

Status run(QSqlQuery &query, const QString &sql, const QVariantList &binds)
{
    if (!query.prepare(sql))
        return Error{Error::Code::Database, query.lastError().text()};
    for (const QVariant &value : binds)
        query.addBindValue(value);
    if (!query.exec())
        return Error{Error::Code::Database, query.lastError().text()};
    return success();
}

// Appends the rows of `table` matching `where`.
Status take(Database &db, RemovedRows &into, const QString &table, const QString &where, const QVariantList &binds)
{
    QSqlQuery query(db.connection());
    if (auto s = run(query, QStringLiteral("SELECT * FROM %1 WHERE %2").arg(table, where), binds); !s.ok())
        return s;
    while (query.next()) {
        const QSqlRecord record = query.record();
        RemovedRows::Row row;
        row.table = table;
        for (int i = 0; i < record.count(); ++i)
            row.values.insert(record.fieldName(i), record.value(i));
        into.rows.push_back(row);
    }
    return success();
}

bool present(Database &db, const QString &table, const QString &id)
{
    QSqlQuery query(db.connection());
    return run(query, QStringLiteral("SELECT 1 FROM %1 WHERE id = ?").arg(table), {id}).ok() && query.next();
}

Status insert(Database &db, const QString &table, const QVariantMap &values)
{
    QStringList columns, marks;
    QVariantList binds;
    for (auto it = values.begin(); it != values.end(); ++it) {
        columns << it.key();
        marks << QStringLiteral("?");
        binds << it.value();
    }
    QSqlQuery query(db.connection());
    return run(query,
               QStringLiteral("INSERT OR IGNORE INTO %1 (%2) VALUES (%3)")
                   .arg(table, columns.join(u", "), marks.join(u", ")),
               binds);
}

// Positions 0, 1, 2...; a restored item takes its old place back from one
// that has moved into it.
Status renumber(Database &db, const QString &planId, const QSet<QString> &restored)
{
    QSqlQuery query(db.connection());
    if (auto s = run(query, QStringLiteral("SELECT id, position FROM plan_items WHERE plan_id = ? ORDER BY position"),
                     {planId});
        !s.ok())
        return s;
    std::vector<std::pair<QString, int>> items;
    while (query.next())
        items.emplace_back(query.value(0).toString(), query.value(1).toInt());
    std::stable_sort(items.begin(), items.end(), [&](const auto &a, const auto &b) {
        if (a.second != b.second)
            return a.second < b.second;
        return restored.contains(a.first) && !restored.contains(b.first);
    });
    for (std::size_t i = 0; i < items.size(); ++i) {
        QSqlQuery update(db.connection());
        if (auto s = run(update, QStringLiteral("UPDATE plan_items SET position = ? WHERE id = ?"),
                         {int(i), items[i].first});
            !s.ok())
            return s;
    }
    return success();
}

} // namespace

QStringList RemovedRows::planIds() const
{
    QStringList ids;
    for (const Row &row : rows) {
        if (row.table == QLatin1String("plan_items") && !ids.contains(row.values.value(QStringLiteral("plan_id")).toString()))
            ids << row.values.value(QStringLiteral("plan_id")).toString();
    }
    return ids;
}

Result<RemovedRows> capturePresentation(Database &db, const QString &presentationId)
{
    RemovedRows removed;
    const QString groups = QStringLiteral("(SELECT id FROM slide_groups WHERE presentation_id = ?)");
    const QString slides = QStringLiteral("(SELECT id FROM slides WHERE group_id IN %1)").arg(groups);
    const std::pair<const char *, QString> parts[] = {
        {"media_assets", QStringLiteral("id IN (SELECT media_asset_id FROM elements WHERE slide_id IN %1)").arg(slides)},
        {"presentations", QStringLiteral("id = ?")},
        {"slide_groups", QStringLiteral("presentation_id = ?")},
        {"arrangements", QStringLiteral("presentation_id = ?")},
        {"arrangement_groups", QStringLiteral("arrangement_id IN (SELECT id FROM arrangements WHERE presentation_id = ?)")},
        {"slides", QStringLiteral("group_id IN %1").arg(groups)},
        {"elements", QStringLiteral("slide_id IN %1").arg(slides)},
        {"song_index", QStringLiteral("presentation_id = ?")},
        {"plan_items", QStringLiteral("presentation_id = ?")},
    };
    for (const auto &[table, where] : parts) {
        if (auto s = take(db, removed, QLatin1String(table), where, {presentationId}); !s.ok())
            return s.error();
    }
    return removed;
}

Result<RemovedRows> captureTheme(Database &db, const QString &themeId)
{
    RemovedRows removed;
    removed.themeId = themeId;
    if (auto s = take(db, removed, QStringLiteral("themes"), QStringLiteral("id = ?"), {themeId}); !s.ok())
        return s.error();
    if (auto s = take(db, removed, QStringLiteral("elements"), QStringLiteral("theme_id = ?"), {themeId}); !s.ok())
        return s.error();
    QSqlQuery users(db.connection());
    if (auto s = run(users, QStringLiteral("SELECT id FROM presentations WHERE theme_id = ?"), {themeId}); !s.ok())
        return s.error();
    while (users.next())
        removed.themeUsers << users.value(0).toString();
    return removed;
}

Status restoreRemoved(Database &db, const RemovedRows &removed)
{
    return db.inTransaction([&]() -> Status {
        QSet<QString> restoredItems;
        for (const RemovedRows::Row &row : removed.rows) {
            QVariantMap values = row.values;
            if (row.table == QLatin1String("themes") && values.value(QStringLiteral("is_default")).toInt() == 1) {
                QSqlQuery demote(db.connection());
                if (auto s = run(demote, QStringLiteral("UPDATE themes SET is_default = 0 WHERE applies_to = ? AND id <> ?"),
                                 {values.value(QStringLiteral("applies_to")), values.value(QStringLiteral("id"))});
                    !s.ok())
                    return s;
            }
            if (row.table == QLatin1String("presentations")) {
                const QString theme = values.value(QStringLiteral("theme_id")).toString();
                if (!theme.isEmpty() && !present(db, QStringLiteral("themes"), theme))
                    values.insert(QStringLiteral("theme_id"), QVariant());
            }
            if (row.table == QLatin1String("plan_items")) {
                if (!present(db, QStringLiteral("plans"), values.value(QStringLiteral("plan_id")).toString()))
                    continue;
                restoredItems.insert(values.value(QStringLiteral("id")).toString());
            }
            if (auto s = insert(db, row.table, values); !s.ok())
                return s;
        }
        for (const QString &user : removed.themeUsers) {
            QSqlQuery link(db.connection());
            if (auto s = run(link, QStringLiteral("UPDATE presentations SET theme_id = ? WHERE id = ? AND theme_id IS NULL"),
                             {removed.themeId, user});
                !s.ok())
                return s;
        }
        for (const QString &plan : removed.planIds()) {
            if (auto s = renumber(db, plan, restoredItems); !s.ok())
                return s;
        }
        return success();
    });
}

} // namespace lumen::core::data
