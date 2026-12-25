#pragma once
#include "backend.h"

namespace Terminal {
struct GridCursor {
    int row = 0, column = 0;
    int firstRow = 0, firstColumn = 0;
};

struct ArrayGrid : GridCursor {
    QList<QStringList> values{{"0"}};
    bool vector = false;
    int height() const { return values.size(); }
    int width() const { return values.first().size(); }
    QString cell() const { return values.at(row).at(column); }
    void move(int vertical, int horizontal);
    void advance(int step);
    bool store(QString text);
    QString literal() const;
};
}
