#include "console.h"
#if MCP_HTTP
#include "credential.h"
#include "http.h"
#include <sodium.h>
#endif
#include "channel.h"
#include "local.h"

#include <QCoreApplication>
#include <QSocketNotifier>
#include <mpfr.h>
#include <fcntl.h>
#include <signal.h>
#ifdef __APPLE__
#include <sys/event.h>
#else
#include <sys/signalfd.h>
#endif
#include <sys/stat.h>
#include <unistd.h>
#include <charconv>
#include <cstdio>
#include <set>
#include <string_view>

namespace {
struct Options {
    QByteArray name;
    bool stdio = false, adapter = false;
    unsigned port = 4848;
    const char *tokenFile = nullptr;
    bool json = false, legacy = false, trace = false;
};

bool parse(int argc, char **argv, Options &options) {
    std::set<std::string_view> seen;
    if (MCP_UNIX && argc == 4 && std::string_view(argv[1]) == "connect" &&
        std::string_view(argv[2]) == "--unix") {
        options.adapter = true;
        options.name = argv[3];
        return Mcp::validName(options.name);
    }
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
        if (MCP_UNIX && key == "--unix") {
            options.name = argv[i];
            if (!Mcp::validName(options.name)) return false;
        } else if (key == "--port") {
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
    if (options.stdio && !options.name.isEmpty()) return false;
    if (options.stdio || !options.name.isEmpty())
        return !seen.count("--http") && !seen.count("--port") && !seen.count("--bind") &&
               !options.tokenFile && !options.trace;
    return seen.count("--http");
}
}

int main(int argc, char **argv) {
    constexpr auto usage = "Usage: omarpn-mcp TRANSPORT [--protocol 2026-07-28|2025-06-18] [--json]\n"
                           "Choose one transport\n"
#if MCP_HTTP
                           "  --http [--bind 127.0.0.1] [--port 0..65535] [--token-file /absolute/path] [--trace]\n"
#endif
#if MCP_STDIO
                           "  --stdio\n"
#endif
#if MCP_UNIX
                           "  --unix NAME\n"
                           "Adapter: omarpn-mcp connect --unix NAME\n"
#endif
                           ;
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
        std::fputs("Usage: omarpn-mcp TRANSPORT [options] (see --help)\n", stderr);
        return 2;
    }
    // A missing pipe must never alias a subsequently opened socket.
    if ((options.stdio || options.adapter) &&
        (fcntl(STDIN_FILENO, F_GETFD) < 0 || fcntl(STDOUT_FILENO, F_GETFD) < 0)) return 1;
    signal(SIGPIPE, SIG_IGN);
    umask(0077);
#if MCP_UNIX
    if (options.adapter) return Mcp::adapt(options.name);
#endif
    sigset_t signalsToBlock;
    sigemptyset(&signalsToBlock);
    sigaddset(&signalsToBlock, SIGINT);
    sigaddset(&signalsToBlock, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &signalsToBlock, nullptr)) return 1;
#ifdef __APPLE__
    const int stop = kqueue();
    struct kevent changes[2];
    EV_SET(&changes[0], SIGINT, EVFILT_SIGNAL, EV_ADD, 0, 0, nullptr);
    EV_SET(&changes[1], SIGTERM, EVFILT_SIGNAL, EV_ADD, 0, 0, nullptr);
    if (kevent(stop, changes, 2, nullptr, 0, nullptr)) return 1;
#else
    const int stop = signalfd(-1, &signalsToBlock, SFD_CLOEXEC | SFD_NONBLOCK);
#endif
    if (stop < 0) return 1;
    // Qt diagnostics can contain local paths and attacker-controlled strings.
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
    QCoreApplication app(argc, argv);
    Mcp::Console console(options.json);
    QSocketNotifier notifier(stop, QSocketNotifier::Read);
#if MCP_STDIO || MCP_UNIX
    if (options.stdio || !options.name.isEmpty()) {
        QObject::connect(&notifier, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
        Mcp::Channels channels(options.legacy, console);
#if MCP_UNIX
        Mcp::Local local;
        if (!options.name.isEmpty()) {
            if (!local.listen(options.name, channels)) {
                console.failure("socket_unavailable");
                return 1;
            }
            console.ready(QStringLiteral("unix"), QString::fromLatin1(options.name));
        } else
#endif
        {
            if (!isatty(STDOUT_FILENO) && fcntl(STDOUT_FILENO, F_SETFL, fcntl(STDOUT_FILENO, F_GETFL) | O_NONBLOCK)) return 1;
            console.ready(QStringLiteral("stdio"));
            channels.attach(STDIN_FILENO, STDOUT_FILENO);
        }
        const int result = app.exec();
        channels.shutdown();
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
