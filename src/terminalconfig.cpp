#include "terminal.h"
#include "terminalfiles.h"
#include "vectorcache.h"
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

namespace Terminal {
const QMap<QString, Setting> &Config::registry() {
    static const QMap<QString, Setting> keys{
        {"llm_trust_questions", {{}, "SHA256"}},
        {"llm_trust_diagnostics", {{}, "SHA256"}},
        {"llm_trust_certificate", {{}, "SHA256"}},
        {"llm_share_country", {"on", "on|off"}},
        {"llm_share_currency", {"on", "on|off"}},
        {"llm_execution", {"session", "session|preview"}},
        {"llm_provider", {"openai", "openai|ollama"}}, {"llm_url", {{}, "URL"}},
        {"llm_model", {{}, "MODEL"}}, {"llm_api_key_env", {{}, "ENV"}},
        {"llm_context_size", {"auto", "auto / 1–10000000"}}, {"llm_max_tokens", {"4096", "1–1000000"}},
        {"llm_timeout", {"120", "1–3600"}}, {"llm_temperature", {"auto", "auto / 0–2"}},
        {"llm_thinking", {"auto", "auto|on|off"}}, {"llm_decision_thinking", {"auto", "auto|on|off"}},
        {"llm_keep_alive", {"auto", "auto / 0 / Ns / Nm"}},
        {"llm_decision_keep_alive", {"auto", "auto / 0 / Ns / Nm"}},
        {"llm_embedding_keep_alive", {"auto", "auto / 0 / Ns / Nm"}},
        {"llm_decision_model", {{}, "MODEL"}},
        {"llm_embedding_model", {{}, "MODEL"}}, {"llm_retrieval_mode", {"semantic", "keywords|semantic|hybrid"}},
        {"llm_retrieval_fallback", {"off", "off|keywords|error"}},
        {"llm_retrieval_count", {"2", "1–10000"}},
        {"llm_cache_mib", {"32", "1–64"}},
        {"llm_cache_days", {"90", "0–3650"}},
        {"llm_retrieval_budget", {"512", "1–1000000"}},
        {"entry_mode", {"rpn", "rpn|alg|fun"}},
        {"angle", {"deg", "deg|rad|grad"}}, {"base", {"dec", "bin|oct|dec|hex"}},
        {"word_size", {"64", "1–64"}}, {"default_session", {{}, "NAME"}},
        {"precision", {"10", "1–20", "significant"}},
        {"notation", {"auto", "auto|fixed|scientific|engineering", "notation"}},
        {"places", {"2", "0–15", "places"}}, {"separator", {"auto", "auto|comma|point", "separator"}},
        {"group", {"off", "off|on", "group"}},
        {"history_size", {"100", "1–10000"}}, {"undo_size", {"100", "1–255"}},
        {"results_size", {"100", "1–255"}}, {"stack_depth", {"10", "1–100"}},
        {"prompt", {{}, "{session} {angle} {base} {depth} {word_size} {mode}"}},
        {"color", {"auto", "auto|never|always"}}, {"highlight", {"on", "on|off"}}
    };
    return keys;
}

QString Config::path() { return configDirectory() + "/config"; }

QString Config::value(const QString &key) const {
    return saved.value(key, registry().value(key).initial);
}

bool Config::assign(const QString &key, const QString &text) {
    if (!registry().contains(key) || text.isEmpty() || text != text.trimmed() || text.contains('#')) return false;
    const auto spec = registry().value(key);
    const int n = text.toInt();
    if (key.startsWith("llm_trust_")) {
        static const QRegularExpression digest(R"(\A[0-9a-f]{64}\z)");
        if (!digest.match(text).hasMatch()) return false;
    } else if (key == "llm_url" || key == "llm_api_key_env" || key == "llm_context_size" ||
        key == "llm_temperature" || key.endsWith("_model") || key.endsWith("_keep_alive")) {
        if (!Llm::validSetting(key, text)) return false;
    } else if (key == "default_session") {
        if (!CliSessions::validName(text)) return false;
        session = text;
    } else if (key == "prompt") {
        static const QRegularExpression format(
            R"(\A(?:[^{}\p{Cc}\p{Zl}\p{Zp}]|\{(?:session|angle|base|depth|word_size|mode)\})+\z)");
        if (!format.match(text).hasMatch()) return false;
        prompt = text;
    } else if (!spec.values().isEmpty()) {
        if (!spec.values().contains(text)) return false;
        if (key == "angle") defaults.angle = text == "deg" ? Backend::Angle::Degrees :
            text == "rad" ? Backend::Angle::Radians : Backend::Angle::Grads;
        if (key == "base") defaults.base = Backend::commandBase(text);
        if (key == "color") color = text;
        if (key == "highlight") highlight = text == "on";
    } else {
        bool ok;
        text.toInt(&ok);
        if (!ok || n < spec.range.section(QChar(0x2013), 0, 0).toInt() || n > spec.range.section(QChar(0x2013), 1).toInt()) return false;
        if (key == "stack_depth") stackDepth = n;
        if (key == "precision") precision = n;
        if (key == "history_size") historySize = n;
        if (key == "undo_size") defaults.undoLimit = n;
        if (key == "results_size") defaults.resultLimit = n;
        if (key == "word_size") defaults.wordSize = n;
    }
    saved.insert(key, text);
    return true;
}

void Config::displayOptions(Backend &engine) const {
    for (auto it = registry().cbegin(); it != registry().cend(); ++it) {
        if (it->option.isEmpty()) continue;
        const auto choices = it->values();
        const auto text = value(it.key());
        engine.configure(it->option, choices.isEmpty() ? text.toInt() : int(choices.indexOf(text)));
    }
}

static bool contents(QByteArray &data, bool &exists) {
    const QFileInfo info(Config::path());
    exists = info.exists();
    if (info.isSymLink() || QFileInfo(configDirectory()).isSymLink()) return false;
    if (!exists) return true;
    return readRegular(AT_FDCWD, QFile::encodeName(info.filePath()), data);
}

static Config parse(const QByteArray &bytes, QTextStream &errors) {
    Config result;
    QString legacy;
    int number = 0;
    for (const auto &raw : bytes.split('\n')) {
        ++number;
        auto line = QString::fromUtf8(raw).section('#', 0, 0).trimmed();
        if (line.isEmpty()) continue;
        const auto split = line.indexOf('=');
        if (split > 0 && line.left(split).trimmed() == "llm_retrieval_backend") continue;
        if (split > 0 && line.left(split).trimmed() == "llm_retrieval_keywords") {
            const auto value = line.mid(split + 1).trimmed();
            if (value == "on" || value == "off") {
                legacy = value == "on" ? "keywords" : "semantic";
                continue;
            }
        }
        if (split <= 0 || !result.assign(line.left(split).trimmed(), line.mid(split + 1).trimmed()))
            errors << Config::path() << ':' << number << ": " << QObject::tr("Invalid setting")
                   << ": " << (line.startsWith("llm_") ? QString("llm_*") : line.remove(QRegularExpression(R"(\p{Cc})"))) << Qt::endl;
    }
    if (!legacy.isEmpty() && !result.saved.contains("llm_retrieval_mode"))
        result.assign("llm_retrieval_mode", legacy);
    return result;
}

bool Config::read(QTextStream &errors) {
    QByteArray data;
    bool exists;
    if (!contents(data, exists)) {
        errors << path() << ": " << QObject::tr("Cannot read configuration") << Qt::endl;
        return false;
    }
    *this = parse(data, errors);
    return true;
}

void Config::load(QTextStream &errors) { read(errors); }

// An empty key resets recognized assignments. A null value unsets one key.
bool Config::write(const QString &key, const QString &text, QTextStream &errors,
                   bool reload, bool *credentialCleared) {
    const auto changedDestination = [&](const Config &other) {
        return value("llm_provider") != other.value("llm_provider") ||
               value("llm_url") != other.value("llm_url");
    };
    if (reload) {
        Config next;
        if (!next.read(errors)) return false;
        if (!changedDestination(next)) {
            *this = next;
            return true;
        }
        // Re-read under the write lock before removing any old bindings.
    }
    if ((!key.isEmpty() && !registry().contains(key)) || (!text.isNull() && !Config().assign(key, text))) {
        errors << QObject::tr("Invalid setting") << ": " << key << Qt::endl;
        return false;
    }
    auto fail = [&] {
        errors << path() << ": " << QObject::tr("Cannot save configuration") << Qt::endl;
        return false;
    };
    if (QFileInfo(configDirectory()).isSymLink() || !QDir().mkpath(configDirectory())) return fail();
    QLockFile lock(path() + ".lock");
    QByteArray old;
    bool exists;
    if (!lock.tryLock(500) || !contents(old, exists)) return fail();
    auto lines = old.split('\n');
    QString diagnostics;
    QTextStream ignored(&diagnostics);
    const auto disk = parse(old, ignored);
    const QStringList bindings{"llm_api_key_env", "llm_decision_model", "llm_embedding_model"};
    if (key.startsWith("llm_trust_") && !text.isNull() && disk.saved != saved) {
        errors << QObject::tr("File changed. Try again.") << "  /config reload" << Qt::endl;
        return false;
    }
    // Do not attach a new credential to a destination changed by another client.
    if (changedDestination(disk) && bindings.contains(key) && !text.isNull()) {
        errors << QObject::tr("File changed. Try again.") << "  /config reload" << Qt::endl;
        return false;
    }
    const bool rebind = changedDestination(disk) ||
        ((key == "llm_provider" || key == "llm_url") &&
         disk.value(key) != (text.isNull() ? registry().value(key).initial : text));
    bool replaced = false, migrated = false;
    const bool canonical = std::any_of(lines.cbegin(), lines.cend(), [](const QByteArray &line) {
        return line.split('=').first().trimmed() == "llm_retrieval_mode" && line.contains('=');
    });
    for (int i = lines.size() - 1; i >= 0; --i) {
        auto &line = lines[i];
        const auto body = line.split('#').first();
        const auto equal = body.indexOf('=');
        if (equal < 1) continue;
        const auto name = QString::fromUtf8(body.left(equal).trimmed());
        if (name == "llm_retrieval_keywords") {
            const auto comment = line.contains('#') ? line.mid(body.size()) : QByteArray();
            if (!migrated && !canonical && key != "llm_retrieval_mode" && (!key.isEmpty() || reload) &&
                disk.saved.contains("llm_retrieval_mode")) {
                line = "llm_retrieval_mode = " + disk.value("llm_retrieval_mode").toUtf8() + " " + comment;
                migrated = true;
            } else if (comment.isEmpty()) lines.removeAt(i);
            else line = comment;
            continue;
        }
        const bool clear = name == "llm_retrieval_backend" ||
            (rebind && (bindings.contains(name) || name.startsWith("llm_trust_")));
        if (!clear && (reload || (key.isEmpty() ? !registry().contains(name) : key != name))) continue;
        if (clear || text.isNull()) {
            if (line.contains('#')) line = line.mid(body.size());
            else lines.removeAt(i);
        } else if (!replaced) {
            auto start = equal + 1;
            while (start < body.size() && (body[start] == ' ' || body[start] == '\t')) ++start;
            line.replace(start, body.mid(start).trimmed().size(), text.toUtf8());
            replaced = true;
        }
    }
    auto data = lines.join('\n');
    if (!text.isNull() && !replaced) {
        const QByteArray newline = old.contains("\r\n") ? "\r\n" : "\n";
        if (!data.isEmpty() && !data.endsWith('\n')) data += newline;
        data += key.toUtf8() + " = " + text.toUtf8() + newline;
    }
    auto next = parse(data, errors);
    if (!text.isNull() && next.saved.value(key) != text) return fail();
    if (data != old) {
        QSaveFile file(path());
        QByteArray check;
        bool stillExists;
        if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
            file.write(data) != data.size() || !contents(check, stillExists) ||
            exists != stillExists || check != old || !file.commit()) return fail();
    }
    if (credentialCleared)
        *credentialCleared = (rebind || changedDestination(next)) && next.value("llm_api_key_env").isEmpty() &&
            (!value("llm_api_key_env").isEmpty() || !disk.value("llm_api_key_env").isEmpty());
    *this = next;
    return true;
}
}

namespace Terminal {
QString Workspace::settingDetails(const QString &name, bool changesOnly) const {
    const auto spec = Config::registry().value(name);
    if (name.startsWith("llm_"))
        return changesOnly && !preferences.saved.contains(name) ? QString() : QObject::tr("This launch");
    QString live = launch.value(name);
    QString scope = QObject::tr("Next launch");
    if (!spec.option.isEmpty()) {
        scope = QObject::tr("This launch");
        const auto option = engine.options().value(spec.option);
        live = spec.values().isEmpty() ? option.toString() : spec.values().value(option.toInt());
    } else if (name == "angle" || name == "base" || name == "word_size") {
        scope = QObject::tr("New sessions");
        live = name == "angle" ? engine.angleUnit().toLower() :
           engine.display().value(name == "base" ? "base" : "wordSize").toString().toLower();
    } else if (name == "entry_mode") live = entryModes.key(mode);
    else if (name == "default_session") live = sessions.name();
    if (live != preferences.value(name)) {
        if (!spec.option.isEmpty()) scope.clear();
        else scope += " ≠ ";
        scope += QObject::tr("This launch") + " " + (live.isEmpty() ? "—" : live);
    } else if (changesOnly && !preferences.saved.contains(name)) return {};
    return scope;
}

static QString vectorIssue(Llm::Cache::VectorStatus status) {
    using Status = Llm::Cache::VectorStatus;
    switch (status) {
    case Status::Ready: return {};
    case Status::NoSQLite: return QObject::tr("Use an OmaRPN build with SQLite support.");
    case Status::Missing: return "yay -S --needed sqlite-vec";
    case Status::Unsafe: return QObject::tr("Check ownership and permissions on /usr/lib and /usr/lib/vec0.so.");
#ifdef SQLITE_VEC_STATIC
    case Status::LoadFailed:
#else
    case Status::LoadFailed: return QObject::tr("Cannot load /usr/lib/vec0.so. Check SQLite and sqlite-vec compatibility.");
#endif
    case Status::TestFailed: return QObject::tr("The vector search test failed. Check the sqlite-vec installation.");
    }
    Q_UNREACHABLE();
}

static QString askChecklist(const Config &config, Llm::Cache::VectorStatus status,
                            const QString &title, QStringList *completed = nullptr) {
    using Status = Llm::Cache::VectorStatus;
    QStringList lines{title, {}, "  " + QObject::tr("Local requirements")};
    const auto row = [&](const QString &mark, const QString &label, const QString &detail = {}) {
        QString line = "  " + mark + " " + label;
        if (!detail.isEmpty()) line = line.leftJustified(21) + " " + detail;
        lines << line;
    };
    if (status == Status::NoSQLite) {
        row("✗", "SQLite", vectorIssue(status));
        row("○", "sqlite-vec");
    } else {
        row("✓", "SQLite");
        row(status == Status::Ready ? "✓" : "✗", "sqlite-vec", vectorIssue(status));
    }
    lines << "" << "  " + QObject::tr("Model configuration");
    const auto model = [&](const QString &label, const QString &key, const QString &example) {
        auto value = config.value(key);
        // Without a URL or explicit provider, show the first setup command.
        if (key == "llm_provider" && config.value("llm_url").isEmpty()) value = config.saved.value(key);
        if (value.isEmpty()) {
            row("○", label, "/config set " + key + " " + example);
        } else {
            row("✓", label, value);
            if (completed) *completed << lines.last();
        }
    };
    model(QObject::tr("Provider"), "llm_provider", "ollama");
    model(QObject::tr("Server URL"), "llm_url", "http://localhost:11434");
    model(QObject::tr("Solver model"), "llm_model", "gemma4:26b");
    model(QObject::tr("Decision model"), "llm_decision_model", "nimble:latest");
    model(QObject::tr("Embedding model"), "llm_embedding_model", "nomic-embed-text:v1.5");
    const auto mode = config.value("llm_retrieval_mode");
    if (mode == "keywords") row("✗", QObject::tr("Retrieval"), "/config unset llm_retrieval_mode");
    else row("✓", QObject::tr("Retrieval"), mode);
    if (status == Status::Missing)
        lines << "" << QObject::tr("Run yay in an Omarchy shell, then restart OmaRPN and run /ask again.");
    return lines.join('\n');
}

QString Workspace::askBlocker() const {
    if (!preferences.enabled) return QObject::tr("Restart without --no-config to configure /ask.");
    const auto status = Llm::Cache::probeVector();
    if (status == Llm::Cache::VectorStatus::Ready) return {};
    return askChecklist(preferences, status, QObject::tr("Story Problem Solver — Setup")) +
           "\n\n" + QObject::tr("No question was sent.");
}

QString Workspace::askStatus() const {
    if (!preferences.enabled) return QObject::tr("Restart without --no-config to configure /ask.");
    const auto status = Llm::Cache::probeVector();
    const auto readiness = status != Llm::Cache::VectorStatus::Ready ? QObject::tr("Blocked") :
                           askConfigured() ? QObject::tr("Ready") : QObject::tr("Setup needed");
    QStringList lines{askChecklist(preferences, status, QObject::tr("Story Problem Solver")), {},
                      "  " + QObject::tr("Local readiness").leftJustified(24) + readiness,
                      "  " + QObject::tr("Provider connection").leftJustified(24) + QObject::tr("Not tested"),
                      {}, QObject::tr("Model settings and diagnostics")};
    return lines.join('\n');
}

// Interactive /ask requires all three roles. Diagnostics and benchmark arms
// can still exercise individual models without a complete configuration.
bool Workspace::askConfigured() const {
    const auto mode = preferences.value("llm_retrieval_mode");
    return llm.enabled() && llm.canEmbed() && !preferences.value("llm_decision_model").isEmpty() &&
           (mode == "semantic" || mode == "hybrid");
}

QString Workspace::askSetup(QStringList *completed) const {
    if (completed) completed->clear();
    return askChecklist(preferences, Llm::Cache::VectorStatus::Ready,
                        QObject::tr("Story Problem Solver — Setup"), completed) +
           "\n\n" + QObject::tr("Use your own server and models. Enter one command at a time.");
}

QString Workspace::configureAsk(const QString &command) {
    static const QRegularExpression syntax(R"(\A/config\s+(set\s+llm_\w+\s+\S+|unset\s+llm_retrieval_mode|reload)\z)");
    const auto match = syntax.match(command.trimmed());
    if (!match.hasMatch()) return QObject::tr("Invalid setting") + "  /config set llm_model MODEL";
    QString message;
    QTextStream stream(&message);
    configure(match.captured(1), stream, stream);
    stream.flush();
    return message.trimmed();
}

bool Workspace::configure(const QString &args) {
    return configure(args, output, errors);
}

bool Workspace::configure(const QString &args, QTextStream &output, QTextStream &errors) {
    static const QRegularExpression syntax(R"(^(\w+)(?:\s+(\w+)(?:\s+(.+))?)?$)");
    const auto match = syntax.match(args);
    const auto op = match.captured(1), key = match.captured(2), value = match.captured(3);
    auto invalid = [&] {
        errors << QObject::tr("Invalid setting") << "  /config help" << Qt::endl;
        return false;
    };
    if (!args.isEmpty() && !match.hasMatch()) return invalid();
    if (args == "path") {
        output << Config::path() << Qt::endl;
        return true;
    }
    if (args == "help") {
        output << "/config [list|get NAME|set NAME VALUE|unset NAME|reset|reload|path|help]\n";
        for (auto it = Config::registry().cbegin(); it != Config::registry().cend(); ++it)
            output << it.key() << "  " << it->range << "  ·  " << settingDetails(it.key()) << '\n';
        return true;
    }
    if (!preferences.enabled) {
        errors << "/config  --no-config" << Qt::endl;
        return false;
    }
    const bool single = Config::registry().contains(key);
    if ((op == "set" && single && !value.isEmpty()) || (op == "unset" && single && value.isEmpty()) ||
        args == "reset" || args == "reload") {
        if (op == "reset" && (!confirm || !confirm(QObject::tr("Reset all preferences?")))) return false;
        const auto previous = preferences;
        bool cleared = false;
        if (!preferences.write(key, value, errors, op == "reload", &cleared)) return false;
        if (cleared)
            output << QObject::tr("Provider or URL changed. Cleared llm_api_key_env.") << '\n';
        discardStory();
        llm.configure(preferences);
        sessions.updateDefaults(preferences.defaults, preferences.session);
        if (preferences.historySize < previous.historySize ||
            preferences.defaults.resultLimit < previous.defaults.resultLimit ||
            preferences.defaults.undoLimit < previous.defaults.undoLimit)
            output << QObject::tr("Lower limits can discard older entries on save.") << '\n';
        for (auto it = Config::registry().cbegin(); it != Config::registry().cend(); ++it) {
            if (it->option.isEmpty() || (!key.isEmpty() && key != it.key() &&
                previous.value(it.key()) == preferences.value(it.key()))) continue;
            const auto text = preferences.value(it.key());
            engine.configure(it->option, it->values().isEmpty() ? text.toInt() : int(it->values().indexOf(text)));
        }
    } else if (!args.isEmpty() && args != "list" && !(op == "get" && single && value.isEmpty())) return invalid();

    for (auto it = Config::registry().cbegin(); it != Config::registry().cend(); ++it) {
        const auto name = it.key();
        if (!key.isEmpty() && name != key) continue;
        const auto details = settingDetails(name, args.isEmpty());
        if (details.isEmpty()) continue;
        const auto shown = [](const QString &v) { return v.isEmpty() ? QString("—") : v; };
        output << name << " = " << shown(preferences.value(name)) << "  ·  " << details;
        if (op == "get") output << "  ·  " << QObject::tr("Built-in") << " " << shown(it->initial) << "  " << it->range;
        output << '\n';
    }
    if (args.isEmpty()) output << Config::path() << '\n';
    return true;
}
}
