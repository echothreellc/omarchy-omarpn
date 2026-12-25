#include "clisessions.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <algorithm>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

QByteArray History::lookup(const QByteArray &query) const {
    if (query == "!") return lines.value(lines.size() - 1);
    if (query.isEmpty()) return {};
    if (query.front() == '-' || (query.front() >= '0' && query.front() <= '9')) {
        const bool relative = query.front() == '-';
        bool ok;
        const auto n = query.mid(relative ? 1 : 0).toULongLong(&ok);
        const auto size = quint64(lines.size());
        if (!ok || !n) return {};
        if (relative) return n <= size ? lines.at(size - n) : QByteArray();
        return n >= first && n - first < size ? lines.at(n - first) : QByteArray();
    }
    const bool contains = query.startsWith('?');
    if (contains && (query.size() < 3 || !query.endsWith('?'))) return {};
    const auto text = contains ? query.sliced(1, query.size() - 2) : query;
    for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
        if (contains ? it->contains(text) : it->startsWith(text)) return *it;
    }
    return {};
}

void History::append(const QByteArray &command) {
    lines.append(command);
    if (lines.size() > limit) {
        lines.removeFirst();
        ++first;
    }
}

namespace {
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
#endif
        }
        return token;
    }

    QByteArray identity() const {
        const auto dir = stamp(), state = stamp("session"), history = stamp("history");
        if (dir.isEmpty() || state.isEmpty() || history.isEmpty()) return {};
        return dir + '/' + state + '/' + history;
    }

    bool read(const char *file, QByteArray &bytes) const {
        const int handle = ::openat(fd, file, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (handle < 0) return false;
        QFile input;
        if (!input.open(handle, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
            ::close(handle);
            return false;
        }
        struct stat info{};
        if (::fstat(handle, &info) || !S_ISREG(info.st_mode)) return false;
        bytes = input.readAll();
        return input.error() == QFileDevice::NoError;
    }
};

bool safe(const QString &name) {
    if ((!name.isEmpty() && !CliSessions::validName(name)) || QFileInfo(stateDirectory()).isSymLink()) return false;
    const auto dir = directory(name);
    if (!name.isEmpty() && (QFileInfo(root()).isSymLink() || QFileInfo(dir).isSymLink())) return false;
    for (const auto &file : {"/session", "/history"}) {
        const QFileInfo info(dir + file);
        if (info.isSymLink() || (info.exists() && !info.isFile())) return false;
    }
    return true;
}

bool recentCommands(const QString &path, History &history) {
    QFile file(path);
    if (!file.exists()) return true;
    if (file.open(QIODevice::ReadOnly)) {
        while (!file.atEnd()) {
            const auto line = file.readLine().trimmed();
            // Ignore the numbering header written by the previous CLI.
            if (history.lines.isEmpty() && line.startsWith("#omarpn-history ") &&
                line.mid(16).toULongLong()) continue;
            if (!line.isEmpty()) history.append(line);
        }
    }
    history.first = 1;
    return file.isOpen() && file.error() == QFileDevice::NoError;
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
    auto guard = std::make_unique<QLockFile>(stateDirectory() + "/.session-" + name + ".lock");
    guard->setStaleLockTime(0);
    if (!guard->tryLock()) {
        lockBusy = guard->error() == QLockFile::LockFailedError;
        fail(label(name) + ": " + (lockBusy
            ? QObject::tr("Session already open in another terminal") : QObject::tr("Cannot lock session")));
        return {};
    }
    return guard;
}

bool CliSessions::load(const QString &name, Backend &candidate, History &history) {
    const auto dir = directory(name);
    if (!safe(name) || !QFileInfo(dir).isDir()) return fail(QObject::tr("Session unavailable") + ": " + label(name));
    candidate.startSession(defaults);
    QFile file(dir + "/session");
    if (!file.exists() && (!name.isEmpty() || QFileInfo::exists(dir + "/history")))
        return fail(QObject::tr("Incomplete session") + ": " + label(name));
    if (file.exists() && (!file.open(QIODevice::ReadOnly) || !candidate.restore(file.readAll()) ||
                          file.error() != QFileDevice::NoError))
        return fail(QObject::tr("Cannot read session") + ": " + file.fileName());
    if (!recentCommands(dir + "/history", history))
        return fail(QObject::tr("Cannot read session") + ": " + dir + "/history");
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
    const auto before = SessionDir(name).identity();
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
        if (!safe(name) || !lock->isLocked()) return fail(QObject::tr("Session unavailable"));
        Backend initial;
        initial.startSession(defaults);
        if (missing) {
            if (!create(name, initial.saveWithHistory(), {})) return false;
        } else {
            if (before.isEmpty() || before != SessionDir(name).identity()) return fail(QObject::tr("Session unavailable"));
            QFile file(dir + "/session");
            const auto bytes = initial.saveWithHistory();
            if (!file.open(QIODevice::NewOnly | QIODevice::WriteOnly, QFile::ReadOwner | QFile::WriteOwner) ||
                file.write(bytes) != bytes.size() || !file.flush()) return fail(QObject::tr("Cannot save session"));
        }
    }
    if (!load(name, engine, commands)) return false;
    active = name;
    lastState = engine.saveWithHistory();
    if (onReset) onReset(commands);
    return true;
}

bool CliSessions::persist() {
    if (!lock) return true;
    const auto dir = directory(active);
    if (!safe(active)) return fail(QObject::tr("Session unavailable") + ": " + label(active));
    const auto data = engine.saveWithHistory();
    if (data != lastState || (!pending.isEmpty() && !QFileInfo::exists(dir + "/session"))) {
        if (!savePrivate(dir + "/session", data)) return fail(QObject::tr("Cannot save session") + ": " + dir);
        lastState = data;
    }
    if (!pending.isEmpty()) {
        // Older CLI versions can still append history under the file lock.
        const auto path = dir + "/history";
        QLockFile guard(path + ".lock");
        History saved(commands.limit);
        if (!guard.tryLock(100) || !recentCommands(path, saved))
            return fail(QObject::tr("Cannot save session") + ": " + path);
        for (const auto &line : pending)
            if (saved.lines.isEmpty() || saved.lines.last() != line) saved.append(line);
        if (!savePrivate(path, saved.lines.join('\n') + '\n'))
            return fail(QObject::tr("Cannot save session") + ": " + path);
        pending.clear();
    }
    return true;
}

void CliSessions::remember(const QByteArray &command) {
    if (!commands.lines.isEmpty() && commands.lines.last() == command) return;
    commands.append(command);
    if (onAppend) onAppend(command);
    if (lock) {
        pending.append(command);
        if (pending.size() > commands.limit) pending.removeFirst();
    }
}

bool CliSessions::create(const QString &name, const QByteArray &data, const QList<QByteArray> &lines) {
    // Publish a complete snapshot with a single directory rename.
    if (!QDir().mkpath(root())) return fail(QObject::tr("Cannot save session") + ": " + name);
    QTemporaryDir staging(root() + "/.new-XXXXXX");
    if (!staging.isValid() || !savePrivate(staging.filePath("session"), data) ||
        (!lines.isEmpty() && !savePrivate(staging.filePath("history"), lines.join('\n') + '\n')) ||
        !QDir().rename(staging.path(), directory(name)))
        return fail(QObject::tr("Cannot save session") + ": " + name);
    staging.setAutoRemove(false);
    return true;
}

bool CliSessions::change(const QString &name, bool createNew, const Startup &startup) {
    if (active == name) return fail(QObject::tr("Session already active"));
    auto destination = acquire(name);
    if (!destination || !persist()) return false;
    Backend candidate;
    History next(commands.limit);
    if (createNew) {
        if (QFileInfo::exists(directory(name))) return fail(QObject::tr("Session already exists") + ": " + name);
        candidate.startSession(defaults);
        if (!startup(candidate) || !create(name, candidate.saveWithHistory(), {})) return false;
    } else if (!load(name, candidate, next)) return false;

    const auto data = candidate.saveWithHistory();
    if (!engine.restore(data)) return fail(QObject::tr("Cannot read session") + ": " + label(name));
    lastState = data;
    commands = std::move(next);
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
    const auto files = dir.entryList(filters);
    if (!dir.exists() || !safe(name) || !dir.isReadable() ||
        std::any_of(files.cbegin(), files.cend(), [](const QString &f) { return f != "session" && f != "history"; })) {
        fail(QObject::tr("Session unavailable") + ": " + name);
        return;
    }
    warnDefault(name);
    // Keep the target locked during confirmation and revalidate before removing files.
    if (!confirmDelete || !confirmDelete(name)) return;
    dir.refresh();
    if (!guard->isLocked() || active == name || !safe(name) || !dir.exists() ||
        !dir.isReadable() || dir.entryList(filters) != files) {
        fail(QObject::tr("Session unavailable") + ": " + name);
        return;
    }
    for (const auto &file : files) {
        if (!dir.remove(file)) {
            fail(QObject::tr("Cannot delete session") + ": " + name);
            return;
        }
    }
    if (!QDir().rmdir(dir.path())) {
        fail(QObject::tr("Cannot delete session") + ": " + name);
        return;
    }
    if (previous == name) previous.reset();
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
        if (!safe(name) || (!current && file.exists() &&
            (!file.open(QIODevice::ReadOnly) || !saved.restore(file.readAll())))) {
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
        if (!guard || !persist()) return false;
        if (action == "copy") {
            const bool full = words.size() == 3;
            if (create(name, full ? lastState : engine.save(), full ? commands.lines : QList<QByteArray>{}))
                out << QObject::tr("Created session") << " " << name << '\n';
        } else {
            warnDefault(active);
            if (!QDir().rename(directory(active), directory(name)))
                return fail(QObject::tr("Cannot rename session") + ": " + active);
            active = name;
            lock = std::move(guard);
            out << QObject::tr("Renamed session") << " " << name << '\n';
        }
    } else return fail(QObject::tr("Invalid command. Try /session help."));
    return false;
}
