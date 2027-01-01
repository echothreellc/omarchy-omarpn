#include "knowledge.h"
#include "terminalinput.h"
#include "terminal.h"
#include "decimal.h"
#include <QDir>
#include <QRegularExpression>

namespace Terminal {
const QStringList &slashCommands(bool continuing) {
    static const QStringList commands{"/ask", "/config", "/export", "/full", "/help", "/history", "/import", "/llm", "/quit", "/results", "/run", "/session", "/mode"};
    static const QStringList draft{"/back", "/cancel", "/show"};
    return continuing ? draft : commands;
}

QString modeDescription(const QString &name) {
    if (name == "alg") return QObject::tr("Algebraic · sqrt(25)");
    if (name == "fun") return QObject::tr("Functional · Sqrt[25]");
    if (name == "rpn") return QObject::tr("Postfix · 25 sqrt");
    return {};
}

bool completionNeedsSpace(const QString &completed) {
    const auto line = completed.simplified();
    if (line.endsWith('(') || line.endsWith('[')) return false;
    if (!line.startsWith('/')) return true; // Separate successive RPN tokens.
    if (!line.contains(' ')) return slashCommands(false).contains(line) && line != "/quit";
    const auto parent = line.section(' ', 0, -2);
    if (parent == "/config set" || parent == "/import" || parent == "/export" ||
        parent == "/export object" || parent == "/session copy") return true;
    static const QStringList branches{
        "/config set", "/config get", "/config unset", "/session new", "/session use",
        "/session copy", "/session rename", "/session delete", "/llm inspect",
        "/llm capabilities", "/llm retrieval", "/llm retrieval test"
    };
    return branches.contains(line);
}

bool isSlashCommand(const QString &line) {
    return line.startsWith('/') && line.size() > 1 && line[1].isLetter();
}

qsizetype fileArgument(const QString &line) {
    // The final path may contain spaces. Named exports and session imports
    // consume one additional word before the path.
    static const QRegularExpression pattern(
        R"(^[ \t]*(?:/run|/(?:import|export)\s+(?:matrix|vector|stats)|/import\s+object|/export\s+session|(?:/export\s+object|/import\s+session)\s+\S+)\s+)");
    return pattern.match(line).capturedEnd();
}

CommandHelp paletteHelp(const Backend &engine, const QString &topic) {
    const auto source = engine.program(topic);
    if (!source.isEmpty())
        return {topic, {}, source.startsWith('\'') ? QObject::tr("Saved function") : QObject::tr("Saved program")};
    if (topic == "/session") return {topic, {}, QObject::tr("Manage sessions")};
    const auto entry = commandHelp(topic);
    return entry.usage.isEmpty() ? Knowledge::help(topic) : entry;
}

static bool helpContains(const Backend &engine, const QString &topic, const QString &query) {
    const auto entry = paletteHelp(engine, topic);
    return entry.note.contains(query, Qt::CaseInsensitive) ||
           entry.usage.contains(query, Qt::CaseInsensitive) ||
           entry.example.contains(query, Qt::CaseInsensitive);
}

// Keep the original order within each tier and insert the canonical spelling.
static QStringList ranked(const Backend &engine,
                          const QStringList &choices, const QString &query, bool help = false) {
    if (query.isEmpty()) return choices;
    QStringList exact, prefixes, names, descriptions;
    for (const auto &name : choices) {
        const auto pos = name.indexOf(query, 0, Qt::CaseInsensitive);
        if (name == query) exact.prepend(name);
        else if (pos == 0 && name.size() == query.size()) exact.append(name);
        else if (pos == 0) prefixes.append(name);
        else if (pos > 0) names.append(name);
        else if (help && helpContains(engine, name, query))
            descriptions.append(name);
    }
    return exact + prefixes + names + descriptions;
}

QStringList commandMatches(const Backend &engine, const QString &prefix, bool continuing) {
    const auto commands = slashCommands(continuing);
    if (prefix.size() <= 1) return commands;
    QStringList names;
    for (const auto &command : commands) names.append(command.mid(1));
    auto matches = ranked(engine, names, prefix.mid(1));
    for (auto &name : matches) name.prepend('/');
    return matches;
}

static Completion runFiles(const Backend &engine, const QString &left, qsizetype pathStart) {
    // File commands take the rest of the line verbatim, including spaces in names.
    const auto start = qMax(pathStart, left.lastIndexOf('/') + 1);
    auto directory = left.mid(pathStart, start - pathStart);
    if (directory.startsWith("~/")) directory.replace(0, 1, QDir::homePath());
    const auto prefix = left.mid(start);
    QDir::Filters filters = QDir::Dirs | QDir::Files | QDir::Readable | QDir::NoDotAndDotDot;
    if (prefix.startsWith('.')) filters |= QDir::Hidden;
    const auto entries = QDir(directory).entryInfoList(filters, QDir::DirsFirst | QDir::Name);
    QStringList matches;
    static const QRegularExpression controls(R"([\p{Cc}\p{Cf}])");
    for (const auto &entry : entries) {
        auto name = entry.fileName();
        if (name.trimmed() != name) continue;
        // Names are also printed directly by libedit. Never emit terminal controls.
        if (name.contains(controls)) continue;
        if (entry.isDir()) name += '/';
        matches.append(name);
    }
    return {start, prefix.size(), ranked(engine, matches, prefix), true};
}

static bool expressionInput(const QString &line, Mode mode) {
    const auto text = line.trimmed();
    if (mode == Mode::Rpn) return text.startsWith('\'') && text.count('\'') == 1;
    return !text.startsWith('/') && !text.startsWith('!');
}

static QStringList expressionWords(const Backend &engine, Mode mode) {
    const bool fun = mode == Mode::Functional;
    const auto syntax = fun ? Backend::Syntax::Functional : Backend::Syntax::Algebraic;
    QStringList words = fun ? QStringList{"Pi", "E"} : QStringList{"pi", "tau", "phi", "euler"};
    for (const auto &name : Backend::algebraFunctions(syntax)) words << name + (fun ? "[" : "(");
    for (const auto &key : engine.variables(true).keys()) words << key;
    return words;
}

Completion completeInteractive(const Backend &engine, const QString &left, bool continuing, bool freshSession, Mode mode) {
    if (expressionInput(left, mode)) {
        static const QRegularExpression name("[a-zA-Z][a-zA-Z_0-9]*$");
        const auto match = name.match(left);
        if (!match.hasMatch()) return {left.size(), 0, {}};
        if (mode == Mode::Rpn && match.capturedStart() == left.indexOf('\'') + 1) {
            const auto quoted = complete(engine, left, continuing);
            if (!quoted.candidates.isEmpty()) return quoted;
        }
        const auto prefix = match.captured();
        QStringList choices;
        for (const auto &word : expressionWords(engine, mode))
            if (word.startsWith(prefix)) choices << word;
        return {match.capturedStart(), prefix.size(), choices};
    }
    if (!continuing) {
        const auto path = fileArgument(left);
        if (path >= 0) return runFiles(engine, left, path);
        static const QRegularExpression help(R"(^[ \t]*/help[ \t]+)");
        const auto topic = help.match(left).capturedEnd();
        if (topic >= 0) {
            const auto query = left.mid(topic);
            auto words = complete(engine, "/help ", false).candidates;
            if (mode == Mode::Functional) words += Backend::algebraFunctions(Backend::Syntax::Functional);
            return {topic, query.size(), ranked(engine, words, query, true)};
        }
    }
    const auto start = left.lastIndexOf(' ') + 1;
    const auto before = left.left(start).simplified();
    const auto query = left.mid(start);
    if (before.isEmpty() && query.startsWith('/'))
        return {start, query.size(), commandMatches(engine, query, continuing)};
    if (!continuing && before == "/mode")
        return {start, query.size(), ranked(engine, entryModes.keys(), query)};
    if (!continuing && before == "/llm")
        return {start, query.size(), ranked(engine, {"status", "usage", "models", "test", "capabilities", "inspect", "retrieval"}, query)};
    if (!continuing && before == "/llm retrieval")
        return {start, query.size(), ranked(engine, {"status", "build", "rebuild", "clear", "probe", "verify", "repair", "prune", "test"}, query)};
    if (!continuing && before == "/llm inspect")
        return {start, query.size(), ranked(engine, {"on", "off"}, query)};
    if (!continuing && before == "/llm capabilities")
        return {start, query.size(), ranked(engine, {"test"}, query)};
    if (!continuing && before == "/full")
        return {start, query.size(), ranked(engine, complete(engine, "/full ", false).candidates, query)};
    if (!continuing && (before == "/import" || before == "/export" || before == "/export object")) {
        QStringList words{"matrix", "vector", "stats", "object", "session"};
        if (before == "/export object") words = engine.variables().keys();
        if (freshSession && before == "/import") words.removeAll("session");
        return {start, query.size(), ranked(engine, words, query)};
    }
    if (!continuing && before.section(' ', 0, 0) == "/config") {
        QStringList words;
        if (before == "/config") words = {"get", "set", "unset", "list", "reset", "reload", "path", "help"};
        else if (before == "/config get" || before == "/config set" || before == "/config unset") {
            words = Config::registry().keys();
            // Keep existing infix completions unambiguous within ordinary settings.
            if (!query.isEmpty() && !query.startsWith("l", Qt::CaseInsensitive)) {
                auto ordinary = words;
                ordinary.removeIf([](const QString &key) { return key.startsWith("llm_"); });
                if (!ordinary.filter(query, Qt::CaseInsensitive).isEmpty()) words = ordinary;
            }
        } else if (before.startsWith("/config set ") && before.count(' ') == 2) {
            const auto key = before.section(' ', 2);
            words = key == "default_session" && !freshSession ? CliSessions::names() : Config::registry().value(key).values();
        }
        return {start, query.size(), ranked(engine, words, query)};
    }
    if (before.section(' ', 0, 0) == "/session")
        return {start, query.size(), ranked(engine, CliSessions::completions(before, freshSession), query)};
    if (isSlashCommand(before)) return {start, query.size(), {}};
    return complete(engine, left, continuing);
}

Completion complete(const Backend &engine, const QString &left, bool continuing) {
    const auto start = left.lastIndexOf(' ') + 1;
    const auto before = left.left(start).simplified();
    const auto prefix = left.mid(start);
    QStringList matches;
    auto offer = [&](const QString &candidate) {
        if (candidate.startsWith(prefix)) matches.append(candidate);
    };
    if (continuing && before.isEmpty() && prefix.startsWith('/')) {
        for (const auto &word : slashCommands(true)) offer(word);
        return {start, prefix.size(), matches};
    }
    if (before.section(' ', 0, 0) == "/session" || before.section(' ', 0, 0) == "/run")
        return {start, prefix.size(), {}};
    if (before == "/full") {
        for (const auto &target : {"regs", "results", "stack", "vars"}) offer(target);
        return {start, prefix.size(), matches};
    }
    const auto separator = prefix.indexOf('_');
    if (separator > 0 && !prefix.front().isLetter() && !prefix.startsWith("'")) {
        const auto number = prefix.left(separator + 1);
        for (const auto &symbol : Decimal::unitSymbols()) offer(number + symbol);
    } else if (prefix.startsWith("'")) {
        for (const auto &name : engine.variables(true).keys()) offer("'" + name + "'");
    } else {
        static const QStringList commands = Backend::operations + Backend::statisticsKeys + Backend::variableActions + Backend::reports + Backend::controlWords;
        for (const auto &command : commands) offer(command);
        if (before.contains('{')) {
            const auto words = Backend::tokenize(before, false);
            if (words.count("{") > words.count("}"))
                for (const auto &flag : Backend::inputFlags) offer(flag);
        }
        const bool topic = before == "/help";
        for (const auto &name : engine.variables(true).keys())
            if (!topic || !engine.program(name).isEmpty()) offer(name);
        if ((before.isEmpty() && !continuing) || topic) {
            for (const auto &command : slashCommands(false)) offer(command);
            if (topic) for (const auto &command : slashCommands(true)) offer(command);
        }
    }
    matches.removeDuplicates();
    matches.sort();
    // Keep established commands first for descriptive matches such as "square root".
    if (before == "/help")
        for (const auto &id : Knowledge::topics()) offer(id);
    return {start, prefix.size(), matches};
}

bool incomplete(const QString &line) {
    if (line.contains('{') || line.contains('[')) {
        const auto raw = Backend::tokenize(line, false);
        // The tokenizer groups each array and leaves quoted brackets alone.
        for (const auto &token : raw)
            if (token.startsWith('[') && token.count('[') > token.count(']')) return true;
        if (raw.count("{") > raw.count("}")) return true;
    }
    if (!line.contains("<<") && !line.contains("«")) return false;
    const auto words = Backend::tokenize(line);
    int depth = 0;
    for (qsizetype i = 0; i < words.size(); ++i) {
        const auto &word = words[i];
        if (word == "<<" || word == "«") ++depth;
        if (word == ">>" || word == "»") {
            if (--depth < 0) return false;
        }
    }
    return depth > 0;
}

QList<Span> classify(const Backend &engine, const QString &line, Mode mode) {
    if (expressionInput(line, mode)) {
        static const QRegularExpression token(
            R"([a-zA-Z][a-zA-Z_0-9]*|(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?|\S)");
        const auto words = expressionWords(engine, mode);
        QList<Span> spans;
        auto matches = token.globalMatch(line);
        while (matches.hasNext()) {
            const auto match = matches.next();
            const auto word = match.captured();
            const auto role = word.front().isDigit() || word.startsWith('.') ? Role::Number
                : words.contains(word + (mode == Mode::Functional ? "[" : "(")) ||
                  QString("+-*/^(),'").contains(word) ||
                  (mode == Mode::Functional && QString("[]").contains(word)) ? Role::Command
                : words.contains(word) ? Role::Name : Role::Invalid;
            spans.append({match.capturedStart(), word.size(), role});
        }
        return spans;
    }
    static const QStringList commands = Backend::operations + Backend::controlWords +
        Backend::reports + Backend::variableActions + Backend::statisticsKeys +
        QStringList{"{", "}", "<<", ">>", "«", "»", "->", "→"} +
        slashCommands(false) + slashCommands(true);
    static const QRegularExpression name("^[a-zA-Z][a-zA-Z0-9_]*$");
    QList<Span> result;
    const auto path = fileArgument(line);
    if (path >= 0) {
        const auto command = line.indexOf('/');
        const auto length = line.mid(command).simplified().section(' ', 0, 0).size();
        result.append({command, length, Role::Command});
        auto argument = command + length;
        while (argument < line.size() && line[argument].isSpace()) ++argument;
        if (argument < line.size())
            result.append({argument, line.size() - argument, Role::Name});
        return result;
    }
    int wordBase = 0;
    QList<int> enclosingBases;
    qsizetype offset = 0;
    const auto words = Backend::tokenize(line, false);
    for (const auto &token : words) {
        const auto start = line.indexOf(token, offset);
        offset = start + token.size();
        if (commands.contains(token)) {
            // Preview base changes locally inside a program definition.
            if (token == "<<" || token == "«") enclosingBases.append(wordBase);
            else if ((token == ">>" || token == "»") && !enclosingBases.isEmpty())
                wordBase = enclosingBases.takeLast();
            else if (const int base = Backend::commandBase(token)) wordBase = base;
            result.append({start, token.size(), Role::Command});
        } else if (token.startsWith("fun'")) {
            result.append({start, token.size(), engine.validLiteral(token) ? Role::Name : Role::Invalid});
        } else if (token.startsWith('"') || token.startsWith("'")) {
            // An unfinished quote can contain spaces and command names.
            if (token.size() == 1 || !token.endsWith(token.front())) {
                result.append({start, line.size() - start, Role::Name});
                return result;
            }
            result.append({start, token.size(), Role::Name});
        } else if (token == "α" || name.match(token).hasMatch()) result.append({start, token.size(), Role::Name});
        else if (token.startsWith('!')) result.append({start, token.size(), Role::Number});
        else {
            const bool valid = engine.validLiteral(token, wordBase);
            const auto split = token.indexOf('_');
            if (split > 0 && !token.startsWith('[') && !token.startsWith('#') &&
                (valid || engine.validLiteral(token.left(split)))) {
                result.append({start, split, Role::Number});
                result.append({start + split, token.size() - split, valid ? Role::Unit : Role::Invalid});
            } else result.append({start, token.size(), valid ? Role::Number : Role::Invalid});
        }
    }
    return result;
}

// HP 48G/GX Pocket Guide, alpha keyboard and pp. 38–39. A plane
// is needed for WAIT. KEY strips it to identify the physical key.
int keyCode(unsigned char c) {
    if (c >= '0' && c <= '9') {
        static constexpr int digits[]{92, 82, 83, 84, 72, 73, 74, 62, 63, 64};
        return digits[c - '0'] * 10 + 1;
    }
    const bool lower = c >= 'a' && c <= 'z';
    if (lower || (c >= 'A' && c <= 'Z')) {
        const int i = c - (lower ? 'a' : 'A');
        const int position = i < 24 ? (1 + i / 6) * 10 + 1 + i % 6 : 52 + i - 24;
        return position * 10 + (lower ? 5 : 4);
    }
    switch (c) {
    case '\r': case '\n': return 511;
    case '\b': case 127: return 551;
    case '/': return 651;
    case '*': return 751;
    case '-': return 851;
    case '.': return 931;
    case ' ': return 941;
    case '+': return 951;
    case 3: case 4: case 7: return -1;
    default: return 0;
    }
}
}
