#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPalette>
#include <QProcess>
#include <QSettings>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScreen>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "restricted.h"
#include "calculatorview.h"
#include "desktopsession.h"
#include "floating.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    // The test may replace the response as soon as it sees the call.
    write(command, "#!/bin/bash\ncat '" + directory.toUtf8() + "/response.json'\necho >> '"
                       + directory.toUtf8() + "/calls'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr" && word != "QT_TR_NOOP") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

// Exercise the underlying decoder independently of the outer integrity check.
static QByteArray legacyPayload(const QByteArray &record) {
    return record.sliced(8, record.size() - 8 - 32);
}

class OmaRPNTests : public QObject {
    Q_OBJECT

private slots:
    void init() { QLocale::setDefault(QLocale::c()); }

    void initTestCase() { QQuickStyle::setStyle("Material"); }
    void personalityEquivalence() {
        Backend rpn, alg, fun;
        for (auto *b : {&rpn, &alg, &fun}) b->configure("significant", 3);
        rpn.press("paste", "1");
        rpn.press("paste", "3");
        rpn.press("/");
        QCOMPARE(alg.expression("1/3"), QString());
        QCOMPARE(fun.expression("1/3", nullptr, Backend::Syntax::Functional), QString());
        QCOMPARE(alg.rows(true), rpn.rows(true));
        QCOMPARE(fun.rows(true), rpn.rows(true));
        QCOMPARE(fun.expression("1/0"), QString("Division by zero"));
        QCOMPARE(fun.error(), QString("Division by zero"));
        QCOMPARE(fun.expression("1+1"), QString());
        QVERIFY(fun.error().isEmpty());
    }

    void functionalExpressions() {
        Backend b;
        const auto fun = Backend::Syntax::Functional;
        const auto run = [&](const QString &text) { return b.expression(text, nullptr, fun); };
        QCOMPARE(run("Sqrt[Power[3,2]+4^2]"), QString());
        QCOMPARE(b.rows().last(), "5");
        QCOMPARE(run("Log[1+1,Power[2,10]]"), QString());
        QCOMPARE(b.rows().last(), "10");
        QCOMPARE(run("Sin[Pi/2]+Log[E]+Factorial[4]"), QString());
        QCOMPARE(b.rows().last(), "26");
        QVERIFY(b.degrees());
        const auto saved = b.saveWithHistory();
        for (const auto &bad : {"Log[1,8]", "sqrt[9]", "Sqrt(9)", "Sqrt[]", "Power[3]",
                                "2 Pi", "Sin[Pi", "Sin[0,1]", "f(x)=x", "Sqrt[-1]"})
            QVERIFY2(!run(bad).isEmpty(), bad);
        QCOMPARE(b.saveWithHistory(), saved);
        QCOMPARE(Backend::expressionTokens("Log[2,8]", fun), QStringList({"8", "2", "logx"}));
        QVERIFY(Backend::algebraFunctions(fun).contains("Power"));
    }

    void compiledExpressions() {
        QCOMPARE(Backend::expressionTokens("sq(3)+4"), QStringList({"3", "square", "4", "+"}));
        for (const auto &bad : {"x", "f(x)=x", "f(1)", "((2"})
            QVERIFY(Backend::expressionTokens(bad).isEmpty());
    }

    void directExpression() {
        Backend b;
        b.press("paste", "7");
        QCOMPARE(b.expression("sqrt(3^2+4^2)"), QString());
        QCOMPARE(b.rows(), QStringList({"7", "5"}));
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"7"});
        const auto saved = b.saveWithHistory();
        Backend::SourceRange at{};
        QVERIFY(!b.expression("2+1/0", &at).isEmpty());
        QCOMPARE(at.start, 3);
        for (const auto &bad : {"", "2+", "f(x)=x", "3 4 +", "unknown"})
            QVERIFY(!b.expression(bad).isEmpty());
        QCOMPARE(saved, b.saveWithHistory());
        b.press("redo");
        b.press("lastx");
        QCOMPARE(b.rows().last(), "7");
        QCOMPARE(b.expression("-2^2+2^3^2"), QString());
        QCOMPARE(b.rows().last(), "508");
        while (b.rows().size() < 99) b.press("dup");
        QCOMPARE(b.expression("root(81,2)"), QString());
        QCOMPARE(b.rows().last(), "9");
        QVERIFY(!b.expression("1").isEmpty());
    }

    void restrictedAcceptance() {
        using namespace Restricted;
        Backend b;
        b.configure("significant", 3);
        b.press("rad");
        b.press("paste", "1/3_m");
        b.press("enter");
        b.press("stoA");
        b.press("paste", "7");
        b.press("paste", "2");
        b.press("-");
        QVERIFY(b.error().isEmpty());
        const auto before = b.save();
        const int depth = b.undoDepth();
        const Target request(b);
        const auto third = Calculation::evaluate(Profile::Story, {"1", "3", "/"});
        QCOMPARE(b.save(), before);
        QSignalSpy changes(&b, &Backend::changed);
        QCOMPARE(request.accept(third), Acceptance::Accepted);
        QCOMPARE(changes.size(), 1);
        QCOMPARE(b.undoDepth(), depth + 1);
        QCOMPARE(b.rows().last(), "0.333");
        QCOMPARE(b.press("copy").copyText, third.fullText());
        QCOMPARE(b.angleUnit(), "RAD");
        QCOMPARE(b.memory(true).first(), "1/3_m");
        const auto after = b.save();
        QCOMPARE(request.accept(third), Acceptance::Stale);
        b.press("undo");
        QCOMPARE(b.save(), before);
        QCOMPARE(request.accept(third), Acceptance::Stale);
        b.press("redo");
        QCOMPARE(b.save(), after);
        b.press("lastx");
        QCOMPARE(b.press("copy").copyText, "2");
    }

    void restrictedRejection() {
        using namespace Restricted;
        Backend b;
        const auto result = Calculation::evaluate(Profile::MCP, {"42"});
        const Target prior(b);
        QVERIFY(b.restore(b.save()));
        QCOMPARE(prior.accept(result), Acceptance::Stale);
        const Target idle(b);
        b.press("7");
        const auto editing = b.saveWithHistory();
        QCOMPARE(idle.accept(result), Acceptance::Stale);
        QCOMPARE(Target(b).accept(result), Acceptance::Editing);
        QCOMPARE(b.saveWithHistory(), editing);
        b.press("undo");
        const auto undone = b.saveWithHistory();
        const Target current(b);
        QCOMPARE(current.accept(Calculation::evaluate(Profile::Story, {"dup"})), Acceptance::Invalid);
        QCOMPARE(b.saveWithHistory(), undone);
        QVERIFY(b.canRedo());
        QCOMPARE(current.accept(result), Acceptance::Accepted);
        QVERIFY(!b.canRedo());

        for (int i = 1; i < 100; ++i) b.press("enter");
        QCOMPARE(b.rows().size(), 100);
        const auto full = b.saveWithHistory();
        QCOMPARE(Target(b).accept(result), Acceptance::Full);
        QCOMPARE(b.saveWithHistory(), full);
        b.press("undo");
        QCOMPARE(Target(b).accept(result), Acceptance::Accepted);
        QCOMPARE(b.rows().size(), 100);
    }

    void restrictedUnits() {
        using namespace Restricted;
        auto run = [](QStringList tokens) {
            return Calculation::evaluate(Profile::Story, tokens, {}, QDeadlineTimer::Forever, {"sin"}, 0, true);
        };
        const auto speed = run({"180_mi","2_hr","30_min","+","/","1_km/hr","convert"});
        QCOMPARE(speed.unit(), "km/hr");
        QCOMPARE(speed.fullText(), "115.872768");
        QCOMPARE(run({"1_m","1_s","+ "}).error(), Error::InvalidToken);
        QCOMPARE(run({"1_m","1_s","+"}).error(), Error::Arithmetic);
        QCOMPARE(run({"1_m","sin"}).error(), Error::Arithmetic);
        QCOMPARE(run({"1_m","100_cm","/"}).fullText(), "1");
        QCOMPARE(run({"30_deg","sin"}).display(), "0.5");
        QCOMPARE(run({"32_degF","1_degC","convert"}).fullText(), "0");
        QCOMPARE(run({"32_degF","1_degF","-"}).error(), Error::Arithmetic);
        QCOMPARE(run({"1_bad"}).error(), Error::InvalidToken);
        QCOMPARE(run({"1_m","1_cm","convert","1_ft","convert"}).error(), Error::InvalidToken);
        QCOMPARE(Calculation::evaluate(Profile::MCP, {"1_m"}, {}, QDeadlineTimer::Forever, {}, 360, true).error(), Error::InvalidToken);
    }

    void restrictedMcpPresentation() {
        using namespace Restricted;
        auto calculate = [](QStringList tokens) { return Calculation::evaluate(Profile::MCP, tokens); };
        QCOMPARE(calculate({"1", "+"}).resultCount(), 1);
        QCOMPARE(calculate({"2", "4096", "1", "+", "^"}).error(), Error::Magnitude);
        QCOMPARE(calculate({"5","2","comb"}).fullText(), "10");
        QCOMPARE(calculate({"5","2","perm"}).fullText(), "20");
        QCOMPARE(calculate({"5","6","perm"}).error(), Error::Arithmetic);
        QCOMPARE(calculate({"2", "10", "^"}).fullText(), "1024");
        QCOMPARE(calculate({"pi"}).fullText(), Decimal::pi());
        QCOMPARE(calculate({"euler"}).fullText(), Decimal::calculate("exp","1","0",0).value);
        const auto failure = calculate({"8","2","/","0","/"});
        QCOMPARE(failure.errorIndex(), 4);
        QVERIFY(failure.display(3).isEmpty());
        QCOMPARE(calculate({"1","2","+","+"}).errorIndex(), 3);
        QCOMPARE(calculate({"3","4","bad"}).errorIndex(), 2);
        QCOMPARE(calculate(QStringList(101, "1")).errorIndex(), 100);
        QCOMPARE(calculate(QStringList{"1"} + QStringList(512, "sin")).error(), Error::WorkLimit);
        QCOMPARE(calculate(QStringList{"1"} + QStringList(1023, "sqrt")).fullText(), "1");
        QCOMPARE(calculate({"1","2"}).errorIndex(), -1);
        const auto third = calculate({"1","3","/"});
        QCOMPARE(third.errorIndex(), -1);
        QVERIFY(third.display(0).isEmpty());
        QVERIFY(third.display(65).isEmpty());
        QCOMPARE(third.display(1), "0.3");
        QCOMPARE(third.display(64), "0." + QString(64, '3'));
        QCOMPARE(third.fullText(), third.display(64));
        QCOMPARE(third.display(), "0.3333333333");
        QCOMPARE(calculate({"1","8","/"}).display(2), "0.13");
        QCOMPARE(calculate({"-0.125"}).display(2), "-0.13");
        QCOMPARE(calculate({"999.5"}).display(3), "1e3");
        QCOMPARE(calculate({"0.00009995"}).display(3), "0.0001");
        QCOMPARE(calculate({"0.00001"}).display(1), "1e-5");
        QCOMPARE(calculate({"-0"}).display(1), "0");
    }

    void restrictedEvaluation() {
        using namespace Restricted;
        for (auto profile : {Profile::Story, Profile::MCP}) {
            for (const auto &op : catalog(profile)) {
                const auto result = Calculation::evaluate(profile, op.example);
                QCOMPARE(result.error(), Error::None);
                if (!op.operands.isEmpty()) QCOMPARE(result.fullText(), op.expected);
                QCOMPARE(result.display(), op.expected);
            }
        }
        const auto story = Profile::Story;
        QCOMPARE(Calculation::evaluate(story, {"180", "2", "30", "60", "/", "+", "/"}).fullText(), "72");
        QCOMPARE(Calculation::evaluate(story, {"-1.25", "+2", "*"}).fullText(), "-2.5");
        const auto third = Calculation::evaluate(story, {"1", "3", "/"});
        QCOMPARE(third.fullText(), "0." + QString(64, '3'));
        QCOMPARE(third.display(), "0.3333333333");
        QCOMPARE(Calculation::evaluate(story, {"1", "0", "/"}).arithmeticError(), Decimal::Error::DivisionByZero);
        QCOMPARE(Calculation::evaluate(story, {"-1", "sqrt"}).arithmeticError(), Decimal::Error::NegativeSquareRoot);
        QCOMPARE(Calculation::evaluate(static_cast<Profile>(99), {"1"}).error(), Error::InvalidProfile);

        for (const auto &bad : QStringList{"", "1 2", " 2", "2\n", "1e3", "1.", ".1", "1,2", "１", "1_m",
                                           "1/2", "NaN", "Inf", "√", "SQRT", "'x'", "sto", "dup", "if",
                                           "<< 1 >>", "/save", "hex", QString(65, '1'), QString(67, '2')}) {
            for (int i = 0; i < 3; ++i) {
                QStringList tokens{"1", "2", "+"};
                tokens[i] = bad;
                QCOMPARE(Calculation::evaluate(story, tokens).error(), Error::InvalidToken);
            }
        }
        // A trailing forbidden command wins over the earlier arithmetic error.
        QCOMPARE(Calculation::evaluate(story, {"1", "0", "/", "/save"}).error(), Error::InvalidToken);
        QCOMPARE(Calculation::evaluate(story, {"1", "-"}).error(), Error::Underflow);
        QCOMPARE(Calculation::evaluate(story, {}).error(), Error::ResultCount);
        QCOMPARE(Calculation::evaluate(story, {"1", "2"}).error(), Error::ResultCount);
    }

    void restrictedLimits() {
        using namespace Restricted;
        const auto story = Profile::Story;
        QStringList tokens(32, "1");
        tokens += QStringList(31, "*");
        tokens += QStringList(65, "sqrt");
        QCOMPARE(Calculation::evaluate(story, tokens).fullText(), "1");
        tokens.append("sqrt");
        QCOMPARE(Calculation::evaluate(story, tokens).error(), Error::TokenLimit);
        QCOMPARE(Calculation::evaluate(story, QStringList(33, "1")).error(), Error::DepthLimit);

        const QString large = "1" + QString(63, '0');
        const QString tiny = "+0." + QString(62, '0') + "1";
        for (const auto &factor : {large, tiny}) {
            QStringList product{factor};
            for (int i = 0; i < 3; ++i) product << factor << "*";
            QCOMPARE(Calculation::evaluate(story, product).error(), Error::None);
            product << factor << "*" << "0" << "*";
            QCOMPARE(Calculation::evaluate(story, product).error(), Error::Magnitude);
        }
        int checks = 0;
        const auto stopped = Calculation::evaluate(story, {"1", "0", "/"}, [&] { return ++checks == 3; });
        QCOMPARE(stopped.error(), Error::Cancelled);
        QVERIFY(stopped.fullText().isEmpty());
        QCOMPARE(Calculation::evaluate(story, {"1"}, {}, QDeadlineTimer(0)).error(), Error::Timeout);
    }

    void restrictedCatalog() {
        using namespace Restricted;
        for (auto profile : {Profile::Story, Profile::MCP}) {
            QStringList tokens;
            for (const auto &op : catalog(profile)) {
                tokens << op.token;
                QCOMPARE(op.example.last(), op.token);
                QCOMPARE(op.operands.size(), op.example.size() - 1);
                QCOMPARE(op.result, Type::Real);
                for (auto type : op.operands) QCOMPARE(type, Type::Real);
            }
            QStringList expected{"+", "-", "*", "/", "sqrt"};
            if (profile == Profile::MCP)
                expected << "^" << "square" << "root" << "ln" << "log" << "logx" << "exp" << "ten"
                         << "abs" << "neg" << "inv" << "fact" << "pi" << "euler" << "sin" << "cos" << "tan"
                         << "asin" << "acos" << "atan" << "sinh" << "cosh" << "tanh" << "asinh" << "acosh"
                         << "atanh" << "comb" << "perm";
            QCOMPARE(tokens, expected);
        }
        QVERIFY(catalog(static_cast<Profile>(99)).isEmpty());
    }

#ifdef Q_OS_LINUX
    void onlyRememberFloatingSize() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto command = fakeHyprctl(dir.path());
        const auto response = dir.filePath("response.json");
        const auto calls = dir.filePath("calls");
        QQuickWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QList<QSize> sizes;
        watchFloatingSize(&window, command, [&](QSize size) { sizes.append(size); });
        auto resize = [&](bool floating, int fullscreen, int clientState, int width) {
            const auto clients = QStringLiteral(
                R"([{"pid":-1,"floating":true,"fullscreen":0,"size":[500,800]},)"
                R"({"pid":%1,"floating":%2,"fullscreen":%3,"fullscreenClient":%4,"size":[%5,710]}])")
                .arg(QCoreApplication::applicationPid()).arg(floating ? "true" : "false")
                .arg(fullscreen).arg(clientState).arg(width);
            QVERIFY(write(response, clients.toUtf8()));
            const auto count = lines(calls);
            window.resize(width, 710);
            QTRY_VERIFY(lines(calls) > count);
        };
        resize(true, 0, 0, 380);
        QTRY_COMPARE(sizes.size(), 1);
        resize(false, 0, 0, 390);
        resize(true, 2, 2, 400);
        resize(true, 1, 0, 410);
        resize(true, 0, 2, 420);
        resize(true, 0, 0, 430);
        QTRY_COMPARE(sizes.size(), 2);
        QCOMPARE(sizes.first(), QSize(380, 710));
        QCOMPARE(sizes.last(), QSize(430, 710));
    }

    void resetFloatingSize() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto command = dir.filePath("hyprctl");
        const auto log = command + ".calls";
        QVERIFY(write(command, "#!/bin/sh\necho \"$@\" >> \"$0.calls\"\ncat \"$0.json\"\n"));
        QVERIFY(QFile::setPermissions(command, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        QQuickWindow window;
        FloatingWindow control(&window, command);
        const auto pid = QByteArray::number(QCoreApplication::applicationPid());
        const auto client = "[{\"pid\":" + pid + ",\"fullscreen\":0,\"size\":[380,710],\"floating\":";
        QVERIFY(write(command + ".json", client + "false}]"));
        control.resetSize(416, 620);
        QTRY_VERIFY(control.findChildren<QProcess *>().isEmpty());
        QCOMPARE(lines(log), 1);
        QVERIFY(write(command + ".json", client + "true}]"));
        control.resetSize(416, 620);
        QTRY_VERIFY(control.findChildren<QProcess *>().isEmpty());
        QCOMPARE(lines(log), 3);
        QFile file(log);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto calls = file.readAll();
        QVERIFY(calls.contains("window.resize({ window = \"pid:" + pid + "\", x = 416, y = 620, relative = false"));
        QVERIFY(!calls.contains("window.float"));
    }

    void floatingTargetsOnlyThisProcessOnce() {
        QTemporaryDir dir;
        const QString command = dir.filePath("hyprctl");
        QVERIFY(write(command, "#!/bin/sh\necho \"$@\" >> \"$0.calls\"\n"));
        QVERIFY(QFile::setPermissions(command, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        QQuickWindow window;
        window.resize(416, 620);
        floatOnFirstFrame(&window, command);
        const QString log = command + ".calls";
        QVERIFY(!QFile::exists(log));
        window.show();
        QTRY_COMPARE(lines(log), 1);
        QFile file(log);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto batch = file.readAll();
        QCOMPARE(batch.count("window = \"pid:" + QByteArray::number(QCoreApplication::applicationPid()) + "\""), 3);
        QVERIFY(batch.startsWith("--batch dispatch hl.dsp.window.float"));
        QVERIFY(batch.contains("action = \"on\""));
        QVERIFY(batch.contains("resize") && batch.contains("x = 416, y = 620, relative = false"));
        QVERIFY(batch.contains("window.center"));
        window.resize(350, 600);
        window.update();
        QTest::qWait(80);
        QCOMPARE(lines(log), 1);
    }
#endif
    void themeReloadsAfterInstallation() {
        QTemporaryDir dir;
        const auto current = dir.filePath("current");
        const auto path = current + "/theme";
        auto theme = std::make_unique<Theme>(current);
        QVERIFY(QDir().mkpath(path));
        QVERIFY(write(path + "/colors.toml", "# ignored\nbg = #fafafa\n"));
        QTRY_VERIFY(theme->light());
        QVERIFY(write(path + "/colors.toml", "bg = #111111\n"));
        QTRY_VERIFY(!theme->light());
        QVERIFY(write(path + "/light.mode", ""));
        QTRY_VERIFY(theme->light());
    }

    void translationRules() {
        QCOMPARE(Translator::pluralCategory("ar", 0), QString("zero"));
        QCOMPARE(Translator::pluralCategory("ar", 2), QString("two"));
        QCOMPARE(Translator::pluralCategory("ar", 9), QString("few"));
        QCOMPARE(Translator::pluralCategory("ar", 15), QString("many"));
        QCOMPARE(Translator::formatLocale("de-AT"), QLocale("de_AT"));
        QTemporaryDir dir;
        auto translator = std::make_unique<Translator>(dir.filePath("language"), dir.path());
        QCOMPARE(QLocale().decimalPoint(), QLocale::system().decimalPoint());
        // Selecting English replaces the system format even if the UI was already English.
        QSignalSpy changes(translator.get(), &Translator::changed);
        QVERIFY(write(dir.filePath("language"), "en"));
        QTRY_COMPARE(changes.size(), 1);
        QCOMPARE(QLocale().decimalPoint(), Translator::formatLocale("en").decimalPoint());
        changes.clear();
        QVERIFY(write(dir.filePath("language"), "en"));
        QTest::qWait(180);
        QCOMPARE(changes.size(), 0);
    }

    void significantDigits() {
        Backend b;
        b.press("pi");
        b.press("enter");
        b.press("stoA");
        const auto original = b.save();
        QCOMPARE(b.rows(), QStringList{"3.141592654"});
        b.configure("significant", 3);
        QCOMPARE(b.rows(), QStringList{"3.14"});
        QCOMPARE(b.memory().first(), QString("3.14"));
        b.configure("significant", 0);
        QCOMPARE(b.rows(), QStringList{"3"});
        QCOMPARE(b.save(), original);
        QVERIFY(b.press("copy").copyText.startsWith("3.14159265358979323846"));
        b.press("A");
        b.press("-");
        QCOMPARE(b.rows(), QStringList{"0"});
        b.press("undo");
        b.configure("significant", 30);
        QCOMPARE(b.rows().first(), QString("3.1415926535897932385"));

        b.configure("significant", 3);
        auto check = [&](QString input, QString expected) {
            b.press("clear");
            b.press("paste", input);
            QCOMPARE(b.rows(), QStringList{expected});
        };
        check("-1.005", "-1.01");
        check("9.999", "10");
        check("999.5", "1e3");
        check("0.00009999", "0.0001");
        check("0.00001234", "1.23e-5");
        check("9.999e10000", "1e10001");
        b.press("clear");
        for (auto k : {"1",".","2","3","4","5"}) b.press(k);
        QCOMPARE(b.rows(), QStringList{"1.2345"});
        b.press("enter");
        QCOMPARE(b.rows(), QStringList{"1.23"});
        b.configure("notation", 1);
        QCOMPARE(b.rows(), QStringList{"1.23"});
        b.configure("places", 4);
        QCOMPARE(b.rows(), QStringList{"1.2345"});
        b.configure("notation", 0);
        QCOMPARE(b.rows(), QStringList{"1.23"});
    }

    void decimalSeparatorFollowsLocale() {
        QTemporaryDir dir;
        const auto path = dir.filePath("language");
        QVERIFY(write(path, "en-US\n"));
        Translator translator(path);
        Backend b;
        connect(&translator, &Translator::changed, &b, &Backend::changed);
        for (auto key : {"1", ".", "5", "stoA", "A", "2", ".", "3"}) b.press(key);
        QCOMPARE(b.rows(), QStringList({"1.5", "2.3"}));
        const auto saved = b.save();
        QSignalSpy changed(&b, &Backend::changed);
        QVERIFY(write(path, "de-DE\n"));
        QTRY_VERIFY(!changed.isEmpty());
        QCOMPARE(b.rows(), QStringList({"1,5", "2,3"}));
        QCOMPARE(b.memory().first(), QString("1,5"));
        QCOMPARE(b.press("copy").copyText, QString("2.3"));
        b.configure("separator", 2);
        QCOMPARE(b.rows().last(), QString("2.3"));
        b.configure("separator", 0);
        QCOMPARE(b.rows().last(), QString("2,3"));
        QCOMPARE(b.save(), saved);
    }

    void displayPreferences() {
        Backend b;
        auto check = [&](QString value, QString expected) {
            b.press("clear");
            b.press("paste", value);
            QCOMPARE(b.rows(), QStringList{expected});
            QCOMPARE(b.press("copy").copyText, value);
        };
        b.configure("group", true);
        check("-1234567.125", "-1,234,567.125");
        b.configure("separator", 1);
        check("1234567.125", "1.234.567,125");
        b.press(".");
        QCOMPARE(b.rows().last(), QString("0,"));
        b.configure("separator", 2);
        b.configure("notation", 1);
        check("1.005", "1.01");
        check("9.999", "10.00");
        check("0.02", "0.02");
        check("1e-5", "1.00e-5");
        check("0", "0.00");
        b.configure("notation", 2);
        check("9.999", "1.00e+1");
        check("-0.0314", "-3.14e-2");
        b.configure("notation", 3);
        check("1.23e-5", "12.30e-6");
        check("999.999", "1.00e+3");
        check("9.999", "10.00e+0");
        b.configure("places", 0);
        check("12.9", "13e+0");
        b.configure("places", 999);
        QCOMPARE(b.options()["places"].toInt(), 15);
    }

    void lineEntryAndRoll() {
        Backend b;
        for (auto k : {"1","space","2","space","3","space","4","space","3"}) b.press(k);
        QCOMPARE(b.rows(), QStringList{"1 2 3 4 3"});
        Backend c;
        c.restore(b.save());
        c.press("roll");
        QCOMPARE(c.rows(), QStringList({"1","3","4","2"}));
        c.press("undo");
        QCOMPARE(c.rows(), b.rows());
        for (auto k : {"back","back","back","4","space",".","5","e","3","neg","enter"}) c.press(k);
        QCOMPARE(c.rows(), QStringList({"1","2","3","4","0.0005"}));
        c.press("1");
        c.press("roll");
        QCOMPARE(c.rows().last(), QString("0.0005"));
        for (auto k : {"0","roll"}) c.press(k);
        QVERIFY(!c.error().isEmpty());
        QVERIFY(c.editing());
    }

    void epochTimestamps() {
        for (const auto shift : {"left", "right"}) {
            const int divisor = QString(shift) == "left" ? 1000 : 1;
            for (const auto base : {2, 8, 10, 16}) {
                Backend b;
                b.press("base");
                b.press(base == 2 ? "A" : base == 8 ? "B" : base == 10 ? "C" : "D");
                b.press("1");
                b.press(shift);
                const auto start = QDateTime::currentMSecsSinceEpoch();
                b.press(".");
                const auto end = QDateTime::currentMSecsSinceEpoch();
                QCOMPARE(b.rows().size(), 2);
                const auto value = b.press("copy").copyText;
                const auto time = value.toLongLong();
                QVERIFY(time >= start / divisor && time <= end / divisor);
                b.press("undo");
                QVERIFY(b.editing());
                QCOMPARE(b.rows(), QStringList{"1"});
                b.press("redo");
                QCOMPARE(b.press("copy").copyText, value);
            }
        }
    }

    void randomValueAndRedo() {
        Backend b;
        b.press("random");
        bool ok;
        auto x = b.rows().last().toDouble(&ok);
        QVERIFY(ok && x >= 0 && x < 1);
        const auto saved = b.save();
        b.press("undo");
        QVERIFY(b.rows().isEmpty());
        b.press("redo");
        QCOMPARE(b.save(), saved);
    }

    void quantities() {
        Backend b;
        auto check = [&](const QString &input, const QString &expected) {
            b.press("clear");
            for (const auto &token : input.split(' ')) {
                if (token[0].isDigit() || (token.startsWith('-') && token.size() > 1)) b.press("paste", token);
                else b.press(token);
                QVERIFY2(b.error().isEmpty(), qPrintable(input));
            }
            QCOMPARE(b.press("copy").copyText, expected);
        };
        check("1_° 0_arcmin convert", "60_arcmin");
        check("1_′ 0_arcsec convert", "60_arcsec");
        check("rad 90_° sin", "1");
        check("180_° cos", "-1");
        check("162000_″ tan", "1");
        check("0_rad cos", "1");
        check("100_grad sin", "1");
        check("grad 100 sin", "1");
        check("1 asin", "100");
        check("0 acos", "100");
        check("1 atan", "50");
        Backend restored;
        restored.restore(b.save());
        QCOMPARE(restored.angleUnit(), "GRAD");
        restored.press("paste", "5400_arcmin");
        const auto before = restored.save();
        restored.press("tan");
        QVERIFY(!restored.error().isEmpty());
        QCOMPARE(restored.save(), before);
        restored.press("sin");
        QCOMPARE(restored.rows().last(), "1");
        check("2_ft 3_in +", "27_in");
        check("1_m 25_cm -", "75_cm");
        check("1/2_ft 0_in convert", "6_in");
        check("60_mph 1_m/s convert", "26.8224_m/s");
        check("1_kg*m/s^2 2_N convert", "1_N");
        check("1_N ubase", "1_kg*m/s^2");
        check("1_Hz ubase", "1_1/s");
        check("1_1/s 1_Hz convert", "1_Hz");
        check("1_m^2 1_cm^2 convert", "10000_cm^2");
        check("1_s^-1 1_Hz convert", "1_Hz");
        check("1_lb 1_kg convert", "0.45359237_kg");
        check("1_gal 1_L convert", "3.785411784_L");
        check("1_galUK 1_L convert", "4.54609_L");
        check("1_hp 1_W convert", "745.69987158227022_W");
        check("1_atm 1_torr convert", "760_torr");
        check("1_kWh 1_J convert", "3600000_J");
        check("1_A 12_V * 1_W convert", "12_W");
        check("1_uF 1_F convert", "1e-6_F");
        check("0_degC 1_degF convert", "32_degF");
        check("1_°F", "1_degF");
        check("32_°F 1_°C convert", "0_degC");
        check("100_°C 1_degF convert", "212_degF");
        check("-40_degF 1_°C convert", "-40_degC");
        check("32 unit:°F unit:°C", "0_degC");
        check("212_degF 1_degC convert", "100_degC");
        check("-40_degF 1_degC convert", "-40_degC");
        check("0_degC ubase", "273.15_K");
        check("2_m neg", "-2_m");
        check("3_m square", "9_m^2");
        check("2_s inv", "0.5_1/s");
        check("2_km 5_m /", "400");
        check("2 3_m *", "6_m");
        check("3_m 2 /", "1.5_m");
        check("2_m 3_m *", "6_m^2");
        check("10 2_m /", "5_1/m");
        check("8 2 /", "4");
        check("1 unit:ft unit:in", "12_in");
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"1_ft"});
        b.press("redo");
        QCOMPARE(b.rows(), QStringList{"12_in"});
    }

    void quantityStorageAndErrors() {
        Backend b;
        b.press("paste", "1/3_m");
        b.press("enter");
        b.press("stoA");
        b.press("sto", "width");
        b.press("paste", "1.234567890123456789_km");
        Backend restored;
        restored.restore(b.save());
        QCOMPARE(restored.save(), b.save());
        QCOMPARE(restored.press("copy").copyText, QString("1.234567890123456789_km"));
        QCOMPARE(restored.memory().first(), QString("1/3_m"));
        QCOMPARE(restored.variables(true)["width"].toString(), QString("1/3_m"));
        restored.press("rcl", "width");
        restored.press("A");
        QCOMPARE(restored.rows().last(), QString("1/3_m"));
        auto fails = [&](QString key, QString payload = {}) {
            const auto saved = b.save();
            b.press(key, payload);
            QVERIFY2(!b.error().isEmpty(), qPrintable(key + payload));
            QCOMPARE(b.save(), saved);
        };
        for (auto text : {"1_", "1_unknown", "1_m+", "1_m/", "1_m^0", "1_m^13",
                          "1_m//s", "1_degC/s", "1_°C/s", "1_°f", "1_°x", "#1d_m", "1_m_s"}) fails("paste", text);
        fails("paste", "1_" + QString(129, 'm'));
        fails("unit:s");
        fails("unit:bad");
        fails("sig+");
        fails("r2b");
        fails("stws");
        fails("sin");
        b.press("paste", "1_s");
        fails("roll");
        fails("convert");
        fails("+");
        b.press("undo");
        QCOMPARE(b.rows().size(), 1);
        b.press("paste", "0_s");
        fails("/");
        b.press("paste", "#3d");
        fails("*");
        b.press("paste", "1_degC");
        b.press("paste", "1_degF");
        fails("+");
        fails("*");
        b.press("paste", "1_m^12");
        fails("square");
        b.press("4");
        fails("ubase");
        fails("convert");
        QVERIFY(b.editing());
        b.press("unit:m");
        QCOMPARE(b.rows().last(), QString("4_m"));
    }

    void statistics() {
        Backend b;
        auto add = [&](QString text) {
            b.press("paste", text);
            b.press("sig+");
            QVERIFY(b.error().isEmpty());
        };
        auto check = [&](QString command, QString expected) {
            b.press(command);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.press("copy").copyText, expected);
            b.press("drop");
        };
        check("nsig", "0");
        b.press("paste", "42");
        b.press("enter");
        b.press("stoA");
        add("10");
        check("psdev", "0");
        check("pvar", "0");
        add("20");
        add("30");
        check("nsig", "3");
        check("mean", "20");
        check("tot", "60");
        check("minsig", "10");
        check("maxsig", "30");
        check("sdev", "10");
        check("var", "100");
        check("pvar", "66.66666666666666666666666666666666666666666666666666666666666667");
        check("psdev", "8.164965809277260327324280249019637973219824935522233761442308558");
        QCOMPARE(b.rows(), QStringList{"42"});
        b.press("sig-");
        QCOMPARE(b.rows(), QStringList({"42", "30"}));
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"42"});
        b.press("clsig");
        QCOMPARE(b.display()["observations"].toInt(), 0);
        b.press("undo");
        QCOMPARE(b.display()["observations"].toInt(), 3);
        b.press("redo");
        check("nsig", "0");
        check("A", "42");

        // Exact cancellation and variance near a large common offset.
        add("1e500");
        add("1");
        add("-1e500");
        check("tot", "1");
        b.press("clsig");
        add("1000000000000000000000000000001");
        add("1000000000000000000000000000003");
        check("var", "2");
        check("pvar", "1");
        b.press("clsig");
        add("1/3");
        add("2/3");
        check("mean", "0.5");
        b.press("sto", "answer");
        Backend restored;
        restored.restore(b.save());
        QCOMPARE(restored.save(), b.save());
        restored.press("sig-");
        QCOMPARE(restored.rows(), QStringList{"2/3"});
        restored.press("rcl", "answer");
        QCOMPARE(restored.rows().last(), QString("42"));
        b.press("clear");
        check("nsig", "2");
    }

    // HP 48G User's Guide G-36 (RCLΣ), G-46 (STOΣ), H-39 (Σ+, Σ−).
    void statisticsMatrix() {
        Backend b;
        auto fails = [&](QString key) {
            const auto saved = b.saveWithHistory();
            b.press(key);
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.saveWithHistory(), saved);
        };
        fails("rclsig");
        b.press("paste", "[1/3 7]");
        fails("stosig");
        b.press("sig+");
        b.press("paste", "[[2 8][3 9]]");
        b.press("sig+");
        QCOMPARE(b.display()["observations"].toInt(), 3);
        b.press("mean");
        QCOMPARE(b.error(), QString());
        b.press("drop");
        b.press("paste", "5");
        fails("sig+");
        b.press("drop");
        b.press("sig-");
        QCOMPARE(b.press("copy").copyText, "[3 9]");
        Backend copy;
        QVERIFY(copy.restore(b.saveWithHistory()));
        copy.press("undo");
        copy.press("rclsig");
        QCOMPARE(copy.press("copy").copyText, "[[1/3 7][2 8][3 9]]");
        b.press("sig-");
        b.press("sig-");
        QCOMPARE(b.press("copy").copyText, "[1/3 7]");
        b.press("paste", "[[4/2][3]]");
        b.press("stosig");
        QVERIFY(copy.restore(b.save()));
        copy.press("rclsig");
        QCOMPARE(copy.press("copy").copyText, "[[2/1][3]]");
        b.press("paste", "π/2");
        b.press("sig+");
        b.press("rclsig");
        QVERIFY(copy.restore(b.save()));
        b.press("clear");
        b.press("paste", "32");
        b.press("idn");
        b.press("stosig");
        b.press("paste", "32");
        b.press("idn");
        fails("sig+");

        // Older scalar sessions could exceed the array literal limit.
        QByteArray legacy;
        QDataStream out(&legacy, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(0x52504e36) << quint32(0) << QString() << quint32(6);
        for (int i = 0; i < 6; ++i) out << QString("0") << quint8(1);
        out << true << quint8(64) << quint8(10) << quint32(0) << quint32(1025);
        for (int i = 0; i < 1025; ++i) out << QString("7") << quint8(1);
        QVERIFY(b.restore(legacy));
        fails("rclsig");
        b.press("sig-");
        b.press("rclsig");
        QCOMPARE(b.error(), QString());
        QCOMPARE(b.display()["observations"].toInt(), 1024);
    }

    // HP 48G User's Guide H-13, MEAN and MINΣ return one result in
    // column order. MEDIAN is an OmaRPN extension with the same shape.
    void columnStatistics() {
        Backend b;
        auto check = [&](QString op, QString expected) {
            const auto before = b.save();
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.press("copy").copyText, expected);
            b.press("drop");
            QCOMPARE(b.save(), before);
        };
        auto fails = [&](QString op, QString error) {
            const auto before = b.saveWithHistory();
            b.press(op);
            QCOMPARE(b.error(), error);
            QCOMPARE(b.saveWithHistory(), before);
        };
        fails("median", "No observations");
        b.press("paste", "[[5 90][1 65][4 85][3 75][2 70]]");
        b.press("stosig");
        check("mean", "[3 77]");
        check("tot", "[15 385]");
        check("minsig", "[1 65]");
        check("maxsig", "[5 90]");
        check("var", "[2.5 107.5]");
        check("pvar", "[2 86]");
        check("median", "[3 75]");
        b.press("paste", "[[4 10][2 18][6 14]]");
        b.press("stosig");
        check("sdev", "[2 4]");
        check("median", "[4 14]");
        b.press("paste", "[[1/3 9 -1][2/3 3 -1]]");
        b.press("stosig");
        check("median", "[0.5 6 -1]");
        check("psdev", "[0.1666666666666666666666666666666666666666666666666666666666666667 3 0]");
        b.press("sig-");
        fails("var", "Need at least two observations");
        fails("sdev", "Need at least two observations");
        check("psdev", "[0 0 0]");
        b.press("paste", "[[1 1e10000][2 -1e10000]]");
        b.press("stosig");
        fails("pvar", "Numeric overflow");
        check("median", "[1.5 0]");
        b.press("paste", "[[10000000000000000000003][10000000000000000000000]]");
        b.press("stosig");
        check("median", "10000000000000000000001.5");
    }

    // HP 48G User's Guide H-4. HP 48GX ROM R retains ΣPAR across
    // CLΣ and STOΣ, rounds indices and checks width at calculation time.
    void pairedStatistics() {
        Backend b;
        auto push = [&](QString literal) {
            b.press("paste", literal);
            QCOMPARE(b.error(), QString());
        };
        auto load = [&](QString matrix) {
            push(matrix);
            b.press("stosig");
            QCOMPARE(b.error(), QString());
        };
        auto check = [&](QString op, QString expected) {
            const auto before = b.save();
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.press("copy").copyText, expected);
            b.press("drop");
            QCOMPARE(b.save(), before);
        };
        auto fails = [&](QString op, QString error) {
            const auto before = b.saveWithHistory();
            b.press(op);
            QCOMPARE(b.error(), error);
            QCOMPARE(b.saveWithHistory(), before);
        };
        fails("corr", "No observations");
        fails("xcol", "Need X value");
        fails("colsig", "Need X and Y values");
        load("[[1 65][2 70][3 75][4 85][5 90]]");
        check("cov", "16.25");
        // 65 / sqrt(10 * 430), evaluated at 150 decimal digits.
        check("corr", "0.9912407071619303311682956973170700135238437460289449652122207136");
        load("[[1 2]]");
        fails("cov", "Need at least two observations");
        fails("corr", "Need at least two observations");
        load("[[1 2][1 3]]");
        check("cov", "0");
        // OmaRPN treats a constant column as undefined, even for a perfect tie.
        fails("corr", "Undefined result");
        load("[[1 2][2 2]]");
        fails("corr", "Undefined result");
        load("[[1 1][2 0][3 1]]");
        check("corr", "0");
        load("[[1/3 3][2/3 0]]");
        check("cov", "-0.5");
        check("corr", "-1");
        load("[[0 0][1e10000 1e10000]]");
        fails("cov", "Numeric overflow");
        check("corr", "1");
        load("[[100000000000000000000001 9][100000000000000000000002 5]]");
        check("cov", "-2");
        check("corr", "-1");
        for (auto invalid : {"0", "-1", "1025", "#2d", "1_m", "[1]"}) {
            push(invalid);
            fails("xcol", "Invalid array index");
            b.press("drop");
        }
        push("2");
        push("0");
        fails("colsig", "Invalid array index");
        b.press("clear");
        b.press("clsig");
        push("2.5");
        push("1");
        b.press("colsig");
        QVERIFY(b.rows().isEmpty());
        const auto selected = b.save();
        b.press("undo");
        QCOMPARE(b.rows(), QStringList({"2.5", "1"}));
        b.press("redo");
        QCOMPARE(b.save(), selected);
        load("[[1 2][2 4]]");
        fails("cov", "Invalid array index");
        b.press("clsig");
        load("[[1 10 6][2 12 3][3 14 0]]");
        check("cov", "-3");
        check("mean", "[2 12 3]");
        check("corr", "-1");
        const auto saved = b.saveWithHistory();
        push("2");
        b.press("xcol");
        check("cov", "2");
        push("2");
        b.press("ycol");
        check("cov", "4");
        QVERIFY(b.restore(saved));
        check("cov", "-3");
        auto corrupt = legacyPayload(selected);
        corrupt[5] = 0;
        QVERIFY(!b.restore(corrupt));
        check("cov", "-3");
        push("2");
        b.press("ycol");
        check("cov", "-6");
    }

    // HP 48G User's Guide H-12 (LR) and H-18 (PREDX, PREDY).
    // OmaRPN refits on every prediction instead of reading cached coefficients.
    void linearRegression() {
        Backend b;
        auto push = [&](QString literal) {
            b.press("paste", literal);
            QCOMPARE(b.error(), QString());
        };
        auto load = [&](QString matrix) {
            b.press("clear");
            push(matrix);
            b.press("stosig");
            QCOMPARE(b.error(), QString());
        };
        auto check = [&](QString op, QString expected) {
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.press("copy").copyText, expected);
            b.press("drop");
        };
        auto fails = [&](QString op, QString error) {
            const auto saved = b.saveWithHistory();
            b.press(op);
            QCOMPARE(b.error(), error);
            QCOMPARE(b.saveWithHistory(), saved);
        };
        b.press("linfit");
        QCOMPARE(b.error(), QString());
        fails("lr", "No observations");
        fails("predx", "Need X value");
        load("[[1 2]]");
        fails("lr", "Need at least two observations");
        load("[[1 65][2 70][3 75][4 85][5 90]]");
        const auto data = b.save();
        b.press("lr");
        QCOMPARE(b.rows(), QStringList({"57.5", "6.5"}));
        b.press("undo");
        QCOMPARE(b.save(), data);
        b.press("redo");
        QCOMPARE(b.rows(), QStringList({"57.5", "6.5"}));
        push("6");
        check("predy", "96.5");
        push("77");
        check("predx", "3");
        check("lastx", "77");
        push("[2]");
        fails("predy", "Invalid number");
        load("[[1 2][1 3]]");
        fails("lr", "Singular fit");
        push("3");
        fails("predy", "Singular fit");
        fails("predx", "Singular fit");
        load("[[1 7][2 7]]");
        b.press("lr");
        QCOMPARE(b.rows(), QStringList({"7", "0"}));
        push("1/3");
        check("predy", "7");
        check("lastx", "1/3");
        push("7");
        fails("predx", "Division by zero");
        check("lastx", "1/3");
        load("[[0 0 5][3 1 2]]");
        push("3");
        check("predy", "1");
        push("3");
        b.press("ycol");
        push("3");
        check("predy", "2");
        push("[6 2 5]");
        b.press("sig+");
        push("20");
        check("predy", "4");
        b.press("sig-");
        b.press("drop");
        push("4");
        check("predx", "1");
        push("2");
        b.press("ycol");
        // A rounded slope or intercept would erase this small difference.
        load("[[10000000000000000000000000000000000000001 0][10000000000000000000000000000000000000004 1]]");
        push("10000000000000000000000000000000000000002");
        check("predy", "0." + QString(64, '3'));
        load("[[0 0][1e-10000 1e10000]]");
        fails("lr", "Numeric overflow");
        push("1e-10000");
        check("predy", "1e10000");
        load("[[0 1][1 3]]");
        push("4");
        for (int i = 1; i < 99; ++i) b.press("enter");
        fails("lr", "Stack full");
        b.press("enter");
        check("predy", "9");
        b.press("drop");
        b.press("lr");
        QCOMPARE(b.rows().size(), 100);
        QCOMPARE(b.rows().last(), "2");
    }

    // HP 48G Advanced User's Reference 3-363–366, UTPC/UTPF/UTPN/UTPT.
    // Reference values from mpmath at 90 digits. The degree cap is local.
    void upperTails() {
        Backend b;
        auto load = [&](QString args) {
            b.press("clear");
            for (const auto &arg : args.split(' ', Qt::SkipEmptyParts)) {
                b.press("paste", arg);
                QCOMPARE(b.error(), QString());
            }
        };
        auto check = [&](QString args, QString key, QString expected) {
            load(args);
            b.press(key);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.rows().size(), 1);
            QCOMPARE(b.press("copy").copyText, expected);
        };
        check("2 4 4", "utpn", "0.1586552539314570514147674543679620775220870332733956090126055498");
        check("0 1 30", "utpn", "4.906713927148187059533809256580190471996984941392510590063234114e-198");
        check("3 0 3", "utpn", "0");
        check("3 0 2", "utpn", "1");
        check("3 1", "utpc", "0.8012519569012008024251952946070454647015180080216612690003212681");
        check("3.5 2", "utpc", "0.7357588823428846431910475403229217348916222620635356690156736034");
        check("5 -2", "utpt", "0.9490302605850708218773194470788562846893009594171219453750412672");
        check("0.5 1", "utpt", "0.25");
        check("1 1e100", "utpt", "3.183098861837906715377675267450287240689192914809128974953346881e-101");
        check("5 7 2", "utpf", "0.1956732448668233133427062669719144985173050626578630676372731406");
        // Exact binomial sums with z = d/(d+n*x), evaluated using Python Fraction.
        // Both are exact midpoints at digit 65. Seed 4829107, case 92078 rounds down.
        check("34 42 7", "utpf", "5.459045283136773021892838831640717523645434994250535964965820312e-9");
        check("8 40 3", "utpf", "0.009863482569841297969970555364893627370292961131781339645385742188");
        check("2 4.4 2", "utpf", "0.25");
        check("2 4 -1", "utpf", "1");
        check("1000000 0", "utpc", "1");
        auto fails = [&](QString args, QString key, QString message) {
            load(args);
            const auto before = b.saveWithHistory();
            b.press(key);
            QCOMPARE(b.error(), message);
            QCOMPARE(b.saveWithHistory(), before);
        };
        fails("2 4", "utpn", "Not enough arguments");
        fails("1 [1]", "utpt", "Invalid number");
        fails("1 -1 0", "utpn", "Invalid number");
        fails("0.49 1", "utpc", "Invalid number");
        fails("1 0 1", "utpf", "Invalid number");
        fails("1000001 1", "utpt", "Invalid number");
        fails("1 1e100", "utpc", "Numeric underflow");
        fails("0 1 1e100", "utpn", "Numeric underflow");
        check("2 4 1/2", "utpf", "0.64");
        Backend restored;
        QVERIFY(restored.restore(b.saveWithHistory()));
        restored.press("lastx");
        QCOMPARE(restored.press("copy").copyText, "1/2");
        b.press("undo");
        QCOMPARE(b.press("copy").copyText, "1/2");
        b.press("redo");
        QCOMPARE(b.press("copy").copyText, "0.64");
    }

    // HP 48G Advanced User's Reference 3-37 (BESTFIT), 3-177 (LR).
    // GX ROM R confirms transformed CORR/COV, original-scale b, selection
    // by |r| on decreasing data and linear precedence for a two-row tie.
    void nonlinearRegression() {
        Backend b;
        auto run = [&](QString key, QString payload = {}) {
            b.press(key, payload);
            QCOMPARE(b.error(), QString());
        };
        auto load = [&](QString data) {
            run("clear");
            run("paste", data);
            run("stosig");
        };
        auto check = [&](QString key, QString expected) {
            run(key);
            QCOMPARE(b.press("copy").copyText, expected);
            run("drop");
        };
        auto fails = [&](QString op, QString message) {
            const auto before = b.saveWithHistory();
            b.press(op);
            QCOMPARE(b.error(), message);
            QCOMPARE(b.saveWithHistory(), before);
        };
        auto best = [&](QString data, QString model) {
            load(data);
            run("bestfit");
            QCOMPARE(b.display()["fitModel"].toString(), model);
            QVERIFY(b.rows().isEmpty());
        };
        fails("bestfit", "No observations");
        load("[[1 2]]");
        fails("bestfit", "Need at least two observations");
        run("pwrfit");
        load("[[1 2][1 3]]");
        fails("bestfit", "Singular fit");
        best("[[1 3][2 12][3 27]]", "pwrfit");
        check("lr", "2");
        QCOMPARE(b.press("copy").copyText, "3");
        run("paste", "4");
        check("predy", "48");
        run("paste", "48");
        check("predx", "4");
        run("paste", "0");
        fails("predx", "Log requires a positive value");
        fails("predy", "Log requires a positive value");
        best("[[1 2][2 5][4 8][8 11]]", "logfit");
        run("paste", "8");
        check("predy", "11");
        run("paste", "-1");
        check("predx", "0.5");
        load("[[1 0][2 1][4 2][8 3]]");
        run("lr");
        QCOMPARE(b.rows().first(), "0");
        run("paste", "0.5");
        check("predy", "-1");
        load("[[1 1e-500][2 2e-500]]");
        run("paste", "1");
        check("predy", "1e-500");
        best("[[0 3][1 6][2 12]]", "expfit");
        check("corr", "1");
        check("cov", "0.6931471805599453094172321214581765680755001343602552541206800095");
        run("lr");
        QCOMPARE(b.rows().first(), "3");
        run("paste", "-1");
        check("predy", "1.5");
        run("paste", "3");
        check("predx", "0");
        run("paste", "1e12");
        fails("predy", "Numeric overflow");
        run("paste", "-1e12");
        fails("predy", "Numeric underflow");
        best("[[1 4][2 2][3 1]]", "expfit");
        check("corr", "-1");
        run("paste", "8");
        check("predx", "0");
        load("[[1 3][2 0][3 12]]");
        for (const auto op : {"lr", "corr", "cov"}) fails(op, "Log requires a positive value");
        check("mean", "[2 5]");
        run("logfit");
        load("[[-1 3][2 4][3 5]]");
        fails("lr", "Log requires a positive value");
        best("[[-1 -4][0 -2][1 -1]]", "linfit");
        best("[[1 2][2 5][4 8][8 11.1]]", "logfit");
        best("[[0 3][1 6][2 12][3 24.2]]", "expfit");
        best("[[1 3][2 12][3 27][4 48.2]]", "pwrfit");
        best("[[1 5][2 7][3 9.1][4 11]]", "linfit");
        run("pwrfit");
        best("[[1 1][2 2]]", "linfit");
        best("[[1 3][2 6][3 9]]", "linfit");
        best("[[1 7][2 7][3 7]]", "linfit");
        run("paste", "5");
        check("predy", "7");
    }

    void fitModelSession() {
        Backend b;
        const auto legacy = b.save();
        b.press("paste", "[[1 2 3][2 4 12][3 6 27]]");
        b.press("stosig");
        b.press("paste", "3");
        b.press("ycol");
        b.press("bestfit");
        QCOMPARE(b.display()["fitModel"].toString(), "pwrfit");
        const auto saved = b.save();
        b.press("linfit");
        b.press("undo");
        QCOMPARE(b.save(), saved);
        Backend copy;
        QVERIFY(copy.restore(b.saveWithHistory()));
        copy.press("redo");
        QCOMPARE(copy.display()["fitModel"].toString(), "linfit");
        copy.press("undo");
        copy.press("paste", "4");
        copy.press("predy");
        QCOMPARE(copy.rows().last(), "48");
        copy.press("clsig");
        QCOMPARE(copy.display()["fitModel"].toString(), "pwrfit");
        auto corrupt = legacyPayload(saved);
        corrupt[9] = 'z';
        QVERIFY(!copy.restore(corrupt));
        QVERIFY(copy.restore(legacy));
        QCOMPARE(copy.display()["fitModel"].toString(), "linfit");
    }

    void statisticsErrors() {
        Backend b;
        auto fails = [&](QString command, QString message) {
            const auto saved = b.save();
            b.press(command);
            QCOMPARE(b.error(), message);
            QCOMPARE(b.save(), saved);
        };
        fails("sig+", "Need X value");
        fails("sig-", "No observations");
        fails("mean", "No observations");
        b.press("paste", "#3d");
        fails("sig+", "Invalid number");
        b.press("clear");
        b.press("5");
        b.press("sig+");
        b.press("2");
        fails("sdev", "Need at least two observations");
        fails("var", "Need at least two observations");
        b.press("undo");
        QVERIFY(b.rows().isEmpty());
        b.press("sig-");
        QCOMPARE(b.rows(), QStringList{"5"});
        b.press("undo");
        b.press("paste", "1");
        for (int i = 1; i < 100; ++i) b.press("enter");
        fails("sig-", "Stack full");
        fails("mean", "Stack full");
        b.press("clear");
        b.press("paste", "1e10000");
        b.press("sig+");
        fails("var", "Numeric overflow");
        b.press("sig-");
        QCOMPARE(b.press("copy").copyText, QString("1e10000"));
    }

    void fractions() {
        Backend b;
        auto paste = [&](const QString &v) { b.press("paste", v); };
        auto check = [&](const QString &op, const QString &expected) {
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.rows().last(), expected);
        };
        paste("3/4");
        paste("2/3");
        check("+", "17/12");
        paste("1/6");
        check("-", "5/4");
        check("inv", "4/5");
        check("square", "16/25");
        check("neg", "-16/25");
        paste("-2/3");
        check("/", "24/25");
        paste("0.25");
        check("*", "6/25");
        check("eval", "0.24");
        check("toq", "6/25");
        check("undo", "0.24");
        check("redo", "6/25");
        paste("1/3");
        check("enter", "1/3");
        check("+", "2/3");
        paste("1/3");
        check("+", "1");
        paste("7.896");
        check("toq", "987/125");
        paste("1/-8");
        check("eval", "-0.125");
        paste("1/4");
        check("sqrt", "0.5");
        paste("1/2");
        paste("1e2");
        check("+", "201/2");
        paste("1");
        paste("3");
        b.press("/");
        check("toq", "1/3");
        QCOMPARE(b.press("copy").copyText, QString("1/3"));
        b.press("enter");
        b.press("stoA");
        b.press("sto", "third");
        b.press("pi");
        paste("2");
        b.press("/");
        check("toqpi", "π/2");
        check("neg", "-π/2");
        paste("2");
        check("*", "-π");
        paste("π");
        check("/", "-1");
        b.press("tau");
        check("toqpi", "2π");
        b.press("enter");
        b.press("stoB");
        b.press("pi");
        const auto original = b.press("copy").copyText;
        b.press("toq");
        QVERIFY(b.rows().last().startsWith("≈"));
        QCOMPARE(b.press("copy").copyText, original);
        Backend restored;
        restored.restore(b.save());
        QCOMPARE(restored.rows(), b.rows());
        restored.press("eval");
        QCOMPARE(restored.press("copy").copyText, original);
        restored.press("A");
        restored.press("rcl", "third");
        restored.press("+");
        QCOMPARE(restored.rows().last(), QString("2/3"));
        restored.press("B");
        QCOMPARE(restored.rows().last(), QString("2π"));
        restored.press("rad");
        restored.press("sin");
        QCOMPARE(restored.rows().last(), QString("0"));
    }

    void fractionErrors() {
        Backend b;
        b.press("paste", "1/3");
        b.press("enter");
        b.press("stoA");
        b.press("7");
        const auto saved = b.save();
        for (const auto *text : {"1/0", "1//2", "/3", "0/0"}) {
            b.press("paste", text);
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.save(), saved);
        }
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"1/3"});
        b.press("paste", "0/1");
        b.press("/");
        QCOMPARE(b.error(), QString("Division by zero"));
        QCOMPARE(b.rows(), QStringList({"1/3", "0"}));
        b.press("drop");
        b.press("A");
        b.press("+");
        QCOMPARE(b.rows().last(), QString("2/3"));
        b.press("paste", "#3d");
        b.press("toq");
        QCOMPARE(b.error(), QString("Invalid number"));
        b.press("paste", QString(200, '9') + "/7");
        b.press("square");
        QCOMPARE(b.error(), QString("Numeric overflow"));
        b.press("paste", "1e-300");
        b.press("toqpi");
        QCOMPARE(b.error(), QString("Numeric underflow"));
    }

    // HP 48G User's Guide 12-13–14, MTH CMPL. ASCII arrows are OmaRPN aliases.
    // HP 48G User's Guide 14-2. Exact rational cells are an OmaRPN extension.
    void complexArrays() {
        Backend b;
        b.press("paste", "[[1 (3,4)]]");
        QCOMPARE(b.press("copy").copyText, "[[(1,0) (3,4)]]");
        Backend restored;
        QVERIFY(restored.restore(b.saveWithHistory()));
        QCOMPARE(restored.rows(true), b.rows(true));
        const auto before = b.saveWithHistory();
        b.press("stosig");
        QCOMPARE(b.error(), "Invalid number");
        QCOMPARE(b.saveWithHistory(), before);
        b.press("paste", "{1 1}");
        b.press("get");
        QCOMPARE(b.rows().last(), "(1,0)");
        b.press("undo");
        b.press("redo");
        QCOMPARE(b.rows().last(), "(1,0)");
    }

    void realArrays() {
        Backend b;
        b.configure("significant", 2);
        const QString literal = "[[1.234567890123456789 1/3][-2 0.004]]";
        b.press("paste", "[ [1.234567890123456789 2/6] [-2 4E-3] ]");
        QCOMPARE(b.rows(), QStringList{"[[1.2 1/3][-2 0.004]]"});
        QCOMPARE(b.press("copy").copyText, literal);
        QCOMPARE(b.inspectLevel(1)["dimensions"].toString(), "2 × 2");
        const auto inspection = b.inspectLevel(1);
        QCOMPARE(inspection["rows"].toInt(), 2);
        QCOMPARE(inspection["columns"].toInt(), 2);
        const auto cells = inspection["cells"].toList();
        QCOMPARE(cells.size(), 4);
        QCOMPARE(cells[0].toMap()["display"].toString(), "1.2");
        QCOMPARE(cells[0].toMap()["literal"].toString(), "1.234567890123456789");
        QCOMPARE(cells[1].toMap()["fraction"].toString(), "1/3");
        QVERIFY(cells[1].toMap()["decimal"].toString().startsWith("0.333333333333333333"));
        QCOMPARE(cells[2].toMap()["coordinate"].toString(), "[2,1]");
        QCOMPARE(cells[2].toMap()["literal"].toString(), "-2");
        b.recordResult("matrix");
        b.press("enter");
        b.press("stoA");
        b.press("sto", "data");
        b.press("A");
        b.press("rcl", "data");
        b.press("same");
        QCOMPARE(b.rows(), QStringList{"1"});
        b.press("lastarg");
        QCOMPARE(b.rows(true), QStringList({"1", literal, literal}));
        b.press("undo");
        Backend restored;
        QVERIFY(restored.restore(b.saveWithHistory()));
        QCOMPARE(restored.saveWithHistory(), b.saveWithHistory());
        QCOMPARE(restored.results(true).first().value, literal);
        restored.press("redo");
        QCOMPARE(restored.rows(true), QStringList({"1", literal, literal}));
        restored.press("clear");
        restored.press("lastx");
        QCOMPARE(restored.press("copy").copyText, literal);
        for (auto other : {"[[1 2]]", "[[1][2]]", "{ 1 2 }"}) {
            b.press("paste", "[1 2]");
            b.press("paste", other);
            b.press("same");
            QCOMPARE(b.rows().last(), "0");
        }
        b.press("paste", "{ [1 2] [[1][2]] }");
        Backend copy;
        QVERIFY(copy.restore(b.save()));
        QCOMPARE(copy.rows(true), b.rows(true));
        QCOMPARE(copy.inspectLevel(1)["literal"].toString(), "{ [1 2] [[1][2]] }");
    }

    void exactArrayCells() {
        Backend b;
        b.press("paste", "[6/3]");
        QCOMPARE(b.press("copy").copyText, "[2/1]");
        Backend copy;
        QVERIFY(copy.restore(b.save()));
        copy.press("paste", b.press("copy").copyText);
        copy.press("same");
        QCOMPARE(copy.rows(), QStringList{"1"});
    }

    // HP 48G User's Guide 13-4–5. Cartesian vectors only, CROSS limited to 3D.
    void vectorCalculations() {
        Backend b;
        b.configure("significant", 2);
        auto check = [&](QString y, QString x, QString op, QString expected) {
            b.press("clear");
            if (!y.isEmpty()) b.press("paste", y);
            b.press("paste", x);
            QCOMPARE(b.error(), QString());
            const auto args = b.rows(true);
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.rows(true), QStringList{expected});
            QCOMPARE(b.press("copy").copyText, expected);
            b.press("undo");
            QCOMPARE(b.rows(true), args);
            b.press("redo");
            b.press("lastx");
            QCOMPARE(b.rows(true).last(), args.last());
            b.press("drop");
            b.press("lastarg");
            QCOMPARE(b.rows(true), QStringList{expected} + args);
        };
        check("[1 2 3]", "[4 5 6]", "+", "[5 7 9]");
        check("[4 2 -3]", "[1 5 6]", "-", "[3 -3 -9]");
        check("", "[1 -2 0]", "neg", "[-1 2 0]");
        check("[1 2 3]", "2", "*", "[2 4 6]");
        check("2", "[1 2 3]", "*", "[2 4 6]");
        check("[2 4 6]", "2", "/", "[1 2 3]");
        check("[1/3 -1/2]", "3", "*", "[1/1 -3/2]");
        check("[1 2]", "1/3", "/", "[3/1 6/1]");
        check("[1/3 1/7]", "[1/6 1/7]", "-", "[1/6 0/1]");
        check("", "[3 4]", "abs", "5");
        check("", "[0 0 0]", "abs", "0");
        check("", "[3/5 4/5]", "abs", "1");
        // Python Decimal.sqrt at 64 digits, with squares outside the storage range.
        const QString root = "1.414213562373095048801688724209698078569671875376948073176679738";
        check("", "[1e10000 1e10000]", "abs", root + "e10000");
        check("", "[1e-10000 1e-10000]", "abs", root + "e-10000");
        check("[1 2 3]", "[4 5 6]", "dot", "32");
        check("[1/3 1/2]", "[1 1]", "dot", "5/6");
        // Midpoints at the 65th significant digit round toward the even neighbor.
        check("[1 5e-64]", "[1 1]", "dot", "1");
        check("[1 15e-64]", "[1 1]", "dot", "1." + QString(62, '0') + "2");
        check("[1e10000 1 -1e10000]", "[1e10000 2 1e10000]", "dot", "2");
        check("[1 2 3]", "[4 5 6]", "cross", "[-3 6 -3]");
        check("[4 5 6]", "[1 2 3]", "cross", "[3 -6 3]");
        check("[1/3 0 0]", "[0 1 0]", "cross", "[0 0/1 1/3]");
        check("[1e10000 1e10000 0]", "[1e10000 1e10000 0]", "cross", "[0 0 0]");
        Backend restored;
        QVERIFY(restored.restore(b.saveWithHistory()));
        QCOMPARE(restored.saveWithHistory(), b.saveWithHistory());
    }

    void vectorRecovery() {
        Backend b;
        auto fail = [&](QString y, QString x, QString op, QString error) {
            b.press("clear");
            if (!y.isEmpty()) b.press("paste", y);
            b.press("paste", x);
            QCOMPARE(b.error(), QString());
            b.press("enter");
            b.press("undo");
            const auto before = b.saveWithHistory();
            b.press(op);
            QCOMPARE(b.error(), error);
            QCOMPARE(b.saveWithHistory(), before);
            b.press("redo");
            QCOMPARE(b.rows(true).last(), x);
        };
        fail("", "[1]", "dot", "Need Y value");
        fail("[1]", "[1 2]", "+", "Vector lengths must match");
        fail("[1 2]", "[1]", "dot", "Vector lengths must match");
        fail("[1 2]", "[2 3]", "cross", "CROSS requires two 3D vectors");
        fail("[1 2]", "[3 4]", "*", "Invalid number");
        fail("[1 2]", "[[1 2]]", "dot", "Invalid number");
        fail("1", "2", "cross", "Invalid number");
        fail("2", "[1 2]", "/", "Invalid number");
        fail("[1]", "3_m", "*", "Invalid number");
        fail("[1]", "1_m", "*", "Invalid number");
        fail("[1]", "0", "/", "Division by zero");
        fail("[1 9e10000]", "2", "*", "Numeric overflow");
        fail("[1e-10000]", "[0.01]", "dot", "Numeric underflow");
        fail("", "[9e10000 9e10000]", "abs", "Numeric overflow");
        b.press("clear");
        b.press("paste", "[" + QString("1 ").repeated(1024) + "]");
        b.press("paste", "<< 1 10 start neg next >>");
        const auto before = b.saveWithHistory();
        b.press("eval");
        QCOMPARE(b.error(), "Program limit exceeded");
        QCOMPARE(b.saveWithHistory(), before);
    }

    // HP 48G User's Guide 14-2–3, 14-10–11. Multiplication computes y times x.
    void matrixOperations() {
        auto check = [](QString y, QString x, QString op, QString expected) {
            Backend b;
            b.configure("significant", 2);
            if (!y.isEmpty()) b.press("paste", y);
            b.press("paste", x);
            QCOMPARE(b.error(), QString());
            const auto args = b.rows(true);
            const auto before = b.save();
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.rows(true), QStringList{expected});
            QCOMPARE(b.press("copy").copyText, expected);
            Backend copy;
            QVERIFY(copy.restore(b.saveWithHistory()));
            copy.press("undo");
            QCOMPARE(copy.save(), before);
            copy.press("redo");
            copy.press("lastx");
            QCOMPARE(copy.rows(true).last(), args.last());
            copy.press("drop");
            copy.press("lastarg");
            QCOMPARE(copy.rows(true), QStringList{expected} + args);
        };
        // HP 48G User's Guide 14-9 and 14-20. The 48GX ROM (x48ng)
        // discards equality at the default flag −54 cutoff in both commands.
        check("", "[[1 2 3][2 4 6]]", "rank", "1");
        check("", "[[1 2][2 4][0 1]]", "rank", "2");
        check("", "[[0 0][0 0]]", "rank", "0");
        check("", "[[1 0][0 1e-14]]", "rank", "1");
        check("", "[[1 0][0 1.01e-14]]", "rank", "2");
        check("", "[[1e-9985 0][0 1e-9999]]", "rank", "1");
        check("", "[[1e9999 0][0 1e9985]]", "rank", "1");
        check("", "[[1 1][1 1.00000000000001]]", "rank", "1");
        check("", "[[1 1][1 1.0000000000001]]", "rank", "2");
        check("", "[[1 2][3 4]]", "cond", "21");
        // 9 × 49 in the column norm. The row norm would give 11 × 47.
        check("", "[[1 2 3][0 1 4][5 6 0]]", "cond", "441");
        check("", "[[1/2 0][0 1/3]]", "cond", "3/2");
        check("", "[[1e-9999 0][0 2e-9999]]", "cond", "2");
        check("", "[[1 0][0 1e-15]]", "cond", "1000000000000000");
        check("", "[[1 0][0 1e-15]]", "rref", "[[1 0][0 1]]");
        check("", "[[0 1 2][1 0 3]]", "rref", "[[1 0 3][0 1 2]]");
        check("", "[[0 2 4][0 1 2][0 0 0]]", "rref", "[[0 1 2][0 0 0][0 0 0]]");
        check("", "[[1 2][2 4][0 1]]", "rref", "[[1 0][0 1][0 0]]");
        check("", "[[1 0 1][0 1 1e-14]]", "rref", "[[1 0 1][0 1 0]]");
        check("", "[[1 1 0][0 1e-15 1]]", "rref", "[[1 1 0][0 0 1]]");
        check("", "[[3 1/2]]", "rref", "[[1/1 1/6]]");
        // HP 48G User's Guide 14-10–12 and 14-15 (LSQ).
        // GX ROM on x48ng confirms b A / and b A LSQ, including wide A.
        check("", "[[1 2][3 4]]", "det", "-2");
        check("", "[[0 1][2 0]]", "det", "-2");
        check("", "[[1 2][2 4]]", "det", "0");
        check("", "[[1/3 0][0 2]]", "det", "2/3");
        check("", "[[1e10000 0][0 1e-10000]]", "det", "1");
        check("", "[[1 2][3 4]]", "trace", "5");
        check("", "[[1e10000 0 0][0 1 0][0 0 -1e10000]]", "trace", "1");
        check("", "[[1 2][3 4]]", "inv", "[[-2 1][1.5 -0.5]]");
        check("", "[[1/3 0][0 2]]", "inv", "[[3/1 0/1][0/1 1/2]]");
        check("[5 11]", "[[1 2][3 4]]", "/", "[1 2]");
        check("[[5 8][11 18]]", "[[1 2][3 4]]", "/", "[[1 2][2 3]]");
        check("[[4][3]]", "[[0 2][1 0]]", "/", "[[3][2]]");
        // The second pivot is 10^-50 even at two display digits.
        const QString tiny = "." + QString(49, '0') + "1";
        for (auto op : {"/", "lsq"})
            check("[2 2" + tiny + "]", "[[1 1][1 1" + tiny + "]]", op, "[1 1]");
        check("[1 2 3]", "[[1 0][1 1][1 2]]", "lsq", "[1 1]");
        check("[1 1 4]", "[[1 0][1 1][1 2]]", "lsq", "[0.5 1.5]");
        check("[3 3]", "[[1 0 1][0 1 1]]", "lsq", "[1 1 2]");
        check("[2 4]", "[[1 1][2 2]]", "lsq", "[1 1]");
        check("[1 3]", "[[0 1][0 1]]", "lsq", "[0 2]");
        check("[1]", "[[0 0]]", "lsq", "[0 0]");
        check("[[1 2]]", "[[1 1]]", "lsq", "[[0.5 1][0.5 1]]");
        check("[1/3]", "[[1 1]]", "lsq", "[1/6 1/6]");
        check("[[1 2][3 4]]", "[[5 6][7 8]]", "*", "[[19 22][43 50]]");
        check("[[1 2 3][4 5 6]]", "[[1 2][3 4][5 6]]", "*", "[[22 28][49 64]]");
        check("[[1 2 3][4 5 6]]", "[1 0 -1]", "*", "[-2 -2]");
        check("[[1 2]]", "[[3][4]]", "*", "[[11]]");
        check("[[1 2]]", "[3 4]", "*", "[11]");
        check("[[1/3 1/2]]", "[[1][1]]", "*", "[[5/6]]");
        check("[[1e10000 1 -1e10000]]", "[1e10000 2 1e10000]", "*", "[2]");
        check("[[1 2]]", "[[4 1]]", "-", "[[-3 1]]");
        check("[[1][2]]", "[[4][1]]", "+", "[[5][3]]");
        check("", "[[1 -2]]", "neg", "[[-1 2]]");
        check("2", "[[1 2]]", "*", "[[2 4]]");
        check("[[1 2]]", "2", "/", "[[0.5 1]]");
        check("", "[[1 2 3][4 5 6]]", "trn", "[[1 4][2 5][3 6]]");
        check("", "[[1/3 1.234567890123456789]]", "trn", "[[1/3][1.234567890123456789]]");
        check("", "2.5", "idn", "[[1 0 0][0 1 0][0 0 1]]");
        check("", "[[9]]", "idn", "[[1]]");
        check("{2 3}", "7", "con", "[[7 7 7][7 7 7]]");
        check("{2}", "1/3", "con", "[1/3 1/3]");
        check("[[1][2]]", "3", "con", "[[3][3]]");
        check("[1 2 3]", "{2 2}", "rdm", "[[1 2][3 0]]");
        check("[[1 2][3 4]]", "{3}", "rdm", "[1 2 3]");
        check("", "[[1 2 3][4 5 6]]", "size", "{ 2 3 }");
        check("", "[1]", "size", "{ 1 }");
    }

    // HP 48G Advanced User's Reference 3-128, 3-245 and 3-310.
    void matrixAccess() {
        Backend b;
        const QString original = "[[1 2 3][4 5 6]]";
        b.press("paste", "9");
        b.press("sqrt");
        b.press("drop");
        b.press("paste", original);
        b.press("enter");
        b.press("stoA");
        b.press("sto", "data");
        b.press("paste", "'data'");
        b.press("paste", "{2 1}");
        b.press("paste", "1/3");
        const auto before = b.save();
        b.press("put");
        QVERIFY(b.rows().isEmpty());
        QCOMPARE(b.memory(true).first(), original);
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        b.press("paste", "'data'");
        b.press("paste", "4");
        b.press("get");
        b.press("lastx");
        QCOMPARE(b.rows(true), QStringList({"1/3", "9"}));
        b.press("A");
        b.press("paste", "6");
        b.press("paste", "4/2");
        b.press("put");
        QCOMPARE(b.rows(true).last(), "[[1 2 3][4 5 2/1]]");
        b.press("paste", "{2 3}");
        b.press("get");
        QCOMPARE(b.rows(true).last(), "2");
        Backend copy;
        QVERIFY(copy.restore(b.saveWithHistory()));
        QCOMPARE(copy.saveWithHistory(), b.saveWithHistory());
    }

    void inspectionPreservesArraysAndHistory() {
        Backend b;
        b.configure("significant", 3);
        b.press("paste", "4");
        b.press("sq");
        b.press("paste", "[1/3 2.34567890123456789 -2]");
        b.press("paste", "[[1 2 3][4/5 6 7]]");
        b.press("drop");
        b.press("undo");
        QVERIFY(b.canRedo());
        const auto before = b.saveWithHistory();
        const auto matrix = b.inspectLevel(1);
        QCOMPARE(matrix["table"].toString(), "1\t2\t3\n4/5\t6\t7");
        QCOMPARE(matrix["cells"].toList().at(3).toMap()["coordinate"].toString(), "[2,1]");
        const auto vector = b.inspectLevel(2);
        QCOMPARE(vector["rows"].toInt(), 1);
        QCOMPARE(vector["columns"].toInt(), 3);
        QCOMPARE(vector["table"].toString(), "1/3\t2.34567890123456789\t-2");
        const auto cell = vector["cells"].toList().at(1).toMap();
        QCOMPARE(cell["coordinate"].toString(), "[2]");
        QCOMPARE(cell["display"].toString(), "2.35");
        QCOMPARE(cell["literal"].toString(), "2.34567890123456789");
        Backend copy;
        copy.configure("significant", 3);
        for (const auto &array : {vector, matrix}) {
            copy.press("paste", array["literal"].toString());
            QCOMPARE(copy.inspectLevel(1), array);
        }
        QCOMPARE(b.saveWithHistory(), before);
        b.press("redo");
        QCOMPARE(b.rows(true).last(), vector["literal"].toString());
        b.press("lastx");
        QCOMPARE(b.rows(true).last(), "4");
    }

    // HP 48G User's Guide 14-3. Check range and replay without relying on a seed.
    void randomArrays() {
        Backend b;
        b.press("paste", "{32 32}");
        b.press("ranm");
        const auto array = b.inspectLevel(1);
        QCOMPARE(array["dimensions"].toString(), "32 × 32");
        const auto inspected = array["cells"].toList();
        QCOMPARE(inspected.size(), Backend::arrayLimit);
        QCOMPARE(inspected.last().toMap()["coordinate"].toString(), "[32,32]");
        const auto literal = b.press("copy").copyText;
        const auto cells = QString(literal).remove('[').replace(']', ' ').split(' ', Qt::SkipEmptyParts);
        QCOMPARE(cells.size(), 1024);
        for (const auto &cell : cells) {
            bool ok;
            const int n = cell.toInt(&ok);
            QVERIFY(ok && n >= -9 && n <= 9);
        }
        b.press("undo");
        b.press("redo");
        QCOMPARE(b.press("copy").copyText, literal);
        b.press("paste", "[1 2 3]");
        b.press("ranm");
        b.press("size");
        QCOMPARE(b.rows(true).last(), "{ 3 }");
    }

    // HP 48G User's Guide 14-21. GX ROM on x48ng confirms Crout
    // normalization, pivoting, reflector signs and P in level 1.
    void matrixFactors() {
        auto check = [](QString input, QString op, QStringList factors) {
            Backend b;
            b.press("paste", input);
            QCOMPARE(b.error(), QString());
            const auto before = b.save();
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.rows(true), factors);
            Backend restored;
            QVERIFY(restored.restore(b.saveWithHistory()));
            restored.press("undo");
            QCOMPARE(restored.save(), before);
            restored.press("redo");
            QCOMPARE(restored.rows(true), factors);
            restored.press("lastx");
            restored.press("lastarg");
            QCOMPARE(restored.rows(true), factors + QStringList({input, input}));
        };
        const QString swap = "[[0 1][1 0]]", identity = "[[1 0][0 1]]";
        check("[[1 2][2 2]]", "lu", {"[[2 0][1 1]]", "[[1 1][0 1]]", swap});
        check("[[1 2][2 4]]", "lu", {"[[2 0][1 0]]", "[[1 2][0 1]]", swap});
        check("[[0 1][0 0]]", "lu", {"[[0 0][0 1]]", identity, swap});
        check("[[1/2 1][1 3]]", "lu", {"[[1/1 0/1][1/2 -1/2]]", "[[1/1 3/1][0/1 1/1]]", swap});
        const QString reflection = "[[-0.6 -0.8][-0.8 0.6]]";
        check("[[3][4]]", "qr", {reflection, "[[-5][0]]", "[[1]]"});
        check("[[3 4]]", "lq", {"[[-5 0]]", reflection, "[[1]]"});
        check("[[1 0][0 2]]", "qr", {"[[0 1][-1 0]]", "[[-2 0][0 1]]", swap});
        check("[[1 2][3 4]]", "lq", {"[[-5 0][-2.2 -0.4]]", "[[-0.6 -0.8][0.8 -0.6]]", swap});
        check("[[0 0][0 0]]", "qr", {identity, "[[0 0][0 0]]", identity});
        check("[[3 6][4 8]]", "qr", {reflection, "[[-10 -5][0 0]]", swap});
        check("[[0 2 0][0 0 1][3 0 0]]", "lu",
              {"[[3 0 0][0 2 0][0 0 1]]", "[[1 0 0][0 1 0][0 0 1]]", "[[0 0 1][1 0 0][0 1 0]]"});
        // HP 48G User’s Guide 14-22, GX revision R. The right vectors
        // are rows. A three-cycle distinguishes V from its transpose.
        check("[[0 4 0][0 0 3]]", "svd", {identity, "[[0 1 0][0 0 1][1 0 0]]", "[4 3]"});
        check("[[1 0][0 2]]", "svd", {swap, swap, "[2 1]"});
        check("[[1 0][0 1e-200]]", "svl", {"[1 1e-200]"});
        check("[[3/5 4/5]]", "svl", {"[1]"});
        check("[[1 2][2 4]]", "svl", {"[5 0]"});
        check("[[1 2][3 4]]", "svl",
              {"[5.464985704219042650451188493284182533042584640492784181017488775 "
               "0.3659661906262578204229643842614005434788136943931877734325179702]"});
        // HP 48G User’s Guide 14-21–22, GX revision R. Right eigenvectors
        // are columns, scaled so a largest component equals one.
        check("[[2 3][0 6]]", "egv", {"[[1 0.75][0 1]]", "[2 6]"});
        check("[[1 1][0 1]]", "egv", {"[[1 1][0 0]]", "[1 1]"});
        check("[[0 1][-1 2]]", "egv", {"[[1 1][1 1]]", "[1 1]"});
        check("[[1 0][0 1e-600]]", "egvl", {"[1 1e-600]"});
        check("[[1/2]]", "egvl", {"[0.5]"});
        check("[[0 -1][1 0]]", "schur", {identity, "[[0 -1][1 0]]"});
        check("[[0 1 0][0 0 1][6 -11 6]]", "egvl", {"[1 2 3]"});
        check("[[0 1 0][0 0 1][1 -3 3]]", "egvl", {"[1 1 1]"});
        // The largest square array exercises the full basis and both workspaces.
        const QString zeros = QStringList(32, "0").join(' ');
        const QString zeroMatrix = "[[" + QStringList(32, zeros).join("][") + "]]";
        QStringList units;
        for (int i = 0; i < 32; ++i) {
            QStringList row(32, "0");
            row[i] = "1";
            units.append(row.join(' '));
        }
        const QString unitMatrix = "[[" + units.join("][") + "]]";
        check(zeroMatrix, "svd", {unitMatrix, unitMatrix, "[" + zeros + "]"});
        check(zeroMatrix, "qr", {unitMatrix, zeroMatrix, unitMatrix});
        check(zeroMatrix, "lq", {zeroMatrix, unitMatrix, unitMatrix});
        // One input becomes three outputs. A failure preserves all 99 levels.
        Backend full;
        for (int i = 0; i < 99; ++i) full.press("paste", "[[1]]");
        const auto before = full.saveWithHistory();
        full.press("svd");
        QCOMPARE(full.error(), "Stack full");
        QCOMPARE(full.saveWithHistory(), before);
        full.press("qr");
        QCOMPARE(full.error(), "Stack full");
        QCOMPARE(full.saveWithHistory(), before);
        full.press("drop");
        full.press("qr");
        QCOMPARE(full.rows().size(), 100);
        const auto hundred = full.saveWithHistory();
        for (auto op : {"egv", "schur"}) {
            full.press(op);
            QCOMPARE(full.error(), "Stack full");
            QCOMPARE(full.saveWithHistory(), hundred);
        }
        full.press("egvl");
        QCOMPARE(full.rows().last(), "[1]");
        full.press("undo");
        full.press("svl");
        QCOMPARE(full.rows().last(), "[1]");
    }

    void matrixRecovery() {
        auto fail = [](QStringList args, QString op, QString error) {
            Backend b;
            for (const auto &value : args) {
                b.press("paste", value);
                QCOMPARE(b.error(), QString());
            }
            b.press("paste", "8");
            b.press("undo");
            const auto before = b.saveWithHistory();
            b.press(op);
            QCOMPARE(b.error(), error);
            QCOMPARE(b.saveWithHistory(), before);
            b.press("redo");
            QCOMPARE(b.rows().last(), "8");
        };
        fail({"[[1 2]]"}, "lu", "Invalid array dimensions");
        fail({"[[0 1][0 2]]"}, "lu", "Singular matrix");
        fail({"[[0 (1,1)][0 2]]"}, "lu", "Singular matrix");
        fail({"[[(0,1) 1][(0,2) 2]]"}, "inv", "Singular matrix");
        fail({"[(1,0)]", "[[0]]"}, "/", "Singular matrix");
        fail({"[[(1,0)]]"}, "rank", "Invalid number");
        fail({"[[9e10000][9e10000]]"}, "qr", "Numeric overflow");
        fail({"<< {1 33} 1 con qr >>"}, "eval", "Invalid array dimensions");
        fail({"<< {33 1} 1 con lq >>"}, "eval", "Invalid array dimensions");
        fail({"<< {1 33} 1 con svd >>"}, "eval", "Invalid array dimensions");
        fail({"[[9e10000 9e10000]]"}, "svd", "Numeric overflow");
        for (auto op : {"egv", "egvl"}) {
            fail({"[[(9e10000,0) 9e10000][9e10000 9e10000]]"}, op, "Numeric overflow");
            fail({"[[9e10000 9e10000][9e10000 9e10000]]"}, op, "Numeric overflow");
        }
        for (auto op : {"schur", "egv", "egvl"})
            fail({"[[1 2]]"}, op, "Invalid array dimensions");
        for (auto op : {"rank", "cond", "rref", "lu", "lq", "qr", "svl", "svd", "schur", "egv", "egvl"}) {
            fail({"[1 2]"}, op, "Invalid array");
            fail({"3"}, op, "Invalid array");
            fail({QString("<< 32 idn %1 >>").arg(op)}, "eval", "Program limit exceeded");
        }
        fail({"[[1 2]]"}, "cond", "Invalid array dimensions");
        fail({"[[1 2][2 4]]"}, "cond", "Infinite result");
        fail({"[[1e10000 0][0 1e-9999]]"}, "cond", "Numeric overflow");
        fail({"[[1e-9999 1e10000]]"}, "rref", "Numeric overflow");
        fail({"[1]"}, "det", "Invalid array");
        fail({"[[1 2]]"}, "trace", "Invalid array dimensions");
        fail({"[[1 2]]"}, "inv", "Invalid array dimensions");
        fail({"[[1 2][2 4]]"}, "inv", "Singular matrix");
        fail({"[1 2]", "[[1 2][2 4]]"}, "/", "Singular matrix");
        fail({"[1]", "[[1 2]]"}, "/", "Invalid array dimensions");
        fail({"[[1 2]]", "[1]"}, "lsq", "Invalid array");
        fail({"[1]", "[[1][2]]"}, "lsq", "Invalid array dimensions");
        fail({"1", "[[1]]"}, "lsq", "Invalid array");
        fail({"[[1e10000 0][0 1e10000]]"}, "det", "Numeric overflow");
        fail({"<< {1 33} 1 con dup lsq >>"}, "eval", "Invalid array dimensions");
        fail({"<< 32 idn inv >>"}, "eval", "Program limit exceeded");
        fail({}, "idn", "Need X value");
        fail({"[1]"}, "rdm", "Need Y value");
        fail({"'missing'"}, "trn", "Unknown variable");
        fail({"[1]"}, "trn", "Invalid array");
        fail({"1", "{1}"}, "rdm", "Invalid array");
        fail({"[[1 2]]"}, "idn", "Invalid array dimensions");
        fail({"33"}, "idn", "Invalid array dimensions");
        for (auto shape : {"{}", "{1 2 3}", "{0}", "{1.5 2}", "{1_m}", "{2147483647 2}"})
            fail({shape, "1"}, "con", "Invalid array dimensions");
        fail({"{1}", "1_m"}, "con", "Invalid number");
        fail({"[[1 2]]", "[[1][2]]"}, "+", "Invalid array dimensions");
        fail({"[[1 2]]", "[1]"}, "*", "Invalid array dimensions");
        fail({"[[1 2]]", "[1 2]"}, "+", "Invalid number");
        fail({"[[1 2]]", "0"}, "/", "Division by zero");
        fail({"[[9e10000]]", "[2]"}, "*", "Numeric overflow");
        fail({"[[1]]", "1", "3_m"}, "put", "Invalid number");
        for (auto index : {"0", "3", "{1}", "{0 1}", "{1 3}", "{1 1.5}", "{1 #1d}"})
            fail({"[[1 2]]", index}, "get", "Invalid array index");
        fail({"<< 32 idn dup * >>"}, "eval", "Program limit exceeded");
        fail({"<< 1 10 start 32 idn drop next >>"}, "eval", "Program limit exceeded");
    }

    // HP 48G Advanced User's Reference 3-54–56, 3-70, 3-260–261,
    // 3-270–271, 3-282–284, 3-292 and 3-336. Checked on x48ng (GX).
    void matrixLines() {
        auto check = [](QStringList inputs, QString op, QStringList expected) {
            Backend b;
            b.configure("significant", 2);
            for (const auto &value : inputs) {
                b.press("paste", value);
                QCOMPARE(b.error(), QString());
            }
            const auto args = b.rows(true);
            const auto before = b.save();
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.rows(true), expected);
            Backend restored;
            QVERIFY(restored.restore(b.saveWithHistory()));
            QCOMPARE(restored.saveWithHistory(), b.saveWithHistory());
            restored.press("undo");
            QCOMPARE(restored.save(), before);
            restored.press("redo");
            restored.press("lastx");
            QCOMPARE(restored.rows(true).last(), args.last());
            restored.press("drop");
            restored.press("lastarg");
            QCOMPARE(restored.rows(true), expected + args);
        };
        const QString a = "[[1 2 3][4 5 6]]";
        check({a}, "→row", {"[1 2 3]", "[4 5 6]", "2"});
        check({a}, "->col", {"[1 4]", "[2 5]", "[3 6]", "3"});
        check({"[1 2 3]", "[4 5 6]", "2"}, "row->", {a});
        check({"[1 4]", "[2 5]", "[3 6]", "3"}, "col→", {a});
        check({"1", "1/3", "2"}, "row→", {"[1 1/3]"});
        check({"[2/1 1/3 1.234567890123456789]"}, "→col", {"2", "1/3", "1.234567890123456789", "3"});
        check({a, "1.5"}, "row-", {"[[1 2 3]]", "[4 5 6]"});
        check({a, "2"}, "col-", {"[[1 3][4 6]]", "[2 5]"});
        check({a, "[7 8 9]", "3"}, "row+", {"[[1 2 3][4 5 6][7 8 9]]"});
        check({a, "[[7 8][9 0]]", "2"}, "col+", {"[[1 7 8 2 3][4 9 0 5 6]]"});
        check({"[1 2]", "1/2", "2"}, "row+", {"[1 1/2 2]"});
        check({"[1 2]", "1"}, "col-", {"[2]", "1"});
        check({a, "1", "2"}, "rswp", {"[[4 5 6][1 2 3]]"});
        check({a, "1", "3"}, "cswp", {"[[3 2 1][6 5 4]]"});
        check({a, "-2", "2"}, "rci", {"[[1 2 3][-8 -10 -12]]"});
        check({a, "-4", "1", "2"}, "rcij", {"[[1 2 3][0 -3 -6]]"});
        check({"[1/3 1/2]", "2", "1", "2"}, "rcij", {"[1/3 7/6]"});
        check({"[1e10000 -1e10000]", "1", "1", "2"}, "rcij", {"[1e10000 0]"});
        check({a, "{1 2}", "6"}, "sub", {"[[2 3][5 6]]"});
        check({a, "4", "2"}, "sub", {"[[1 2][4 5]]"});
        check({"[1 2 3]", "3", "2"}, "sub", {"[2 3]"});
        check({a, "2", "[[8 9][6 7]]"}, "repl", {"[[1 8 9][4 6 7]]"});
        check({"[1 2 3]", "2", "[1/3 4]"}, "repl", {"[1 1/3 4]"});
    }

    // HP 48G Advanced User's Reference 3-129 and 3-246. Position wraps
    // in row order, retaining scalar or list syntax and the original name.
    void arrayIncrement() {
        Backend b;
        const QString a = "[[1 2 3][4 5 6]]";
        b.press("paste", "9");
        b.press("sqrt");
        b.press("drop");
        b.press("paste", a);
        b.press("paste", "{1 3}");
        b.press("geti");
        QCOMPARE(b.rows(true), QStringList({a, "{ 2 1 }", "3"}));
        b.press("puti");
        QCOMPARE(b.rows(true), QStringList({"[[1 2 3][3 5 6]]", "{ 2 2 }"}));
        b.press("clear");
        b.press("paste", a);
        b.press("sto", "data");
        b.press("paste", "'data'");
        b.press("paste", "6");
        b.press("paste", "1/3");
        const auto before = b.save();
        b.press("puti");
        QCOMPARE(b.rows(true), QStringList({"'data'", "1"}));
        QCOMPARE(b.variables(true)["data"].toString(), "[[1 2 3][4 5 1/3]]");
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        b.press("geti");
        b.press("lastx");
        QCOMPARE(b.rows(true), QStringList({"'data'", "2", "1", "9"}));
        b.press("clear");
        b.press("paste", "{ 1 2 }");
        b.press("paste", "{2}");
        b.press("geti");
        QCOMPARE(b.rows(true), QStringList({"{ 1 2 }", "{ 1 }", "2"}));
    }

    void matrixLineErrors() {
        auto fail = [](QStringList args, QString op, QString expected) {
            Backend b;
            for (const auto &value : args) {
                b.press("paste", value);
                QCOMPARE(b.error(), QString());
            }
            const auto before = b.saveWithHistory();
            b.press(op);
            QCOMPARE(b.error(), expected);
            QCOMPARE(b.saveWithHistory(), before);
        };
        fail({}, "→row", "Need X value");
        fail({"1"}, "row+", "Not enough arguments");
        fail({"0"}, "col→", "Invalid count");
        fail({"2"}, "row→", "Not enough arguments");
        fail({"[1]", "[2 3]", "2"}, "row→", "Invalid array dimensions");
        fail({"1", "3_m", "2"}, "col→", "Invalid array dimensions");
        fail({"1"}, "→row", "Invalid array");
        fail({"[[1]]", "1"}, "row-", "Invalid array dimensions");
        fail({"[[1 2]]", "0"}, "col-", "Invalid array index");
        fail({"[1 2]", "[3 4]", "1"}, "row+", "Invalid array");
        fail({"[[1 2]]", "[3]", "1"}, "row+", "Invalid array dimensions");
        fail({"[1 2]", "3", "1"}, "rswp", "Invalid array index");
        fail({"[1 2]", "3", "0", "2"}, "rcij", "Invalid array index");
        fail({"[1 2]", "3_m", "1"}, "rci", "Invalid number");
        fail({"[9e10000]", "2", "1"}, "rci", "Numeric overflow");
        fail({"1"}, "sub", "Not enough arguments");
        fail({"1", "1", "1"}, "sub", "Invalid array");
        fail({"[[1]]", "0", "1"}, "sub", "Invalid array index");
        fail({"[[1]]", "1", "2"}, "sub", "Invalid array index");
        fail({"[[1]]", "1", "[1]"}, "repl", "Invalid array");
        fail({"[[1]]", "1", "[[1 2]]"}, "repl", "Invalid array dimensions");
        const QString large = "[" + QString("1 ").repeated(1024) + "]";
        fail({large}, "→col", "Stack full");
        fail({large, "1", "1"}, "row+", "Invalid array dimensions");
        fail({large, large, "2"}, "row→", "Invalid array dimensions");
        fail({"[" + large + "]", large, "2"}, "row+", "Invalid array dimensions");
        Backend full;
        for (int i = 0; i < 98; ++i) full.press("paste", "1");
        full.press("paste", "[1 2]");
        full.press("paste", "1");
        const auto before = full.saveWithHistory();
        full.press("geti");
        QCOMPARE(full.error(), "Stack full");
        QCOMPARE(full.saveWithHistory(), before);
    }

    void matrixArgumentHistory() {
        Backend b;
        for (auto value : {"[[1][2]]", "-2", "1", "2"}) b.press("paste", value);
        b.press("rcij");
        const auto valid = b.save();
        // RPNC ends with the argument count followed by the original operands.
        const auto marker = QByteArray::fromHex("0000000400000002005b0f");
        const auto offset = legacyPayload(valid).lastIndexOf(marker);
        QVERIFY(offset > 0);
        auto corrupt = legacyPayload(valid);
        corrupt.replace(offset, 4, QByteArray::fromHex("00000065"));
        QVERIFY(!b.restore(corrupt));
        QVERIFY(!b.restore(legacyPayload(valid).chopped(1)));
        QCOMPARE(b.save(), valid);
        b.press("paste", "3");
        b.press("square");
        b.press("lastarg");
        QCOMPARE(b.rows(), QStringList({"[[1][0]]", "9", "3"}));
        b.press("clear");
        for (int i = 0; i < 99; ++i) b.press("paste", "1");
        b.press("paste", "99");
        b.press("col→");
        const auto full = b.saveWithHistory();
        b.press("lastarg");
        QCOMPARE(b.error(), "Stack full");
        QCOMPARE(b.saveWithHistory(), full);
        b.press("drop");
        b.press("lastarg");
        QCOMPARE(b.rows().size(), 100);
    }

    void arrayFailures() {
        Backend b;
        b.press("paste", "[1 2]");
        b.press("enter");
        b.press("*");
        QCOMPARE(b.error(), "Invalid number");
        b.press("undo");
        b.press("7");
        const auto before = b.saveWithHistory();
        for (auto bad : {"[", "[]", "[[]]", "[[1 2]", "[[1] 2]", "[1 [2]]", "[[1][2 3]]",
                         "[[[1]]]", "[clear]", "[#Fh]", "[1_m]", "[(1,)]", "[1/0]", "[π/2]"}) {
            b.press("paste", bad);
            QCOMPARE(b.error(), "Invalid array");
            QCOMPARE(b.saveWithHistory(), before);
        }
        b.press("paste", "<< [1 clear] >>");
        QCOMPARE(b.error(), "Invalid program");
        QCOMPARE(b.saveWithHistory(), before);
        const QString cells = QString("1 ").repeated(1024);
        b.press("paste", "[" + cells + "2]");
        QCOMPARE(b.error(), "Invalid array");
        b.press("paste", "[" + cells + "]");
        QCOMPARE(b.rows().last(), "[1024 …]");
        QCOMPARE(b.press("copy").copyText, "[" + cells.trimmed() + "]");
        b.press("paste", "{ " + QString("[" + cells + "] ").repeated(10) + "}");
        QCOMPARE(b.error(), "Invalid list");
        Backend restored;
        QVERIFY(restored.restore(b.save()));
        QCOMPARE(restored.save(), b.save());
        const auto vector = "[" + cells + "]";
        b.press("paste", "<< 1 10 start " + vector + " drop next >>");
        const auto program = b.saveWithHistory();
        b.press("eval");
        QCOMPARE(b.error(), "Program limit exceeded");
        QCOMPARE(b.saveWithHistory(), program);
        b.press("drop");
        b.press("sto", "large");
        for (int i = 0; i < 8; ++i) b.press("rcl", "large");
        QCOMPARE(b.error(), QString());
        const auto nearLimit = b.saveWithHistory();
        b.press("enter");
        QCOMPARE(b.error(), "Array storage limit exceeded");
        QCOMPARE(b.saveWithHistory(), nearLimit);
        Backend reopened;
        QVERIFY(reopened.restore(nearLimit));
        QCOMPARE(reopened.saveWithHistory(), nearLimit);
    }

    void corruptArraySessions() {
        Backend small, restored;
        restored.press("paste", "[[3][4]]");
        const auto before = restored.saveWithHistory();
        small.press("paste", "[1 2]");
        const auto valid = legacyPayload(small.save());
        for (const auto &bad : {QByteArray::fromHex("00000000"), QByteArray::fromHex("00000001"),
                               QByteArray::fromHex("ffffffff")}) {
            auto bytes = valid;
            bytes.replace(15, 4, bad); // Vector column count after header, stack count, marker and tag.
            QVERIFY(!restored.restore(bytes));
        }
        auto invalid = valid;
        invalid.replace(27, 2, QByteArray::fromHex("0078")); // First cell contains x.
        QVERIFY(!restored.restore(invalid));
        QCOMPARE(restored.saveWithHistory(), before);
    }

    void rectangularComplex() {
        Backend b;
        b.configure("significant", 2);
        b.press("paste", "(1.23456,1e-80)");
        QCOMPARE(b.rows().last(), QString("(1.2,1e-80)"));
        QCOMPARE(b.press("copy").copyText, QString("(1.23456,1e-80)"));
        b.press("enter");
        b.press("stoA");
        b.recordResult("pair");
        b.press("sto", "pair");
        b.press("A");
        b.press("paste", "(1,0)");
        b.press("*");
        Backend restored;
        QVERIFY(restored.restore(b.saveWithHistory()));
        QCOMPARE(restored.saveWithHistory(), b.saveWithHistory());
        restored.press("lastarg");
        QCOMPARE(restored.rows(true).last(), QString("(1,0)"));
        restored.press("drop");
        restored.press("im");
        QCOMPARE(restored.rows(true).last(), QString("1e-80"));
        restored.press("lastx");
        restored.press("c->r");
        QCOMPARE(restored.rows(true).mid(2), QStringList({"1.23456", "1e-80"}));
        restored.press("undo");
        QCOMPARE(restored.rows(true).last(), QString("(1.23456,1e-80)"));
        restored.press("redo");
        restored.press("r→c");
        restored.press("result", "1");
        restored.press("same");
        QCOMPARE(restored.rows().last(), QString("1"));
        restored.press("call", "pair");
        restored.press("A");
        restored.press("same");
        QCOMPARE(restored.rows().last(), QString("1"));
    }

    // HP 48G User's Guide 12-11–14. OmaRPN's polar selects the view directly.
    void polarDisplay() {
        Backend b;
        b.press("paste", "(1,1)");
        b.press("enter");
        b.press("stoA");
        b.recordResult("pair");
        const auto rectangular = b.save();
        b.press("polar");
        QCOMPARE(b.rows().last(), QString("1.414213562 ∠ 45°"));
        QCOMPARE(b.memory().first(), b.rows().last());
        QCOMPARE(b.results().first().value, b.rows().last());
        QCOMPARE(b.results(true).first().value, QString("(1,1)"));
        const auto history = b.saveWithHistory();
        Backend restored;
        QVERIFY(restored.restore(history));
        QCOMPARE(restored.saveWithHistory(), history);
        restored.press("undo");
        QCOMPARE(restored.save(), rectangular);
        restored.press("redo");
        restored.press("grad");
        QCOMPARE(restored.rows().last(), QString("1.414213562 ∠ 50 grad"));
        restored.press("rad");
        restored.configure("significant", 3);
        QCOMPARE(restored.rows().last(), QString("1.41 ∠ 0.785 rad"));
        QCOMPARE(restored.press("copy").copyText, QString("(1,1)"));
        restored.press("rect");
        QCOMPARE(restored.rows().last(), QString("(1,1)"));
        restored.press("undo");
        QCOMPARE(restored.display()["complexMode"].toString(), QString("POLAR"));
        QVERIFY(restored.restore(rectangular));
        QCOMPARE(restored.display()["complexMode"].toString(), QString("RECT"));
        QVERIFY(!restored.restore(b.save().left(4)));
        QCOMPARE(restored.save(), rectangular);
        b.press("abs");
        b.press("rect");
        b.press("lastx");
        QCOMPARE(b.rows().last(), QString("(1,1)"));
        b.press("sign");
        QCOMPARE(b.rows(true).last(), QString("(0.707106781186547524400844362104849039284835937688474036588339869,"
                                               "0.707106781186547524400844362104849039284835937688474036588339869)"));
    }

    void polarErrors() {
        Backend b;
        b.press("polar");
        b.press("paste", "(0,0)");
        QCOMPARE(b.rows().last(), QString("0 ∠ —"));
        auto fails = [&](QString key, QString error) {
            const auto before = b.saveWithHistory();
            b.press(key);
            QCOMPARE(b.error(), error);
            QCOMPARE(b.saveWithHistory(), before);
        };
        fails("arg", "Undefined result");
        b.press("sign");
        QCOMPARE(b.rows(true).last(), QString("(0,0)"));
        b.press("paste", "(9e10000,9e10000)");
        QCOMPARE(b.rows().last(), QString("(9e10000,9e10000)"));
        fails("abs", "Numeric overflow");
        b.press("sign");
        QCOMPARE(b.rows().last(), QString("1 ∠ 45°"));
        b.press("paste", "(1e10000,1e-10000)");
        fails("sign", "Numeric underflow");
        fails("arg", "Numeric underflow");
        b.press("paste", "2_m");
        fails("abs", "Invalid number");
        b.press("program", "bad << rect (0,0) arg >>");
        const auto before = b.saveWithHistory();
        b.press("call", "bad");
        QCOMPARE(b.error(), QString("Undefined result"));
        QCOMPARE(b.saveWithHistory(), before);
    }

    // HP 48G User's Guide 12-13. OmaRPN requires explicit complex inputs.
    // Full-precision references computed independently with mpmath at 200 digits.
    void complexScientific() {
        Backend b;
        b.configure("significant", 2);
        b.press("paste", "(-2,-3)");
        b.press("sqrt");
        QCOMPARE(b.press("copy").copyText,
                 QString("(0.895977476129838124715733755290043441043324199554931493244900699,"
                         "-1.674149228035540040448039300849051821674708677883920366727287836)"));
        b.press("lastx");
        QCOMPARE(b.rows(true).last(), QString("(-2,-3)"));
        b.press("paste", "3");
        b.press("^");
        QCOMPARE(b.rows(true).last(), QString("(46,-9)"));
        const auto after = b.save();
        b.press("undo");
        QCOMPARE(b.rows(true).last(), QString("3"));
        b.press("redo");
        QCOMPARE(b.save(), after);
        b.press("lastarg");
        QCOMPARE(b.rows(true).mid(2), QStringList({"(-2,-3)", "3"}));
        b.press("paste", "(1,1e-100)");
        b.press("paste", "1e100");
        b.press("^");
        QCOMPARE(b.rows(true).last(),
                 QString("(0.5403023058681397174009366074429766037323104206179222276700972554,"
                         "0.84147098480789650665250232163029899962256306079837106567275171)"));
        // Exact imaginary part ends in ...0625, halfway at digit 64.
        b.press("paste", "(10.6718401623375108,-0.0000386175960848890175)");
        b.press("paste", "3");
        b.press("^");
        b.press("im");
        QCOMPARE(b.rows(true).last(), QString("-0.01319426232755886342834845596020455431356157797465735615572589062"));
        for (auto mode : {"deg", "grad", "rad"}) {
            b.press(mode);
            b.press("paste", "(1,2)");
            b.press("exp");
            QCOMPARE(b.rows(true).last(),
                     QString("(-1.13120438375681363843125525551079471062886799582652575021772191,"
                             "2.471726672004818927616930893551664532736190369241008184200758835)"));
            b.press("paste", "(-1,0)");
            b.press("ln");
            QCOMPARE(b.rows(true).last(),
                     QString("(0,3.141592653589793238462643383279502884197169399375105820974944592)"));
        }
    }

    // Principal values from mpmath at 250 decimal digits. Complex inputs
    // select this branch explicitly (HP 48G User's Guide 12-11–13).
    void principalPowersAndRoots() {
        for (auto mode : {"deg", "grad", "rad"}) {
            Backend b;
            b.configure("significant", 2);
            b.press(mode);
            b.press("paste", "(2,3)");
            b.press("paste", "(4,-5)");
            const auto before = b.save();
            b.press("^");
            QCOMPARE(b.press("copy").copyText,
                     QString("(-18175.48769862527722289931000055104951828911753517812611338714564,"
                             "-14117.56783925067617359574670843852204469512821533203632850484501)"));
            b.press("undo");
            QCOMPARE(b.save(), before);
            b.press("root");
            const auto after = b.save();
            QCOMPARE(b.press("copy").copyText,
                     QString("(0.9734587361983800034520621927682253301912265982675801083628561155,"
                             "0.2509321295576377153463003109641356251818692192779764751947803754)"));
            b.press("undo");
            QCOMPARE(b.save(), before);
            b.press("redo");
            QCOMPARE(b.save(), after);
            b.press("lastarg");
            QCOMPARE(b.rows(true).mid(1), QStringList({"(2,3)", "(4,-5)"}));
            b.press("lastx");
            QCOMPARE(b.rows(true).last(), QString("(4,-5)"));
        }
    }

    void complexScientificErrors() {
        Backend b;
        b.press("paste", "(3,4)");
        b.press("enter");
        b.press("stoA");
        auto fails = [&](QString key, QString expected) {
            const auto before = b.saveWithHistory();
            b.press(key);
            QCOMPARE(b.error(), expected);
            QCOMPARE(b.saveWithHistory(), before);
        };
        b.press("paste", "(0,0)");
        fails("root", "Root degree cannot be zero");
        b.press("paste", "(0,1)");
        fails("^", "Undefined result");
        fails("root", "Undefined result");
        b.press("drop");
        b.press("paste", "-0.5");
        fails("^", "Division by zero");
        b.press("drop");
        b.press("paste", "(-1,0)");
        b.press("paste", "(0,1e100)");
        fails("^", "Numeric underflow");
        b.press("neg");
        fails("^", "Numeric overflow");
        b.press("drop");
        b.press("drop");
        fails("ln", "Undefined result");
        b.press("paste", "-1");
        fails("^", "Division by zero");
        b.press("paste", "(1e9000,0)");
        fails("exp", "Numeric overflow");
        b.press("9");
        fails("^", "Numeric overflow");
        b.press("drop");
        b.press("neg");
        fails("exp", "Numeric underflow");
        b.press("paste", "-9");
        fails("^", "Numeric underflow");
        b.press("program", "bad << (1,2) exp stoA (0,0) ln >>");
        const auto before = b.saveWithHistory();
        b.press("call", "bad");
        QCOMPARE(b.error(), QString("Undefined result"));
        QCOMPARE(b.saveWithHistory(), before);
    }

    // HP 48G Advanced User's Reference 3-21–23, 3-26–27. Complex
    // trigonometry uses radians, including in degree and grad sessions.
    void complexTrigonometry() {
        Backend b;
        b.configure("significant", 3);
        for (auto mode : {"deg", "grad", "rad"}) {
            b.press(mode);
            b.press("paste", "(1,2)");
            const auto before = b.save();
            b.press("sin");
            QCOMPARE(b.press("copy").copyText,
                     QString("(3.165778513216168146740734617191905538379110767891468932289327464,"
                             "1.959601041421605897070352049989358278436320160184559658801901499)"));
            const auto after = b.save();
            b.press("undo");
            QCOMPARE(b.save(), before);
            b.press("redo");
            QCOMPARE(b.save(), after);
            b.press("lastx");
            QCOMPARE(b.rows(true).last(), QString("(1,2)"));
            b.press("asin");
            QCOMPARE(b.rows().last(), QString("(0.427,1.53)"));
        }
    }

    void complexTrigRecovery() {
        Backend b;
        b.press("paste", "(3,4)");
        b.press("enter");
        b.press("stoA");
        auto fails = [&](QString key, QString expected) {
            const auto before = b.saveWithHistory();
            b.press(key);
            QCOMPARE(b.error(), expected);
            QCOMPARE(b.saveWithHistory(), before);
        };
        for (auto pair : {"(0,1)", "(0,-1)"}) {
            b.press("paste", pair);
            fails("atan", "Undefined result");
        }
        for (auto pair : {"(1,0)", "(-1,0)"}) {
            b.press("paste", pair);
            fails("atanh", "Undefined result");
        }
        b.press("pi");
        b.press("paste", "2");
        b.press("/");
        b.press("paste", "0");
        b.press("r->c");
        fails("tan", "Tangent undefined at this angle");
        b.press("c->r");
        b.press("swap");
        b.press("r->c");
        fails("tanh", "Tangent undefined at this angle");
        b.press("paste", "(0,1e9000)");
        fails("sin", "Numeric overflow");
        b.press("paste", "(1,1e9000)");
        fails("cos", "Numeric overflow");
        fails("tan", "Numeric underflow");
        b.press("paste", "(1e9000,1)");
        fails("tanh", "Numeric underflow");
        b.press("program", "bad << (1,2) cos stoA (0,1) atan >>");
        const auto before = b.saveWithHistory();
        b.press("call", "bad");
        QCOMPARE(b.error(), QString("Undefined result"));
        QCOMPARE(b.saveWithHistory(), before);
    }

    void complexRecovery() {
        Backend b;
        auto fails = [&](QString key, QString payload = {}) {
            const auto before = b.saveWithHistory();
            b.press(key, payload);
            QVERIFY2(!b.error().isEmpty(), qPrintable(key + payload));
            QCOMPARE(b.saveWithHistory(), before);
        };
        for (auto literal : {"(,1)", "(1,)", "(1,2,3)", "((1,2),3)", "(1,2_m)", "(#1,2)", "(1,2", "(1e99999,0)"})
            fails("paste", literal);
        b.press("paste", "2");
        fails("re");
        b.press("paste", "(7,9)");
        auto corrupt = legacyPayload(b.save());
        const int pos = corrupt.indexOf(QByteArray::fromHex("00370d000000020039"));
        QVERIFY(pos > 0);
        corrupt[pos + 8] = 'x';
        const auto saved = b.save();
        QVERIFY(!b.restore(corrupt));
        QCOMPARE(b.save(), saved);
        for (auto op : {"<", "sig+", "r->c", "fact", "r2b"}) fails(op);
        b.press("program", "bad << dup stoA (0,0) / >>");
        fails("call", "bad");
        b.press("0");
        fails("/");
        b.press("enter");
        fails("/");
        b.press("drop");
        b.press("paste", "(0,0)");
        fails("/");
        fails("inv");
        b.press("drop");
        b.press("paste", "#1d");
        fails("+");
        b.press("drop");
        b.press("paste", "(1e9000,1e9000)");
        fails("square");
        b.press("paste", "(1e-9000,0)");
        fails("square");
        for (int i = b.rows().size(); i < 100; ++i) b.press("enter");
        fails("c→r");
        b.press("drop");
        b.press("c→r");
        QCOMPARE(b.rows().size(), 100);
    }

    // HP 48G User's Guide 29-2 and Advanced User's Reference 3-333–334, 3-395.
    void stringObjects() {
        Backend b;
        b.press("paste", "\"left  \"");
        b.press("enter");
        b.press("stoA");
        b.press("paste", "\"right\"");
        b.press("+");
        QCOMPARE(b.rows(), QStringList{"\"left  right\""});
        QCOMPARE(b.press("copy").copyText, QString("\"left  right\""));
        b.press("lastarg");
        QCOMPARE(b.rows(), QStringList({"\"left  right\"", "\"left  \"", "\"right\""}));
        b.press("sto", "label");
        b.recordResult("label");
        Backend restored;
        restored.restore(b.saveWithHistory());
        QCOMPARE(restored.saveWithHistory(), b.saveWithHistory());
        restored.press("rcl", "label");
        restored.press("same");
        QCOMPARE(restored.rows().last(), QString("0"));
        b.press("clear");
        b.configure("significant", 3);
        b.press("paste", "1.23456");
        b.press("→str");
        QCOMPARE(b.rows().last(), QString("\"1.23\""));
        b.press("lastx");
        QCOMPARE(b.rows(true).last(), QString("1.23456"));
        b.press("clear");
        b.press("paste", "\"9 4 - 2\"");
        const auto before = b.save();
        b.press("str→");
        QCOMPARE(b.rows(), QStringList({"5", "2"}));
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        b.press("lastx");
        QCOMPARE(b.rows().last(), QString("\"9 4 - 2\""));
    }

    void stringErrors() {
        Backend b;
        b.press("paste", "8");
        auto fails = [&](QString key, QString payload = {}) {
            const auto before = b.saveWithHistory();
            b.press(key, payload);
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.saveWithHistory(), before);
        };
        fails("str->");
        fails("paste", "\"unfinished");
        fails("program", "bad << \"unfinished >>");
        b.press("paste", "\"3 temp sto rad 0 /\"");
        fails("str→");
        fails("square");
        b.press("paste", "\"undo\"");
        fails("str->");
        b.press("program", "recursive << \"recursive\" str-> >>");
        fails("call", "recursive");
        QCOMPARE(b.error(), QString("Program limit exceeded"));
        b.press("paste", "\"" + QString(33000, 'x') + "\"");
        QVERIFY(b.error().isEmpty());
        b.press("enter");
        fails("+");
        b.press("undo");
        b.press("drop");
        QCOMPARE(b.rows().last(), QString("\"undo\""));
    }

    // HP 48G Advanced User's Reference 3-51, 3-88, 3-123 and 1-75–76.
    void programDisplay() {
        Backend b;
        b.press("paste", "8");
        b.press("square");
        const auto original = b.saveWithHistory();
        b.press("cllcd");
        QCOMPARE(b.saveWithHistory(), original);
        QCOMPARE(b.programDisplay().visibleLines(), QStringList(7));
        b.press("program", R"(board << cllcd "Top" -1 disp 1/3 2 disp 2_m 3 disp "End" 8 disp 7 freeze >>)");
        b.press("call", "board");
        QCOMPARE(b.error(), QString());
        QCOMPARE(b.rows(), QStringList{"64"});
        const QStringList lines{"Top", "1/3", "2_m", "", "", "", "End"};
        QCOMPARE(b.programDisplay().visibleLines(), lines);
        b.press("lastx");
        QCOMPARE(b.rows().last(), QString("8"));
        for (int n : {0, 1, 2, 3, 4, 5, 6, 7, -1, 8}) {
            b.press("paste", QString::number(n));
            b.press("freeze");
            const auto mask = n < 0 || n > 7 ? 7 : n;
            const auto visible = b.programDisplay().visibleLines();
            QCOMPARE(b.programDisplay().mask, mask);
            QCOMPARE(visible.size(), (mask & 3) ? 7 : 0);
            QCOMPARE(visible.value(1), (mask & 1) ? QString("1/3") : QString());
            QCOMPARE(visible.value(6), (mask & 2) ? QString("End") : QString());
        }
        b.press("paste", "\"12345678901234567890😀XY\"");
        b.press("paste", "4");
        b.press("disp");
        QCOMPARE(b.programDisplay().lines[3], QString("12345678901234567890😀…"));
        QVERIFY(b.restore(b.saveWithHistory()));
        QVERIFY(!b.programDisplay().active);
        b.press("program", R"(brief << "gone" 1 disp >>)");
        b.press("call", "brief");
        QVERIFY(b.programDisplay().visibleLines().isEmpty());
    }

    void programDisplayErrors() {
        Backend b;
        auto fail = [&](QString command, QString payload = {}) {
            const auto before = b.saveWithHistory();
            const auto visible = b.programDisplay().visibleLines();
            b.press(command, payload);
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.saveWithHistory(), before);
            QCOMPARE(b.programDisplay().visibleLines(), visible);
        };
        fail("disp");
        fail("freeze");
        b.press("paste", "\"kept\"");
        fail("disp");
        fail("freeze");
        for (QString invalid : {"1.5", "#1d", "2_m", "\"3\""}) {
            b.press("paste", invalid);
            fail("disp");
            fail("freeze");
            b.press("drop");
        }
        b.press("paste", "1");
        b.press("disp");
        b.press("program", R"(badDraw << cllcd "bad" 1 disp 0 freeze 0 inv >>)");
        fail("call", "badDraw");
        b.press("program", "recoverDraw << iferr badDraw then 7 freeze end >>");
        b.press("call", "recoverDraw");
        QVERIFY(b.error().isEmpty());
        QCOMPARE(b.programDisplay().visibleLines().first(), QString("kept"));
    }

    // HP 48G Advanced User's Reference 3-154–156 (two-string input), 3-196 (msgbox).
    void interactivePrograms() {
        Backend b;
        QStringList prompts, defaults;
        b.setProgramPrompt([&](const QString &message, QString *answer, const Backend::InputOptions &) {
            prompts << message;
            if (answer) {
                defaults << *answer;
                *answer = "  2 \"hi\" \\ λ  ";
            }
            return true;
        });
        b.press("paste", "5");
        b.press("square");
        b.press("program", R"(ask << "Name?" "Guest" input "Thanks" msgbox >>)");
        const auto before = b.save();
        b.press("call", "ask");
        QCOMPARE(b.error(), QString());
        QCOMPARE(prompts, QStringList({"Name?", "Thanks"}));
        QCOMPARE(defaults, QStringList{"Guest"});
        QCOMPARE(b.rows(), QStringList({"25", "\"  2 \\\"hi\\\" \\\\ λ  \""}));
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        QCOMPARE(prompts.size(), 2);
        b.press("lastx");
        QCOMPARE(b.rows().last(), QString("5"));
        const auto prefix = QString(74, 'a') + "😀";
        b.press("paste", '"' + prefix + "extra\"");
        b.press("msgbox");
        QCOMPARE(prompts.last(), prefix);
        QCOMPARE(b.rows().last(), QString("5"));
    }

    // HP 48G Advanced User's Reference 3-154–156. OmaRPN uses a
    // single-line editor and projects row coordinates onto 22 columns.
    void inputLists() {
        Backend b;
        QList<Backend::InputOptions> seen;
        QStringList initial, replies;
        b.setProgramPrompt([&](const QString &, QString *answer, const Backend::InputOptions &options) {
            seen.append(options);
            initial.append(*answer);
            if (replies.isEmpty()) return false;
            *answer = replies.takeFirst();
            return true;
        });
        b.press("paste", "\"Edit\"");
        b.press("paste", "{ v { -1 2 } α \"😀bc\" alg }");
        const auto before = b.saveWithHistory();
        Backend copy;
        QVERIFY(copy.restore(before));
        QCOMPARE(copy.rows(), b.rows());
        replies = {"1)", "if 1", "1 0 / 4 'temp' sto"};
        b.press("input");
        QCOMPARE(b.error(), QString());
        QCOMPARE(initial, QStringList({"😀bc", "1)", "if 1"}));
        QCOMPARE(seen.first().cursor, 1);
        QVERIFY(seen.first().overwrite && seen.first().notation == "alg" && seen.first().alpha);
        QVERIFY(seen.first().verify && !seen.first().retry);
        QVERIFY(seen.last().retry);
        QCOMPARE(seen.last().cursor, -1);
        QCOMPARE(b.rows(), QStringList{"\"1 0 / 4 'temp' sto\""});
        QVERIFY(b.variables().isEmpty());
        b.press("undo");
        QCOMPARE(b.rows(), copy.rows());
        b.press("redo");
        QCOMPARE(seen.size(), 3);
        auto run = [&](QString list, int cursor, bool overwrite) {
            b.press("clear");
            b.press("paste", "\"Edit\"");
            b.press("paste", list);
            replies = {"« 2 sq »"};
            b.press("input");
            QCOMPARE(b.error(), QString());
            QCOMPARE(seen.last().cursor, cursor);
            QCOMPARE(seen.last().overwrite, overwrite);
        };
        run("{ -2 \"abcd\" }", 1, true);
        run("{ 0 }", -1, false);
        run("{ alpha 7 \"a😀\" }", 2, false);
        run("{ { 2 2 } \"abcdefghijklmnopqrstuvwx\" }", 23, false);
        run("{ { 1 0 } \"abc\" }", 3, false);
        run("{ v }", -1, false);
        run("{ rpn v }", -1, false);
        QCOMPARE(seen.last().notation, "rpn");
        run("{ fun }", -1, false); // Without V even non-expression text is accepted.
        QCOMPARE(seen.last().notation, "fun");

        auto verify = [&](const QString &flags, const QString &invalid, const QString &valid) {
            b.press("clear");
            b.press("paste", "\"Formula\"");
            b.press("paste", flags);
            Backend restored;
            const auto saved = b.saveWithHistory();
            QVERIFY(restored.restore(saved));
            QCOMPARE(restored.rows(), b.rows());
            replies = {invalid, valid};
            b.press("input");
            QCOMPARE(b.error(), QString());
            QVERIFY(replies.isEmpty() && seen.last().retry);
            QCOMPARE(initial.last(), invalid);
            QCOMPARE(b.rows(), QStringList{"\"" + valid + "\""});
            QCOMPARE(b.undoDepth(), restored.undoDepth() + 1);
            b.press("undo");
            QCOMPARE(b.rows(), restored.rows());
        };
        verify("{ v alg }", "sqrt(", "sqrt(9)+1/0");
        verify("{ fun alpha v }", "sqrt[4]", "  Sqrt[-1]  ");
        verify("{ v fun }", "1 2 +", "Log[2,8]");
        verify("{ rpn v }", "1)", "1 0 /");
        QVERIFY(b.degrees());
        b.press("clear");
        b.press("paste", "\"Question\"");
        for (const auto &list : {"{ alg fun }", "{ rpn alg }", "{ fun rpn }", "{ }", "{ 2 3 }", "{ \"a\" \"b\" }", "{ { 0 1 } }",
                                 "{ { 2 } }", "{ { 1 -2 } }", "{ 1.25 }", "{ 1_m }"}) {
            b.press("paste", list);
            const auto saved = b.saveWithHistory();
            b.press("input");
            QCOMPARE(b.error(), "Invalid list");
            QCOMPARE(b.saveWithHistory(), saved);
            b.press("drop");
        }
        b.press("paste", "{ v }");
        const auto saved = b.saveWithHistory();
        replies = {"("};
        b.press("input");
        QCOMPARE(b.error(), "Program cancelled");
        QCOMPARE(b.saveWithHistory(), saved);
        replies = {"\n"};
        b.press("input");
        QCOMPARE(b.error(), "Invalid string");
        QCOMPARE(b.saveWithHistory(), saved);
    }

    // HP 48G Advanced User's Reference 3-154–156 specifies string replies.
    // The list-local obj flag explicitly requests an OmaRPN executable object.
    void inputObjects() {
        Backend b;
        QStringList replies;
        int prompts = 0;
        bool retried = false;
        b.setProgramPrompt([&](const QString &, QString *answer, const Backend::InputOptions &options) {
            ++prompts;
            retried = options.retry;
            if (replies.isEmpty()) return false;
            *answer = replies.takeFirst();
            return true;
        });
        auto ask = [&](const QString &flags, const QStringList &answers) {
            replies = answers;
            b.press("paste", "\"Formula?\"");
            b.press("paste", flags);
            b.press("input");
        };
        ask("{ v obj fun }", {"sqrt[9]", "Sin[Pi / 2]"});
        QCOMPARE(b.error(), QString());
        QVERIFY(retried && prompts == 2);
        QCOMPARE(b.rows(), QStringList{"fun'Sin[Pi / 2]'"});
        QCOMPARE(b.inspectLevel(1).value("expression").toString(), b.rows().last());
        QCOMPARE(b.inspectLevel(1).value("notation").toString(), QString("FUN"));
        b.press("undo");
        b.press("redo");
        QCOMPARE(prompts, 2);
        b.press("sto", "formula");
        Backend restored;
        QVERIFY(restored.restore(b.saveWithHistory()));
        restored.press("rcl", "formula");
        QCOMPARE(restored.rows().last(), "fun'Sin[Pi / 2]'");
        restored.press("eval");
        QCOMPARE(restored.rows().last(), "1");
        QVERIFY(restored.degrees());
        restored.debugCall("formula", [](const Backend &, Backend::DebugEvent, const auto &, const QString &, bool) {
            return true;
        });
        QCOMPARE(restored.error(), QString());
        QCOMPARE(restored.rows(), QStringList({"1", "1"}));
        ask("{ alg v obj }", {"3 4 +", "sqrt(25)"});
        QVERIFY(retried);
        QCOMPARE(b.rows().last(), "'sqrt(25)'");
        b.press("eval");
        QCOMPARE(b.rows().last(), "5");
        ask("{ rpn v obj }", {"1)", "3 4 +"});
        QVERIFY(retried);
        QCOMPARE(b.rows().last(), "<< 3 4 + >>");
        b.press("eval");
        QCOMPARE(b.rows().last(), "7");
        ask("{ obj }", {"« 2 * »"});
        b.press("eval");
        QCOMPARE(b.rows().last(), "14");
        ask("{ fun obj }", {"fun'Sqrt[-1]'"});
        const auto saved = b.saveWithHistory();
        b.press("eval");
        QVERIFY(!b.error().isEmpty() && b.degrees());
        QCOMPARE(b.saveWithHistory(), saved);
        b.press("paste", "\"Formula?\"");
        b.press("paste", "{ fun obj }");
        const auto invalid = b.saveWithHistory();
        replies = {"Sqrt["};
        b.press("input");
        QCOMPARE(b.error(), "Invalid syntax");
        QCOMPARE(b.saveWithHistory(), invalid);
        QVERIFY(!b.validLiteral("fun'sqrt[2]'"));
        QVERIFY(!b.validLiteral("<< fun'Sqrt[]' >>"));
        QVERIFY(b.validLiteral("fun'Sqrt[3^2 + 4^2]'"));
        b.press("clear");
        b.press("paste", "fun'Power[2,3]'");
        b.press("eval");
        QCOMPARE(b.rows(), QStringList{"8"});
    }

    void promptErrors() {
        Backend b;
        auto fail = [&](QString key, QString error, QString payload = {}) {
            const auto before = b.saveWithHistory();
            b.press(key, payload);
            QCOMPARE(b.error(), error);
            QCOMPARE(b.saveWithHistory(), before);
        };
        fail("input", "Need X and Y values");
        fail("msgbox", "Need X value");
        b.press("paste", "5");
        fail("input", "Need Y value");
        fail("msgbox", "Invalid string");
        b.press("paste", "\"text\"");
        fail("input", "Invalid string");
        fail("msgbox", "Program prompts require an interactive terminal");
        b.press("swap");
        fail("input", "Invalid string");
        b.press("drop");
        b.press("paste", "\"\"");
        fail("input", "Program prompts require an interactive terminal");
        b.setProgramPrompt([](const QString &, QString *reply, const Backend::InputOptions &) {
            *reply = "\n";
            return true;
        });
        fail("input", "Invalid string");
        b.setProgramPrompt([](const QString &, QString *, const Backend::InputOptions &) { return false; });
        b.press("program", "ask << rad 3 temp sto iferr input then 2 end >>");
        fail("call", "Program cancelled", "ask");
        b.setProgramPrompt([](const QString &, QString *, const Backend::InputOptions &) { return true; });
        b.press("input");
        QVERIFY(b.error().isEmpty());
        QCOMPARE(b.rows(), QStringList{"\"\""});
    }

    // HP 48G Advanced User's Reference 3-159–160, 3-373–374 and ASN 3-24.
    void keyAndWait() {
        Backend b;
        int timeout = 0;
        int reply = 821;
        b.setProgramWait([&](int ms) { timeout = ms; return reply; });
        b.press("key");
        QCOMPARE(timeout, 0);
        QCOMPARE(b.rows(), QStringList({"82", "1"}));
        b.press("clear");
        for (QString argument : {"0", "-1"}) {
            b.press("paste", argument);
            const auto before = b.save();
            b.press("wait");
            QCOMPARE(timeout, -1);
            QCOMPARE(b.rows(), QStringList{"82.1"});
            b.press("undo");
            QCOMPARE(b.save(), before);
            reply = 225;
            b.press("redo");
            QCOMPARE(b.rows(), QStringList{"82.1"});
            b.press("clear");
            reply = 821;
        }
        reply = 0;
        b.press("key");
        QCOMPARE(b.rows(), QStringList{"0"});
        b.press("paste", "1/8");
        b.press("wait");
        QCOMPARE(timeout, 125);
        QCOMPARE(b.rows(), QStringList{"0"});
        b.press("paste", "0.0001");
        b.press("wait");
        QCOMPARE(timeout, 1);
    }

    void interactiveTurnBudget() {
        Backend b;
        int turns = 0;
        b.setProgramWait([&](int timeout) {
            if (timeout >= 0) return 0;
            ++turns;
            return 821;
        });
        b.press("program", "game << 1 4 start 1 1000 start 1 drop next 0 wait drop next >>");
        b.press("call", "game");
        QVERIFY(b.error().isEmpty());
        QCOMPARE(turns, 4);
        for (QString step : {"key drop", "0.01 wait"}) {
            b.press("program", "idle << 1 5000 start " + step + " next >>");
            const auto before = b.saveWithHistory();
            b.press("call", "idle");
            QCOMPARE(b.error(), QString("Program limit exceeded"));
            QCOMPARE(b.saveWithHistory(), before);
        }
    }

    void keyAndWaitErrors() {
        Backend b;
        auto fail = [&](QString op, QString error, QString payload = {}) {
            const auto before = b.saveWithHistory();
            b.press(op, payload);
            QCOMPARE(b.error(), error);
            QCOMPARE(b.saveWithHistory(), before);
        };
        fail("wait", "Need X value");
        for (QString bad : {"-2", "-0.5", "#1d", "1_m", "\"x\""}) {
            b.press("paste", bad);
            fail("wait", "Invalid number");
            b.press("drop");
        }
        b.press("paste", "1e99");
        fail("wait", "Numeric overflow");
        b.press("clear");
        b.press("paste", "0");
        fail("wait", "Program prompts require an interactive terminal");
        b.setProgramWait([](int) { return 0; });
        fail("wait", "Program prompts require an interactive terminal");
        b.setProgramWait([](int) { return -1; });
        b.press("program", "reading << rad iferr 0 wait then 3 end >>");
        fail("call", "Program cancelled", "reading");
        b.setProgramWait([](int) { return 821; });
        for (int i = 1; i < 99; ++i) b.press("enter");
        fail("key", "Stack full");
        b.press("enter");
        fail("key", "Stack full");
        b.press("drop");
        b.press("drop");
        b.press("key");
        QCOMPARE(b.rows().size(), 100);
    }

    void commandCase() {
        const auto commands = Backend::operations + Backend::statisticsKeys + Backend::controlWords
                            + Backend::variableActions + Backend::reports;
        for (const auto &command : commands) {
            if (command.size() == 1 && QString("ABCDEF").contains(command)) continue;
            if (command.size() == 4 && command.startsWith("sto") && QString("ABCDEF").contains(command.back())) continue;
            QCOMPARE(command, command.toLower());
        }
    }

    // HP 48G Advanced User's Reference 3-128, 3-169, 3-234, 3-245,
    // 3-310 and 3-395. ASCII arrows and Unicode strings are OmaRPN extensions.
    void valueKindCompatibility() {
        Backend b;
        for (const QString other : {"1/1", "#1d"}) {
            b.press("paste", "1");
            b.press("paste", other);
            b.press("same");
            QCOMPARE(b.rows(), QStringList{"0"});
            b.press("clear");
        }
        b.press("paste", "42");
        b.press("paste", "#1d");
        b.press("pick");
        QCOMPARE(b.rows(), QStringList({"42", "42"}));
        b.press("clear");
        b.press("paste", "1_m");
        b.press("enter");
        b.press("==");
        QCOMPARE(b.rows(), QStringList{"1"});
        b.press("clear");
        for (const QString literal : {"\"\"", "{ }", "0"}) {
            b.press("paste", literal);
            b.press("sto", "obj");
            b.press("call", "obj");
            QCOMPARE(b.press("copy").copyText, literal);
        }
        QCOMPARE(b.rows(), QStringList({"\"\"", "{ }", "0"}));
        const auto before = b.saveWithHistory();
        b.press("call", "absent");
        QCOMPARE(b.error(), QString("Unknown variable"));
        QCOMPARE(b.saveWithHistory(), before);
    }

    void listsAsPreviousOperands() {
        Backend b;
        b.press("paste", "{ }");
        b.press("paste", "{ 1/3 }");
        b.press("+");
        Backend restored;
        QVERIFY(restored.restore(b.save()));
        restored.press("lastarg");
        QCOMPARE(restored.rows(true), QStringList({"{ 1/3 }", "{ }", "{ 1/3 }"}));
        restored.press("size");
        QVERIFY(b.restore(restored.save()));
        b.press("lastx");
        QCOMPARE(b.rows(true).last(), QString("{ 1/3 }"));
    }

    void portableNamedValue() {
        Backend source, target;
        source.press("paste", "1/3_m");
        source.press("sto", "third");
        const auto data = source.saveObject("third");
        QVERIFY(!data.isEmpty());
        source.press("paste", "99");
        QCOMPARE(source.saveObject("third"), data);
        target.press("paste", "7");
        QVERIFY(target.importObject(data).isEmpty());
        QCOMPARE(target.rows(), QStringList{"7"});
        const auto before = target.saveWithHistory();
        QVERIFY(!target.importObject(data).isEmpty());
        QVERIFY(!target.importObject(data.chopped(1)).isEmpty());
        QCOMPARE(target.saveWithHistory(), before);
        target.press("undo");
        QVERIFY(target.saveObject("third").isEmpty());
        target.press("redo");
        target.press("rcl", "third");
        QCOMPARE(target.rows(true).last(), QString("1/3_m"));
    }

    void valueSessionCompatibility() {
        // Compressed saveWithHistory() from afb417e. Record the mixed list,
        // calculate 7 2 -, square the result and undo the square.
        const auto fixture = qUncompress(QByteArray::fromBase64(
            "AAAHhHic5ZTBCoJAEIb/0S3Kbj2BSCAklFoigUm+gIjPUIcO3oOuvXfNbEtegw067CzDuLPu7u+34/ZdewCo"
            "6bu2AeBpvy84TNkVMhQc8UCKDXb/bUqryrDljsgctMIIUTCqFgsQI0fCb8Vz7i5RcQs5FWLNXqOe6QkFPdnM"
            "p3pI6YtApwCjecjfAyUpMjkdj8xzLw82O8hh0MqsRI6cjA0wXzglBphTpVxalbKoodxw893iZv5iG3wTwVcx"
            "vtKtslOc+MUdWnyuTtJ7D7jihgvOjqB8AQfyoeM="));
        Backend b;
        QVERIFY(b.restore(fixture));
        QCOMPARE(legacyPayload(b.saveWithHistory()), fixture);
        const QString list = "{ #15d 1/3_m \"\" { } '2+3' << 2 * >> }";
        QCOMPARE(b.rows(true), QStringList({list, "5"}));
        b.press("redo");
        QCOMPARE(b.rows(true).last(), QString("25"));
        b.press("undo");
        b.press("lastarg");
        QCOMPARE(b.rows(true), QStringList({list, "5", "7", "2"}));
        b.press("clear");
        b.press("result", "1");
        QCOMPARE(b.press("copy").copyText, list);
        b.press("enter");
        b.press("same");
        QCOMPARE(b.rows(), QStringList{"1"});
    }

    void generatedProgramRoundTrips() {
        QRandomGenerator random(4829107);
        for (int trial = 0; trial < 96; ++trial) {
            int value = random.bounded(100);
            QString expression = QString::number(value), program = expression;
            const int steps = random.bounded(2, 8);
            for (int step = 0; step < steps; ++step) {
                const int operand = random.bounded(10);
                const auto op = QString("+-*").at(random.bounded(3));
                if (op == '+') value += operand;
                else if (op == '-') value -= operand;
                else value *= operand;
                expression = QString("(%1%2%3)").arg(expression).arg(op).arg(operand);
                program = QString("<< %1 >> eval %2 %3").arg(program).arg(operand).arg(op);
            }
            expression = "'" + expression + "'";
            program = "<< " + program + " >>";
            const auto expected = QString::number(value);
            const int depth = 1 + trial % 16;
            const auto list = QString("{ ").repeated(depth) + "1/3 2_m \"two  words\" " + expression
                + " " + program + QString(" }").repeated(depth);
            Backend engine;
            engine.press("paste", list);
            QVERIFY2(engine.error().isEmpty(), qPrintable(list));
            const auto original = engine.save();
            engine.press("size");
            QCOMPARE(engine.rows(), QStringList{depth == 1 ? "5" : "1"});
            const auto sized = engine.save();
            engine.press("undo");
            QCOMPARE(engine.save(), original);
            const auto history = engine.saveWithHistory();
            Backend restored;
            QVERIFY(restored.restore(history));
            QCOMPARE(restored.saveWithHistory(), history);
            for (const auto &invalid : {list.chopped(1), program.chopped(1), expression.chopped(2) + "*'"}) {
                restored.press("paste", invalid);
                QVERIFY2(!restored.error().isEmpty(), qPrintable(invalid));
                QCOMPARE(restored.saveWithHistory(), history);
            }
            restored.press("redo");
            QCOMPARE(restored.save(), sized);
            for (int index : {4, 5}) {
                Backend copy;
                QVERIFY(copy.restore(original));
                for (int level = 1; level <= depth; ++level) {
                    copy.press("paste", QString::number(level == depth ? index : 1));
                    copy.press("get");
                }
                copy.press("eval");
                QCOMPARE(copy.error(), QString());
                QCOMPARE(copy.rows(), QStringList{expected});
            }
        }
    }

    void nestedFailurePreservesRedo() {
        Backend b;
        b.press("program", "outer << rad 42 marker sto << 1 0 / >> eval >>");
        b.press("program", "again << 42 marker sto again >>");
        b.press("paste", "{ 1/3 2_m }");
        b.press("size");
        const auto after = b.save();
        b.press("undo");
        const auto before = b.saveWithHistory();
        for (const QString name : {"outer", "again"}) {
            b.press("call", name);
            QCOMPARE(b.error(), QString(name == "outer" ? "Division by zero" : "Program limit exceeded"));
            QCOMPARE(b.saveWithHistory(), before);
        }
        QVERIFY(!b.restore(legacyPayload(before).chopped(1)));
        QCOMPARE(b.saveWithHistory(), before);
        b.press("redo");
        QCOMPARE(b.save(), after);
    }

    void listObjects() {
        Backend b;
        b.configure("significant", 3);
        const QString literal = "{ 1.23456789 { 1/3 #15d 2_m } \"a  b\" '2+3' << 2 * >> }";
        b.press("paste", literal);
        QCOMPARE(b.error(), QString());
        QVERIFY(b.rows().last().startsWith("{ 1.23 "));
        QCOMPARE(b.press("copy").copyText, literal);
        b.press("enter");
        b.press("stoA");
        b.recordResult("list");
        b.press("sto", "board");
        b.press("rcl", "board");
        b.press("size");
        QCOMPARE(b.rows(), QStringList{"5"});
        Backend restored;
        QVERIFY(restored.restore(b.saveWithHistory()));
        QCOMPARE(restored.saveWithHistory(), b.saveWithHistory());
        QCOMPARE(restored.results(true).first().value, literal);
        QCOMPARE(restored.memory(true).first(), literal);
        restored.press("lastx");
        restored.press("paste", "{2}");
        restored.press("get");
        restored.press("list→");
        QCOMPARE(restored.rows(true), QStringList({"5", "1/3", "#15d", "2_m", "3"}));
        restored.press("->list");
        QCOMPARE(restored.rows(true), QStringList({"5", "{ 1/3 #15d 2_m }"}));
        restored.press("paste", "1");
        restored.press("get");
        restored.press("paste", "3");
        restored.press("*");
        QCOMPARE(restored.rows().last(), QString("1"));
        b.press("clear");
        b.press("paste", "'board'");
        b.press("paste", "1");
        b.press("paste", "\"X\"");
        const auto before = b.save();
        b.press("put");
        QVERIFY(b.rows().isEmpty());
        QVERIFY(b.variables().value("board").toString().startsWith("{ \"X\" "));
        QCOMPARE(b.memory(true).first(), literal);
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        b.press("paste", "'board'");
        b.press("paste", "1");
        b.press("get");
        QCOMPARE(b.rows(), QStringList{"\"X\""});
    }

    void listFailures() {
        Backend b;
        auto fail = [&](QString op, QString payload = {}) {
            const auto before = b.saveWithHistory();
            b.press(op, payload);
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.saveWithHistory(), before);
        };
        fail("get");
        for (QString literal : {"{", "}", "{{1}", "{ << 1 }", "{ 1 + }", "{ 1 0/0 }"})
            fail("paste", literal);
        fail("program", "bad << } >>");
        b.press("paste", "{1 2}");
        fail("put");
        b.press("paste", "3");
        fail("get");
        fail("→list");
        b.press("paste", "9");
        fail("put");
        b.press("drop");
        b.press("drop");
        for (QString index : {"0", "-1", "1.5", "1_m", "#1d", "{}", "{1 2}"}) {
            b.press("paste", index);
            fail("get");
            b.press("drop");
        }
        b.press("paste", "-1");
        fail("->list");
        fail("list->");
        b.press("drop");
        const auto deep = QString(16, '{') + "1" + QString(16, '}');
        b.press("paste", deep);
        QVERIFY(b.error().isEmpty());
        fail("paste", "{" + deep + "}");
        b.press("paste", "1");
        fail("->list");
        b.press("drop");
        b.press("clear");
        b.press("paste", "{1}");
        for (int i = 0; i < 13; ++i) {
            b.press("enter");
            b.press("+");
        }
        QVERIFY(b.error().isEmpty());
        fail("list→");
        b.press("enter");
        fail("+");
        b.press("drop");
        b.press("paste", "1");
        b.press("paste", deep);
        fail("put");
        b.press("clear");
        b.press("paste", "{7 9}");
        b.press("paste", "1");
        b.press("get");
        QCOMPARE(b.rows(), QStringList{"7"});
    }

    void listSessions() {
        auto session = [](QString text, quint8 tag) {
            QByteArray bytes;
            QDataStream out(&bytes, QIODevice::WriteOnly);
            out.setVersion(QDataStream::Qt_6_0);
            out << quint32(0x52504e34) << quint32(1);
            if (tag == 11) out << QString("{") << tag << quint32(1);
            out << text << quint8(tag == 11 ? 1 : tag) << QString() << quint32(6);
            for (int i = 0; i < 6; ++i) out << QString("0") << quint8(1);
            out << true << quint8(64) << quint8(10);
            return bytes;
        };
        Backend b;
        QVERIFY(b.restore(session("<< 0 1 3 for pos pos + next >>", 8)));
        b.press("eval");
        QCOMPARE(b.rows(), QStringList{"6"});
        const auto before = b.saveWithHistory();
        QVERIFY(!b.restore(session("nan", 11)));
        QVERIFY(!b.restore(session("<<  2 >>", 8)));
        QVERIFY(!b.restore(session("{", 1)));
        QVERIFY(!b.restore(session("", 1)));
        QVERIFY(!b.restore(session("1", 8)));
        QVERIFY(!b.restore(session("\"1\"", 9)));
        QVERIFY(!b.restore(session("'1'", 10)));
        QVERIFY(!b.restore(session("1", 255)));
        QByteArray bad;
        QDataStream out(&bad, QIODevice::WriteOnly);
        out << quint32(0x52504e34) << quint32(1) << QString("{") << quint8(11) << quint32(10001);
        QVERIFY(!b.restore(bad));
        QCOMPARE(b.saveWithHistory(), before);
    }

    // HP 48G Advanced User's Reference 3-97 DUP, 3-256 RAND, 3-261 RCL,
    // 3-316 SQ. The PRNG is native to OmaRPN, independent of the HP seed.
    void userRplObjects() {
        Backend b;
        auto run = [&](const QString &source) {
            const auto words = Backend::tokenize(source);
            for (int i = 0; i < words.size(); ++i) {
                const auto step = b.instruction(words, i);
                b.press(step.action, step.payload);
                if (!b.error().isEmpty()) break;
            }
        };
        run("dup");
        QCOMPARE(b.error(), "Need X value");
        run("rand");
        const auto x = b.rows().last().toDouble();
        QVERIFY(x > 0 && x < 1);
        run("clear 1/3 dup sq");
        QCOMPARE(b.rows(), QStringList({"1/3", "1/9"}));
        run("clear 10 'score' sto score 1 + 'score' sto 'score' eval");
        QCOMPARE(b.rows(), QStringList{"11"});
        run("clear 'score' 'alias' sto alias 'alias' rcl");
        QCOMPARE(b.rows(), QStringList({"11", "'score'"}));
        run("clear 5 « → score « 6 'score' sto 'score' eval » » eval score");
        QCOMPARE(b.rows(), QStringList({"6", "11"}));
        run("clear « « → x « x sq » » 'power' sto 5 power » eval");
        QCOMPARE(b.rows(), QStringList{"25"});
        run("clear « if 0 then « if 1 then 3 end » else 7 end » eval");
        QCOMPARE(b.rows(), QStringList{"7"});
        run("clear « 2 » 'number' sto 'number' eval");
        QCOMPARE(b.rows(), QStringList{"2"});
        run("clear 'cycle' 'cycle' sto");
        auto before = b.saveWithHistory();
        run("cycle");
        QCOMPARE(b.error(), "Program limit exceeded");
        QCOMPARE(b.saveWithHistory(), before);
        run("« if »");
        QCOMPARE(b.error(), "Invalid program");
        QCOMPARE(b.saveWithHistory(), before);
        run("« 1 >> >>");
        QVERIFY(!b.error().isEmpty());
        run("clear 42 « 1 100 start score next »");
        before = b.saveWithHistory();
        run("eval");
        QCOMPARE(b.error(), "Stack full");
        QCOMPARE(b.saveWithHistory(), before);
    }

    void definitionEdits() {
        using D = Backend::DefinitionEdit;
        Backend b;
        for (int i = 0; i < 100; ++i) b.press("paste", QString::number(i));
        const auto stack = b.rows(true);
        QCOMPARE(stack.size(), 100);
        const QString cube = "<< 3 ^ >>", fn = "'diff(a,b)=a-b'";
        QVERIFY(b.editDefinition({D::Create, {}, {}, "cube", "« 3 ^ »"}).isEmpty());
        QCOMPARE(b.program("cube"), cube);
        const auto before = b.saveWithHistory();
        for (const auto &op : QList<D>{
                 {D::Replace,"cube","stale","cube",cube}, {D::Create,{},{}, "sin",cube},
                 {D::Create,{},{},"cube",cube}, {D::Replace,"cube",cube,"cube","<< if >>"},
                 {D::Create,{},{},"diff","'diff(x)=' "}, {D::Create,{},{},"wrong",fn}}) {
            QVERIFY(!b.editDefinition(op).isEmpty());
            QCOMPARE(b.saveWithHistory(), before);
        }
        QVERIFY(b.editDefinition({D::Create,{},{},"diff",fn}).isEmpty());
        QVERIFY(b.editDefinition({D::Duplicate,"diff",fn,"other",{}}).isEmpty());
        QCOMPARE(b.program("other"), "'other(a,b)=a-b'");
        const auto original = b.save();
        QVERIFY(b.editDefinition({D::Rename,"cube",cube,"moved",{}}).isEmpty());
        QVERIFY(b.program("cube").isEmpty());
        b.press("undo");
        QCOMPARE(b.save(), original);
        b.press("redo");
        QVERIFY(b.editDefinition({D::Remove,"moved",cube,{},{}}).isEmpty());
        QVERIFY(b.program("moved").isEmpty());
        QCOMPARE(b.rows(true), stack);
    }

    void definitionCatalog() {
        Backend b;
        b.press("program", "cube << 3 ^ >>");
        b.press("paste", "'diff(a,b)=a-b'");
        b.press("sto", "alias");
        b.press("paste", "'1+2'");
        b.press("sto", "expr");
        const auto before = b.saveWithHistory();
        const auto defs = b.definitions();
        QCOMPARE(defs.size(), 2);
        QCOMPARE(defs.first().name, "alias");
        QCOMPARE(defs.first().declared, "diff");
        QCOMPARE(defs.first().parameters, QStringList({"a", "b"}));
        QCOMPARE(defs.last().source, "<< 3 ^ >>");
        QCOMPARE(b.saveWithHistory(), before);
    }

    void namedPrograms() {
        Backend b;
        b.press("program", "cube << 3 ^ >>");
        QCOMPARE(b.program("cube"), QString("<< 3 ^ >>"));
        b.press("program", "twice << 2 * >>");
        b.press("program", "combined << cube twice >>");
        b.press("paste", "3");
        const auto before = b.save();
        b.press("call", "combined");
        QCOMPARE(b.rows(), QStringList{"54"});
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        QCOMPARE(b.rows(), QStringList{"54"});
        b.press("rcl", "cube");
        QCOMPARE(b.press("copy").copyText, QString("<< 3 ^ >>"));
        b.press("enter");
        b.press("stoA");
        b.recordResult("cube rcl");
        Backend restored;
        restored.restore(b.saveWithHistory());
        QCOMPARE(restored.saveWithHistory(), b.saveWithHistory());
        QCOMPARE(restored.memory().first(), QString("<< 3 ^ >>"));
        QCOMPARE(restored.results().first().value, QString("<< 3 ^ >>"));
        restored.press("sto", "another");
        restored.press("purg", "cube");
        QVERIFY(restored.program("cube").isEmpty());
        restored.press("undo");
        restored.press("paste", "2");
        restored.press("call", "another");
        QCOMPARE(restored.rows().last(), QString("8"));
        restored.press("paste", "1/3_m");
        restored.press("call", "twice");
        QCOMPARE(restored.press("copy").copyText, QString("0.") + QString(63, '6') + "7_m");
        restored.press("paste", "1/3");
        restored.press("call", "twice");
        QCOMPARE(restored.press("copy").copyText, QString("2/3"));
        restored.press("program", "identity << enter drop >>");
        for (const auto &value : {"#FFh", "1/3_m", "1.23456789012345678901234567890123456789"}) {
            restored.press("paste", value);
            const auto exact = restored.press("copy").copyText;
            restored.press("call", "identity");
            QCOMPARE(restored.press("copy").copyText, exact);
            restored.press("drop");
        }
    }

    void evaluateRecalledProgram() {
        Backend b;
        b.press("program", "cube << 3 ^ >>");
        b.press("paste", "3");
        b.press("rcl", "cube");
        b.press("purg", "cube");
        const auto before = b.save();
        b.press("eval");
        QCOMPARE(b.rows(), QStringList{"27"});
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        QCOMPARE(b.rows(), QStringList{"27"});
        b.press("lastarg");
        QCOMPARE(b.rows(), QStringList({"27", "3", "3"}));

        b.press("program", "bad << 1 dup stoA 0 / >>");
        b.press("program", "loop << loop rcl eval >>");
        b.press("program", "many << " + QString("enter drop ").repeated(2500) + ">>");
        b.press("program", "budget << many rcl eval many rcl eval >>");
        for (const auto &name : {"bad", "loop", "budget"}) {
            b.press("rcl", name);
            const auto checkpoint = b.saveWithHistory();
            b.press("eval");
            QCOMPARE(b.error(), QString(name == QString("bad") ? "Division by zero" : "Program limit exceeded"));
            QCOMPARE(b.saveWithHistory(), checkpoint);
            b.press("drop");
        }
    }

    void programLoops() {
        Backend b;
        b.press("paste", "99");
        b.press("sto", "i");
        b.press("program", "sumTo << -> n << 0 1 n for i i + next >> >>");
        b.press("program", "nested << 0 1 2 for i 1 3 for j i j * + next next >>");
        b.press("program", "shadow << 1 2 for i 9 9 for i i next i next >>");
        b.press("program", "fractions << 1/3 3 for i i next >>");
        b.press("program", "countdown << while enter 0 > repeat 1 - end >>");
        b.press("program", "mixed << 1 2 for i i while enter repeat if i 1 == then 1 else 2 end - end next >>");
        b.press("program", "skip << if 0 then while 1 repeat end else 7 end while 0 repeat if 1 then clear end end >>");
        b.press("paste", "5");
        Backend restored;
        restored.restore(b.saveWithHistory());
        const auto before = restored.save();
        restored.press("call", "sumTo");
        QCOMPARE(restored.rows(), QStringList{"15"});
        restored.press("undo");
        QCOMPARE(restored.save(), before);
        restored.press("redo");
        QCOMPARE(restored.rows(), QStringList{"15"});
        restored.press("call", "countdown");
        QCOMPARE(restored.rows(), QStringList{"0"});
        restored.press("call", "nested");
        QCOMPARE(restored.rows().last(), QString("18"));
        restored.press("clear");
        restored.press("call", "shadow");
        restored.press("rcl", "i");
        QCOMPARE(restored.rows(), QStringList({"9", "1", "9", "2", "99"}));
        restored.press("clear");
        restored.press("call", "fractions");
        QCOMPARE(restored.rows(), QStringList({"1/3", "4/3", "7/3"}));
        restored.press("clear");
        restored.press("call", "mixed");
        restored.press("call", "skip");
        QCOMPARE(restored.rows(), QStringList({"0", "0", "7"}));
    }

    void savedSignCommands() {
        QByteArray legacy;
        QDataStream out(&legacy, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(0x52504e34) << quint32(2)
            << QString("<< 3 sign >>") << quint8(6)
            << QString("'sign(4)'") << quint8(7)
            << QString() << quint32(6);
        for (int i = 0; i < 6; ++i) out << QString("0") << quint8(1);
        out << true << quint8(64) << quint8(10);
        Backend b;
        QVERIFY(b.restore(legacy));
        QCOMPARE(b.rows(), QStringList({"<< 3 neg >>", "'neg(4)'"}));
        b.press("program", "direction << 3 sign >>");
        Backend copy;
        QVERIFY(copy.restore(b.save()));
        copy.press("call", "direction");
        QCOMPARE(copy.rows().last(), "1");
    }

    void savedControlWordCase() {
        QByteArray legacy;
        QDataStream out(&legacy, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(0x52504e34) << quint32(1)
            << QString("<< 0 1 3 FOR Index Index + NEXT >>") << quint8(5)
            << QString() << quint32(6);
        for (int i = 0; i < 6; ++i) out << QString("0") << quint8(1);
        out << true << quint8(64) << quint8(10);
        Backend b;
        b.restore(legacy);
        QCOMPARE(b.rows(), QStringList{"<< 0 1 3 for Index Index + next >>"});
        b.press("eval");
        QCOMPARE(b.rows(), QStringList{"6"});
        b.press("program", "upper << -> START << START >> >>");
        Backend copy;
        copy.restore(b.save());
        QCOMPARE(copy.program("upper"), "<< -> START << START >> >>");
    }

    void unnamedLoops() {
        Backend b;
        b.press("program", "nested << 1 2 for i 1 2 start i + next next >>");
        b.press("program", "repeatIt << 1/2 3 start 1 2 start 1 + next next >>");
        b.press("program", "single << 2 2 start 7 next >>");
        b.press("paste", "10");
        Backend copy;
        copy.restore(b.save());
        const auto before = copy.save();
        copy.press("call", "nested");
        QCOMPARE(copy.rows(), QStringList{"16"});
        copy.press("undo");
        QCOMPARE(copy.save(), before);
        copy.press("call", "repeatIt");
        QCOMPARE(copy.rows(), QStringList{"16"});
        copy.press("call", "single");
        QCOMPARE(copy.rows(), QStringList({"16", "7"}));
    }

    void unnamedLoopSteps() {
        Backend b;
        b.press("program", "halves << 1 0 start 7 -1/2 step >>");
        b.press("program", "nested << 0 1 2 for i 1 4 start i + i step next >>");
        b.press("program", "once << 1 3 start 9 -1 step >>");
        Backend copy;
        copy.restore(b.save());
        const auto before = copy.save();
        copy.press("call", "halves");
        QCOMPARE(copy.rows(), QStringList({"7", "7", "7"}));
        copy.press("undo");
        QCOMPARE(copy.save(), before);
        copy.press("call", "nested");
        QCOMPARE(copy.rows(), QStringList{"8"});
        copy.press("call", "once");
        QCOMPARE(copy.rows(), QStringList({"8", "9"}));
    }

    void customLoopSteps() {
        Backend b;
        b.press("program", "steps << 1 8 for i i i step >>");
        b.press("program", "halves << 1 0 for i i -1/2 step >>");
        b.press("program", "pairs << 3 1 for i 1 2 for j i j + next -2 step >>");
        Backend copy;
        copy.restore(b.save());
        const auto before = copy.save();
        copy.press("call", "steps");
        QCOMPARE(copy.rows(), QStringList({"1", "2", "4", "8"}));
        copy.press("undo");
        QCOMPARE(copy.save(), before);
        copy.press("call", "halves");
        QCOMPARE(copy.rows(), QStringList({"1", "1/2", "0"}));
        copy.press("clear");
        copy.press("call", "pairs");
        QCOMPARE(copy.rows(), QStringList({"4", "5", "2", "3"}));
    }

    void algebraicFunctions() {
        Backend b;
        b.press("paste", "'dist(a,b) = sqrt(a^2 + b^2)'");
        b.press("define");
        QVERIFY(b.rows().isEmpty());
        b.press("paste", "'scale(x)=dist(x,4)*factor'");
        b.press("define");
        b.press("paste", "2");
        b.press("sto", "factor");
        b.press("paste", "3");
        const auto before = b.save();
        b.press("call", "scale");
        QCOMPARE(b.rows(), QStringList{"10"});
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        b.press("paste", "'scale(3) + 1'");
        Backend copy;
        copy.restore(b.saveWithHistory());
        QCOMPARE(copy.saveWithHistory(), b.saveWithHistory());
        QCOMPARE(copy.program("dist"), "'dist(a,b) = sqrt(a^2 + b^2)'");
        copy.press("eval");
        QCOMPARE(copy.rows(), QStringList({"10", "11"}));
        copy.press("rcl", "dist");
        copy.press("eval");
        QCOMPARE(copy.rows(), QStringList{"14.86606875"});
        copy.press("purg", "scale");
        QVERIFY(copy.program("scale").isEmpty());
        copy.press("undo");
        QCOMPARE(copy.program("scale"), "'scale(x)=dist(x,4)*factor'");
        copy.press("clear");
        copy.press("paste", "'twice(x)=x+x'");
        copy.press("define");
        copy.press("paste", "1/3");
        copy.press("call", "twice");
        QCOMPARE(copy.rows(), QStringList{"2/3"});
        copy.press("paste", "3_m");
        copy.press("call", "twice");
        QCOMPARE(copy.rows().last(), "6_m");
        copy.press("paste", "'(1+1e-50)-1'");
        copy.press("eval");
        QCOMPARE(copy.press("copy").copyText, "1e-50");
    }

    void algebraicErrors() {
        Backend b;
        b.press("define");
        QCOMPARE(b.error(), "Need X value");
        b.press("paste", "5");
        b.press("define");
        QCOMPARE(b.error(), "Invalid expression");
        const auto initial = b.saveWithHistory();
        for (const auto text : {"''", "'1+2", "'  '", "'x$'", "'1 2'", "'x='",
                                "'sin(x)=x'", "'A(x)=x'", "'f(x,x)=0'", "'f(pi)=pi'", "'f(x=1'",
                                "'f(x)='", "'f(x))=1'", "'(2+3'", "'-'", "'2^'",
                                "'sqrt(1,2)'", "'clear()'", "'sin'", "'f(1,)'", "'f(1'", "'1+*3'"}) {
            b.press("paste", text);
            QCOMPARE(b.error(), "Invalid expression");
            QCOMPARE(b.saveWithHistory(), initial);
        }
        b.press("paste", "'f(x,y)=x-y'");
        b.press("define");
        b.press("call", "f");
        QCOMPARE(b.error(), "Not enough arguments");
        b.press("paste", "'loop(x)=loop(x)'");
        b.press("define");
        b.press("paste", "'fail(x)=1/(x-x)'");
        b.press("define");
        b.press("paste", "'x+1'");
        b.press("sto", "symbol");
        for (const auto text : {"'f(1)'", "'loop(1)'", "'fail(3)'", "'missing(2)'", "'missing'",
                                "'symbol'", "'sqrt(-1)'", "'tan(90)'", "'1/0'", "'1e99999'"}) {
            b.press("paste", text);
            QVERIFY2(b.error().isEmpty(), text);
            const auto before = b.saveWithHistory();
            b.press("eval");
            QVERIFY2(!b.error().isEmpty(), text);
            QCOMPARE(b.saveWithHistory(), before);
            b.press("drop");
        }
        b.press("paste", "'" + QString("1+").repeated(5000) + "1'");
        QCOMPARE(b.error(), "Invalid expression");
        b.press("paste", "'" + QString(70, '-') + "1'");
        QCOMPARE(b.error(), "Invalid expression");
        b.press("paste", "1");
        b.press("sto", "x");
        for (int i = 0; i < 98; ++i) b.press("enter");
        b.press("paste", "'x+x'");
        b.press("eval");
        QCOMPARE(b.error(), "Stack full");
    }

    void casePrograms() {
        Backend b;
        b.press("program", "classify << case enter 0 < then drop -1 end enter 0 > then drop 1 end drop 0 end >>");
        b.press("program", "first << case -1/2 then 7 end 0 inv then 9 end 0 inv end 1 + >>");
        b.press("program", "none << case 0 then clear end end >>");
        b.press("program", "skip << if 0 then case 1 then 0 inv end end else 2 end >>");
        b.press("program", "nested << case 0 then if 1 then 9 else 8 end end 1 then case 0 then 4 end 5 end end end >>");
        b.press("program", "caught << iferr case 1 then 0 inv end end then drop 6 end >>");
        b.press("program", "looped << 1 2 for i case i 1 == then 1 end 2 end next >>");
        Backend copy;
        copy.restore(b.save());
        for (auto input : {"-3", "0", "4"}) {
            copy.press("paste", input);
            copy.press("call", "classify");
        }
        QCOMPARE(copy.rows(), QStringList({"-1", "0", "1"}));
        const auto before = copy.save();
        copy.press("call", "first");
        QCOMPARE(copy.rows().last(), "8");
        copy.press("undo");
        QCOMPARE(copy.save(), before);
        for (auto name : {"none", "skip", "nested", "caught", "looped"}) {
            copy.press("call", name);
            QVERIFY2(copy.error().isEmpty(), name);
        }
        QCOMPARE(copy.rows(), QStringList({"-1", "0", "1", "2", "5", "6", "1", "2"}));
        for (auto body : {"case end", "case 1 then 2 end", "case 1 then 2 else 3 end end",
                          "case 1 then then end end", "case 1 then 2 end else 3 end"}) {
            copy.press("program", QString("invalid << ") + body + " >>");
            QCOMPARE(copy.error(), "Invalid program");
        }
        for (auto body : {"clear case then 1 end end", "case 1_m then 2 end end",
                          "case 1 then 7 stoA 0 inv end end"}) {
            copy.press("program", QString("bad << ") + body + " >>");
            QVERIFY(copy.error().isEmpty());
            const auto saved = copy.saveWithHistory();
            copy.press("call", "bad");
            QVERIFY(!copy.error().isEmpty());
            QCOMPARE(copy.saveWithHistory(), saved);
        }
    }

    void programErrorHandlers() {
        Backend b;
        b.press("program", "recover << iferr 7 dup stoA 4 0 / 99 then drop + else 100 end >>");
        b.press("program", "nested << iferr iferr 0 inv then inv end then drop 8 end >>");
        b.press("program", "unwind << 1 2 for i iferr 3 4 for j if 1 then 0 inv end next then drop i end next >>");
        b.press("program", "pass << iferr if 1 then 5 end then 0 inv end >>");
        b.press("program", "skip << if 0 then iferr 0 inv then 1 else 2 end else 3 end >>");
        b.press("program", "bad << 99 0 / >>");
        b.press("program", "caller << iferr bad then 9 end >>");
        Backend copy;
        copy.restore(b.save());
        const auto before = copy.save();
        copy.press("call", "recover");
        QCOMPARE(copy.rows(), QStringList{"11"});
        QCOMPARE(copy.memory().first(), "7");
        copy.press("undo");
        QCOMPARE(copy.save(), before);
        for (auto name : {"nested", "unwind", "pass", "skip", "caller"}) {
            copy.press("call", name);
            QVERIFY2(copy.error().isEmpty(), name);
        }
        QCOMPARE(copy.rows(), QStringList({"8", "1", "2", "5", "3", "9"}));
        for (auto body : {"iferr end", "iferr else end", "iferr then then end", "iferr then"}) {
            copy.press("program", QString("invalid << ") + body + " >>");
            QCOMPARE(copy.error(), "Invalid program");
        }
        for (auto body : {"iferr 0 inv then inv end", "iferr 1 then 0 else 0 inv end",
                          "iferr while 1 repeat end then 1 end", "iferr runaway then 1 end"}) {
            copy.press("program", QString("runaway << ") + body + " >>");
            QVERIFY(copy.error().isEmpty());
            const auto saved = copy.saveWithHistory();
            copy.press("call", "runaway");
            QVERIFY(!copy.error().isEmpty());
            QCOMPARE(copy.saveWithHistory(), saved);
        }
    }

    void postTestLoops() {
        Backend b;
        b.press("program", "nested << do do 1 + until enter 2 mod end 1 + until enter 6 >= end >>");
        b.press("program", "skip << if 0 then do 0 inv until 0 end else 7 end >>");
        b.press("program", "once << do 8 until -1/2 end >>");
        b.press("paste", "0");
        Backend copy;
        copy.restore(b.save());
        const auto before = copy.save();
        copy.press("call", "nested");
        QCOMPARE(copy.rows(), QStringList{"6"});
        copy.press("undo");
        QCOMPARE(copy.save(), before);
        copy.press("call", "skip");
        copy.press("call", "once");
        QCOMPARE(copy.rows(), QStringList({"0", "7", "8"}));
    }

    void loopErrorsRollBack() {
        Backend b;
        b.press("paste", "42");
        const auto initial = b.saveWithHistory();
        for (const auto &body : {"for", "for pi next", "for if next", "for i end", "next", "step", "for step next",
                                 "start", "start step next", "start end", "start if next end",
                                 "do end", "until end", "do until 1", "do until until end",
                                 "do repeat end", "while until end", "while 1 end", "repeat end", "while 1 repeat", "for i if 1 then next end",
                                 "while 1 repeat else end", "while for i repeat next end"}) {
            b.press("program", QString("bad << ") + body + " >>");
            QCOMPARE(b.error(), QString("Invalid program"));
            QCOMPARE(b.saveWithHistory(), initial);
        }
        for (const auto &body : {"clear do until end", "do 7 stoA until 1_m end",
                                 "do until 0 end", "start next", "1 2_m start next",
                                 "clear 1 2 start step", "1 2 start 7 stoA 0 step", "1 2 start 1_m step",
                                 "1 20000 start next", "1 2 start 7 stoA 1 0 / next",
                                 "clear 1 2 for i step", "1 2 for i 1_m step",
                                 "1 2 for i 7 stoA 0 step", "1.1e-10000 0 for i -1e-10000 step", "9e10000 9.5e10000 for i 9e10000 step",
                                 "for i next", "1_m 2 for i next", "1 2 for i 1_m i sto next",
                                 "while 1 repeat 9 stoA drop rad end", "1 1000 for i i next",
                                 "1 5 for i 1 i 3 - / next", "1e100 1e101 for i next"}) {
            b.press("program", QString("bad << ") + body + " >>");
            QVERIFY(b.error().isEmpty());
            const auto before = b.saveWithHistory();
            b.press("call", "bad");
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.saveWithHistory(), before);
        }
        b.press("program", "large << " + QString(256, '9') + "/2 1e257 for i next >>");
        b.press("call", "large");
        QCOMPARE(b.error(), QString("Numeric overflow"));
        QCOMPARE(b.rows(), QStringList{"42"});
    }

    void objectIdentity() {
        Backend b;
        auto check = [&](QString y, QString x, QString expected) {
            b.press("clear");
            b.press("paste", y);
            QVERIFY(b.error().isEmpty());
            b.press("paste", x);
            QVERIFY(b.error().isEmpty());
            b.press("same");
            QCOMPARE(b.rows(), QStringList{expected});
        };
        check("1.00", "1", "1");
        check("1/2", "2/4", "1");
        check("1/2", "0.5", "0");
        check("1_m", "1_s", "0");
        check("1_m", "1_m", "1");
        check("1_°", "1_deg", "1");
        check("#Ah", "#10d", "1");
        check("#10d", "10", "0");
        b.press("clear");
        b.press("program", "one << 1 >>");
        b.press("program", "two << 2 >>");
        b.press("rcl", "one");
        const auto single = b.saveWithHistory();
        b.press("same");
        QCOMPARE(b.error(), "Need Y value");
        QCOMPARE(b.saveWithHistory(), single);
        b.press("rcl", "two");
        const auto before = b.save();
        b.press("same");
        QCOMPARE(b.rows(), QStringList{"0"});
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        Backend restored;
        restored.restore(b.save());
        restored.press("lastarg");
        QCOMPARE(restored.rows(), QStringList({"0", "<< 1 >>", "<< 2 >>"}));
        restored.press("drop");
        restored.press("same");
        QCOMPARE(restored.rows(), QStringList{"0"});
    }

    void conditionalPrograms() {
        Backend b;
        b.press("program", "classify << -> n << if n 0 < then -1 else if n then 1 else 0 end end >> >>");
        QVERIFY(b.error().isEmpty());
        b.press("program", "positive << if enter 0 < then neg end >>");
        b.press("program", "safe << if enter then inv else drop 0 end >>");
        b.press("program", "skip << if 0 then if 1 then 1 0 / else clear end else 3 -> n << n >> end 4 + >>");
        Backend restored;
        restored.restore(b.saveWithHistory());
        for (const auto &input : {"-3", "0", "5"}) {
            restored.press("paste", input);
            const auto before = restored.save();
            restored.press("call", "classify");
            QCOMPARE(restored.rows().last(), QString(input == QString("-3") ? "-1" : input == QString("0") ? "0" : "1"));
            if (before != restored.save()) restored.press("undo");
            QCOMPARE(restored.save(), before);
            restored.press("call", "positive");
            QCOMPARE(restored.rows().last(), QString(input).remove('-'));
            restored.press("drop");
        }
        restored.press("call", "skip");
        QCOMPARE(restored.rows(), QStringList{"7"});
        restored.press("paste", "0");
        restored.press("call", "safe");
        QVERIFY(restored.error().isEmpty());
        QCOMPARE(restored.rows(), QStringList({"7", "0"}));
        restored.press("paste", "-4");
        restored.press("call", "safe");
        QCOMPARE(restored.rows().last(), QString("-0.25"));
    }

    void invalidConditionalPrograms() {
        Backend b;
        b.press("program", "test << if then 5 stoA 0 inv end >>");
        const auto before = b.saveWithHistory();
        for (const auto &body : {"if 1 end", "if 1 then 2", "then 2 end", "else 2 end",
                                 "if 1 then else else end", "if 1 then then end", "end",
                                 "if 1 then -> a << end >>", "-> a << if a then >> end",
                                 "-> if << 1 >>"}) {
            b.press("program", QString("test << ") + body + " >>");
            QCOMPARE(b.error(), QString("Invalid program"));
            QCOMPARE(b.saveWithHistory(), before);
        }
        b.press("program", "test << " + QString("if 1 then ").repeated(33) + "2" + QString(" end").repeated(33) + " >>");
        QCOMPARE(b.error(), QString("Invalid program"));
        b.press("call", "test");
        QCOMPARE(b.error(), QString("Need X value"));
        QCOMPARE(b.saveWithHistory(), before);
        b.press("paste", "1_m");
        b.press("call", "test");
        QCOMPARE(b.error(), QString("Invalid number"));
        b.press("paste", "1");
        const auto live = b.saveWithHistory();
        b.press("call", "test");
        QCOMPARE(b.error(), QString("Division by zero"));
        QCOMPARE(b.saveWithHistory(), live);
    }

    void nativeProgramDelimiters() {
        Backend b;
        b.press("program", "diff « → a b « a b - » »");
        QVERIFY(b.error().isEmpty());
        QCOMPARE(b.program("diff"), QString("<< -> a b << a b - >> >>"));
        const auto saved = b.saveWithHistory();
        b.press("program", "diff << -> a b << a b - >> >>");
        QCOMPARE(b.saveWithHistory(), saved);
        Backend restored;
        restored.restore(saved);
        restored.press("paste", "10");
        restored.press("paste", "4");
        restored.press("call", "diff");
        QCOMPARE(restored.rows(), QStringList{"6"});
        restored.press("program", "diff « -> a << a »");
        QCOMPARE(restored.error(), QString("Invalid program"));
        QCOMPARE(restored.program("diff"), b.program("diff"));
    }

    void localProgramParameters() {
        Backend b;
        b.press("paste", "99");
        b.press("sto", "a");
        b.press("program", "diff << -> a b << a b - >> >>");
        b.press("program", "adjust << -> a << a 1 + 'a' sto a rcl >> >>");
        b.press("program", "nested << -> a << 5 -> a << a >> a diff >> >>");
        b.press("program", "identity << -> value << value >> >>");
        b.press("paste", "12");
        b.press("paste", "4");
        Backend restored;
        restored.restore(b.saveWithHistory());
        const auto before = restored.save();
        restored.press("call", "diff");
        QCOMPARE(restored.rows(), QStringList{"8"});
        restored.press("undo");
        QCOMPARE(restored.save(), before);
        restored.press("redo");
        restored.press("call", "adjust");
        QCOMPARE(restored.rows(), QStringList{"9"});
        restored.press("call", "nested");
        QCOMPARE(restored.rows(), QStringList{"-4"});
        QCOMPARE(restored.variables(), b.variables());
        for (const auto &value : {"#FFh", "1/3_m", "1.23456789012345678901234567890123456789"}) {
            restored.press("paste", value);
            const auto exact = restored.press("copy").copyText;
            restored.press("call", "identity");
            QVERIFY(restored.error().isEmpty());
            QCOMPARE(restored.press("copy").copyText, exact);
            restored.press("drop");
        }
    }

    void invalidProgramBindings() {
        Backend b;
        b.press("program", "test << -> a b << a b / >> >>");
        b.press("program", "erase << -> a << a purg >> >>");
        b.press("program", "empty << -> a << a sto >> >>");
        b.press("program", "duplicate << -> a << a a >> >>");
        b.press("paste", "7");
        const auto before = b.saveWithHistory();
        for (const auto &body : {"<< -> << 1 >> >>", "<< -> a a << a >> >>", "<< -> pi << pi >> >>",
                                 "<< -> A << A >> >>", "<< -> a << >> >>", "<< -> a << a >>",
                                 "<< -> a >>", "<< 1 >> >>", "<< -> 4 << 4 >> >>"}) {
            b.press("program", QString("test ") + body);
            QCOMPARE(b.error(), QString("Invalid program"));
            QCOMPARE(b.saveWithHistory(), before);
        }
        for (const auto &name : {"test", "erase", "empty"}) {
            b.press("call", name);
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.saveWithHistory(), before);
        }
        b.press("paste", "0");
        const auto zero = b.saveWithHistory();
        b.press("call", "test");
        QCOMPARE(b.error(), QString("Division by zero"));
        QCOMPARE(b.saveWithHistory(), zero);
        for (int i = 2; i < 100; ++i) b.press("enter");
        const auto full = b.saveWithHistory();
        b.press("call", "duplicate");
        QCOMPARE(b.error(), QString("Stack full"));
        QCOMPARE(b.saveWithHistory(), full);
    }

    void failedProgramsAreAtomic() {
        Backend b;
        b.press("paste", "9");
        b.press("program", "bad << dup stoA 1 sig+ rad 5 temp sto 0 / >>");
        b.press("program", "outer << 2 * bad >>");
        b.press("program", "loopA << loopB >>");
        b.press("program", "loopB << loopA >>");
        b.press("program", "many << " + QString("enter drop ").repeated(2500) + ">>");
        b.press("program", "budget << many many >>");
        b.press("paste", "5");
        b.press("undo");
        const auto before = b.saveWithHistory();
        for (const auto &name : {"outer", "loopA", "budget", "missing"}) {
            b.press("call", name);
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.saveWithHistory(), before);
        }
        for (const auto &definition : {"pi << 2 >>", "a << >>", "a << undo >>", "a << /run >>", "a << << >> >>"}) {
            b.press("program", definition);
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.saveWithHistory(), before);
        }
        b.press("redo");
        QCOMPARE(b.rows().last(), QString("5"));
        b.press("rcl", "bad");
        const auto withProgram = b.saveWithHistory();
        for (const auto &op : {"sig+", "stws", "+", "sqrt"}) {
            b.press(op);
            QCOMPARE(b.error(), QString("Invalid number"));
            QCOMPARE(b.saveWithHistory(), withProgram);
        }
    }

    void namedVariables() {
        Backend b;
        b.press("sto", "radius");
        QCOMPARE(b.error(), QString("Need X value"));
        b.press("paste", "1.234567890123456789");
        b.press("enter");
        b.press("stoA");
        b.press("sto", "radius");
        QVERIFY(b.rows().isEmpty());
        QCOMPARE(b.variables().value("radius").toString(), QString("1.23456789"));
        b.press("paste", "#255d");
        b.press("sto", "mask");
        Backend restored;
        restored.restore(b.save());
        QCOMPARE(restored.variables(true), b.variables(true));
        restored.press("hex");
        restored.press("rcl", "mask");
        QCOMPARE(restored.press("copy").copyText, QString("#FFh"));
        restored.press("rcl", "radius");
        QCOMPARE(restored.press("copy").copyText, QString("1.234567890123456789"));
        restored.press("sto", "mask");
        restored.press("undo");
        QCOMPARE(restored.variables().value("mask").toString(), QString("#FFh"));
        b.press("purg", "mask");
        QVERIFY(!b.variables().contains("mask"));
        b.press("undo");
        QVERIFY(b.variables().contains("mask"));
        b.press("redo");
        QVERIFY(!b.variables().contains("mask"));
        b.press("7");
        const auto before = b.save();
        b.press("rcl", "missing");
        QCOMPARE(b.error(), QString("Unknown variable"));
        QCOMPARE(b.save(), before);
        b.press("sto", "A");
        QCOMPARE(b.error(), QString("Invalid variable name"));
        QCOMPARE(b.save(), before);
        b.press("undo");
        QVERIFY(b.rows().isEmpty());
        b.press("A");
        QCOMPARE(b.press("copy").copyText, QString("1.234567890123456789"));
        for (int i = 1; i < 100; ++i) b.press("enter");
        const auto full = b.save();
        b.press("rcl", "radius");
        QCOMPARE(b.error(), QString("Stack full"));
        QCOMPARE(b.save(), full);
    }

    void namedConstants() {
        Backend b;
        b.press("tau");
        QCOMPARE(b.press("copy").copyText, QString("6.283185307179586476925286766559005768394338798750211641949889185"));
        b.press("rad");
        b.press("sin");
        QCOMPARE(b.press("copy").copyText, QString("0"));
        b.press("phi");
        QCOMPARE(b.press("copy").copyText, QString("1.618033988749894848204586834365638117720309179805762862135448623"));
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"0"});
    }

    void decimalMidpointsRoundToEven() {
        // Differential seed 4829107, case 15186. The stored quotient plus
        // the last operand ends in ...415, exactly halfway at 64 digits.
        Backend b;
        b.press("paste", "0.00057552834894403780");
        b.press("paste", "0.00882631488004017365");
        b.press("/");
        b.press("paste", "0.0696161789156812705");
        b.press("+");
        QCOMPARE(b.press("copy").copyText,
                 "0.1348221404937728781406338564806230717288433309252661234218933942");

        const auto zeros = QString(62, '0');
        auto check = [&](QString y, QString x, QString op, QString expected) {
            Backend calc;
            calc.press("paste", y);
            calc.press("paste", x);
            calc.press(op);
            QCOMPARE(calc.press("copy").copyText, expected);
        };
        check("1", "5e-64", "+", "1");
        check("-1", "5e-64", "-", "-1");
        check("1." + zeros + "1", "1.5", "*", "1.5" + QString(61, '0') + "2");
        check("2." + zeros + "1", "2", "/", "1");
        check("1", "4.99e-64", "+", "1");
        check("1", "5.01e-64", "+", "1." + zeros + "1");
    }

    void calculations_data() {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("answer");
        const auto row = [](const char *keys, const char *answer) {
            QTest::newRow(keys) << QString(keys) << QString(answer);
        };
        row("0.1 0.2 + 0.3 -", "0");
        row("9007199254740993 9007199254740992 -", "1");
        row("1e50 1 + 1e50 -", "1");
        row("123456789 987654321 *", "121932631112635269");
        row("1 7 /", "0.14285714285714285714");
        row("2 neg 3 ^", "-8");
        row("2 3 neg ^", "0.125");
        row("2 0.5 ^", "1.4142135623730950488");
        row("2 sqrt", "1.4142135623730950488");
        row("3 neg square", "9");
        row("8 inv", "0.125");
        row("2 ln", "0.69314718055994530942");
        row("2 log", "0.30102999566398119521");
        row("1 exp", "2.7182818284590452354");
        row("3 neg ten", "0.001");
        row("0 fact", "1");
        row("20 fact", "2432902008176640000");
        row("50 fact 49 fact /", "50");
        row("3 neg", "-3");
        row("3 sign", "1");
        row("0 sign", "0");
        row("3 neg sign", "-1");
        row("pi", "3.1415926535897932385");
        row("180 sin", "0");
        row("1e1000 cos", "0.17364817766693034885");
        row("90 cos", "0");
        row("45 tan", "1");
        row("89.999999999999999999 tan", "57295779513082320877");
        row("30 neg sin", "-0.5");
        row("0.5 asin", "30");
        row("0.5 acos", "60");
        row("1 atan", "45");
        row("angle 1 sin", "0.84147098480789650665");
        row("angle 1 cos", "0.5403023058681397174");
        row("angle 1 tan", "1.5574077246549022305");
        row("angle 1 asin", "1.5707963267948966192");
        row("angle 0 acos", "1.5707963267948966192");
        row("angle 1 atan", "0.78539816339744830962");
        row("angle pi sin", "0");
        row("angle pi 2 * sin", "0");
        row("angle pi 3 * cos", "-1");
        row("angle 1e10 sin", "-0.48750602508751069153");
        row("angle 1e50 1e50 / tan", "1.5574077246549022305");
        row("angle pi 2 / cos", "0");
        row("angle pi neg sin", "0");
        row("125 12.5 %", "15.625");
        row("1e10000 1e10000 /", "1");
        row("1e1000 2 /", "5e999");
        row("0.00001", "1e-5");
        row("1.25 2 +", "3.25");
        row("1e3 2 *", "2000");
        row("27 3 root", "3");
        row("8 neg 3 root", "-2");
        row("4 2 neg root", "0.5");
        row("9 0.5 root", "81");
        row("1 sinh", "1.1752011936438014569");
        row("1 cosh", "1.5430806348152437785");
        row("1 tanh", "0.76159415595576488812");
        row("1 asinh", "0.88137358701954302523");
        row("2 acosh", "1.3169578969248167086");
        row("0.5 atanh", "0.5493061443340548457");
        row("1 space space", "1");
        row("8 2 logx", "3");
        row("100 10 logx", "2");
        row("1 2 logx", "0");
        row("17 5 mod", "2");
        row("17 neg 5 mod", "3");
        row("0.3 0.1 mod", "0");
        row("0.31 0.1 mod", "0.01");
    }

    void calculations() {
        QFETCH(QString, keys);
        QFETCH(QString, answer);
        Backend b;
        b.configure("significant", 20);
        for (const auto &token : keys.split(' ')) {
            if (token.front().isDigit()) {
                for (auto c : token) b.press(c);
                b.press("enter");
            } else b.press(token);
            QVERIFY2(b.error().isEmpty(), qPrintable(token + " " + b.error()));
        }
        QCOMPARE(b.rows().last(), answer);
        QCOMPARE(b.rows().size(), keys.endsWith("%") ? 2 : 1);
    }

    void calculationErrors_data() {
        QTest::addColumn<QString>("sequence");
        QTest::addColumn<QString>("expected");
        auto check = [](const char *keys, const char *error) {
            QTest::newRow(keys) << QString(keys) << QString::fromUtf8(error);
        };
        check("1 enter 0 /", "Division by zero");
        check("0 inv", "Division by zero");
        check("1 enter 0 mod", "Division by zero");
        check("0 enter 1 neg ^", "Division by zero");
        check("0 ln", "Log requires a positive value");
        check("1 neg log", "Log requires a positive value");
        check("0 enter 2 logx", "Log requires a positive value");
        check("8 enter 1 logx", "Log base must be > 0 and ≠ 1");
        check("8 enter 2 neg logx", "Log base must be > 0 and ≠ 1");
        check("4 neg sqrt", "Square root of negative number");
        check("4 enter 0 root", "Root degree cannot be zero");
        check("4 neg enter 2 root", "No real root");
        check("2 neg fact", "Factorial needs an integer ≥ 0");
        check("1 . 5 fact", "Factorial needs an integer ≥ 0");
        check("4 0 0 1 fact", "Numeric overflow");
        check("9 0 tan", "Tangent undefined at this angle");
        check("angle pi 2 / tan", "Tangent undefined at this angle");
        check("2 asin", "ASIN and ACOS require |x| ≤ 1");
        check("2 neg acos", "ASIN and ACOS require |x| ≤ 1");
        check("0 acosh", "ACOSH requires x ≥ 1");
        check("1 neg atanh", "ATANH requires |x| < 1");
        check("1 neg enter . 5 ^", "Undefined result");
        check("1 e 9 exp", "Numeric overflow");
        check("1 e 9 enter neg exp", "Numeric underflow");
        check("1 e 1 0 0 0 0 square", "Numeric overflow");
        check("1 e neg 1 0 0 0 0 square", "Numeric underflow");
        check("1 e 1 0 0 0 1 enter", "Numeric overflow");
        check("1 e neg 1 0 0 0 1 space", "Numeric underflow");
        check("1 e enter", "Invalid number");
    }

    void calculationErrors() {
        QFETCH(QString, sequence);
        QFETCH(QString, expected);
        Backend b;
        for (auto key : {"7", "stoA", "clear"}) b.press(key);
        auto keys = sequence.split(' ');
        const auto op = keys.takeLast();
        for (const auto &key : keys) {
            b.press(key);
            QVERIFY2(b.error().isEmpty(), qPrintable(key));
        }
        const auto before = b.save();
        b.press(op);
        QCOMPARE(b.error(), expected);
        QCOMPARE(b.save(), before);
        b.press("undo");
        QVERIFY(b.error().isEmpty());
        QVERIFY(b.save() != before);
        b.press("redo");
        QCOMPARE(b.save(), before);
    }

    void recoverFromDivisionByZero() {
        Backend b;
        for (auto key : {"8", "enter", "0", "2", "undo", "/"}) b.press(key);
        QCOMPARE(b.error(), QString("Division by zero"));
        QVERIFY(b.canRedo());
        b.press("redo");
        QVERIFY(b.error().isEmpty());
        b.press("/");
        QCOMPARE(b.rows(), QStringList{"4"});
    }

    void missingOperands() {
        for (auto key : {"sqrt", "sin", "stoA"}) {
            Backend b;
            b.press(key);
            QCOMPARE(b.error(), "Need X value");
            QVERIFY(!b.canUndo());
        }
        for (auto key : {"+", "-", "*", "/", "^", "%", "root", "mod", "logx", "swap", "over", "roll", "pick"}) {
            Backend b;
            b.press(key);
            QCOMPARE(b.error(), "Need X and Y values");
            b.press("2");
            const auto entry = b.save();
            b.press(key);
            QCOMPARE(b.error(), "Need Y value");
            QCOMPARE(b.save(), entry);
            b.press("enter");
            b.press(key);
            QCOMPARE(b.error(), "Need Y value");
            b.press((QString(key) == "roll" || QString(key) == "pick") ? "1" : "3");
            b.press(key);
            QVERIFY2(b.error().isEmpty(), key);
        }
    }

    void registerStoresConsumeX() {
        // HP 48G/GX Pocket Guide, p. 8, STO. A–F are OmaRPN shortcuts.
        for (auto letter : QString("ABCDEF")) {
            Backend b;
            b.press("paste", "8");
            b.press("paste", "1/3_m");
            const auto before = b.save();
            b.press("sto" + QString(letter));
            QCOMPARE(b.rows(), QStringList{"8"});
            b.press("undo");
            QCOMPARE(b.save(), before);
            b.press("redo");
            b.press(QString(letter));
            QCOMPARE(b.press("copy").copyText, QString("1/3_m"));
        }
    }

    void inspectStackAndRegisters() {
        Backend b;
        b.press("paste", "1.234567890123456_m");
        b.press("enter");
        b.press("stoA");
        b.press("paste", "1/3");
        b.press("stoF");
        b.press("undo");
        const auto saved = b.save();
        QCOMPARE(b.rows(true), QStringList({"1.234567890123456_m", "1/3"}));
        QCOMPARE(b.memory(true).first(), QString("1.234567890123456_m"));
        QCOMPARE(b.memory().first(), QString("1.23456789_m"));
        QCOMPARE(b.save(), saved);
        QVERIFY(b.canRedo());
        b.press("redo");
        QCOMPARE(b.memory(true).last(), QString("1/3"));
    }

    void resultHistoryPreservesValues() {
        Backend b;
        b.recordResult("empty");
        b.press("pi");
        const auto pi = b.press("copy").copyText;
        b.recordResult("pi");
        b.press("paste", "1/3_m");
        b.recordResult("1/3_m");
        b.press("paste", "#FFh");
        b.recordResult("#FFh");
        b.press("clear");
        Backend restored;
        const auto saved = b.saveWithHistory();
        restored.restore(saved);
        QCOMPARE(restored.saveWithHistory(), saved);
        QCOMPARE(restored.results(true).first().value, pi);
        restored.press("result", "1");
        QCOMPARE(restored.press("copy").copyText, pi);
        restored.press("undo");
        QVERIFY(restored.rows().isEmpty());
        restored.press("result", "2");
        QCOMPARE(restored.press("copy").copyText, QString("1/3_m"));
        restored.press("paste", "3");
        restored.press("result");
        restored.press("hex");
        QCOMPARE(restored.rows().last(), QString("#FFh"));
        QCOMPARE(restored.results().size(), 3);
        const auto before = restored.saveWithHistory();
        restored.restore(legacyPayload(saved).chopped(1));
        QCOMPARE(restored.saveWithHistory(), before);
        restored.restore(b.save());
        QVERIFY(restored.results().isEmpty());
    }

    void resultNotationRoundTrip() {
        Backend b;
        b.press("paste", "5");
        b.recordResult("legacy");
        Backend loaded;
        QVERIFY(loaded.restore(b.saveWithHistory()));
        QVERIFY(!loaded.results().first().mode);
        loaded.recordResult("25 sqrt", EntryMode::Rpn);
        loaded.recordResult("remove", EntryMode::Algebraic);
        loaded.recordResult("sqrt(25)", EntryMode::Algebraic);
        loaded.recordResult("Sqrt[25]", EntryMode::Functional);
        QVERIFY(loaded.deleteResult(3));
        const auto saved = loaded.saveWithHistory();
        QVERIFY(b.restore(saved));
        const auto rows = b.results(true);
        QCOMPARE(rows.size(), 4);
        QVERIFY(!rows[0].mode);
        QVERIFY(rows[1].mode == EntryMode::Rpn);
        QCOMPARE(rows[2].number, 4u);
        QVERIFY(rows[2].mode == EntryMode::Algebraic);
        QVERIFY(rows[3].mode == EntryMode::Functional);
        auto invalid = legacyPayload(saved);
        invalid.back() = char(4);
        QVERIFY(!b.restore(invalid));
        QCOMPARE(b.saveWithHistory(), saved);
    }

    void deleteSavedResult() {
        Backend b;
        b.press("paste", "1/3_m");
        for (int i = 0; i < 4; ++i) b.recordResult("fraction");
        const auto state = b.save();
        QVERIFY(b.deleteResult(2));
        QVERIFY(!b.deleteResult(2));
        QVERIFY(b.deleteResult(4));
        QCOMPARE(b.save(), state);
        Backend restored;
        QVERIFY(restored.restore(b.saveWithHistory()));
        QVERIFY(restored.inspectResult(2).isEmpty());
        restored.press("result", "2");
        QCOMPARE(restored.error(), QString("Result not found"));
        restored.press("result", "3");
        QCOMPARE(restored.rows().size(), 2);
        restored.recordResult("again");
        QCOMPARE(restored.results().last().number, 5u);
        for (int i : {1, 3, 5}) QVERIFY(restored.deleteResult(i));
        QVERIFY(!restored.hasResults());
    }

    void resultHistoryLimit() {
        Backend b;
        for (int i = 1; i <= 101; ++i) {
            b.press("clear");
            b.press("paste", QString::number(i));
            b.recordResult(QString::number(i));
        }
        Backend restored;
        restored.restore(b.saveWithHistory());
        const auto rows = restored.results();
        QCOMPARE(rows.size(), 100);
        QCOMPARE(rows.first().number, 2);
        QCOMPARE(rows.last().number, 101);
        const auto before = restored.saveWithHistory();
        restored.press("result", "1");
        QCOMPARE(restored.error(), QString("Result not found"));
        QCOMPARE(restored.saveWithHistory(), before);
        restored.press("result", "2");
        QCOMPARE(restored.rows().last(), QString("2"));
        for (int i = 2; i < 100; ++i) restored.press("enter");
        restored.press("result", "101");
        QCOMPARE(restored.error(), QString("Stack full"));
        restored.press("clear");
        restored.press("result");
        QCOMPARE(restored.error(), QString("Need X value"));
    }

    void configurableSessionLimits() {
        Backend b;
        Backend::SessionDefaults defaults;
        defaults.undoLimit = 150;
        defaults.resultLimit = 150;
        b.startSession(defaults);
        QVERIFY(!b.canUndo());
        for (int i = 1; i <= 151; ++i) {
            b.press("clear");
            b.press("paste", QString::number(i));
            b.recordResult(QString::number(i));
        }
        const auto saved = b.saveWithHistory();
        b.restore(saved);
        QCOMPARE(b.results().size(), 150);
        QCOMPARE(b.results().first().number, 2);
        for (int i = 0; i < 150; ++i) b.press("undo");
        QVERIFY(!b.canUndo());
        const auto undone = b.saveWithHistory();
        defaults.undoLimit = 2;
        defaults.resultLimit = 2;
        b.startSession(defaults);
        b.restore(saved);
        QCOMPARE(b.rows(), QStringList{"151"});
        QCOMPARE(b.results().first().number, 150);
        b.press("undo");
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"150"});
        QVERIFY(!b.canUndo());
        b.restore(undone);
        b.press("redo");
        b.press("redo");
        QCOMPARE(b.rows(), QStringList{"77"});
        QVERIFY(!b.canRedo());
    }

    void persistentUndoRedo() {
        Backend b;
        b.press("paste", "1/3_m");
        b.press("enter");
        b.press("stoA");
        b.press("sto", "length");
        b.press("paste", "12");
        b.press("sig+");
        b.press("rad");
        const auto before = b.save();
        b.press("rcl", "length");
        const auto middle = b.save();
        b.press("eval");
        b.press("hex");
        const auto after = b.save();
        b.press("undo");
        b.press("undo");
        const auto session = b.saveWithHistory();
        Backend reopened;
        reopened.restore(session);
        QCOMPARE(reopened.save(), middle);
        QCOMPARE(reopened.saveWithHistory(), session);
        reopened.press("undo");
        QCOMPARE(reopened.save(), before);
        for (int i = 0; i < 3; ++i) reopened.press("redo");
        QCOMPARE(reopened.save(), after);
        QVERIFY(!reopened.canRedo());

        const auto intact = reopened.saveWithHistory();
        for (const auto &bad : {session.chopped(1), session + "x", session.left(8)}) {
            reopened.restore(bad);
            QCOMPARE(reopened.saveWithHistory(), intact);
        }
        reopened.restore(session);
        reopened.press("sqrt");
        QVERIFY(!reopened.error().isEmpty());
        QVERIFY(reopened.canRedo());
        reopened.press("drop");
        QVERIFY(!reopened.canRedo());
        reopened.restore(middle);
        QVERIFY(!reopened.canUndo());
        QVERIFY(!reopened.canRedo());
    }

    void persistentUndoLimitAndGroups() {
        Backend b;
        b.press("paste", "7");
        for (int i = 0; i < 100; ++i) b.press("angle");
        Backend restored;
        restored.restore(b.saveWithHistory());
        for (int i = 0; i < 100; ++i) {
            QVERIFY(restored.canUndo());
            restored.press("undo");
        }
        QVERIFY(!restored.canUndo());
        QCOMPARE(restored.rows(), QStringList{"7"});
        b.restore(restored.saveWithHistory());
        for (int i = 0; i < 100; ++i) {
            QVERIFY(b.canRedo());
            b.press("redo");
        }
        QVERIFY(!b.canRedo());
        b.press("1");
        restored.restore(b.saveWithHistory());
        restored.press("2");
        restored.press("enter");
        restored.press("undoEntry");
        QCOMPARE(restored.rows(), QStringList{"7"});
        b.restore(restored.saveWithHistory());
        b.press("redoEntry");
        QCOMPARE(b.rows(), QStringList({"7", "12"}));
    }

    void lastArgRecallsStoredOperands() {
        Backend b;
        b.press("lastarg");
        QVERIFY(!b.error().isEmpty());
        b.press("paste", "10");
        b.press("paste", "4");
        b.press("/");
        b.press("square");
        Backend restored;
        restored.restore(b.saveWithHistory());
        restored.press("lastarg");
        QCOMPARE(restored.rows(), QStringList({"6.25", "2.5"}));
        restored.press("undo");
        restored.press("undo");
        restored.press("lastarg");
        QCOMPARE(restored.rows(), QStringList({"2.5", "10", "4"}));
        restored.press("undo");
        QCOMPARE(restored.rows(), QStringList{"2.5"});
        restored.press("redo");
        restored.press("swap");
        restored.press("lastx");
        restored.press("lastarg");
        QCOMPARE(restored.rows(), QStringList({"2.5", "4", "10", "4", "10", "4"}));

        b.press("clear");
        b.press("paste", "1/3_m");
        b.press("paste", "1_cm");
        b.press("convert");
        QVERIFY(b.error().isEmpty());
        restored.restore(b.save());
        restored.press("clear");
        restored.press("paste", "0");
        restored.press("inv");
        QVERIFY(!restored.error().isEmpty());
        restored.press("lastarg");
        QCOMPARE(restored.rows(), QStringList({"0", "1/3_m", "1_cm"}));
        for (int i = 3; i < 99; ++i) restored.press("enter");
        const auto before = restored.saveWithHistory();
        restored.press("lastarg");
        QCOMPARE(restored.error(), QString("Stack full"));
        QCOMPARE(restored.saveWithHistory(), before);
        restored.press("drop");
        restored.press("lastarg");
        QCOMPARE(restored.rows().size(), 100);
    }

    void lastXRecallsOriginalOperand() {
        Backend b;
        b.press("1");
        const auto initial = b.save();
        b.press("lastx");
        QCOMPARE(b.error(), QString("No previous X value"));
        QCOMPARE(b.save(), initial);
        b.press("0");
        b.press("space");
        b.press("4");
        b.press("/");
        const auto quotient = b.save();
        b.press("square");
        const auto squared = b.save();
        b.press("undo");
        QCOMPARE(b.save(), quotient);
        b.press("redo");
        QCOMPARE(b.save(), squared);
        b.press("lastx");
        QCOMPARE(b.rows(), QStringList({"6.25", "2.5"}));

        Backend restored;
        restored.restore(quotient);
        restored.press("0");
        const auto before = restored.save();
        restored.press("/");
        QVERIFY(!restored.error().isEmpty());
        QCOMPARE(restored.save(), before);
        restored.press("undo");
        restored.press("lastx");
        QCOMPARE(restored.rows(), QStringList({"2.5", "4"}));
        for (auto key : {"swap", "stoA", "rad", "clear", "lastx", "lastx"}) restored.press(key);
        QCOMPARE(restored.rows(), QStringList({"4", "4"}));
        restored.restore(initial);
        restored.press("lastx");
        QVERIFY(!restored.error().isEmpty());
    }

    void lastXPreservesValueTypes() {
        Backend b;
        b.press("paste", "1/3_m");
        b.press("eval");
        Backend restored;
        restored.restore(b.save());
        restored.press("lastx");
        QCOMPARE(restored.press("copy").copyText, QString("1/3_m"));
        b.press("paste", "#FFh");
        b.press("b2r");
        b.press("lastx");
        QCOMPARE(b.rows().last(), QString("#255d"));
        b.press("clear");
        b.press("pi");
        const auto pi = b.press("copy").copyText;
        b.press("square");
        for (int i = 1; i < 100; ++i) b.press("enter");
        const auto full = b.save();
        b.press("lastx");
        QCOMPARE(b.error(), QString("Stack full"));
        QCOMPARE(b.save(), full);
        b.press("drop");
        b.press("lastx");
        QCOMPARE(b.press("copy").copyText, pi);
    }

    void indexedStackTransactions() {
        using Action = Backend::StackAction;
        Backend b;
        b.press("paste", "7");
        b.press("square");
        b.press("paste", "1/3_m");
        b.press("paste", "#FFh");
        const auto before = b.save();
        const auto count = b.undoDepth();
        QVERIFY(!b.changeLevel(Action::Delete, 0));
        QVERIFY(!b.changeLevel(Action::Roll, 4));
        QCOMPARE(b.save(), before);
        QCOMPARE(b.undoDepth(), count);
        QVERIFY(b.changeLevel(Action::Pick, 2));
        QCOMPARE(b.rows(true).last(), QString("1/3_m"));
        QCOMPARE(b.undoDepth(), count + 1);
        b.press("undo");
        QCOMPARE(b.save(), before);
        QVERIFY(b.changeLevel(Action::Delete, 2));
        QCOMPARE(b.rows(true), QStringList({"49", "#255d"}));
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        b.press("lastx");
        QCOMPARE(b.rows().last(), QString("7"));
        for (int i = b.rows().size(); i < 100; ++i) b.press("paste", "9");
        const auto full = b.saveWithHistory();
        QVERIFY(!b.changeLevel(Action::Pick, 100));
        QCOMPARE(b.error(), QString("Stack full"));
        QCOMPARE(b.saveWithHistory(), full);
        QVERIFY(b.changeLevel(Action::Roll, 99));
        QCOMPARE(b.rows(true).last(), QString("#255d"));
        b.press("undo");
        QCOMPARE(b.rows().first(), QString("49"));
        QCOMPARE(b.rows().at(1), QString("#255d"));
        QVERIFY(b.changeLevel(Action::Delete, 100));
        QCOMPARE(b.rows().size(), 99);
        QCOMPARE(b.rows().first(), QString("#255d"));
    }

    void pickCopiesStoredValue() {
        Backend b;
        b.press("paste", "1/3_m");
        b.press("enter");
        b.press("stoA");
        b.press("paste", "20");
        b.press("2");
        const auto before = b.save();
        b.press("pick");
        QCOMPARE(b.rows(), QStringList({"1/3_m", "20", "1/3_m"}));
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("redo");
        QCOMPARE(b.press("copy").copyText, QString("1/3_m"));
        for (const auto *bad : {"0", "-1", "1.5", "4", "2_m"}) {
            b.press("paste", bad);
            const auto saved = b.save();
            b.press("pick");
            QVERIFY(!b.error().isEmpty());
            QCOMPARE(b.save(), saved);
            b.press("undo");
            QCOMPARE(b.rows().size(), 3);
        }
        b.press("clear");
        b.press("pi");
        const auto pi = b.press("copy").copyText;
        for (int i = 2; i <= 99; ++i) b.press("paste", QString::number(i));
        b.press("paste", "99");
        b.press("pick");
        QCOMPARE(b.rows().size(), 100);
        QCOMPARE(b.press("copy").copyText, pi);
    }

    void rejectedOperationsLeaveStateIntact() {
        for (QString sequence : {"1 e space", "1 enter 2 roll", "1 enter 2 pick", "roll", "1 roll", "sqrt",
                                 "over", "stoA", "1 +", "1 swap", "1 over", "1 e neg enter"}) {
            Backend b;
            auto keys = sequence.split(' ');
            const auto op = keys.takeLast();
            for (const auto &key : keys) b.press(key);
            const auto before = b.save();
            b.press(op);
            QVERIFY2(!b.error().isEmpty(), qPrintable(sequence));
            QCOMPARE(b.save(), before);
        }
    }

    void precisionSurvivesClipboardAndSession() {
        Backend b;
        QVERIFY(b.press("copy").copyText.isEmpty());
        b.press("pi");
        const auto copied = b.press("copy").copyText;
        QCOMPARE(copied,
                 QString("3.141592653589793238462643383279502884197169399375105820974944592"));
        b.press("paste", copied);
        b.press("-");
        QCOMPARE(b.rows(), QStringList{"0"});
        b.press("clear");
        b.press("2");
        b.press("sqrt");
        for (auto letter : QString("ABCDEF")) {
            b.press("enter");
            b.press("sto" + QString(letter));
        }
        Backend copy;
        copy.restore(b.save());
        for (auto letter : QString("ABCDEF")) {
            copy.press(letter);
            QCOMPARE(copy.press("copy").copyText,
                     QString("1.414213562373095048801688724209698078569671875376948073176679738"));
            copy.press("drop");
        }
        copy.press("square");
        QCOMPARE(copy.rows(), QStringList{"2"});
        for (auto bad : {"NaN","inf","0x1","1e","1e10001","1e-10001","1 2","1,200","1+2",""}) {
            copy.press("paste", bad);
            QVERIFY(!copy.error().isEmpty());
            QCOMPARE(copy.rows(), QStringList{"2"});
        }
        copy.press("paste", " -.125E+2 ");
        QCOMPARE(copy.rows().last(), QString("-12.5"));
    }

    void desktopCalculationResults() {
        Backend b;
        CalculatorView view(b);
        for (auto key : {"3", "enter", "4", "+", "5", "*", "left", "sqrt"}) view.press(key);
        const auto rows = b.results();
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows.at(0).expression, QString("3 4 +"));
        QCOMPARE(rows.at(0).value, QString("7"));
        QCOMPARE(rows.at(1).expression, QString("7 5 *"));
        QCOMPARE(rows.at(2).expression, QString("35 square"));
        for (auto key : {"undo", "redo", "stoA", "A", "swap", "drop", "clear", "2", "neg", "enter", "0", "/"})
            view.press(key);
        QVERIFY(!b.error().isEmpty());
        QCOMPARE(b.results().size(), 3);
        view.press("clear");
        view.press("pi");
        QCOMPARE(b.results().last().expression, QString("pi"));
        b.press("paste", "32_degF");
        view.press("unit:degC");
        QCOMPARE(b.results().last().expression, QString("32_degF unit:degC"));
        b.press("paste", "[[1 2][3 4]]");
        view.press("trn");
        QCOMPARE(b.results(true).last().value, QString("[[1 3][2 4]]"));
        view.press("clear");
        for (auto key : {"2", "sig+", "4", "sig+", "mean"}) view.press(key);
        QCOMPARE(b.results().size(), 7);
        QCOMPARE(b.results().last().expression, QString("mean"));
        QCOMPARE(b.results().last().value, QString("3"));
        b.press("sqrt");
        QCOMPARE(b.results().size(), 7);
    }

    void clipboardBatch() {
        Backend b;
        b.press("9");
        b.press("square");
        b.press("4");
        const QString precise = "1.23456789012345678901234567890123456789";
        b.press("clipboardPaste", "  12\t-3.5\r\n\n2e2  1/3_m\t" + precise + "  ");
        QCOMPARE(b.error(), QString());
        QCOMPARE(b.rows().mid(0, 5), QStringList({"81", "4", "12", "-3.5", "200"}));
        QCOMPARE(b.press("copy").copyText, precise);
        const auto pasted = b.save();
        b.press("undo");
        QVERIFY(b.editing());
        QCOMPARE(b.rows(), QStringList({"81", "4"}));
        const auto undone = b.saveWithHistory();
        for (const auto &bad : {" ", "bad", "1 2 bad 3", "1 2 +", "3 clear", "1 2 1e", "1 [2]", "3 4 1/0"}) {
            b.press("clipboardPaste", bad);
            QVERIFY2(!b.error().isEmpty(), bad);
            QCOMPARE(b.saveWithHistory(), undone);
        }
        b.press("redo");
        QCOMPARE(b.save(), pasted);
        b.press("drop");
        QCOMPARE(b.press("copy").copyText, QString("1/3_m"));
        b.press("lastx");
        QCOMPARE(b.press("copy").copyText, QString("9"));
        b.press("clear");
        b.press("clipboardPaste", "1 2");
        QCOMPARE(b.rows(), QStringList({"1", "2"}));
        b.press("-");
        QCOMPARE(b.rows(), QStringList{"-1"});
        b.press("clipboardPaste", "(3,4) #10d");
        QCOMPARE(b.error(), QString());
        QCOMPARE(b.rows().size(), 3);
        b.press("clipboardPaste", "[[1 2][3 4]]");
        QCOMPARE(b.press("copy").copyText, QString("[[1 2][3 4]]"));
    }

    void clipboardBatchCapacity() {
        Backend b;
        b.press("7");
        const auto before = b.saveWithHistory();
        b.press("clipboardPaste", QString("1\n").repeated(100));
        QCOMPARE(b.error(), QString("Stack full"));
        QCOMPARE(b.saveWithHistory(), before);
        b.press("clipboardPaste", QString("1\n").repeated(99));
        QCOMPARE(b.rows().size(), 100);
        const auto full = b.saveWithHistory();
        b.press("clipboardPaste", "2 3");
        QCOMPARE(b.error(), QString("Stack full"));
        QCOMPARE(b.saveWithHistory(), full);
        b.press("undo");
        QVERIFY(b.editing());
        QCOMPARE(b.rows(), QStringList{"7"});
    }

    void angleSelector() {
        Backend b;
        b.press("9");
        const auto before = b.save();
        b.press("base");
        b.press("angles");
        QVERIFY(!b.display()["baseMenu"].toBool());
        QVERIFY(b.display()["angleMenu"].toBool());
        for (const auto *key : {"D", "E", "F"}) {
            QVERIFY(!b.press(key).stackAction);
            QCOMPARE(b.save(), before);
        }
        b.press("B");
        QVERIFY(!b.degrees());
        QVERIFY(!b.display()["angleMenu"].toBool());
        QVERIFY(b.editing());
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("angles");
        b.press("A");
        QCOMPARE(b.save(), before);
        b.press("undo");
        QVERIFY(!b.editing());
    }

    void numberBases() {
        Backend b;
        auto base = [&] { return b.display()["base"].toString(); };
        QCOMPARE(base(), "DEC");
        QCOMPARE(b.display()["left"].toMap()["e"].toString(), QString("undo"));
        QVERIFY(!b.display()["right"].toMap().contains("e"));
        QVERIFY(!b.press("base").stackAction);
        QVERIFY(b.display()["baseMenu"].toBool());
        b.press("base");
        QVERIFY(!b.display()["baseMenu"].toBool());
        QVERIFY(!b.canUndo());
        b.press("hexA");
        QCOMPARE(b.error(), "Invalid number");
        b.press("1");
        b.press("e");
        b.press("hex");
        QCOMPARE(base(), "DEC");
        QCOMPARE(b.error(), "Invalid number");
        QCOMPARE(b.rows().last(), "1e");
        b.press("back");
        b.press("5");
        b.press("hex");
        QCOMPARE(b.rows(), QStringList{"15"});
        b.press("undo");
        QCOMPARE(base(), "DEC");
        QVERIFY(b.editing());
        b.press("redo");
        QCOMPARE(base(), "HEX");
        QVERIFY(!b.editing());
        b.press("clear");
        b.press("#");
        for (int i = 1; i <= 6; ++i) {
            b.press("left");
            b.press(QString::number(i));
        }
        QCOMPARE(b.rows(), QStringList{"#ABCDEF"});
        b.press("hex");
        QVERIFY(b.editing());
        b.press("neg");
        b.press("space");
        b.press("#");
        b.press("hexF");
        b.press("+");
        QCOMPARE(b.rows(), QStringList{"#FFFFFFFFFF543220h"});
        QCOMPARE(b.press("copy").copyText, "#FFFFFFFFFF543220h");
        b.press("left");
        b.press("A");
        b.press("clear");
        b.press("dec");
        b.configure("significant", 20);
        QCOMPARE(b.memory().first(), "#18446744073698292256d");
        b.press("A");
        QCOMPARE(b.rows(), QStringList{"#18446744073698292256d"});
        b.press("hex");
        b.press("paste", "#ff");
        QCOMPARE(b.rows().last(), "#FFh");
        b.press("oct");
        QCOMPARE(b.rows().last(), "#377o");
        b.press("#");
        b.press("7");
        const auto before = b.save();
        for (auto key : {"8", "9", ".", "e", "hexF"}) {
            b.press(key);
            QCOMPARE(b.error(), "Invalid number");
            QCOMPARE(b.save(), before);
        }
        b.press("paste", "#18");
        QCOMPARE(b.save(), before);
        b.press("+");
        QCOMPARE(b.rows().last(), "#406o");
        b.press("hex");
        QCOMPARE(b.rows().last(), "#106h");
        b.press("dec");
        QCOMPARE(b.rows().last(), "#262d");
    }

    void wordConversions() {
        Backend b;
        b.press("r2b");
        QCOMPARE(b.error(), "Need X value");
        b.press("hex");
        b.press("paste", "1700000000");
        b.press("left");
        b.press("#");
        QCOMPARE(b.rows().last(), "#6553F100h");
        b.press("right");
        b.press("#");
        QCOMPARE(b.press("copy").copyText, "1700000000");
        b.press("undo");
        QCOMPARE(b.rows().last(), "#6553F100h");
        b.press("redo");
        b.press("paste", "18446744073709551615");
        b.press("r2b");
        QCOMPARE(b.rows().last(), "#FFFFFFFFFFFFFFFFh");
        b.press("8");
        b.press("stws");
        b.press("b2r");
        QCOMPARE(b.rows().last(), "255");
        b.press("paste", "257.5");
        b.press("r2b");
        QCOMPARE(b.rows().last(), "#2h");
        b.press("paste", "-1");
        b.press("r2b");
        QCOMPARE(b.rows().last(), "#0h");
        b.press("left");
        b.press("0");
        const auto time = b.press("copy").copyText.toLongLong();
        for (auto key : {"left", "#", "right", "#"}) b.press(key);
        QCOMPARE(b.press("copy").copyText, QString::number(time % 256));
    }

    void mixedArithmetic() {
        Backend b;
        auto check = [&](QString y, QString x, QString op, QString expected) {
            b.press("clear");
            b.press("paste", y);
            b.press("paste", x);
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.press("copy").copyText, expected);
        };
        check("18446744073709551614", "#1", "+", "#18446744073709551615d");
        b.press("8");
        b.press("stws");
        check("#255", "0.5", "+", "#0d");
        check("-2", "#3", "+", "#3d");
        check("2", "#5", "-", "#253d");
        check("#5", "2", "-", "#3d");
        check("#100", "2.5", "*", "#44d");
        check("257", "#3", "*", "#3d");
        check("7.4", "#2", "/", "#3d");
        check("#7", "1.5", "/", "#3d");
        check("#2", "7", "/", "#0d");
        check("7", "2", "/", "3.5");
        check("#4", "0.5", "^", "2");

        b.press("clear");
        for (auto key : {"#", "7", "enter", "enter", "stoA", "0", ".", "4"}) b.press(key);
        const auto before = b.save();
        b.press("/");
        QCOMPARE(b.error(), "Division by zero");
        QCOMPARE(b.save(), before);
        b.press("back");
        b.press("5");
        b.press("/");
        QCOMPARE(b.rows(), QStringList{"#7d"});
        QCOMPARE(b.memory().first(), "#7d");
    }

    void mixedEntry() {
        Backend b, restored;
        for (auto key : {"bin", "9", "space", "#", "1", "0", "space", "3", ".", "5", "enter"})
            b.press(key);
        QCOMPARE(b.rows(), QStringList({"9", "#10b", "3.5"}));
        b.press("hex");
        QCOMPARE(b.rows(), QStringList({"9", "#2h", "3.5"}));
        b.press("+");
        QCOMPARE(b.rows().last(), "#6h");
        b.press("paste", "#255d");
        QCOMPARE(b.rows().last(), "#FFh");
        b.press("#");
        const auto saved = b.save();
        for (auto key : {"#", "neg", "enter", "space", "dec"}) {
            b.press(key);
            QCOMPARE(b.error(), "Invalid number");
            QCOMPARE(b.save(), saved);
        }
        restored.restore(saved);
        QVERIFY(restored.display()["hexEntry"].toBool());
        restored.press("hexA");
        restored.press("neg");
        restored.press("back");
        QCOMPARE(restored.rows().last(), "#");
        restored.press("back");
        QVERIFY(!restored.display()["hexEntry"].toBool());
        restored.press("undo");
        QVERIFY(restored.display()["hexEntry"].toBool());
        b.press("clear");
        for (auto key : {"dec", "8", "stws", "#", "2", "5", "5", "space", "#", "1", "+"})
            b.press(key);
        QCOMPARE(b.rows().last(), "#0d");
        b.press("9");
        b.press("#");
        QCOMPARE(b.error(), "Invalid number");
        QCOMPARE(b.rows().last(), "9");
    }

    void binaryMode() {
        Backend b;
        b.configure("separator", 2);
        for (auto key : {"#", "2", "5", "5", "base", "A"}) b.press(key);
        QCOMPARE(b.display()["base"].toString(), "BIN");
        QCOMPARE(b.rows(), QStringList{"#11111111b"});
        b.press("undo");
        QCOMPARE(b.display()["base"].toString(), "DEC");
        QVERIFY(b.editing());
        b.press("redo");
        b.press("#");
        b.press("1");
        const auto before = b.save();
        for (auto key : {"2", "3", "4", "5", "6", "7", "8", "9", ".", "e", "hexA"}) {
            b.press(key);
            QCOMPARE(b.error(), "Invalid number");
            QCOMPARE(b.save(), before);
        }
        b.press("paste", "#102");
        QCOMPARE(b.error(), "Invalid number");
        QCOMPARE(b.save(), before);
        b.press("+");
        QCOMPARE(b.rows().last(), "#100000000b");
        b.press("oct");
        QCOMPARE(b.rows().last(), "#400o");
        b.press("hex");
        QCOMPARE(b.rows().last(), "#100h");
        b.press("bin");
        b.press("paste", "#-101");
        QCOMPARE(b.press("copy").copyText, "#" + QString(61, '1') + "011b");
        b.press("#");
        b.press("1");
        b.press("0");
        b.press("/");
        QCOMPARE(b.rows().last(), "#" + QString(61, '1') + "01b");
    }

    void binaryPrecision() {
        Backend b, restored;
        b.press("bin");
        b.press("#");
        b.press("1");
        for (int i = 0; i < 63; ++i) b.press("0");
        b.press("neg");
        const auto saved = b.save();
        b.press("0");
        QCOMPARE(b.error(), "Numeric overflow");
        QCOMPARE(b.save(), saved);
        restored.restore(saved);
        QCOMPARE(restored.display()["base"].toString(), "BIN");
        QVERIFY(restored.editing());
        restored.press("enter");
        const QString bits = "1" + QString(63, '0');
        QCOMPARE(restored.press("copy").copyText, "#" + bits + "b");
        restored.press("dec");
        QCOMPARE(restored.press("copy").copyText,
                 "#9223372036854775808d");
        restored.press("bin");
        restored.press("paste", "#" + bits);
        restored.press("-");
        QCOMPARE(restored.rows(), QStringList{"#0b"});
    }

    void booleanLogic() {
        Backend b;
        b.press("hex");
        auto check = [&](QString y, QString x, QString op, QString expected) {
            b.press("clear");
            if (!y.isEmpty()) b.press("paste", y);
            b.press("paste", x);
            b.press(op);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.rows(), QStringList{expected});
        };
        check("2", "4", "and", "1");
        check("0", "-0.5", "and", "0");
        check("0", "-0.5", "or", "1");
        check("0", "0", "or", "0");
        check("2", "4", "xor", "0");
        check("1e-100", "0", "xor", "1");
        check("", "0", "not", "1");
        check("", "-2", "not", "0");
        check("2", "4", "nand", "0");
        check("0", "0", "nor", "1");
        check("#2", "#4", "and", "#0h");
        check("2", "#4", "or", "#6h");
    }

    void wordSuffixes() {
        Backend b, restored;
        b.press("bin");
        for (auto key : {"#", "word2", "word5", "word5"}) b.press(key);
        const auto pending = b.save();
        b.press("enter");
        QCOMPARE(b.error(), "Invalid number");
        QCOMPARE(b.save(), pending);
        restored.restore(pending);
        QCOMPARE(restored.rows().last(), "#255");
        restored.press("wordd");
        restored.press("enter");
        QCOMPARE(restored.rows().last(), "#11111111b");
        b.press("wordb");
        QCOMPARE(b.error(), "Invalid number");
        QCOMPARE(b.save(), pending);
        for (auto key : {"d", "space", "#", "word3", "word7", "word7", "wordo",
                         "space", "#", "wordF", "wordF", "wordh", "space",
                         "#", "word1", "word0", "wordb"}) b.press(key);
        QCOMPARE(b.rows().last(), "#255d #377o #FFh #10b");
        restored.restore(b.save());
        QCOMPARE(restored.rows(), b.rows());
        restored.press("enter");
        QCOMPARE(restored.rows(), QStringList({"#11111111b", "#11111111b", "#11111111b", "#10b"}));
        b.press("back");
        QCOMPARE(b.rows().last(), "#255d #377o #FFh #10");
        b.press("undo");
        QCOMPARE(b.press("copy").copyText, "#10b");
        b.press("clear");
        for (auto key : {"#", "base", "D", "wordB", "wordD", "word1"}) b.press(key);
        QCOMPARE(b.rows().last(), "#BD1h");
        b.press("dec");
        QCOMPARE(b.rows().last(), "#3025d");
        b.press("#");
        for (int i = 0; i < 64; ++i) b.press("word1");
        b.press("word0");
        QCOMPARE(b.error(), "Numeric overflow");
        b.press("wordZ");
        QCOMPARE(b.error(), "Invalid number");
        b.press("b");
        b.press("enter");
        QCOMPARE(b.rows().last(), "#18446744073709551615d");
    }

    void programmerKeys() {
        Backend b;
        b.configure("significant", 20);
        b.press("and");
        QCOMPARE(b.error(), "Need X and Y values");
        b.press("not");
        QCOMPARE(b.error(), "Need X value");
        for (auto key : {"8", "stws", "hex"}) b.press(key);
        auto check = [&](QString operands, QString keys, QString expected) {
            b.press("clear");
            for (const auto &n : operands.split(' ')) b.press("paste", "#" + n);
            for (const auto &k : keys.split(' ')) b.press(k);
            QCOMPARE(b.error(), QString());
            QCOMPARE(b.rows(), QStringList{"#" + expected + b.display()["base"].toString().front().toLower()});
            QVERIFY(b.display()["shift"].toString().isEmpty());
        };
        check("F0 3C", "and", "30");
        check("F0 F", "or", "FF");
        check("F0 3C", "xor", "CC");
        check("81 1", "shl", "2");
        check("81 1", "shr", "40");
        check("4", "left base", "F0");
        check("4", "right base", "F");
        check("F0 3C", "left and", "CF");
        check("F0 3C", "left or", "3");
        check("F0", "left xor", "F");
        check("81 9", "left shl", "3");
        check("81 1", "left shr", "C0");
        check("0 7", "right and", "80");
        check("FF 0", "right or", "FE");
        check("80 7", "right xor", "1");
        check("80 0", "right xor", "0");
        check("AB", "right shl", "5");
        check("81 2", "right shr", "E0");
        check("7F 1", "asr", "3F");
        check("0", "maskl", "0");
        check("FF 8", "shl", "0");
        check("FF 8", "asr", "FF");
        check("FF 8", "ror", "FF");
        b.press("bin");
        check("1010 11", "and", "10");
        b.press("oct");
        check("10 2", "shr", "2");
        b.press("dec");
        check("-1", "not", "0");
        check("255 0", "asr", "255");
        b.press("clear");
        b.press("1");
        b.press("stws");
        check("1 1", "rol", "1");
        check("1", "popcount", "1");
        b.press("paste", "64");
        b.press("stws");
        check("0 63", "bset", "9223372036854775808");
        check("64", "maskr", "18446744073709551615");
        QCOMPARE(b.press("copy").copyText, "#18446744073709551615d");
        b.press("hex");
        check("8000000000000000 3F", "asr", "FFFFFFFFFFFFFFFF");
        check("1 40", "shr", "0");
        check("40", "maskl", "FFFFFFFFFFFFFFFF");
        check("1 3F", "rol", "8000000000000000");
        check("FFFFFFFFFFFFFFFF", "popcount", "40");
    }

    void programmerErrors() {
        Backend b;
        for (auto key : {"8", "stws", "1", "enter", "8"}) b.press(key);
        const auto before = b.save();
        b.press("bset");
        QCOMPARE(b.error(), "Invalid bit position");
        QCOMPARE(b.save(), before);
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"1"});
        b.press("redo");
        b.press("back");
        b.press("7");
        b.press("bset");
        QCOMPARE(b.rows(), QStringList{"#129d"});
        b.press("9");
        b.press("maskr");
        QCOMPARE(b.error(), "Invalid bit count");
        b.press("neg");
        b.press("rol");
        QCOMPARE(b.error(), "Invalid bit count");
        b.press("drop");
        b.press("paste", "0.5");
        const auto fraction = b.save();
        b.press("and");
        QCOMPARE(b.error(), "Integers required");
        QCOMPARE(b.save(), fraction);
    }

    void wordSize() {
        Backend b, restored;
        b.configure("separator", 2);
        b.press("stws");
        QCOMPARE(b.error(), "Need X value");
        for (auto key : {"6","5","base","E"}) b.press(key);
        QCOMPARE(b.error(), "Word size must be 1–64");
        QCOMPARE(b.rows(), QStringList{"65"});
        QVERIFY(b.editing());
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"6"});
        b.press("clear");
        b.press("paste", "#4660");
        b.press("paste", "7.5");
        b.press("base");
        b.press("E");
        QCOMPARE(b.display()["wordSize"].toInt(), 8);
        b.press("undo");
        QCOMPARE(b.display()["wordSize"].toInt(), 64);
        b.press("redo");
        b.press("hex");
        QCOMPARE(b.rows(), QStringList{"#34h"});
        b.press("base");
        b.press("F");
        QCOMPARE(b.rows().last(), "8");
        QCOMPARE(b.press("copy").copyText, "8");
        b.press("paste", b.press("copy").copyText);
        QCOMPARE(b.rows().last(), "8");
        b.press("drop");
        restored.restore(b.save());
        QCOMPARE(restored.rows(), b.rows());
        auto bad = b.save();
        bad[bad.size()-2] = 0;
        restored.press("drop");
        restored.restore(bad);
        QCOMPARE(restored.rows(), QStringList{"#34h"});
        restored.press("paste", "#10");
        restored.press("stws");
        QCOMPARE(restored.rows(), QStringList{"#1234h"});
        b.press("stws");
        b.press("paste", "#100");
        const auto before = b.save();
        b.press("/");
        QCOMPARE(b.error(), "Division by zero");
        QCOMPARE(b.save(), before);
        b.press("drop");
        b.press("paste", "#CC");
        b.press("+");
        QCOMPARE(b.rows().last(), "#0h");
        b.press("#");
        b.press("1");
        b.press("-");
        QCOMPARE(b.rows().last(), "#FFh");
        b.press("#");
        b.press("2");
        b.press("*");
        QCOMPARE(b.rows().last(), "#FEh");
        b.press("#");
        b.press("3");
        b.press("^");
        QCOMPARE(b.rows().last(), "#F8h");
        b.press("dec");
        QCOMPARE(b.press("copy").copyText, "#248d");
        b.press("1");
        b.press("stws");
        b.press("bin");
        b.press("rcws");
        QCOMPARE(b.rows().last(), "1");
        b.press("drop");
        b.press("#");
        b.press("1");
        b.press("+");
        QCOMPARE(b.rows().last(), "#1b");
        b.press("dec");
        b.press("2");
        const auto beforeDivision = b.save();
        b.press("/");
        QCOMPARE(b.error(), "Division by zero"); // 2 wraps to zero at one bit.
        QCOMPARE(b.save(), beforeDivision);
        b.press("undo");
        QCOMPARE(b.rows().last(), "#1d");
        b.press("b2r");
        b.press("2");
        b.press("/");
        QCOMPARE(b.press("copy").copyText, "0.5");
    }

    void basePrecision() {
        Backend b;
        b.configure("separator", 2);
        b.press("hex");
        b.press("paste", "#FFFFFFFFFFFFFFFF");
        b.press("#");
        b.press("1");
        b.press("+");
        QCOMPARE(b.rows().last(), "#0h");
        b.press("dec");
        b.press("paste", "#18446744073709551616");
        b.press("oct");
        QCOMPARE(b.rows().last(), "#0o");
        b.press("#");
        b.press("0");
        b.press("enter");
        QCOMPARE(b.rows().last(), "#0o");
        b.press("#");
        b.press("1");
        b.press("space");
        b.press("#");
        b.press("2");
        b.press("/");
        QCOMPARE(b.rows().last(), "#0o");
        b.press("dec");
        b.press("paste", "0.5");
        b.press("hex");
        QCOMPARE(b.rows().last(), "0.5");
        b.press("paste", b.press("copy").copyText);
        b.press("+");
        QCOMPARE(b.rows().last(), "1");
        b.press("dec");
        b.press("paste", "1e1000");
        b.press("hex");
        QVERIFY(b.rows().last().contains("1000"));
        QCOMPARE(b.press("copy").copyText, "1e1000");
        b.press("paste", "#" + QString(101, 'F'));
        QCOMPARE(b.error(), "Invalid number");
        b.press("paste", "#" + QString(53, 'F'));
        QCOMPARE(b.rows().last(), "#" + QString(16, 'F') + "h");
        b.press("oct");
        b.press("hex");
        QCOMPARE(b.press("copy").copyText, "#" + QString(16, 'F') + "h");
    }

    void baseSessions() {
        Backend b, restored;
        b.press("hex");
        b.press("#");
        b.press("hexE");
        b.press("space");
        b.press("#");
        b.press("hexD");
        restored.restore(b.save());
        QCOMPARE(restored.display()["base"].toString(), "HEX");
        QCOMPARE(restored.rows().last(), "#E #D");
        restored.press("-");
        QCOMPARE(restored.rows().last(), "#1h");
        auto damaged = legacyPayload(b.save());
        for (char base : {8, 12}) {
            damaged.back() = base;
            restored.restore(damaged);
            QCOMPARE(restored.rows().last(), "#1h");
        }
        QByteArray legacy;
        QDataStream out(&legacy, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << quint32(0x52504e31) << QStringList{"15"} << QString("9") << QStringList(6,"0") << true;
        restored.restore(legacy);
        QCOMPARE(restored.display()["base"].toString(), "DEC");
        QCOMPARE(restored.rows(), QStringList({"15","9"}));
        QByteArray v2;
        QDataStream previous(&v2, QIODevice::WriteOnly);
        previous.setVersion(QDataStream::Qt_6_0);
        previous << quint32(0x52504e32) << QStringList{"255"} << QString("F A") << QStringList(6,"0")
                 << true << quint8(16);
        restored.restore(v2);
        QCOMPARE(restored.rows(), QStringList({"#FFh", "#F #A"}));
        QCOMPARE(restored.display()["wordSize"].toInt(), 64);
    }

    // Frozen Backend::save() output from v0.5.0 (12e6cf0), independent of the current writer.
    void migrate050HexSession() {
        // 0.5, 8 STWS, RAD, HEX, 1AB STO A, RCWS STO B, then unfinished F SPC A.
        Backend b;
        b.configure("separator", 2);
        b.restore(QByteArray::fromBase64(
            "UlBOMwAAAAMAAAAGADAALgA1AAAAAAYANAAyADcAAAAAAgA4AQAAAAYARgAgAEEAAAAGAAAA"
            "BgA0ADIANwAAAAACADgBAAAAAgAwAAAAAAIAMAAAAAACADAAAAAAAgAwAAAIEA=="));
        QCOMPARE(b.display()["base"].toString(), "HEX");
        QCOMPARE(b.display()["wordSize"].toInt(), 8);
        QVERIFY(!b.degrees());
        QVERIFY(b.editing());
        QCOMPARE(b.rows(), QStringList({"0.5", "#ABh", "8", "#F #A"}));
        QCOMPARE(b.memory().at(0), "#ABh");
        QCOMPARE(b.memory().at(1), "8");

        Backend reopened;
        reopened.configure("separator", 2);
        reopened.restore(b.save());
        QCOMPARE(reopened.rows(), b.rows());
        QCOMPARE(reopened.memory(), b.memory());
        reopened.press("-");
        QCOMPARE(reopened.rows().last(), "#5h");
        for (auto key : {"1", "6", "stws", "A"}) reopened.press(key);
        QCOMPARE(reopened.rows(), QStringList({"0.5", "#1ABh", "8", "#5h", "#1ABh"}));
    }

    void migrate050DecimalSession() {
        // 42 STO A followed by an unfinished negative exponent.
        Backend b;
        b.restore(QByteArray::fromBase64(
            "UlBOMwAAAAEAAAAEADQAMgAAAAAGADEAZQAtAAAABgAAAAQANAAyAAAAAAIAMAAAAAACADAA"
            "AAAAAgAwAAAAAAIAMAAAAAACADAAAUAK"));
        QCOMPARE(b.rows(), QStringList({"42", "1e-"}));
        b.press("2");
        b.press("+");
        QCOMPARE(b.press("copy").copyText, "42.01");
        b.press("hex");
        QCOMPARE(b.memory().first(), "42");
        QCOMPARE(b.press("copy").copyText, "42.01");
    }

    void desktopPreservesAllStoredDigits() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        const auto file = home.filePath("precision.conf");
        const QString third = "0." + QString(64, '3');
        const QString nearOne = "1." + QString(62, '0') + "1";
        {
            QSettings settings(file, QSettings::IniFormat);
            Backend b;
            settings.setValue("session", b.save());
            settings.sync();
            DesktopSession session(b, settings);
            QVERIFY(!session.temporary());
            b.configure("significant", 1);
            b.press("multilineMatrices");
            b.press("paste", "1/3");
            b.press("stoB");
            for (auto key : {"1", "enter", "3", "/", "enter", "stoA"}) b.press(key);
            b.press("paste", nearOne);
            b.press("drop");
            b.press("undo");
            QCOMPARE(b.rows(true), QStringList({third, nearOne}));
            QTRY_COMPARE_WITH_TIMEOUT(settings.value("session").toByteArray(), b.saveWithHistory(), 5000);
        }
        QSettings settings(file, QSettings::IniFormat);
        Backend b;
        DesktopSession session(b, settings);
        QVERIFY(!session.temporary());
        QVERIFY(!b.options()["multilineMatrices"].toBool());
        QCOMPARE(b.rows().last(), "1");
        QCOMPARE(b.rows(true), QStringList({third, nearOne}));
        QCOMPARE(b.memory(true).first(), third);
        b.press("redo");
        QCOMPARE(b.rows(true), QStringList{third});
        b.press("undo");
        QCOMPARE(b.press("copy").copyText, nearOne);
        b.press("paste", "1");
        b.press("-");
        QCOMPARE(b.press("copy").copyText, "1e-63");
        b.press("B");
        QCOMPARE(b.press("copy").copyText, "1/3");
        b.press("3");
        b.press("*");
        QCOMPARE(b.press("copy").copyText, "1");
    }

    void desktopSavesUnfinishedEntry() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QSettings settings(home.filePath("session.conf"), QSettings::IniFormat);
        Backend b;
        const auto previous = b.save();
        settings.setValue("session", previous);
        settings.sync();
        DesktopSession session(b, settings);
        QVERIFY(!session.temporary());
        for (auto key : {"1", "2", "e", "neg"}) b.press(key);
        QTest::qWait(700);
        QCOMPARE(settings.value("session").toByteArray(), previous);
        QTRY_COMPARE_WITH_TIMEOUT(settings.value("session").toByteArray(), b.saveWithHistory(), 5000);
        Backend copy;
        QVERIFY(copy.restore(settings.value("session").toByteArray()));
        QVERIFY(copy.editing());
        QCOMPARE(copy.rows(), QStringList{"12e-"});
        copy.press("undoEntry");
        QVERIFY(copy.rows().isEmpty());
    }

    void desktopResultPersistence() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QSettings profile(home.filePath("desktop.ini"), QSettings::IniFormat);
        Backend original;
        original.press("paste", "1/3_m");
        const auto oldSession = original.saveWithHistory();
        profile.setValue("session", oldSession);
        QString exact;
        {
            Backend b;
            DesktopSession session(b, profile);
            QVERIFY(!session.temporary());
            CalculatorView view(b);
            QVERIFY(b.results().isEmpty());
            QCOMPARE(b.press("copy").copyText, QString("1/3_m"));
            for (int i = 0; i < 101; ++i) {
                view.press("random");
                view.press("drop");
            }
            view.press("2");
            view.press("sqrt");
            exact = b.press("copy").copyText;
            view.press("clear");
            QTRY_COMPARE_WITH_TIMEOUT(profile.value("session").toByteArray(), b.saveWithHistory(), 5000);
            Backend other;
            DesktopSession copy(other, profile);
            QVERIFY(copy.temporary());
            QCOMPARE(other.results().size(), 100);
            other.clearResults();
        }
        Backend reopened;
        DesktopSession session(reopened, profile);
        const auto results = reopened.results(true);
        QCOMPARE(results.size(), 100);
        QCOMPARE(results.first().number, 3);
        QCOMPARE(results.last().number, 102);
        QCOMPARE(results.last().value, exact);
        QVERIFY(reopened.rows().isEmpty());
        reopened.press("undo");
        QCOMPARE(reopened.press("copy").copyText, exact);
        const auto before = reopened.save();
        reopened.clearResults();
        QCOMPARE(reopened.save(), before);
        QVERIFY(reopened.canRedo());
        QTRY_COMPARE_WITH_TIMEOUT(profile.value("session").toByteArray(), reopened.saveWithHistory(), 5000);
        Backend restored;
        QVERIFY(restored.restore(profile.value("session").toByteArray()));
        QVERIFY(restored.results().isEmpty());
        restored.press("redo");
        QVERIFY(restored.rows().isEmpty());
        CalculatorView view(restored);
        view.press("pi");
        QCOMPARE(restored.results().first().number, 1);
    }

    void desktopWindowSize() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QSettings settings(home.filePath("window.ini"), QSettings::IniFormat);
        Backend b;
        settings.setValue("session", b.saveWithHistory());
        const QSize screen(1280, 800);
        {
            DesktopSession session(b, settings);
            QVERIFY(!session.temporary());
            QVERIFY(!session.initialProperties(screen).contains("restoredSize"));
            QQuickWindow window;
            window.resize(416, 620);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            session.watchWindow(&window);
            window.resize(500, 740);
            QTRY_COMPARE_WITH_TIMEOUT(settings.value("windowSize").toSize(), QSize(500, 740), 5000);
            window.showMaximized();
            QTRY_COMPARE(window.windowState(), Qt::WindowMaximized);
            Backend other;
            DesktopSession copy(other, settings);
            QVERIFY(copy.temporary());
            copy.watchWindow(&window);
            QCOMPARE(copy.initialProperties(screen).value("restoredSize").toSize(), QSize(500, 740));
            b.press("2");
            QTRY_COMPARE_WITH_TIMEOUT(settings.value("session").toByteArray(), b.saveWithHistory(), 5000);
            QCOMPARE(settings.value("windowSize").toSize(), QSize(500, 740));
            window.showNormal();
            QTRY_COMPARE(window.windowState(), Qt::WindowNoState);
            window.resize(520, 700);
            QTRY_COMPARE_WITH_TIMEOUT(settings.value("windowSize").toSize(), QSize(520, 700), 5000);
        }
        Backend reopened;
        DesktopSession session(reopened, settings);
        QCOMPARE(session.initialProperties(screen).value("restoredSize").toSize(), QSize(520, 700));
        QCOMPARE(session.initialProperties(QSize(400, 600)).value("restoredSize").toSize(), QSize(400, 600));
        settings.setValue("windowSize", QSize(250, 500));
        QVERIFY(!session.initialProperties(screen).contains("restoredSize"));
    }

#ifdef Q_OS_MACOS
    void macDesktopWindowPosition() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        const QString path = home.filePath("window.plist");
        const auto *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        const QRect available = screen->availableGeometry();
        const QSize size(292, 440);
        const QPoint position = available.topLeft() + QPoint(60, 55);
        Backend backend;
        {
            QSettings settings(path, QSettings::NativeFormat);
            DesktopSession session(backend, settings);
            QVERIFY(!session.temporary());
            QQuickWindow window;
            window.resize(size);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            session.watchWindow(&window);
            window.setFramePosition(position);
            QTRY_COMPARE_WITH_TIMEOUT(settings.value("windowPosition").toPoint(), position, 5000);
            QCOMPARE(window.size(), size);

            window.showMaximized();
            QTRY_COMPARE(window.windowState(), Qt::WindowMaximized);
            backend.press("2");
            QTRY_COMPARE_WITH_TIMEOUT(settings.value("session").toByteArray(), backend.saveWithHistory(), 5000);
            QCOMPARE(settings.value("windowPosition").toPoint(), position);
        }

        QSettings settings(path, QSettings::NativeFormat);
        DesktopSession session(backend, settings);
        QVERIFY(!session.temporary());
        Theme theme(home.path());
        Translator translator(home.filePath("language"));
        CalculatorView calculator(backend);
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("calculator", &calculator);
        auto properties = session.initialProperties(available.size());
        properties.insert("visible", false);
        engine.setInitialProperties(properties);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *restored = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(restored);
        restored->setProperty("windowActions", QVariant::fromValue<QObject *>(new MacWindowControls(*restored)));
        session.restoreWindowPosition(restored);
        restored->show();
        QVERIFY(QTest::qWaitForWindowExposed(restored));
        QCOMPARE(restored->framePosition(), position);
        QCOMPARE(restored->size(), size);

        session.watchWindow(restored);
        restored->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(restored));
        const QByteArray beforeReset = backend.saveWithHistory();
        QTest::keyClick(restored, Qt::Key_0, Qt::ControlModifier);
        QTRY_COMPARE(restored->size(), QSize(416, 620));
        const QPoint centerOffset = restored->frameGeometry().center() - available.center();
        QVERIFY(qAbs(centerOffset.x()) <= 1);
        QVERIFY(qAbs(centerOffset.y()) <= 1);
        QCOMPARE(backend.saveWithHistory(), beforeReset);
        QTRY_COMPARE_WITH_TIMEOUT(settings.value("windowPosition").toPoint(), restored->framePosition(), 5000);

        Backend other;
        DesktopSession copy(other, settings);
        QVERIFY(copy.temporary());
        QQuickWindow temporary;
        temporary.resize(size);
        copy.restoreWindowPosition(&temporary);
        QCOMPARE(temporary.handle(), nullptr);

        const QPoint offScreen(-100000, -100000);
        settings.setValue("windowPosition", offScreen);
        QQuickWindow fallback;
        fallback.resize(size);
        session.restoreWindowPosition(&fallback);
        QCOMPARE(fallback.handle(), nullptr);
        fallback.show();
        QVERIFY(QTest::qWaitForWindowExposed(&fallback));
        QVERIFY(available.contains(fallback.framePosition()));
    }
#endif

    void desktopVariablePersistence() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QSettings profile(home.filePath("variables.ini"), QSettings::IniFormat);
        {
            Backend b;
            DesktopSession session(b, profile);
            CalculatorView view(b);
            b.press("paste", "1/3_m");
            QVERIFY(view.storeVariable("lengthA").isEmpty());
            b.press("paste", "#FFh");
            QVERIFY(view.storeVariable("mask").isEmpty());
            b.press("program", "twice << 2 * >>");
            b.press("7");
            QVERIFY(view.deleteVariable("lengthA"));
            QVERIFY(b.editing());
            QVERIFY(view.inspectVariable("lengthA").isEmpty());
            QTRY_COMPARE_WITH_TIMEOUT(profile.value("session").toByteArray(), b.saveWithHistory(), 5000);
        }
        Backend b;
        DesktopSession session(b, profile);
        CalculatorView view(b);
        QVERIFY(!b.variables().contains("lengthA"));
        view.press("undo");
        QCOMPARE(view.inspectVariable("lengthA")["literal"].toString(), QString("1/3_m"));
        view.press("redo");
        QVERIFY(!b.variables().contains("lengthA"));
        view.press("undo");
        QVERIFY(view.recallVariable("lengthA"));
        QCOMPARE(b.press("copy").copyText, QString("1/3_m"));
        QVERIFY(view.recallVariable("mask"));
        QCOMPARE(b.press("copy").copyText, QString("#255d"));
        const auto program = view.inspectVariable("twice")["literal"].toString();
        QVERIFY(program.contains("2 *"));
        QVERIFY(view.recallVariable("twice"));
        QCOMPARE(b.press("copy").copyText, program);
        b.press("paste", "42");
        b.press("stoA");
        b.recordResult("program");
        const auto before = b.save();
        const auto stack = b.rows(true);
        view.clearVariables();
        QVERIFY(b.variables().isEmpty());
        QCOMPARE(b.rows(true), stack);
        QCOMPARE(b.memory().first(), QString("42"));
        QVERIFY(b.hasResults());
        view.press("undo");
        QCOMPARE(b.save(), before);
        view.press("redo");
        QVERIFY(b.variables().isEmpty());
    }

    void desktopSessionRecovery() {
        // A separate process exercises both the event-loop shutdown path and
        // abrupt termination without sharing QSettings' in-process cache.
        const auto path = qEnvironmentVariable("OMARPN_TEST_PROFILE");
        if (!path.isEmpty()) {
            Backend b;
            QSettings settings(path, QSettings::IniFormat);
            DesktopSession session(b, settings);
            QVERIFY(!session.temporary());
            if (qEnvironmentVariableIsSet("OMARPN_TEST_QUIT")) {
                QVERIFY(b.canRedo());
                b.press("redoEntry");
                b.configure("significant", 17);
                QTimer::singleShot(0, qApp, &QCoreApplication::quit);
            } else {
                for (auto key : {"4", "2", "enter", "enter", "stoA", "5", "6", "enter", "undoEntry"})
                    b.press(key);
                b.configure("group", true);
            }
            QCoreApplication::exec();
            return;
        }
        QTemporaryDir home;
        QVERIFY(home.isValid());
        const auto file = home.filePath("session.conf");
        QSettings settings(file, QSettings::IniFormat);
        Backend original;
        settings.setValue("session", original.save());
        settings.sync();
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("OMARPN_TEST_PROFILE", file);
        env.remove("OMARPN_TEST_QUIT");
        QProcess child;
        child.setProcessEnvironment(env);
        child.setProgram(QCoreApplication::applicationFilePath());
        child.setArguments({"desktopSessionRecovery"});
        child.start();
        QVERIFY(child.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT((settings.sync(), settings.value("group").toBool()), 5000);
        {
            Backend second;
            DesktopSession copy(second, settings);
            QVERIFY(copy.temporary());
            QCOMPARE(second.rows(), QStringList{"42"});
            second.press("clear");
            QTest::qWait(2200);
        }
        child.kill();
        QVERIFY(child.waitForFinished());
        settings.sync();
        Backend restored;
        QVERIFY(restored.restore(settings.value("session").toByteArray()));
        QCOMPARE(restored.rows(), QStringList{"42"});
        QCOMPARE(restored.memory().first(), "42");
        QVERIFY(restored.canUndo());
        QVERIFY(restored.canRedo());

        // The killed process left its lock behind. Recover it and quit
        // before the debounce timer can run.
        env.insert("OMARPN_TEST_QUIT", "1");
        child.setProcessEnvironment(env);
        child.start();
        QVERIFY(child.waitForFinished(5000));
        QCOMPARE(child.exitCode(), 0);
        settings.sync();
        Backend reopened;
        DesktopSession session(reopened, settings);
        QVERIFY(!session.temporary());
        QCOMPARE(reopened.options().value("significant").toInt(), 17);
        QCOMPARE(reopened.rows(), QStringList({"42", "56"}));
        reopened.press("undo");
        QCOMPARE(reopened.rows(), QStringList({"42", "56"}));
        QVERIFY(reopened.editing());
        reopened.press("undoEntry");
        QCOMPARE(reopened.rows(), QStringList{"42"});
    }

#ifdef Q_OS_LINUX
    void importsRpnCalcProfile() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        Backend original;
        for (auto key : {"4", "2", "enter", "7", "."}) original.press(key);
        QSettings legacy(home.filePath("Omarchy/rpncalc.conf"), QSettings::IniFormat);
        legacy.setValue("session", original.save());
        legacy.setValue("group", true);
        legacy.setValue("unrelated", 123);
        legacy.sync();
        QCOMPARE(legacy.status(), QSettings::NoError);

        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("HOME", home.path());
        env.insert("XDG_CONFIG_HOME", home.path());
        env.insert("QT_QPA_PLATFORM", "offscreen");
        env.insert("QT_QUICK_BACKEND", "software");
        env.remove("OMARCHY_LOOK_SCREENSHOT");
        QProcess app;
        app.setProcessEnvironment(env);
        app.setProgram(QCoreApplication::applicationDirPath() + "/omarpn");
        app.start();
        QVERIFY(app.waitForStarted());
        QSettings current(home.filePath("Echo Three, LLC/omarpn.conf"), QSettings::IniFormat);
        QTRY_VERIFY_WITH_TIMEOUT((current.sync(), current.contains("session")), 5000);
        app.terminate();
        QVERIFY(app.waitForFinished());
        QCOMPARE(current.value("session").toByteArray(), original.save());
        QVERIFY(current.value("group").toBool());
        QVERIFY(!current.contains("unrelated"));
        legacy.sync();
        QCOMPARE(legacy.value("session").toByteArray(), original.save());
    }
#endif

    void versionedSessionIntegrity() {
        QFile file(QFINDTESTDATA("fixtures/session-v1.bin"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto session = file.readAll();
        Backend source;
        QVERIFY(source.restore(session));
        QCOMPARE(source.saveWithHistory(), session);
        const auto state = source.save();
        QCOMPARE(state.first(8), QByteArray("OMARPN\x01S"));
        Backend target;
        QVERIFY(target.restore(state));
        QCOMPARE(target.save(), state);
        QVERIFY(!target.canUndo());
        QVERIFY(target.results().isEmpty());
        target.press("paste", "17");
        const auto before = target.saveWithHistory();
        for (const auto &record : {state, session}) {
            // Damage every byte in turn, including history, results and digest.
            for (qsizetype i = 0; i < record.size(); ++i) {
                auto bad = record;
                bad[i] ^= 1;
                QVERIFY(!target.restore(bad));
            }
            // Valid hashes must not bypass version, kind or payload validation.
            for (int index : {6, 7, 8}) {
                auto body = record.chopped(32);
                body[index] = index == 6 ? 2 : index == 7 ? (body[7] == 'S' ? 'H' : 'S') : 'X';
                QVERIFY(!target.restore(body + QCryptographicHash::hash(body, QCryptographicHash::Sha256)));
            }
            QCOMPARE(target.saveWithHistory(), before);
        }
    }

    void desktopProfileVersions() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QSettings settings(home.filePath("session.conf"), QSettings::IniFormat);
        QFile legacy(QFINDTESTDATA("fixtures/legacy-session.bin"));
        QVERIFY(legacy.open(QIODevice::ReadOnly));
        const auto original = legacy.readAll();
        settings.setValue("session", original);
        settings.setValue("swap", true);
        {
            Backend b;
            DesktopSession profile(b, settings);
            QVERIFY(!profile.temporary());
            QCOMPARE(b.options()["separator"].toInt(), 1);
            QCOMPARE(settings.value("session").toByteArray(), original);
            b.configure("group", true);
            QTRY_COMPARE_WITH_TIMEOUT(settings.value("preferencesVersion").toInt(), 1, 5000);
            QVERIFY(!settings.contains("swap"));
            QCOMPARE(settings.value("session").toByteArray(), b.saveWithHistory());
        }
        {
            Backend b;
            DesktopSession profile(b, settings);
            QVERIFY(!profile.temporary());
            QCOMPARE(b.options()["separator"].toInt(), 1);
            QVERIFY(b.options()["group"].toBool());
            QVERIFY(b.canRedo());
        }
        const auto saved = settings.value("session").toByteArray();
        for (const auto &version : {"2", "bad", "1"}) {
            const auto bytes = QString(version) == "1" ? saved.chopped(1) : saved;
            settings.setValue("preferencesVersion", version);
            settings.setValue("session", bytes);
            Backend b;
            DesktopSession profile(b, settings);
            QVERIFY(profile.temporary());
            QVERIFY(b.rows().isEmpty());
            b.press("paste", "99");
            settings.sync();
            QCOMPARE(settings.value("session").toByteArray(), bytes);
            QCOMPARE(settings.value("preferencesVersion").toString(), QString(version));
        }
    }

    void legacySessionFixture() {
        QFile file(QFINDTESTDATA("fixtures/legacy-session.bin"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        Backend b;
        QVERIFY(b.restore(file.readAll()));
        QCOMPARE(b.rows(), QStringList{"42"});
        QCOMPARE(b.results().size(), 1);
        QCOMPARE(b.results().first().expression, "6 7 *");
        QFile migrated(QFINDTESTDATA("fixtures/session-v1.bin"));
        QVERIFY(migrated.open(QIODevice::ReadOnly));
        QCOMPARE(b.saveWithHistory(), migrated.readAll());
        QVERIFY(b.canUndo());
        b.press("redo");
        QCOMPARE(b.rows(), QStringList({"42", "9"}));
    }

    void sessionCompatibility() {
        Backend b;
        QByteArray bytes;
        QDataStream out(&bytes, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << QList<double>{0.1, 42.0} << QString("1e-") << QList<double>(6, 0.25) << false;
        b.restore(bytes);
        QCOMPARE(b.rows(), QStringList({"0.1","42","1e-"}));
        QCOMPARE(b.memory().first(), QString("0.25"));
        QVERIFY(!b.degrees());
        auto valid = b.save();
        for (auto invalid : {QByteArray(), valid.left(15), valid+"x", QByteArray("garbage")}) {
            b.restore(invalid);
            QCOMPARE(b.save(), valid);
        }
        bytes.clear();
        QDataStream corrupt(&bytes, QIODevice::WriteOnly);
        corrupt << quint32(0x52504e31) << QStringList{"nan"} << QString() << QStringList(6,"0") << true;
        b.restore(bytes);
        QCOMPARE(b.save(), valid);
    }

    void entryAndHistoryLimits() {
        Backend b;
        for (auto key : {"undo","redo","back",".",".","5","e","e",".","neg","neg","2"})
            b.press(key);
        QCOMPARE(b.press("copy").copyText, QString("0.5e2"));
        b.press("enter");
        QCOMPARE(b.rows(), QStringList{"50"});
        b.press("back");
        b.press("e");
        QCOMPARE(b.rows(), QStringList{"1e"});
        b.press("drop");
        for (int i = 0; i < 25; ++i) b.press("2");
        QVERIFY(!b.error().isEmpty());
        b.press("clear");
        for (int i = 0; i < 100; ++i) b.press("pi");
        b.press("1");
        QVERIFY(!b.error().isEmpty());
        for (int i = 0; i < 101; ++i) b.press("undo");
        QVERIFY(b.rows().isEmpty());
        b.press("3");
        b.press("redo");
        QCOMPARE(b.rows(), QStringList{"3"});
    }

    void entryHistory() {
        Backend b;
        for (auto key : {"9", "enter", "5", "6", "enter"}) b.press(key);
        b.press("undoEntry");
        QCOMPARE(b.rows(), QStringList{"9"});
        b.press("redoEntry");
        QCOMPARE(b.rows(), QStringList({"9", "56"}));
        QVERIFY(!b.editing());
        b.press("undo");
        b.press("undo");
        QCOMPARE(b.rows(), QStringList({"9", "5"}));
        b.press("redoEntry");
        QVERIFY(!b.editing());
        b.press("+");
        b.press("undoEntry");
        QCOMPARE(b.rows(), QStringList({"9", "56"}));
        for (auto key : {"1", "2", "space", "3", ".", "4", "e", "neg", "2"}) b.press(key);
        b.press("undoEntry");
        QCOMPARE(b.rows().last(), QString("12 "));
        b.press("redoEntry");
        QCOMPARE(b.rows().last(), QString("12 3.4e-2"));
        QVERIFY(!b.canRedo());
    }

    void emptyStackAndExplicitZero() {
        Backend b;
        b.press("enter");
        QVERIFY(b.error().isEmpty());
        QVERIFY(b.rows().isEmpty());
        QVERIFY(!b.canUndo());
        QCOMPARE(b.display()["depth"].toInt(), 0);
        b.press("0");
        b.press("enter");
        QCOMPARE(b.rows(), QStringList{"0"});
        b.press("enter");
        QCOMPARE(b.rows(), QStringList({"0", "0"}));
        b.press("undo");
        b.press("5");
        b.press("-");
        QCOMPARE(b.rows(), QStringList{"-5"});
        b.press("drop");
        QVERIFY(b.rows().isEmpty());
        b.press("undo");
        QCOMPARE(b.rows(), QStringList{"-5"});
    }

    void stackAndHistory() {
        Backend b;
        for (auto k : {"8","enter","2","/","enter","*"}) b.press(k);
        QCOMPARE(b.rows(), QStringList{"16"});
        b.press("undo");
        QCOMPARE(b.rows(), QStringList({"4","4"}));
        b.press("redo");
        QCOMPARE(b.rows(), QStringList{"16"});
        b.press("0");
        b.press("/");
        QVERIFY(!b.error().isEmpty());
        QCOMPARE(b.rows(), QStringList({"16","0"}));
        QVERIFY(b.editing());
    }

    void scienceAndMemory() {
        Backend b;
        for (auto k : {"3","0","sin","enter","stoA","angle","2","e","neg","3"}) b.press(k);
        Backend copy;
        copy.restore(b.save());
        QVERIFY(!copy.degrees());
        QCOMPARE(copy.memory().first(), QString("0.5"));
        copy.press("A");
        copy.press("+");
        QCOMPARE(copy.rows().last(), QString("0.502"));
    }

    void percentageAndStackOrder() {
        Backend b;
        for (auto k : {"8","0","enter","1","5","%","+"}) b.press(k);
        QCOMPARE(b.rows(), QStringList{"92"});
        for (auto k : {"2","enter","swap","over","-"}) b.press(k);
        QCOMPARE(b.rows(), QStringList({"2","90"}));
    }

    void correctNegativeEntry() {
        Backend b;
        for (auto k : {"5","neg","back"}) b.press(k);
        QVERIFY(b.rows().isEmpty());
    }

    void capacity() {
        Backend b;
        for (int i = 0; i < 101; ++i) b.press("pi");
        QCOMPARE(b.rows().size(), 100);
        QVERIFY(!b.error().isEmpty());
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

#ifdef Q_OS_MACOS
    void macThemeUsesBundledAccent() {
        const Theme theme;
        QCOMPARE(theme.accent(), QColor("#65d5e8"));
        QCOMPARE(theme.accentText(), theme.light() ? QColor("#006c75") : theme.accent());
        QCOMPARE(theme.accentForeground(), QColor(Qt::black));
        QCOMPARE(theme.background(), QGuiApplication::palette().color(QPalette::Window));
    }
#endif

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentText(), theme.accent());
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void windowIconFollowsThemeChanges() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        const QString path = dir.filePath("theme/colors.toml");
        QVERIFY(write(path, "background = #071017\nforeground = #c6dce5\naccent = #54e2ff\n"));
        Theme theme(dir.path());
        auto verifyIcon = [&] {
            const auto image = theme.windowIcon().pixmap(128).toImage();
            QVERIFY(!image.isNull());
            QCOMPARE(image.pixelColor(64, 44), theme.background());
            QCOMPARE(image.pixelColor(64, 32), theme.foreground());
            QCOMPARE(image.pixelColor(64, 90), theme.accent());
            QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
        };
        verifyIcon();
        QVERIFY(write(path, "background = #ffffff\nforeground = #202020\naccent = #4455ff\n"));
        QTRY_COMPARE(theme.accent(), QColor("#4455ff"));
        verifyIcon();
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void bundledCatalogs_data() {
        QTest::addColumn<QString>("locale");
        QTest::addColumn<QString>("settings");
        QTest::addColumn<QString>("invalid");
        QTest::newRow("German") << QString("de-DE") << QString("Einstellungen") << QString("Ungültige Zahl");
        QTest::newRow("French") << QString("fr-FR") << QString("Réglages") << QString("Nombre invalide");
        QTest::newRow("Spanish") << QString("es-ES") << QString("Ajustes") << QString("Número no válido");
    }

    void bundledCatalogs() {
        QFETCH(QString, locale);
        QFETCH(QString, settings);
        QFETCH(QString, invalid);
        const auto catalog = readCatalog(":/i18n/" + locale.section('-', 0, 0) + ".json");
        QCOMPARE(catalog.keys(), readCatalog(":/i18n/en.json").keys());
        QTemporaryDir dir;
        const auto path = dir.filePath("language");
        QVERIFY(write(path, locale.toUtf8() + "\n"));
        Translator translator(path);
        QCOMPARE(translator.translate("Main", "Settings"), settings);
        QCOMPARE(translator.translate("Backend", "Invalid number"), invalid);
        QVERIFY(Backend().decimalComma());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void inspectStoredLevels() {
        Backend b;
        auto push = [&](QString literal) {
            b.press("paste", literal);
            QCOMPARE(b.error(), QString());
        };
        push("1/4_m");
        const auto quantity = b.inspectLevel(1);
        QCOMPARE(quantity["fraction"].toString(), QString("1/4"));
        QCOMPARE(quantity["decimal"].toString(), QString("0.25"));
        QCOMPARE(quantity["unit"].toString(), QString("m"));
        QCOMPARE(quantity["literal"].toString(), QString("1/4_m"));
        push(R"("a.b")");
        QCOMPARE(b.inspectLevel(1)["string"].toString(), QString(R"("a.b")"));
        push("'2+3'");
        QCOMPARE(b.inspectLevel(1)["expression"].toString(), QString("'2+3'"));
        QCOMPARE(b.inspectLevel(1).value("notation").toString(), QString("ALG"));
        push("« 2 sq »");
        QCOMPARE(b.inspectLevel(1)["program"].toString(), b.rows(true).last());
        push("{ }");
        QCOMPARE(b.inspectLevel(1)["list"].toString(), QString("{ }"));
        push("{ 1/2 { #FFh (3,4) } }");
        push("#FFh");
        push("4");
        b.press("stws");
        const auto before = b.saveWithHistory();
        const auto word = b.inspectLevel(1);
        QCOMPARE(word["2"].toString(), QString("#11111111b"));
        QCOMPARE(word["8"].toString(), QString("#377o"));
        QCOMPARE(word["10"].toString(), QString("#255d"));
        QCOMPARE(word["16"].toString(), QString("#FFh"));
        QCOMPARE(word["literal"].toString(), QString("#255d"));
        const auto list = b.inspectLevel(2);
        QCOMPARE(list["count"].toInt(), 2);
        QCOMPARE(list["list"].toString(), QString("1/2\n{ #255d (3,4) }"));
        QCOMPARE(list["literal"].toString(), QString("{ 1/2 { #255d (3,4) } }"));
        QCOMPARE(b.saveWithHistory(), before);
    }

    void inspectComplexLevels() {
        Backend b;
        QVERIFY(b.inspectLevel(1).isEmpty());
        b.press("paste", "(-1,0)");
        QVERIFY(b.inspectLevel(0).isEmpty());
        QCOMPARE(b.inspectLevel(1)["argument"].toString(), QString("180"));
        b.press("rad");
        QCOMPARE(b.inspectLevel(1)["argument"].toString(),
                 QString("3.141592653589793238462643383279502884197169399375105820974944592"));
        b.press("grad");
        b.press("paste", "(0,-2)");
        b.press("paste", "7");
        b.press("polar");
        b.press("3");
        const auto before = b.saveWithHistory();
        QCOMPARE(b.inspectLevel(1)["decimal"].toString(), QString("7"));
        QCOMPARE(b.inspectLevel(2)["argument"].toString(), QString("-100"));
        QCOMPARE(b.inspectLevel(2)["magnitude"].toString(), QString("2"));
        QCOMPARE(b.inspectLevel(3)["literal"].toString(), QString("(-1,0)"));
        QCOMPARE(b.saveWithHistory(), before);
        b.press("clear");
        b.press("paste", "(0,0)");
        QCOMPARE(b.inspectLevel(1)["magnitude"].toString(), QString("0"));
        QCOMPARE(b.inspectLevel(1)["argumentError"].toString(), QString("Undefined result"));
        b.press("paste", "(9e10000,9e10000)");
        const auto large = b.inspectLevel(1);
        QCOMPARE(large["magnitudeError"].toString(), QString("Numeric overflow"));
        QCOMPARE(large["argument"].toString(), QString("50"));
        QCOMPARE(large["literal"].toString(), QString("(9e10000,9e10000)"));
        QVERIFY(b.error().isEmpty());
    }

    void desktopComplexRows() {
        Backend b;
        CalculatorView view(b);
        b.configure("separator", 1);
        b.press("paste", "(1.25,-2.75)");
        const auto before = b.saveWithHistory();
        QCOMPARE(view.display()["rows"].toStringList(), QStringList{"(1,25;-2,75)"});
        QCOMPARE(b.rows(), QStringList{"(1.25,-2.75)"});
        QVERIFY(!b.display().contains("complexRows"));
        QCOMPARE(b.press("copy").copyText, QString("(1.25,-2.75)"));
        QCOMPARE(b.saveWithHistory(), before);
        b.press("polar");
        QVERIFY(view.display()["rows"].toStringList().last().contains(" ∠ -65,"));
        b.press("paste", "(0,0)");
        QCOMPARE(view.display()["rows"].toStringList().last(), QString("0 ∠ —"));
        b.press("paste", "(9e10000,9e10000)");
        QCOMPARE(view.display()["rows"].toStringList().last(), QString("(9e10000;9e10000)"));
        b.press("rect");
        b.press("paste", "(12345678901234567,-98765432101234567)");
        b.configure("notation", 1);
        const auto variants = view.display()["complexRows"].toMap()["3"].toStringList();
        QCOMPARE(variants.first(), QString("(12345678901234567,00;-98765432101234567,00)"));
        QVERIFY(variants.last().size() < 20);
        QCOMPARE(b.press("copy").copyText, QString("(12345678901234567,-98765432101234567)"));
    }

    void cancelEntry() {
        Backend b;
        for (auto key : {"3", "enter", "4", "+"}) b.press(key);
        const auto before = b.saveWithHistory();
        for (auto key : {"1", "space", "2", "left", "cancel"}) b.press(key);
        QVERIFY(b.editing());
        b.press("cancel");
        QCOMPARE(b.saveWithHistory(), before);
        b.press("cancel");
        QCOMPARE(b.saveWithHistory(), before);
        b.press("2");
        b.press("rad");
        b.press("cancel");
        QVERIFY(!b.editing());
        QVERIFY(!b.degrees());
    }

    void frontendContract() {
        Backend a, b;
        const auto initial = a.display();
        QSignalSpy updates(&a, &Backend::changed);
        QVERIFY(!a.press("left").stackAction);
        QCOMPARE(updates.size(), 1);
        const auto shifted = a.display();
        QCOMPARE(shifted["commands"].toMap()["A"].toString(), QString("stoA"));
        QCOMPARE(shifted["commands"].toMap()["sqrt"].toString(), QString("square"));
        QCOMPARE(b.display(), initial);
        a.press("cancel");
        QCOMPARE(a.display(), initial);

        for (auto key : {"3", "enter", "4", "+", "left", "sqrt", "left", "A"}) a.press(key);
        const auto snapshot = a.display();
        QVERIFY(snapshot["rows"].toStringList().isEmpty());
        QCOMPARE(snapshot["depth"].toInt(), 0);
        QVERIFY(!snapshot["editing"].toBool());
        QVERIFY(snapshot["canUndo"].toBool());
        a.press("clear");
        a.press("A");
        a.press("second");
        QCOMPARE(a.display()["commands"].toMap()["A"].toString(), QString("copy"));
        const auto copied = a.press("A").copyText;
        QCOMPARE(copied, QString("49"));
        b.press("second");
        b.press("B", copied);
        QVERIFY(b.press("sqrt").stackAction);
        QCOMPARE(b.display()["rows"].toStringList(), QStringList{"7"});
        QCOMPARE(a.display()["rows"], QVariant(QStringList{"49"}));

        a.press("0");
        QVERIFY(a.display()["editing"].toBool());
        a.press("/");
        QCOMPARE(a.display()["error"].toString(), QString("Division by zero"));
        a.press("undo");
        QVERIFY(a.display()["canRedo"].toBool());
        QVERIFY(a.display()["error"].toString().isEmpty());
        a.press("right");
        a.press("enter");
        QCOMPARE(a.display()["left"].toMap()["sin"].toString(), QString("asinh"));
        a.press("menu");
        QVERIFY(!a.display()["hyperbolic"].toBool());
        a.press("second");
        a.press("second");
        QVERIFY(!a.display()["second"].toBool());
    }

    void matrixDraft() {
        Backend b;
        CalculatorView view(b);
        auto &grid = *view.draft();
        QVERIFY(view.beginArray("edit").isEmpty());
        b.press("paste", "9");
        b.press("square");
        const auto before = b.saveWithHistory();
        QCOMPARE(view.beginArray("matrix"), "matrix");
        auto paste = [&](QString text) {
            QGuiApplication::clipboard()->setText(text);
            return grid.paste(0, 0, false);
        };
        QCOMPARE(paste("1/3\t−2,5\r\n3\t4\r\n"), QString());
        const auto literal = grid.literal(false);
        QCOMPARE(literal, "[[1/3 -2.5][3 4]]");
        QCOMPARE(paste("1\t2\n3"), "Invalid array dimensions");
        QCOMPARE(paste("1\t2\n3\t"), "Invalid cell (2, 2)");
        QCOMPARE(paste("1\t2\n3\t4_m"), "Invalid cell (2, 2)");
        QCOMPARE(paste(QString("1\n").repeated(1025)), "Invalid array dimensions");
        QCOMPARE(grid.literal(false), literal);
        QCOMPARE(b.saveWithHistory(), before);
        QVERIFY(!grid.store(0, 0, "1/0"));
        QCOMPARE(view.submitArray(), QString());
        QCOMPARE(b.rows(true).last(), literal);
        QCOMPARE(view.beginArray("edit"), "matrix");
        QVERIFY(grid.change(0, 0, true, true));
        QVERIFY(grid.change(0, 0, false, false));
        QVERIFY(!grid.change(0, 0, false, false));
        QCOMPARE(view.submitArray(), QString());
        QCOMPARE(b.rows(true), QStringList({"81", "[[-2.5][0][4]]"}));
        b.press("undo");
        QCOMPARE(b.rows(true).last(), literal);
        b.press("redo");
        b.press("lastx");
        QCOMPARE(b.rows(true).last(), "9");
        b.press("replaceArray", "[0]");
        QCOMPARE(b.error(), "Invalid array");
        b.press("clear");
        b.press("paste", "[1 2]");
        QCOMPARE(view.beginArray("edit"), "vector");
        QGuiApplication::clipboard()->setText("1\n2");
        QCOMPARE(grid.paste(0, 0, true), "Invalid array dimensions");
        QVERIFY(grid.store(0, 1, "1/7"));
        QCOMPARE(view.submitArray(), QString());
        QCOMPARE(b.rows(true).last(), "[1 1/7]");
        b.press("3");
        QVERIFY(view.beginArray("edit").isEmpty());
        QCOMPARE(view.beginArray("vector"), "vector");
        QCOMPARE(view.submitArray(), QString());
        QCOMPARE(b.rows(true), QStringList({"[1 1/7]", "3", "[0]"}));
        b.press("undo");
        QVERIFY(b.editing());
    }

    void statisticsDraft() {
        Backend b;
        CalculatorView view(b);
        auto &draft = *view.draft();
        b.press("paste", "π/2");
        b.press("sig+");
        b.press("paste", "1/3");
        b.press("sig+");
        b.press("7");
        const auto before = b.save();
        QCOMPARE(view.beginArray("statistics"), "matrix");
        QCOMPARE(draft.cell(1, 0), "1/3");
        QCOMPARE(view.submitArray(), QString());
        QCOMPARE(b.save(), before);
        QVERIFY(draft.store(1, 0, "4/2"));
        const auto depth = b.undoDepth();
        QCOMPARE(view.submitArray(), QString());
        QCOMPARE(b.undoDepth(), depth + 1);
        QVERIFY(b.editing());
        Backend restored;
        QVERIFY(restored.restore(b.save()));
        restored.press("clear");
        restored.press("sig-");
        QCOMPARE(restored.press("copy").copyText, "2");
        restored.press("sig-");
        QCOMPARE(restored.press("copy").copyText, "π/2");
        b.press("undo");
        QCOMPARE(b.save(), before);
        b.press("replaceStatistics", "[1 2]");
        QCOMPARE(b.error(), "Invalid array");
        QCOMPARE(b.save(), before);
        view.selectColumn(true, 0);
        QCOMPARE(b.error(), "Invalid array index");
        QCOMPARE(b.save(), before);
        QGuiApplication::clipboard()->setText("1,2\n3,");
        QCOMPARE(draft.paste(0, 0, false, true), "Invalid cell (2, 2)");
        QCOMPARE(draft.columnCount(), 1);
        QGuiApplication::clipboard()->setText("\"1/3\",2\r\n4,5\r\n");
        QCOMPARE(draft.paste(0, 0, false, true), QString());
        draft.copyGrid(false);
        QCOMPARE(QGuiApplication::clipboard()->text(), "1/3\t2\n4\t5");
        QCOMPARE(view.submitArray(), QString());
        view.selectColumn(false, 1);
        view.selectColumn(true, 2);
        view.press("pwrfit");
        view.press("bestfit");
        QVERIFY(b.editing());
        QCOMPARE(view.display()["xColumn"].toInt(), 2);
        QCOMPARE(view.display()["yColumn"].toInt(), 1);
        b.press("clear");
        b.press("paste", "5");
        for (int i = 1; i < 100; ++i) b.press("enter");
        QCOMPARE(view.beginArray("statistics"), "matrix");
        QVERIFY(draft.store(1, 0, "7/9"));
        QCOMPARE(view.submitArray(), QString());
        QCOMPARE(b.rows().size(), 100);
        b.press("clear");
        b.press("rclsig");
        QCOMPARE(b.press("copy").copyText, "[[1/3 2][7/9 5]]");
    }

    void foldableWindow() {
        QTemporaryDir dir;
        Translator translator(dir.filePath("language"));
        Theme theme(dir.path());
        Backend backend;
        CalculatorView calculator(backend);
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("calculator", &calculator);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *stack = item(window->contentItem(), "stackPanel");
        auto *keypad = item(window->contentItem(), "keypadPanel");
        QVERIFY(stack && keypad);
        auto *levels = item(stack, "stack");
        QVERIFY(levels);
        auto bounds = [](QQuickItem *panel) { return panel->mapRectToScene(panel->boundingRect()); };
        auto tap = [&](const QString &name) {
            auto *key = item(keypad, name);
            QVERIFY(key);
            QTest::mouseClick(window, Qt::LeftButton, {}, key->mapToScene(key->boundingRect().center()).toPoint());
        };

        window->resize(364, 660);
        QTRY_VERIFY(bounds(stack).bottom() < bounds(keypad).top());
        QCOMPARE(bounds(stack).left(), bounds(keypad).left());
        tap("3");
        tap("enter");

        window->resize(910, 660);
        QVERIFY(window->setProperty("displayFold", QRectF(435, 0, 40, 660)));
        QTRY_VERIFY(bounds(stack).right() < 435 && bounds(keypad).left() > 475);
        QTRY_COMPARE(bounds(keypad).top(), bounds(stack).top());
        QTRY_COMPARE(bounds(keypad).bottom(), bounds(stack).bottom());
        QCOMPARE(levels->property("rowScale").toReal(), 2 * window->property("uiScale").toReal());
        QCOMPARE(levels->property("capacity").toInt(),
                 int(levels->property("availableHeight").toReal() /
                     (2 * window->property("stackRowHeight").toReal() * window->property("uiScale").toReal())));
        tap("4");

        window->resize(650, 930);
        QVERIFY(window->setProperty("displayFold", QRectF(0, 445, 650, 40)));
        QTRY_VERIFY(bounds(stack).bottom() < 445 && bounds(keypad).top() > 485);
        QTRY_COMPARE(window->height() - bounds(keypad).bottom(), bounds(stack).top());
        QCOMPARE(levels->property("rowScale").toReal(), window->property("uiScale").toReal());
        tap("+");
        QCOMPARE(backend.rows(), QStringList{"7"});

        window->resize(364, 660);
        QVERIFY(window->setProperty("displayFold", QRectF()));
        QTRY_VERIFY(bounds(stack).bottom() < bounds(keypad).top());
        QCOMPARE(bounds(stack).left(), bounds(keypad).left());
        QCOMPARE(backend.rows(), QStringList{"7"});
    }

    void matrixWindow_data() {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<bool>("light");
        QTest::newRow("default") << QSize(416, 620) << false;
        QTest::newRow("minimum") << QSize(292, 440) << true;
        QTest::newRow("tall") << QSize(416, 900) << false;
    }

    void matrixWindow() {
        QFETCH(QSize, size);
        QFETCH(bool, light);
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkdir("theme"));
        if (light) {
            QVERIFY(write(dir.filePath("theme/colors.toml"), "mode = \"light\"\nbackground = \"#ffffff\"\nforeground = \"#111111\"\n"));
            QVERIFY(write(dir.filePath("language"), "de-DE\n"));
        }
        Translator translator(dir.filePath("language"));
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        QCOMPARE(theme.light(), light);
        // DesktopSession restores before QML measures the bottom-up list.
        Backend previous;
        for (int i = 0; i < 30; ++i) previous.press("paste", QString::number(i));
        const QString wide = "[[1234567890 1234567890 1234567890][1234567890 1234567890 1234567890]]";
        previous.press("paste", wide);
        Backend b;
        QVERIFY(b.restore(previous.saveWithHistory()));
        CalculatorView calculator(b);
        QQmlApplicationEngine engine;
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("calculator", &calculator);
        engine.setInitialProperties({{"restoredSize", size}});
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QCOMPARE(window->size(), size);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        auto *stack = item(window->contentItem(), "stack");
        QVERIFY(stack);
        QTRY_VERIFY(item(stack, "stack-value-0"));
        auto *x = item(stack, "stack-value-0");
        auto *label = item(stack, "stack-label-0");
        QVERIFY(label);
        // HP 48G User's Guide flag −52 (PDF p. 471). The GX ROM
        // previews up to four lines at level 1 and one elsewhere.
        QTRY_COMPARE(x->property("text").toString().count('\n'), 1);
        QVERIFY(x->property("text").toString().contains("1234567890"));
        QVERIFY(x->property("text").toString().contains("…"));
        QCOMPARE(label->property("text").toString(), "X 1");
        QTRY_VERIFY(x->property("contentWidth").toReal() <= x->width() + 1);
        QVERIFY(label->x() + label->width() < x->x());
        QTRY_VERIFY(qAbs(x->mapToItem(stack, QPointF(0, x->height())).y() - stack->height()) < 1);
        QVERIFY(qAbs(x->height() - 2 * stack->property("rowHeight").toReal()) < 1);
        QCOMPARE(b.press("copy").copyText, wide);
        const auto history = b.saveWithHistory();
        auto *menu = window->findChild<QObject *>("settings");
        QVERIFY(menu);
        auto *content = menu->property("contentItem").value<QQuickItem *>();
        auto *field = item(content, "matrixInput");
        auto *table = item(content, "matrixTable");
        QVERIFY(field && table);
        auto click = [&](const QString &name) {
            QSignalSpy frame(window, &QQuickWindow::frameSwapped);
            window->update();
            QVERIFY(frame.wait());
            auto *button = item(content, name);
            QVERIFY2(button && button->isVisible(), qPrintable(name));
            const auto point = button->mapToScene(button->boundingRect().center()).toPoint();
            QVERIFY(QRect(QPoint(), size).contains(point));
            QTest::mouseClick(window, Qt::LeftButton, {}, point);
        };
        QTest::keyClick(window, Qt::Key_F7);
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(menu->property("page").toString(), "matrix");
        click("matrix-multiline");
        QTRY_COMPARE(stack->property("topLines").toInt(), 1);
        QVERIFY(!x->property("text").toString().contains('\n'));
        click("matrix-multiline");
        QTRY_COMPARE(stack->property("topLines").toInt(), 2);
        QCOMPARE(b.saveWithHistory(), history);
        b.press("clear");
        click("matrix-matrix");
        QTRY_VERIFY(field->hasActiveFocus());
        QTRY_VERIFY(table->height() > 45);
        QTest::keyClick(window, Qt::Key_1);
        click("matrix-addCol");
        click("matrix-key-2");
        const auto compactHeight = table->height();
        click("matrix-keypad");
        QTRY_VERIFY(table->height() > compactHeight + 80);
        click("matrix-addRow");
        QTest::keyClick(window, Qt::Key_Left);
        QTest::keyClick(window, Qt::Key_3);
        QTest::keyClick(window, Qt::Key_Tab);
        QTest::keyClick(window, Qt::Key_4);
        click("matrix-ok");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.rows(true), QStringList{"[[1 2][3 4]]"});
        QTRY_COMPARE(item(stack, "stack-value-0")->property("text").toString(), "[[1 2] \n [3 4]]");
        QTest::keyClick(window, Qt::Key_F7);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_E);
        QGuiApplication::clipboard()->setText("(1.25,-2)");
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(field->property("text").toString(), "(1.25,-2)");
        click("matrix-ok");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.rows(true).last(), "[[(1.25,-2) (2,0)][(3,0) (4,0)]]");
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        const auto before = b.saveWithHistory();
        QTest::keyClick(window, Qt::Key_F7);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_E);
        QTRY_VERIFY(field->hasActiveFocus());
        QCOMPARE(field->property("text").toString(), "1");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(field->property("text").toString(), "2");
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(field->property("text").toString(), "4");
        QTest::keyClick(window, Qt::Key_Minus);
        click("matrix-ok");
        QTRY_VERIFY(item(content, "matrixError")->isVisible());
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QCOMPARE(field->property("text").toString(), "4");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_COMPARE(menu->property("page").toString(), "matrix");
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.saveWithHistory(), before);
        QTest::keyClick(window, Qt::Key_F12);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_F12);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_F12);
        QTRY_VERIFY(menu->property("opened").toBool());
        click("option-matrix");
        click("matrix-edit");
        QGuiApplication::clipboard()->setText(QString("1/3\t2\t3\t4\t5\n").repeated(24));
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(table->property("rows").toInt(), 24);
        for (int i = 0; i < 23; ++i) QTest::keyClick(window, Qt::Key_Down);
        for (int i = 0; i < 4; ++i) QTest::keyClick(window, Qt::Key_Right);
        QTRY_VERIFY(table->property("contentY").toReal() > 0);
        QTRY_VERIFY(table->property("contentX").toReal() > 0);
        QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.inspectLevel(1)["dimensions"].toString(), "24 × 5");
        QTRY_COMPARE(stack->property("topLines").toInt(), 4);
        auto *expanded = item(stack, "stack-value-0");
        QVERIFY(expanded);
        QTRY_COMPARE(expanded->property("text").toString().count('\n'), 3);
        QVERIFY(expanded->property("text").toString().endsWith("…"));
        QTRY_VERIFY(qAbs(expanded->mapToItem(stack, QPointF(0, expanded->height())).y() - stack->height()) < 1);
        QTest::keyClick(window, Qt::Key_7);
        QTRY_COMPARE(stack->property("topLines").toInt(), 1);
        auto *previousLevel = item(stack, "stack-value-1");
        QVERIFY(previousLevel);
        QTRY_VERIFY(!previousLevel->property("text").toString().contains('\n'));
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(stack->property("topLines").toInt(), 4);
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(b.rows(true), QStringList{"[[1 2][3 4]]"});
        QTest::keyClick(window, Qt::Key_F7);
        QTRY_VERIFY(menu->property("opened").toBool());
        for (auto op : {"rank", "cond", "rref"}) {
            click(QString("matrix-") + op);
            QTRY_VERIFY(!menu->property("visible").toBool());
            const QString expected = QString(op) == "rank" ? "2" : QString(op) == "cond" ? "21" : "[[1 0][0 1]]";
            QCOMPARE(b.rows(true), QStringList{expected});
            QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
            QTest::keyClick(window, Qt::Key_F7);
            QTRY_VERIFY(menu->property("opened").toBool());
        }
        for (auto op : {"schur", "egv", "egvl"}) {
            click(QString("matrix-") + op);
            QTRY_VERIFY(!menu->property("visible").toBool());
            QCOMPARE(b.rows().size(), QString(op) == "egvl" ? 1 : 2);
            QCOMPARE(b.rows(true).last().startsWith("[["), QString(op) == "schur");
            QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
            QTest::keyClick(window, Qt::Key_F7);
            QTRY_VERIFY(menu->property("opened").toBool());
        }
        for (auto op : {"svl", "svd"}) {
            click(QString("matrix-") + op);
            QTRY_VERIFY(!menu->property("visible").toBool());
            QCOMPARE(b.rows().size(), QString(op) == "svd" ? 3 : 1);
            QCOMPARE(b.rows().last(), light ? "[5,464985704 0,3659661906]" : "[5.464985704 0.3659661906]");
            QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
            QTest::keyClick(window, Qt::Key_F7);
            QTRY_VERIFY(menu->property("opened").toBool());
        }
        for (auto op : {"lu", "lq", "qr"}) {
            click(QString("matrix-") + op);
            QTRY_VERIFY(!menu->property("visible").toBool());
            QCOMPARE(b.rows().size(), 3);
            QCOMPARE(b.rows().last(), "[[0 1][1 0]]");
            QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
            QTest::keyClick(window, Qt::Key_F7);
            QTRY_VERIFY(menu->property("opened").toBool());
        }
        click("matrix-det");
        QTRY_COMPARE(b.rows(true), QStringList{"-2"});
        QTRY_VERIFY(!menu->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_F7);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_V);
        QTRY_VERIFY(field->hasActiveFocus());
        QGuiApplication::clipboard()->setText("1/2\t2\t3");
        click("matrix-paste");
        QTRY_VERIFY(item(content, "matrix-cell-0-1"));
        click("matrix-cell-0-1");
        QTRY_COMPARE(field->property("text").toString(), "2");
        click("matrix-dropCol");
        click("matrix-ok");
        QTRY_COMPARE(b.rows(true).last(), "[1/2 3]");
        QTRY_VERIFY(!menu->property("visible").toBool());
        b.press("paste", "[3 4]");
        QTest::keyClick(window, Qt::Key_F7);
        QTRY_VERIFY(menu->property("opened").toBool());
        auto *lsq = item(content, "matrix-lsq");
        auto *svl = item(content, "matrix-svl");
        auto *svd = item(content, "matrix-svd");
        QVERIFY(lsq && svl && svd);
        QCOMPARE(lsq->y(), svl->y());
        QCOMPARE(svl->y(), svd->y());
        QVERIFY(lsq->x() < svl->x() && svl->x() < svd->x());
        QVERIFY(qAbs(svd->width() - svl->width()) <= 1);
        click("matrix-abs");
        QTRY_COMPARE(b.rows(true).last(), "5");
        QTRY_VERIFY(!menu->property("visible").toBool());
        // F8 uses the same detached writer. A cancelled edit never touches
        // the stack, observations, selected columns, model or undo timeline.
        const auto original = b.saveWithHistory();
        const auto originalStack = b.rows(true);
        QTest::keyClick(window, Qt::Key_F8);
        QTRY_VERIFY(menu->property("opened").toBool());
        click("stat-edit");
        QTRY_VERIFY(field->hasActiveFocus());
        click("matrix-key-8");
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(menu->property("page").toString(), "writer");
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QTRY_COMPARE(menu->property("page").toString(), "statistics");
        QCOMPARE(b.saveWithHistory(), original);
        QTest::keyClick(window, Qt::Key_E);
        QTRY_VERIFY(field->hasActiveFocus());
        click("matrix-format");
        QGuiApplication::clipboard()->setText("1,9,3\n2,8,12\n3,7,27");
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(calculator.draft()->rowCount(), 3);
        click("matrix-copy");
        QCOMPARE(QGuiApplication::clipboard()->text(), "1,9,3\n2,8,12\n3,7,27");
        click("matrix-format");
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), "1\t9\t3\n2\t8\t12\n3\t7\t27");
        QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE(menu->property("page").toString(), "statistics");
        QCOMPARE(b.rows(true), originalStack);
        QCOMPARE(calculator.display()["statColumns"].toInt(), 3);
        click("stat-mean");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.rows(true).last(), "[2 8 14]");
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(calculator.display()["observations"].toInt(), 0);
        b.press("redo");
        QTest::keyClick(window, Qt::Key_F8);
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(item(content, "stat-dimensions")->property("text").toString(), "ΣDAT   3 × 3");
        click("stat-regression");
        click("stat-edit");
        click("settings-back");
        QTRY_COMPARE(menu->property("page").toString(), "statistics");
        click("stat-edit");
        click("matrix-ok");
        QTRY_COMPARE(menu->property("page").toString(), "statistics");
        // The column controls, model grid and prediction keys share two columns.
        auto *leftModel = item(content, "stat-linfit");
        auto *rightModel = item(content, "stat-logfit");
        QVERIFY(leftModel && rightModel);
        QTRY_VERIFY(leftModel->isVisible() && leftModel->width() > 0);
        // Wait for the reopened popup to finish positioning and laying out its grid.
        QSignalSpy regressionFrame(window, &QQuickWindow::frameSwapped);
        window->update();
        QVERIFY(regressionFrame.wait());
        const auto modelRect = leftModel->mapRectToScene(leftModel->boundingRect());
        const auto secondRect = rightModel->mapRectToScene(rightModel->boundingRect());
        QVERIFY(modelRect.right() < secondRect.left());
        QVERIFY(qAbs(modelRect.width() - secondRect.width()) <= 1);
        for (const auto &name : {"stat-expfit", "stat-predx", "stat-pwrfit", "stat-predy"}) {
            auto *button = item(content, name);
            QVERIFY(button && button->isVisible());
            const auto rect = button->mapRectToScene(button->boundingRect());
            const auto target = rect.center().x() < size.width() / 2 ? modelRect : secondRect;
            QVERIFY(qAbs(rect.left() - target.left()) <= 1);
            QVERIFY(qAbs(rect.right() - target.right()) <= 1);
            QVERIFY(rect.top() > modelRect.bottom() && rect.bottom() < size.height());
        }
        click("stat-xcol-plus");
        click("stat-xcol-minus");
        click("stat-ycol-plus");
        click("stat-logfit");
        QCOMPARE(calculator.display()["fitModel"].toString(), "logfit");
        click("stat-bestfit");
        QCOMPARE(calculator.display()["fitModel"].toString(), "pwrfit");
        click("stat-lr");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.rows(true), originalStack + QStringList({"3", "2"}));
        QTest::keyClick(window, Qt::Key_4);
        QTest::keyClick(window, Qt::Key_F8);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_R);
        click("stat-predy");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.rows(true).last(), "48");
        QTest::keyClick(window, Qt::Key_F8);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_R);
        QTest::keyClick(window, Qt::Key_D);
        click("stat-median");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.rows(true).last(), "[2 8 12]");
        QCOMPARE(warnings.size(), 0);
    }

    void recallDesktopResults() {
        Backend b;
        CalculatorView view(b);
        b.press("paste", "1/3");
        b.press("paste", "1/3");
        view.press("+");
        const auto fraction = b.press("copy").copyText;
        QCOMPARE(fraction, QString("2/3"));
        b.press("paste", "[[1/3 2][3 4]]");
        view.press("trn");
        const auto matrix = b.press("copy").copyText;
        view.press("random");
        const auto draw = b.press("copy").copyText;
        view.press("clear");
        view.press("7");
        const auto before = b.save();
        QVERIFY(view.recallResult("1"));
        QCOMPARE(b.press("copy").copyText, fraction);
        view.press("undo");
        QCOMPARE(b.save(), before);
        QVERIFY(view.recallResult("2"));
        QCOMPARE(b.press("copy").copyText, matrix);
        QCOMPARE(view.inspectResult("2").value("literal").toString(), matrix);
        QCOMPARE(view.inspection()->rowCount(), 2);
        QVERIFY(view.recallResult("3"));
        QCOMPARE(b.press("copy").copyText, draw);
        QCOMPARE(b.results().size(), 3);
        const auto history = b.saveWithHistory();
        QVERIFY(!view.recallResult("999"));
        QCOMPARE(b.saveWithHistory(), history);
        view.press("clear");
        b.press("clipboardPaste", QString("1 ").repeated(100));
        const auto full = b.saveWithHistory();
        QVERIFY(!view.recallResult("1"));
        QCOMPARE(b.error(), QString("Stack full"));
        QCOMPARE(b.saveWithHistory(), full);
    }

    void desktopTypedHistory() {
        Backend b;
        CalculatorView view(b);
        b.press("paste", "32_degF");
        view.press("unit:degC");
        b.press("paste", "(2,3)");
        view.press("conj");
        b.press("paste", "[1 2 3]");
        view.press("neg");
        b.press("paste", "255");
        view.press("r2b");
        const auto values = b.results(true);
        QCOMPARE(values.size(), 4);
        QCOMPARE(values.at(0).value, QString("0_degC"));
        QCOMPARE(values.at(1).value, QString("(2,-3)"));
        QCOMPARE(values.at(2).value, QString("[-1 -2 -3]"));
        QVERIFY(values.at(3).value.startsWith('#'));
        view.press("clear");
        Backend reopened;
        QVERIFY(reopened.restore(b.saveWithHistory()));
        CalculatorView restored(reopened);
        for (const auto &row : values) {
            QVERIFY(restored.recallResult(QString::number(row.number)));
            QCOMPARE(reopened.press("copy").copyText, row.value);
        }
        QCOMPARE(reopened.results().size(), 4);
    }

    void duplicateVisibleStackValues() {
        QTemporaryDir dir;
        Translator translator(dir.filePath("language"));
        Theme theme(dir.path());
        Backend b;
        CalculatorView view(b);
        QQmlApplicationEngine engine;
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("calculator", &view);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        auto *stack = item(window->contentItem(), "stack");
        QVERIFY(stack);
        // Growing the model beyond the visible levels recreates the clicked row.
        const int levels = stack->property("levels").toInt();
        for (int i = 1; i <= levels; ++i) b.press("paste", QString::number(i));
        for (int index : {1, 2, 0, 3}) {
            QSignalSpy frame(window, &QQuickWindow::frameSwapped);
            window->update();
            QVERIFY(frame.wait());
            auto *row = item(stack, QString("stack-value-%1").arg(index));
            QVERIFY(row);
            const auto before = b.rows(true);
            QTest::mouseClick(window, Qt::LeftButton, {}, row->mapToScene(row->boundingRect().center()).toPoint());
            QCOMPARE(b.rows(true).size(), before.size() + 1);
            QCOMPARE(b.rows(true).last(), before.at(before.size() - 1 - index));
            QCOMPARE(warnings.size(), 0);
        }
    }

    void historyBrowser_data() {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<bool>("light");
        QTest::newRow("minimum") << QSize(292, 440) << true;
        QTest::newRow("default") << QSize(416, 620) << false;
        QTest::newRow("tall") << QSize(416, 900) << false;
    }

    void variableKeys_data() { historyBrowser_data(); }
    void variableKeys() { browserWindow(false, true); }

    void variablesBrowser_data() { historyBrowser_data(); }

    void variablesBrowser() { browserWindow(true); }
    void historyBrowser() { browserWindow(false); }

private:
    void browserWindow(bool variables, bool inlineKeys = false) {
        QFETCH(QSize, size);
        QFETCH(bool, light);
        QTemporaryDir dir;
        if (light) {
            QVERIFY(QDir(dir.path()).mkdir("theme"));
            QVERIFY(write(dir.filePath("theme/colors.toml"), "mode = \"light\"\nbackground = \"#ffffff\"\nforeground = \"#111111\"\n"));
        }
        Translator translator(dir.filePath("language"));
        Theme theme(dir.path());
        QCOMPARE(theme.light(), light);
        Backend b;
        CalculatorView view(b);
        if (inlineKeys) {
            for (auto pair : {"cost 18", "dist 12", "rate 0.05", "tax 0.08", "total 25", "width 3", "year 2026"}) {
                b.press("paste", QString(pair).section(' ', 1));
                b.press("sto", QString(pair).section(' ', 0, 0));
            }
            b.press("paste", "17");
            b.press("paste", "42");
            b.press("paste", "6.25");
        } else if (variables) {
            for (auto name : {"zebra", "alpha"}) {
                b.press("paste", "1/3_m");
                b.press("sto", name);
            }
        } else {
            for (auto key : {"2", "sqrt", "3", "enter", "4", "*", "clear"}) view.press(key);
        }
        QQmlApplicationEngine engine;
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("calculator", &view);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(size);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        auto *menu = window->findChild<QObject *>("settings");
        QVERIFY(menu);
        auto *content = menu->property("contentItem").value<QQuickItem *>();
        auto *search = item(content, "historySearch");
        auto *list = item(content, "historyList");
        QVERIFY(search && list);
        auto click = [&](QQuickItem *button) {
            // Switching between history and inspection resizes the popup.
            QSignalSpy frame(window, &QQuickWindow::frameSwapped);
            window->update();
            QVERIFY(frame.wait());
            QVERIFY(button && button->isVisible());
            const auto point = button->mapToScene(button->boundingRect().center()).toPoint();
            QVERIFY(QRect(QPoint(), window->size()).contains(point));
            QTest::mouseClick(window, Qt::LeftButton, {}, point);
        };
        if (inlineKeys) {
            auto key = [&](Qt::Key k, Qt::KeyboardModifiers mods = {}) { QTest::keyClick(window, k, mods); };
            auto *root = window->contentItem();
            auto *input = item(root, "variableInput");
            auto *matches = item(root, "variableMatches");
            auto *levelList = item(root, "stack");
            QVERIFY(input && matches && levelList);
            const auto levels = levelList->property("levels");
            auto *sto = item(root, "legend-0-left");
            auto *rcl = item(root, "legend-0-right");
            QVERIFY(sto && sto->isVisible() && rcl && rcl->isVisible());
            QCOMPARE(sto->property("text").toString(), QString("STO"));
            QCOMPARE(rcl->property("text").toString(), QString("RCL"));
            auto faceOpacity = [&](const QString &id) {
                auto *button = item(root, id);
                auto *face = button ? button->property("contentItem").value<QQuickItem *>() : nullptr;
                return face ? face->opacity() : -1.0;
            };
            key(Qt::Key_Left);
            QCOMPARE(faceOpacity("space"), 0.5);
            QCOMPARE(faceOpacity("."), 0.5);
            QCOMPARE(faceOpacity("menu"), 0.5);
            QCOMPARE(faceOpacity("0"), 0.5);
            key(Qt::Key_Right);
            QCOMPARE(faceOpacity("space"), 1.0);
            QCOMPARE(faceOpacity("."), 0.5);
            QCOMPARE(faceOpacity("menu"), 1.0);
            QCOMPARE(faceOpacity("0"), 0.5);
            key(Qt::Key_Right);
            QCOMPARE(faceOpacity("menu"), 1.0);
            QCOMPARE(faceOpacity("0"), 1.0);
            QVERIFY(view.storeVariable("mau").isEmpty());
            auto recallMau = [&] {
                QTRY_VERIFY(input->hasActiveFocus());
                for (auto k : {Qt::Key_M, Qt::Key_A, Qt::Key_U}) key(k);
                QCOMPARE(input->property("text").toString(), QString("mau"));
                QTRY_COMPARE(matches->property("count").toInt(), 1);
                auto expected = b.rows();
                expected.append("6.25");
                key(Qt::Key_Return);
                QTRY_VERIFY(!input->isVisible());
                QCOMPARE(b.rows(), expected);
                QTRY_COMPARE(item(root, "stackDepth")->property("text").toInt(), expected.size());
                QTRY_VERIFY(item(levelList, "stack-value-0"));
                auto *x = item(levelList, "stack-value-0");
                QCOMPARE(x->property("text").toString(), QString("6.25"));
                QTRY_VERIFY(levelList->contains(x->mapToItem(levelList, x->boundingRect().center())));
            };
            click(item(root, "right"));
            click(item(root, "0"));
            recallMau();
            key(Qt::Key_R, Qt::ControlModifier);
            recallMau();
            view.press("clear");
            key(Qt::Key_R, Qt::ControlModifier);
            recallMau();
            for (int n = 0; n < 20; ++n) b.press("paste", QString::number(n));
            QVERIFY(QMetaObject::invokeMethod(levelList, "positionViewAtEnd"));
            key(Qt::Key_R, Qt::ControlModifier);
            recallMau();
            view.press("clear");
            for (auto value : {"17", "42", "6.25"}) b.press("paste", value);
            QVERIFY(view.deleteVariable("mau"));
            click(item(root, "left"));
            click(item(root, "0"));
            QTRY_VERIFY(input->hasActiveFocus());
            for (auto k : {Qt::Key_R, Qt::Key_A, Qt::Key_D, Qt::Key_I, Qt::Key_U, Qt::Key_S}) key(k);
            QCOMPARE(input->property("text").toString(), QString("radius"));
            key(Qt::Key_Return);
            QTRY_VERIFY(!input->isVisible());
            QCOMPARE(b.variables().value("radius").toString(), QString("6.25"));
            QCOMPARE(b.rows(), QStringList({"17", "42"}));
            key(Qt::Key_R, Qt::ControlModifier);
            QTRY_VERIFY(input->hasActiveFocus());
            key(Qt::Key_R);
            key(Qt::Key_A);
            QTRY_COMPARE(matches->property("count").toInt(), 2);
            key(Qt::Key_Down);
            key(Qt::Key_Tab);
            QCOMPARE(input->property("text").toString(), QString("radius"));
            key(Qt::Key_Escape);
            QTRY_VERIFY(!input->isVisible());
            QCOMPARE(b.rows().size(), 2);
            key(Qt::Key_Left);
            key(Qt::Key_F12);
            auto label = [&](const QString &id) {
                auto *button = item(root, id);
                return button ? button->property("text").toString() : QString();
            };
            QTRY_COMPARE(label("C"), QString("radius"));
            QCOMPARE(label("F"), QString("NXT"));
            QCOMPARE(levelList->property("levels"), levels);
            key(Qt::Key_F);
            QCOMPARE(label("A"), QString("total"));
            click(item(root, "F"));
            key(Qt::Key_C);
            QCOMPARE(b.press("copy").copyText, QString("6.25"));
            click(item(root, "C"));
            key(Qt::Key_Asterisk);
            QCOMPARE(b.press("copy").copyText, QString("39.0625"));
            key(Qt::Key_Left);
            key(Qt::Key_C);
            QTRY_VERIFY(input->hasActiveFocus());
            QCOMPARE(b.variables().value("radius").toString(), QString("6.25"));
            key(Qt::Key_Return);
            QCOMPARE(b.variables().value("radius").toString(), QString("39.0625"));
            key(Qt::Key_Z, Qt::ControlModifier);
            QCOMPARE(b.variables().value("radius").toString(), QString("6.25"));
            key(Qt::Key_Escape);
            QCOMPARE(label("C"), QString("C"));
            key(Qt::Key_Right);
            key(Qt::Key_0);
            QTRY_VERIFY(input->hasActiveFocus());
            key(Qt::Key_Y);
            key(Qt::Key_Return);
            QCOMPARE(b.press("copy").copyText, QString("2026"));
            key(Qt::Key_S, Qt::ControlModifier);
            QTRY_VERIFY(input->hasActiveFocus());
            const auto before = b.saveWithHistory();
            input->setProperty("text", "sin");
            key(Qt::Key_Return);
            QCOMPARE(b.error(), QString("Invalid variable name"));
            QCOMPARE(before, b.saveWithHistory());
            key(Qt::Key_Escape);
            view.clearVariables();
            for (auto name : {"angleA", "betaA", "cost", "dist", "extra", "finalValue"}) {
                b.press("paste", "1/3_m");
                QVERIFY(view.storeVariable(name).isEmpty());
            }
            click(item(root, "left"));
            click(item(root, "menu"));
            QCOMPARE(label("F"), QString("finalValue"));
            key(Qt::Key_F);
            QCOMPARE(b.press("copy").copyText, QString("1/3_m"));
            key(Qt::Key_2);
            key(Qt::Key_E);
            key(Qt::Key_3);
            key(Qt::Key_Return);
            QCOMPARE(b.press("copy").copyText, QString("2000"));
            key(Qt::Key_Left);
            key(Qt::Key_F12);
            QCOMPARE(label("F"), QString("F"));
            QVERIFY(warnings.isEmpty());
            return;
        }
        if (variables) {
            QTest::keyClick(window, Qt::Key_M, Qt::AltModifier);
            QTRY_VERIFY(search->hasActiveFocus());
            QTRY_COMPARE(list->property("count").toInt(), 2);
            QCOMPARE(view.variables().first().toMap()["number"].toString(), QString("alpha"));
            search->setProperty("text", "ZE");
            QTRY_COMPARE(list->property("count").toInt(), 1);
            QTest::keyClick(window, Qt::Key_Tab);
            QTRY_VERIFY(list->hasActiveFocus());
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY(!menu->property("visible").toBool());
            QTest::keyClick(window, Qt::Key_F12);
            QTRY_VERIFY(menu->property("visible").toBool());
            click(item(content, "option-variables"));
            QTRY_VERIFY(search->hasActiveFocus());
            QTRY_COMPARE(list->property("count").toInt(), 2);
            auto *store = item(content, "variableStore");
            QVERIFY(store && !store->isEnabled());
            click(item(content, "historyInspect"));
            QTRY_VERIFY(menu->property("inspectingResult").toBool());
            QCOMPARE(item(content, "inspectedLevel")->property("text").toString(), QString("alpha"));
            click(item(content, "copy-literal"));
            QTRY_VERIFY(search->hasActiveFocus());
            QVERIFY(b.rows().isEmpty());
            click(item(content, "historyRecall"));
            QTRY_VERIFY(!menu->property("visible").toBool());
            QCOMPARE(b.press("copy").copyText, QString("1/3_m"));
            QTest::keyClick(window, Qt::Key_M, Qt::AltModifier);
            QTRY_VERIFY(search->hasActiveFocus());
            click(store);
            auto *field = item(content, "variableName");
            QTRY_VERIFY(field && field->hasActiveFocus());
            field->setProperty("text", "sin");
            QTest::keyClick(window, Qt::Key_Return);
            QCOMPARE(b.error(), QString("Invalid variable name"));
            field->setProperty("text", "distance");
            QTest::keyClick(window, Qt::Key_Return);
            QTRY_VERIFY(list->hasActiveFocus());
            QVERIFY(b.variables().contains("distance"));
            QVERIFY(b.rows().isEmpty());
            b.press("9");
            click(store);
            QTRY_VERIFY(field->hasActiveFocus());
            QCOMPARE(field->property("text").toString(), QString("distance"));
            click(item(content, "variableSubmit"));
            QVERIFY(b.editing());
            click(item(content, "variableSubmit"));
            QTRY_COMPARE(b.variables().value("distance").toString(), QString("9"));
            QTRY_VERIFY(list->hasActiveFocus());
            QTest::keyClick(window, Qt::Key_Delete);
            QVERIFY(!b.variables().contains("distance"));
            QTRY_COMPARE(list->property("count").toInt(), 2);
            search->forceActiveFocus();
            search->setProperty("text", "zebra");
            QTest::keyClick(window, Qt::Key_Backspace);
            QCOMPARE(b.variables().size(), 2);
            auto *clear = item(content, "historyClear");
            QVERIFY(clear);
            QCOMPARE(clear->property("text").toString(), QString("Clear"));
            click(clear);
            QCOMPARE(b.variables().size(), 2);
            click(item(content, "historyCancel"));
            QCOMPARE(search->property("text").toString(), QString("zebr"));
            QCOMPARE(b.variables().size(), 2);
            click(clear);
            click(clear);
            QVERIFY(b.variables().isEmpty());
            QVERIFY(!clear->isEnabled());
            QVERIFY(!item(content, "historyInspect")->isEnabled());
            QVERIFY(!item(content, "historyRecall")->isEnabled());
            b.press("5");
            QVERIFY(store->isEnabled());
            click(store);
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY(search->hasActiveFocus());
            QVERIFY(b.editing());
            QVERIFY(warnings.isEmpty());
            return;
        }
        auto checkActions = [&](bool available) {
            for (auto name : {"historyInspect", "historyCopy", "historyRecall"}) {
                auto *button = item(content, name);
                QVERIFY(button);
                QCOMPARE(button->isEnabled(), available);
                QCOMPARE(button->opacity() == 1, available);
            }
        };
        QTest::keyClick(window, Qt::Key_F9);
        QVERIFY(!menu->property("visible").toBool());
        const auto before = b.saveWithHistory();
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasActiveFocus());
        QTRY_COMPARE(list->property("count").toInt(), 2);
        auto atBottom = [&](const QString &name) {
            auto *row = item(list, name);
            return row && qAbs(row->mapToItem(list, QPointF(0, row->height())).y() - list->height()) < 1;
        };
        QTRY_VERIFY(atBottom("historyRow-2"));
        QTRY_VERIFY(item(list, "historyRow-1") && item(list, "historyRow-2"));
        QVERIFY(item(list, "historyRow-1")->y() < item(list, "historyRow-2")->y());
        QCOMPARE(list->property("currentIndex").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Up);
        QCOMPARE(list->property("currentIndex").toInt(), 1);
        for (auto key : {Qt::Key_S, Qt::Key_Q, Qt::Key_R, Qt::Key_T}) QTest::keyClick(window, key);
        QTRY_COMPARE(list->property("count").toInt(), 1);
        for (auto query : {"√", "SQRT", "1.414", "#1", "×", "3 4", "12"}) {
            search->setProperty("text", query);
            QTRY_COMPARE(list->property("count").toInt(), 1);
        }
        search->setProperty("text", "sqrt");
        const auto exact = b.results(true).first().value;
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), exact);
        click(item(content, "historyInspect"));
        QTRY_VERIFY(menu->property("inspectingResult").toBool());
        QCOMPARE(item(content, "inspectedLevel")->property("text").toString(), QString("Result #1"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(search->hasActiveFocus());
        QCOMPARE(search->property("text").toString(), QString("sqrt"));
        click(item(content, "historyInspect"));
        QTRY_VERIFY(menu->property("inspectingResult").toBool());
        QGuiApplication::clipboard()->clear();
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QTRY_VERIFY(search->hasActiveFocus());
        QCOMPARE(QGuiApplication::clipboard()->text(), exact);
        QCOMPARE(search->property("text").toString(), QString("sqrt"));
        QCOMPARE(b.saveWithHistory(), before);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.press("copy").copyText, exact);
        QCOMPARE(b.results().size(), 2);
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(b.rows().isEmpty());
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_VERIFY(menu->property("inspectingResult").toBool());
        click(item(content, "settings-back"));
        QTRY_VERIFY(search->hasActiveFocus());
        checkActions(true);
        QTRY_VERIFY(item(list, "historyRow-1"));
        click(item(list, "historyRow-1"));
        QCOMPARE(list->property("currentIndex").toInt(), 1);
        QVERIFY(b.rows().isEmpty());
        click(item(content, "historyInspect"));
        QTRY_VERIFY(menu->property("inspectingResult").toBool());
        QTRY_VERIFY(item(content, "copy-literal")->isVisible());
        QGuiApplication::clipboard()->clear();
        click(item(content, "copy-literal"));
        QTRY_VERIFY(list->hasActiveFocus());
        QCOMPARE(QGuiApplication::clipboard()->text(), exact);
        QCOMPARE(list->property("currentIndex").toInt(), 1);
        click(item(list, "historyRow-2"));
        click(item(content, "historyCopy"));
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("12"));
        QVERIFY(b.rows().isEmpty());
        click(item(content, "historyRecall"));
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.rows(), QStringList{"12"});
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasActiveFocus());
        const auto afterUndo = b.saveWithHistory();
        search->setProperty("text", "#21");
        QTRY_COMPARE(list->property("count").toInt(), 0);
        checkActions(false);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.saveWithHistory(), afterUndo);
        auto *clock = item(window->contentItem(), "historyButton");
        QVERIFY(clock && clock->isEnabled());
        QCOMPARE(clock->opacity(), 1.0);
        click(clock);
        QTRY_VERIFY(search->hasActiveFocus());
        QTRY_COMPARE(list->property("count").toInt(), 2);
        click(item(content, "historyClear"));
        QTRY_VERIFY(item(content, "historyCancel")->isVisible());
        click(item(content, "historyCancel"));
        QCOMPARE(b.saveWithHistory(), afterUndo);
        click(item(list, "historyRow-1"));
        QTRY_VERIFY(list->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Delete);
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QCOMPARE(b.results().first().number, 2u);
        click(item(content, "historyClear"));
        click(item(content, "historyClear"));
        QTRY_COMPARE(list->property("count").toInt(), 0);
        checkActions(false);
        QVERIFY(b.results().isEmpty());
        QVERIFY(!clock->isEnabled());
        QVERIFY(clock->opacity() < 0.5);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        click(clock);
        QVERIFY(!menu->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        for (int n = 1; n <= 30; ++n) {
            b.press("paste", QString::number(n));
            if (n == 1) QVERIFY(!clock->isEnabled());
            view.press("square");
            QVERIFY(clock->isEnabled());
            QCOMPARE(clock->opacity(), 1.0);
            view.press("drop");
        }
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasActiveFocus());
        QTRY_VERIFY(atBottom("historyRow-30"));
        QCOMPARE(list->property("currentIndex").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Up);
        search->setProperty("text", "2 square");
        QTRY_COMPARE(list->property("count").toInt(), 3);
        QTRY_VERIFY(atBottom("historyRow-22"));
        QCOMPARE(list->property("currentIndex").toInt(), 0);
        search->setProperty("text", "");
        QTRY_VERIFY(atBottom("historyRow-30"));
        QTest::keyClick(window, Qt::Key_Tab);
        QTRY_VERIFY(list->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Up);
        QCOMPARE(list->property("currentIndex").toInt(), 1);
        QTest::keyClick(window, Qt::Key_PageUp);
        QVERIFY(list->property("currentIndex").toInt() > 1);
        QTRY_VERIFY(list->property("contentY").toReal() < -list->height());
        QTest::keyClick(window, Qt::Key_PageDown);
        QCOMPARE(list->property("currentIndex").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(list->property("currentIndex").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Home);
        QCOMPARE(list->property("currentIndex").toInt(), 29);
        QTest::keyClick(window, Qt::Key_End);
        QCOMPARE(list->property("currentIndex").toInt(), 0);
        QTRY_VERIFY(atBottom("historyRow-30"));
        QTest::keyClick(window, Qt::Key_Home);
        QCOMPARE(list->property("currentIndex").toInt(), 29);
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("1"));
        QVERIFY(list->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_VERIFY(menu->property("inspectingResult").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(list->hasActiveFocus());
        QCOMPARE(list->property("currentIndex").toInt(), 29);
        for (auto name : {"historyInspect", "historyCopy", "historyRecall"}) {
            QTest::keyClick(window, Qt::Key_Tab);
            QTRY_VERIFY(item(content, name)->hasActiveFocus());
        }
        for (auto name : {"historyCopy", "historyInspect", "historyList", "historySearch"}) {
            QTest::keyClick(window, Qt::Key_Backtab, Qt::ShiftModifier);
            QTRY_VERIFY(item(content, name)->hasActiveFocus());
        }
        QTest::keyClick(window, Qt::Key_Tab);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(b.rows(), QStringList{"1"});
        QCOMPARE(warnings.size(), 0);
    }

private slots:
    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;

        CalculatorView calculator(backend);
        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("calculator", &calculator);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        QCOMPARE(window->title(), "OmaRPN");
        QVERIFY(window->setProperty("temporarySession", true));
        QCOMPARE(window->title(), "OmaRPN (temporary)");
        QVERIFY(window->setProperty("temporarySession", false));

        auto *pulse = item(window->contentItem(), "feedback-3");
        QVERIFY(pulse);
        QTest::keyClick(window, Qt::Key_3);
        QCOMPARE(pulse->opacity(), 1.0);
        QTRY_COMPARE(pulse->opacity(), 0.0);
        QTest::keyClick(window, Qt::Key_Return);
        QTest::keyClick(window, Qt::Key_4);
        auto *button = item(window->contentItem(), "+");
        QVERIFY(button);
        QTest::mouseClick(window, Qt::LeftButton, {}, button->mapToScene(button->boundingRect().center()).toPoint());
        QCOMPARE(backend.rows(), QStringList{"7"});
        auto clickKey = [&](QString name) {
            auto *key = item(window->contentItem(), name);
            QVERIFY2(key, qPrintable(name));
            QTest::mouseClick(window, Qt::LeftButton, {},
                              key->mapToScene(key->boundingRect().center()).toPoint());
        };
        auto *indicator = item(window->contentItem(), "baseIndicator");
        QVERIFY(indicator);
        QCOMPARE(indicator->property("text").toString(), "DEC");
        auto checkHexLegends = [&](bool active) {
            for (int i = 0; i < 6; ++i) {
                auto *legend = item(window->contentItem(), "hexLegend-" + QString::number(i + 1));
                QVERIFY(legend && legend->isVisible());
                QCOMPARE(legend->property("text").toString(), QString("ABCDEF").mid(i, 1));
                QVERIFY(legend->opacity() > 0);
                QCOMPARE(legend->opacity(), active ? 0.9 : 0.5);
            }
        };
        checkHexLegends(false);
        QList<QRectF> slotsBefore;
        for (auto letter : QString("ABCDEF")) {
            auto *key = item(window->contentItem(), letter);
            QVERIFY(key);
            slotsBefore << key->mapRectToScene(key->boundingRect());
        }
        auto *baseKey = item(window->contentItem(), "base");
        QVERIFY(baseKey);
        QCOMPARE(baseKey->property("text").toString(), "BASE");
        const auto baseRect = baseKey->mapRectToScene(baseKey->boundingRect());
        QCOMPARE(baseRect.left(), slotsBefore.first().left());
        QVERIFY(baseRect.top() > slotsBefore.first().bottom());
        clickKey("base");
        int slot = 0;
        for (auto name : {"bin", "oct", "dec", "hex", "stws", "rcws"}) {
            auto *key = item(window->contentItem(), name);
            QVERIFY(key);
            key->parentItem()->ensurePolished();
            QCOMPARE(key->mapRectToScene(key->boundingRect()), slotsBefore.at(slot));
            QVERIFY(key->isEnabled());
            QCOMPARE(key->property("text").toString(), QString(name).toUpper());
            ++slot;
        }
        clickKey("rcws");
        QCOMPARE(backend.rows().last(), "64");
        clickKey("base");
        clickKey("stws");
        QCOMPARE(backend.rows(), QStringList{"7"});
        QTest::keyClick(window, Qt::Key_F3);
        QTest::keyClick(window, Qt::Key_R);
        QCOMPARE(backend.rows().last(), "64");
        QTest::keyClick(window, Qt::Key_F3);
        QTest::keyClick(window, Qt::Key_S);
        QCOMPARE(backend.rows(), QStringList{"7"});
        clickKey("base");
        clickKey("bin");
        QCOMPARE(indicator->property("text").toString(), "BIN");
        QCOMPARE(backend.rows().last(), "7");
        QVERIFY(item(window->contentItem(), "8")->isEnabled());
        clickKey("3");
        clickKey("left");
        clickKey("space");
        QCOMPARE(backend.rows().last(), "3e");
        backend.press("drop");
        clickKey("#");
        QVERIFY(!item(window->contentItem(), ".")->isEnabled());
        for (int i = 0; i <= 9; ++i) {
            auto *digit = item(window->contentItem(), QString::number(i));
            QVERIFY(digit);
            QCOMPARE(digit->isEnabled(), i < 2);
            QCOMPARE(digit->opacity() < 0.5, i >= 2);
        }
        clickKey("8");
        QCOMPARE(backend.rows().last(), "#");
        clickKey("left");
        QVERIFY(!item(window->contentItem(), "space")->isEnabled());
        for (auto key : {"7","8","9"}) QVERIFY(item(window->contentItem(), key)->isEnabled());
        clickKey("8");
        QCOMPARE(backend.rows(), QStringList{"7"});
        QVERIFY(item(window->contentItem(), "8")->isEnabled());
        backend.press("undo");
        clickKey("1");
        clickKey("0");
        QCOMPARE(backend.rows().last(), "#10");
        clickKey("back");
        clickKey("back");
        clickKey("back");
        clickKey("base");
        clickKey("oct");
        QTRY_VERIFY(item(window->contentItem(), "A"));
        QCOMPARE(indicator->property("text").toString(), "OCT");
        checkHexLegends(false);
        clickKey("left");
        checkHexLegends(false);
        clickKey("1");
        QCOMPARE(backend.rows().last(), "1");
        clickKey("back");
        clickKey("#");
        for (auto digit : {"8", "9"}) {
            auto *key = item(window->contentItem(), digit);
            QVERIFY(key && !key->isEnabled() && key->opacity() < 0.5);
            clickKey(digit);
        }
        clickKey("back");
        QCOMPARE(backend.rows(), QStringList{"7"});
        QTest::keyClick(window, Qt::Key_F3);
        QTest::keyClick(window, Qt::Key_H);
        QTRY_VERIFY(item(window->contentItem(), "A"));
        QCOMPARE(indicator->property("text").toString(), "HEX");
        checkHexLegends(false);
        QTest::keyClick(window, Qt::Key_F3);
        QTest::keyClick(window, Qt::Key_B);
        QCOMPARE(indicator->property("text").toString(), "BIN");
        QTest::keyClick(window, Qt::Key_F3);
        QTest::keyClick(window, Qt::Key_H);
        QTest::keyClick(window, Qt::Key_NumberSign);
        checkHexLegends(true);
        QTest::keyClick(window, Qt::Key_B);
        QCOMPARE(backend.rows().last(), "#B");
        clickKey("back");
        clickKey("left");
        clickKey("1");
        QTest::keyClick(window, Qt::Key_C);
        QTest::keyClick(window, Qt::Key_E);
        QCOMPARE(backend.rows().last(), "#ACE");
        clickKey("left");
        clickKey("swap");
        QCOMPARE(backend.rows().last(), "#AC");
        QTest::keyClick(window, Qt::Key_Left);
        QTest::keyClick(window, Qt::Key_E);
        QCOMPARE(backend.rows().last(), "#A");
        clickKey("back");
        clickKey("back");
        clickKey("baseIndicator");
        QTRY_VERIFY(item(window->contentItem(), "dec"));
        QVERIFY(!item(window->contentItem(), "A"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(item(window->contentItem(), "A"));
        QCOMPARE(indicator->property("text").toString(), "HEX");
        clickKey("base");
        QTRY_VERIFY(item(window->contentItem(), "dec"));
        clickKey("dec");
        QTRY_VERIFY(item(window->contentItem(), "A"));
        QCOMPARE(indicator->property("text").toString(), "DEC");
        auto *unit = item(window->contentItem(), "angleIndicator");
        QVERIFY(unit);
        clickKey("angleIndicator");
        int angleSlot = 0;
        for (auto name : {"deg", "rad", "grad", "D", "E", "F"}) {
            auto *key = item(window->contentItem(), name);
            QVERIFY(key);
            key->parentItem()->ensurePolished();
            QCOMPARE(key->mapRectToScene(key->boundingRect()), slotsBefore.at(angleSlot));
            QCOMPARE(key->isEnabled(), angleSlot < 3);
            QCOMPARE(key->property("text").toString(), angleSlot < 3 ? QString(name).toUpper() : QString());
            QCOMPARE(key->property("primary").toBool(), angleSlot == 0);
            ++angleSlot;
        }
        clickKey("grad");
        QCOMPARE(unit->property("text").toString(), "GRAD");
        clickKey("angleIndicator");
        clickKey("rad");
        QCOMPARE(unit->property("text").toString(), "RAD");
        QVERIFY(item(window->contentItem(), "A"));
        clickKey("angleIndicator");
        clickKey("angleIndicator");
        QVERIFY(item(window->contentItem(), "A"));
        QTest::keyClick(window, Qt::Key_F4);
        QTest::keyClick(window, Qt::Key_D);
        QCOMPARE(unit->property("text").toString(), "DEG");
        QTest::keyClick(window, Qt::Key_F4);
        QTest::keyClick(window, Qt::Key_R);
        QCOMPARE(unit->property("text").toString(), "RAD");
        clickKey("angleIndicator");
        QTest::keyClick(window, Qt::Key_G);
        QCOMPARE(unit->property("text").toString(), "GRAD");
        clickKey("angleIndicator");
        clickKey("deg");
        QCOMPARE(backend.rows(), QStringList{"7"});
        QTest::keyClick(window, Qt::Key_9);
        QTest::keyClick(window, Qt::Key_F4);
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QVERIFY(backend.editing());
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(backend.rows(), QStringList{"7"});
        QTest::keyClick(window, Qt::Key_8);
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QCOMPARE(backend.rows(), QStringList{"7"});
        auto *seconds = item(window->contentItem(), "legend-.-left");
        auto *millis = item(window->contentItem(), "legend-.-right");
        QVERIFY(seconds && seconds->isVisible() && millis && millis->isVisible());
        QCOMPARE(seconds->property("text").toString(), "TSEC");
        QCOMPARE(millis->property("text").toString(), "TMSC");
        clickKey("left");
        clickKey(".");
        QCOMPARE(backend.press("copy").copyText.size(), 10);
        QTest::keyClick(window, Qt::Key_Right);
        QTest::keyClick(window, Qt::Key_Period);
        QCOMPARE(backend.press("copy").copyText.size(), 13);
        backend.press("undo");
        backend.press("undo");
        auto *leftLegend = item(window->contentItem(), "legend-sqrt-left");
        auto *rightLegend = item(window->contentItem(), "legend-sqrt-right");
        auto *back = item(window->contentItem(), "back");
        auto *rootKey = item(window->contentItem(), "sqrt");
        QVERIFY(leftLegend && rightLegend && back && rootKey);
        const auto rootLabel = rootKey->property("text");
        auto *rootFace = rootKey->property("contentItem").value<QQuickItem *>();
        QVERIFY(rootFace);
        QVERIFY(back->property("eraser").toBool());
        auto *mode = item(window->contentItem(), "shiftIndicator");
        auto *arrow = item(window->contentItem(), "shiftArrow");
        auto *hyp = item(window->contentItem(), "hypIndicator");
        QVERIFY(mode && arrow && hyp && !mode->isVisible());
        clickKey("second");
        QTRY_VERIFY(mode->isVisible() && mode->width() > 0);
        QCOMPARE(mode->property("text").toString(), "2nd");
        QVERIFY(!arrow->isVisible());
        // A newly visible label can still have geometry from a previous shift.
        // Finish the status row layout before sampling either position.
        mode->parentItem()->ensurePolished();
        const auto modeCenter = mode->mapToScene(mode->boundingRect().center());
        clickKey("left");
        QTRY_VERIFY(arrow->isVisible());
        QCOMPARE(arrow->rotation(), 180.0);
        mode->parentItem()->ensurePolished();
        QTRY_VERIFY(QLineF(modeCenter, arrow->mapToScene(arrow->boundingRect().center())).length() <= 1);
        QCOMPARE(leftLegend->opacity(), 1.0);
        QCOMPARE(rightLegend->opacity(), 0.55);
        QVERIFY(back->property("eraser").toBool());
        QVERIFY(back->property("faceOpacity").toDouble() < 1);
        QCOMPARE(rootKey->property("text"), rootLabel);
        QCOMPARE(rootFace->opacity(), 0.5);
        clickKey("right");
        QVERIFY(arrow->isVisible());
        QCOMPARE(arrow->rotation(), 0.0);
        QCOMPARE(rightLegend->opacity(), 1.0);
        QCOMPARE(leftLegend->opacity(), 0.55);
        QCOMPARE(rootKey->property("text"), rootLabel);
        QCOMPARE(rootFace->opacity(), 0.5);
        QCOMPARE(back->property("faceOpacity").toDouble(), 1.0);
        QVERIFY(back->property("eraser").toBool());
        clickKey("right");
        QVERIFY(!mode->isVisible());
        clickKey("right");
        clickKey("enter");
        clickKey("left");
        QVERIFY(hyp->isVisible() && arrow->isVisible());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!mode->isVisible() && !hyp->isVisible());
        QCOMPARE(leftLegend->opacity(), rightLegend->opacity());
        QCOMPARE(rootFace->opacity(), 1.0);
        QTest::keyClick(window, Qt::Key_0);
        clickKey("/");
        auto *status = item(window->contentItem(), "stackStatus");
        QVERIFY(status);
        QCOMPARE(status->property("text").toString(), QString("Division by zero"));
        QTest::keyClick(window, Qt::Key_Backspace);
        QVERIFY(backend.error().isEmpty());
        QCOMPARE(backend.rows(), QStringList{"7"});

        auto sequence = [&](QString keys, QString expected) {
            backend.press("clear");
            for (const auto &key : keys.split(' ')) {
                clickKey(key);
                QVERIFY2(backend.error().isEmpty(), qPrintable(keys));
            }
            QCOMPARE(backend.rows().value(backend.rows().size() - 1), expected);
            QCOMPARE(window->property("shift").toString(), QString());
        };
        backend.configure("significant", 20);
        sequence("# base bin", "#b");
        QVERIFY(!item(window->contentItem(), "2")->isEnabled());
        clickKey("1");
        QCOMPARE(backend.rows().last(), "#1b");
        clickKey("back");
        QVERIFY(item(window->contentItem(), "2")->isEnabled());
        sequence("# base hex left 6 left 6 enter", "#255d");
        QCOMPARE(backend.display()["base"].toString(), "DEC");
        backend.press("clear");
        auto typeWord = [&](QString text, QString expected) {
            QTest::keyClick(window, Qt::Key_NumberSign);
            for (QChar ch : text) {
                QKeyEvent event(QEvent::KeyPress, ch.toUpper().unicode(),
                                ch.isUpper() ? Qt::ShiftModifier : Qt::NoModifier, QString(ch));
                QCoreApplication::sendEvent(window, &event);
            }
            QCOMPARE(backend.rows().last(), "#" + text);
            QTest::keyClick(window, Qt::Key_Return);
            QCOMPARE(backend.rows().last(), expected);
        };
        typeWord("FFh", "#255d");
        typeWord("377o", "#255d");
        backend.press("hex");
        typeWord("10b", "#2h");
        typeWord("10B", "#10Bh");
        typeWord("10d", "#Ah");
        typeWord("10D", "#10Dh");
        backend.press("bin");
        typeWord("255d", "#11111111b");
        backend.press("dec");
        sequence("3 enter 4 left 7", "3");
        QCOMPARE(backend.rows(), QStringList({"3", "4", "3"}));
        QTest::keyClick(window, Qt::Key_Left);
        QTest::keyClick(window, Qt::Key_8);
        QCOMPARE(backend.rows(), QStringList({"3", "4"}));
        sequence("2 0 0 enter 1 0 left 9", "20");
        QCOMPARE(backend.rows(), QStringList({"200", "20"}));
        sequence("2 5 5 left #", "#255d");
        QTest::keyClick(window, Qt::Key_Right);
        QTest::keyClick(window, Qt::Key_NumberSign);
        QCOMPARE(backend.rows().last(), "255");
        sequence("1 enter 3 shl", "#8d");
        sequence("4 right base", "#15d");
        sequence("1 enter 3 right and", "#9d");
        sequence("1 enter 3 left shl", "#8d");
        QTest::keyClick(window, Qt::Key_Right);
        QTest::keyClick(window, Qt::Key_5, Qt::ControlModifier);
        QCOMPARE(backend.rows(), QStringList{"#1d"});
        sequence("1 left sin", "90");
        sequence("1 left cos", "0");
        sequence("1 left tan", "45");
        sequence("4 left sqrt", "16");
        sequence("2 left ^", "100");
        sequence("0 left inv", "1");
        sequence("1 space 3 / right 7", "1/3");
        QTest::keyClick(window, Qt::Key_Right);
        QTest::keyClick(window, Qt::Key_9);
        QCOMPARE(backend.rows().last(), QString("0.33333333333333333333"));
        sequence("left neg right 8", "π");
        sequence("left neg", "3.1415926535897932385");
        sequence("1 space 2 space 3 space 3 right swap", "1");
        sequence("1 left back", "");
        sequence("8 space 3 right sqrt", "2");
        sequence("1 0 right ^", "1");
        sequence("1 right inv", "0");
        sequence("right neg", "2.7182818284590452354");
        sequence("1 2 left swap", "1");
        sequence("1 right enter cos", "1.5430806348152437785");
        sequence("0 right enter left tan", "0");
        sequence("left enter 1 sin", "0.84147098480789650665");
        QVERIFY(!backend.degrees());
        clickKey("left");
        clickKey("enter");
        QVERIFY(backend.degrees());
        sequence("left right neg", "2.7182818284590452354");
        sequence("left left 4 sqrt", "2");
        QTest::keyClick(window, Qt::Key_Left);
        QTest::keyClick(window, Qt::Key_R);
        QCOMPARE(backend.rows().last(), QString("4"));
        QTest::keyClick(window, Qt::Key_Right);
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(window->property("shift").toString(), QString());
        clickKey("left");
        clickKey("A");
        QCOMPARE(backend.memory().first(), QString("4"));
        sequence("A", "4");
        auto secondary = [&](QString name) {
            clickKey("second");
            QTRY_VERIFY(item(window->contentItem(), name));
            QTRY_VERIFY(item(window->contentItem(), name)->width() > 0);
            clickKey(name);
            QTRY_VERIFY(item(window->contentItem(), "A"));
        };
        secondary("fact");
        QCOMPARE(backend.rows().last(), QString("24"));
        clickKey("5");
        secondary("mod");
        QCOMPARE(backend.rows().last(), QString("4"));
        clickKey("2");
        secondary("logx");
        QCOMPARE(backend.rows().last(), QString("2"));
        secondary("copy");
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("2"));
        secondary("paste");
        QCOMPARE(backend.rows(), QStringList({"2","2"}));
        const auto beforePaste = backend.save();
        QGuiApplication::clipboard()->setText("10\t20\r\n30  40");
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(backend.rows(), QStringList({"2", "2", "10", "20", "30", "40"}));
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend.save(), beforePaste);
        secondary("paste");
        QCOMPARE(backend.rows(), QStringList({"2", "2", "10", "20", "30", "40"}));
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend.save(), beforePaste);
        QGuiApplication::clipboard()->setText("10\tbad\n30");
        const auto priorHistory = backend.saveWithHistory();
        secondary("paste");
        QVERIFY(!backend.error().isEmpty());
        QCOMPARE(backend.saveWithHistory(), priorHistory);
        QGuiApplication::clipboard()->setText("32_°F");
        secondary("paste");
        QCOMPARE(backend.rows().last(), QString("32_degF"));
        secondary("copy");
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("32_degF"));
        backend.press("drop");
        secondary("random");
        QCOMPARE(backend.rows().size(), 3);

        auto *menu = window->findChild<QObject *>("settings");
        QVERIFY(menu);
        clickKey("menu");
        QTRY_VERIFY(menu->property("opened").toBool());
        auto *content = menu->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        auto option = [&](QString name) {
            QSignalSpy frame(window, &QQuickWindow::frameSwapped);
            window->update();
            QVERIFY(frame.wait());
            auto *key = item(content, name.contains('-') ? name : "option-" + name);
            QVERIFY(key);
            QTRY_VERIFY(key->width() > 0);
            QTest::mouseClick(window, Qt::LeftButton, {},
                              key->mapToScene(key->boundingRect().center()).toPoint());
        };
        backend.press("clear");
        backend.press("2");
        option("units");
        QTRY_COMPARE(menu->property("page").toString(), QString("units"));
        option("unit-ft");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows(), QStringList{"2_ft"});
        QTest::keyClick(window, Qt::Key_F5);
        QTRY_VERIFY(menu->property("opened").toBool());
        option("unit-in");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows(), QStringList{"24_in"});
        clickKey("menu");
        QTRY_VERIFY(menu->property("opened").toBool());
        option("statistics");
        QTRY_COMPARE(menu->property("page").toString(), QString("statistics"));
        backend.press("clear");
        backend.press("8");
        option("stat-sig+");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.display()["observations"].toInt(), 1);
        QTest::keyClick(window, Qt::Key_F8);
        QTRY_VERIFY(menu->property("opened").toBool());
        option("stat-mean");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows(), QStringList{"8"});
        backend.press("clsig");
        auto complexOption = [&](const QString &command) {
            QTest::keyClick(window, Qt::Key_F6);
            QTRY_VERIFY(menu->property("opened").toBool());
            QCOMPARE(menu->property("page").toString(), QString("complex"));
            option("complex-" + command);
            QTRY_VERIFY(!menu->property("visible").toBool());
        };
        const QString exact = "1.23456789012345678901234567890123456789";
        const QString literal = "(" + exact + ",-2.75)";
        backend.press("clear");
        backend.configure("separator", 1);
        backend.press("paste", literal);
        backend.press("paste", "9");
        backend.press("6");
        const auto beforeInspect = backend.saveWithHistory();
        auto *stack = item(window->contentItem(), "stack");
        QVERIFY(stack);
        auto inspected = [&](const QString &key) {
            auto *label = item(content, "inspect-" + key);
            return label ? label->property("text").toString() : QString();
        };
        auto closeInspector = [&] {
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY(!menu->property("visible").toBool());
        };
        QTest::keyClick(window, Qt::Key_F9);
        QVERIFY(!menu->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_F11);
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(menu->property("page").toString(), QString("inspect"));
        QTRY_COMPARE(inspected("decimal"), QString("9"));
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("9"));
        closeInspector();
        QTest::keyClick(window, Qt::Key_F12);
        QTRY_VERIFY(menu->property("opened").toBool());
        qreal previousY = -1;
        for (const auto *name : {"help", "units", "complex", "matrix", "statistics", "inspect",
                                 "group", "separator", "notation", "significant", "about"}) {
            auto *row = item(content, QString("option-") + name);
            QVERIFY(row && row->isVisible());
            QVERIFY(row->y() > previousY);
            previousY = row->y();
        }
        QTest::keyClick(window, Qt::Key_F11);
        QTRY_COMPARE(menu->property("page").toString(), QString("inspect"));
        closeInspector();
        QTest::keyClick(window, Qt::Key_F12);
        QTRY_VERIFY(menu->property("opened").toBool());
        option("inspect");
        QTRY_COMPARE(menu->property("page").toString(), QString("inspect"));
        QTRY_COMPARE(inspected("decimal"), QString("9"));
        closeInspector();
        auto *complexRow = item(stack, "stack-value-2");
        QVERIFY(complexRow);
        QTest::mouseClick(window, Qt::LeftButton, {}, complexRow->mapToScene(complexRow->boundingRect().center()).toPoint());
        QTRY_VERIFY(menu->property("opened").toBool());
        QTRY_COMPARE(inspected("real"), QString(exact).replace('.', ','));
        QCOMPARE(inspected("imaginary"), QString("-2,75"));
        option("copy-real");
        QCOMPARE(QGuiApplication::clipboard()->text(), exact);
        option("copy-imaginary");
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("-2.75"));
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), literal);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.saveWithHistory(), beforeInspect);
        backend.press("back"); // Finish editing before manipulating stored levels.
        auto rowPoint = [&](int index) {
            auto *row = item(stack, QString("stack-label-%1").arg(index));
            return row->mapToScene(row->boundingRect().center()).toPoint();
        };
        QTest::mouseClick(window, Qt::LeftButton, {}, rowPoint(1));
        QCOMPARE(backend.rows(true), QStringList({literal, "9", literal}));
        QVERIFY(!menu->property("visible").toBool());
        backend.press("undo");
        auto holdLevel = [&](int index) {
            const auto point = rowPoint(index);
            QTest::mousePress(window, Qt::LeftButton, {}, point);
            QTRY_VERIFY(menu->property("opened").toBool());
            QTest::mouseRelease(window, Qt::LeftButton, {}, point);
            QTRY_VERIFY(item(content, "level-delete")->isVisible());
        };
        holdLevel(1);
        option("level-move");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows(true), QStringList({"9", literal}));
        holdLevel(1);
        option("level-delete");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows(true), QStringList{literal});
        backend.press("undo");
        QCOMPARE(backend.rows(true), QStringList({"9", literal}));
        backend.press("clear");
        const QString matrix = "[[" + exact + " 1/3][2 3]]";
        QGuiApplication::clipboard()->setText(matrix);
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(backend.rows(true), QStringList{matrix});
        QTest::keyClick(window, Qt::Key_F11);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTRY_COMPARE(inspected("coordinate"), "Cell [1,1]");
        QCOMPARE(inspected("stored"), QString(exact).replace('.', ','));
        const auto originalSize = window->size();
        const auto matrixHistory = backend.saveWithHistory();
        auto *screen = QTest::createTouchDevice();
        screen->setParent(window);
        for (auto size : {QSize(416, 620), QSize(292, 440), QSize(416, 800)}) {
            window->resize(size);
            option("inspect-cell-1-0");
            QTRY_COMPARE(inspected("coordinate"), "Cell [2,1]");
            auto *first = item(content, "inspect-cell-0-0");
            QVERIFY(first);
            const auto point = first->mapToScene(first->boundingRect().center()).toPoint();
            QTest::touchEvent(window, screen).press(0, point, window);
            QTest::touchEvent(window, screen).release(0, point, window);
            QTRY_COMPARE(inspected("coordinate"), "Cell [1,1]");
            QTest::keyClick(window, Qt::Key_Down);
            QTest::keyClick(window, Qt::Key_Right);
            QTRY_COMPARE(inspected("stored"), "3");
            QTest::keyClick(window, Qt::Key_Up);
            QTRY_VERIFY(inspected("stored").startsWith("1/3\n0,333333333333"));
        }
        window->resize(292, 440);
        option("copy-cell");
        QCOMPARE(QGuiApplication::clipboard()->text(), "1/3");
        option("copy-table");
        QCOMPARE(QGuiApplication::clipboard()->text(), exact + "\t1/3\n2\t3");
        window->resize(originalSize);
        QGuiApplication::clipboard()->clear();
        option("copy-literal");
        QCOMPARE(QGuiApplication::clipboard()->text(), matrix);
        closeInspector();
        QCOMPARE(backend.saveWithHistory(), matrixHistory);
        backend.press("paste", "[1/3 2 3 4 5]");
        QTest::keyClick(window, Qt::Key_F11);
        QTRY_VERIFY(menu->property("opened").toBool());
        for (int i = 0; i < 5; ++i) QTest::keyClick(window, Qt::Key_Right);
        QTRY_COMPARE(inspected("coordinate"), "Cell [5]");
        QTRY_VERIFY(item(content, "inspect-cell-0-4"));
        option("copy-literal");
        QCOMPARE(QGuiApplication::clipboard()->text(), "[1/3 2 3 4 5]");
        closeInspector();
        backend.press("clear");
        backend.press("paste", "1/4_m");
        QTest::keyClick(window, Qt::Key_F11);
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(inspected("decimal"), QString("0,25"));
        QCOMPARE(inspected("fraction"), QString("1/4"));
        QCOMPARE(inspected("unit"), QString("m"));
        option("copy-literal");
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("1/4_m"));
        closeInspector();
        backend.configure("separator", 0);
        backend.press("clear");
        backend.press("7");
        const auto pending = backend.saveWithHistory();
        auto openEditor = [&] {
            QTest::keyClick(window, Qt::Key_F6);
            QTRY_VERIFY(menu->property("opened").toBool());
            QTest::keyClick(window, Qt::Key_E);
            QTRY_COMPARE(menu->property("page").toString(), QString("pair"));
            QTRY_VERIFY(item(content, "complexReal")->hasActiveFocus());
        };
        openEditor();
        QTest::keyClick(window, Qt::Key_8);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.saveWithHistory(), pending);
        openEditor();
        QTest::keyClick(window, Qt::Key_Minus);
        QTest::keyClick(window, Qt::Key_3);
        QTest::keyClick(window, Qt::Key_Comma);
        QTest::keyClick(window, Qt::Key_5);
        QTest::keyClick(window, Qt::Key_Tab);
        QTRY_VERIFY(item(content, "complexImaginary")->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_4);
        QTest::keyClick(window, Qt::Key_E);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(item(content, "complexError")->property("text").toString(), QString("Invalid number"));
        QCOMPARE(backend.saveWithHistory(), pending);
        QTest::keyClick(window, Qt::Key_Minus);
        QTest::keyClick(window, Qt::Key_2);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows(true), QStringList({"7", "(-3.5,0.04)"}));
        QVERIFY(item(window->contentItem(), "complexIndicator")->isVisible());
        backend.press("undo");
        QVERIFY(backend.editing());
        QCOMPARE(backend.rows(), QStringList{"7"});
        backend.press("redo");
        QCOMPARE(backend.rows(true), QStringList({"7", "(-3.5,0.04)"}));
        backend.press("clear");
        QTest::keyClick(window, Qt::Key_3);
        QTest::keyClick(window, Qt::Key_Return);
        QTest::keyClick(window, Qt::Key_4);
        clickKey("menu");
        QTRY_VERIFY(menu->property("opened").toBool());
        option("complex");
        QTRY_COMPARE(menu->property("page").toString(), QString("complex"));
        option("complex-r→c");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows(), QStringList{"(3,4)"});
        complexOption("conj");
        QCOMPARE(backend.rows(), QStringList{"(3,-4)"});
        complexOption("c→r");
        QCOMPARE(backend.rows(), QStringList({"3", "-4"}));
        complexOption("r→c");
        for (const auto &command : {"re", "im", "abs", "sign"}) {
            complexOption(command);
            const QMap<QString, QString> results{{"re", "3"}, {"im", "-4"}, {"abs", "5"}, {"sign", "(0.6,-0.8)"}};
            QCOMPARE(backend.rows(true).last(), results.value(command));
            backend.press("undo");
        }
        complexOption("polar");
        QCOMPARE(backend.display()["complexMode"].toString(), QString("POLAR"));
        complexOption("rect");
        QCOMPARE(backend.rows(), QStringList{"(3,-4)"});
        backend.press("clear");
        QTest::keyClick(window, Qt::Key_I);
        QVERIFY(backend.rows().isEmpty());
        QTest::keyClick(window, Qt::Key_F6);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_I);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows(), QStringList{"(0,1)"});
        complexOption("arg");
        QCOMPARE(backend.rows(), QStringList{"90"});
        backend.press("clear");
        QTest::keyClick(window, Qt::Key_4);
        complexOption("imaginaryUnit");
        QCOMPARE(backend.rows(), QStringList({"4", "(0,1)"}));
        backend.press("undo");
        QVERIFY(backend.editing());
        QCOMPARE(backend.rows(), QStringList{"4"});
        backend.press("clear");
        clickKey("menu");
        QTRY_VERIFY(menu->property("opened").toBool());
        option("group");
        QVERIFY(backend.options()["group"].toBool());
        option("significant-minus");
        QCOMPARE(backend.options()["significant"].toInt(), 19);
        option("significant-plus");
        QCOMPARE(backend.options()["significant"].toInt(), 20);
        option("notation");
        option("places-plus");
        QCOMPARE(backend.options()["places"].toInt(), 3);
        QCOMPARE(backend.options()["notation"].toInt(), 1);
        QVERIFY(!item(content, "option-colors"));
        backend.configure("colors", 2); // Ignore preferences from older versions.
        QVERIFY(!backend.options().contains("colors"));
        QCOMPARE(window->color(), theme.background());
        auto *decimalKey = item(window->contentItem(), ".");
        QVERIFY(decimalKey);
        option("separator");
        QCOMPARE(decimalKey->property("text").toString(), QString(","));
        option("separator");
        QCOMPARE(decimalKey->property("text").toString(), QString("."));
        option("separator");
        QCOMPARE(backend.options()["separator"].toInt(), 0);
        QVERIFY(!item(content, "option-support"));
        QVERIFY(!item(content, "option-memory"));
        QVERIFY(!item(content, "option-highlights"));
        backend.configure("memory", true);
        backend.configure("highlights", false);
        QVERIFY(!backend.options().contains("memory"));
        QVERIFY(!backend.options().contains("highlights"));
        QVERIFY(!item(content, "option-sounds"));
        backend.configure("sounds", true);
        QVERIFY(!backend.options().contains("sounds"));
        QCOMPARE(window->title(), QString("OmaRPN"));
        option("about");
        auto *details = item(content, "settingsDetails");
        QVERIFY(details);
        const auto about = details->property("text").toString();
        QVERIFY(about.contains("OmaRPN"));
        QVERIFY(about.contains("Echo Three, LLC"));
        menu->setProperty("page", "");
        QVERIFY(!item(content, "option-tips"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        backend.configure("notation", 0);
        auto swipe = [&](int dx, int steps = 5) {
            const QPoint origin = stack->mapToScene(stack->boundingRect().center()).toPoint();
            QTest::mousePress(window, Qt::LeftButton, {}, origin);
            for (int i = 1; i <= steps; ++i)
                QTest::mouseMove(window, origin + QPoint(dx * i / steps, 0), 10);
            QTest::mouseRelease(window, Qt::LeftButton, {}, origin + QPoint(dx, 0));
        };
        auto stackLabel = [&](int index) {
            auto *label = item(stack, QString("stack-label-%1").arg(index));
            return label ? label->property("text").toString() : QString();
        };
        backend.press("clear");
        auto displayedX = [&] {
            auto *value = item(stack, "stack-value-0");
            return value ? value->property("text").toString() : QString();
        };
        auto *coordinates = item(window->contentItem(), "complexIndicator");
        QVERIFY(coordinates && !coordinates->isVisible());
        QTRY_COMPARE(indicator->width(), qRound(54 * window->property("uiScale").toReal()));
        QCOMPARE(unit->width(), indicator->width());
        const auto rectBaseX = indicator->x(), rectAngleX = unit->x();
        backend.press("paste", "(3,4)");
        backend.press("paste", "7");
        QTRY_VERIFY(coordinates->isVisible() && coordinates->width() > 0);
        QCOMPARE(coordinates->property("text").toString(), QString("RECT"));
        QCOMPARE(coordinates->width(), indicator->width());
        QCOMPARE(unit->width(), indicator->width());
        QCOMPARE(indicator->x(), rectBaseX);
        QCOMPARE(unit->x(), rectAngleX);
        const auto beforeCoordinates = backend.saveWithHistory();
        clickKey("complexIndicator");
        QTRY_VERIFY(item(window->contentItem(), "rect"));
        QVERIFY(item(window->contentItem(), "rect")->property("primary").toBool());
        QVERIFY(!item(window->contentItem(), "C")->isEnabled());
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(backend.saveWithHistory(), beforeCoordinates);
        clickKey("complexIndicator");
        QTest::keyClick(window, Qt::Key_P);
        QCOMPARE(coordinates->property("text").toString(), QString("POLAR"));
        QCOMPARE(backend.rows().last(), QString("7"));
        backend.press("clear");
        QVERIFY(coordinates->isVisible());
        clickKey("complexIndicator");
        QTest::keyClick(window, Qt::Key_R);
        QTRY_VERIFY(!coordinates->isVisible());
        backend.press("paste", "(0,1)");
        backend.press("abs");
        QVERIFY(!coordinates->isVisible());
        backend.press("undo");
        QTRY_VERIFY(coordinates->isVisible());
        clickKey("complexIndicator");
        clickKey("polar");
        QCOMPARE(displayedX(), QString("1 ∠ 90°"));
        clickKey("complexIndicator");
        clickKey("rect");
        QCOMPARE(displayedX(), QString("(0,1)"));
        backend.press("clear");
        QCOMPARE(displayedX(), QString(""));
        QTest::keyClick(window, Qt::Key_Return);
        clickKey("enter");
        QVERIFY(backend.error().isEmpty());
        QVERIFY(backend.rows().isEmpty());
        QCOMPARE(displayedX(), QString(""));
        clickKey("0");
        clickKey("enter");
        QCOMPARE(displayedX(), QString("0"));
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.rows(), QStringList({"0", "0"}));
        const bool motion = calculator.motionEnabled();
        QCOMPARE(stack->property("displacement").toReal() > 0, motion);
        clickKey("back");
        QCOMPARE(stack->property("displacement").toReal() < 0, motion);
        if (motion) QCOMPARE(stack->property("firstMovingLevel").toInt(), 0);
        clickKey("enter");
        clickKey("3");
        clickKey("+");
        QCOMPARE(displayedX(), QString("3"));
        QCOMPARE(stack->property("displacement").toReal() < 0, motion);
        if (motion) QCOMPARE(stack->property("firstMovingLevel").toInt(), 1);
        QCOMPARE(stack->property("resultGlow").toReal() > 0, motion);
        QTRY_COMPARE(stack->property("displacement").toReal(), 0.0);
        QTRY_COMPARE(stack->property("resultGlow").toReal(), 0.0);
        clickKey("back");
        clickKey("back");
        QCOMPARE(displayedX(), QString(""));
        QTRY_COMPARE(stackLabel(0), QString("X 1"));
        QCOMPARE(stackLabel(1), QString("Y 2"));
        QCOMPARE(stackLabel(2), QString("3"));
        backend.press("5");
        backend.press("6");
        QCOMPARE(stackLabel(0), QString("›"));
        QCOMPARE(stackLabel(1), QString("X 1"));
        QCOMPARE(stackLabel(2), QString("Y 2"));
        swipe(110);
        QTest::mouseClick(window, Qt::LeftButton, {}, stack->mapToScene(stack->boundingRect().center()).toPoint());
        QVERIFY(backend.rows().isEmpty());
        swipe(-110);
        QCOMPARE(backend.rows().last(), QString("56"));
        swipe(48, 1);
        QVERIFY(backend.rows().isEmpty());
        swipe(-48, 1);
        QCOMPARE(backend.rows().last(), QString("56"));
        QTest::mouseClick(window, Qt::LeftButton, {}, stack->mapToScene(stack->boundingRect().center()).toPoint());
        QCOMPARE(backend.rows().last(), QString("56"));
        swipe(15);
        QCOMPARE(backend.rows().last(), QString("56"));

        auto touchSwipe = [&](QPoint delta) {
            const QPoint origin = stack->mapToScene(stack->boundingRect().center()).toPoint();
            auto gesture = QTest::touchEvent(window, screen, false);
            gesture.press(0, origin, window).commit();
            for (int i = 1; i <= 5; ++i)
                gesture.move(0, origin + delta * i / 5, window).commit();
            gesture.release(0, origin + delta, window).commit();
        };
        for (int i = 0; i < 15; ++i)
            backend.press("enter");
        backend.press("7");
        QCoreApplication::processEvents();
        touchSwipe({55, 7});
        QCOMPARE(backend.rows().last(), QString("56"));
        touchSwipe({-55, -7});
        QCOMPARE(backend.rows().last(), QString("7"));
        backend.press("enter");
        const auto beforeScroll = backend.saveWithHistory();
        const auto scrollStart = stack->property("contentY").toReal();
        touchSwipe({40, 75});
        QTRY_VERIFY(stack->property("contentY").toReal() < scrollStart);
        QCOMPARE(backend.saveWithHistory(), beforeScroll);
        QVERIFY(!menu->property("visible").toBool());
        backend.press("clear");
        auto checkLegends = [&] {
            for (const QString name : {"swap", "#", "base", "0", "7", "8", "9", "sqrt", "neg"}) {
                auto *key = item(window->contentItem(), name);
                auto *left = item(window->contentItem(), "legend-" + name + "-left");
                auto *right = item(window->contentItem(), "legend-" + name + "-right");
                QVERIFY(key && left && right);
                const auto a = left->mapRectToItem(key, QRectF(QPointF(), left->size()));
                const auto b = right->mapRectToItem(key, QRectF(QPointF(), right->size()));
                QVERIFY2(a.left() >= 1 && b.right() <= key->width() - 1, qPrintable(name));
                QVERIFY2(a.right() + 1 <= b.left(), qPrintable(name));
                QVERIFY2(qAbs(a.center().y() - b.center().y()) <= 1, qPrintable(name));
                QVERIFY2(qAbs((a.left() + b.right()) / 2 - key->width() / 2) <= 1, qPrintable(name));
                if (name == "neg") QVERIFY(b.right() - a.left() < key->width() * 0.6);
                QCOMPARE(a.height(), left->height());
                QCOMPARE(b.height(), right->height());
            }
        };
        QCOMPARE(window->size(), QSize(416, 620));
        checkLegends();
        const int levels = stack->property("levels").toInt();
        QCOMPARE(levels, 7);
        const QSizeF keySize = button->size();
        window->resize(416, 572);
        QTRY_COMPARE(stack->property("levels").toInt(), 5);
        QCOMPARE(button->size(), keySize);
        window->resize(320, 440);
        QTRY_COMPARE(button->height(), 33.0);
        QCOMPARE(keySize.height(), 43.0);
        window->resize(416, 900);
        QTRY_VERIFY(stack->property("levels").toInt() >= levels + 11);
        QCOMPARE(button->height(), keySize.height());
        checkLegends();
        complexOption("imaginaryUnit");
        QCOMPARE(backend.rows().last(), QString("(0,1)"));
        backend.press("clear");
        window->resize(1920, 1080);
        QTRY_VERIFY(button->height() >= 1.8 * keySize.height());
        QTRY_VERIFY(button->width() >= 2 * keySize.width());
        QTRY_VERIFY(stack->property("levels").toInt() >= 5);
        clickKey("3");
        clickKey("left");
        clickKey("sqrt");
        QCOMPARE(backend.rows().last(), QString("9"));
        window->resize(292, 440);
        QTRY_VERIFY(button->width() < keySize.width());
        const auto beforeReset = backend.saveWithHistory();
        QTest::keyClick(window, Qt::Key_0, Qt::ControlModifier);
        QTRY_COMPARE(window->size(), QSize(416, 620));
        QCOMPARE(backend.saveWithHistory(), beforeReset);
        window->resize(292, 440);
        QTRY_COMPARE(stack->property("levels").toInt(), 5);
        const QString pair = "(-1.234567890123456789,-9.876543210987654321)";
        backend.press("paste", pair);
        const auto originalPair = backend.saveWithHistory();
        QTRY_VERIFY(displayedX().startsWith("(-1.") && displayedX().contains(",-9.") && displayedX().endsWith(')'));
        QVERIFY(displayedX().size() < pair.size());
        auto *xValue = item(stack, "stack-value-0");
        QVERIFY(xValue);
        QTRY_VERIFY(xValue->property("contentWidth").toReal() <= xValue->width() + 1);
        const auto narrow = displayedX();
        window->resize(640, 440);
        QTRY_COMPARE(displayedX(), pair);
        window->resize(292, 440);
        QTRY_COMPARE(displayedX(), narrow);
        QCOMPARE(backend.saveWithHistory(), originalPair);
        QCOMPARE(backend.press("copy").copyText, pair);
        backend.press("0");
        backend.press("/");
        QCOMPARE(status->property("text").toString(), QString("Division by zero"));
        QTRY_COMPARE(stack->property("levels").toInt(), 4);
        QTRY_VERIFY(status->property("contentWidth").toReal() <= status->width() + 1);
        backend.press("clear");
        backend.press("paste", "(0,1)");
        backend.press("atan");
        QCOMPARE(backend.error(), QString("Undefined result"));
        backend.press("clear");
        backend.press("paste", "(1e-9000,-1e9000)");
        backend.press("polar");
        QTRY_VERIFY(displayedX().contains(" ∠ ") && displayedX().endsWith("°"));
        backend.press("rect");
        backend.press("clear");
        QTRY_COMPARE(stack->property("levels").toInt(), 5);
        backend.press("paste", "9");
        QTest::keyClick(window, Qt::Key_F5);
        QTRY_VERIFY(menu->property("opened").toBool());
        auto *category = item(content, "unitCategory");
        QVERIFY(category);
        category->setProperty("currentIndex", 2); // Volume has the most choices.
        QTRY_VERIFY(item(content, "unit-galUK"));
        auto *lastUnit = item(content, "unit-galUK");
        auto *convert = item(content, "unit-convert");
        QVERIFY(convert && lastUnit->isVisible());
        QTRY_VERIFY(lastUnit->height() >= 32);
        QVERIFY(convert->height() >= 32);
        QVERIFY(convert->height() <= lastUnit->height() * 1.5);
        QVERIFY(lastUnit->mapToScene({0, lastUnit->height()}).y() <= convert->mapToScene({0, 0}).y());
        QVERIFY(convert->mapToScene({0, convert->height()}).y() <= window->height());
        option("unit-galUK");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(backend.rows().last(), QString("9_galUK"));
        backend.press("undo");
        auto *exponent = item(window->contentItem(), "legend-space-left");
        auto *undoLegend = item(window->contentItem(), "legend-swap-left");
        QVERIFY(exponent && undoLegend);
        QCOMPARE(exponent->property("text").toString(), "EEX");
        QCOMPARE(undoLegend->property("text").toString(), "UNDO");
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        for (auto background : {QString("#ffffff"), QString("#101010")}) {
            QVERIFY(write(dir.filePath("theme/colors.toml"), ("background = " + background + "\n").toUtf8()));
            QTRY_COMPARE(theme.background(), QColor(background));
            QVERIFY(exponent->isVisible() && undoLegend->isVisible());
            QTest::keyClick(window, Qt::Key_F6);
            QTRY_VERIFY(menu->property("opened").toBool());
            auto *unit = item(content, "complex-imaginaryUnit");
            auto *rect = item(content, "complex-rect");
            auto *polar = item(content, "complex-polar");
            QVERIFY(unit && rect && polar);
            QTRY_VERIFY(unit->height() >= 32 && polar->height() >= 32);
            QVERIFY(rect->property("operation").toBool());
            QVERIFY(!polar->property("operation").toBool());
            QVERIFY(polar->mapToScene({polar->width(), polar->height()}).y() <= window->height());
            auto point = unit->mapToScene(unit->boundingRect().center()).toPoint();
            QTest::touchEvent(window, screen).press(0, point, window);
            QTest::touchEvent(window, screen).release(0, point, window);
            QTRY_VERIFY(!menu->property("visible").toBool());
            QCOMPARE(backend.rows().last(), QString("(0,1)"));
            QTRY_VERIFY(coordinates->isVisible() && coordinates->width() > 0);
            coordinates->parentItem()->ensurePolished();
            QCOMPARE(coordinates->width(), indicator->width());
            QCOMPARE(coordinates->width(), item(window->contentItem(), "angleIndicator")->width());
            point = coordinates->mapToScene(coordinates->boundingRect().center()).toPoint();
            QTest::touchEvent(window, screen).press(0, point, window);
            QTest::touchEvent(window, screen).release(0, point, window);
            QTRY_VERIFY(item(window->contentItem(), "polar"));
            clickKey("polar");
            QCOMPARE(coordinates->property("text").toString(), QString("POLAR"));
            QTest::keyClick(window, Qt::Key_F6);
            QTRY_VERIFY(menu->property("opened").toBool());
            option("complex-editor");
            QSignalSpy editorFrame(window, &QQuickWindow::frameSwapped);
            window->update();
            QVERIFY(editorFrame.wait());
            QTRY_VERIFY(item(content, "complexReal")->hasActiveFocus());
            auto tapEditor = [&](QString name) {
                auto *key = item(content, name);
                QVERIFY(key && key->isVisible());
                QTRY_VERIFY(key->height() >= 32);
                auto center = key->mapToScene(key->boundingRect().center()).toPoint();
                QVERIFY(window->contentItem()->boundingRect().contains(center));
                QTest::touchEvent(window, screen).press(0, center, window);
                QTest::touchEvent(window, screen).release(0, center, window);
            };
            tapEditor("pair-3");
            tapEditor("pair-⇥");
            tapEditor("pair-−");
            tapEditor("pair-2");
            tapEditor("pair-⌫");
            tapEditor("pair-4");
            tapEditor("complexSubmit");
            QTRY_VERIFY(!menu->property("visible").toBool());
            QCOMPARE(backend.rows(true).last(), QString("(3,-4)"));
            QVERIFY(displayedX().startsWith("5 ∠ "));
            QCOMPARE(coordinates->property("text").toString(), QString("POLAR"));
            const auto polarState = backend.saveWithHistory();
            auto *secondLevel = item(stack, "stack-value-1");
            QVERIFY(secondLevel);
            point = secondLevel->mapToScene(secondLevel->boundingRect().center()).toPoint();
            QTest::touchEvent(window, screen).press(0, point, window);
            QTRY_VERIFY(menu->property("opened").toBool());
            QTest::touchEvent(window, screen).release(0, point, window);
            QCOMPARE(menu->property("page").toString(), QString("inspect"));
            QCOMPARE(inspected("real"), QString("0"));
            QCOMPARE(inspected("imaginary"), QString("1"));
            QCOMPARE(inspected("argument"), QString("90"));
            option("copy-literal");
            QCOMPARE(QGuiApplication::clipboard()->text(), QString("(0,1)"));
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY(!menu->property("visible").toBool());
            QCOMPARE(backend.saveWithHistory(), polarState);
            backend.press("undo"); // Editor submission
            backend.press("undo"); // POLAR
            backend.press("undo"); // Imaginary unit
            for (auto mode : {"left", "right", "cancel"}) {
                backend.press(mode);
                QCoreApplication::processEvents();
                checkLegends();
            }
        }
        window->resize(416, 620);
        QTRY_COMPARE(button->size(), keySize);

        auto *angle = item(window->contentItem(), "angleIndicator");
        QVERIFY(angle);
        auto *depthLabel = item(window->contentItem(), "stackDepth");
        auto *levelLabel = item(window->contentItem(), "stack-label-2");
        QVERIFY(depthLabel && levelLabel);
        QCOMPARE(depthLabel->property("font").value<QFont>(), levelLabel->property("font").value<QFont>());
        const auto baseX = indicator->x();
        const auto angleX = angle->x();
        for (int depth : {9, 10, 99, 100, 0}) {
            if (!depth) backend.press("clear");
            for (int i = backend.rows().size(); i < depth; ++i) backend.press("enter");
            QCOMPARE(backend.rows().size(), depth);
            indicator->parentItem()->ensurePolished();
            QCOMPARE(indicator->x(), baseX);
            QCOMPARE(angle->x(), angleX);
        }

        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        backend.press("4");
        const auto beforeHelp = backend.save();
        // Observe Qt.quit() without terminating the test application.
        disconnect(&engine, &QQmlEngine::quit, qApp, nullptr);
        QSignalSpy quitRequested(&engine, &QQmlEngine::quit);
        QTest::keyClick(window, Qt::Key_Q);
        QCOMPARE(quitRequested.count(), 0);
        QCOMPARE(backend.save(), beforeHelp);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Q, Qt::ControlModifier);
        QCOMPARE(quitRequested.count(), 0);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(!help->property("visible").toBool());
        QCOMPARE(backend.save(), beforeHelp);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        auto *guide = help->property("contentItem").value<QQuickItem *>();
        QVERIFY(guide);
        auto *list = item(guide, "referenceList");
        auto *search = item(guide, "referenceSearch");
        QVERIFY(list && search);
        auto clickGuide = [&](QString name) {
            QTRY_VERIFY(item(guide, name) && item(guide, name)->isVisible());
            auto *target = item(guide, name);
            QTest::mouseClick(window, Qt::LeftButton, {},
                              target->mapToScene(target->boundingRect().center()).toPoint());
        };
        QTRY_COMPARE(list->property("count").toInt(), 7);
        clickGuide("referenceRow-0");
        QTRY_COMPARE(help->property("section").toInt(), 0);
        QTRY_COMPARE(list->property("count").toInt(), 5);
        clickGuide("referenceBack");
        QTRY_COMPARE(list->property("count").toInt(), 7);
        clickGuide("referenceRow-4");
        QTRY_COMPARE(help->property("section").toInt(), 4);
        QTRY_VERIFY(list->property("count").toInt() > 6);
        clickGuide("referenceBack");
        QTRY_VERIFY(search->isVisible());
        clickGuide("referenceSearch");
        QTest::keyClick(window, Qt::Key_NumberSign);
        QTest::keyClick(window, Qt::Key_B);
        QTRY_COMPARE(list->property("count").toInt(), 1);
        auto *hit = list->property("currentItem").value<QQuickItem *>();
        QVERIFY(hit);
        QCOMPARE(hit->property("modelData").toStringList().value(0), "#B · → SHL");
        QTest::keyClick(window, Qt::Key_Q);
        QTRY_COMPARE(list->property("count").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Backspace);
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QCOMPARE(backend.save(), beforeHelp);
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QTRY_COMPARE(list->property("count").toInt(), 7);
        clickGuide("referenceClose");
        QTRY_VERIFY(!help->property("visible").toBool());
        window->resize(292, 440);
        QTRY_VERIFY(button->width() < keySize.width());
        clickKey("menu");
        QTRY_VERIFY(menu->property("opened").toBool());
        option("help");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QTRY_VERIFY(help->property("opened").toBool());
        QTRY_COMPARE(list->property("count").toInt(), 7);
        QCOMPARE(search->property("text").toString(), QString());
        clickGuide("referenceRow-6");
        QTRY_COMPARE(help->property("section").toInt(), 6);
        QVERIFY(list->property("count").toInt() >= 18);
        QCOMPARE(backend.save(), beforeHelp);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_COMPARE(help->property("section").toInt(), -1);
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QTest::keyClick(window, Qt::Key_Q, Qt::ControlModifier);
        QCOMPARE(quitRequested.count(), 1);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(OmaRPNTests)
#include "omarpn_tests.moc"
