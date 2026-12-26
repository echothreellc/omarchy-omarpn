#pragma once
#include "llm.h"

namespace Terminal::Llm::Cache {
inline constexpr int schemaVersion = 2;
// Preserve the original namespace spellings for version 1.
struct Formats {
    int examples = 1, functions = 1;
    QString tag(bool functionCatalog) const {
        return functionCatalog ? QString("functions%1").arg(functions) : QString("format%1").arg(examples);
    }
};
bool vectorAvailable();
QList<Candidate> rank(const Index &index, const QList<float> &query);
struct Snapshot {
    QMap<QString, QList<float>> rows;
    QString rebuilt;
    bool dirty = false;
    int stale = 0;
    QString reason;
};
QByteArray digest(const QString &text);
enum class Health { Healthy, Stale, Corrupt, Unavailable, Unsupported };
Health verify(const QByteArray &key, const QMap<QString, QByteArray> &hashes, Snapshot &out);
bool read(const QByteArray &key, const QMap<QString, QByteArray> &hashes, Snapshot &out);
bool save(const QByteArray &key, const QMap<QString, QByteArray> &hashes, const Index &index);
qint64 fileSize();
bool maintain(const QList<QByteArray> &active, int days, qint64 now);
bool clear(const QByteArray &key);
}
