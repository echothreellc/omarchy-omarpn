// One isolated RPN calculation per line. No desktop, CLI settings or session files.
#include "backend.h"
#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTextStream input(stdin), output(stdout);
    QString line;
    while (input.readLineInto(&line)) {
        Backend engine;
        const auto tokens = Backend::tokenize(line);
        for (int i = 0; i < tokens.size(); ++i) {
            const auto step = engine.instruction(tokens, i);
            engine.press(step.action, step.payload);
            if (!engine.error().isEmpty()) break;
        }
        if (!engine.error().isEmpty()) output << "!" << engine.error();
        else output << engine.press("copy").copyText;
        output << Qt::endl;
    }
}
