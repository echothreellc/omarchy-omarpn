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
enum class VectorStatus { Ready, NoSQLite, Missing, Unsafe, LoadFailed, TestFailed };
VectorStatus probeVector();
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
// Each catalog has a separate process-owned reservation. No SQLite connection
// survives a provider call. Opening before waiting records the build generation.
class Lease {
    Q_DISABLE_COPY_MOVE(Lease)
    int fd = -1;
    bool held = false;
    quint64 initial = 0;
    QByteArray name;
    bool openFile(const QByteArray &key);
    friend bool maintain(const QList<QByteArray> &, int, qint64, qint64, int *);
public:
    Lease() = default;
    ~Lease();
    bool open(const QByteArray &key);
    bool acquire(QDeadlineTimer deadline, std::function<void()> onWait = {});
    bool current(const QByteArray &key) const;
    bool refreshed() const;
    bool publish();
    void release();
};
bool save(const QByteArray &key, const QMap<QString, QByteArray> &hashes, const Index &index, Lease *lease = nullptr);
qint64 fileSize();
bool maintain(const QList<QByteArray> &active, int days, qint64 now, qint64 budget = 32LL * 1024 * 1024, int *removed = nullptr);
bool clear(const QByteArray &key);
}
