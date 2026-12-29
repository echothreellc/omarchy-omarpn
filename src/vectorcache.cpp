#include "vectorcache.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QtEndian>
#include <cmath>
#include <algorithm>
#ifdef OMARPN_SQLITE
#include <sqlite3.h>
#ifdef SQLITE_VEC_STATIC
#include <sqlite-vec.h>
#endif
#include <fcntl.h>
#include <sys/file.h>
#include <QThread>
#include <QRegularExpression>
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
QString cacheRoot() {
    const auto root = qEnvironmentVariable("XDG_CACHE_HOME");
    return QDir::isAbsolutePath(root) ? root : QDir::homePath() + "/.cache";
}
QByteArray lockPath(const QByteArray &key) {
    return QFile::encodeName(cacheRoot() + "/omarpn/build-" + QString::fromLatin1(key.toHex()) + ".lock");
}
struct Database {
    sqlite3 *db = nullptr;
    ~Database() { if (db) sqlite3_close(db); }
    bool exec(const char *sql) { return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK; }
    bool open(bool inspect = false) {
        const auto root = cacheRoot();
        if (!inspect && !QDir().mkpath(root)) return false;
        const auto dir = QFile::encodeName(root + "/omarpn");
        if (!inspect && ::mkdir(dir, 0700) && errno != EEXIST) return false;
        struct stat st{};
        if (::lstat(dir, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077)) return false;
        const auto path = dir + "/catalog.sqlite";
        // Closing a separate descriptor can release this process's SQLite locks.
        if (::lstat(path, &st)) {
            if (inspect || errno != ENOENT) return false;
            const int fd = ::open(path, O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
            if (fd >= 0) ::close(fd);
            else if (errno != EEXIST) return false;
            if (::lstat(path, &st)) return false;
        }
        const bool ok = S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
            st.st_nlink == 1 && !(st.st_mode & 077) && st.st_size <= maxSize;
        if (!ok || sqlite3_open_v2(path, &db, (inspect ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE) | SQLITE_OPEN_NOFOLLOW, nullptr) != SQLITE_OK)
            return false;
        sqlite3_busy_timeout(db, 75);
        sqlite3_db_config(db, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
        sqlite3_db_config(db, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
        sqlite3_limit(db, SQLITE_LIMIT_LENGTH, 65536);
        if (inspect) return true;
        return initialize() || recover(sqlite3_errcode(db));
    }
    bool recover(int error) {
        // SQLite coordinates the reset with other connections. Never unlink a
        // busy database or interpret permissions and I/O failures as corruption.
        if (error != SQLITE_CORRUPT && error != SQLITE_NOTADB) return false;
        if (sqlite3_db_config(db, SQLITE_DBCONFIG_RESET_DATABASE, 1, nullptr) != SQLITE_OK) return false;
        const bool reset = exec("VACUUM");
        return sqlite3_db_config(db, SQLITE_DBCONFIG_RESET_DATABASE, 0, nullptr) == SQLITE_OK &&
               reset && initialize();
    }
    qint64 scalar(const char *sql) {
        sqlite3_stmt *s = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &s, nullptr) != SQLITE_OK) return -1;
        const qint64 result = sqlite3_step(s) == SQLITE_ROW ? sqlite3_column_int64(s, 0) : -1;
        sqlite3_finalize(s);
        return result;
    }
    qint64 compatibility() {
        return scalar("SELECT group_concat(name||':'||upper(type)||':'||pk, ',') = "
                      "'ns:BLOB:1,id:TEXT:2,hash:BLOB:0,dim:INTEGER:0,data:BLOB:0,built:INTEGER:0' "
                      "FROM pragma_table_info('vectors_v1')");
    }
    bool initialize() {
        if (!exec("PRAGMA max_page_count=16384; PRAGMA temp_store=MEMORY")) return false;
        const auto version = scalar("PRAGMA user_version");
        if (version == schemaVersion) return compatibility() == 1;
        if (version < 0 || version > schemaVersion || !exec("BEGIN IMMEDIATE")) return false;
        // Recheck after taking the writer lock. Closing rolls back any failed migration.
        const auto locked = scalar("PRAGMA user_version");
        if (locked == schemaVersion) return compatibility() == 1 && exec("COMMIT");
        if (locked < 0 || locked > schemaVersion) return false;
        const auto match = compatibility();
        if (match < 0) return false;
        if (!match && !exec("DROP TABLE IF EXISTS vectors_v1;"
                    "CREATE TABLE vectors_v1("
                    "ns BLOB, id TEXT, hash BLOB, dim INTEGER CHECK(dim BETWEEN 1 AND 8192), "
                    "data BLOB CHECK(length(data)=4*dim), built INTEGER, PRIMARY KEY(ns,id)) WITHOUT ROWID;"))
            return false;
        return exec("CREATE TABLE IF NOT EXISTS cache_usage(ns BLOB PRIMARY KEY, used INTEGER NOT NULL) WITHOUT ROWID;"
                    "INSERT OR IGNORE INTO cache_usage SELECT ns,max(built) FROM vectors_v1 GROUP BY ns;"
                    "PRAGMA user_version=2; COMMIT");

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

// Keep extension code separate from the on-disk cache and its schema.
VectorStatus loadVector(Database &db) {
    Database candidate;
#ifdef SQLITE_VEC_STATIC
    if (sqlite3_open(":memory:", &candidate.db) != SQLITE_OK) return VectorStatus::LoadFailed;
    char *error = nullptr;
    const int rc = sqlite3_vec_init(candidate.db, &error, nullptr);
    sqlite3_free(error);
    if (rc != SQLITE_OK) return VectorStatus::LoadFailed;
#else
    constexpr auto extension = "/usr/lib/vec0.so";
    struct stat library{}, directory{};
    if (::lstat("/usr/lib", &directory) || !S_ISDIR(directory.st_mode)) return VectorStatus::Unsafe;
    if (::lstat(extension, &library))
        return errno == ENOENT ? VectorStatus::Missing : VectorStatus::Unsafe;
    if (!S_ISREG(library.st_mode) || library.st_uid != directory.st_uid ||
        ((library.st_mode | directory.st_mode) & 0022) ||
        (geteuid() != 0 && (::access(extension, W_OK) == 0 || ::access("/usr/lib", W_OK) == 0)))
        return VectorStatus::Unsafe;
    if (sqlite3_open(":memory:", &candidate.db) != SQLITE_OK ||
        sqlite3_db_config(candidate.db, SQLITE_DBCONFIG_ENABLE_LOAD_EXTENSION, 1, nullptr) != SQLITE_OK)
        return VectorStatus::LoadFailed;
    const int rc = sqlite3_load_extension(candidate.db, extension, "sqlite3_vec_init", nullptr);
    if (sqlite3_db_config(candidate.db, SQLITE_DBCONFIG_ENABLE_LOAD_EXTENSION, 0, nullptr) != SQLITE_OK ||
        rc != SQLITE_OK) return VectorStatus::LoadFailed;
#endif
    Statement test;
    if (!test.prepare(candidate, "SELECT vec_distance_cosine('[1,0]', '[1,0]')") ||
        sqlite3_step(test.s) != SQLITE_ROW || sqlite3_column_type(test.s, 0) != SQLITE_FLOAT ||
        sqlite3_column_double(test.s, 0) != 0.0) return VectorStatus::TestFailed;
    std::swap(db.db, candidate.db);
    return VectorStatus::Ready;
}

Database &vectorDatabase() {
    static thread_local Database db;
    if (!db.db) loadVector(db);
    return db;
}

bool erase(Database &db, const QByteArray &key) {
    if (key.isEmpty()) return db.exec("DELETE FROM vectors_v1; DELETE FROM cache_usage");
    Statement usage;
    if (!usage.prepare(db, "DELETE FROM cache_usage WHERE ns=?") || !usage.blob(1,key) ||
        sqlite3_step(usage.s) != SQLITE_DONE) return false;
    Statement q;
    return q.prepare(db, "DELETE FROM vectors_v1 WHERE ns=?") && q.blob(1, key) &&
           sqlite3_step(q.s) == SQLITE_DONE;
}
}

Lease::~Lease() { release(); }
void Lease::release() {
    if (fd >= 0) ::close(fd);
    fd = -1;
    held = false;
}
bool Lease::open(const QByteArray &key) {
    if (fd >= 0 || key.size() != 32) return false;
    Database db;
    if (!db.open()) return false;
    return openFile(key);
}
bool Lease::openFile(const QByteArray &key) {
    if (key.size() != 32) return false;
    name = key;
    fd = ::open(lockPath(key), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
    struct stat st{};
    if (fd < 0 || fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_nlink != 1 ||
        st.st_uid != geteuid() || (st.st_mode & 077)) return false;
    initial = 0;
    return pread(fd,&initial,sizeof initial,0) >= 0;
}
bool Lease::acquire(QDeadlineTimer deadline, std::function<void()> onWait) {
    if (fd < 0) return false;
    while (flock(fd, LOCK_EX | LOCK_NB)) {
        if (errno != EWOULDBLOCK || deadline.hasExpired()) return false;
        if (onWait) {
            onWait();
            onWait = {};
        }
        QThread::msleep(15);
    }
    held = true;
    return current(name);
}
bool Lease::current(const QByteArray &key) const {
    struct stat st{};
    return held && name == key && fd >= 0 && !fstat(fd,&st) && st.st_nlink == 1;
}
bool Lease::refreshed() const {
    quint64 value = 0;
    return pread(fd,&value,sizeof value,0) == sizeof value && value != initial;
}
bool Lease::publish() {
    quint64 value = 0;
    if (pread(fd,&value,sizeof value,0) < 0) return false;
    ++value;
    return pwrite(fd,&value,sizeof value,0) == sizeof value;
}

qint64 fileSize() {
    const QFileInfo file(cacheRoot() + "/omarpn/catalog.sqlite");
    return file.isFile() && !file.isSymLink() ? file.size() : -1;
}

// A worker may need to load the library even if this thread has a cached connection.
VectorStatus probeVector() {
    Database db;
    return loadVector(db);
}
bool vectorAvailable() { return vectorDatabase().db != nullptr; }

QList<Candidate> rank(const Index &index, const QList<float> &query) {
    if (query.isEmpty() || query.size() != index.dimension || query.size() > 8192 ||
        index.values.size() != index.ids.size() * query.size() || !vectorAvailable()) return {};
    Statement q;
    const int bytes = query.size() * sizeof(float);
    if (!q.prepare(vectorDatabase(), "SELECT vec_distance_cosine(?1, ?2)") ||
        sqlite3_bind_blob(q.s, 1, query.constData(), bytes, SQLITE_STATIC) != SQLITE_OK) return {};
    QList<Candidate> result;
    const float *row = index.values.constData();
    for (const auto &id : index.ids) {
        if (sqlite3_reset(q.s) != SQLITE_OK ||
            sqlite3_bind_blob(q.s, 2, row, bytes, SQLITE_STATIC) != SQLITE_OK ||
            sqlite3_step(q.s) != SQLITE_ROW || sqlite3_column_type(q.s, 0) != SQLITE_FLOAT) return {};
        const double score = 1.0 - sqlite3_column_double(q.s, 0);
        if (!std::isfinite(score)) return {};
        result.append({id, score});
        row += index.dimension;
    }
    // Break ties before truncation, including ties across the selection boundary.
    std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
        return a.score == b.score ? a.id < b.id : a.score > b.score;
    });
    return result;
}

static bool loadRows(Database &db, const QByteArray &key, const QMap<QString, QByteArray> &hashes, Snapshot &out) {
    Statement q;
    if (!q.prepare(db, "SELECT id,hash,dim,data,built FROM vectors_v1 WHERE ns=? LIMIT 1025")
        || !q.blob(1, key)) return false;
    Snapshot snapshot;
    QMap<int,int> dimensions;
    int rc, rows = 0;
    while ((rc = sqlite3_step(q.s)) == SQLITE_ROW) {
        if (++rows > 1024) {
            out = {};
            out.dirty = true;
            ++out.stale;
            out.reason = "row limit";
            return true;
        }
        const auto id = QString::fromUtf8(q.bytes(0));
        if (!hashes.contains(id) || hashes.value(id) != q.bytes(1)) {
            snapshot.dirty = true;
            ++snapshot.stale;
            snapshot.reason = "document changed";
            continue;
        }
        const auto n = sqlite3_column_int64(q.s, 2);
        const auto bytes = q.bytes(3);
        if (sqlite3_column_type(q.s,2) != SQLITE_INTEGER || sqlite3_column_type(q.s,3) != SQLITE_BLOB ||
            n < 1 || n > 8192 || bytes.size() != n * 4) {
            snapshot.dirty = true;
            ++snapshot.stale;
            snapshot.reason = "invalid dimensions";
            continue;
        }
        QList<float> row(n);
        double norm = 0;
        for (int i = 0; i < n; ++i) {
            auto bits = qFromLittleEndian<quint32>(bytes.constData() + 4 * i);
            memcpy(&row[i], &bits, 4);
            norm += double(row[i]) * row[i];
        }
        if (!std::isfinite(norm) || std::abs(norm - 1.) > .0001) {
            snapshot.dirty = true;
            ++snapshot.stale;
            snapshot.reason = "invalid norm";
            continue;
        }
        if (snapshot.rows.contains(id)) {
            out = {};
            out.dirty = true;
            ++out.stale;
            out.reason = "inconsistent dimensions";
            return true;
        }
        ++dimensions[int(n)];
        snapshot.rows.insert(id, row);
        snapshot.rebuilt = QDateTime::fromSecsSinceEpoch(sqlite3_column_int64(q.s, 4)).toUTC().toString(Qt::ISODate);
    }
    if (rc != SQLITE_DONE) return false;
    if (dimensions.size() > 1) {
        // Keep the majority dimension. With no majority, rebuild rather than guess.
        const int total = snapshot.rows.size();
        snapshot.stale += snapshot.rows.removeIf([&](auto it) {
            return dimensions.value(it.value().size()) * 2 <= total;
        });
        snapshot.dirty = true;
        snapshot.reason = "inconsistent dimensions";
    }
    out = std::move(snapshot);
    return true;
}

Health verify(const QByteArray &key, const QMap<QString, QByteArray> &hashes, Snapshot &out) {
    out = {};
    Database db;
    if (!db.open(true)) return Health::Unavailable;
    auto failed = [&] {
        const int code = sqlite3_errcode(db.db);
        return code == SQLITE_CORRUPT || code == SQLITE_NOTADB ? Health::Corrupt : Health::Unavailable;
    };
    if (!db.exec("BEGIN")) return failed();
    const auto version = db.scalar("PRAGMA user_version");
    if (version == -1) return failed();
    if (version < 0 || version > schemaVersion) return Health::Unsupported;
    if (db.compatibility() != 1) return Health::Corrupt;
    Statement check;
    if (!check.prepare(db, "PRAGMA integrity_check")) return failed();
    int rc;
    while ((rc = sqlite3_step(check.s)) == SQLITE_ROW) {
        const auto issue = check.bytes(0);
        // The per-row checks below identify malformed vectors for selective repair.
        if (issue != "ok" && issue != "CHECK constraint failed in vectors_v1") return Health::Corrupt;
    }
    if (rc != SQLITE_DONE || !loadRows(db,key,hashes,out)) return failed();
    return out.dirty || out.rows.size() != hashes.size() ? Health::Stale : Health::Healthy;
}

bool read(const QByteArray &key, const QMap<QString, QByteArray> &hashes, Snapshot &out) {
    Database db;
    if (!db.open()) return false;
    if (loadRows(db, key, hashes, out)) return true;
    if (!db.recover(sqlite3_errcode(db.db))) return false;
    out = {};
    return true;
}

bool save(const QByteArray &key, const QMap<QString, QByteArray> &hashes, const Index &index, Lease *lease) {
    Lease local;
    if (!lease) {
        if (!local.open(key) || !local.acquire(QDeadlineTimer(0))) return false;
        lease = &local;
    }
    Database db;
    Statement insert;
    if (key.isEmpty() || index.dimension <= 0 || index.dimension > 8192 ||
        index.values.size() != index.ids.size() * index.dimension ||
        !db.open() || !db.exec("BEGIN IMMEDIATE") || !lease->current(key) || !erase(db, key) ||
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
    Statement usage;
    return usage.prepare(db, "INSERT INTO cache_usage(ns,used) VALUES(?,?)") && usage.blob(1,key) &&
        sqlite3_bind_int64(usage.s,2,now) == SQLITE_OK && sqlite3_step(usage.s) == SQLITE_DONE && db.exec("COMMIT") && lease->publish();
}

bool maintain(const QList<QByteArray> &active, int days, qint64 now, qint64 budget, int *removed) {
    int count = 0;
    Database db;
    if (!db.open() || !db.exec("BEGIN IMMEDIATE")) return false;
    Statement touch;
    if (!touch.prepare(db, "UPDATE cache_usage SET used=? WHERE ns=?")) return false;
    for (const auto &key : active) {
        sqlite3_reset(touch.s);
        if (sqlite3_bind_int64(touch.s,1,now) != SQLITE_OK || !touch.blob(2,key) ||
            sqlite3_step(touch.s) != SQLITE_DONE) return false;
    }
    const auto pageSize = db.scalar("PRAGMA page_size");
    const auto pages = db.scalar("PRAGMA page_count");
    if (pageSize <= 0 || pages <= 0 || budget <= 0) return false;
    const auto cutoff = now - days * 86400LL;
    // Bound work per use. Freed pages count towards the budget until VACUUM
    // succeeds, but must not cause additional namespaces to be evicted.
    QList<QPair<QByteArray,qint64>> candidates;
    {
        Statement old;
        if (!old.prepare(db, "SELECT ns,used FROM cache_usage ORDER BY used,ns LIMIT 128")) return false;
        int rc;
        while ((rc = sqlite3_step(old.s)) == SQLITE_ROW)
            candidates.append({old.bytes(0),sqlite3_column_int64(old.s,1)});
        if (rc != SQLITE_DONE) return false;
    }
    for (const auto &[key,used] : std::as_const(candidates)) {
        if (active.contains(key)) continue;
        const auto free = db.scalar("PRAGMA freelist_count");
        if (free < 0) return false;
        if ((!days || used >= cutoff) && (pages-free)*pageSize <= budget) break;
        // Never wait on another client while holding the SQLite writer lock.
        Lease idle;
        if (!idle.openFile(key) || !idle.acquire(QDeadlineTimer(0))) continue;
        if (!erase(db,key)) return false;
        ++count;
        ::unlink(lockPath(key));
    }
    if (!db.exec("COMMIT")) return false;
    if (removed) *removed = count;
    // A reader may prevent compaction. Keep the committed eviction and
    // retry reclamation on a later use, without evicting the active index.
    if ((removed || pages*pageSize > budget) && db.scalar("PRAGMA freelist_count") > 0)
        db.exec("VACUUM");
    return true;
}

bool clear(const QByteArray &key) {
    Database db;
    if (!db.open() || !db.exec("BEGIN IMMEDIATE") || !erase(db,key)) return false;
    // Unlink only reservations. A writer checks its open descriptor after
    // taking the SQLite write lock, so a pre-clear response cannot repopulate it.
    if (key.isEmpty()) {
        const QDir dir(cacheRoot() + "/omarpn");
        for (const auto &file : dir.entryList({"build-*.lock"}, QDir::Files | QDir::NoSymLinks)) {
            if (!QRegularExpression("^build-[0-9a-f]{64}\\.lock$").match(file).hasMatch()) continue;
            if (::unlink(QFile::encodeName(dir.filePath(file))) && errno != ENOENT) return false;
        }
    } else if (::unlink(lockPath(key)) && errno != ENOENT) return false;
    return db.exec("COMMIT");
}
#else
qint64 fileSize() { return -1; }
VectorStatus probeVector() { return VectorStatus::NoSQLite; }
bool vectorAvailable() { return false; }
QList<Candidate> rank(const Index &, const QList<float> &) { return {}; }
Health verify(const QByteArray &, const QMap<QString,QByteArray> &, Snapshot &) { return Health::Unavailable; }
bool read(const QByteArray &, const QMap<QString, QByteArray> &, Snapshot &) { return false; }
bool save(const QByteArray &, const QMap<QString, QByteArray> &, const Index &, Lease *) { return false; }
Lease::~Lease() = default;
bool Lease::open(const QByteArray &) { return false; }
bool Lease::acquire(QDeadlineTimer, std::function<void()>) { return false; }
bool Lease::current(const QByteArray &) const { return false; }
bool Lease::refreshed() const { return false; }
bool Lease::publish() { return false; }
void Lease::release() {}
bool maintain(const QList<QByteArray> &, int, qint64, qint64, int *) { return false; }
bool clear(const QByteArray &) { return false; }
#endif
}
