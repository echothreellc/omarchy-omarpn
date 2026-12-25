#include "calculatorview.h"
#include <QClipboard>
#include <QGuiApplication>

CalculatorView::CalculatorView(Backend &backend) : engine(backend), snapshot(engine.display(true)) {
    connect(&engine, &Backend::changed, this, [this] {
        snapshot = engine.display(true);
        emit displayChanged();
    });
}

bool CalculatorView::press(const QString &key) {
    const auto action = snapshot.value("commands").toMap().value(key, key).toString();
    const auto payload = action == "paste" ? QGuiApplication::clipboard()->text() : QString();
    const auto result = engine.press(key, payload);
    if (!result.copyText.isEmpty()) copyText(result.copyText);
    return result.stackAction;
}

QVariantMap CalculatorView::inspectLevel(int level) {
    auto fields = engine.inspectLevel(level);
    QList<QStringList> rows;
    const auto cells = fields.value("cells").toList();
    for (const auto &entry : cells) {
        const auto cell = entry.toMap();
        if (cell.value("column").toInt() == 1) rows.append(QStringList{});
        rows.last().append(cell.value("display").toString());
    }
    preview.resetGrid(std::move(rows));
    return fields;
}

void CalculatorView::copyText(const QString &text) {
    QGuiApplication::clipboard()->setText(text);
}

QString CalculatorView::enterComplex(const QString &real, const QString &imaginary) {
    // Each field is one component, so a comma is always a decimal separator.
    auto component = [](const QString &text) {
        return text.trimmed().replace(',', '.').replace(QChar(0x2212), '-');
    };
    engine.press("paste", "(" + component(real) + "," + component(imaginary) + ")");
    return engine.error();
}

QString CalculatorView::beginArray(const QString &mode) {
    destination = mode == "statistics" ? "replaceStatistics" : mode == "edit" ? "replaceArray" : "paste";
    vector = mode == "vector";
    QList<QStringList> rows;
    if (mode == "edit" || mode == "statistics") {
        if (!engine.readArray(rows, vector, mode == "statistics")) return {};
    }
    if (rows.isEmpty()) rows.append(QStringList{"0"});
    grid.resetGrid(std::move(rows));
    return vector ? "vector" : "matrix";
}

QString CalculatorView::submitArray() {
    engine.press(destination, grid.literal(vector));
    return engine.error();
}

void CalculatorView::selectColumn(bool independent, int column) {
    engine.press(independent ? "xcol" : "ycol", QString::number(column));
}

QVariant MatrixDraft::data(const QModelIndex &index, int role) const {
    if (role != Qt::DisplayRole || !index.isValid()) return {};
    return cell(index.row(), index.column());
}

QString MatrixDraft::cell(int row, int column) const {
    return cells.at(row).at(column);
}

void MatrixDraft::resetGrid(QList<QStringList> rows) {
    beginResetModel();
    cells = std::move(rows);
    endResetModel();
}

QString MatrixDraft::literal(bool vector) const {
    QStringList rows;
    for (const auto &row : cells) rows.append("[" + row.join(' ') + "]");
    return vector ? rows.first() : "[" + rows.join("") + "]";
}

static QString normalizedCell(QString text) {
    return text.trimmed().replace(',', '.').replace(QChar(0x2212), '-');
}

bool MatrixDraft::store(int row, int column, const QString &text) {
    const auto value = normalizedCell(text);
    if (!Backend::validCell(value)) return false;
    cells[row][column] = value;
    emit dataChanged(index(row, column), index(row, column));
    return true;
}

bool MatrixDraft::change(int row, int column, bool byRow, bool add) {
    const int size = byRow ? rowCount() : columnCount();
    const int width = byRow ? columnCount() : rowCount();
    if (add ? (size + 1) * width > Backend::arrayLimit : size == 1) return false;
    beginResetModel();
    if (byRow) {
        if (add) cells.insert(row + 1, QStringList(width, "0"));
        else cells.removeAt(row);
    } else {
        for (auto &line : cells) {
            if (add) line.insert(column + 1, "0");
            else line.removeAt(column);
        }
    }
    endResetModel();
    return true;
}

void MatrixDraft::copyGrid(bool csv) const {
    QStringList lines;
    for (const auto &row : cells) lines.append(row.join(csv ? ',' : '\t'));
    QGuiApplication::clipboard()->setText(lines.join('\n'));
}

QString MatrixDraft::paste(int row, int column, bool vector, bool csv) {
    const QChar delimiter = csv ? ',' : '\t';
    auto text = QGuiApplication::clipboard()->text().replace("\r\n", "\n").replace('\r', '\n');
    if (text.endsWith('\n')) text.chop(1);
    const auto lines = text.split('\n');
    const int height = qMax(rowCount(), row + int(lines.size()));
    const int fieldsPerRow = lines.first().count(delimiter) + 1;
    const int width = qMax(columnCount(), column + fieldsPerRow);
    if ((vector && height > 1) || height > Backend::arrayLimit / width) return tr("Invalid array dimensions");
    // Validate the entire spreadsheet block before publishing any changes.
    auto next = cells;
    while (next.size() < height) next.append(QStringList{});
    for (auto &line : next)
        while (line.size() < width) line.append("0");
    for (int i = 0; i < lines.size(); ++i) {
        const auto fields = lines[i].split(delimiter);
        if (fields.size() != fieldsPerRow) return tr("Invalid array dimensions");
        for (int j = 0; j < fields.size(); ++j) {
            auto field = fields[j].trimmed();
            if (csv && field.size() >= 2 && field.startsWith('"') && field.endsWith('"'))
                field = field.sliced(1, field.size() - 2);
            const auto value = normalizedCell(field);
            if (!Backend::validCell(value)) return tr("Invalid cell (%1, %2)").arg(row + i + 1).arg(column + j + 1);
            next[row + i][column + j] = value;
        }
    }
    resetGrid(std::move(next));
    return {};
}
