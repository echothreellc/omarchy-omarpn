#include "vectorcache.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <sqlite3.h>
#include <sys/stat.h>
using namespace Terminal::Llm;
#define CHECK(x) do { if (!(x)) qFatal("line %d: %s", __LINE__, #x); } while (false)

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir root;
    CHECK(root.isValid());
    qputenv("XDG_CACHE_HOME", root.path().toUtf8());
    const auto path = root.filePath("omarpn/catalog.sqlite").toUtf8();
    Index index;
    index.ids = {"example.one", "example.two"};
    index.values = {1, 0, 0, 1};
    index.dimension = 2;
    const auto key = Cache::digest("model");
    QMap<QString,QByteArray> hashes{{"example.one", Cache::digest("one")}, {"example.two", Cache::digest("two")}};
    CHECK(Cache::save(key, hashes, index));
    struct stat info{};
    CHECK(!stat(path, &info) && (info.st_mode & 0777) == 0600);
    Cache::Snapshot snapshot;
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.size() == 2);
    CHECK(snapshot.rows["example.one"].first() == 1);
    CHECK(Cache::read(Cache::digest("other"), hashes, snapshot) && snapshot.rows.isEmpty());
    hashes["example.one"] = Cache::digest("changed");
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.dirty && snapshot.rows.size() == 1);
    sqlite3 *db = nullptr;
    CHECK(sqlite3_open(path, &db) == SQLITE_OK);
    auto execute = [&](const char *sql) { CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK); };
    execute("BEGIN IMMEDIATE");
    CHECK(!Cache::save(key, hashes, index));
    execute("ROLLBACK");
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.size() == 1);
    CHECK(Cache::save(key, hashes, index));
    execute("UPDATE vectors_v1 SET data=zeroblob(8)");
    CHECK(!Cache::read(key, hashes, snapshot));
    sqlite3_close(db);
    CHECK(Cache::clear(key));
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.isEmpty());
    CHECK(Cache::save(key, hashes, index));
    CHECK(Cache::clear({}));
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.isEmpty());
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    file.write("broken");
    file.close();
    CHECK(!Cache::read(key, hashes, snapshot));
}
