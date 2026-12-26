// Maintainer experiment only. Do not link or load extensions in calculator clients.
#include "vectorcache.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <sqlite3.h>
#include <algorithm>
#include <cmath>
#include <random>
#include <sys/resource.h>

using namespace Terminal::Llm;
constexpr int dimensions = 768;
using Vector = QList<float>;
static void check(bool condition) {
    if (!condition) qFatal("Vector benchmark failed");
}

struct Vec {
    sqlite3 *db = nullptr;
    sqlite3_stmt *lookup = nullptr;
    ~Vec() { close(); }
    void close() {
        sqlite3_finalize(lookup);
        lookup = nullptr;
        if (db) sqlite3_close(db);
        db = nullptr;
    }
    void open(const QString &path) {
        check(sqlite3_open(path.toUtf8(), &db) == SQLITE_OK);
        check(sqlite3_db_config(db, SQLITE_DBCONFIG_ENABLE_LOAD_EXTENSION, 1, nullptr) == SQLITE_OK);
        const int rc = sqlite3_load_extension(db, "/usr/lib/vec0.so", "sqlite3_vec_init", nullptr);
        sqlite3_db_config(db, SQLITE_DBCONFIG_ENABLE_LOAD_EXTENSION, 0, nullptr);
        check(rc == SQLITE_OK);
    }
    void build(const Index &index) {
        check(sqlite3_exec(db, "CREATE VIRTUAL TABLE examples USING vec0(v float[768] distance_metric=cosine);"
                              "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK);
        sqlite3_stmt *insert = nullptr;
        check(sqlite3_prepare_v2(db, "INSERT INTO examples(rowid,v) VALUES(?,?)", -1, &insert, nullptr) == SQLITE_OK);
        for (int i = 0; i < index.ids.size(); ++i) {
            sqlite3_reset(insert);
            sqlite3_bind_int(insert, 1, i + 1);
            sqlite3_bind_blob(insert, 2, index.values.constData() + i * dimensions, dimensions * 4, SQLITE_STATIC);
            check(sqlite3_step(insert) == SQLITE_DONE);
        }
        sqlite3_finalize(insert);
        check(sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    QStringList top(const Index &index, const Vector &query) {
        if (!lookup) check(sqlite3_prepare_v2(db, "SELECT rowid FROM examples WHERE v MATCH ? AND k=4 ORDER BY distance",
                                              -1, &lookup, nullptr) == SQLITE_OK);
        sqlite3_reset(lookup);
        sqlite3_bind_blob(lookup, 1, query.constData(), dimensions * 4, SQLITE_TRANSIENT);
        QStringList ids;
        int rc;
        while ((rc = sqlite3_step(lookup)) == SQLITE_ROW) ids << index.ids.at(sqlite3_column_int(lookup, 0) - 1);
        check(rc == SQLITE_DONE && ids.size() == 4);
        return ids;
    }
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (!QFileInfo::exists("/usr/lib/vec0.so")) { qWarning("Missing packaged sqlite-vec"); return 77; }
    QTemporaryDir temp(QDir::currentPath() + "/vecbench-XXXXXX");
    check(temp.isValid());
    qputenv("XDG_CACHE_HOME", temp.path().toUtf8());
    QTextStream out(stdout);
    out << "entries cache_build_us cache_read_us vec_build_us vec_open_us cpp_us cached_cpp_us vec_us "
           "exact/100 cache_bytes vec_bytes peak_kib\n";
    for (int count : {75, 500, 1000}) {
        std::mt19937 rng(42);
        std::normal_distribution<float> dist;
        auto unit = [&] {
            Vector v(dimensions);
            double norm = 0;
            for (auto &x : v) { x = dist(rng); norm += x*x; }
            for (auto &x : v) x /= std::sqrt(norm);
            return v;
        };
        Index index;
        index.dimension = dimensions;
        QMap<QString, QByteArray> hashes;
        auto tie = unit();
        for (int i = 0; i < count; ++i) {
            const auto id = QString::number(i).rightJustified(5, '0');
            index.ids << id;
            hashes[id] = Cache::digest(id);
            index.values.append(i < 6 ? tie : unit());
        }
        const auto path = temp.filePath(QString::number(count) + ".sqlite");
        Vec vec;
        QElapsedTimer timer;
        auto micros = [&] { return timer.nsecsElapsed() / 1000; };
        timer.start();
        vec.open(path);
        vec.build(index);
        vec.close();
        const auto vecBuild = micros();
        timer.restart();
        vec.open(path);
        vec.top(index, tie);
        const auto vecOpen = micros();
        Index cached;
        const auto key = Cache::digest("bench");
        timer.restart();
        check(Cache::save(key, hashes, index));
        const auto cacheBuild = micros();
        timer.restart();
        Cache::Snapshot snapshot;
        check(Cache::read(key, hashes, snapshot));
        cached.dimension = dimensions;
        cached.ids = index.ids;
        for (const auto &id : std::as_const(index.ids)) cached.values.append(snapshot.rows.value(id));
        const auto cacheRead = micros();
        qint64 cpp = 0, disk = 0, sql = 0;
        int exact = 0;
        for (int i = 0; i < 100; ++i) {
            auto query = i == 0 ? tie : unit();
            auto scan = [&](const Index &data) {
                QStringList ids;
                for (const auto &c : rank(data, query).mid(0, 4)) ids << c.id;
                return ids;
            };
            timer.restart();
            const auto a = scan(index);
            cpp += micros();
            timer.restart();
            const auto b = scan(cached);
            disk += micros();
            timer.restart();
            const auto c = vec.top(index, query);
            sql += micros();
            check(a == b);
            exact += a == c;
            if (!i) out << "tie: " << a.join(',') << " vs " << c.join(',') << '\n';
        }
        struct rusage usage{};
        getrusage(RUSAGE_SELF, &usage);
        out << count << ' ' << cacheBuild << ' ' << cacheRead << ' ' << vecBuild << ' ' << vecOpen
            << ' ' << cpp/100. << ' ' << disk/100. << ' ' << sql/100. << ' ' << exact
            << ' ' << QFileInfo(temp.filePath("omarpn/catalog.sqlite")).size()
            << ' ' << QFileInfo(path).size() << ' ' << usage.ru_maxrss << Qt::endl;
        check(Cache::clear({}));
    }
}
