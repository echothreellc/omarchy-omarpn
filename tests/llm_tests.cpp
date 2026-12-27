#include "vectorcache.h"
#include <QThread>
#include <QTemporaryDir>
#include <QDir>
#include "solver.h"
#include "unitdecision.h"
#include "terminal.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <cstdio>
#include <cstdlib>

using namespace Terminal::Llm;

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); std::exit(1); \
} } while (false)

// Capture real Qt requests on a private, ephemeral loopback port. No user settings.
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Terminal::Config settings;
    CHECK(!settings.assign("llm_retrieval_cache", "memory"));
    const auto lookup = [&](const QString &text) { return Terminal::Knowledge::select(text, settings); };
    CHECK(settings.value("llm_retrieval_count") == "2" && settings.value("llm_retrieval_budget") == "512");
    CHECK(settings.value("llm_cache_days") == "90" && settings.value("llm_cache_mib") == "32");
    CHECK(settings.assign("llm_cache_days","0") && !settings.assign("llm_cache_days","-1"));
    CHECK(settings.assign("llm_cache_mib","1") && !settings.assign("llm_cache_mib","65"));
    CHECK(lookup("20% of 450").mode == "off");
    CHECK(settings.assign("llm_retrieval_mode", "keywords"));
    CHECK(lookup("20% of 450").ids == QStringList{"percent.of"});
    for (const auto question : {"convert 5 tablespoon to teaspoons", "Convert 12 teaspoons to tablespoons."}) {
        auto kitchen = lookup(question);
        CHECK(kitchen.ids == QStringList{"convert.kitchen"});
        kitchen.adaptExamples("volume", 512);
        CHECK(kitchen.hints.first().contains(R"({"rpn":"2_tbsp","target":"tsp"})"));
    }

    auto tip = lookup("Find just the tip on a $90 meal at 12%.");
    CHECK(tip.ids == QStringList{"percent.tipamount"});
    tip.functions.tokens << "%";
    tip.adaptExamples({}, 512);
    CHECK(tip.hints.first().contains(R"({"rpn":"48 15 * 100 /"})"));
    CHECK(lookup("Total bill including the tip").ids == QStringList{"percent.tip"});
    CHECK(lookup("Total including tax").ids == QStringList{"percent.tax"});
    const auto checkReverse = [&](const QString &question, const QString &id, const QString &rpn) {
        auto selection = lookup(question);
        selection.functions.tokens << "%";
        selection.adaptExamples({}, 512);
        CHECK(selection.ids == QStringList{id});
        CHECK(selection.hints.first().contains(QString(R"({"rpn":"%1"})").arg(rpn)));
    };
    checkReverse("Original price before discount", "percent.original", "64 1 20 100 / - /");
    checkReverse("Price before tax", "percent.pretax", "54 1 8 100 / + /");
    checkReverse("30 is 25% of what number?", "percent.base", "18 100 * 30 /");
    const auto discount = lookup("20% OFF 450");
    CHECK(discount.ids == QStringList{"percent.discount"} && discount.estimate <= 512);
    CHECK(discount.hints.first().contains("120 1 25 100 / - *") && !discount.hints.first().contains("{"));
    CHECK(lookup("20 is what percentage of 450?").ids == QStringList{"percent.share"});
    CHECK(lookup("Percentage increase from 20 to 450?").ids == QStringList{"percent.increase"});
    CHECK(lookup("How much do I save at 20% off?").ids == QStringList{"percent.savings"});
    CHECK(lookup("Average speed and unit price").reason == "ambiguous");
    CHECK(lookup("unit prices").ids.isEmpty() && lookup("percent").ids.isEmpty());
    CHECK(lookup("Fixed fee plus price per item").ids.size() == 2);
    CHECK(settings.assign("llm_retrieval_count", "1"));
    CHECK(lookup("Fixed fee plus price per item").ids.size() == 1);
    CHECK(settings.assign("llm_retrieval_budget", "8"));
    CHECK(lookup("20% off").reason == "reference budget");
    CHECK(!settings.assign("llm_retrieval_mode", "off"));
    settings.saved.remove("llm_retrieval_mode");
    CHECK(lookup("20% off").mode == "off" && lookup("20% off").ids.isEmpty());
    CHECK(Terminal::Knowledge::help("sale price").usage.startsWith("percent.discount"));
    {
        using namespace Terminal::Knowledge;
        const auto found = discover("sine and cosine of 30 plus log10", {}, FunctionMode::Lexical, "RAD");
        CHECK(found.tokens.contains("sin") && found.tokens.contains("cos") && found.tokens.contains("log"));
        CHECK(found.lines.join("").contains("RAD") && found.estimate <= 512);
        CHECK(discover("square root", {}, FunctionMode::Lexical, "DEG").tokens.isEmpty());
        CHECK(discover("log10", {}, FunctionMode::Lexical, "DEG", 1).tokens.isEmpty());
        CHECK(discover("log10", {}, FunctionMode::Base, "DEG").tokens.isEmpty());
        CHECK(discover("sin", {}, FunctionMode::Lexical, {}).tokens.isEmpty());
        CHECK(discover("anything", {}, FunctionMode::Full, "DEG").tokens.size() == 21);
        QMap<QString,double> scores{{"natural-log", .8}, {"absolute", .8}, {"power", .2}};
        auto vector = discover("growth", scores, FunctionMode::Dynamic, "DEG");
        CHECK(vector.tokens == QStringList({"abs", "ln"}));
        vector.dropLast();
        CHECK(vector.tokens == QStringList{"abs"} && vector.lines.first().toUtf8().size() == vector.estimate);
        CHECK(discover("unrelated", {{"absolute",.1}}, FunctionMode::Dynamic, "DEG").tokens.isEmpty());
    }
    {
        using namespace Restricted;
        QStringList allowed;
        for (const auto &op : functions()) {
            allowed << op.token;
            auto tokens = op.example;
            if (op.keepsY) tokens << "-";
            const auto value = Calculation::evaluate(Profile::Story, tokens, {}, QDeadlineTimer::Forever, allowed);
            CHECK(value.error() == Restricted::Error::None);
            CHECK(value.display() == (op.keepsY ? "170" : op.expected));
            CHECK(Calculation::evaluate(Profile::Story, tokens).error() == Restricted::Error::InvalidToken);
            const QStringList approved{"^", "square", "root", "ln", "log", "logx", "exp", "ten", "abs", "neg", "inv", "fact", "pi", "euler", "sin", "cos", "tan", "asin", "acos", "atan"};
            CHECK(Calculation::evaluate(Profile::MCP, tokens, {}, QDeadlineTimer::Forever, allowed).error() ==
                  (approved.contains(op.token) ? Restricted::Error::None : Restricted::Error::InvalidToken));
        }
        auto run = [&](QStringList tokens, unsigned long turn = 360) {
            return Calculation::evaluate(Profile::Story, tokens, {}, QDeadlineTimer::Forever, allowed, turn);
        };
        CHECK(run({"30","sin"}).fullText() == "0.5");
        CHECK(run({"100","sin"}, 400).fullText() == "1");
        CHECK(run({"pi","2","/","sin"}, 0).fullText() == "1");
        CHECK(run({"-1","ln"}).arithmeticError() == Decimal::Error::LogArgument);
        CHECK(run({"1","2","asin"}).error() == Restricted::Error::ResultCount);
        CHECK(run({"2","asin"}).arithmeticError() == Decimal::Error::InverseTrig);
        CHECK(run({"1","%"}).error() == Restricted::Error::Underflow);
        CHECK(run({"200","15","%"}).error() == Restricted::Error::ResultCount);
        CHECK(run({"151","fact"}).error() == Restricted::Error::Magnitude);
        CHECK(run({"2","4097","^"}).error() == Restricted::Error::Magnitude);
        CHECK(run({"9","0.00001","root"}).error() == Restricted::Error::Magnitude);
        CHECK(run({"5","-1","^"}).fullText() == "0.2");
        CHECK(run({"25","2","root"}).fullText() == "5");
    }
    const auto prompt = storyRequest("private question");
    CHECK(prompt.input == "private question" && !prompt.instructions.contains(prompt.input));
    CHECK(prompt.instructions == storyRequest("other").instructions);
    CHECK(prompt.instructions.startsWith("OmaRPN prompt=22 schema=4 catalog=2\n"));
    const auto sample = parseProposal(prompt.instructions.section('\n', 3, 3));
    CHECK(sample.outcome == Outcome::Solved && sample.unit.isEmpty());
    CHECK(Restricted::Calculation::evaluate(Restricted::Profile::Story, sample.tokens).fullText() == "9");
    CHECK(parseProposal(R"({"rpn":"A B /","unit":"rate"})").unit == "rate");
    CHECK(parseProposal(R"({"rpn":"1","tokens":["2"]})").error == Error::Invalid);
    CHECK(parseProposal(R"({"rpn":"1","status":"unsupported"})").error == Error::Invalid);
    CHECK(parseProposal(R"({"rpn":"1","script":"quit"})").error == Error::Invalid);
    CHECK(parseProposal(R"({"rpn":" "})").error == Error::Invalid);
    CHECK(parseProposal(R"({"rpn":"7\t2\n×  3 ÷ 1 −"})").tokens.join(" ") == "7 2 * 3 / 1 -");
    CHECK(parseProposal(R"({"rpn":"7\u001b2"})").error == Error::Invalid);
    const QStringList answers{"9", "5", "14", "3.5", "3"};
    CHECK(prompt.instructions.count("Example") == 1);
    int example = 0;
    for (const auto &op : Restricted::catalog(Restricted::Profile::Story)) {
        CHECK(prompt.instructions.contains(op.inputs() + op.token + "  " + op.description));
        const auto result = Restricted::Calculation::evaluate(Restricted::Profile::Story, op.example);
        CHECK(example < answers.size() && result.fullText() == answers[example]);
        CHECK(op.expected == answers[example++]);
    }
    CHECK(example == answers.size());
    Terminal::Config config;
    Client client(config);
    Request chat;
    chat.instructions = "Return JSON.";
    chat.input = "2 + 2";
    const auto yes = [](const QString &) { return true; };
    CHECK(client.start(chat, yes, [](Response) {}) == Error::Disabled);

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        fprintf(stderr, "Loopback fixture could not listen: %s\n", qPrintable(server.errorString()));
        return EXIT_FAILURE;
    }
    const auto origin = "http://127.0.0.1:" + QString::number(server.serverPort());
    CHECK(config.assign("llm_url", origin + "/prefix/"));
    CHECK(config.assign("llm_model", "test"));
    CHECK(config.assign("llm_api_key_env", "OMARPN_FIXTURE_KEY"));
    qunsetenv("OMARPN_FIXTURE_KEY");
    client.configure(config);
    CHECK(client.start(chat, {}, [](Response) {}) == Error::Credential);
    CHECK(client.start(chat, yes, [](Response) {}) == Error::Credential);
    qputenv("OMARPN_FIXTURE_KEY", "fixture-only");
    CHECK(config.assign("llm_context_size", "4096"));
    client.configure(config);
    CHECK(client.start(chat, yes, [](Response) {}) == Error::Budget);
    CHECK(config.assign("llm_context_size", "8192"));
    client.configure(config);

    QByteArray wire, response;
    int requests = 0;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        auto *peer = server.nextPendingConnection();
        QObject::connect(peer, &QTcpSocket::readyRead, peer, [&, peer] {
            wire += peer->readAll();
            const auto split = wire.indexOf("\r\n\r\n");
            if (split < 0) return;
            const auto headers = wire.left(split).toLower();
            const auto length = headers.indexOf("content-length: ");
            if (length >= 0 && wire.size() < split + 4 + headers.mid(length + 16).split('\r').first().toInt()) return;
            ++requests;
            if (response.isEmpty()) return;
            peer->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                        QByteArray::number(response.size()) + "\r\n\r\n" + response);
            peer->disconnectFromHost();
        });
    });
    auto run = [&](Request request, const QByteArray &fixture) {
        wire.clear();
        response = fixture;
        const auto before = requests;
        Response answer;
        QEventLoop loop;
        int calls = 0;
        CHECK(client.start(request, yes, [&](Response result) {
            ++calls;
            answer = result;
            loop.quit();
        }) == Error::None);
        CHECK(client.busy() && client.start(request, yes, [](Response) {}) == Error::Busy);
        QTimer::singleShot(3000, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(!client.busy() && calls == 1 && requests == before + 1);
        CHECK(wire.contains("Authorization: Bearer fixture-only\r\n"));
        return answer;
    };
    auto body = [&] { return QJsonDocument::fromJson(wire.mid(wire.indexOf("\r\n\r\n") + 4)).object(); };
    const auto openai = R"({"choices":[{"finish_reason":"stop","message":{"role":"assistant","content":"{}","reasoning":"hidden"}}],"usage":{"completion_tokens":5}})";
    auto usage = [&] { return client.diagnostics("usage", {}).simplified(); };
    CHECK(usage().contains("No requests yet."));
    auto answer = run(chat, openai);
    CHECK(usage().contains("test 1 ? 5") && usage().contains("Total 1 ? 5"));
    CHECK(answer.error == Error::None && answer.content == "{}" && answer.outputTokens == 5);
    CHECK(wire.startsWith("POST /prefix/chat/completions "));
    CHECK(body()["max_completion_tokens"] == 4096 && body()["messages"].toArray().size() == 2);
    CHECK(!body().contains("temperature") && !body().contains("options") && !body()["stream"].toBool(true));
    CHECK(!QJsonDocument(body()).toJson().contains("fixture-only"));
    CHECK(run(chat, R"({"choices":[{"finish_reason":"length"}],"usage":{"prompt_tokens":7,"completion_tokens":0}})").error == Error::Truncated);
    CHECK(usage().contains("test 2 7+ 5"));
    CHECK(run(chat, "bad").error == Error::Invalid);
    CHECK(usage().contains("test 3 7+ 5+"));
    CHECK(run(chat, QByteArray(131073, 'x')).error == Error::TooLarge);

    CHECK(config.assign("llm_provider", "ollama"));
    CHECK(config.assign("llm_temperature", "0"));
    client.configure(config);
    const auto native = R"({"done":true,"done_reason":"stop","message":{"role":"assistant","content":"{}","thinking":"hidden"}})";
    CHECK(run(chat, native).content == "{}");
    CHECK(wire.startsWith("POST /prefix/api/chat "));
    const auto options = body()["options"].toObject();
    CHECK(options["num_ctx"] == 8192 && options["num_predict"] == 4096 && options["temperature"] == 0);
    CHECK(!body().contains("max_completion_tokens") && body()["format"] == "json");

    CHECK(!body().contains("think") && !body().contains("keep_alive"));
    CHECK(run(storyRequest("test"), native).error == Error::None);
    CHECK(body()["format"] == "json");
    CHECK(config.assign("llm_keep_alive", "5m"));
    CHECK(config.assign("llm_decision_keep_alive", "0"));
    CHECK(config.assign("llm_embedding_keep_alive", "45s"));
    CHECK(!config.assign("llm_keep_alive", "-1") && !config.assign("llm_keep_alive", "10h"));
    CHECK(config.assign("llm_thinking", "on") && config.assign("llm_decision_thinking", "off"));
    CHECK(config.assign("llm_decision_model", "classifier") && config.assign("llm_embedding_model", "embed"));
    client.configure(config);
    CHECK(!config.assign("llm_retrieval_backend", "cpp"));
    const bool vectors = Cache::vectorAvailable();
    CHECK(client.retrieval("status", {}, {}, {}).contains("sqlite-vec unavailable") == !vectors);
    const auto initialStatus = client.retrieval("status", {}, {}, {});
    CHECK(initialStatus.contains("database_bytes = unknown") && initialStatus.contains("rebuild_requests = 14"));
    CHECK(!initialStatus.contains("fixture-only"));
    Request models;
    models.operation = Operation::Models;
    const auto tags = QByteArray("{\"models\":[{\"name\":\"test:latest\",\"digest\":\"") + QByteArray(64, 'a') + "\"}]}";
    CHECK(run(models, tags).models == QStringList{"test:latest"});
    CHECK(usage().contains("Model listing 1 — —"));
    CHECK(wire.startsWith("GET /prefix/api/tags "));
    Request show;
    show.operation = Operation::Show;
    CHECK(run(show, R"({"capabilities":["tools"],"thinking":{"values":["low","medium","high"]},"model_info":{"general.architecture":"test","test.context_length":8192}})").error == Error::None);
    CHECK(wire.startsWith("POST /prefix/api/show "));
    CHECK(client.capabilities().simplified().contains("Max context Advertised 8192"));
    CHECK(run(chat, native).error == Error::None);
    CHECK(body()["think"] == "medium" && body()["keep_alive"] == "5m");
    CHECK(client.status().contains("llm_thinking_sent = think=medium"));
    CHECK(client.status().contains("llm_thinking_effective = unknown"));
    CHECK(!client.status().contains("hidden") && !client.capabilities().contains("hidden"));
    CHECK(run(models, QByteArray(tags).replace(QByteArray(64, 'a'), QByteArray(64, 'b'))).error == Error::None);
    CHECK(!client.capabilities().contains("Advertised 8192"));
    CHECK(run(chat, native).error == Error::None && body()["think"] == true);
    auto decision = chat;
    decision.role = Role::Decision;
    CHECK(run(decision, native).error == Error::None);
    CHECK(body()["think"] == false && body()["keep_alive"] == 0 && body()["options"].toObject()["num_predict"] == 64);
    auto system = decision;
    system.operation = Operation::SystemOne;
    const auto questions = UnitDecision::questions();
    CHECK(questions.size() == 20 && questions.contains("ambiguous") && questions.contains("no_units_used"));
    CHECK(questions["no_units_used"].toObject()["instructions"].toString().contains("3 * 8"));
    const auto plainChoice = UnitDecision::questions({"area", "no_units_used"});
    CHECK(plainChoice["units"].toObject()["instructions"].toString().contains("Choose no_units_used"));
    const auto physicalChoice = UnitDecision::questions({"length", "area"});
    CHECK(!physicalChoice["units"].toObject()["instructions"].toString().contains("no_units_used"));
    QStringList symbols;
    for (auto it = questions.begin(); it != questions.end(); ++it) {
        if (it.key() == "plain_arithmetic") {
            CHECK(it.value().toObject()["type"] == "noul");
            CHECK(it.value().toObject()["criteria"].toObject().size() == 2);
            continue;
        }
        CHECK(it.value().toObject().value("type") == "score");
        CHECK(it.value().toObject().value("criteria").toArray().size() == 2);
        if (!UnitDecision::isPhysical(it.key())) continue;
        CHECK(it.value().toObject()["instructions"].toString().contains("Require a measurement context"));
        const auto hint = UnitDecision::hint(it.key());
        CHECK(hint.contains("Problem category: " + it.key()));
        CHECK(hint.contains("every given number") && hint.contains("interpretation field"));
        CHECK(hint.contains("original measured quantity unchanged in rpn"));
        CHECK(hint.contains("Never divide by the target unit to convert"));
        CHECK(hint.contains("For target copy ONLY the symbol after ="));
        CHECK(hint.contains("single token: number_symbol") && hint.contains("underscore, never a space"));
        CHECK(!hint.contains("Example:") && !hint.contains("Correct:") && !hint.contains("\"rpn\""));
        CHECK(hint.contains("Copy each symbol exactly") && hint.contains("ask for clarification"));
        const auto list = hint.section("Allowed units:\n",1).section("\n\n",0,0);
        QStringList targets;
        for (const auto &pair : list.split('\n')) {
            CHECK(pair.count(" = ") == 1 && !pair.startsWith(' '));
            symbols << pair.section(" = ",1);
            targets << symbols.last();
            CHECK(UnitDecision::unitName(symbols.last()) == pair.section(" = ",0,0));
        }
        CHECK(hint.contains("target must be exactly one of: " + targets.join(", ") + '\n'));
    }
    CHECK(!UnitDecision::hint("currency").contains("target must be"));
    auto registry = Decimal::unitSymbols();
    registry.sort();
    symbols.sort();
    CHECK(symbols == registry);
    auto scores = [&](const QString &winner, double first, double second) {
        QJsonObject answers;
        for (auto it = questions.begin(); it != questions.end(); ++it)
            if (it.key() != "plain_arithmetic") answers.insert(it.key(), QJsonObject{{"type","score"},
                {"score",it.key() == winner ? first : it.key() == "area" ? second : 0.01}});
        answers.insert("plain_arithmetic", QJsonObject{{"type","noul"},{"noul",0.01}});
        return answers;
    };
    auto scored = [](QJsonObject answers) {
        return QJsonDocument(QJsonObject{{"answers",answers},
            {"usage",QJsonObject{{"input_tokens",56},{"output_tokens",0}}}}).toJson(QJsonDocument::Compact);
    };
    const auto length = scores("length",.90,.75);
    const auto classification = run(system, scored(length));
    CHECK(classification.error == Error::None && classification.inputTokens == 56);
    CHECK(usage().contains("classifier 2 56+ 0+"));
    CHECK(UnitDecision::winner(classification.unitScores) == "length");
    CHECK(wire.startsWith("POST /prefix/v1/systemone ") && body()["state"] == system.input);
    CHECK(body()["questions"].toObject() == questions && !body().contains("messages"));
    CHECK(run(system, R"({"answers":{}})").error == Error::Invalid);
    for (const auto &invalid : {QJsonValue(-.01),QJsonValue(1.01),QJsonValue("0.95"),QJsonValue(true)}) {
        auto malformed = length;
        malformed.insert("area", QJsonObject{{"type","score"},{"score",invalid}});
        CHECK(UnitDecision::decode(malformed).isEmpty());
        malformed = length;
        malformed.insert("plain_arithmetic", QJsonObject{{"type","noul"},{"noul",invalid}});
        CHECK(UnitDecision::decode(malformed).isEmpty());
    }
    auto arithmeticScores = length;
    arithmeticScores.remove("plain_arithmetic");
    CHECK(UnitDecision::decode(arithmeticScores).isEmpty());
    arithmeticScores.insert("plain_arithmetic", QJsonObject{{"type","noul"},{"noul",.899}});
    CHECK(UnitDecision::shortlist(UnitDecision::decode(arithmeticScores)) == QStringList{"length"});
    arithmeticScores.insert("plain_arithmetic", QJsonObject{{"type","noul"},{"noul",.90}});
    CHECK(UnitDecision::shortlist(UnitDecision::decode(arithmeticScores)) == QStringList{"no_units_used"});
    auto wrongKey = length;
    wrongKey.insert("untrusted", wrongKey.take("length"));
    CHECK(UnitDecision::decode(wrongKey).isEmpty());
    CHECK(UnitDecision::shortlist(classification.unitScores) == QStringList{"length"});
    auto choiceReply = [&](const QString &choice, double length, double area) {
        return scored({{"units", QJsonObject{{"type","choice"},{"choice",choice},
            {"probabilities", QJsonObject{{"length",length},{"area",area}}}}}});
    };
    system.unitFinalists = QStringList{"area","length"};
    auto picked = run(system, choiceReply("length",.70,.30));
    CHECK(picked.error == Error::None && UnitDecision::winner(picked.unitScores) == "length");
    const auto reduced = body()["questions"].toObject();
    CHECK(reduced.size() == 1 && reduced["units"].toObject()["type"] == "choice");
    CHECK(reduced["units"].toObject()["criteria"].toObject().keys() == system.unitFinalists);
    CHECK(run(system, choiceReply("speed",.80,.20)).error == Error::Invalid);
    CHECK(run(system, choiceReply("area",.80,.20)).error == Error::Invalid);
    CHECK(run(system, choiceReply("length",.95,.30)).error == Error::Invalid);
    CHECK(UnitDecision::winner({{"length",.70},{"area",.55}}) == "length");
    CHECK(UnitDecision::winner({{"length",.70},{"area",.551}}) == "ambiguous");
    auto embed = chat;
    embed.role = Role::Embedding;
    embed.operation = Operation::Embed;
    CHECK(run(embed, R"({"embeddings":[[1,0]],"prompt_eval_count":13})").embedding.size() == 2);
    CHECK(usage().contains("embed 1 13 ?"));
    CHECK(wire.startsWith("POST /prefix/api/embed ") && body()["keep_alive"] == "45s");
    CHECK(!body().contains("think") && !body().contains("messages") && body()["truncate"] == false);
    CHECK(run(show, R"({"thinking":{"values":[false]}})").error == Error::None);
    CHECK(client.start(chat, yes, [](Response) {}) == Error::Unsupported);

    CHECK(config.assign("llm_provider", "openai"));
    client.configure(config);
    CHECK(run(chat, openai).error == Error::None && body()["reasoning_effort"] == "medium");
    CHECK(run(decision, openai).error == Error::None && body()["reasoning_effort"] == "none");
    CHECK(!body().contains("keep_alive"));
    CHECK(run(embed, R"({"data":[{"embedding":[1,0]}]})").embedding.size() == 2);
    auto batch = embed;
    batch.batch = {"first", "second"};
    CHECK(run(batch, R"({"data":[{"index":0,"embedding":[0,0]},{"index":1,"embedding":[1,0]}]})").error == Error::Invalid);
    CHECK(run(batch, R"({"data":[{"index":1,"embedding":[1]},{"index":1,"embedding":[1]}]})").error == Error::Invalid);
    CHECK(run(batch, R"({"data":[{"index":0,"embedding":[1]},{"index":1,"embedding":[1,0]}]})").error == Error::Invalid);
    CHECK(run(batch, R"({"data":[{"index":0,"embedding":[1]}]})").error == Error::Invalid);
    const auto ordered = run(batch, R"({"data":[{"index":1,"embedding":[3,4]},{"index":0,"embedding":[1,0]}]})");
    CHECK(ordered.vectors == QList<float>({1, 0, .6f, .8f}));
    const QList<Candidate> close{{"percent.of", .72}, {"percent.discount", .71}};
    CHECK(choose(close, "20% off", false, 512, "nomic-embed-text").ids.isEmpty());
    CHECK(choose(close, "20% off", true, 512, "nomic-embed-text").ids == QStringList{"percent.discount"});
    CHECK(choose(close, "20% of", true, 512, "nomic-embed-text").ids == QStringList{"percent.of"});
    CHECK(choose(close, "20% off", true, 1, "nomic-embed-text").ids.isEmpty());
    CHECK(choose({{"percent.of", .1}}, "20% of", true, 512, "nomic-embed-text").ids.isEmpty());
    const QList<Candidate> mass{{"rate.density", .67650}, {"convert.mass", .67629}};
    CHECK(choose(mass, {}, false, 512, "nomic-embed-text").reason == "ambiguous");
    for (bool hybrid : {false, true}) {
        QList<Candidate> eligible;
        auto selected = choose(mass, {}, hybrid, 512, "nomic-embed-text", &eligible, "mass");
        CHECK(eligible.size() == 1 && selected.ids == QStringList{"convert.mass"});
        CHECK(selected.details.contains("category = mass  eligible = 1"));
        selected.adaptExamples("mass", 512);
        CHECK(selected.hints.first().contains("4_kg 125_g +"));
        CHECK(choose(mass, {}, hybrid, 512, "nomic-embed-text", nullptr, "electrical").reason == "no category examples");
        CHECK(choose({{"convert.mass", .5}}, {}, hybrid, 512, "nomic-embed-text", nullptr, "mass").reason == "low similarity");
        CHECK(choose({{"rate.speed", .8},{"multi.roundtrip", .79}}, {}, hybrid, 512,
                     "nomic-embed-text", nullptr, "speed").reason == "ambiguous");
    }
    const QList<Candidate> threshold{{"rate.speed", .620}, {"multi.roundtrip", .605}};
    CHECK(choose(threshold, {}, false, 512, "nomic-embed-text:v1.5", nullptr, "speed").ids == QStringList{"rate.speed"});
    CHECK(choose({{"rate.speed", .6199}}, {}, false, 512, "nomic-embed-text", nullptr, "speed").reason == "low similarity");
    CHECK(choose({{"rate.speed", .620}, {"multi.roundtrip", .6051}}, {}, false, 512,
                 "nomic-embed-text", nullptr, "speed").reason == "ambiguous");
    CHECK(choose(threshold, {}, false, 512, "nomic-embed-text").reason == "low similarity");
    CHECK(choose(threshold, {}, true, 512, "nomic-embed-text", nullptr, "speed").reason == "ambiguous");
    CHECK(choose(threshold, {}, false, 512, "other", nullptr, "speed").reason == "low similarity");
    CHECK(choose({{"percent.of", .70}, {"percent.more", .68}}, {}, false, 512, "nomic-embed-text").reason == "ambiguous");
    auto sale = choose({{"multi.sale", .9}}, "discount then tax", false, 512, "nomic-embed-text");
    CHECK(sale.percentageGuide("currency").isEmpty());
    sale.adaptExamples({}, 512);
    CHECK(sale.hints.first().contains("200 1 10 100 / - *"));
    sale.functions.tokens << "%";
    CHECK(!sale.percentageGuide({}).isEmpty());
    CHECK(sale.percentageGuide("currency") == sale.percentageGuide({}));
    sale.adaptExamples({}, 512);
    CHECK(sale.hints.first().contains("200 10 % - 5 % +") && sale.estimate == sale.hints.first().toUtf8().size());
    auto travel = choose({{"rate.speed", .9}}, "average speed", true, 512, "nomic-embed-text");
    travel.adaptExamples("speed", 512);
    CHECK(travel.hints.first().contains("165_km 2_hr 30_min + /") &&
          travel.hints.first().contains(R"("target":"km/hr")") && !travel.hints.first().contains("convert"));
    auto tight = travel;
    tight.adaptExamples("speed", travel.estimate - 1);
    CHECK(tight.ids.isEmpty() && tight.hints.isEmpty() && tight.estimate == 0 && tight.reason == "reference budget");
    travel.adaptExamples("temperature", 512);
    CHECK(travel.ids.isEmpty() && travel.hints.isEmpty() && travel.estimate == 0);
    Index tie;
    tie.ids = {"z", "a"};
    tie.dimension = 2;
    tie.values = {1, 0, 1, 0};
    const auto ranked = Cache::rank(tie, {1, 0});
    if (vectors) {
        CHECK(ranked.size() == 2 && ranked.first().id == "a");
        tie.values = {-1, 0, 0, 1};
        const auto scores = Cache::rank(tie, {1, 0});
        CHECK(scores.size() == 2 && scores.first().score == 0 && scores.last().score == -1);
        CHECK(Cache::rank(tie, {1}).isEmpty());
        CHECK(Cache::rank(tie, {0, 0}).isEmpty());
    } else CHECK(ranked.isEmpty());
    CHECK(!body().contains("reasoning_effort") && !body().contains("keep_alive"));
    CHECK(run(models, R"({"data":[{"id":"model-1"}]})").models == QStringList{"model-1"});
    CHECK(wire.startsWith("GET /prefix/models "));
    CHECK(run(models, R"({"data":[{"id":"bad\u001b[31m"}]})").error == Error::Invalid);

    Backend engine;
    QString text;
    QTextStream output(&text);
    Terminal::Workspace workspace(engine, config, output, output, false);
    const auto original = engine.saveWithHistory();
    const auto count = requests;
    workspace.confirmModel = [](const QString &) { CHECK(false); return false; };
    workspace.waitForModel = [&](Client &pending) {
        wire.clear();
        const auto index = requests - count;
        if (index == 0) response = R"({"data":[{"id":"test"}]})";
        else if (index == 3) response = R"({"data":[{"embedding":[1,0]}]})";
        else response = R"({"choices":[{"finish_reason":"stop","message":{"role":"assistant","content":"{\"answer\":4}"}}]})";
        QDeadlineTimer limit(2000);
        while (pending.busy() && !limit.hasExpired()) QCoreApplication::processEvents();
        if (index == 1 || index == 2) CHECK(body()["response_format"].toObject()["type"] == "json_schema");
    };
    const auto blocker = workspace.askBlocker();
    CHECK(blocker.isEmpty() == vectors);
    CHECK(blocker.contains("yay -S --needed sqlite-vec") == (Cache::probeVector() == Cache::VectorStatus::Missing));
    CHECK(workspace.askConfigured());
    workspace.submit("/llm status");
    CHECK(text.contains(vectors ? "Local readiness         Ready" : "Local readiness         Blocked"));
    CHECK(engine.saveWithHistory() == original);
    workspace.submit("/llm capabilities");
    CHECK(requests == count);
    workspace.submit("/llm capabilities test");
    CHECK(requests == count + 4 && text.simplified().contains("✓ JSON schema Example passed, enforcement unknown") &&
          text.simplified().contains("✓ Embeddings Verified"));
    const auto report = workspace.llm.diagnostics("usage", {}).simplified();
    CHECK(report.contains("Total 4 ? ?") && report.contains("embed 1 ? ?"));
    CHECK(!report.contains("fixture-only") && requests == count + 4);
    // The public batch grants neither personal-question nor model-list consent.
    auto remote = config;
    CHECK(remote.assign("llm_url", "https://models.example.org/v1"));
    workspace.llm.configure(remote);
    auto question = chat;
    question.input = "private-question";
    CHECK(workspace.llm.start(question, {}, [](Response) {}) == Error::Consent);
    CHECK(workspace.llm.start(embed, {}, [](Response) {}) == Error::Consent);
    CHECK(workspace.llm.start(models, {}, [](Response) {}) == Error::Consent);
    CHECK(workspace.llm.authorize([](const QString &prompt) { return prompt.contains("your questions"); }));
    CHECK(workspace.llm.start(models, {}, [](Response) {}) == Error::Consent);
    workspace.llm.configure(config);
    CHECK(workspace.llm.start(question, {}, [](Response r) { CHECK(r.error == Error::Cancelled); }) == Error::None);
    workspace.llm.configure(remote);
    CHECK(!workspace.llm.busy() && workspace.llm.start(question, {}, [](Response) {}) == Error::Consent);
    CHECK(workspace.llm.diagnostics("usage", {}).simplified().contains("Total 5 ? ?"));
    CHECK(!workspace.llm.authorize([&](const QString &) { workspace.llm.configure(config); return true; }));
    CHECK(engine.saveWithHistory() == original && workspace.sessions.history().lines.isEmpty() && engine.results().isEmpty());

    CHECK(strictObject(R"({"a":[{"x":1},{"x":2}]})").size() == 1);
    CHECK(strictObject(R"({"a":[{"x":1,"\u0078":2}]})").isEmpty());
    CHECK(strictObject(QByteArray(17, '[') + QByteArray(17, ']')).isEmpty());
    const QString solved = R"({"status":"solved","interpretation":"discount","assumptions":["before tax"],"unit":"USD","tokens":["100","20","100","/","*"]})";
    const auto arithmetic = QString(solved).replace(R"("20","100")", R"("20","0")");
    QTemporaryDir root(QDir::currentPath() + "/solver-XXXXXX");
    CHECK(root.isValid());
    qputenv("XDG_CONFIG_HOME", root.path().toUtf8());
    qputenv("XDG_STATE_HOME", root.path().toUtf8());
    qputenv("XDG_CACHE_HOME", root.path().toUtf8());
    if (vectors) {
        client.configure(config);
        auto probe = [&](QByteArray values) {
            return client.retrieval("probe", {}, yes, [&](Client &pending) {
                wire.clear();
                response = R"({"data":[{"embedding":)" + values + "}]}";
                QDeadlineTimer limit(2000);
                while (pending.busy() && !limit.hasExpired()) QCoreApplication::processEvents();
            });
        };
        CHECK(probe("[1,0]") == "probe = recorded");
        CHECK(probe("[1,0.001]") == "probe = match");
        CHECK(probe("[0,1]") == "probe = model change suspected");
        CHECK(probe("[1,0]") == "probe = match");
        const auto listing = QByteArray(R"({"data":[{"id":"embed","revision":"v2","digest":")") + QByteArray(64,'a') + R"("}]})";
        CHECK(run(models,listing).revisions.value("embed") == QString(64,'a'));
        CHECK(probe("[]") == "probe = revision available");
        CHECK(run(models,QByteArray(listing).replace(QByteArray(64,'a'),QByteArray(64,'b'))).revisions.value("embed") == QString(64,'b'));
        CHECK(run(models,R"({"data":[{"id":"embed","revision":"v2","created":1}]})").revisions.value("embed") == "v2");
    }
    using Terminal::Workspace;
    using Status = Workspace::StoryStatus;
    CHECK(config.assign("llm_retrieval_mode", "keywords"));
    for (const QString mode : {"preview", "session"}) {
        CHECK(config.assign("llm_execution", mode));
        CHECK(config.assign("llm_timeout", "1"));
        CHECK(!config.assign("llm_retries", "0"));
        {
            Backend calc;
            Workspace solver(calc, config, output, output, false);
            CHECK(solver.sessions.open(mode, [](const QString &, QString &) { return true; }));
            const auto empty = calc.saveWithHistory();
            solver.confirmModel = yes;
            QStringList replies;
            int delay = 0;
            bool stale = false;
            solver.waitForModel = [&](Client &pending) {
                CHECK(!replies.isEmpty());
                wire.clear();
                const auto content = replies.takeFirst();
                if (content == "cancel") return;
                QJsonObject message{{"role","assistant"},{"content",content},{"reasoning","private-trace"}};
                QJsonObject choice{{"finish_reason","stop"},{"message",message}};
                QJsonObject usage{{"prompt_tokens", 11}, {"completion_tokens", 7}};
                response = QJsonDocument(QJsonObject{{"choices",QJsonArray{choice}}, {"usage",usage}}).toJson();
                if (content.startsWith("{\"answers\":")) response = content.toUtf8();
                if (content == "timeout") response.clear();
                QDeadlineTimer limit(2500);
                while (pending.busy() && !limit.hasExpired()) QCoreApplication::processEvents();
                CHECK(!pending.busy());
                if (delay) QThread::msleep(delay);
                if (stale) solver.discardStory();
            };
            auto solve = [&](QStringList fixtures, const QString &question = "price after discount?\u001b\u202e") {
                const int before = requests;
                const int expected = fixtures.first() == "cancel" ? 0 : fixtures.size();
                replies = fixtures;
                auto answer = solver.solveStory(question);
                CHECK(replies.isEmpty() && requests == before + expected);
                CHECK(calc.saveWithHistory() == empty && solver.sessions.history().lines.isEmpty());
                CHECK(calc.results(true).isEmpty());
                return answer;
            };
            CHECK(config.assign("llm_decision_model", "classifier"));
            solver.llm.configure(config);
            CHECK(solve({R"({"action":"unsupported","topic":"speed"})", solved}).id);
            CHECK(wire.contains("Possible topic: speed"));
            CHECK(solve({R"({"action":"calculate","topic":"inject"})", solved}).id);
            CHECK(!wire.contains("Possible topic:"));
            CHECK(config.assign("llm_decision_model", "nimble:latest"));
            solver.llm.configure(config);
            CHECK(!solve({scored(length),solved}).id);
            auto division = scores("frequency",.98,.84);
            division.insert("plain_arithmetic", QJsonObject{{"type","noul"},{"noul",.95}});
            CHECK(solve({scored(division),R"({"rpn":"90 3 /"})"},"90 / 3").result == "30");
            CHECK(wire.contains("No physical units used") && !wire.contains("Allowed units:"));
            CHECK(solve({scored(length),R"({"rpn":"35_in","target":"cm"})"}).result == "88.9_cm");
            CHECK(wire.contains("Problem category: length") && wire.contains("kilometer = km"));
            CHECK(wire.contains("kilometers per hour = km/hr") && wire.contains("Copy each symbol exactly"));
            CHECK(!wire.contains("degC") && !wire.contains("Possible topic:"));
            CHECK(solve({scored(scores("no_units_used",.95,.2)),R"({"rpn":"7 2 +"})"},"7 plus 2?").id);
            CHECK(wire.contains("No physical units used") && !wire.contains("Allowed units:"));
            CHECK(solve({scored(scores("no_units_used",.955,.1)),R"({"rpn":"5 20 *"})"},"5 * 20").result == "100");
            CHECK(wire.contains("No physical units used") && !wire.contains("Allowed units:"));
            CHECK(!wire.contains("320 15 % +") && !wire.contains("39 100 * 65 /"));
            const auto checkPercentGuide = [&] {
                for (const auto &rpn : {"320 15 * 100 /","320 15 % +","320 15 % -",
                                        "66 48 - 48 / 100 *","75 63 - 75 / 100 *",
                                        "68 1 15 100 / - /","39 100 * 65 /"})
                    CHECK(wire.count(rpn) == 1);
            };
            const auto money = scores("currency",.97,.1);
            const auto percent = scores("percentage_ratio",.96,.1);
            const QString purchase = "Three $40 items, 20% off then 5% tax. Total in dollars?";
            const QString price = R"({"rpn":"3 40 * 0.8 * 1.05 *"})";
            CHECK(solve({scored(money),price},purchase).result == "100.8");
            checkPercentGuide();
            CHECK(wire.contains("currency. Use scalar RPN") && !wire.contains("Allowed units:"));
            CHECK(solve({scored(percent),R"({"rpn":"320 15 * 100 /"})"},"15% of 320?").result == "48");
            CHECK(wire.contains("percentages and ratios. Use scalar RPN"));
            checkPercentGuide();
            CHECK(solve({scored(money),R"({"rpn":"320 15 % +"})"},"Total with tax?").result == "368");
            CHECK(solve({scored(money),R"({"rpn":"320 15 % -"})"},"Discounted price?").result == "272");
            CHECK(solve({scored(percent),R"({"rpn":"66 48 - 48 / 100 *"})"}, "Growth from 48 to 66?").result == "37.5");
            CHECK(solve({scored(money),R"({"rpn":"75 63 - 75 / 100 *"})"}, "Discount rate from $75 to $63?").result == "16");
            CHECK(solve({scored(money),R"({"rpn":"68 1 15 100 / - /"})"}, "Paid $68 after 15% off. Original price?").result == "80");
            CHECK(solve({scored(percent),R"({"rpn":"39 100 * 65 /"})"}, "39 is 65% of what?").result == "60");
            CHECK(!solve({scored(money),R"({"rpn":"1_m"})"}).id);
            CHECK(!solve({scored(percent),R"({"rpn":"1","target":"s"})"}).id);
            auto competing = money;
            competing.insert("percentage_ratio",percent.value("percentage_ratio"));
            competing.insert("no_units_used",scores("no_units_used",.8,.1).value("no_units_used"));
            const auto finalists = UnitDecision::shortlist(UnitDecision::decode(competing));
            CHECK(finalists.size() == 3);
            CHECK(UnitDecision::questions(finalists)["units"].toObject()["criteria"].toObject().keys() == finalists);
            const auto pickedMoney = R"({"answers":{"units":{"type":"choice","choice":"currency","probabilities":{"currency":0.8,"percentage_ratio":0.15,"no_units_used":0.05}}}})";
            CHECK(solve({scored(competing),pickedMoney,price},purchase).result == "100.8");
            for (const auto &bad : {scores("ambiguous",.96,.1), scores("length",.75,.1)})
                CHECK(solve({scored(bad)}).error == Error::AmbiguousUnits);
            const auto multiple = scored(scores("length",.95,.81));
            CHECK(solve({multiple,choiceReply("area",.30,.70),R"({"rpn":"2_m 3_m *","target":"m^2"})"}).id);
            CHECK(wire.contains("Problem category: area") && wire.contains("square kilometer = km^2") && !wire.contains("hertz = Hz"));
            CHECK(solve({multiple,choiceReply("length",.69,.31)}).error == Error::AmbiguousUnits);
            CHECK(solve({multiple,choiceReply("length",.5,.5)}).error == Error::AmbiguousUnits);
            CHECK(solve({multiple,choiceReply("speed",.95,.05)}).error == Error::Invalid);
            const QString journey = "180 miles in 2 hours and 30 minutes. Speed in mph?";
            const auto speed = solve({scored(scores("speed",.98,.1)),
                R"({"rpn":"180_mi 2_hr 30_min + /","target":"mph","interpretation":"Divide 180 mi by 2 hr plus 30 min converted to hours."})"}, journey);
            CHECK(wire.contains(journey.toUtf8()));
            CHECK(speed.id && speed.result == "72_mph" && speed.verifiedUnit == "mph" && speed.review().contains("180 mi"));
            CHECK(wire.contains("miles per hour = mph") && wire.contains("mile = mi") &&
                  wire.contains("hour = hr") && wire.contains("minute = min") && !wire.contains("gallon = gal"));
            CHECK(wire.contains("every given number") && wire.contains("Never put convert in rpn") && wire.contains("target"));
            CHECK(speed.review().contains("Result unit: miles per hour (mph)"));
            auto compound = speed;
            compound.verifiedUnit = "m/s^2";
            CHECK(compound.review().contains("Result unit: m/s^2\n\n"));
            CHECK(speed.tokens.join(" ") == "180_mi 2_hr 30_min + / 1_mph convert");
            CHECK(config.assign("llm_retrieval_mode", "keywords"));
            solver.llm.configure(config);
            CHECK(solve({scored(scores("speed",.98,.1)),R"({"rpn":"60_mi 2_hr /","target":"mph"})"},
                        "Average speed in mph over 60 miles in 2 hours?").result == "30_mph");
            CHECK(wire.contains("165_km 2_hr 30_min + /") && !wire.contains("165 2 30 60 / + /"));
            config.saved.insert("llm_retrieval_mode", "off");
            solver.llm.configure(config);
            const auto timeScore = scored(scores("time",.99,.1));
            CHECK(solve({timeScore,R"({"rpn":"1_hr 45_min +","target":"s"})"}).result == "6300_s");
            const auto reading = scored(scores("temperature",.99,.1));
            const auto interval = scored(scores("temperature_interval",.99,.1));
            for (const auto &question : {"Temperature rose by 9 °F. In °C?",
                                         "Die Temperatur sank um 9 °F. In °C?",
                                         "Une hausse de 9 °F en °C ?"}) {
                const auto refused = solve({interval}, question);
                CHECK(refused.outcome == Outcome::Unsupported && refused.error == Error::None);
                CHECK(!refused.id && refused.tokens.isEmpty() && refused.result.isEmpty());
                CHECK(refused.review().contains("Temperature differences"));
            }
            auto temperatures = scores("temperature",.98,.1);
            temperatures.insert("temperature_interval", scores("temperature_interval",.97,.1).value("temperature_interval"));
            const auto pickInterval = scored({{"units", QJsonObject{{"type","choice"},{"choice","temperature_interval"},
                {"probabilities", QJsonObject{{"temperature",.05},{"temperature_interval",.95}}}}}});
            CHECK(solve({scored(temperatures),pickInterval}, "It got 9 °F warmer. In °C?").outcome == Outcome::Unsupported);
            CHECK(wire.contains("absolute temperature reading") && wire.contains("temperature difference"));
            CHECK(solve({reading,R"({"rpn":"77_degF","target":"degC"})"}, "It rose to 77 °F. In °C?").result == "25_degC");
            CHECK(wire.contains("Never apply an offset to an interval"));
            CHECK(solve({reading,R"({"rpn":"9_degF","target":"degC"})"}, "9 °F in °C?").verifiedUnit == "degC");
            CHECK(solve({reading,R"({"status":"unsupported","reason":"Interval"})"},
                        "A rise of 9 °F in °C?").outcome == Outcome::Unsupported);
            CHECK(solve({scored(length),R"({"rpn":"72_km/hr 25_min *","target":"km"})"}).result == "30_km");
            for (const auto &bad : {"1 45 60 / + 60 *","1 1_s convert","1_hr 1_m convert","1_hr 2_s convert",
                                    "1_hr 1_min convert 1_s convert","1_bogus","1_hr clear"})
                CHECK(!solve({timeScore,QString(R"({"rpn":"%1"})").arg(bad)}).id);
            CHECK(!solve({timeScore,R"({"rpn":"105_min","unit":"s"})"}).id);
            CHECK(solve({timeScore,R"({"rpn":"2_hr","target":""})"}).result == "2_hr");
            for (const auto &bad : {R"({"rpn":"1_hr","target":"m"})", R"({"rpn":"1_hr","target":"unknown"})",
                                    R"({"rpn":"1_hr","target":"s convert clear"})", R"({"rpn":"1_hr","target":1})",
                                    R"({"rpn":"1_hr","target":"s","unit":"min"})", R"({"rpn":"1","target":"s"})",
                                    R"({"rpn":"1_hr 1_s convert"})", R"({"rpn":"1_hr 1_s convert","target":"s"})",
                                    R"({"status":"solved","tokens":["1_hr","1_s","convert"]})"})
                CHECK(!solve({timeScore,bad}).id);
            CHECK(parseProposal(R"({"rpn":"1","target":"s"})").error == Error::Invalid);
            CHECK(!solve({scored(scores("no_units_used",.95,.2)),R"({"rpn":"1_m"})"}).id);
            const auto volume = scored(scores("volume",.99,.1));
            auto unspecified = scores("volume",.99,.1);
            unspecified.insert("unspecified_gallon",scores("unspecified_gallon",.75,.1).value("unspecified_gallon"));
            CHECK(UnitDecision::shortlist(UnitDecision::decode(unspecified)) == QStringList{"volume"});
            unspecified.insert("unspecified_gallon",scores("unspecified_gallon",.96,.1).value("unspecified_gallon"));
            const auto unclearGallon = scored(unspecified);
            const auto ask = solve({unclearGallon}, "Convert 10 liters to gallons.");
            CHECK(ask.outcome == Outcome::Clarification && !ask.id && ask.tokens.isEmpty());
            CHECK(ask.text.contains("US gallons") && ask.text.contains("imperial gallons"));
            solver.clarifyStory = [&](const QString &body, const QString &draft) {
                CHECK(body.contains(ask.text) && draft == "5 gallons in liters");
                return QString("5 US gallons in liters");
            };
            replies = {unclearGallon,volume,R"({"rpn":"5_gal","target":"L"})"};
            CHECK(solver.solveStory("5 gallons in liters",true).result == "18.92705892_L");
            CHECK(replies.isEmpty() && wire.contains("5 US gallons in liters"));
            solver.clarifyStory = [](const QString &, const QString &) -> std::optional<QString> { return {}; };
            CHECK(solve({unclearGallon},"5 gallons in liters").error == Error::Cancelled);
            solver.clarifyStory = {};
            const QString spoons = "convert 5 tablespoon to teaspoons";
            const auto teaspoons = solve({volume,R"({"rpn":"5_tbsp","target":"tsp"})"}, spoons);
            CHECK(teaspoons.result == "15_tsp" && teaspoons.verifiedUnit == "tsp");
            CHECK(teaspoons.tokens.join(' ') == "5_tbsp 1_tsp convert");
            CHECK(wire.contains("Never divide by the target unit to convert"));
            CHECK(!solve({volume,R"({"rpn":"5_tbsp 1_tsp /","target":"tsp"})"}, spoons).id);
            CHECK(!solve({volume,R"({"rpn":"5 72.9135 *","unit":"L"})"}).id);
            CHECK(wire.contains("US or imperial"));
            solver.clarifyStory = [](const QString &, const QString &) { return std::optional<QString>("Convert 5 imperial gallons to liters."); };
            auto gallons = solve({volume,R"({"status":"clarification","question":"US or imperial?"})",
                                  volume, R"({"rpn":"5_galUK","target":"L"})"}, "Convert 5 gallons to liters.");
            solver.clarifyStory = {};
            CHECK(gallons.result == "22.73045_L" && gallons.verifiedUnit == "L");
            CHECK(solver.editStory(gallons, "1_m 1_cm convert") == Status::Reviewed);
            CHECK(gallons.verifiedUnit == "cm" && gallons.result == "100_cm");
            const auto ambiguous = scored(scores("ambiguous",.99,.95));
            solver.clarifyStory = [](const QString &body, const QString &draft) {
                CHECK(body.startsWith("Question: " + draft + "\n\nUnit classification is unclear"));
                CHECK(!body.contains("LLM:") && !body.contains("Related examples"));
                return QString("Convert 5 imperial gallons to liters.");
            };
            replies = {scored(scores("ambiguous",.99,.1)), volume, R"({"rpn":"5_galUK","target":"L"})"};
            CHECK(solver.solveStory("Convert 5 gallons.", true).result == "22.73045_L");
            CHECK(replies.isEmpty() && wire.contains("imperial gallons"));
            solver.clarifyStory = {};
            CHECK(solve({ambiguous,R"({"answers":{"units":{"type":"choice","choice":"ambiguous","probabilities":{"ambiguous":0.9,"area":0.1}}}})"}).error == Error::AmbiguousUnits);
            CHECK(solve({ambiguous,R"({"answers":{"units":{"type":"choice","choice":"area","probabilities":{"ambiguous":0.1,"area":0.9}}}})",R"({"rpn":"4_m^2"})"}).id);
            CHECK(solve({scored(wrongKey)}).error == Error::Invalid);
            config.saved.remove("llm_decision_model");
            config.saved.insert("llm_retrieval_mode", "off");
            config.saved.remove("llm_embedding_model");
            solver.llm.configure(config);
            const auto factorial = QString(solved).replace(R"("100","20","100","/","*")", R"("5","fact")");
            CHECK(solve({factorial}).result == "120");
            CHECK(!wire.contains("120 25 % -"));
            for (const auto &op : Restricted::functions())
                CHECK(wire.contains((op.inputs() + op.token + "  " + op.description).toUtf8()));
            const int fullBytes = wire.size() - wire.indexOf("\r\n\r\n") - 4;
            const auto context = config.value("llm_context_size");
            CHECK(config.assign("llm_context_size", QString::number(fullBytes + config.value("llm_max_tokens").toInt())));
            solver.llm.configure(config);
            CHECK(solve({factorial}).error == Error::Invalid);
            CHECK(!wire.contains("x fact ") && wire.contains("y x % "));
            CHECK(config.assign("llm_context_size", context));
            CHECK(config.assign("llm_retrieval_mode", "hybrid"));
            CHECK(config.assign("llm_embedding_model", "embed"));
            solver.llm.configure(config);
            const auto noIndex = requests;
            if (vectors) {
                QStringList progress;
                solver.llm.progress = [&](const QString &message) { progress << message; };
                solver.confirmModel = [](const QString &prompt) { return prompt.contains("your questions"); };
                CHECK(solve({"cancel"}).error == Error::Cancelled && requests == noIndex);
                CHECK(progress.size() == 1 && progress.first().startsWith("Indexing batch 1 of "));
                solver.llm.progress = {};
                solver.confirmModel = yes;
            } else {
                CHECK(solver.solveStory("test").error == Error::BackendUnavailable && requests == noIndex);
            }
            const auto embedding = config.saved.take("llm_embedding_model");
            CHECK(config.assign("llm_retrieval_fallback", "error"));
            solver.llm.configure(config);
            const int noCalls = requests;
            CHECK(solver.solveStory("price after discount").error == Error::Disabled && requests == noCalls);
            CHECK(config.assign("llm_retrieval_fallback", "off"));
            solver.llm.configure(config);
            CHECK(solve({arithmetic}).error == Error::Invalid);
            CHECK(!wire.contains("120 25 % -"));
            CHECK(config.assign("llm_retrieval_fallback", "keywords"));
            solver.llm.configure(config);
            CHECK(solve({arithmetic}).error == Error::Invalid);
            CHECK(wire.contains("120 25 % -"));
            checkPercentGuide();
            if (!embedding.isEmpty()) CHECK(config.assign("llm_embedding_model", embedding));
            CHECK(config.assign("llm_retrieval_mode", "keywords"));
            solver.llm.configure(config);
            const int payload = wire.size() - wire.indexOf("\r\n\r\n") - 4;
            CHECK(config.assign("llm_context_size", QString::number(payload + 31 + config.value("llm_max_tokens").toInt())));
            solver.llm.configure(config);
            CHECK(solve({arithmetic}).error == Error::Invalid);
            CHECK(!wire.contains("120 25 % -"));
            CHECK(config.assign("llm_context_size", "8192"));
            CHECK(!config.assign("llm_retries", "1"));
            solver.llm.configure(config);
            CHECK(solve({R"({"status":"clarification","question":"Which price?"})"}).outcome == Outcome::Clarification);
            CHECK(solve({R"({"status":"unsupported","reason":"symbolic"})"}).outcome == Outcome::Unsupported);
            const auto trig = QString(solved).replace(R"("100","20","100","/","*")", R"("30","sin")");
            CHECK(solve({trig}).result == "0.5");
            solver.benchmarkFunctions = Terminal::Knowledge::FunctionMode::Dynamic;
            CHECK(solve({trig}).error == Error::Invalid);
            solver.benchmarkFunctions.reset();
            const auto beforeConversion = requests;
            replies = {R"({"rpn":"5 12 * 8 + 2.54 *","unit":"cm"})"};
            auto conversion = solver.solveStory("Convert 5 feet 8 inches to centimeters.");
            CHECK(conversion.id && conversion.result == "172.72" && requests == beforeConversion + 1);
            CHECK(wire.contains("Convert 5 feet 8 inches to centimeters."));
            CHECK(conversion.review().contains("Suggested unit (unverified): cm"));
            CHECK(solver.editStory(conversion, "2 3 +") == Status::Reviewed);
            CHECK(conversion.result == "5" && conversion.tokens.join(" ") == "2 3 +");
            CHECK(requests == beforeConversion + 1 && calc.saveWithHistory() == empty);
            const QString tripQuestion = "180 miles in 2 hours and 30 minutes. Speed in kilometers per hour?";
            replies = {R"({"rpn":"A B /"})"};
            CHECK(!solver.solveStory(tripQuestion).id);
            CHECK(wire.contains(tripQuestion.toUtf8()) && !wire.contains("Final target:"));
            replies = {R"({"rpn":"1_m 1_cm convert"})"};
            CHECK(!solver.solveStory("Convert 1 meter to cm").id);
            replies = {trig};
            auto angle = solver.solveStory("sine of 30 degrees");
            CHECK(angle.id && angle.result == "0.5" && angle.review().contains("DEG"));
            CHECK(solver.editStory(angle, "4 fact") == Status::Reviewed && angle.result == "24");
            replies = {R"({"status":"clarification","question":"Which gallon?"})"};
            CHECK(solver.solveStory("Convert 2 gallons to liters").text == "Which gallon?");
            solver.clarifyStory = [](const QString &, const QString &) { return std::optional<QString>("sine of 30 degrees"); };
            replies = {R"({"status":"clarification","question":"Which operation?"})", trig};
            CHECK(solver.solveStory("Evaluate this").result == "0.5");
            solver.clarifyStory = {};
            const QStringList malformed{
                "{}", solved + "more", QString(solved).replace("\"tokens\":", R"("tokens":[],"\u0074okens":)"),
                QString(solved).replace("\"unit\":", R"("unit":"a","unit":)"),
                QString(solved).replace("\"unit\":", R"("answer":20,"unit":)"),
                QString(solved).replace("\"unit\":", R"("question":"x","unit":)"),
                QString(solved).replace("\"100\"", "100"), QString(solved).replace("20", "/run"),
                QString(solved).replace("discount", R"(\u001b[2J)"), QString(solved).replace("USD", R"(\u202e)"),
                QString(solved).replace("USD", QString(513, 'a')), QString(solved).replace("USD", "<script>"),
                QString(solved).replace("\"before tax\"", QString("\"a\",").repeated(8) + "\"b\"")};
            for (const auto &bad : malformed) CHECK(solve({bad}).error == Error::Invalid);
            CHECK(solve({arithmetic}).error == Error::Invalid);
            CHECK(solve({R"({"rpn":"-1 sqrt"})"}).error == Error::Invalid);
            CHECK(solve({"timeout"}).error == Error::Timeout);
            stale = true;
            CHECK(solve({solved}).error == Error::Cancelled);
            stale = false;
            CHECK(solve({"cancel"}).error == Error::Cancelled);
            const auto discount = solve({solved}, "How much?");
            CHECK(discount.review() ==
                  "Question: How much?\n\nRPN: 100 20 100 / *\n\n"
                  "Suggested unit (unverified): USD\n\nAnswer: 20\n\n"
                  "Check whether the calculation answers your question.");
            solver.discardStory();
            CHECK(solver.acceptStory(discount.id) == Status::Stale);
            auto inspect = [&] { return solver.llm.diagnostics("inspect", {}); };
            CHECK(inspect() == "No inspection data");
            const QString clarify = R"({"status":"clarification","question":"Which price?"})";
            int followups = 0;
            solver.clarifyStory = [&](const QString &prompt, const QString &draft) {
                CHECK(prompt.contains("LLM: Which price?") && prompt.contains(draft));
                return QString("!! /quit answer %1").arg(++followups);
            };
            solver.submit("/llm inspect on");
            CHECK(solve({clarify, clarify, solved}).id);
            CHECK(followups == 2 && inspect().contains("calls = 3") && inspect().contains("request 3"));
            CHECK(!wire.contains("!! /quit answer 1") && wire.contains("!! /quit answer 2"));
            CHECK(solve({clarify, clarify, clarify}).error == Error::ClarificationLimit);
            CHECK(followups == 4);
            followups = 0;
            replies = {clarify, clarify, clarify, clarify, clarify};
            CHECK(solver.solveStory("Which price?", true).error == Error::ClarificationLimit);
            CHECK(replies.isEmpty() && followups == 4);
            CHECK(failure(Error::ClarificationLimit) == "Revision limit reached. Please restate the problem.");
            CHECK(solve({arithmetic}).error == Error::Invalid);
            CHECK(!wire.contains("division by zero"));
            if (mode == "session") {
                solver.clarifyStory = [](const QString &, const QString &) {
                    QThread::msleep(1100);
                    return QString("slow human");
                };
                CHECK(solve({clarify, solved}).id);
                delay = 560;
                solver.clarifyStory = [](const QString &, const QString &) { return QString("fast human"); };
                CHECK(solve({clarify, solved}).error == Error::Timeout);
                delay = 0;
            }
            solver.clarifyStory = [](const QString &, const QString &) { return std::optional<QString>{}; };
            solver.submit("/llm inspect on");
            CHECK(solve({clarify}).error == Error::Cancelled);
            CHECK(inspect() == "No inspection data");
            for (const QString action : {"inspect off", "next", "cancel", "config", "session", "quit", "keep"}) {
                solver.submit("/llm inspect on");
                CHECK(solve({arithmetic}).error == Error::Invalid);
                solver.discardStory();
                solver.submit("/llm usage");
                const auto report = inspect();
                CHECK(report.contains("request 1") && !report.contains("request 2"));
                CHECK(report.contains("RPN = 100 20 0 / *"));
                CHECK(report.contains("validation = division by zero"));
                CHECK(report.contains("calls = 1  input_tokens = 11  output_tokens = 7  total_tokens = 18"));
                CHECK(report.count("validation_ms = ") == 1 && report.count("generation_ms = ?") == 1);
                CHECK(!report.contains("before tax") && !report.contains("fixture-only") && !report.contains("private-trace"));
                CHECK(!report.contains(QChar(27)) && !report.contains(QChar(0x202e)));
                if (action == "keep") break;
                if (action == "inspect off") solver.submit("/llm inspect off");
                if (action == "next") CHECK(solve({solved}).id);
                if (action == "cancel") {
                    solver.submit("/llm inspect on");
                    CHECK(solve({"cancel"}).error == Error::Cancelled);
                }
                if (action == "config") solver.llm.configure(config);
                if (action == "session") solver.submit("/session list");
                if (action == "quit") solver.submit("/quit");
                CHECK(inspect() == "No inspection data");
            }
            replies = {arithmetic};
            auto fixed = solver.solveStory("price after discount?", true);
            CHECK(inspect() == "No inspection data");
            CHECK(fixed.correction.contains("Division by zero") && fixed.correction.contains("price after discount?"));
            CHECK(!wire.contains("division by zero") && wire.contains("price after discount?"));
            CHECK(!wire.contains("before tax") && !wire.contains("private-trace"));
            QString diagnostic;
            CHECK(solver.editStory(fixed, fixed.tokens.join(' '), &diagnostic) == Status::Invalid);
            CHECK(diagnostic == "Change the rejected RPN");
            CHECK(solver.editStory(fixed, "2 bogus", &diagnostic) == Status::Invalid);
            CHECK(diagnostic == "Invalid or unsupported token: bogus");
            CHECK(solver.editStory(fixed, "2 +", &diagnostic) == Status::Invalid);
            CHECK(diagnostic == "+ — Not enough arguments");
            CHECK(solver.editStory(fixed, "1_m 2_s +", &diagnostic) == Status::Invalid);
            CHECK(diagnostic == "Incompatible units");
            CHECK(solver.editStory(fixed, "1 2 /", &diagnostic) == Status::Reviewed);
            CHECK(diagnostic.isEmpty());
            CHECK(solver.editStory(fixed, "100 20 0 / *") == Status::Invalid);
            const auto sent = requests;
            CHECK(solver.reviewStory(fixed.id, {"1","0","/"}, Workspace::StorySource::Edit)->error() == Restricted::Error::Arithmetic);
            CHECK(solver.reviewStory(fixed.id, {"1","3","/"}, Workspace::StorySource::Edit)->error() == Restricted::Error::None);
            CHECK(requests == sent);
            CHECK(solver.acceptStory(fixed.id) == (mode == "session" ? Status::Accepted : Status::PreviewOnly));
            CHECK(solver.acceptStory(fixed.id) == Status::Stale);
            CHECK(calc.undoDepth() == (mode == "session" ? 1 : 0));
            CHECK(config.assign("llm_decision_model", "nimble:latest"));
            solver.llm.configure(config);
            replies = {scored(scores("speed",.99,.1)), R"({"rpn":"180_mi 2_hr 30_min + /","target":"km/hr"})"};
            auto typed = solver.solveStory(tripQuestion);
            CHECK(typed.id && typed.verifiedUnit == "km/hr");
            config.saved.remove("llm_decision_model");
            CHECK(solver.acceptStory(typed.id) == (mode == "session" ? Status::Accepted : Status::PreviewOnly));
            if (mode == "session") {
                CHECK(calc.rows().last() == "115.872768_km/hr");
                calc.press("undo");
                CHECK(!calc.rows().last().contains("km/hr"));
                calc.press("redo");
                CHECK(calc.rows().last() == "115.872768_km/hr");
            } else CHECK(!calc.hasX());
            auto sessionUsage = [&] { return solver.llm.diagnostics("usage", {}).simplified(); };
            const auto previousUsage = sessionUsage();
            CHECK(previousUsage.contains("Total") && !previousUsage.contains(tripQuestion));
            solver.submit("/session new usage-" + mode);
            CHECK(sessionUsage().contains("No requests yet."));
            solver.llm.configure(config);
            replies = {solved};
            CHECK(solver.solveStory("private usage question").id);
            CHECK(sessionUsage().contains("Total 1 11 7"));
            solver.submit("/session rename renamed-" + mode);
            CHECK(sessionUsage().contains("Total 1 11 7"));
            solver.submit("/session -");
            CHECK(sessionUsage() == previousUsage);
            solver.sessions.confirmDelete = [](const QString &) { return true; };
            solver.submit("/session delete renamed-" + mode);
            solver.submit("/session new renamed-" + mode);
            CHECK(sessionUsage().contains("No requests yet."));
            solver.submit("/session -");
            CHECK(sessionUsage() == previousUsage);
        }
        Backend restored;
        Workspace reader(restored, config, output, output, false);
        CHECK(reader.sessions.open(mode));
        CHECK(reader.llm.diagnostics("usage", {}).contains("No requests yet."));
        if (mode == "session") {
            CHECK((reader.sessions.history().lines == QList<QByteArray>{"1 3 /","180_mi 2_hr 30_min + / 1_km/hr convert"}));
            CHECK(restored.rows().last() == "115.872768_km/hr");
            CHECK(restored.results(true).size() == 2 && restored.results(true).first().value == "0." + QString(64, '3'));
        } else CHECK(restored.results(true).isEmpty() && !restored.hasX() && reader.sessions.history().lines.isEmpty());
    }
    auto slow = chat;
    slow.deadline = QDeadlineTimer(500);
    CHECK(run(slow, {}).error == Error::Timeout);
    int callbacks = 0;
    CHECK(client.start(chat, yes, [&](Response r) {
        CHECK(r.error == Error::Cancelled);
        ++callbacks;
    }) == Error::None);
    client.cancel();
    client.cancel();
    CHECK(callbacks == 1 && !client.busy());
}
