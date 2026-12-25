#include "shellcompletion.h"
#include <QByteArray>
#include <QStringList>
#include <cstdio>
#include <unistd.h>

namespace Terminal {
namespace {
struct Request {
    ShellClient client;
    QStringList before, after;
    QString prefix, suffix;
};

struct Candidate {
    QString kind, word, description;
};

QList<Candidate> candidates(const Request &) {
    return {};
}
}

int shellCompletion(ShellClient client, int argc, char **argv) {
    // Read the original argv before Qt can consume application switches.
    if (argc != 3 || QByteArray(argv[1]) != "--complete-v1" || isatty(STDIN_FILENO)) return 2;
    bool ok;
    const auto index = QByteArray(argv[2]).toInt(&ok);
    if (!ok || index < 0 || index > 1022 || QByteArray::number(index) != argv[2]) return 2;

    constexpr int limit = 65536;
    QByteArray input(limit + 1, Qt::Uninitialized);
    input.resize(std::fread(input.data(), 1, limit + 1, stdin));
    if (std::ferror(stdin) || input.size() > limit || !input.endsWith('\0') || !input.isValidUtf8())
        return 2;
    input.chop(1);
    const auto fields = QString::fromUtf8(input).split(QChar::Null);
    if (fields.size() > 1024 || fields.size() < index + 2) return 2;
    const Request request{client, fields.mid(0, index), fields.mid(index + 2),
                          fields[index], fields[index + 1]};
    QByteArray output;
    for (const auto &item : candidates(request)) {
        auto printable = [](const QString &text) {
            for (const auto c : text)
                if (c.category() == QChar::Other_Control) return false;
            return true;
        };
        const auto summary = item.description.simplified().left(160);
        if (!printable(item.word) || !printable(summary)) continue;
        const auto line = (item.kind + '\t' + item.word + '\t' + summary + '\n').toUtf8();
        if (output.size() + line.size() > limit) break;
        output += line;
    }
    return std::fwrite(output.constData(), 1, output.size(), stdout) == size_t(output.size()) ? 0 : 2;
}
}
