#pragma once

#include "lumen/core/data/database.h"
#include "lumen/core/result.h"

#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <vector>

namespace lumen::core::data {

// What a removal is about to delete, kept so it can be put back (Undo).
// Take it before deleting; restore() puts the rows back with their old ids.
struct RemovedRows
{
    struct Row
    {
        QString table;
        QVariantMap values; // column name to value
    };
    std::vector<Row> rows; // owners before what they own
    // Theme removals: presentations that used the theme.
    QString themeId;
    QStringList themeUsers;

    bool empty() const { return rows.empty(); }
    // The plans that had items removed, and whether one did.
    QStringList planIds() const;
};

// A presentation with its slides, arrangements and elements, the media it
// uses, and the plan items that show it.
Result<RemovedRows> capturePresentation(Database &db, const QString &presentationId);

// A theme, its template elements, and which presentations use it.
Result<RemovedRows> captureTheme(Database &db, const QString &themeId);

// Puts captured rows back, in one transaction. Rows still there are left
// alone; a plan item whose plan has gone is skipped; a theme choice made
// since the removal is kept.
Status restoreRemoved(Database &db, const RemovedRows &removed);

} // namespace lumen::core::data
