#include "arraygrid.h"
#include "arraytable.h"

namespace Terminal {
void ArrayGrid::move(int vertical, int horizontal) {
    row = qBound(0, row + vertical, height() - 1);
    column = qBound(0, column + horizontal, width() - 1);
}

void ArrayGrid::advance(int step) {
    const int index = qBound(0, row * width() + column + step, height() * width() - 1);
    row = index / width();
    column = index % width();
}

bool ArrayGrid::change(bool byRow, bool insert) {
    if (byRow && vector) return false;
    const int size = byRow ? height() : width();
    const int other = byRow ? width() : height();
    if (insert ? size >= Backend::arrayLimit / other : size == 1) return false;
    if (byRow) {
        if (insert) values.insert(row + 1, QStringList(width(), "0"));
        else values.removeAt(row);
    } else {
        for (auto &line : values) {
            if (insert) line.insert(column + 1, "0");
            else line.removeAt(column);
        }
    }
    if (insert) ++(byRow ? row : column);
    move(0, 0);
    return true;
}

bool ArrayGrid::resize(int rows, int columns) {
    if (rows < 1 || columns < 1 || rows > Backend::arrayLimit / columns ||
        (vector && rows != 1)) return false;
    values.resize(rows);
    for (auto &line : values) line.resize(columns, "0");
    move(0, 0);
    return true;
}

QString ArrayGrid::paste(const QString &text) {
    QList<QStringList> next;
    const auto error = ArrayTable::paste(values, next, row, column, vector, !text.contains('\t'), text);
    if (error.isEmpty()) values = std::move(next);
    return error;
}

bool ArrayGrid::store(QString text) {
    text = ArrayTable::normalizedCell(text);
    if (!Backend::validCell(text)) return false;
    values[row][column] = text;
    return true;
}

QString ArrayGrid::literal() const {
    QStringList rows;
    for (const auto &line : values) rows.append("[" + line.join(' ') + "]");
    return vector ? rows.first() : "[" + rows.join("") + "]";
}
}
