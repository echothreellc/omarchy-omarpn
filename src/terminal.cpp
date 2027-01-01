#include "knowledge.h"
#include "terminal.h"
#include <algorithm>
#include <utility>
#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace Terminal {
QString configDirectory() {
    QString root = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (!QDir::isAbsolutePath(root)) root = QDir::homePath() + "/.config";
    return root + "/omarpn-cli";
}

void Config::apply(Backend &engine, QString &name, bool fresh) const {
    if (!fresh && name.isEmpty()) name = session;
    engine.startSession(defaults);
    displayOptions(engine);
}

bool Config::colorsEnabled(bool noColor) const {
    const auto term = qgetenv("TERM");
    return !noColor && qgetenv("NO_COLOR").isEmpty() && color != "never" && term != "dumb"
        && (!term.isEmpty() || color == "always");
}

QString modelCommandLabel(const QString &command) {
    if (command == "/llm status") return QObject::tr("Show local readiness and settings");
    if (command == "/llm usage") return QObject::tr("Show session requests and tokens");
    if (command == "/llm models") return QObject::tr("Fetch models from the provider");
    if (command == "/llm test") return QObject::tr("Send 2 + 2 to the solver and check its answer");
    if (command == "/llm capabilities") return QObject::tr("Show known model capabilities locally");
    if (command == "/llm inspect") return QObject::tr("Review the last captured request");
    if (command == "/llm retrieval") return QObject::tr("Manage search indexes and test queries");
    if (command == "/llm capabilities test") return QObject::tr("Contact the provider to test all configured roles");
    if (command == "/llm inspect on") return QObject::tr("Capture the next request for inspection");
    if (command == "/llm inspect off") return QObject::tr("Stop inspection and discard the report");
    if (command == "/llm retrieval status") return QObject::tr("Show local index and cache status");
    if (command == "/llm retrieval build") return QObject::tr("Index missing examples and functions");
    if (command == "/llm retrieval rebuild") return QObject::tr("Regenerate all vectors for this index");
    if (command == "/llm retrieval clear") return QObject::tr("Remove cached vectors");
    if (command == "/llm retrieval probe") return QObject::tr("Check the embedding model with a sample request");
    if (command == "/llm retrieval verify") return QObject::tr("Check the local cache without changing it");
    if (command == "/llm retrieval repair") return QObject::tr("Restore missing or damaged cache entries");
    if (command == "/llm retrieval prune") return QObject::tr("Apply cache age and size limits");
    if (command == "/llm retrieval test") return QObject::tr("Search examples and functions with your text");
    return {};
}

static QStringList questionConsentHelp() {
    return {QObject::tr("Only loopback skips confirmation. Other servers ask once per configuration and session."),
            QObject::tr("Remote HTTP sends text and any API key without encryption.")};
}

static QString modelHelp() {
    QStringList lines;
    auto group = [&](const QString &heading, const QStringList &commands, bool billable = false) {
        lines << "" << heading;
        if (billable)
            lines << QObject::tr("Charges may apply.");
        for (const auto &name : commands) {
            const auto command = "/llm " + name;
            const auto usage = name == "retrieval test" ? command + " TEXT" : command;
            lines << usage.leftJustified(26) + modelCommandLabel(command);
        }
    };
    group(QObject::tr("Local checks"), {"status", "usage", "capabilities"});
    group(QObject::tr("Public diagnostics"),
          {"models", "test", "capabilities test"}, true);
    lines << QObject::tr("Remote servers ask once per configuration and session. These commands do not authorize /ask.")
          << QObject::tr("The tests use 2 + 2. The capabilities test can make several requests.");
    group(QObject::tr("Inspection (local)"), {"inspect on", "inspect", "inspect off"});
    lines << QObject::tr("Next request only. Questions may appear on screen and in scrollback.");
    group(QObject::tr("Local search index"),
          {"retrieval status", "retrieval verify", "retrieval prune", "retrieval clear"});
    group(QObject::tr("Embedding provider"),
          {"retrieval build", "retrieval repair", "retrieval rebuild", "retrieval probe", "retrieval test"}, true);
    lines << QObject::tr("Build, repair and rebuild may send bundled examples and functions.")
          << QObject::tr("Probe sends a public sample. Index maintenance and probes share diagnostic consent.")
          << QObject::tr("Retrieval test sends TEXT to the embedding provider and shares consent with /ask.")
          << questionConsentHelp();
    lines << "" << "/help /ask";
    return lines.join('\n');
}

static QString askSteps() {
    QStringList lines{
        "", QObject::tr("Check setup and destination with /llm status."),
        QObject::tr("Install sqlite-vec if missing. Enter /ask to finish setup."),
        QObject::tr("Choose a solver, a decision model and an embedding model."),
        QObject::tr("Use semantic or hybrid retrieval."),
        "", QObject::tr("Include quantities, units and the desired result."),
        QObject::tr("Setup is local. A question can trigger several requests."),
        QObject::tr("Charges may apply."),
        QObject::tr("The provider receives your question and any revisions you submit."),
    };
    lines << questionConsentHelp() << QStringList{
        QObject::tr("Questions stay out of command history."),
        "", QObject::tr("Check the calculation and units. Edit or discard mistakes."),
        QObject::tr("Accept to put the result on the stack."), ""
    };
    return lines.join('\n');
}

CommandHelp lookupHelp(const Backend &engine, const QString &topic) {
    const auto source = engine.program(topic);
    if (!source.isEmpty()) return {topic + " = " + source, {}};
    if (Backend::algebraFunctions(Backend::Syntax::Functional).contains(topic)) {
        const auto note = QObject::tr("Use brackets and case-sensitive names. Angles are in radians.");
        if (topic == "Log") return {"Log[x]   Log[b,x]", "Log[2,8] → 3", note};
        if (topic == "Power") return {"Power[y,x]", "Power[2,3] → 8", note};
        return {topic + "[x]", topic + "[1]", note};
    }
    auto entry = commandHelp(topic);
    if (topic == "/llm") entry.note += '\n' + modelHelp();
    if (topic == "/ask") entry.note += '\n' + askSteps();
    return entry.usage.isEmpty() ? Knowledge::help(topic) : entry;
}

Evaluation evaluate(Backend &target, const QString &line, bool record, Mode sourceMode) {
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
            target.recordResult(expression.join(' '), sourceMode);
    }
    return result;
}

TestRun runCopy(const Backend &live, const Backend::DefinitionEdit &edit,
                const std::function<void(Backend &)> &attach, Backend::Observer observer) {
    Backend copy;
    if (!copy.restore(live.save())) return {QObject::tr("Cannot read session"), {}, {}};
    const auto options = live.options();
    for (auto it = options.cbegin(); it != options.cend(); ++it) copy.configure(it.key(), it.value());
    const auto error = copy.editDefinition(edit);
    if (!error.isEmpty()) return {error, {}, {}};
    if (attach) attach(copy);
    if (observer) copy.debugCall(edit.target, std::move(observer));
    else copy.press("call", edit.target);
    return {copy.error(), copy.rows(true), copy.programDisplay().visibleLines()};
}

SourceMap::SourceMap(const QString &canonical, const QString &draft, const QList<Backend::SourceRange> &sites) {
    QMap<qsizetype, qsizetype> offsets;
    const bool equation = canonical.startsWith('\'');
    const auto leading = draft.indexOf('\'');
    if (!equation) {
        QList<Backend::SourceRange> from, to;
        Backend::tokenize(canonical, true, &from);
        Backend::tokenize(draft, true, &to);
        if (from.size() != to.size()) return;
        for (int i = 0; i < from.size(); ++i) {
            offsets.insert(from[i].start, to[i].start);
            offsets.insert(from[i].end, to[i].end);
        }
    }
    QList<qsizetype> lines{0};
    for (qsizetype i = 0; i < draft.size(); ++i)
        if (draft[i] == '\n') lines.append(i + 1);
    for (const auto &site : sites) {
        const auto begin = equation ? leading + site.start : offsets.value(site.start, -1);
        const auto end = equation ? leading + site.end : offsets.value(site.end, -1);
        if (begin >= 0 && end > begin) {
            const int line = std::upper_bound(lines.cbegin(), lines.cend(), begin) - lines.cbegin();
            if (!firstOnLine.contains(line)) firstOnLine.insert(line, ranges.size());
        }
        ranges.append({begin, end});
    }
}

Backend::Observer debugger(Pause pause, Breakpoint breakpoint) {
    // Every Before event represents a new visit, even on a loop back edge.
    return [pause = std::move(pause), breakpoint = std::move(breakpoint),
            mode = Resume::Into, depth = qsizetype(0)](const Backend &engine, Backend::DebugEvent event,
                const QList<Backend::DebugFrame> &frames, const QString &error, bool caught) mutable {
        if (event == Backend::DebugEvent::Before) {
            const bool step = mode == Resume::Into ||
                (mode == Resume::Over && frames.size() <= depth) ||
                (mode == Resume::Out && frames.size() < depth);
            if (!step && !(breakpoint && breakpoint(frames.last()))) return true;
        } else if (event != Backend::DebugEvent::Error) return true;
        depth = frames.size();
        mode = pause(engine, frames, error, caught);
        return mode != Resume::Stop;
    };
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

Workspace::Workspace(Backend &engine, Config &config, QTextStream &output, QTextStream &errors,
                     bool enableStartup, bool full)
    : mode(entryModes.value(config.value("entry_mode"), Mode::Rpn)),
      preferences(config), launch(config), llm(config), output(output), errors(errors),
      sessions(engine, config.defaults, config.historySize, config.session, output, errors),
      engine(engine), enableStartup(enableStartup), full(full) {
    llm.saveApproval = [this](const QString &key, const QString &id) {
        return preferences.enabled && preferences.write(key, id, this->errors);
    };
    sessions.onRemoved = [this](const QString &name) { inactiveUsage.remove(name); };
}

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

Workspace::EditResult Workspace::editDefinition(const QString &session, const Backend::DefinitionEdit &edit) {
    if (session != sessions.name()) return {QObject::tr("Definition changed")};
    const auto error = engine.editDefinition(edit);
    return {error, error.isEmpty() && sessions.persist()};
}

quint64 Workspace::beginStory() {
    discardStory();
    if (engine.editing()) return 0;
    story.emplace(Story{Restricted::Target(engine), sessions.name(), {}, {}});
    return ++storyId;
}

void Workspace::discardStory() {
    story.reset();
}

std::optional<Restricted::Calculation> Workspace::reviewStory(quint64 id, const QStringList &tokens,
                                                             StorySource source) {
    if (!story || id != storyId || story->session != sessions.name() || !story->target.current()) return {};
    // Only local edits can replace a proposal already shown to the user.
    if ((story->calculation.has_value() || !story->rejected.isEmpty()) != (source == StorySource::Edit)) return {};
    QStringList permitted;
    if (source == StorySource::Edit)
        for (const auto &op : Restricted::functions()) permitted << op.token;
    story->calculation = Restricted::Calculation::evaluate(Restricted::Profile::Story, tokens, {},
        QDeadlineTimer::Forever, permitted, engine.degrees() ? 360 : engine.angleUnit() == "GRAD" ? 400 : 0, source == StorySource::Edit);
    story->expression = story->calculation->error() == Restricted::Error::None ? tokens.join(' ') : QString();
    return story->calculation;
}

Workspace::StoryStatus Workspace::acceptStory(quint64 id) {
    if (!story || id != storyId) return StoryStatus::Stale;
    const auto reviewed = std::exchange(story, std::nullopt);
    if (reviewed->session != sessions.name() || !reviewed->target.current()) return StoryStatus::Stale;
    if (preferences.value("llm_execution") != "session") return StoryStatus::PreviewOnly;
    if (!reviewed->calculation) return StoryStatus::Invalid;
    switch (reviewed->target.accept(*reviewed->calculation)) {
    case Restricted::Acceptance::Invalid: return StoryStatus::Invalid;
    case Restricted::Acceptance::Stale: return StoryStatus::Stale;
    case Restricted::Acceptance::Editing: return StoryStatus::Editing;
    case Restricted::Acceptance::Full: return StoryStatus::Full;
    case Restricted::Acceptance::Accepted: break;
    }
    engine.recordResult(reviewed->expression, Mode::Rpn);
    sessions.remember(reviewed->expression.toUtf8(), "RPN");
    return sessions.persist() ? StoryStatus::Accepted : StoryStatus::SaveFailed;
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

Mode Workspace::historyMode(int index, Mode fallback) const {
    return entryModes.value(sessions.history().modes.value(index).toLower(), fallback);
}

QString Workspace::modeLabel() const {
    return entryModes.key(mode).toUpper();
}

Reply Workspace::submit(QString line, std::optional<Mode> recalled) {
    // A history entry selects the parser for this line. Only /mode changes the prompt default.
    auto inputMode = recalled.value_or(mode);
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
        const int index = commands.lookup(line.mid(1).toUtf8());
        if (index < 0) return fail(line + ": " + QObject::tr("History entry not found"));
        line = QString::fromUtf8(commands.lines[index]);
        const auto target = historyMode(index, mode);
        const bool review = commands.first + index <= commands.loadedThrough || commands.modes[index] != modeLabel();
        if (review && (!confirm || !confirm(entryModes.key(target).toUpper() + " > " + line))) return reply;
        inputMode = target;
        if (onExpansion) onExpansion(line);
    }
    const auto command = line.simplified().section(' ', 0, 0);
    const auto argument = line.simplified().section(' ', 1);
    if (command == "/mode") {
        if (argument.isEmpty()) {
            reply.topic = QObject::tr("Entry modes");
            output << QObject::tr("Current mode: %1").arg(modeLabel()) << '\n'
                   << QObject::tr("Available modes: %1").arg("RPN, ALG, FUN") << Qt::endl;
        } else {
            const auto selected = entryModes.constFind(argument.toLower());
            if (selected == entryModes.cend()) return fail(commandHelp("/mode").usage);
            mode = selected.value();
        }
        return reply;
    }
    if (line == "/quit") {
        llm.clearInspection();
        reply.action = Action::Quit;
    } else if (command == "/import" || command == "/export") {
        return transfer(line);
    } else if (command == "/llm") {
        const auto sub = argument.section(' ', 1, 1);
        if (argument.section(' ', 0, 0) == "retrieval" &&
            (sub == "test" || (argument.count(' ') == 1 && QStringList{"build", "rebuild", "status", "clear", "probe", "verify", "repair", "prune"}.contains(sub)))) {
            static const QRegularExpression testPrefix(R"(^/llm\s+retrieval\s+test\s+)");
            const auto end = testPrefix.match(line).capturedEnd();
            const auto query = end < 0 ? QString() : line.mid(end);
            if (sub == "test") reply.topic = QObject::tr("Retrieval Test");
            else if (sub == "status") reply.topic = QObject::tr("Retrieval Status");
            else if (sub == "verify") reply.topic = QObject::tr("Index Verification");
            else reply.topic = QObject::tr("Index Maintenance");
            output << llm.retrieval(sub, query, confirmModel, waitForModel) << Qt::endl;
            return reply;
        }
        if (!QStringList{"status", "usage", "models", "test", "capabilities", "capabilities test",
                         "inspect", "inspect on", "inspect off"}.contains(argument))
            return fail("/llm status | usage | models | test | capabilities [test] | inspect [on|off] | retrieval status|build|rebuild|clear|probe|verify|repair|prune|test TEXT");
        if (argument == "status") {
            reply.action = Action::LlmStatus;
            const auto status = askStatus();
            output << (formatAskStatus ? formatAskStatus(status) : status) << '\n';
        }
        if (argument == "models") reply.topic = QObject::tr("Available Models");
        if (argument == "usage") reply.topic = QObject::tr("LLM Usage");
        if (argument == "inspect") reply.topic = QObject::tr("Request Inspection");
        const auto result = llm.diagnostics(argument, waitForModel);
        if (argument == "capabilities" || argument == "capabilities test") {
            reply.topic = QObject::tr("Model Capabilities");
            output << (formatAskStatus ? formatAskStatus(result) : result) << Qt::endl;
            return reply;
        }
        if (argument == "test") output << QObject::tr("Test Result:") << ' ';
        output << (argument == "test" && formatTestResult ? formatTestResult(result) : result) << Qt::endl;
    } else if (command == "/config") {
        reply.topic = QObject::tr("Settings");
        configure(line.mid(7).trimmed());
    } else if (command == "/session") {
        reply.topic = QObject::tr("Sessions");
        discardStory();
        llm.clearInspection();
        const auto previous = sessions.name();
        const bool changed = sessions.manage(argument, [&](Backend &target) {
            reply.evaluation = startup(target);
            return reply.evaluation.ok();
        });
        if (changed) {
            llm.resetApprovals();
            if (!llm.usage.isEmpty()) inactiveUsage.insert(previous, std::move(llm.usage));
            llm.usage = inactiveUsage.take(sessions.name());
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
        sessions.remember(line.toUtf8(), entryModes.key(inputMode).toUpper());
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
            // HP 48 paired ticks still construct an object. Only the interactive
            // prompt treats an unmatched leading tick as direct entry.
            const bool direct = line.startsWith('\'') && line.count('\'') == 1;
            const bool tick = inputMode == Mode::Rpn && direct;
            if (tick || (inputMode != Mode::Rpn && line != "/")) {
                Backend::SourceRange at{};
                auto &result = reply.evaluation;
                const auto syntax = inputMode == Mode::Functional ? Backend::Syntax::Functional : Backend::Syntax::Algebraic;
                result.error = engine.expression(line.mid(int(tick)), &at, syntax);
                if (result.ok()) engine.recordResult(line, inputMode);
                else {
                    result.token = line.mid(at.start + int(tick), at.end - at.start);
                    if (inputMode == Mode::Functional && !result.token.isEmpty()) {
                        for (const auto &name : Backend::algebraFunctions(syntax))
                            if (name != result.token && name.compare(result.token, Qt::CaseInsensitive) == 0)
                                result.error += " → " + name + "[]";
                    }
                }
            } else reply.evaluation = evaluate(engine, line, true, inputMode);
            reply.action = Action::Display;
        }
        sessions.persist();
    }
    return reply;
}
}
