#include <charconv>
#include <cstdio>
#include <set>
#include <string_view>

namespace {
struct Options {
    unsigned port = 4848;
    const char *tokenFile = nullptr;
    bool json = false;
};

bool parse(int argc, char **argv, Options &options) {
    std::set<std::string_view> seen;
    for (int i = 1; i < argc; ++i) {
        const std::string_view key(argv[i]);
        if (!seen.insert(key).second) return false;
        if (key == "--http") continue;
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
        } else if (key == "--bind") {
            if (value != "127.0.0.1") return false;
        } else if (key == "--token-file") {
            if (value.empty() || value.front() != '/') return false;
            options.tokenFile = argv[i];
        } else return false;
    }
    return seen.count("--http");
}
}

int main(int argc, char **argv) {
    constexpr auto usage = "Usage: omarpn-mcp --http [--bind 127.0.0.1] [--port 0..65535] "
                           "[--token-file /absolute/path] [--json]\n";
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
    std::fputs("HTTP listener unavailable\n", stderr);
    return 1;
}
