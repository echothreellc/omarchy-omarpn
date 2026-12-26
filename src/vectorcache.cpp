#include "vectorcache.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QtEndian>
#include <cmath>
#ifdef OMARPN_SQLITE
#include <sqlite3.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace Terminal::Llm::Cache {
QByteArray digest(const QString &text) {
    return QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256);
}

#ifdef OMARPN_SQLITE
namespace {
constexpr int maxSize = 64 * 1024 * 1024;
struct Database {
    sqlite3 *db = nullptr;
    ~Database() { if (db) sqlite3_close(db); }
    bool exec(const char *sql) { return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK; }
    bool open() {
        auto root = qEnvironmentVariable("XDG_CACHE_HOME");
        if (!QDir::isAbsolutePath(root)) root = QDir::homePath() + "/.cache";
        if (!QDir().mkpath(root)) return false;
        const auto dir = QFile::encodeName(root + "/omarpn");
        if (::mkdir(dir, 0700) && errno != EEXIST) return false;
        struct stat st{};
        if (::lstat(dir, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077)) return false;
        const auto path = dir + "/catalog.sqlite";
        const int fd = ::open(path, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
        if (fd < 0) return false;
        const bool ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
            st.st_nlink == 1 && !(st.st_mode & 077) && st.st_size <= maxSize;
        ::close(fd);
        if (!ok || sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOFOLLOW, nullptr) != SQLITE_OK)
            return false;
        sqlite3_busy_timeout(db, 75);
        sqlite3_db_config(db, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
        sqlite3_db_config(db, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
        sqlite3_limit(db, SQLITE_LIMIT_LENGTH, 65536);
        return exec("PRAGMA max_page_count=16384; PRAGMA temp_store=MEMORY;"
                    "CREATE TABLE IF NOT EXISTS vectors_v1("
                    "ns BLOB, id TEXT, hash BLOB, dim INTEGER CHECK(dim BETWEEN 1 AND 8192), "
                    "data BLOB CHECK(length(data)=4*dim), built INTEGER, PRIMARY KEY(ns,id)) WITHOUT ROWID;");
    }
};
struct Statement {
    sqlite3_stmt *s = nullptr;
    ~Statement() { sqlite3_finalize(s); }
    bool prepare(Database &db, const char *sql) {
        return sqlite3_prepare_v2(db.db, sql, -1, &s, nullptr) == SQLITE_OK;
    }
    bool blob(int pos, const QByteArray &bytes) {
        return sqlite3_bind_blob(s, pos, bytes.constData(), bytes.size(), SQLITE_TRANSIENT) == SQLITE_OK;
    }
    QByteArray bytes(int pos) {
        auto ptr = static_cast<const char *>(sqlite3_column_blob(s, pos));
        return QByteArray(ptr, sqlite3_column_bytes(s, pos));
    }
};

bool erase(Database &db, const QByteArray &key) {
    if (key.isEmpty()) return db.exec("DELETE FROM vectors_v1");
    Statement q;
    return q.prepare(db, "DELETE FROM vectors_v1 WHERE ns=?") && q.blob(1, key) &&
           sqlite3_step(q.s) == SQLITE_DONE;
}
}

bool read(const QByteArray &key, const QMap<QString, QByteArray> &hashes, Snapshot &out) {
    Database db;
    Statement q;
    if (!db.open() || !q.prepare(db, "SELECT id,hash,dim,data,built FROM vectors_v1 WHERE ns=? LIMIT 1025")
        || !q.blob(1, key)) return false;
    Snapshot snapshot;
    int dimension = 0;
    int rc, rows = 0;
    while ((rc = sqlite3_step(q.s)) == SQLITE_ROW) {
        if (++rows > 1024) return false;
        const auto id = QString::fromUtf8(q.bytes(0));
        if (!hashes.contains(id) || hashes.value(id) != q.bytes(1)) {
            snapshot.dirty = true;
            continue;
        }
        const int n = sqlite3_column_int(q.s, 2);
        const auto bytes = q.bytes(3);
        if (n < 1 || n > 8192 || bytes.size() != n * 4 || (dimension && n != dimension)) return false;
        dimension = n;
        QList<float> row(n);
        double norm = 0;
        for (int i = 0; i < n; ++i) {
            auto bits = qFromLittleEndian<quint32>(bytes.constData() + 4 * i);
            memcpy(&row[i], &bits, 4);
            norm += double(row[i]) * row[i];
        }
        if (!std::isfinite(norm) || std::abs(norm - 1.) > .0001 || snapshot.rows.contains(id)) return false;
        snapshot.rows.insert(id, row);
        snapshot.rebuilt = QDateTime::fromSecsSinceEpoch(sqlite3_column_int64(q.s, 4), Qt::UTC).toString(Qt::ISODate);
    }
    if (rc != SQLITE_DONE) return false;
    out = std::move(snapshot);
    return true;
}

bool save(const QByteArray &key, const QMap<QString, QByteArray> &hashes, const Index &index) {
    Database db;
    Statement insert;
    if (key.isEmpty() || index.dimension <= 0 || index.dimension > 8192 ||
        index.values.size() != index.ids.size() * index.dimension ||
        !db.open() || !db.exec("BEGIN IMMEDIATE") || !erase(db, key) ||
        !insert.prepare(db, "INSERT INTO vectors_v1 VALUES(?,?,?,?,?,?)")) return false;
    const auto now = QDateTime::currentSecsSinceEpoch();
    QByteArray bytes(index.dimension * 4, Qt::Uninitialized);
    for (int i = 0; i < index.ids.size(); ++i) {
        const auto &id = index.ids.at(i);
        for (int j = 0; j < index.dimension; ++j) {
            quint32 bits;
            memcpy(&bits, &index.values.at(i * index.dimension + j), 4);
            qToLittleEndian(bits, bytes.data() + j * 4);
        }
        sqlite3_reset(insert.s);
        if (!insert.blob(1, key) || sqlite3_bind_text(insert.s, 2, id.toUtf8(), -1, SQLITE_TRANSIENT) != SQLITE_OK ||
            !insert.blob(3, hashes.value(id)) || sqlite3_bind_int(insert.s, 4, index.dimension) != SQLITE_OK ||
            !insert.blob(5, bytes) || sqlite3_bind_int64(insert.s, 6, now) != SQLITE_OK ||
            sqlite3_step(insert.s) != SQLITE_DONE) return false;
    }
    return db.exec("COMMIT");
}

bool clear(const QByteArray &key) {
    Database db;
    return db.open() && erase(db, key);
}
#else
bool read(const QByteArray &, const QMap<QString, QByteArray> &, Snapshot &) { return false; }
bool save(const QByteArray &, const QMap<QString, QByteArray> &, const Index &) { return false; }
bool clear(const QByteArray &) { return false; }
#endif
}
