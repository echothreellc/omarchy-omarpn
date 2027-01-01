#include "terminal.h"
#include "terminalfiles.h"
#include "terminalinput.h"
#include "arraygrid.h"
#include "arraytable.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QScopeGuard>

namespace Terminal {
namespace {
constexpr qsizetype fileLimit = 64 * 1024 * 1024;
constexpr char legacyHeader[] = "OmaRPN-session 1\n";
constexpr char sessionHeader[] = "OmaRPN-session 2\n";

// Include the command history in the digest, independently of the calculator's
// own versioned record. The separator after the length precedes binary data.
QByteArray archive(const Backend &engine, const History &history) {
    const auto state = engine.saveWithHistory();
    const auto body = QByteArray::number(state.size()) + '\n' + state +
                      history.modes.join(',').toLatin1() + '\n' + history.lines.join('\n');
    return sessionHeader + QCryptographicHash::hash(body, QCryptographicHash::Sha256) + body;
}

bool unpack(QByteArray data, QByteArray &state, QList<QByteArray> &history, QStringList &modes) {
    const bool legacy = data.startsWith(legacyHeader);
    if (!legacy && !data.startsWith(sessionHeader)) return false;
    data.remove(0, sizeof(sessionHeader) - 1);
    const auto digest = data.left(32);
    data.remove(0, 32);
    if (QCryptographicHash::hash(data, QCryptographicHash::Sha256) != digest) return false;
    const auto split = data.indexOf('\n');
    if (split < 1 || split > 8) return false;
    const int size = data.left(split).toInt();
    if (size <= 0 || size > data.size() - split - 1) return false;
    state = data.mid(split + 1, size);
    auto lines = data.mid(split + 1 + size);
    if (!legacy) {
        const auto end = lines.indexOf('\n');
        if (end < 0 || end > 40000) return false;
        if (end || lines.size() > 1) modes = QString::fromLatin1(lines.left(end)).split(',');
        for (const auto &mode : modes)
            if (!mode.isEmpty() && (!entryModes.contains(mode.toLower()) || mode != mode.toUpper())) return false;
        lines.remove(0, end + 1);
    }
    if (lines.isEmpty()) return modes.isEmpty();
    if (lines.count('\n') >= 10000 || !lines.isValidUtf8()) return false;
    history = lines.split('\n');
    if (!legacy && modes.size() != history.size()) return false;
    static const QRegularExpression controls(R"([\x00-\x08\x0b-\x1f\x7f-\x9f])");
    for (const auto &line : history)
        if (line.isEmpty() || QString::fromUtf8(line).contains(controls)) return false;
    return true;
}

// Stage with private permissions alongside the destination. Never follow a
// final symlink or replace a file that appeared during a first export.
QString writeFile(const QString &path, const QByteArray &data, Workspace &workspace) {
    const auto failure = QObject::tr("Cannot export file");
    if (data.size() > fileLimit) return failure;
    const QFileInfo info(path);
    const auto parent = QFile::encodeName(info.path());
    const auto target = QFile::encodeName(info.fileName());
    if (target.isEmpty()) return failure;
#ifdef Q_OS_LINUX
    const int dir = ::open(parent, O_DIRECTORY | O_CLOEXEC | O_PATH);
#else
    const int dir = ::open(parent, O_DIRECTORY | O_CLOEXEC | O_RDONLY);
#endif
    if (dir < 0) return failure;
    const auto closeDir = qScopeGuard([dir] { ::close(dir); });
    struct stat original{}, current{}, before{}, now{};
    if (::fstat(dir, &original)) return failure;
    const bool exists = ::fstatat(dir, target, &before, AT_SYMLINK_NOFOLLOW) == 0;
    if (exists ? !S_ISREG(before.st_mode) : errno != ENOENT) return failure;
    if (exists && (!workspace.confirm || !workspace.confirm(QObject::tr("Replace %1?").arg(path))))
        return {};
    // Pin staging and publication to the directory chosen before confirmation.
#ifdef Q_OS_LINUX
    QTemporaryFile temp("/proc/self/fd/" + QString::number(dir) + "/.omarpn-XXXXXX");
#else
    QTemporaryFile temp(info.path() + "/.omarpn-XXXXXX");
#endif
    if (!temp.open() || temp.write(data) != data.size() || !temp.flush()) return failure;
    const auto staged = QFile::encodeName(QFileInfo(temp.fileName()).fileName());
    if (::stat(parent, &current) || original.st_dev != current.st_dev || original.st_ino != current.st_ino)
        return QObject::tr("File changed. Try again.");
    if (exists) {
        if (::fstatat(dir, target, &now, AT_SYMLINK_NOFOLLOW) || !sameFile(before, now))
            return QObject::tr("File changed. Try again.");
        if (::renameat(dir, staged, dir, target)) return failure;
        temp.setAutoRemove(false);
    } else if (::linkat(dir, staged, dir, target, 0)) return failure;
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
            else for (const auto &row : rows) data += ArrayTable::formatRow(row, csv).toUtf8() + '\n';
        }
        if (error.isEmpty()) error = writeFile(path, data, *this);
        return reply;
    }

    if (!readRegular(AT_FDCWD, QFile::encodeName(path), data, fileLimit)) {
        error = QObject::tr("Cannot import file");
        return reply;
    }
    if (session) {
        QByteArray record;
        QList<QByteArray> lines;
        QStringList modes;
        if (!unpack(data, record, lines, modes)) error = QObject::tr("Invalid transfer file");
        else error = sessions.importSession(name, record, lines, modes);
        return reply;
    }
    if (object) error = engine.importObject(data);
    else if (!data.isValidUtf8() || data.contains('\0')) error = QObject::tr("Invalid transfer file");
    else if (data.count('\n') > Backend::arrayLimit || data.count('\r') > Backend::arrayLimit ||
             data.count(csv ? ',' : '\t') >= (csv ? 2 : 1) * Backend::arrayLimit)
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
