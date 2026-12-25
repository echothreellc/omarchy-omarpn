#include "terminal.h"
#include "terminalinput.h"
#include "arraygrid.h"
#include "arraytable.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Terminal {
namespace {
constexpr qsizetype fileLimit = 64 * 1024 * 1024;
constexpr char sessionHeader[] = "OmaRPN-session 1\n";

// Include the command history in the digest, independently of the calculator's
// own versioned record. The separator after the length precedes binary data.
QByteArray archive(const Backend &engine, const History &history) {
    const auto state = engine.saveWithHistory();
    const auto body = QByteArray::number(state.size()) + '\n' + state + history.lines.join('\n');
    return sessionHeader + QCryptographicHash::hash(body, QCryptographicHash::Sha256) + body;
}

bool unpack(QByteArray data, QByteArray &state, QList<QByteArray> &history) {
    if (!data.startsWith(sessionHeader)) return false;
    data.remove(0, sizeof(sessionHeader) - 1);
    const auto digest = data.left(32);
    data.remove(0, 32);
    if (QCryptographicHash::hash(data, QCryptographicHash::Sha256) != digest) return false;
    const auto split = data.indexOf('\n');
    if (split < 1 || split > 8) return false;
    const int size = data.left(split).toInt();
    if (size <= 0 || size > data.size() - split - 1) return false;
    state = data.mid(split + 1, size);
    const auto lines = data.mid(split + 1 + size);
    if (lines.isEmpty()) return true;
    if (lines.count('\n') >= 10000 || !lines.isValidUtf8()) return false;
    history = lines.split('\n');
    static const QRegularExpression controls(R"([\x00-\x08\x0b-\x1f\x7f-\x9f])");
    for (const auto &line : history)
        if (line.isEmpty() || QString::fromUtf8(line).contains(controls)) return false;
    return true;
}

bool readFile(const QString &path, QByteArray &data) {
    const int fd = ::open(QFile::encodeName(path), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return false;
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return false;
    }
    struct stat info{};
    if (::fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size > fileLimit) return false;
    data = file.read(fileLimit + 1);
    return file.error() == QFileDevice::NoError && data.size() == info.st_size;
}

bool unchanged(const struct stat &a, const struct stat &b) {
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_size == b.st_size
#ifdef Q_OS_LINUX
        && a.st_ctim.tv_nsec == b.st_ctim.tv_nsec
#endif
        && a.st_ctime == b.st_ctime;
}

// Stage with private permissions alongside the destination. Never follow a
// final symlink or replace a file that appeared during a first export.
QString writeFile(const QString &path, const QByteArray &data, Workspace &workspace) {
    const auto failure = QObject::tr("Cannot export file");
    if (data.size() > fileLimit) return failure;
    const auto target = QFile::encodeName(path);
    struct stat before{}, now{};
    const bool exists = ::lstat(target, &before) == 0;
    if (exists ? !S_ISREG(before.st_mode) : errno != ENOENT) return failure;
    if (exists && (!workspace.confirm || !workspace.confirm(QObject::tr("Replace %1? [y/N]").arg(path))))
        return {};
    QTemporaryFile temp(QFileInfo(path).absolutePath() + "/.omarpn-XXXXXX");
    if (!temp.open() || temp.write(data) != data.size() || !temp.flush()) return failure;
    const auto staged = QFile::encodeName(temp.fileName());
    if (exists) {
        if (::lstat(target, &now) || !unchanged(before, now)) return QObject::tr("File changed. Try again.");
        if (::rename(staged, target)) return failure;
        temp.setAutoRemove(false);
    } else if (::link(staged, target)) return failure;
    workspace.output << QObject::tr("Saved") << " " << path << Qt::endl;
    return {};
}
}

Reply Workspace::transfer(const QString &line) {
    Reply reply;
    reply.stored = full;
    auto &error = reply.evaluation.error;
    const bool importing = line.startsWith("/import");
    const auto command = importing ? "/import" : "/export";
    const auto type = line.simplified().section(' ', 1, 1);
    const bool object = type == "object", session = type == "session", stats = type == "stats";
    const bool named = importing ? session : object;
    const auto start = fileArgument(line);
    if (start < 0 || start == line.size()) {
        error = commandHelp(command).usage;
        return reply;
    }
    const auto name = named ? line.simplified().section(' ', 2, 2) : QString();
    auto path = line.mid(start);
    static const QRegularExpression unsafePath(R"([\p{Cc}\p{Cf}])");
    if (path.contains(unsafePath)) {
        error = QObject::tr("Invalid transfer file");
        return reply;
    }
    if (path.startsWith("~/")) path.replace(0, 1, QDir::homePath());
    const auto extension = QFileInfo(path).suffix().toLower();
    if (!object && !session && extension != "csv" && extension != "tsv") {
        error = QObject::tr("Use a .csv or .tsv file");
        return reply;
    }
    const bool csv = extension == "csv";
    QByteArray data;
    if (!importing) {
        if (session) data = archive(engine, sessions.history());
        else if (object) {
            data = engine.saveObject(name);
            if (data.isEmpty()) error = QObject::tr("Unknown variable");
        } else {
            QList<QStringList> rows;
            bool vector = false;
            if (!engine.readArray(rows, vector, stats) || vector != (type == "vector"))
                error = QObject::tr("Invalid array");
            else if (rows.isEmpty()) error = QObject::tr("No observations");
            else for (const auto &row : rows) data += row.join(csv ? ',' : '\t').toUtf8() + '\n';
        }
        if (error.isEmpty()) error = writeFile(path, data, *this);
        return reply;
    }

    if (!readFile(path, data)) {
        error = QObject::tr("Cannot import file");
        return reply;
    }
    if (session) {
        QByteArray record;
        QList<QByteArray> lines;
        if (!unpack(data, record, lines)) error = QObject::tr("Invalid transfer file");
        else error = sessions.importSession(name, record, lines);
        return reply;
    }
    if (object) error = engine.importObject(data);
    else if (!data.isValidUtf8() || data.contains('\0')) error = QObject::tr("Invalid transfer file");
    else if (data.count('\n') > Backend::arrayLimit || data.count('\r') > Backend::arrayLimit ||
             data.count(csv ? ',' : '\t') >= Backend::arrayLimit)
        error = QObject::tr("Invalid array dimensions");
    else {
        ArrayGrid grid;
        grid.vector = type == "vector";
        error = ArrayTable::paste({}, grid.values, 0, 0, grid.vector, csv, QString::fromUtf8(data));
        if (error.isEmpty()) {
            engine.press(stats ? "replaceStatistics" : "paste", grid.literal());
            error = engine.error();
        }
    }
    if (error.isEmpty()) {
        sessions.persist();
        reply.action = Action::Display;
        output << QObject::tr("Imported") << " " << path << Qt::endl;
    }
    return reply;
}
}
