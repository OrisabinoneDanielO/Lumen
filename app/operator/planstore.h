#pragma once

#include "lumen/core/data/database.h"
#include "lumen/core/data/entities.h"
#include "lumen/core/result.h"

#include <QDate>
#include <QString>

#include <vector>

namespace lumen::app {

// Saving, reusing and reordering service plans (batch 11). Every change is
// written to the library at once, inside a transaction, so nothing is lost
// if the app stops.
namespace plans {

struct PlanSummary
{
    QString id;
    QString name;
    QDate date;
    int items = 0;
};

// Newest date first, then by name.
core::Result<std::vector<PlanSummary>> list(core::data::Database &db);

core::Result<core::data::Plan> create(core::data::Database &db, const QString &name, const QDate &date);

// A copy with every item, header and note, named `name`, dated `date`.
core::Result<core::data::Plan> duplicate(core::data::Database &db, const QString &planId, const QString &name,
                                         const QDate &date);

core::Status remove(core::data::Database &db, const QString &planId);
core::Status rename(core::data::Database &db, const QString &planId, const QString &name, const QDate &date);

// Inserts a header (a label such as "Worship" or "Sermon") at `position`
// (clamped to the end).
core::Result<core::data::PlanItem> addHeader(core::data::Database &db, const QString &planId, int position,
                                             const QString &text);

// Removes one item; the items after it move up.
core::Status removeItem(core::data::Database &db, const QString &planId, int position);

// Moves the item at `from` to `to`; the others keep their order.
core::Status moveItem(core::data::Database &db, const QString &planId, int from, int to);

core::Status setNotes(core::data::Database &db, const QString &planId, int position, const QString &notes);

// An item's planned length in seconds (0: none), shown on the run sheet.
core::Status setDuration(core::data::Database &db, const QString &planId, int position, int seconds);

// Plan templates: a named copy of a plan's items in order (songs,
// scripture, media, headers, notes, lengths), kept in the library
// (`plan_templates`), from which new plans are made.
struct TemplateSummary
{
    QString id;
    QString name;
    int items = 0;
};

// By name.
core::Result<std::vector<TemplateSummary>> listTemplates(core::data::Database &db);
// Saves the plan's items as a new template named `name`; returns its id.
core::Result<QString> saveTemplate(core::data::Database &db, const QString &planId, const QString &name);
core::Status renameTemplate(core::data::Database &db, const QString &templateId, const QString &name);
core::Status removeTemplate(core::data::Database &db, const QString &templateId);

struct FromTemplate
{
    core::data::Plan plan;
    int skipped = 0; // items whose presentation is no longer in the library
};
// A new plan named `name`, dated `date`, with the template's items in order.
core::Result<FromTemplate> newFromTemplate(core::data::Database &db, const QString &templateId,
                                           const QString &name, const QDate &date);

} // namespace plans
} // namespace lumen::app
