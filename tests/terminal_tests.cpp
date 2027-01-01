#include "terminal.h"
#include "arraygrid.h"
#include "matrixmenu.h"
#include "terminalinput.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

// Run without a display, libedit or a controlling terminal.
struct Failure { int line; const char *condition; };
#define CHECK(condition) do { if (!(condition)) throw Failure{__LINE__, #condition}; } while (false)

int main(int argc, char **argv) try {
    QCoreApplication app(argc, argv);
    QTemporaryDir root(QDir::currentPath() + "/terminal-XXXXXX");
    CHECK(root.isValid());
    qputenv("XDG_STATE_HOME", root.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", root.path().toUtf8());
    qputenv("XDG_CACHE_HOME", root.path().toUtf8());
    {
        Terminal::ArrayGrid grid;
        grid.values = {{"1/3", "2"}, {"3", "4"}};
        grid.advance(-1);
        CHECK(grid.cell() == "1/3");
        grid.move(0, 8);
        grid.advance(1);
        CHECK(grid.cell() == "3" && !grid.store("1/0"));
        CHECK(grid.cell() == "3" && grid.store("−1,25"));
        grid.move(99, 99);
        grid.advance(1);
        CHECK(grid.cell() == "4" && grid.literal() == "[[1/3 2][-1.25 4]]");
        grid.advance(-2);
        CHECK(grid.cell() == "2");
        CHECK(grid.change(true, true) && grid.row == 1 && grid.cell() == "0");
        CHECK(grid.change(false, true) && grid.column == 2 && grid.cell() == "0");
        CHECK(grid.change(false, false) && grid.change(true, false));
        CHECK(grid.literal() == "[[1/3 2][-1.25 4]]");
        CHECK(!grid.resize(1025, 1) && !grid.resize(-1, 0));
        CHECK(grid.resize(32, 32) && !grid.change(true, true));
        CHECK(grid.resize(1, 1) && grid.cell() == "1/3");
        CHECK(!grid.change(false, false) && !grid.change(true, false));
        grid.vector = true;
        CHECK(!grid.change(true, true) && !grid.resize(2, 1));
        CHECK(grid.resize(1, 3) && grid.literal() == "[1/3 0 0]");
        CHECK(!grid.paste("1\n2").isEmpty());
        grid.vector = false;
        grid.move(0, 1);
        CHECK(grid.paste("2,\"3\"\r\n4,5\r\n").isEmpty());
        CHECK(grid.literal() == "[[1/3 2 3][0 4 5]]");
        CHECK(grid.paste("0,1\n2,1/0") == "Invalid cell (2, 3)");
        CHECK(!grid.paste("1\t2\n3").isEmpty());
        CHECK(!grid.paste(QString("1,").repeated(1024)).isEmpty());
        CHECK(grid.literal() == "[[1/3 2 3][0 4 5]]");
        CHECK(grid.paste("−2,5\t3/7").isEmpty());
        CHECK(grid.literal() == "[[1/3 -2.5 3/7][0 4 5]]");
    }
    {
        Backend data;
        Terminal::ArrayGrid grid;
        CHECK(Terminal::evaluate(data, "77 [[1 3][2 5]] stosig 2 1 colsig expfit").ok());
        const auto original = data.saveWithHistory();
        CHECK(data.readArray(grid.values, grid.vector, true));
        CHECK(grid.resize(2, 1) && !grid.store("1_m"));
        CHECK(grid.paste("1/3\n4").isEmpty());
        CHECK(data.saveWithHistory() == original);
        data.press("replaceStatistics", grid.literal());
        CHECK(data.error().isEmpty() && data.rows() == QStringList{"77"});
        const auto display = data.display(true);
        CHECK(display.value("statColumns").toInt() == 1 && display.value("xColumn").toInt() == 2);
        CHECK(display.value("yColumn").toInt() == 1 && display.value("fitModel").toString() == "expfit");
        data.press("undo");
        CHECK(data.readArray(grid.values, grid.vector, true) && grid.literal() == "[[1 3][2 5]]");
        data.press("redo");
        CHECK(data.readArray(grid.values, grid.vector, true) && grid.literal() == "[[1/3][4]]");
    }
    QString messages;
    QTextStream out(&messages);
    {
        Terminal::Config settings;
        Backend origin, destination;
        Terminal::Workspace writer(origin, settings, out, out, false);
        CHECK(writer.modeLabel() == "RPN");
        const auto initialModeState = origin.saveWithHistory();
        writer.mode = Terminal::Workspace::Mode::Algebraic;
        CHECK(writer.modeLabel() == "ALG");
        writer.mode = Terminal::Workspace::Mode::Functional;
        CHECK(writer.modeLabel() == "FUN" && origin.saveWithHistory() == initialModeState);
        writer.mode = Terminal::Workspace::Mode::Rpn;
        Terminal::Workspace reader(destination, settings, out, out, false);
        const auto table = root.filePath("my  table.csv");
        const auto object = root.filePath("named object");
        auto bytes = [](const QString &path) {
            QFile f(path);
            CHECK(f.open(QIODevice::ReadOnly));
            return f.readAll();
        };
        auto put = [](const QString &path, const QByteArray &data) {
            QFile f(path);
            CHECK(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
        };
        CHECK(!writer.submit("/export matrix " + table).evaluation.ok());
        CHECK(!writer.submit("/export object absent " + object).evaluation.ok());
        CHECK(!writer.submit("/import vector").evaluation.ok());
        CHECK(!writer.submit("/import stats " + object).evaluation.ok());
        CHECK(!writer.submit("/import matrix " + table).evaluation.ok());
        CHECK(!writer.submit("/export stats " + table).evaluation.ok());
        CHECK(writer.submit("[[1/3 2][3 4]]").evaluation.ok());
        CHECK(writer.submit("/export matrix " + table).evaluation.ok());
        const auto original = bytes(table);
        CHECK(original == "1/3,2\n3,4\n");
        CHECK(!(QFileInfo(table).permissions() & (QFile::ReadGroup | QFile::ReadOther)));
        CHECK(reader.submit("/import matrix " + table).evaluation.ok());
        CHECK(destination.rows(true) == origin.rows(true));
        CHECK(reader.submit("undo").evaluation.ok() && !destination.hasX());
        CHECK(writer.submit("[5 6]").evaluation.ok());
        writer.confirm = [](const QString &) { return false; };
        writer.submit("/export vector " + table);
        CHECK(bytes(table) == original);
        writer.confirm = [&](const QString &) { put(table, "changed"); return true; };
        CHECK(!writer.submit("/export vector " + table).evaluation.ok() && bytes(table) == "changed");
        const auto folder = root.filePath("exports");
        const auto moved = root.filePath("previous");
        CHECK(QDir().mkdir(folder));
        put(folder + "/data.csv", original);
        writer.confirm = [&](const QString &) {
            CHECK(QDir().rename(folder, moved) && QDir().mkdir(folder));
            put(folder + "/data.csv", "other");
            return true;
        };
        CHECK(!writer.submit("/export vector " + folder + "/data.csv").evaluation.ok());
        CHECK(bytes(folder + "/data.csv") == "other" && bytes(moved + "/data.csv") == original);
        CHECK(QDir(moved).entryList(QDir::Files | QDir::Hidden) == QStringList{"data.csv"});
        writer.confirm = [](const QString &) { return true; };
        CHECK(writer.submit("/export vector " + table).evaluation.ok() && bytes(table) == "5,6\n");
        CHECK(reader.submit("/import vector " + table).evaluation.ok());
        CHECK(destination.rows(true).last() == "[5 6]");
        const auto linked = root.filePath("linked.csv");
        CHECK(QFile::link(table, linked));
        CHECK(!writer.submit("/export vector " + linked).evaluation.ok());
        CHECK(!reader.submit("/import matrix " + linked).evaluation.ok());
        CHECK(bytes(table) == "5,6\n");
        const auto tsv = root.filePath("data.tsv");
        put(tsv, "1\t2,5\r\n3\t4\r\n");
        CHECK(reader.submit("/import stats " + tsv).evaluation.ok());
        CHECK(reader.submit("/export stats " + table).evaluation.ok());
        CHECK(bytes(table) == "5,6\n"); // No confirmation handler means no overwrite.
        CHECK(reader.submit("/export stats " + tsv + ".csv").evaluation.ok());
        CHECK(bytes(tsv + ".csv") == "1,2.5\n3,4\n");
        const auto pairs = root.filePath("pairs.csv");
        CHECK(writer.submit("[[(1.25,-2) 3]]").evaluation.ok());
        CHECK(writer.submit("/export matrix " + pairs).evaluation.ok());
        CHECK(bytes(pairs) == "\"(1.25,-2)\",\"(3,0)\"\n");
        CHECK(reader.submit("/import matrix " + pairs).evaluation.ok());
        CHECK(destination.rows(true).last() == "[[(1.25,-2) (3,0)]]");
        CHECK(!reader.submit("/import stats " + pairs).evaluation.ok());
        CHECK(reader.submit("undo").evaluation.ok());
        CHECK(writer.submit("drop").evaluation.ok());
        const auto safe = destination.saveWithHistory();
        for (const QByteArray &bad : QList<QByteArray>{"1\t2\n3", "1\tclear", "", "1\n\n2",
                                                      QByteArray("1\t2\0", 4), "1\t2\n3\t\xc3"}) {
            put(tsv, bad);
            CHECK(!reader.submit("/import stats " + tsv).evaluation.ok());
            CHECK(!reader.submit("/import matrix " + tsv).evaluation.ok());
            CHECK(destination.saveWithHistory() == safe);
        }
        CHECK(writer.submit("1/3_m dist sto << 2 * >> twice sto 'cube(x)=x^3' define").evaluation.ok());
        for (const QString name : {"dist", "twice", "cube"}) {
            CHECK(writer.submit("/export object " + name + " " + object).evaluation.ok());
            CHECK(reader.submit("/import object " + object).evaluation.ok());
            CHECK(destination.saveObject(name) == origin.saveObject(name));
            const auto checkpoint = destination.saveWithHistory();
            CHECK(!reader.submit("/import object " + object).evaluation.ok());
            CHECK(destination.saveWithHistory() == checkpoint);
        }
        CHECK(reader.submit("undo").evaluation.ok() && destination.saveObject("cube").isEmpty());
        CHECK(reader.submit("redo").evaluation.ok());
        CHECK(reader.submit("3 twice cube").evaluation.ok() && destination.rows(true).last() == "216");
        auto corrupt = bytes(object);
        corrupt.back() ^= 1;
        put(object, corrupt);
        CHECK(!reader.submit("/import object " + object).evaluation.ok());
        Backend unrelated;
        CHECK(Terminal::evaluate(unrelated, "5 foo sto 2").ok());
        CHECK(!destination.importObject(unrelated.save()).isEmpty());
        CHECK(!destination.importObject(Backend().save()).isEmpty());
        CHECK(Terminal::completeInteractive(origin, "/export object tw", false, false).candidates == QStringList{"twice"});
        CHECK(Terminal::completeInteractive(origin, "/import mat", false, false).candidates == QStringList{"matrix"});
        CHECK(Terminal::completeInteractive(origin, "/import matrix " + root.filePath("my "), false, false).files);
        const auto snapshot = root.filePath("portable session");
        CHECK(writer.submit("2 3 +").evaluation.ok());
        CHECK(writer.submit("undo").evaluation.ok());
        const auto before = origin.saveWithHistory();
        CHECK(writer.submit("/export session " + snapshot).evaluation.ok());
        CHECK(!reader.submit("/import session restored " + snapshot).evaluation.ok());
        CHECK(reader.sessions.open("recipient", [](const QString &, QString &) { return true; }));
        CHECK(!reader.submit("/import session ../outside " + snapshot).evaluation.ok());
        CHECK(!QFile::exists(root.filePath("omarpn-cli/outside")));
        reader.submit("/import session restored " + snapshot);
        CHECK(reader.sessions.name() == "recipient");
        Backend restored;
        Terminal::Workspace copy(restored, settings, out, out, false);
        CHECK(copy.sessions.open("restored"));
        CHECK(restored.saveWithHistory() == before);
        CHECK(copy.sessions.history().lines == writer.sessions.history().lines);
        CHECK(copy.sessions.history().modes == writer.sessions.history().modes);
        CHECK(copy.submit("redo").evaluation.ok() && restored.rows().last() == "5");
        CHECK(reader.submit("/import session restored " + snapshot).evaluation.error == "Session already exists");
        put(snapshot, bytes(snapshot).chopped(1));
        CHECK(!reader.submit("/import session damaged " + snapshot).evaluation.ok());
        CHECK(!CliSessions::names().contains("damaged"));
        const auto body = QByteArray::number(before.size()) + '\n' + before + "25 sqrt";
        put(snapshot, "OmaRPN-session 1\n" + QCryptographicHash::hash(body, QCryptographicHash::Sha256) + body);
        CHECK(reader.submit("/import session legacy " + snapshot).evaluation.ok());
        CHECK(copy.sessions.open("legacy"));
        CHECK(copy.sessions.history().label(0) == "25 sqrt");
        CHECK(copy.historyMode(0, Terminal::Mode::Algebraic) == Terminal::Mode::Algebraic);
    }
    {
        Terminal::Config prefs;
        CHECK(prefs.read(out) && !QFile::exists(prefs.path()));
        CHECK(QDir().mkpath(Terminal::configDirectory()));
        QFile file(prefs.path());
        CHECK(file.open(QIODevice::WriteOnly));
        file.write("# keep\r\nprecision=3\r\n precision = 4  # old\r\n");
        file.close();
        CHECK(prefs.write("precision", "16", out));
        CHECK(file.open(QIODevice::ReadOnly));
        CHECK(file.readAll() == "# keep\r\nprecision=3\r\n precision = 16  # old\r\n");
        file.close();
        Terminal::Config other;
        CHECK(other.write("angle", "rad", out));
        CHECK(prefs.write("precision", {}, out) && prefs.precision == 10 && prefs.value("angle") == "rad");
        CHECK(!prefs.write("places", "16", out) && !prefs.write("prompt", "a#b", out));
        CHECK(prefs.write("places", "0", out) && prefs.write("notation", "fixed", out));
        Backend preview;
        prefs.displayOptions(preview);
        CHECK(preview.options()["notation"].toInt() == 1 && preview.options()["places"].toInt() == 0);
        QLockFile guard(prefs.path() + ".lock");
        CHECK(guard.tryLock());
        CHECK(!prefs.write("angle", "grad", out) && prefs.value("angle") == "rad");
        guard.unlock();
        CHECK(prefs.write({}, {}, out) && prefs.saved.isEmpty());
        CHECK(file.remove());
        messages.clear();
        out.seek(0);
    }
    {
        Terminal::Config prefs;
        for (const auto &url : {"https://localhost.evil", "http://localhost.evil", "http://example.org", "http://192.168.1.4:11434",
                                "http://[fd00::7]:11434", "http://model-server:8080/v1"}) {
            CHECK(prefs.assign("llm_url", url));
            CHECK(prefs.assign("llm_model", "fixture"));
            Terminal::Llm::Client remote(prefs);
            CHECK(!remote.authorize({}));
            CHECK(remote.status().contains("llm_consent = no"));
            const bool cleartext = QString(url).startsWith("http:");
            CHECK(remote.status().contains("Unencrypted HTTP") == cleartext);
            CHECK(remote.authorize([&](const QString &prompt) {
                return prompt.contains("Unencrypted HTTP") == cleartext;
            }));
            CHECK(remote.authorize({}));
            CHECK(remote.status().contains("llm_consent = yes"));
        }
        for (const auto &url : {"http://localhost:11434", "http://127.0.0.1", "http://[::1]", "https://127.0.0.1",
                                "https://localhost:11434", "https://[::1]"}) {
            CHECK(prefs.assign("llm_url", url));
            Terminal::Llm::Client local(prefs);
            CHECK(local.authorize([](const QString &) { CHECK(false); return false; }));
            CHECK(local.status().contains("llm_consent = auto"));
            CHECK(local.status().contains("llm_diagnostic_consent = auto"));
        }
        for (const auto &url : {"http://127.1", "http://key@host", "http://host?key=x",
                                "http://localhost:0", "https://user:pass@host", "https://host?a",
                                "https://host#x", "https://host/../api", "file:///tmp/test"})
            CHECK(!prefs.assign("llm_url", url));
        CHECK(prefs.assign("llm_url", "http://[::1]:11434"));
        CHECK(!prefs.assign("llm_temperature", "nan") && !prefs.assign("llm_temperature", "2.1"));
        CHECK(!prefs.assign("llm_model", "bad\nmodel") && !prefs.assign("llm_timeout", "0"));
        CHECK(!prefs.assign("llm_api_key_env", "secret-path"));
        CHECK(prefs.write("llm_url", "https://models.example.org:11434/v1/", out));
        CHECK(prefs.write("llm_model", "granite4.2:3b", out));
        CHECK(prefs.write("llm_api_key_env", "TEST_LLM_KEY", out));
        CHECK(prefs.write("llm_decision_model", "classifier", out));
        CHECK(prefs.write("llm_embedding_model", "embed", out));
        qputenv("TEST_LLM_KEY", "private-canary");
        Backend calc;
        Terminal::Workspace shell(calc, prefs, out, out, false);
        CHECK(!shell.llm.authorize({}));
        CHECK(shell.llm.authorize([](const QString &prompt) {
            return prompt.contains("models.example.org:11434/v1") && prompt.contains("TEST_LLM_KEY") &&
                   prompt.contains("classifier") && prompt.contains("embed") && !prompt.contains("private-canary");
        }));
        CHECK(shell.llm.authorize({}));
        shell.submit("/llm status");
        CHECK(messages.contains("llm_consent = yes") && !messages.contains("private-canary"));
        CHECK(shell.llm.authorize({}, true));
        // A missing key stops at credential lookup before any network activity.
        qunsetenv("TEST_LLM_KEY");
        shell.waitForModel = [](auto &) { CHECK(false); };
        int prompts = 0;
        shell.llm.confirmProvider = [&](const auto &target) {
            ++prompts;
            CHECK(target.requests == 1 && target.diagnosticCommand == "/llm models");
            return Terminal::Llm::Approval::Session;
        };
        shell.submit("/llm models");
        CHECK(prompts == 1 && shell.llm.status().contains("llm_diagnostic_consent = yes"));
        shell.submit("/config reload");
        CHECK(shell.llm.status().contains("llm_consent = no"));
        CHECK(shell.llm.status().contains("llm_diagnostic_consent = no"));
        shell.submit("/llm models");
        shell.llm.confirmProvider = {};
        CHECK(prompts == 2 && !shell.llm.authorize({}));
        qputenv("TEST_LLM_KEY", "private-canary");
        CHECK(shell.llm.authorize([](const QString &) { return true; }, true));
        CHECK(shell.llm.authorize({}));
        CHECK(shell.sessions.open("consent", [](const QString &, QString &) { return true; }));
        shell.submit("/session new other-consent");
        CHECK(shell.sessions.name() == "other-consent" && !shell.llm.authorize({}));
        CHECK(shell.llm.status().contains("llm_diagnostic_consent = no"));
        shell.submit("/config set llm_url https://example.org/v1");
        CHECK(prefs.value("llm_url") == "https://example.org/v1");
        CHECK(prefs.value("llm_api_key_env").isEmpty() && prefs.value("llm_decision_model").isEmpty() &&
              prefs.value("llm_embedding_model").isEmpty());
        const auto cleared = "Provider or URL changed. Cleared llm_api_key_env.";
        CHECK(messages.count(cleared) == 1);
        CHECK(shell.configure("set llm_api_key_env TEST_LLM_KEY"));
        CHECK(shell.configure("set llm_provider openai"));
        CHECK(messages.count(cleared) == 1 && prefs.value("llm_api_key_env") == "TEST_LLM_KEY");
        CHECK(shell.configure("set llm_provider ollama"));
        CHECK(messages.count(cleared) == 2 && prefs.value("llm_api_key_env").isEmpty());
        CHECK(qgetenv("TEST_LLM_KEY") == "private-canary");
        Terminal::Config reopened;
        CHECK(reopened.read(out) && reopened.value("llm_api_key_env").isEmpty());
        CHECK(shell.configure("set llm_api_key_env TEST_LLM_KEY"));
        QFile external(prefs.path());
        CHECK(external.open(QIODevice::Append));
        external.write("llm_provider = openai\nllm_api_key_env = TEST_LLM_KEY\n");
        external.close();
        CHECK(!shell.configure("set llm_api_key_env UNEXPECTED_KEY"));
        CHECK(shell.configure("reload") && messages.count(cleared) == 3);
        CHECK(reopened.read(out) && reopened.value("llm_provider") == "openai" &&
              reopened.value("llm_api_key_env").isEmpty() && !messages.contains("private-canary"));
        CHECK(shell.configure("set llm_provider ollama") && messages.count(cleared) == 3);
        CHECK(!shell.submit("/llm bogus").evaluation.ok() && shell.sessions.history().lines.isEmpty());
        CHECK(external.open(QIODevice::Append));
        external.write("llm_retrieval_keywords = on\nllm_retrieval_backend = cpp\n");
        external.close();
        CHECK(prefs.read(out) && prefs.value("llm_retrieval_mode") == "keywords");
        CHECK(prefs.write("llm_retrieval_fallback", "error", out));
        CHECK(external.open(QIODevice::ReadOnly));
        const auto migrated = external.readAll();
        external.close();
        CHECK(migrated.contains("llm_retrieval_mode = keywords") && !migrated.contains("llm_retrieval_keywords") && !migrated.contains("llm_retrieval_backend"));
        CHECK(external.open(QIODevice::Append));
        external.write("llm_retrieval_mode = hybrid\nllm_retrieval_keywords = off\n");
        external.close();
        CHECK(prefs.read(out) && prefs.value("llm_retrieval_mode") == "hybrid");
        CHECK(prefs.write("llm_retrieval_mode", {}, out) && prefs.value("llm_retrieval_mode") == "semantic");
        CHECK(!prefs.assign("llm_retrieval_fallback", "hybrid"));
        CHECK(prefs.write({}, {}, out));
        CHECK(QFile::remove(prefs.path()));
        messages.clear();
        out.seek(0);
    }
    {
        using Status = Terminal::Workspace::StoryStatus;
        Terminal::Config settings;
        CHECK(settings.value("llm_execution") == "session");
        CHECK(!settings.assign("llm_execution", "always"));
        Backend calc;
        Terminal::Workspace prompt(calc, settings, out, out, false);
        CHECK(prompt.sessions.open("review", [](const QString &, QString &) { return true; }));
        const auto empty = calc.saveWithHistory();
        auto id = prompt.beginStory();
        CHECK(prompt.reviewStory(id, {"1", "3", "/"})->display() == "0.3333333333");
        CHECK(prompt.configure("set llm_execution preview"));
        CHECK(prompt.acceptStory(id) == Status::Stale);
        id = prompt.beginStory();
        CHECK(prompt.reviewStory(id, {"1", "3", "/"})->error() == Restricted::Error::None);
        CHECK(prompt.acceptStory(id) == Status::PreviewOnly);
        CHECK(prompt.configure("unset llm_execution"));
        id = prompt.beginStory();
        prompt.reviewStory(id, {"42"});
        prompt.reviewStory(id, {"42", "/save"}, Terminal::Workspace::StorySource::Edit);
        CHECK(prompt.acceptStory(id) == Status::Invalid);
        id = prompt.beginStory();
        prompt.reviewStory(id, {"42"});
        prompt.discardStory();
        CHECK(prompt.acceptStory(id) == Status::Stale);
        CHECK(calc.saveWithHistory() == empty && prompt.sessions.history().lines.isEmpty());
        id = prompt.beginStory();
        CHECK(!prompt.reviewStory(id - 1, {"99"}));
        prompt.reviewStory(id, {"1", "2", "/"});
        prompt.reviewStory(id, {"1", "3", "/"}, Terminal::Workspace::StorySource::Edit);
        CHECK(!prompt.reviewStory(id, {"12345"}));
        CHECK(prompt.acceptStory(id) == Status::Accepted);
        CHECK(prompt.acceptStory(id) == Status::Stale);
        CHECK(calc.undoDepth() == 1 && calc.results(true).size() == 1);
        CHECK(calc.results(true).first().expression == "1 3 /");
        CHECK(calc.results(true).first().value == "0." + QString(64, '3'));
        CHECK(prompt.sessions.history().lines == QList<QByteArray>{"1 3 /"});
    }
    {
        Backend calc;
        Terminal::Config settings;
        Terminal::Workspace prompt(calc, settings, out, out, false);
        CHECK(prompt.sessions.open("review"));
        CHECK(calc.results(true).first().expression == "1 3 /");
        CHECK(prompt.sessions.history().lines == QList<QByteArray>{"1 3 /"});
        bool reviewed = false;
        prompt.confirm = [&](const QString &text) { return reviewed = text.contains("1 3 /"); };
        CHECK(prompt.submit("!!").evaluation.ok() && reviewed);
        CHECK(calc.rows(true).size() == 2 && calc.rows(true).first() == calc.rows(true).last());
        const auto id = prompt.beginStory();
        prompt.reviewStory(id, {"42"});
        CHECK(prompt.submit("3").evaluation.ok());
        const auto before = calc.saveWithHistory();
        CHECK(prompt.acceptStory(id) == Terminal::Workspace::StoryStatus::Stale);
        CHECK(calc.saveWithHistory() == before && prompt.sessions.history().lines.last() == "3");
        messages.clear();
        out.seek(0);
    }
    {
        // An unlocked --fresh workspace keeps both records in memory only.
        Backend calc;
        Terminal::Config settings;
        Terminal::Workspace prompt(calc, settings, out, out, false);
        using Status = Terminal::Workspace::StoryStatus;
        calc.press("7");
        CHECK(prompt.beginStory() == 0);
        calc.press("undo");
        auto id = prompt.beginStory();
        CHECK(prompt.acceptStory(id) == Status::Invalid);
        for (int repeat = 0; repeat < 2; ++repeat) {
            id = prompt.beginStory();
            prompt.reviewStory(id, {"3", "2", "-"});
            CHECK(prompt.acceptStory(id) == Status::Accepted);
        }
        CHECK(prompt.sessions.history().lines == QList<QByteArray>{"3 2 -"});
        CHECK(calc.results().size() == 2);
        for (int i = 2; i < 100; ++i) calc.press("enter");
        const auto full = calc.saveWithHistory();
        id = prompt.beginStory();
        prompt.reviewStory(id, {"100"});
        CHECK(prompt.acceptStory(id) == Status::Full);
        CHECK(calc.saveWithHistory() == full && prompt.sessions.history().lines.size() == 1);
    }
    for (const auto &mode : {"session", "preview"}) {
        using Status = Terminal::Workspace::StoryStatus;
        Terminal::Config settings;
        CHECK(settings.assign("llm_execution", mode));
        const QString name = QString("recovery-") + mode;
        const bool commit = settings.value("llm_execution") == "session";
        {
            Backend calc;
            Terminal::Workspace prompt(calc, settings, out, out, false);
            CHECK(prompt.sessions.open(name, [](const QString &, QString &) { return true; }));
            CHECK(prompt.submit("8 2 /").evaluation.ok());
            CHECK(prompt.submit("9").evaluation.ok());
            CHECK(prompt.submit("undo").evaluation.ok() && calc.canRedo());
            const auto saved = calc.saveWithHistory();
            const auto history = prompt.sessions.history().lines;
            auto id = prompt.beginStory();
            CHECK(prompt.reviewStory(id, {"9", "0", "/"})->error() == Restricted::Error::Arithmetic);
            prompt.discardStory();
            CHECK(!prompt.reviewStory(id, {"99999"}));
            CHECK(prompt.acceptStory(id) == Status::Stale);
            CHECK(calc.saveWithHistory() == saved && prompt.sessions.history().lines == history);
            id = prompt.beginStory();
            CHECK(prompt.submit("redo").evaluation.ok());
            CHECK(!prompt.reviewStory(id, {"42"}));
            CHECK(prompt.acceptStory(id) == Status::Stale);
            CHECK(prompt.submit("undo").evaluation.ok());
            const auto previous = prompt.beginStory();
            id = prompt.beginStory();
            CHECK(!prompt.reviewStory(previous, {"111"}));
            CHECK(prompt.reviewStory(id, {"7", "3", "-"})->fullText() == "4");
            CHECK(!prompt.reviewStory(id, {"222"}));
            CHECK(prompt.acceptStory(id) == (commit ? Status::Accepted : Status::PreviewOnly));
            CHECK(prompt.acceptStory(id) == Status::Stale);
            CHECK(prompt.sessions.persist());
        }
        Backend calc;
        Terminal::Workspace reopened(calc, settings, out, out, false);
        CHECK(reopened.sessions.open(name));
        CHECK(calc.rows().size() == (commit ? 2 : 1) && calc.canRedo() == !commit);
        CHECK(calc.results().size() == (commit ? 3 : 2));
        const auto history = reopened.sessions.history().lines;
        CHECK(history.count("7 3 -") == (commit ? 1 : 0));
        CHECK(!history.contains("111") && !history.contains("222") && !history.contains("9 0 /"));
        CHECK(reopened.submit("5 +").evaluation.ok() && calc.rows().last() == "9");
    }
    Terminal::Config config;
    {
        Backend calculator;
        for (const auto &key : matrixMenuKeys)
            CHECK(!Terminal::lookupHelp(calculator, key).usage.isEmpty());
        for (const auto &literal : {"1/3_m", "[[1/7 2][3 4]]", "#FFh", "(3,4)"}) {
            Backend desktop, terminal;
            desktop.press("paste", literal);
            CHECK(desktop.error().isEmpty() && terminal.restore(desktop.saveWithHistory()));
            Terminal::Workspace prompt(terminal, config, out, out, false);
            desktop.press("enter");
            CHECK(prompt.idle(Terminal::IdleKey::Enter).evaluation.ok());
            CHECK(terminal.saveWithHistory() == desktop.saveWithHistory());
            desktop.press("back");
            CHECK(prompt.idle(Terminal::IdleKey::Backspace).evaluation.ok());
            CHECK(terminal.saveWithHistory() == desktop.saveWithHistory());
        }
    }
    {
        Backend calculator;
        Terminal::Workspace prompt(calculator, config, out, out, false);
        const auto empty = calculator.saveWithHistory();
        prompt.idle(Terminal::IdleKey::Backspace);
        prompt.idle(Terminal::IdleKey::Enter);
        CHECK(calculator.saveWithHistory() == empty);
        CHECK(prompt.submit("1/3_m").evaluation.ok());
        const auto count = calculator.results(true).size();
        CHECK(calculator.inspectResult(1).value("literal").toString() == "1/3_m");
        CHECK(calculator.inspectResult(2).isEmpty());
        prompt.submit("  ");
        CHECK(prompt.idle(Terminal::IdleKey::Enter).action == Terminal::Action::Display);
        CHECK(calculator.rows(true) == QStringList({"1/3_m", "1/3_m"}));
        CHECK(prompt.sessions.history().lines == QList<QByteArray>{"1/3_m"});
        CHECK(calculator.results(true).size() == count);
        CHECK(prompt.idle(Terminal::IdleKey::Backspace).evaluation.ok());
        CHECK(calculator.rows(true) == QStringList{"1/3_m"});
        CHECK(prompt.submit("undo").evaluation.ok());
        CHECK(calculator.rows(true).size() == 2);
        CHECK(prompt.submit("undo").evaluation.ok());
        CHECK(calculator.rows(true) == QStringList{"1/3_m"});
        CHECK(prompt.submit("0").evaluation.ok());
        CHECK(prompt.idle(Terminal::IdleKey::Enter).evaluation.ok());
        CHECK(calculator.rows(true) == QStringList({"1/3_m", "0", "0"}));
        CHECK(prompt.submit(QString("1 ").repeated(97)).evaluation.ok());
        const auto full = calculator.saveWithHistory();
        CHECK(prompt.idle(Terminal::IdleKey::Enter).evaluation.error == "Stack full");
        CHECK(calculator.saveWithHistory() == full);
    }

    {
        Backend calculator;
        Terminal::Workspace shell(calculator, config, out, out, false);
        CHECK(!config.assign("entry_mode", "rad"));
        shell.submit("/config set entry_mode fun");
        shell.submit("/config reload");
        CHECK(config.value("entry_mode") == "fun" && shell.mode == Terminal::Mode::Rpn);
        shell.submit("/config set precision 16");
        CHECK(calculator.options()["significant"].toInt() == 16);
        shell.submit("/config set angle rad");
        CHECK(calculator.degrees());
        shell.submit("/config set prompt a  b");
        CHECK(config.prompt == "a  b");
        shell.submit("/config reset");
        CHECK(config.precision == 16);
        shell.confirm = [](const QString &) { return true; };
        shell.submit("/config reset");
        CHECK(config.saved.isEmpty() && shell.sessions.history().lines.isEmpty());
        messages.clear();
        out.seek(0);
    }
    Backend engine;
    CHECK(Terminal::completeInteractive(engine, "/config set CiSi", false, false).candidates == QStringList{"precision"});
    CHECK(Terminal::completeInteractive(engine, "/config set entry_mode fu", false, false).candidates == QStringList{"fun"});
    CHECK(Terminal::completeInteractive(engine, "/config set angle ra", false, false).candidates == QStringList({"rad", "grad"}));
    Terminal::Workspace workspace(engine, config, out, out, false);
    QList<QByteArray> appended;
    workspace.sessions.onAppend = [&](const QByteArray &line) { appended.append(line); };

    const QStringList lines{"1 3 / stack", "65_mph 1_m/s convert", "7 0 /", "undo", "redo", "/results", "/history"};
    QString diagnostic;
    for (const auto &line : lines) {
        const auto reply = workspace.submit(line);
        const auto &result = reply.evaluation;
        if (line == "7 0 /") {
            CHECK(!result.ok() && result.token == "/");
            CHECK(engine.rows(true).mid(2) == QStringList({"7", "0"}));
            diagnostic = result.token + ": " + result.error;
        } else CHECK(result.ok());
        if (line.endsWith("stack")) CHECK(result.report == "stack");
        if (line == "/results") CHECK(reply.results.size() == 2);
    }
    CHECK(appended.size() == 5 && appended == workspace.sessions.history().lines);
    CHECK(engine.rows(true).first().size() >= 64);

    // Drive the real CLI with the same submissions and reopen its saved session.
    if (!QStandardPaths::findExecutable("script").isEmpty()) {
        qputenv("OMARPN_CLI", app.arguments().value(1, app.applicationDirPath() + "/omarpn-cli").toUtf8());
        qputenv("TERM", "xterm");
        QProcess shell;
#ifdef Q_OS_MACOS
        shell.start("script", {"-q", "/dev/null", qEnvironmentVariable("OMARPN_CLI"),
                               "--no-config", "--no-color", "--session", "parity"});
#else
        shell.start("script", {"-qec", "\"$OMARPN_CLI\" --no-config --no-color --session parity", "/dev/null"});
#endif
        CHECK(shell.waitForStarted());
        QByteArray transcript;
        const QByteArray prompt = "RPN[parity]> ";
        auto waitForOutput = [&](const QByteArray &ending) {
            const QDeadlineTimer deadline(5000);
            QByteArray output = shell.readAllStandardOutput();
            while (!output.endsWith(ending) && !deadline.hasExpired() &&
                   shell.waitForReadyRead(deadline.remainingTime())) {
                output += shell.readAllStandardOutput();
            }
            transcript += output;
            return output.endsWith(ending);
        };
        CHECK(waitForOutput("Enter quit\r\n> "));
        shell.write("+\n");
        CHECK(waitForOutput(prompt));
        for (const auto &line : lines) {
            shell.write(line.toUtf8() + "\n");
            CHECK(waitForOutput(prompt));
        }
        shell.write("/quit\n");
        CHECK(shell.waitForFinished(10000) && shell.exitCode() == 0);
        CHECK(transcript.contains(diagnostic.toUtf8()));
        Backend saved;
        Terminal::Workspace reopened(saved, config, out, out, false);
        CHECK(reopened.sessions.open("parity"));
        CHECK(reopened.sessions.history().lines == appended);
        CHECK(saved.rows(true) == engine.rows(true));
        CHECK(saved.results(true).size() == engine.results(true).size());
    }

    const auto prior = engine.saveWithHistory();
    const auto previousLines = workspace.sessions.history().lines;
    CHECK(workspace.submit("/quit").action == Terminal::Action::Quit);
    CHECK(engine.saveWithHistory() == prior);
    CHECK(workspace.sessions.history().lines == previousLines);
    CHECK(Terminal::complete(engine, "/q", false).candidates == QStringList{"/quit"});
    CHECK(Terminal::complete(engine, "/help /q", false).candidates == QStringList{"/quit"});
    CHECK(!Terminal::complete(engine, "qu", false).candidates.contains("quit"));
    for (const auto &branch : {"/ask", "/config set llm_model", "/llm inspect", "/llm capabilities",
                               "/llm retrieval", "/llm retrieval test", "/export object Name", "2 sqrt"})
        CHECK(Terminal::completionNeedsSpace(branch));
    for (const auto &leaf : {"/", "/quit", "/llm status", "/llm capabilities test", "/llm inspect off",
                             "/config get llm_model", "/help /ask", "/config set angle rad"})
        CHECK(!Terminal::completionNeedsSpace(leaf));
    CHECK(Terminal::lookupHelp(engine, "/quit").usage == "/quit");
    CHECK(Terminal::lookupHelp(engine, "quit").usage.isEmpty());
    CHECK(!workspace.submit("/quit extra").evaluation.ok());
    CHECK(!workspace.submit("/q").evaluation.ok());
    CHECK(!workspace.submit("quit").evaluation.ok());
    for (const auto &name : {"help", "history", "results"}) {
        CHECK(!workspace.submit(name).evaluation.ok());
        CHECK(Backend::variableName(name) == name);
        CHECK(Backend::variableName("'" + QString(name) + "'") == name);
    }
    CHECK(!workspace.submit(":quit").evaluation.ok());
    CHECK(!Terminal::isSlashCommand("/") && !Terminal::isSlashCommand("/ 4"));
    CHECK(Terminal::isSlashCommand("/run /tmp/a.rpn"));
    const auto fu = Terminal::commandMatches(engine, "/fu", false);
    CHECK(fu == QStringList{"/full"});
    CHECK(Terminal::completeInteractive(engine, "/mode al", false, true).candidates == QStringList{"alg"});
    CHECK(Terminal::completeInteractive(engine, "/mode ", false, true).candidates.size() == 3);
    CHECK(Terminal::lookupHelp(engine, "/mode").usage.contains("rpn"));
    CHECK(Terminal::complete(engine, "/h", false).candidates == QStringList({"/help", "/history"}));
    CHECK(Terminal::complete(engine, "/s", true).candidates == QStringList{"/show"});
    CHECK(Terminal::complete(engine, "12 3 /", false).candidates == QStringList{"/"});
    for (const auto &command : Terminal::slashCommands(false))
        CHECK(Terminal::classify(engine, command).first().role == Terminal::Role::Command);
    CHECK(!workspace.submit("/full 99").evaluation.ok());
    CHECK(workspace.sessions.open("work", [](const QString &, QString &) { return true; }));
    CHECK(!workspace.sessions.preview("../outside").error.isEmpty());
    CHECK(!workspace.sessions.preview("missing").error.isEmpty());
    CHECK(!CliSessions::names().contains("missing"));
    workspace.submit("/session copy other");
    CHECK(workspace.sessions.preview("other").details.contains("Stack"));
    CHECK(Terminal::complete(engine, "/session use ot", false).candidates.isEmpty());
    CHECK(Terminal::completeInteractive(engine, "/session use ot", false, false).candidates.contains("other"));
    CHECK(CliSessions::names().contains("other"));
    workspace.sessions.confirmDelete = [](const QString &) { return false; };
    workspace.submit("/session delete other");
    CHECK(CliSessions::names().contains("other"));
    workspace.sessions.confirmDelete = [&](const QString &) {
        QFile extra(root.filePath("omarpn-cli/sessions/other/extra"));
        CHECK(extra.open(QIODevice::WriteOnly));
        return true;
    };
    workspace.submit("/session delete other");
    CHECK(CliSessions::names().contains("other"));
    CHECK(QFile::exists(root.filePath("omarpn-cli/sessions/other/session")));

    const auto base = root.filePath("omarpn-cli/sessions/");
    CHECK(QFile::remove(base + "other/extra"));
    workspace.sessions.confirmDelete = [&](const QString &) {
        CHECK(QFile::rename(base + "other/session", base + "original"));
        CHECK(QFile::copy(base + "original", base + "other/session"));
        return true;
    };
    workspace.submit("/session delete other");
    CHECK(QFile::exists(base + "other/session"));
    CHECK(QFile::link(base + "original", base + "other/history"));
    CHECK(!workspace.sessions.preview("other").error.isEmpty());
    workspace.submit("/session use other");
    CHECK(workspace.sessions.name() == "work");
    for (const QString bad : {"../work", "./work", "/work", "a\\b", "a/b", "~", "a..b"})
        CHECK(!CliSessions::validName(bad));
    CHECK(!CliSessions::validName(QString(300, 'a')));

    QFile file(root.filePath("broken script.rpn"));
    CHECK(file.open(QIODevice::WriteOnly));
    file.write("# comment\n42\n0 /\n");
    file.close();
    const auto partial = "/run " + root.filePath("broken s");
    CHECK(Terminal::complete(engine, partial, false).candidates.isEmpty());
    CHECK(!Terminal::completeInteractive(engine, partial, true, false).files);
    CHECK(Terminal::completeInteractive(engine, "/session use THE", false, false).candidates.contains("other"));
    CHECK(Terminal::completeInteractive(engine, "/llm us", false, false).candidates == QStringList({"usage", "status"}));
    CHECK(Terminal::completeInteractive(engine, "/full ACK", false, false).candidates == QStringList{"stack"});
    CHECK(Terminal::completeInteractive(engine, "/help square root", false, false).candidates.contains("sqrt"));
    CHECK(Terminal::completeInteractive(engine, "/help SIN", false, false).candidates.first() == "sin");
    CHECK(Terminal::completeInteractive(engine, "/run " + root.filePath("KEN S"), false, false).candidates.contains("broken script.rpn"));
    CHECK(Terminal::completeInteractive(engine, "/import session ", false, false).candidates.isEmpty());
    const auto paths = Terminal::completeInteractive(engine, partial, false, false);
    CHECK(paths.files && paths.candidates == QStringList{"broken script.rpn"});
    CHECK(partial.mid(paths.start, paths.length) == "broken s");
    const auto colored = Terminal::classify(engine, partial);
    CHECK(colored.size() == 2 && colored.last().role == Terminal::Role::Name);
    const auto checkpoint = engine.saveWithHistory();
    const auto failed = workspace.submit("/run " + file.fileName());
    CHECK(failed.evaluation.path == file.fileName() && failed.evaluation.line == 3);
    CHECK(failed.evaluation.token == "/" && failed.action == Terminal::Action::None);
    CHECK(engine.saveWithHistory() == checkpoint);

    CHECK(workspace.submit("<< 3 ^ >> 'cube' sto").evaluation.ok());
    using D = Backend::DefinitionEdit;
    {
        Backend sample;
        CHECK(Terminal::evaluate(sample, "<< 0 inv >> failer sto").ok());
        const auto saved = sample.saveWithHistory();
        int caught = 0;
        QStringList executed;
        auto watch = Terminal::debugger([&](const Backend &, const auto &frames, const QString &error, bool handled) {
            const auto &f = frames.last();
            if (!error.isEmpty()) {
                CHECK(handled && f.name == "failer");
                ++caught;
            } else {
                const auto site = f.sites.at(f.instruction);
                executed.append(f.source.mid(site.start, site.end - site.start));
            }
            return Terminal::Resume::Into;
        });
        const D op{D::Create, {}, {}, "trial", "<< if 0 then 666 else iferr failer then 9 end end >>"};
        CHECK(Terminal::runCopy(sample, op, {}, watch).stack == QStringList{"9"});
        CHECK(!executed.contains("666") && caught == 1 && sample.saveWithHistory() == saved);
        const QString draft = "  'calc(x)=x +\n x'";
        const auto canonical = Backend::checkDefinition({D::Create,{},{}, "calc", draft}).canonical;
        const Terminal::SourceMap map(canonical, draft, sample.debugSites(canonical));
        CHECK(map.firstOnLine.size() == 2 && map.ranges.at(1).start == draft.lastIndexOf('x'));
        const D limit{D::Create, {}, {}, "trial", "<< iferr trial then 99 end >>"};
        int errors = 0;
        auto bounded = Terminal::debugger([&](const Backend &, const auto &, const QString &error, bool handled) {
            if (!error.isEmpty()) { CHECK(!handled); ++errors; }
            return Terminal::Resume::Continue;
        });
        CHECK(Terminal::runCopy(sample, limit, {}, bounded).error == "Program limit exceeded");
        CHECK(errors == 1 && sample.saveWithHistory() == saved);
    }
    {
        Backend live;
        CHECK(live.debugLocals(0).isEmpty());
        CHECK(Terminal::evaluate(live, "'twice(x)=2*x' define 1/3").ok());
        const D trial{D::Create, {}, {}, "shadow", "<< -> a << [4 5] -> a << 3 twice >> >> >>"};
        bool inspected = false;
        auto watch = Terminal::debugger([&](const Backend &copy, const auto &frames, const QString &, bool) {
            if (frames.size() == 2) {
                const auto locals = copy.debugLocals(0);
                CHECK(locals.size() == 2);
                CHECK(locals[0].toMap()["scope"] == 2 && locals[0].toMap()["columns"] == 2);
                CHECK(locals[1].toMap()["scope"] == 1 && locals[1].toMap()["literal"] == "1/3");
                CHECK(copy.debugLocals(1).first().toMap()["literal"] == "3");
                inspected = true;
            }
            return Terminal::Resume::Into;
        });
        CHECK(Terminal::runCopy(live, trial, {}, watch).stack == QStringList{"6"});
        CHECK(inspected);
    }
    {
        Backend b;
        const QString text = "«\n 1 3 for i\n i drop\n next\n»";
        const auto body = Backend::checkDefinition({D::Create,{},{},"trial",text}).canonical;
        const Terminal::SourceMap map(body, text, b.debugSites(body));
        CHECK(!map.firstOnLine.contains(1) && map.firstOnLine.value(3) == 4);
        CHECK(map.ranges.at(2).end == text.indexOf("\n i drop"));
        const QString equation = "'fn(x)=x+x'";
        CHECK(b.debugSites(equation).size() == 3);
        CHECK(b.debugSites("'fn(x)='").isEmpty() && b.debugSites("<< bad").isEmpty());
        int stops = 0;
        auto driver = Terminal::debugger([&](const Backend &, const auto &, const QString &, bool) {
            ++stops;
            return Terminal::Resume::Continue;
        }, [&](const auto &frame) { return frame.instruction == map.firstOnLine[3]; });
        CHECK(Terminal::runCopy(b, {D::Create,{},{},"trial",text}, {}, driver).error.isEmpty());
        CHECK(stops == 4);
    }
    {
        Backend live;
        CHECK(Terminal::evaluate(live, "'diff(a,b)=a-b' define << 9 4 diff >> subcall sto").ok());
        const auto saved = live.saveWithHistory();
        for (const QString code : {"<< subcall 1 2 for i i + next >>", "<< << 5 >> eval >>",
                                   "<< iferr 0 inv then drop 7 end >>", "<< 0 inv >>",
                                   "<< trial >>", "<< do 0 until end >>"}) {
            const D op{D::Create, {}, {}, "trial", code};
            const auto expected = Terminal::runCopy(live, op);
            int entered = 0, left = 0, failures = 0;
            bool handled = false;
            QStringList trace;
            const auto run = Terminal::runCopy(live, op, {}, [&](const Backend &, Backend::DebugEvent event,
                    const QList<Backend::DebugFrame> &frames, const QString &, bool caught) {
                using E = Backend::DebugEvent;
                if (event == E::Enter) ++entered;
                if (event == E::Leave) ++left;
                if (event == E::Error) { ++failures; handled = caught; }
                if (event == E::Before) {
                    const auto &f = frames.last();
                    const auto site = f.sites.at(f.instruction);
                    CHECK(site.start >= 0 && site.end > site.start);
                    trace << f.source.mid(site.start, site.end - site.start);
                }
                return true;
            });
            CHECK(run.stack == expected.stack && run.error == expected.error);
            CHECK(entered == left && !trace.isEmpty() && live.saveWithHistory() == saved);
            if (code.contains("subcall")) CHECK(trace.mid(0, 7) == QStringList({"subcall","9","4","diff","a","b","-"}));
            if (code.contains("iferr")) CHECK(handled && failures == 1);
            if (!run.error.isEmpty()) CHECK(!handled && failures == 1);
        }
    }
    {
        using R = Terminal::Resume;
        Backend sample;
        CHECK(Terminal::evaluate(sample, "<< 3 ^ >> cube sto << cube 2 * >> twice sto 3").ok());
        const auto before = sample.saveWithHistory();
        const D op{D::Create, {}, {}, "trial", "<< twice 1 + >>"};
        QList<R> steps{R::Into, R::Into, R::Out, R::Out, R::Continue};
        QStringList visited;
        auto driver = Terminal::debugger([&](const Backend &, const auto &frames, const QString &error, bool) {
            CHECK(error.isEmpty() && !steps.isEmpty());
            visited << frames.last().name;
            return steps.takeFirst();
        });
        CHECK(Terminal::runCopy(sample, op, {}, driver).stack == QStringList{"55"});
        CHECK(visited == QStringList({"trial","twice","cube","twice","trial"}));
        int calls = 0, prompts = 0;
        auto over = Terminal::debugger([&](const Backend &, const auto &frames, const QString &, bool) {
            CHECK(frames.size() == 1);
            ++calls;
            return R::Over;
        });
        CHECK(Terminal::runCopy(sample, op, {}, over).error.isEmpty() && calls == 3);
        const D msg{D::Create, {}, {}, "talk", "<< iferr \"Hello\" msgbox twice then 99 end >>"};
        auto attach = [&](Backend &copy) {
            copy.setProgramPrompt([&](const QString &, QString *, const Backend::InputOptions &) {
                ++prompts;
                return true;
            });
        };
        auto stop = Terminal::debugger([](const Backend &, const auto &frames, const QString &, bool) {
            return frames.size() == 2 ? R::Stop : R::Into;
        });
        CHECK(Terminal::runCopy(sample, msg, attach, stop).error == "Program cancelled");
        CHECK(prompts == 1 && sample.saveWithHistory() == before);
        for (const QString code : {"<< iferr 0 inv then 1 end >>", "<< '1+2' eval >>"}) {
            auto halt = Terminal::debugger([](const Backend &, const auto &frames, const QString &error, bool caught) {
                if (!error.isEmpty()) { CHECK(caught); return R::Stop; }
                return frames.size() == 2 ? R::Stop : R::Into;
            });
            CHECK(Terminal::runCopy(sample, {D::Create,{},{},"trial",code}, {}, halt).error == "Program cancelled");
        }
    }
    {
        Backend functions;
        const QString equation = "'diff(a,b)=a-b'";
        CHECK(Terminal::evaluate(functions, equation + " define diff rcl alias sto 8 taken sto").ok());
        const auto snapshot = functions.saveWithHistory();
        CHECK(!functions.editDefinition({D::Rename, "diff", equation, QString(65536, 'z'), {}}).isEmpty());
        CHECK(!functions.editDefinition({D::Duplicate, "diff", equation, "taken", {}}).isEmpty());
        CHECK(functions.saveWithHistory() == snapshot);
        CHECK(functions.editDefinition({D::Rename, "alias", equation, "other", {}}).isEmpty());
        CHECK(functions.program("other") == equation);
        CHECK(functions.editDefinition({D::Replace, "other", equation, "other", "'diff(a,b)=b-a'"}).isEmpty());
        CHECK(Terminal::evaluate(functions, "9 4 other").ok());
        CHECK(functions.rows() == QStringList{"-5"});
    }
    {
        Backend live;
        CHECK(Terminal::evaluate(live, "<< 3 ^ >> cube sto << cube 2 * >> twiceCube sto 3").ok());
        const auto before = live.saveWithHistory();
        D trial{D::Replace, "twiceCube", live.program("twiceCube"), "twiceCube", "<< cube 4 * >>"};
        CHECK(Terminal::runCopy(live, trial).stack == QStringList{"108"});
        trial.source = "<< 5 dup stoA 0 / >>";
        CHECK(!Terminal::runCopy(live, trial).error.isEmpty());
        trial.source = "<< \"Ready\" msgbox >>";
        int prompts = 0;
        CHECK(!Terminal::runCopy(live, trial, [&](Backend &copy) {
            copy.setProgramPrompt([&](const QString &, QString *, const Backend::InputOptions &) {
                ++prompts;
                return false;
            });
        }).error.isEmpty());
        CHECK(prompts == 1 && live.saveWithHistory() == before);
    }
    const auto check = [](const QString &source) {
        return Backend::checkDefinition({D::Create, {}, {}, "diff", source});
    };
    const QString repeated = "<< \"🙂\" if 1 then 3 end\nend >>";
    CHECK(check(repeated).range.start == repeated.lastIndexOf("end"));
    CHECK(check("<< 3 >> /quit").range.start == 8);
    CHECK(check("<< 3").range.start == 4);
    CHECK(check("'diff(x)=x+)'").range.start == 11);
    CHECK(check("'diff(x)=x$'").range.start == 10);
    CHECK(check("'diff(x)=x").range.start == 10);
    CHECK(check("'diff(x)=x'").error.isEmpty());
    CHECK(!check("'x'").error.isEmpty());
    CHECK(check("<< 3 >>").error.isEmpty());
    CHECK(check("« 3 »").canonical == "<< 3 >>");
    QList<Backend::SourceRange> offsets;
    const QString body = "<< \"🙂\" 3 3 { 1 2 } [1 2] >>";
    const auto tokens = Backend::tokenize(body, true, &offsets);
    CHECK(tokens.size() == offsets.size() && offsets[3].start == body.lastIndexOf('3'));
    CHECK(body.mid(offsets[4].start, offsets[4].end - offsets[4].start) == "{ 1 2 }");
    CHECK(!engine.definitions().isEmpty());
    CHECK(Terminal::lookupHelp(engine, "cube").usage.contains("3 ^"));
    const auto match = Terminal::complete(engine, "/help cub", false);
    CHECK(match.start == 6 && match.length == 3 && match.candidates.contains("cube"));
    for (const auto &flag : QStringList{"rpn", "alg", "fun", "obj"}) {
        const auto left = "\"Formula?\" { " + flag.left(2);
        CHECK(Terminal::completeInteractive(engine, left, false, true).candidates.contains(flag));
        const auto spans = Terminal::classify(engine, "\"Formula?\" { " + flag + " v } input");
        for (const auto &span : spans) CHECK(span.role != Terminal::Role::Invalid);
    }
    CHECK(Terminal::classify(engine, "fun'Sqrt[9]'").first().role == Terminal::Role::Name);
    CHECK(Terminal::classify(engine, "fun'Sqrt['").first().role == Terminal::Role::Invalid);
    CHECK(!Terminal::incomplete("'"));
    // HP 48G Quick Start Guide p. 32 uses paired ticks. One tick is a terminal extension.
    {
        Backend b;
        Terminal::Config config;
        QString text;
        QTextStream out(&text);
        Terminal::Workspace session(b, config, out, out, false);
        CHECK(session.submit("'2+3").evaluation.ok() && b.rows().last() == "5");
        CHECK(!session.submit("'2+").evaluation.ok());
        CHECK(session.submit("'3+4' eval").evaluation.ok() && b.rows().last() == "7");
        CHECK(!Terminal::evaluate(b, "'2+3").ok());
        const auto beforeSwitch = b.saveWithHistory();
        const auto history = session.sessions.history().lines;
        CHECK(session.submit("/mode").evaluation.ok() && text.contains("Current mode: RPN"));
        CHECK(session.submit("/mode FUN").evaluation.ok() && session.modeLabel() == "FUN");
        for (const auto &bad : {"/mode invalid", "/mode alg fun", "/mode rpn extra"})
            CHECK(!session.submit(bad).evaluation.ok() && session.modeLabel() == "FUN");
        CHECK(session.sessions.history().lines == history);
        for (const auto &removed : {"/fun", "/alg", "/rpn"})
            CHECK(!Terminal::slashCommands(false).contains(removed) && commandHelp(removed).usage.isEmpty());
        CHECK(session.submit("/mode alg").evaluation.ok() && session.modeLabel() == "ALG");
        CHECK(b.saveWithHistory() == beforeSwitch);
        CHECK(session.submit("sqrt(3^2+4^2)").evaluation.ok() && b.rows().last() == "5");
        CHECK(!session.submit("3 4 +").evaluation.ok());
        CHECK(session.submit("/mode rpn").evaluation.ok() && session.modeLabel() == "RPN");
        CHECK(session.submit("-").evaluation.ok() && b.rows().last() == "2");
        CHECK(config.assign("prompt", "{mode} {angle}>"));
        CHECK(Terminal::lookupHelp(b, "Power").example.contains("8"));
        CHECK(Terminal::lookupHelp(b, "Log").example.contains("Log[2,8]"));
        CHECK(Terminal::lookupHelp(b, "Sqrt").usage == "Sqrt[x]");
        CHECK(session.submit("/mode fun").evaluation.ok() && session.modeLabel() == "FUN");
        CHECK(session.submit("Log[2,8]").evaluation.ok() && b.rows().last() == "3");
        CHECK(session.submit("sqrt[9]").evaluation.error.contains("Sqrt"));
        CHECK(Terminal::completeInteractive(b, "2+Sq", false, true, session.mode).candidates == QStringList{"Sqrt["});
        CHECK(Terminal::classify(b, "Sin[Pi]", session.mode).first().role == Terminal::Role::Command);
        CHECK(session.submit("Sin[Pi/2]").evaluation.ok() && b.degrees());
        CHECK(session.submit("/mode rpn").evaluation.ok());
        CHECK(session.submit("90 sin").evaluation.ok() && b.rows().last() == "1");
    }
    {
        Backend b;
        Terminal::Config config;
        config.historySize = 3;
        Terminal::Workspace session(b, config, out, out, false);
        const auto &history = session.sessions.history();
        for (const auto &mode : {"rpn", "alg", "fun"}) {
            CHECK(session.submit(QString("/mode ") + mode).evaluation.ok());
            CHECK(session.submit("25").evaluation.ok());
            CHECK(session.submit("25").evaluation.ok());
        }
        CHECK(history.modes == QStringList({"RPN", "ALG", "FUN"}));
        CHECK(history.lookup("1") == 0 && history.lookup("-2") == 1 && history.lookup("?25?") == 2);
        CHECK(history.label(1) == "[ALG] 25");
        session.confirm = [](const QString &) { return false; };
        CHECK(session.submit("!2").evaluation.ok() && session.modeLabel() == "FUN");
        session.confirm = [](const QString &prompt) { return prompt == "ALG > 25"; };
        CHECK(session.submit("!2").evaluation.ok() && session.modeLabel() == "FUN");
        CHECK(history.first == 2 && history.modes == QStringList({"ALG", "FUN", "ALG"}));
        CHECK(session.submit("sin(30)", Terminal::Mode::Algebraic).evaluation.ok() && b.rows().last() == "0.5");
        CHECK(session.submit("/mode rpn").evaluation.ok());
        CHECK(session.submit("rad hex").evaluation.ok());
        session.confirm = [](const QString &prompt) { return prompt == "ALG > sin(30)"; };
        CHECK(session.submit("!-2").evaluation.ok() && session.modeLabel() == "RPN");
        CHECK(b.angleUnit() == "RAD" && b.display().value("base").toString() == "HEX");
        CHECK(b.rows().last().startsWith("-0.988"));
        CHECK(!session.submit("Sqrt[", Terminal::Mode::Functional).evaluation.ok());
        CHECK(session.modeLabel() == "RPN" && history.modes.last() == "FUN");
        CHECK(b.results().last().mode == Terminal::Mode::Algebraic);
        CHECK(session.submit("Sqrt[25]", Terminal::Mode::Functional).evaluation.ok());
        CHECK(b.results().last().mode == Terminal::Mode::Functional);
        CHECK(session.submit("/", Terminal::Mode::Functional).evaluation.ok());
        CHECK(b.results().last().mode == Terminal::Mode::Functional);
        CHECK(session.submit("'2+3").evaluation.ok());
        CHECK(b.results().last().mode == Terminal::Mode::Rpn);
        CHECK(session.submit("2 3 +").evaluation.ok() && b.rows().last() == "5");
    }
    CHECK(!Terminal::incomplete("'2+3"));
    CHECK(!Terminal::incomplete("3 'rate"));
    CHECK(Terminal::incomplete("<< '2+3"));
    CHECK(Terminal::incomplete("[1 2"));
    CHECK(Terminal::incomplete("[1 2] [[3 4] [5"));
    CHECK(!Terminal::incomplete("[[1 2] [3 4]] det"));
    CHECK(!Terminal::incomplete(R"("[" 2)"));
    CHECK(!Terminal::incomplete("[1 2]]"));
    CHECK(Terminal::incomplete("« 1") && !Terminal::incomplete("« 1 »"));
    const auto spans = Terminal::classify(engine, "α  3_m 4_badunit");
    CHECK(spans.size() == 5 && spans[2].start == 4 && spans[2].role == Terminal::Role::Unit);
    CHECK(spans.last().role == Terminal::Role::Invalid);
    CHECK(QDir().mkdir(base + "work/history.lock"));
    workspace.submit("314");
    CHECK(!workspace.sessions.persist());
    CHECK(workspace.sessions.finish([&](const QString &, QString &answer) {
        answer = "+";
        return QDir().rmdir(base + "work/history.lock");
    }));
    QFile history(base + "work/history");
    CHECK(history.open(QIODevice::ReadOnly));
    CHECK(history.readAll().split('\n').count("314") == 1);
    history.close();
    CHECK(history.open(QIODevice::Append));
    CHECK(history.write("external\n") == 9);
    history.close();
    workspace.submit("123");
    CHECK(history.open(QIODevice::ReadOnly));
    CHECK(history.readAll().endsWith("external\n123\n"));
    history.close();
    CHECK(history.remove());
    CHECK(!workspace.sessions.persist() && !history.exists());
    D pending{D::Create, {}, {}, "pending", "<< 1 + >>"};
    const auto depth = engine.undoDepth();
    CHECK(!workspace.editDefinition("stale", pending).error.isEmpty());
    auto result = workspace.editDefinition("work", pending);
    CHECK(result.error.isEmpty() && !result.persisted);
    CHECK(engine.program("pending") == pending.source && engine.undoDepth() == depth + 1);
    pending.action = D::Replace;
    pending.expected = pending.source;
    CHECK(!workspace.editDefinition("work", pending).persisted && engine.undoDepth() == depth + 1);
    CHECK(QFile::rename(base + "work/session", base + "backup"));
    CHECK(QFile::link(base + "original", base + "work/session"));
    workspace.submit("2718");
    CHECK(!workspace.sessions.persist());
    CHECK(QFileInfo(base + "work/session").isSymLink());
    CHECK(!workspace.sessions.finish([](const QString &, QString &) { return false; }));
    QStringList choices{"../work", "other", "rescue"};
    CHECK(workspace.sessions.finish([&](const QString &, QString &answer) {
        if (choices.isEmpty()) return false;
        answer = choices.takeFirst();
        return true;
    }));
    Backend rescued;
    Terminal::Workspace recovery(rescued, config, out, out, false);
    CHECK(recovery.sessions.open("rescue"));
    CHECK(rescued.rows(true) == engine.rows(true));
    CHECK(rescued.program("pending") == pending.source);
    CHECK(recovery.sessions.history().lines == workspace.sessions.history().lines);
    for (const QString response : {"", "-", "--fresh", "unused"}) {
        Backend initial;
        Terminal::Workspace fallback(initial, config, out, out, false);
        QString selected = "gone";
        bool fresh = false;
        int calls = 0;
        const bool started = fallback.sessions.start(selected, fresh, [&](const QString &, QString &answer) {
            answer = calls++ == 0 ? response : "+";
            return !response.isEmpty() && calls <= 2;
        });
        CHECK(started == !response.isEmpty());
        CHECK(!QFile::exists(base + "gone"));
        CHECK(fresh == (response == "--fresh"));
        if (response == "unused") CHECK(fallback.sessions.name() == "unused");
        if (response == "-") CHECK(fallback.sessions.name().isEmpty());
    }
} catch (const Failure &failure) {
    fprintf(stderr, "Line %d: %s\n", failure.line, failure.condition);
    return 1;
}
