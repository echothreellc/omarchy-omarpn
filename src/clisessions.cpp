#include "clisessions.h"
#include "terminalfiles.h"
#include <QDateTime>
#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <algorithm>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

int History::lookup(const QByteArray &query) const {
    if (query == "!") return lines.size() - 1;
    if (query.isEmpty()) return -1;
    if (query.front() == '-' || (query.front() >= '0' && query.front() <= '9')) {
        const bool relative = query.front() == '-';
        bool ok;
        const auto n = query.mid(relative ? 1 : 0).toULongLong(&ok);
        const auto size = quint64(lines.size());
        if (!ok || !n) return -1;
        if (relative) return n <= size ? int(size - n) : -1;
        return n >= first && n - first < size ? int(n - first) : -1;
    }
    const bool contains = query.startsWith('?');
    if (contains && (query.size() < 3 || !query.endsWith('?'))) return -1;
    const auto text = contains ? query.sliced(1, query.size() - 2) : query;
    for (int i = lines.size() - 1; i >= 0; --i)
        if (contains ? lines[i].contains(text) : lines[i].startsWith(text)) return i;
    return -1;
}

void History::append(const QByteArray &command, const QString &mode) {
    lines.append(command);
    modes.append(mode);
    if (lines.size() > limit) {
        lines.removeFirst();
        modes.removeFirst();
        ++first;
    }
}

QString History::label(int index) const {
    const auto mode = modes.value(index);
    return (mode.isEmpty() ? QString() : "[" + mode + "] ") + QString::fromUtf8(lines.at(index));
}

namespace {
// Bind modes to the exact raw prefix. A legacy append leaves earlier modes
// intact, while edits or a torn pair of writes fall back to untyped recall.
QByteArray modeRecord(const QByteArray &raw, const QStringList &modes) {
    const auto tags = modes.join(',').toLatin1();
    return QByteArray::number(raw.size()) + '\n' + tags + '\n' +
           QCryptographicHash::hash(tags + '\n' + raw, QCryptographicHash::Sha256).toHex();
}

QString stateDirectory() {
    QString root = qEnvironmentVariable("XDG_STATE_HOME");
    if (!QDir::isAbsolutePath(root)) root = QDir::homePath() + "/.local/state";
    return root + "/omarpn-cli";
}

QString root() { return stateDirectory() + "/sessions"; }
QString directory(const QString &name) {
    return name.isEmpty() ? stateDirectory() : root() + "/" + name;
}

QString label(const QString &name) {
    return name.isEmpty() ? QObject::tr("(unnamed)") : name;
}

// Walk from the user-selected state root without following links inside it.
struct SessionDir {
    int fd = -1;
    explicit SessionDir(const QString &name) {
        if (!name.isEmpty() && !CliSessions::validName(name)) return;
        const int flags = O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW;
        fd = ::open(QFile::encodeName(stateDirectory()).constData(), flags);
        if (name.isEmpty()) return;
        for (const auto &part : {QByteArray("sessions"), name.toLatin1()}) {
            if (fd < 0) return;
            const int next = ::openat(fd, part.constData(), flags);
            ::close(fd);
            fd = next;
        }
    }
    SessionDir(const SessionDir &) = delete;
    ~SessionDir() { if (fd >= 0) ::close(fd); }

    QByteArray stamp(const char *file = nullptr) const {
        struct stat s{};
        if (fd < 0) return {};
        if (file) {
            if (::fstatat(fd, file, &s, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? "-" : QByteArray();
            if (!S_ISREG(s.st_mode)) return {};
        } else if (::fstat(fd, &s)) return {};
        auto token = QByteArray::number(qulonglong(s.st_dev)) + ':' + QByteArray::number(qulonglong(s.st_ino));
        if (file) {
            token += ':' + QByteArray::number(qlonglong(s.st_size)) + ':' + QByteArray::number(qlonglong(s.st_ctime));
#ifdef Q_OS_LINUX
            token += ':' + QByteArray::number(qlonglong(s.st_ctim.tv_nsec));
#elif defined(Q_OS_MACOS)
            token += ':' + QByteArray::number(qlonglong(s.st_ctimespec.tv_nsec));
#endif
        }
        return token;
    }

    QByteArray identity() const {
        const auto dir = stamp(), state = stamp("session"), history = stamp("history");
        if (dir.isEmpty() || state.isEmpty() || history.isEmpty()) return {};
        const auto modes = stamp("history.modes");
        if (modes.isEmpty()) return {};
        return dir + '/' + state + '/' + history + '/' + modes;
    }

    bool read(const char *file, QByteArray &bytes) const {
        return Terminal::readRegular(fd, file, bytes);
    }
};

// Use the same parent descriptor for both names. Exclusive renames
// also reject an empty directory created after the destination check.
bool moveSession(const QString &source, const QString &destination) {
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    SessionDir state(QString{});
    const int parent = ::openat(state.fd, "sessions", O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (parent < 0) return false;
#ifdef Q_OS_MACOS
    const bool moved = ::renameatx_np(parent, source.toLatin1().constData(),
                                      parent, destination.toLatin1().constData(), RENAME_EXCL) == 0;
#else
    const bool moved = ::renameat2(parent, source.toLatin1().constData(),
                                   parent, destination.toLatin1().constData(), RENAME_NOREPLACE) == 0;
#endif
    ::close(parent);
    return moved;
#else
    return QDir(root()).rename(source, destination);
#endif
}

bool owned(QLockFile &lock) {
    qint64 pid = 0;
    return lock.isLocked() && lock.getLockInfo(&pid, nullptr, nullptr) && pid == QCoreApplication::applicationPid();
}

bool safe(const QString &name) {
    if ((!name.isEmpty() && !CliSessions::validName(name)) || QFileInfo(stateDirectory()).isSymLink()) return false;
    const auto dir = directory(name);
    if (!name.isEmpty() && (QFileInfo(root()).isSymLink() || QFileInfo(dir).isSymLink())) return false;
    for (const auto &file : {"/session", "/history", "/history.modes"}) {
        const QFileInfo info(dir + file);
        if (info.isSymLink() || (info.exists() && !info.isFile())) return false;
    }
    return true;
}

bool recentCommands(const SessionDir &dir, History &history, QByteArray &bytes) {
    bytes.clear();
    if (dir.stamp("history") == "-") return true;
    if (!dir.read("history", bytes)) return false;
    QStringList modes;
    QByteArray record;
    if (dir.stamp("history.modes") != "-" && Terminal::readRegular(dir.fd, "history.modes", record, 40100)) {
        const auto parts = record.split('\n');
        const auto size = parts.first().toLongLong();
        if (parts.size() == 3 && size > 0 && size <= bytes.size() && bytes[size - 1] == '\n') {
            const auto prefix = bytes.left(size);
            const auto tags = QString::fromLatin1(parts[1]).split(',');
            if (tags.size() == prefix.count('\n') && record == modeRecord(prefix, tags)) modes = tags;
        }
    }
    int index = 0;
    for (const auto &raw : bytes.split('\n')) {
        const auto mode = modes.value(index++);
        const auto line = raw.trimmed();
        if (history.lines.isEmpty() && line.startsWith("#omarpn-history ") &&
            line.mid(16).toULongLong()) continue;
        if (!line.isEmpty()) history.append(line, mode == "FUN" || mode == "ALG" || mode == "RPN" ? mode : QString());
    }
    history.first = 1;
    history.loadedThrough = history.lines.size();
    return true;
}

// Stage in the opened directory. Never follow a replacement directory or
// overwrite a file that appeared while preparing a first save.
bool publish(const QString &name, QByteArray &expected, const char *file, const QByteArray &data) {
    SessionDir dir(name);
    if (expected.isEmpty() || dir.identity() != expected) return false;
#ifdef Q_OS_LINUX
    QTemporaryFile temp("/proc/self/fd/" + QString::number(dir.fd) + "/.save-XXXXXX");
#else
    QTemporaryFile temp(directory(name) + "/.save-XXXXXX");
#endif
    if (!temp.open() || temp.write(data) != data.size() || !temp.flush()) return false;
    const auto source = QFile::encodeName(QFileInfo(temp.fileName()).fileName());
    const auto stamp = dir.stamp(source.constData());
    const auto prior = dir.stamp(file);
    if (stamp.isEmpty() || stamp == "-" || SessionDir(name).identity() != expected) return false;
    if (prior == "-") {
        if (::linkat(dir.fd, source.constData(), dir.fd, file, 0)) return false;
        temp.remove();
    } else {
        if (::renameat(dir.fd, source.constData(), dir.fd, file)) return false;
        temp.setAutoRemove(false);
    }
    auto parts = expected.split('/');
    const auto written = dir.stamp(file);
    if (written.split(':').mid(0, 2) != stamp.split(':').mid(0, 2)) return false;
    parts[qstrcmp(file, "session") == 0 ? 1 : qstrcmp(file, "history") == 0 ? 2 : 3] = written;
    expected = parts.join('/');
    return expected == SessionDir(name).identity();
}

bool savePrivate(const QString &path, const QByteArray &data) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
        file.write(data) != data.size() || !file.commit())
        return false;
    return true;
}

} // namespace

bool CliSessions::validName(const QString &name) {
    static const QRegularExpression pattern(R"(\A[A-Za-z0-9][A-Za-z0-9_-]{0,63}\z)");
    return pattern.match(name).hasMatch();
}

CliSessions::CliSessions(Backend &engine, const Backend::SessionDefaults &defaults, int historySize,
                         const QString &defaultName, QTextStream &output, QTextStream &errors)
    : engine(engine), defaults(defaults), commands(historySize), defaultName(defaultName),
      out(output), errors(errors) {}

QStringList CliSessions::names() {
    QStringList result;
    if (QFileInfo(stateDirectory()).isSymLink() || QFileInfo(root()).isSymLink()) return result;
    const auto entries = QDir(root()).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
    for (const auto &name : entries)
        if (validName(name)) result.append(name);
    return result;
}

CliSessions::Preview CliSessions::preview(const QString &name, bool details) const {
    Preview result;
    if (!safe(name)) {
        result.error = QObject::tr("Session unavailable");
        return result;
    }
    const bool current = lock && active == name;
    QStringList flags;
    if (current) flags << QObject::tr("Active");
    if (name == defaultName) flags << QObject::tr("Default");
    if (!current && QFileInfo::exists(stateDirectory() + "/.session-" + name + ".lock"))
        flags << QObject::tr("Locked");
    result.flags = flags.join("  ");
    SessionDir dir(name);
    result.identity = dir.identity();
    if (current && (result.identity.isEmpty() || result.identity != openedIdentity)) {
        result.error = QObject::tr("Session unavailable");
        return result;
    }
    if (!details) return result;
    Backend copy;
    const Backend &source = current ? engine : copy;
    int count = commands.lines.size();
    if (!current) {
        QByteArray data, lines;
        const bool missing = dir.stamp("session") == "-";
        if (result.identity.isEmpty()) result.error = QObject::tr("Session unavailable");
        else if (missing && (!name.isEmpty() || dir.stamp("history") != "-"))
            result.error = QObject::tr("Incomplete session");
        else if (!missing && !dir.read("session", data)) result.error = QObject::tr("Cannot read session");
        else if (!missing && !copy.restore(data)) result.error = QObject::tr("Invalid or unsupported session");
        else if (dir.stamp("history") != "-" && !dir.read("history", lines))
            result.error = QObject::tr("Cannot read session");
        else if (result.identity != SessionDir(name).identity()) result.error = QObject::tr("Session unavailable");
        count = qMin(commands.limit, lines.count('\n'));
    }
    if (!result.error.isEmpty()) return result;
    int programs = 0, functions = 0;
    const auto vars = source.variables();
    for (auto it = vars.cbegin(); it != vars.cend(); ++it) {
        const auto code = source.program(it.key());
        if (code.startsWith("<<")) ++programs;
        if (code.startsWith('\'')) ++functions;
    }
    const auto rows = source.rows();
    result.details = QStringList{
        QObject::tr("Stack") + QString(" [%1]  X  ").arg(rows.size()) + rows.value(rows.size()-1, "—"),
        QObject::tr("Variables") + " " + QString::number(vars.size() - programs - functions) +
            "   " + QObject::tr("Programs") + " " + QString::number(programs) +
            "   " + QObject::tr("Functions") + " " + QString::number(functions),
        QObject::tr("History") + " " + QString::number(count) + "   " + QObject::tr("Results") +
            " " + QString::number(source.results().size()) + "   " + QObject::tr("Undo") + " " + QString::number(source.undoDepth()),
        "A–F  " + source.memory().join("  ")}.join('\n');
    return result;
}

bool CliSessions::fail(const QString &message) {
    errors << "/session: " << message << Qt::endl;
    return false;
}

CliSessions::Lock CliSessions::acquire(const QString &name) {
    lockBusy = false;
    if ((!name.isEmpty() && !validName(name)) || QFileInfo(stateDirectory()).isSymLink()) {
        fail(QObject::tr("Invalid session name"));
        return {};
    }
    // Keep locks outside the directories that can move or disappear.
    const auto path = stateDirectory() + "/.session-" + name + ".lock";
    const QFileInfo info(path);
    if (info.isSymLink() || (info.exists() && !info.isFile())) {
        fail(QObject::tr("Cannot lock session"));
        return {};
    }
    auto guard = std::make_unique<QLockFile>(path);
    guard->setStaleLockTime(0);
    if (!guard->tryLock()) {
        lockBusy = guard->error() == QLockFile::LockFailedError;
        fail(label(name) + ": " + (lockBusy
            ? QObject::tr("Session already open in another terminal") : QObject::tr("Cannot lock session")));
        return {};
    }
    return guard;
}

bool CliSessions::load(const QString &name, Backend &candidate, History &history, QByteArray &identity, QByteArray &bytes) {
    SessionDir dir(name);
    identity = dir.identity();
    if (identity.isEmpty()) return fail(QObject::tr("Session unavailable") + ": " + label(name));
    const bool missing = dir.stamp("session") == "-";
    if (missing && (!name.isEmpty() || dir.stamp("history") != "-"))
        return fail(QObject::tr("Incomplete session") + ": " + label(name));
    QByteArray data;
    if (!recentCommands(dir, history, bytes) || (!missing && !dir.read("session", data)) ||
        identity != SessionDir(name).identity())
        return fail(QObject::tr("Cannot read session") + ": " + directory(name));
    candidate.startSession(defaults);
    if (!missing && !candidate.restore(data))
        return fail(QObject::tr("Cannot read session") + ": " + directory(name) + "/session  " +
                    QObject::tr("Invalid or unsupported session"));
    if (dir.stamp("history") == "-" && !candidate.results().isEmpty())
        errors << label(name) << ": " << QObject::tr("Command history missing") << Qt::endl;
    return true;
}

bool CliSessions::start(QString &name, bool &fresh, const Ask &ask) {
    while (!fresh) {
        QString response;
        bool asked = false;
        const auto choose = [&](const QString &message, QString &) {
            asked = true;
            return ask(message, response) && response.trimmed() == "+";
        };
        if (open(name, choose)) return true;
        lock.reset();
        if (asked && (response.isEmpty() || response == "+")) return false;
        if (!asked) {
            if (!ask(label(name) + "  " + QObject::tr("Enter a session name, --fresh or Esc to exit") +
                     "   - " + label({}), response)) return false;
        }
        response = response.trimmed();
        if (response == "--fresh") fresh = true;
        else if (response == "-" && !name.isEmpty()) name.clear();
        else if (validName(response)) name = response;
        else return false;
    }
    return true;
}

bool CliSessions::open(const QString &name, const Ask &createPrompt) {
    if (!safe(name) || !QDir().mkpath(stateDirectory())) return fail(QObject::tr("Session unavailable") + ": " + stateDirectory());
    lock = acquire(name);
    if (!lock) return false;
    if (!safe(name)) return fail(QObject::tr("Session unavailable") + ": " + label(name));
    const auto dir = directory(name);
    const bool missing = !QFileInfo::exists(dir);
    auto before = SessionDir(name).identity();
    const bool incomplete = !missing && !QFileInfo::exists(dir + "/session") &&
                            (!name.isEmpty() || QFileInfo::exists(dir + "/history"));
    if (missing || incomplete) {
        if (!createPrompt) return fail(QObject::tr("Session unavailable") + ": " + label(name));
        {
            QString answer;
            const auto reason = incomplete ? QObject::tr("Incomplete session") : QObject::tr("Session unavailable");
            if (!createPrompt(reason + "  " + label(name) + "   " +
                    QObject::tr("+ Create / - Unnamed / NAME / --fresh / Enter quit"), answer)) return false;
        }
        if (!safe(name) || !owned(*lock)) return fail(QObject::tr("Session unavailable"));
        Backend initial;
        initial.startSession(defaults);
        if (missing) {
            if (!create(name, initial.saveWithHistory(), {})) return false;
        } else {
            if (before.isEmpty() || before != SessionDir(name).identity()) return fail(QObject::tr("Session unavailable"));
            if (!publish(name, before, "session", initial.saveWithHistory()))
                return fail(QObject::tr("Cannot save session"));
        }
    }
    History next(commands.limit);
    if (!load(name, engine, next, openedIdentity, historyBytes)) return false;
    commands = std::move(next);
    active = name;
    lastState = engine.saveWithHistory();
    if (onReset) onReset(commands);
    return true;
}

bool CliSessions::persist() {
    if (!lock) return true;
    const auto dir = directory(active);
    SessionDir target(active);
    if (!owned(*lock) || openedIdentity.isEmpty() || target.identity().isEmpty())
        return fail(QObject::tr("Session unavailable") + ": " + label(active));
    // Merge an older client's append only if the original bytes and inode
    // survived. A replacement, truncation or edit needs explicit recovery.
    if (openedIdentity != target.identity()) {
        auto parts = openedIdentity.split('/');
        const auto current = target.identity();
        const auto history = target.stamp("history");
        const auto original = parts.at(2);
        parts[2] = history;
        QByteArray bytes;
        if (original == "-" || original.split(':').mid(0, 2) != history.split(':').mid(0, 2) ||
            parts.join('/') != current || !target.read("history", bytes) ||
            bytes.size() <= historyBytes.size() || !bytes.startsWith(historyBytes))
            return fail(QObject::tr("Session unavailable") + ": " + label(active));
        historyBytes = bytes;
        openedIdentity = current;
    }
    const auto data = engine.saveWithHistory();
    if (data != lastState || (!pending.isEmpty() && target.stamp("session") == "-")) {
        if (!publish(active, openedIdentity, "session", data)) return fail(QObject::tr("Cannot save session") + ": " + dir);
        lastState = data;
    }
    if (!pending.isEmpty()) {
        const auto path = dir + "/history";
        QLockFile guard(path + ".lock");
        History saved(commands.limit);
        QByteArray bytes;
        const auto failed = [&] {
            return fail(QObject::tr("Cannot save session") + ": " + path + "  " +
                        QObject::tr("Snapshot saved, history pending"));
        };
        if (target.stamp("history.lock").isEmpty() || !guard.tryLock(100) ||
            !recentCommands(target, saved, bytes)) return failed();
        for (const auto &[line, mode] : pending)
            if (saved.lines.isEmpty() || saved.lines.last() != line || saved.modes.last() != mode)
                saved.append(line, mode);
        bytes = saved.lines.join('\n') + '\n';
        if (!publish(active, openedIdentity, "history.modes", modeRecord(bytes, saved.modes)) ||
            !publish(active, openedIdentity, "history", bytes)) return failed();
        historyBytes = bytes;
        pending.clear();
    }
    return true;
}

bool CliSessions::finish(const Ask &ask) {
    while (!persist()) {
        QString answer;
        if (!ask(QObject::tr("Save failed. + retry / NAME save a full copy / ! discard"), answer)) return false;
        answer = answer.trimmed();
        if (answer == "!") return false;
        if (answer == "+") continue;
        if (!validName(answer)) {
            fail(QObject::tr("Invalid session name"));
            continue;
        }
        auto guard = acquire(answer);
        if (guard && create(answer, engine.saveWithHistory(), commands.lines, commands.modes)) return true;
    }
    return true;
}

void CliSessions::remember(const QByteArray &command, const QString &mode) {
    if (!commands.lines.isEmpty() && commands.lines.last() == command && commands.modes.last() == mode) return;
    commands.append(command, mode);
    if (onAppend) onAppend(command);
    if (lock) {
        pending.append(qMakePair(command, mode));
        if (pending.size() > commands.limit) pending.removeFirst();
    }
}

bool CliSessions::create(const QString &name, const QByteArray &data, const QList<QByteArray> &lines, const QStringList &modes) {
    // Publish a complete snapshot with a single directory rename.
    if (!validName(name) || !safe(name) || !QDir().mkpath(root())) return fail(QObject::tr("Cannot save session") + ": " + name);
    QTemporaryDir staging(root() + "/.new-XXXXXX");
    const auto raw = lines.join('\n') + '\n';
    if (!staging.isValid() || !savePrivate(staging.filePath("session"), data) ||
        (!lines.isEmpty() && !savePrivate(staging.filePath("history"), raw)) ||
        (!modes.isEmpty() && !savePrivate(staging.filePath("history.modes"), modeRecord(raw, modes))) ||
        !moveSession(QFileInfo(staging.path()).fileName(), name))
        return fail(QObject::tr("Cannot save session") + ": " + name);
    staging.setAutoRemove(false);
    return true;
}

QString CliSessions::importSession(const QString &name, const QByteArray &data, const QList<QByteArray> &lines, const QStringList &modes) {
    if (!lock) return QObject::tr("Session management unavailable with --fresh");
    if (!validName(name) || !safe(name)) return QObject::tr("Invalid session name");
    if (active == name || QFileInfo::exists(directory(name))) return QObject::tr("Session already exists");
    Backend check;
    if (!data.startsWith("OMARPN") || data.size() < 8 || data[7] != 'H' || !check.restore(data))
        return QObject::tr("Invalid or unsupported session");
    auto guard = acquire(name);
    if (!guard || !owned(*guard) || !create(name, data, lines, modes)) return QObject::tr("Cannot import file");
    out << QObject::tr("Created session") << " " << name << Qt::endl;
    return {};
}

bool CliSessions::change(const QString &name, bool createNew, const Startup &startup) {
    if (active == name) return fail(QObject::tr("Session already active"));
    auto destination = acquire(name);
    if (!destination || !persist() || !owned(*destination)) return false;
    Backend candidate;
    History next(commands.limit);
    QByteArray identity, bytes;
    if (createNew) {
        if (QFileInfo::exists(directory(name))) return fail(QObject::tr("Session already exists") + ": " + name);
        candidate.startSession(defaults);
        if (!startup(candidate) || !create(name, candidate.saveWithHistory(), {})) return false;
        identity = SessionDir(name).identity();
    } else if (!load(name, candidate, next, identity, bytes)) return false;
    if (identity.isEmpty() || identity != SessionDir(name).identity()) return fail(QObject::tr("Session unavailable"));

    const auto data = candidate.saveWithHistory();
    if (!engine.restore(data)) return fail(QObject::tr("Cannot read session") + ": " + label(name));
    lastState = data;
    commands = std::move(next);
    openedIdentity = identity;
    historyBytes = bytes;
    previous = active;
    active = name;
    lock = std::move(destination);
    if (onReset) onReset(commands);
    out << (createNew ? QObject::tr("Created session") : QObject::tr("Switched to session"))
        << " " << label(active) << '\n';
    return true;
}

void CliSessions::warnDefault(const QString &name) {
    if (name == defaultName)
        out << QObject::tr("Configured default session. Update default_session before the next launch.") << Qt::endl;
}

void CliSessions::remove(const QString &name) {
    auto guard = acquire(name);
    if (!guard) return;
    QDir dir(directory(name));
    const auto filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;
    SessionDir target(name);
    const auto identity = target.identity();
    const auto files = dir.entryList(filters);
    if (!dir.exists() || !safe(name) || !dir.isReadable() ||
        std::any_of(files.cbegin(), files.cend(), [](const QString &f) { return f != "session" && f != "history" && f != "history.modes"; })) {
        fail(QObject::tr("Session unavailable") + ": " + name);
        return;
    }
    warnDefault(name);
    // Keep the target locked during confirmation and revalidate before removing files.
    if (!confirmDelete || !confirmDelete(name)) return;
    dir.refresh();
    if (identity.isEmpty() || identity != SessionDir(name).identity() || !owned(*guard) || active == name || !safe(name) || !dir.exists() ||
        !dir.isReadable() || dir.entryList(filters) != files) {
        fail(QObject::tr("Session unavailable") + ": " + name);
        return;
    }
    for (const auto &file : files) {
        if (::unlinkat(target.fd, file.toLatin1().constData(), 0)) {
            fail(QObject::tr("Cannot delete session") + ": " + name);
            return;
        }
    }
    if (target.stamp() != SessionDir(name).stamp() || !QDir().rmdir(dir.path())) {
        fail(QObject::tr("Cannot delete session") + ": " + name);
        return;
    }
    if (previous == name) previous.reset();
    if (onRemoved) onRemoved(name);
    out << QObject::tr("Deleted session") << " " << name << '\n';
}

void CliSessions::info() {
    const auto display = engine.display();
    int programs = 0, functions = 0;
    const auto vars = engine.variables(true);
    for (auto it = vars.cbegin(); it != vars.cend(); ++it) {
        const auto definition = engine.program(it.key());
        if (definition.startsWith("<<")) ++programs;
        else if (!definition.isEmpty()) ++functions;
    }
    out << QObject::tr("Session") << " = " << (lock ? label(active) : "--fresh") << '\n'
        << QObject::tr("Stack depth") << " = " << display.value("depth").toInt() << '\n'
        << QObject::tr("Variables") << " = " << vars.size() - programs - functions << '\n'
        << QObject::tr("Programs") << " = " << programs << '\n'
        << QObject::tr("Functions") << " = " << functions << '\n'
        << QObject::tr("Observations") << " = " << display.value("observations").toInt() << '\n'
        << QObject::tr("History") << " = " << commands.lines.size() << " / " << commands.limit << '\n'
        << QObject::tr("Results") << " = " << engine.results().size() << " / " << int(defaults.resultLimit) << '\n'
        << QObject::tr("Undo") << " = " << engine.undoDepth() << '\n'
        << QObject::tr("Redo") << " = " << engine.redoDepth() << '\n'
        << QObject::tr("Angle") << " = " << engine.angleUnit() << '\n'
        << QObject::tr("Base") << " = " << display.value("base").toString() << '\n'
        << QObject::tr("Word size (bits)") << " = " << display.value("wordSize").toInt() << '\n';
}

void CliSessions::list() {
    auto all = names();
    all.prepend(QString());
    const auto title = QObject::tr("Session");
    int width = title.size();
    for (const auto &name : all) width = qMax(width, int(label(name).size()));
    const auto stack = QObject::tr("Stack depth");
    const auto vars = QObject::tr("Variables");
    out << "  " << title.leftJustified(width) << "  " << stack << "  " << vars
        << "  " << QObject::tr("Last modified") << '\n';
    for (const auto &name : all) {
        const auto dir = directory(name);
        Backend saved;
        const bool current = active == name;
        const auto &source = current ? engine : saved;
        out << (current ? "* " : "  ") << label(name).leftJustified(width) << "  ";
        QFile file(dir + "/session");
        SessionDir target(name);
        QByteArray data;
        if (target.identity().isEmpty() || (!current && (file.exists() || !name.isEmpty()) &&
            (!target.read("session", data) || !saved.restore(data)))) {
            out << QObject::tr("Session unavailable") << '\n';
            continue;
        }
        auto modified = qMax(QFileInfo(file).lastModified(), QFileInfo(dir + "/history").lastModified());
        if (!modified.isValid() && !name.isEmpty()) modified = QFileInfo(dir).lastModified();
        out << QString::number(source.display().value("depth").toInt()).rightJustified(stack.size()) << "  "
            << QString::number(source.variables().size()).rightJustified(vars.size()) << "  "
            << (modified.isValid() ? modified.toString("yyyy-MM-dd HH:mm") : "-") << '\n';
    }
}

void CliSessions::help(QTextStream &out) {
    out << "/session                     " << QObject::tr("Show session details") << '\n'
        << "/session list                " << QObject::tr("List sessions") << '\n'
        << "/session new NAME            " << QObject::tr("Create and switch") << '\n'
        << "/session use [NAME]          " << QObject::tr("Switch to a named or unnamed session") << '\n'
        << "/session -                   " << QObject::tr("Switch to the previous session") << '\n'
        << "/session copy NAME [--full]  " << QObject::tr("Copy state. Add --full for history, results and undo/redo.") << '\n'
        << "/session rename NAME         " << QObject::tr("Rename the active session") << '\n'
        << "/session delete NAME         " << QObject::tr("Delete an inactive session after confirmation") << '\n'
        << "/session help\n";
}

QStringList CliSessions::completions(const QString &before, bool fresh) {
    if (fresh) return before == "/session" ? QStringList{"help"} : QStringList{};
    if (before == "/session") return {"list", "new", "use", "-", "copy", "rename", "delete", "help"};
    if (before == "/session use" || before == "/session delete") return names();
    if (before.startsWith("/session copy ") && before.count(' ') == 2) return {"--full"};
    return {};
}

bool CliSessions::manage(const QString &arguments, const Startup &startup) {
    const auto words = arguments.split(' ', Qt::SkipEmptyParts);
    const auto action = words.value(0);
    const auto name = words.value(1);
    if (words.isEmpty()) info();
    else if (arguments == "help") help(out);
    else if (!lock) return fail(QObject::tr("Session management unavailable with --fresh"));
    else if (arguments == "list") list();
    else if (arguments == "-") {
        if (!previous) return fail(QObject::tr("No previous session"));
        const auto target = *previous;
        return change(target, false, startup);
    } else if (arguments == "use") return change({}, false, startup);
    else if (words.size() != 2 && !(action == "copy" && words.size() == 3 && words.last() == "--full"))
        return fail(QObject::tr("Invalid command. Try /session help."));
    else if (!validName(name) || !safe(name)) return fail(QObject::tr("Invalid session name") + ": " + name);
    else if (action == "new" || action == "use") return change(name, action == "new", startup);
    else if (action == "delete") {
        if (name == active) return fail(QObject::tr("Session already active"));
        remove(name);
    } else if (action == "copy" || action == "rename") {
        if (action == "rename" && active.isEmpty()) return fail(QObject::tr("Cannot rename the unnamed session"));
        if (name == active || QFileInfo::exists(directory(name)))
            return fail(QObject::tr("Session already exists") + ": " + name);
        auto guard = acquire(name);
        if (!guard || !persist() || !owned(*guard)) return false;
        if (action == "copy") {
            const bool full = words.size() == 3;
            if (create(name, full ? lastState : engine.save(), full ? commands.lines : QList<QByteArray>{},
                       full ? commands.modes : QStringList{}))
                out << QObject::tr("Created session") << " " << name << '\n';
        } else {
            warnDefault(active);
            if (!safe(name) || openedIdentity != SessionDir(active).identity() ||
                !moveSession(active, name))
                return fail(QObject::tr("Cannot rename session") + ": " + active);
            active = name;
            lock = std::move(guard);
            out << QObject::tr("Renamed session") << " " << name << '\n';
        }
    } else return fail(QObject::tr("Invalid command. Try /session help."));
    return false;
}
