#pragma once
#include "llm.h"

namespace Terminal::Llm::Cache {
inline constexpr int schemaVersion = 1;
bool vectorAvailable();
QList<Candidate> rank(const Index &index, const QList<float> &query);
struct Snapshot {
    QMap<QString, QList<float>> rows;
    QString rebuilt;
    bool dirty = false;
};
QByteArray digest(const QString &text);
bool read(const QByteArray &key, const QMap<QString, QByteArray> &hashes, Snapshot &out);
bool save(const QByteArray &key, const QMap<QString, QByteArray> &hashes, const Index &index);
bool clear(const QByteArray &key);
}
