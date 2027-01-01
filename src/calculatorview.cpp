#include "calculatorview.h"
#include "arraytable.h"
#include <QClipboard>
#include <QGuiApplication>

#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
#include <QAccessibilityHints>
#include <QStyleHints>
#endif

CalculatorView::CalculatorView(Backend &backend) : engine(backend), snapshot(engine.display(true)) {
    connect(&engine, &Backend::changed, this, [this] {
        snapshot = engine.display(true);
        emit displayChanged();
    });
}

bool CalculatorView::motionEnabled() const {
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    if (QGuiApplication::styleHints()->accessibility()->motionPreference() == Qt::MotionPreference::ReducedMotion)
        return false;
#endif
    return !qEnvironmentVariableIsSet("OMARPN_NO_ANIMATIONS");
}

bool CalculatorView::press(const QString &key) {
    const auto action = snapshot.value("commands").toMap().value(key, key).toString();
    const auto result = action == "paste"
        ? engine.press("clipboardPaste", QGuiApplication::clipboard()->text())
        : engine.press(key);
    if (result.stackAction) {
        const bool hadHistory = hasHistory();
        engine.recordDesktopResult(action);
        if (!hadHistory && hasHistory()) emit historyAvailabilityChanged();
    }
    if (!result.copyText.isEmpty()) copyText(result.copyText);
    return result.stackAction;
}

QVariantList CalculatorView::variables() const {
    const auto names = engine.variables();
    QVariantList items;
    for (auto it = names.cbegin(); it != names.cend(); ++it)
        items.append(QVariantMap{{"number", it.key()}, {"expression", it.key()}, {"value", it.value()}});
    return items;
}

QVariantList CalculatorView::history() const {
    // Format only when opening the browser, never on ordinary keystrokes.
    const auto rows = engine.results();
    const auto full = engine.results(true);
    QVariantList items;
    for (qsizetype i = rows.size(); i-- > 0;) {
        const auto &row = rows.at(i);
        items.append(QVariantMap{{"number", QString::number(row.number)}, {"expression", row.expression},
                                 {"value", row.value}, {"full", full.at(i).value}});
    }
    return items;
}

bool CalculatorView::recallResult(const QString &number) {
    if (number.isEmpty()) return false;
    engine.press("result", number);
    return engine.error().isEmpty();
}

QVariantMap CalculatorView::inspectResult(const QString &number) {
    return prepareInspection(engine.inspectResult(number.toULongLong()));
}

QVariantMap CalculatorView::inspectLevel(int level) {
    return prepareInspection(engine.inspectLevel(level));
}

QVariantMap CalculatorView::prepareInspection(const QVariantMap &fields) {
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

bool MatrixDraft::store(int row, int column, const QString &text) {
    const auto value = ArrayTable::normalizedCell(text);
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
    for (const auto &row : cells) lines.append(ArrayTable::formatRow(row, csv));
    QGuiApplication::clipboard()->setText(lines.join('\n'));
}

QString MatrixDraft::paste(int row, int column, bool vector, bool csv) {
    QList<QStringList> next;
    const auto error = ArrayTable::paste(cells, next, row, column, vector, csv, QGuiApplication::clipboard()->text());
    if (!error.isEmpty()) return error;
    resetGrid(std::move(next));
    return {};
}
