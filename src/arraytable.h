#pragma once
#include "backend.h"

namespace ArrayTable {
inline QString normalizedCell(QString text) {
    return text.trimmed().replace(',', '.').replace(QChar(0x2212), '-');
}

// Parse a numeric spreadsheet selection without exposing a partial update.
inline QString paste(const QList<QStringList> &cells, QList<QStringList> &next, int row,
                     int column, bool vector, bool csv, QString text) {
    if (row < 0 || column < 0 || row >= Backend::arrayLimit || column >= Backend::arrayLimit)
        return QObject::tr("Invalid array dimensions");
    const QChar delimiter = csv ? ',' : '\t';
    text.replace("\r\n", "\n").replace('\r', '\n');
    if (text.endsWith('\n')) text.chop(1);
    const auto lines = text.split('\n');
    const int height = qMax(int(cells.size()), row + int(lines.size()));
    const int fieldsPerRow = lines.first().count(delimiter) + 1;
    const int width = qMax(cells.isEmpty() ? 0 : int(cells.first().size()), column + fieldsPerRow);
    if ((vector && height > 1) || height > Backend::arrayLimit / width) return QObject::tr("Invalid array dimensions");
    // Validate the entire spreadsheet block before publishing any changes.
    next = cells;
    while (next.size() < height) next.append(QStringList{});
    for (auto &line : next)
        while (line.size() < width) line.append("0");
    for (int i = 0; i < lines.size(); ++i) {
        const auto fields = lines[i].split(delimiter);
        if (fields.size() != fieldsPerRow) return QObject::tr("Invalid array dimensions");
        for (int j = 0; j < fields.size(); ++j) {
            auto field = fields[j].trimmed();
            if (csv && field.size() >= 2 && field.startsWith('"') && field.endsWith('"'))
                field = field.sliced(1, field.size() - 2);
            const auto value = normalizedCell(field);
            if (!Backend::validCell(value)) return QObject::tr("Invalid cell (%1, %2)").arg(row + i + 1).arg(column + j + 1);
            next[row + i][column + j] = value;
        }
    }
    return {};
}
}
