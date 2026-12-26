#pragma once

#include <cstdio>
#include <string_view>

// Handle shell queries before Qt, the display, or a session is initialized.
inline bool printVersionIfRequested(int argc, char **argv, const char *name) {
    if (argc != 2) return false;
    const std::string_view option(argv[1]);
    if (option != "--version" && option != "-v") return false;
    std::printf("%s %s\n", name, OMARPN_VERSION);
    return true;
}
