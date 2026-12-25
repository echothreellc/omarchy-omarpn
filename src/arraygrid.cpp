#include "arraygrid.h"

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

bool ArrayGrid::store(QString text) {
    text = text.trimmed().replace(',', '.').replace(QChar(0x2212), '-');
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
