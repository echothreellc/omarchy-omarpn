#include "terminal.h"
#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace Terminal {
static QString configDirectory() {
    QString root = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (!QDir::isAbsolutePath(root)) root = QDir::homePath() + "/.config";
    return root + "/omarpn-cli";
}

bool Config::assign(const QString &key, const QString &value) {
    bool ok;
    const int n = value.toInt(&ok);
    const auto within = [&](int max) { return ok && n >= 1 && n <= max; };
    if (key == "stack_depth" && within(100)) stackDepth = n;
    else if (key == "precision" && within(20)) precision = n;
    else if (key == "history_size" && within(10000)) historySize = n;
    else if (key == "undo_size" && within(255)) defaults.undoLimit = n;
    else if (key == "results_size" && within(255)) defaults.resultLimit = n;
    else if (key == "word_size" && within(64)) defaults.wordSize = n;
    else if (key == "angle" && (value == "deg" || value == "rad" || value == "grad"))
        defaults.angle = value == "deg" ? Backend::Angle::Degrees
                       : value == "rad" ? Backend::Angle::Radians : Backend::Angle::Grads;
    else if (key == "base") {
        static const QMap<QString, int> bases{{"bin", 2}, {"oct", 8}, {"dec", 10}, {"hex", 16}};
        if (!bases.contains(value)) return false;
        defaults.base = bases.value(value);
    } else if (key == "color" && (value == "auto" || value == "never" || value == "always")) color = value;
    else if (key == "highlight" && (value == "on" || value == "off")) highlight = value == "on";
    else if (key == "prompt") {
        static const QRegularExpression format(
            R"(\A(?:[^{}\p{Cc}\p{Zl}\p{Zp}]|\{(?:session|angle|base|depth|word_size)\})+\z)");
        if (!format.match(value).hasMatch()) return false;
        prompt = value;
    } else if (key == "default_session" && CliSessions::validName(value)) session = value;
    else return false;
    return true;
}

void Config::load(QTextStream &errors) {
    QFile file(configDirectory() + "/config");
    if (!file.exists()) return;
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        errors << file.fileName() << ": " << file.errorString() << Qt::endl;
        return;
    }
    QTextStream input(&file);
    QString line;
    int number = 0;
    while (input.readLineInto(&line)) {
        ++number;
        line = line.section('#', 0, 0).trimmed();
        if (line.isEmpty()) continue;
        const auto split = line.indexOf('=');
        if (split <= 0 || !assign(line.left(split).trimmed(), line.mid(split + 1).trimmed()))
            errors << file.fileName() << ':' << number << ": "
                   << QObject::tr("Invalid setting") << ": " << line.remove(QRegularExpression(R"(\p{Cc})")) << Qt::endl;
    }
}

void Config::apply(Backend &engine, QString &name, bool fresh) const {
    if (!fresh && name.isEmpty()) name = session;
    engine.startSession(defaults);
    engine.configure("significant", precision);
}

bool Config::colorsEnabled(bool noColor) const {
    const auto term = qgetenv("TERM");
    return !noColor && qgetenv("NO_COLOR").isEmpty() && color != "never" && term != "dumb"
        && (!term.isEmpty() || color == "always");
}

CommandHelp lookupHelp(const Backend &engine, const QString &topic) {
    const auto source = engine.program(topic);
    if (!source.isEmpty()) return {topic + " = " + source, {}};
    return commandHelp(topic);
}

Evaluation evaluate(Backend &target, const QString &line, bool record) {
    Evaluation result;
    const auto tokens = Backend::tokenize(line);
    for (int i = 0; i < tokens.size(); ++i) {
        const auto &token = tokens[i];
        if (i == tokens.size() - 1 && Backend::reports.contains(token)) {
            result.report = token;
            break;
        }
        const int start = i;
        const auto step = target.instruction(tokens, i);
        target.press(step.action, step.payload);
        if (!target.error().isEmpty()) {
            result.completed = tokens.mid(0, start).join(' ');
            result.token = token;
            result.error = target.error();
            return result;
        }
    }
    if (record) {
        // Reports may follow a calculation. Only record the expression itself.
        const auto expression = tokens.mid(0, tokens.size() - !result.report.isEmpty());
        static const QStringList controls = QString(
            "msgbox disp cllcd freeze undo redo clear drop dup enter swap over pick roll result lastx lastarg sto purg define "
            "stoA stoB stoC stoD stoE stoF deg rad grad bin oct dec hex stws sig+ clsig stosig colsig xcol ycol bestfit"
        ).split(' ');
        if (!expression.isEmpty() && !controls.contains(expression.last()) && !Backend::fitModels.contains(expression.last()))
            target.recordResult(expression.join(' '));
    }
    return result;
}

Evaluation runScript(Backend &target, const QString &path, bool record) {
    Evaluation result;
    QFile script(path);
    if (!script.open(QIODevice::ReadOnly | QIODevice::Text))
        return {{}, {}, script.errorString(), path};
    QTextStream lines(&script);
    qsizetype lineNumber = 0, firstLine = 0;
    QStringList pending;
    int depth = 0;
    QString line;
    auto flush = [&] {
        result = evaluate(target, pending.join(' '), record);
        if (!result.ok()) {
            result.path = path;
            result.line = firstLine;
        }
        pending.clear();
        depth = 0;
    };
    while (lines.readLineInto(&line)) {
        ++lineNumber;
        if (lineNumber == 1 && line.startsWith("#!")) continue;
        // A bare # starts a comment. #FFh and other word literals are operands.
        for (const auto &word : Backend::tokenize(line, false)) {
            if (word == "#") break;
            if (pending.isEmpty()) firstLine = lineNumber;
            pending.append(word);
            if (word == "<<" || word == "«" || word == "{") ++depth;
            if (word == ">>" || word == "»" || word == "}") --depth;
        }
        if (depth > 0 || pending.isEmpty()) continue;
        flush();
        if (!result.ok()) return result;
    }
    if (script.error() != QFileDevice::NoError)
        return {{}, {}, script.errorString(), path};
    if (!pending.isEmpty()) flush();
    return result;
}

Workspace::Workspace(Backend &engine, const Config &config, QTextStream &output, QTextStream &errors,
                     bool enableStartup, bool full)
    : sessions(engine, config.defaults, config.historySize, config.session, output, errors),
      engine(engine), enableStartup(enableStartup), full(full) {}

Evaluation Workspace::startup(Backend &target) const {
    const auto path = configDirectory() + "/startup.rpn";
    if (!enableStartup || !QFileInfo::exists(path)) return {};
    const auto before = target.save();
    const auto checkpoint = target.saveWithHistory();
    auto result = runScript(target, path);
    // Reapplying identical definitions must not displace undo or erase redo.
    if (!result.ok() || target.save() == before) target.restore(checkpoint);
    return result;
}

Reply Workspace::idle(IdleKey key) {
    Reply reply;
    if (!engine.hasX()) return reply;
    engine.resetProgramDisplay();
    const QString action = key == IdleKey::Enter ? "enter" : "back";
    engine.press(action);
    if (!engine.error().isEmpty()) {
        reply.evaluation.token = action;
        reply.evaluation.error = engine.error();
    }
    reply.action = Action::Display;
    reply.stored = full;
    sessions.persist();
    return reply;
}

Reply Workspace::submit(QString line) {
    Reply reply;
    line = line.trimmed();
    if (line.isEmpty()) return reply;
    engine.resetProgramDisplay();
    reply.stored = full;
    const auto &commands = sessions.history();
    auto fail = [&](const QString &error) {
        reply.evaluation.error = error;
        return reply;
    };
    if (line.startsWith('!') && line.size() > 1 && !line[1].isSpace()) {
        const auto match = commands.lookup(line.mid(1).toUtf8());
        if (match.isEmpty()) return fail(line + ": " + QObject::tr("History entry not found"));
        line = QString::fromUtf8(match);
        if (onExpansion) onExpansion(line);
    }
    const auto command = line.simplified().section(' ', 0, 0);
    const auto argument = line.simplified().section(' ', 1);
    if (line == "/quit") {
        reply.action = Action::Quit;
    } else if (command == "/session") {
        const bool changed = sessions.manage(argument, [&](Backend &target) {
            reply.evaluation = startup(target);
            return reply.evaluation.ok();
        });
        if (changed) {
            reply.action = Action::Display;
            reply.evaluation.report.clear();
        }
    } else if (command == "/full" && argument != "results") {
        reply.stored = true;
        if (argument == "stack" || argument == "regs" || argument == "vars") {
            reply.evaluation.report = argument;
        } else {
            reply.level = argument.isEmpty() ? 1 : argument.toInt();
            const auto depth = engine.display().value("depth").toInt();
            if (reply.level < 1 || (depth && reply.level > depth)) return fail(QObject::tr("Invalid stack level"));
            reply.evaluation.report = "stack";
        }
        reply.action = Action::Display;
    } else if (command == "/results" || command == "/full") {
        const auto query = command == "/full" ? QString() : argument;
        bool numeric;
        const int count = query.toInt(&numeric);
        if (numeric && count < 0) return fail("/results [N | text]");
        if (numeric && !count) return reply;
        reply.stored = full || command == "/full";
        const auto rows = engine.results(reply.stored);
        for (int i = numeric ? qMax(0, int(rows.size()) - count) : 0; i < rows.size(); ++i) {
            const auto &row = rows[i];
            if (numeric || row.expression.contains(query, Qt::CaseInsensitive)) reply.results.append(row);
        }
        reply.action = Action::Results;
    } else if (command == "/history") {
        bool ok = true;
        const int count = line == "/history" ? commands.limit : argument.toInt(&ok);
        if (!ok || count < 0) return fail("/history [N]");
        reply.historyStart = qMax(0, int(commands.lines.size()) - count);
        reply.action = Action::History;
    } else {
        sessions.remember(line.toUtf8());
        if (command == "/help") {
            reply.action = Action::Help;
            reply.topic = argument;
        } else if (command == "/run") {
            auto path = line.mid(4).trimmed();
            if (path.isEmpty()) {
                reply.evaluation.error = "/run PATH";
            } else {
                if (path.startsWith("~/")) path.replace(0, 1, QDir::homePath());
                const auto before = engine.saveWithHistory();
                reply.evaluation = runScript(engine, path, true);
                if (!reply.evaluation.ok()) engine.restore(before);
                else reply.action = Action::Display;
            }
        } else {
            reply.evaluation = evaluate(engine, line, true);
            reply.action = Action::Display;
        }
        sessions.persist();
    }
    return reply;
}
}
