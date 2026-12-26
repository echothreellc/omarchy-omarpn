#include "vectorcache.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <sqlite3.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
using namespace Terminal::Llm;
#define CHECK(x) do { if (!(x)) qFatal("line %d: %s", __LINE__, #x); } while (false)

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir root;
    CHECK(root.isValid());
    qputenv("XDG_CACHE_HOME", root.path().toUtf8());
    const auto path = root.filePath("omarpn/catalog.sqlite").toUtf8();
    Cache::Formats formats;
    CHECK(formats.tag(false) == "format1" && formats.tag(true) == "functions1");
    ++formats.examples;
    CHECK(formats.tag(false) == "format2" && formats.tag(true) == "functions1");
    ++formats.functions;
    CHECK(formats.tag(false) == "format2" && formats.tag(true) == "functions2");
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
    auto number = [&](const char *sql) {
        sqlite3_stmt *q = nullptr;
        CHECK(sqlite3_prepare_v2(db, sql, -1, &q, nullptr) == SQLITE_OK);
        CHECK(sqlite3_step(q) == SQLITE_ROW);
        const auto value = sqlite3_column_int64(q, 0);
        sqlite3_finalize(q);
        return value;
    };
    execute("PRAGMA user_version=0");
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.size() == 1);
    CHECK(number("PRAGMA user_version") == Cache::schemaVersion);
    execute("PRAGMA user_version=999");
    CHECK(!Cache::read(key, hashes, snapshot) && !Cache::clear({}) && !Cache::save(key, hashes, index));
    CHECK(number("PRAGMA user_version") == 999 && number("SELECT count(*) FROM vectors_v1") == 2);
    execute("PRAGMA user_version=0; DROP TABLE vectors_v1; CREATE VIEW vectors_v1 AS SELECT 42 AS old");
    CHECK(!Cache::read(key, hashes, snapshot));
    CHECK(number("PRAGMA user_version") == 0 && number("SELECT old FROM vectors_v1") == 42);
    execute("DROP VIEW vectors_v1; CREATE TABLE vectors_v1(old TEXT)");
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.isEmpty());
    CHECK(Cache::save(key, hashes, index));
    hashes["example.one"] = Cache::digest("changed again");
    execute("BEGIN EXCLUSIVE");
    CHECK(!Cache::read(key, hashes, snapshot));
    execute("ROLLBACK");
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.size() == 1);
    execute("BEGIN IMMEDIATE");
    CHECK(!Cache::save(key, hashes, index));
    execute("ROLLBACK");
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.size() == 1);
    CHECK(Cache::save(key, hashes, index));
    const auto other = Cache::digest("inactive");
    CHECK(Cache::save(other, hashes, index));
    const auto built = number("SELECT max(built) FROM vectors_v1");
    CHECK(Cache::maintain({key,other}, 1, built + 100));
    CHECK(Cache::maintain({key}, 1, built + 86450));
    CHECK(number("SELECT count(*) FROM cache_usage") == 2);
    CHECK(Cache::maintain({key}, 0, built + 90000));
    CHECK(number("SELECT count(*) FROM cache_usage") == 2);
    CHECK(Cache::maintain({key}, 1, built + 90001));
    CHECK(number("SELECT count(*) FROM cache_usage") == 1);
    CHECK(number("SELECT max(built) FROM vectors_v1") == built);
    CHECK(Cache::read(other, hashes, snapshot) && snapshot.rows.isEmpty());
    execute("UPDATE vectors_v1 SET data=zeroblob(8) WHERE id='example.one'");
    CHECK(Cache::verify(key,hashes,snapshot) == Cache::Health::Stale && snapshot.stale == 1);
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.dirty && snapshot.rows.size() == 1);
    CHECK(snapshot.rows.contains("example.two"));
    execute("UPDATE vectors_v1 SET data=x'0000c07f00000000' WHERE id='example.one'");
    CHECK(Cache::verify(key, hashes, snapshot) == Cache::Health::Stale && snapshot.rows.size() == 1);
    CHECK(Cache::save(key, hashes, index));
    sqlite3_close(db);
    {
        Cache::Lease writer, waiter;
        CHECK(writer.open(key) && waiter.open(key));
        CHECK(writer.acquire(QDeadlineTimer(0)) && !waiter.acquire(QDeadlineTimer(0)));
        CHECK(Cache::save(key,hashes,index,&writer));
        writer.release();
        CHECK(waiter.acquire(QDeadlineTimer(0)) && waiter.refreshed());
        CHECK(Cache::clear(key) && !Cache::save(key,hashes,index,&waiter));
    }
    // Exit without running destructors to simulate a killed builder.
    const auto child = fork();
    CHECK(child >= 0);
    if (!child) {
        Cache::Lease abandoned;
        _exit(abandoned.open(key) && abandoned.acquire(QDeadlineTimer(0)) ? 0 : 1);
    }
    int status;
    CHECK(waitpid(child,&status,0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(Cache::save(key, hashes, index));
    CHECK(Cache::clear(key));
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.isEmpty());
    CHECK(Cache::save(key, hashes, index));
    CHECK(Cache::clear({}));
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.isEmpty());
    // Use enough overflow pages to distinguish live and free space.
    Index large = index;
    large.dimension = 4096;
    large.values.fill(0, large.ids.size()*large.dimension);
    large.values[0] = large.values[large.dimension] = 1;
    const auto third = Cache::digest("recent");
    CHECK(Cache::save(key,hashes,large));
    CHECK(Cache::save(other,hashes,large));
    CHECK(Cache::save(third,hashes,large));
    CHECK(Cache::maintain({other},0,100));
    CHECK(Cache::maintain({third},0,200));
    const auto full = Cache::fileSize();
    CHECK(sqlite3_open(path,&db) == SQLITE_OK);
    execute("BEGIN; SELECT * FROM vectors_v1");
    CHECK(!Cache::maintain({key},0,300,full - 8192));
    CHECK(number("SELECT count(*) FROM cache_usage") == 3);
    execute("ROLLBACK");
    sqlite3_close(db);
    CHECK(Cache::maintain({key},0,300,full - 8192));
    CHECK(Cache::fileSize() < full);
    CHECK(Cache::read(other,hashes,snapshot) && snapshot.rows.isEmpty());
    CHECK(Cache::read(third,hashes,snapshot) && snapshot.rows.size() == 2);
    {
        Cache::Lease inUse;
        CHECK(inUse.open(third) && inUse.acquire(QDeadlineTimer(0)));
        CHECK(Cache::maintain({key},1,999999,1));
        CHECK(Cache::read(third,hashes,snapshot) && snapshot.rows.size() == 2);
    }
    CHECK(Cache::maintain({key},0,1000000,1));
    CHECK(Cache::read(third,hashes,snapshot) && snapshot.rows.isEmpty());
    CHECK(Cache::read(key,hashes,snapshot) && snapshot.rows.size() == 2);
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    file.write("broken");
    file.close();
    CHECK(Cache::verify(key, hashes, snapshot) == Cache::Health::Corrupt);
    CHECK(file.open(QIODevice::ReadOnly) && file.readAll() == "broken");
    file.close();
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.isEmpty());
    CHECK(Cache::save(key, hashes, index));
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.size() == 2);
    // The schema is readable, but the catalog root page has an invalid type.
    CHECK(file.open(QIODevice::ReadWrite));
    CHECK(file.seek(16));
    const auto size = file.read(2);
    CHECK(size.size() == 2);
    const int pageSize = 256 * static_cast<unsigned char>(size[0]) + static_cast<unsigned char>(size[1]);
    CHECK(file.seek(pageSize == 1 ? 65536 : pageSize));
    CHECK(file.putChar('X'));
    file.close();
    CHECK(Cache::read(key, hashes, snapshot) && snapshot.rows.isEmpty());
    CHECK(Cache::save(key, hashes, index));
    CHECK(file.rename(path + ".original"));
    CHECK(file.link(path));
    CHECK(!Cache::read(key, hashes, snapshot));
    CHECK(QFile::symLinkTarget(path) == file.fileName());
}
