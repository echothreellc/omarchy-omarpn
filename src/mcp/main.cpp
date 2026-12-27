#include "console.h"
#if MCP_HTTP
#include "credential.h"
#include "http.h"
#include <sodium.h>
#endif
#include "channel.h"

#include <QCoreApplication>
#include <QSocketNotifier>
#include <mpfr.h>
#include <fcntl.h>
#include <signal.h>

#include <sys/signalfd.h>
#include <sys/stat.h>
#include <unistd.h>
#include <charconv>
#include <cstdio>
#include <set>
#include <string_view>

namespace {
struct Options {
    bool stdio = false;
    unsigned port = 4848;
    const char *tokenFile = nullptr;
    bool json = false, legacy = false, trace = false;
};

bool parse(int argc, char **argv, Options &options) {
    std::set<std::string_view> seen;
    for (int i = 1; i < argc; ++i) {
        const std::string_view key(argv[i]);
        if (!seen.insert(key).second) return false;
        if (MCP_HTTP && key == "--http") continue;
        if (MCP_STDIO && key == "--stdio") {
            options.stdio = true;
            continue;
        }
        if (key == "--trace") {
            options.trace = true;
            continue;
        }
        if (key == "--json") {
            options.json = true;
            continue;
        }
        if (++i == argc) return false;
        const std::string_view value(argv[i]);
        if (key == "--port") {
            const auto end = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, options.port);
            if (result.ec != std::errc() || result.ptr != end || options.port > 65535) return false;
        } else if (key == "--protocol") {
            if (value != "2026-07-28" && value != "2025-06-18") return false;
            options.legacy = value == "2025-06-18";
        } else if (key == "--bind") {
            if (value != "127.0.0.1") return false;
        } else if (key == "--token-file") {
            if (value.empty() || value.front() != '/') return false;
            options.tokenFile = argv[i];
        } else return false;
    }
    if (options.trace && (options.json || options.tokenFile || !isatty(STDERR_FILENO))) return false;
    if (options.stdio)
        return !seen.count("--http") && !seen.count("--port") && !seen.count("--bind") &&
               !options.tokenFile && !options.trace;
    return seen.count("--http");
}
}

int main(int argc, char **argv) {
    constexpr auto usage = "Usage: omarpn-mcp "
#if MCP_STDIO
                           "--stdio "
#endif
#if MCP_HTTP
                           "--http [--bind 127.0.0.1] [--port 0..65535] "
                           "[--token-file /absolute/path] [--trace] "
#endif
                           "(choose one transport) [--protocol 2026-07-28|2025-06-18] [--json]\n";
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--version" || arg == "-v") {
            std::puts("omarpn-mcp " OMARPN_VERSION);
            return 0;
        }
        if (arg == "--help") {
            std::fputs(usage, stdout);
            return 0;
        }
    }
    Options options;
    if (!parse(argc, argv, options)) {
        std::fputs(usage, stderr);
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    umask(0077);
    sigset_t signalsToBlock;
    sigemptyset(&signalsToBlock);
    sigaddset(&signalsToBlock, SIGINT);
    sigaddset(&signalsToBlock, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &signalsToBlock, nullptr)) return 1;
    const int stop = signalfd(-1, &signalsToBlock, SFD_CLOEXEC | SFD_NONBLOCK);
    if (stop < 0) return 1;
    // Qt diagnostics can contain local paths and attacker-controlled strings.
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
    QCoreApplication app(argc, argv);
    Mcp::Console console(options.json);
    QSocketNotifier notifier(stop, QSocketNotifier::Read);
#if MCP_STDIO
    if (options.stdio) {
        QObject::connect(&notifier, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
        Mcp::Channels channels(options.legacy);
        if (!isatty(STDOUT_FILENO) && fcntl(STDOUT_FILENO, F_SETFL, fcntl(STDOUT_FILENO, F_GETFL) | O_NONBLOCK)) return 1;
        channels.attach(STDIN_FILENO, STDOUT_FILENO);
        console.ready(QStringLiteral("stdio"));
        const int result = app.exec();
        console.shutdown();
        close(stop);
        return result;
    }
#endif
#if MCP_HTTP
    if (sodium_init() < 0) return 1;
    Mcp::Credential credential;
    Mcp::Listener server(mpfr_buildopt_tls_p() != 0);
    if (!server.listen(QHostAddress::LocalHost, options.port)) {
        console.failure("bind_failed");
        return 1;
    }
    const bool loaded = options.tokenFile ? credential.load(options.tokenFile)
                                          : credential.create(server.serverPort());
    if (!loaded) {
        console.failure("credential_unavailable");
        return 1;
    }
    server.observe = [&](qint64 id, int status, qint64 elapsed, const Mcp::Activity &activity) {
        console.connection(id, status, elapsed, activity);
    };
    server.admit = [&](const auto &request) { return Mcp::admission(request, server.serverPort(), credential); };
    server.complete = [&](const auto &request) { return Mcp::protocol(request, options.legacy, options.trace); };
    QObject::connect(&notifier, &QSocketNotifier::activated, &app, [&] {
        notifier.setEnabled(false);
        server.shutdown();
        console.shutdown();
        app.quit();
    });
    if (options.trace) console.traceWarning();
    console.ready(server.serverPort(), options.tokenFile != nullptr);
    const int result = app.exec();
    close(stop);
    return result;
#endif
}
