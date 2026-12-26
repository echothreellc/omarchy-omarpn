#pragma once

namespace Terminal {
enum class ShellClient { Cli, Tui };
int shellCompletion(ShellClient client, int argc, char **argv);
}
