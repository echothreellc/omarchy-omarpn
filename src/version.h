#pragma once

#include <cstdio>
#include <string_view>

// Handle shell queries before Qt, the display, or a session is initialized.
inline bool printVersionIfRequested(int argc, char **argv, const char *name) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view option(argv[i]);
        if (option == "--") break;
        if (option == "--version" || option == "-v") {
            std::printf("%s %s\n", name, OMARPN_VERSION);
            return true;
        }
    }
    return false;
}
