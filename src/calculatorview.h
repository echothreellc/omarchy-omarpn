#pragma once
#include "backend.h"
#include "matrixmenu.h"
#include <QAbstractTableModel>

// A detached grid. Only CalculatorView commits a draft to the stack or ΣDAT.
class MatrixDraft : public QAbstractTableModel {
    Q_OBJECT
public:
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : cells.size(); }
    int columnCount(const QModelIndex &parent = {}) const override {
        return parent.isValid() || cells.isEmpty() ? 0 : cells.first().size();
    }
    QVariant data(const QModelIndex &index, int role) const override;
    void resetGrid(QList<QStringList> rows);
    QString literal(bool vector) const;
    Q_INVOKABLE QString cell(int row, int column) const;
    Q_INVOKABLE bool store(int row, int column, const QString &text);
    Q_INVOKABLE bool change(int row, int column, bool byRow, bool add);
    Q_INVOKABLE QString paste(int row, int column, bool vector, bool csv = false);
    Q_INVOKABLE void copyGrid(bool csv) const;
private:
    QList<QStringList> cells;
};

// The only calculator interface exposed to QML. Desktop services stay here.
class CalculatorView : public QObject {
    Q_OBJECT
    Q_PROPERTY(QAbstractItemModel *inspection READ inspection CONSTANT)
    Q_PROPERTY(MatrixDraft *draft READ draft CONSTANT)
    Q_PROPERTY(QStringList matrixKeys READ matrixKeys CONSTANT)
    Q_PROPERTY(bool hasHistory READ hasHistory NOTIFY historyAvailabilityChanged)
    Q_PROPERTY(QVariantMap display READ display NOTIFY displayChanged)
public:
    explicit CalculatorView(Backend &engine);
    Q_INVOKABLE bool motionEnabled() const;
    QStringList matrixKeys() const { return matrixMenuKeys; }
    MatrixDraft *draft() { return &grid; }
    Q_INVOKABLE QString beginArray(const QString &mode);
    Q_INVOKABLE QString submitArray();
    Q_INVOKABLE void selectColumn(bool independent, int column);
    QVariantMap display() const { return snapshot; }
    QAbstractItemModel *inspection() { return &preview; }
    Q_INVOKABLE bool duplicateLevel(int level) { return engine.changeLevel(Backend::StackAction::Pick, level); }
    Q_INVOKABLE bool moveLevel(int level) { return engine.changeLevel(Backend::StackAction::Roll, level); }
    Q_INVOKABLE bool deleteLevel(int level) { return engine.changeLevel(Backend::StackAction::Delete, level); }
    bool hasHistory() const { return engine.hasResults(); }
    Q_INVOKABLE QVariantMap inspectVariable(const QString &name) {
        return prepareInspection(engine.inspectVariable(name));
    }
    Q_INVOKABLE QString storeVariable(const QString &name) {
        engine.press("sto", name);
        return engine.error();
    }
    Q_INVOKABLE bool recallVariable(const QString &name) {
        engine.press("rcl", name);
        return engine.error().isEmpty();
    }
    Q_INVOKABLE void clearVariables() {
        engine.editDefinition({Backend::DefinitionEdit::ClearVariables, {}, {}, {}, {}});
    }
    Q_INVOKABLE bool deleteVariable(const QString &name) {
        engine.press("purg", name);
        return engine.error().isEmpty();
    }
    Q_INVOKABLE QVariantList variables() const;
    Q_INVOKABLE QVariantList history() const;
    Q_INVOKABLE bool deleteResult(const QString &number) {
        if (!engine.deleteResult(number.toULongLong())) return false;
        if (!hasHistory()) emit historyAvailabilityChanged();
        return true;
    }
    Q_INVOKABLE void clearHistory() { engine.clearResults(); emit historyAvailabilityChanged(); }
    Q_INVOKABLE bool recallResult(const QString &number);
    Q_INVOKABLE QVariantMap inspectResult(const QString &number);
    Q_INVOKABLE QVariantMap inspectLevel(int level);
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE QString enterComplex(const QString &real, const QString &imaginary);
    Q_INVOKABLE bool press(const QString &key);
signals:
    void displayChanged();
    void historyAvailabilityChanged();
private:
    QVariantMap prepareInspection(const QVariantMap &fields);
    MatrixDraft grid, preview;
    bool vector = false;
    QString destination;
    Backend &engine;
    QVariantMap snapshot;
};
