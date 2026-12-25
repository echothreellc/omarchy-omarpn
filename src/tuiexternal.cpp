#include "tuiworkspace.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <cwchar>

namespace Tui {
void Workspace::externalEditor(Screen &screen) {
    auto command = qEnvironmentVariable("VISUAL").trimmed();
    if (command.isEmpty()) command = qEnvironmentVariable("EDITOR").trimmed();
    auto args = QProcess::splitCommand(command);
    if (args.isEmpty()) {
        view.message = QObject::tr("Set VISUAL or EDITOR to edit the draft.");
        return;
    }

    // A private directory also contains editor swap files and atomic replacements.
    QTemporaryDir dir(QDir::tempPath() + "/omarpn-XXXXXX");
    if (!dir.isValid()) {
        view.message = QObject::tr("Cannot save draft.");
        return;
    }
    const auto path = dir.filePath("draft.rpn");
    QFile file(path);
    const auto original = QString::fromStdWString(draft.text).toUtf8();
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(original) != original.size() || !file.flush()) {
        view.message = QObject::tr("Cannot save draft.");
        return;
    }
    file.close();

    const auto executable = args.takeFirst();
    args.append(path);
    if (!screen.runEditor(executable, args)) {
        view.message = QObject::tr("Editor failed. Draft unchanged.");
        return;
    }

    const QFileInfo edited(path);
    if (!edited.isFile() || edited.isSymLink() || !file.open(QIODevice::ReadOnly)) {
        view.message = QObject::tr("Cannot read edited draft.");
        return;
    }
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError || !bytes.isValidUtf8()) {
        view.message = QObject::tr("Cannot read edited draft.");
        return;
    }
    auto text = QString::fromUtf8(bytes);
    text.replace("\r\n", "\n").replace('\r', '\n').replace('\t', ' ');
    const auto value = text.toStdWString();
    for (const auto c : value) {
        if (!c || (c != L'\n' && wcwidth(c) < 0)) {
            view.message = QObject::tr("Cannot read edited draft.");
            return;
        }
    }
    if (value != draft.text) draft.replace(0, draft.text.size(), value);
    view.message.clear();
    view.review = true;
}
}
