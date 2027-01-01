#pragma once

#include "clisessions.h"
#include "notation.h"
#include <optional>
#include <QStringList>

namespace Terminal {
// Consume option operands in order. Once we see --, even a token that
// looks like a launch option belongs to the calculator.
struct LaunchOptions {
    bool fresh = false, noConfig = false, noStartup = false, noColor = false, full = false;
    std::optional<EntryMode> mode;
    bool json = false, list = false, help = false;
    QString name, scriptPath;
    QStringList operands;

    enum Client { Cli, Tui };
    QString parse(const QStringList &args, Client client) {
        const auto scriptUsage = QStringLiteral("omarpn-cli [--full | --json] --file PATH [--] [LITERAL ...]");
        for (qsizetype i = 0; i < args.size(); ++i) {
            const auto &arg = args[i];
            if (arg == "--") {
                operands += args.mid(i + 1);
                break;
            }
            if (arg == "--fresh") fresh = true;
            else if (arg == "--no-config") noConfig = true;
            else if (arg == "--no-startup") noStartup = true;
            else if (arg == "--no-color") noColor = true;
            else if (arg == "--full") full = true;
            else if (arg == "--mode") {
                const auto selected = entryModes.constFind(args.value(++i).toLower());
                if (mode || selected == entryModes.cend())
                    return QObject::tr("Invalid option") + ": --mode rpn | alg | fun";
                mode = selected.value();
            } else if (arg == "--session") {
                if (!name.isEmpty() || !CliSessions::validName(args.value(i + 1)))
                    return QObject::tr("Invalid session name") + ": --session NAME";
                name = args[++i];
            } else if (arg == "--help" || arg == "-h") {
                help = true;
            } else if (client == Tui) {
                return QObject::tr("Invalid option") + ": " + arg;
            } else if (arg == "--json") json = true;
            else if (arg == "--list-sessions") list = true;
            else if (arg == "-f" || arg == "--file") {
                const auto path = args.value(i + 1);
                if (!scriptPath.isEmpty() || !operands.isEmpty() || path.isEmpty() ||
                    path.startsWith("--") || path == "-f" || path == "-h")
                    return scriptUsage;
                scriptPath = path;
                ++i;
            } else if (arg.startsWith("--") || (arg.size() == 2 && arg.startsWith('-') && arg.back().isLetter())) {
                return QObject::tr("Invalid option") + ": " + arg + " (omarpn-cli --help)";
            } else {
                if (operands.isEmpty() && scriptPath.isEmpty() && !help) {
                    const auto first = arg.simplified().section(' ', 0, 0);
                    if (first == "help" || first == "/help") {
                        help = true;
                        const auto topic = arg.simplified().section(' ', 1);
                        if (!topic.isEmpty()) operands.append(topic);
                        continue;
                    }
                }
                operands.append(arg);
            }
        }
        if (mode && (!scriptPath.isEmpty() || list || help))
            return QObject::tr("Invalid option") + ": --mode";
        if (client == Cli && mode && *mode != EntryMode::Rpn && operands.size() > 1)
            return "omarpn-cli [--full | --json] --mode " + entryModes.key(*mode) + " EXPR";
        if (client == Tui && !operands.isEmpty()) return QObject::tr("Invalid option") + ": " + operands.first();
        if (fresh && !name.isEmpty()) return QObject::tr("Invalid option") + ": --fresh | --session NAME";
        if (noConfig && noStartup) return QObject::tr("Invalid option") + ": --no-config | --no-startup";
        if (json && full) return QObject::tr("Invalid option") + ": --full | --json";
        if (list && (!name.isEmpty() || !operands.isEmpty() || !scriptPath.isEmpty() ||
                     fresh || full || noColor || noStartup || help))
            return "omarpn-cli --list-sessions [--json] [--no-config]";
        if (!scriptPath.isEmpty() && (!name.isEmpty() || help))
            return scriptUsage;
        return {};
    }
};
}
