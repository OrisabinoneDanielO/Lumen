#include "planstore.h"

#include "lumen/core/data/repository.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include <algorithm>

namespace lumen::app::plans {

using namespace core;
using namespace core::data;

namespace {

Error invalid(const QString &message)
{
    return Error{Error::Code::Invalid, message};
}

// Writes positions 0, 1, 2, ... in the given order.
Status renumber(Database &db, std::vector<PlanItem> &items)
{
    for (int i = 0; i < int(items.size()); ++i) {
        if (items[size_t(i)].position == i)
            continue;
        items[size_t(i)].position = i;
        if (auto updated = Repository<PlanItem>(db).update(items[size_t(i)]); !updated.ok())
            return updated;
    }
    return success();
}

Error sqlFailed(const QSqlQuery &query)
{
    return Error{Error::Code::Database, query.lastError().text()};
}

QJsonObject itemJson(const PlanItem &item)
{
    QJsonObject json;
    if (!item.presentationId.isEmpty())
        json.insert(QStringLiteral("presentationId"), item.presentationId);
    if (!item.arrangementId.isEmpty())
        json.insert(QStringLiteral("arrangementId"), item.arrangementId);
    if (!item.headerText.isEmpty())
        json.insert(QStringLiteral("header"), item.headerText);
    if (!item.notes.isEmpty())
        json.insert(QStringLiteral("notes"), item.notes);
    if (item.durationSeconds > 0)
        json.insert(QStringLiteral("seconds"), item.durationSeconds);
    return json;
}

} // namespace

Result<std::vector<PlanSummary>> list(Database &db)
{
    auto all = Repository<Plan>(db).list();
    if (!all.ok())
        return all.error();
    std::vector<PlanSummary> rows;
    for (const Plan &plan : all.value()) {
        auto items = Repository<PlanItem>(db).listChildren(plan.id);
        rows.push_back({plan.id, plan.name, plan.date, items.ok() ? int(items.value().size()) : 0});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const PlanSummary &a, const PlanSummary &b) {
        if (a.date != b.date)
            return a.date > b.date; // newest first; undated last
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return rows;
}

Result<Plan> create(Database &db, const QString &name, const QDate &date)
{
    if (name.trimmed().isEmpty())
        return invalid(QStringLiteral("A plan needs a name"));
    return Repository<Plan>(db).create({.name = name.trimmed(), .date = date});
}

Result<Plan> duplicate(Database &db, const QString &planId, const QString &name, const QDate &date)
{
    Plan copy;
    const Status done = db.inTransaction([&]() -> Status {
        auto items = Repository<PlanItem>(db).listChildren(planId);
        if (!items.ok())
            return items.error();
        auto created = create(db, name, date);
        if (!created.ok())
            return created.error();
        copy = created.value();
        for (PlanItem item : items.value()) {
            item.id.clear();
            item.planId = copy.id;
            if (auto added = Repository<PlanItem>(db).create(item); !added.ok())
                return added.error();
        }
        return success();
    });
    if (!done.ok())
        return done.error();
    return copy;
}

Status remove(Database &db, const QString &planId)
{
    return Repository<Plan>(db).remove(planId);
}

Status rename(Database &db, const QString &planId, const QString &name, const QDate &date)
{
    auto plan = Repository<Plan>(db).get(planId);
    if (!plan.ok())
        return plan.error();
    if (name.trimmed().isEmpty())
        return invalid(QStringLiteral("A plan needs a name"));
    plan.value().name = name.trimmed();
    plan.value().date = date;
    return Repository<Plan>(db).update(plan.value());
}

Result<PlanItem> addHeader(Database &db, const QString &planId, int position, const QString &text)
{
    if (text.trimmed().isEmpty())
        return invalid(QStringLiteral("A header needs a label"));
    PlanItem header;
    const Status done = db.inTransaction([&]() -> Status {
        auto items = Repository<PlanItem>(db).listChildren(planId);
        if (!items.ok())
            return items.error();
        position = std::clamp(position, 0, int(items.value().size()));
        auto created = Repository<PlanItem>(db).create(
            {.planId = planId, .position = int(items.value().size()), .headerText = text.trimmed()});
        if (!created.ok())
            return created.error();
        header = created.value();
        std::vector<PlanItem> ordered = items.value();
        ordered.insert(ordered.begin() + position, header);
        if (auto numbered = renumber(db, ordered); !numbered.ok())
            return numbered;
        header.position = position;
        return success();
    });
    if (!done.ok())
        return done.error();
    return header;
}

Status removeItem(Database &db, const QString &planId, int position)
{
    return db.inTransaction([&]() -> Status {
        auto items = Repository<PlanItem>(db).listChildren(planId);
        if (!items.ok())
            return items.error();
        std::vector<PlanItem> ordered = items.value();
        if (position < 0 || position >= int(ordered.size()))
            return invalid(QStringLiteral("No item at position %1").arg(position));
        if (auto removed = Repository<PlanItem>(db).remove(ordered[size_t(position)].id); !removed.ok())
            return removed;
        ordered.erase(ordered.begin() + position);
        return renumber(db, ordered);
    });
}

Status moveItem(Database &db, const QString &planId, int from, int to)
{
    return db.inTransaction([&]() -> Status {
        auto items = Repository<PlanItem>(db).listChildren(planId);
        if (!items.ok())
            return items.error();
        std::vector<PlanItem> ordered = items.value();
        const int count = int(ordered.size());
        if (from < 0 || from >= count || to < 0 || to >= count)
            return invalid(QStringLiteral("Cannot move item %1 to %2").arg(from).arg(to));
        PlanItem moving = ordered[size_t(from)];
        ordered.erase(ordered.begin() + from);
        ordered.insert(ordered.begin() + to, moving);
        return renumber(db, ordered);
    });
}

Status setNotes(Database &db, const QString &planId, int position, const QString &notes)
{
    auto items = Repository<PlanItem>(db).listChildren(planId);
    if (!items.ok())
        return items.error();
    if (position < 0 || position >= int(items.value().size()))
        return invalid(QStringLiteral("No item at position %1").arg(position));
    PlanItem item = items.value()[size_t(position)];
    item.notes = notes;
    return Repository<PlanItem>(db).update(item);
}

Status setDuration(Database &db, const QString &planId, int position, int seconds)
{
    auto items = Repository<PlanItem>(db).listChildren(planId);
    if (!items.ok())
        return items.error();
    if (position < 0 || position >= int(items.value().size()))
        return invalid(QStringLiteral("No item at position %1").arg(position));
    PlanItem item = items.value()[size_t(position)];
    item.durationSeconds = std::clamp(seconds, 0, 24 * 3600);
    return Repository<PlanItem>(db).update(item);
}

Result<std::vector<TemplateSummary>> listTemplates(Database &db)
{
    QSqlQuery query(db.connection());
    if (!query.exec(QStringLiteral("SELECT id, name, items FROM plan_templates")))
        return sqlFailed(query);
    std::vector<TemplateSummary> rows;
    while (query.next()) {
        const QJsonArray items = QJsonDocument::fromJson(query.value(2).toByteArray()).array();
        rows.push_back({query.value(0).toString(), query.value(1).toString(), int(items.size())});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const TemplateSummary &a, const TemplateSummary &b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return rows;
}

Result<QString> saveTemplate(Database &db, const QString &planId, const QString &name)
{
    if (name.trimmed().isEmpty())
        return invalid(QStringLiteral("A template needs a name"));
    auto items = Repository<PlanItem>(db).listChildren(planId);
    if (!items.ok())
        return items.error();
    QJsonArray array;
    for (const PlanItem &item : items.value())
        array.append(itemJson(item));
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlQuery query(db.connection());
    query.prepare(QStringLiteral("INSERT INTO plan_templates (id, name, items) VALUES (?, ?, ?)"));
    query.addBindValue(id);
    query.addBindValue(name.trimmed());
    query.addBindValue(QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
    if (!query.exec())
        return sqlFailed(query);
    return id;
}

Status renameTemplate(Database &db, const QString &templateId, const QString &name)
{
    if (name.trimmed().isEmpty())
        return invalid(QStringLiteral("A template needs a name"));
    QSqlQuery query(db.connection());
    query.prepare(QStringLiteral("UPDATE plan_templates SET name = ? WHERE id = ?"));
    query.addBindValue(name.trimmed());
    query.addBindValue(templateId);
    if (!query.exec())
        return sqlFailed(query);
    if (query.numRowsAffected() != 1)
        return Error{Error::Code::NotFound, QStringLiteral("No template %1").arg(templateId)};
    return success();
}

Status removeTemplate(Database &db, const QString &templateId)
{
    QSqlQuery query(db.connection());
    query.prepare(QStringLiteral("DELETE FROM plan_templates WHERE id = ?"));
    query.addBindValue(templateId);
    if (!query.exec())
        return sqlFailed(query);
    if (query.numRowsAffected() != 1)
        return Error{Error::Code::NotFound, QStringLiteral("No template %1").arg(templateId)};
    return success();
}

Result<FromTemplate> newFromTemplate(Database &db, const QString &templateId, const QString &name, const QDate &date)
{
    QSqlQuery query(db.connection());
    query.prepare(QStringLiteral("SELECT items FROM plan_templates WHERE id = ?"));
    query.addBindValue(templateId);
    if (!query.exec())
        return sqlFailed(query);
    if (!query.next())
        return Error{Error::Code::NotFound, QStringLiteral("No template %1").arg(templateId)};
    const QJsonArray items = QJsonDocument::fromJson(query.value(0).toByteArray()).array();
    query.finish();

    FromTemplate made;
    const Status done = db.inTransaction([&]() -> Status {
        auto created = create(db, name, date);
        if (!created.ok())
            return created.error();
        made.plan = created.value();
        int position = 0;
        for (const QJsonValue &value : items) {
            const QJsonObject json = value.toObject();
            PlanItem item{.planId = made.plan.id,
                          .position = position,
                          .presentationId = json.value(QStringLiteral("presentationId")).toString(),
                          .arrangementId = json.value(QStringLiteral("arrangementId")).toString(),
                          .headerText = json.value(QStringLiteral("header")).toString(),
                          .notes = json.value(QStringLiteral("notes")).toString(),
                          .durationSeconds = json.value(QStringLiteral("seconds")).toInt()};
            if (!item.presentationId.isEmpty()) {
                if (!Repository<Presentation>(db).get(item.presentationId).ok()) {
                    ++made.skipped; // deleted from the library since
                    continue;
                }
                if (!item.arrangementId.isEmpty() && !Repository<Arrangement>(db).get(item.arrangementId).ok())
                    item.arrangementId.clear(); // the song's default order instead
            } else if (item.headerText.isEmpty()) {
                continue;
            }
            if (auto added = Repository<PlanItem>(db).create(item); !added.ok())
                return added.error();
            ++position;
        }
        return success();
    });
    if (!done.ok())
        return done.error();
    return made;
}

} // namespace lumen::app::plans
