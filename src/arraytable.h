#pragma once
#include "backend.h"

namespace ArrayTable {
inline QString normalizedCell(QString text) {
    text = text.trimmed().replace(QChar(0x2212), '-');
    if (!text.startsWith('(')) return text.replace(',', '.');
    if (text.contains(';')) text.replace(',', '.').replace(';', ',');
    return text;
}

inline QString formatRow(QStringList row, bool csv) {
    if (csv)
        for (auto &field : row)
            if (field.contains(',')) field = '"' + field + '"';
    return row.join(csv ? ',' : '\t');
}

// Accept both quoted CSV pairs and direct pastes such as (1,2),3.
inline QStringList splitRow(const QString &line, bool csv) {
    if (!csv) return line.split('\t');
    QStringList fields;
    bool quoted = false, pair = false;
    int start = 0;
    for (int i = 0; i < line.size(); ++i) {
        const auto ch = line[i];
        if (ch == '"') quoted = !quoted;
        else if (ch == '(') pair = true;
        else if (ch == ')') pair = false;
        else if (ch == ',' && !quoted && !pair) {
            fields.append(line.mid(start, i - start));
            start = i + 1;
        }
    }
    fields.append(line.mid(start));
    return fields;
}

// Parse a numeric spreadsheet selection without exposing a partial update.
inline QString paste(const QList<QStringList> &cells, QList<QStringList> &next, int row,
                     int column, bool vector, bool csv, QString text) {
    if (row < 0 || column < 0 || row >= Backend::arrayLimit || column >= Backend::arrayLimit)
        return QObject::tr("Invalid array dimensions");
    text.replace("\r\n", "\n").replace('\r', '\n');
    if (text.endsWith('\n')) text.chop(1);
    const auto lines = text.split('\n');
    const int height = qMax(int(cells.size()), row + int(lines.size()));
    const int fieldsPerRow = splitRow(lines.first(), csv).size();
    const int width = qMax(cells.isEmpty() ? 0 : int(cells.first().size()), column + fieldsPerRow);
    if ((vector && height > 1) || height > Backend::arrayLimit / width) return QObject::tr("Invalid array dimensions");
    // Validate the entire spreadsheet block before publishing any changes.
    next = cells;
    while (next.size() < height) next.append(QStringList{});
    for (auto &line : next)
        while (line.size() < width) line.append("0");
    for (int i = 0; i < lines.size(); ++i) {
        const auto fields = splitRow(lines[i], csv);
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
