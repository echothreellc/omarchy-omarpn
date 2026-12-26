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
    Terminal::Config config;
    Client client(config);
    Request chat;
    chat.instructions = "Return JSON.";
    chat.input = "2 + 2";
    const auto yes = [](const QString &) { return true; };
    CHECK(client.start(chat, yes, [](Response) {}) == Error::Disabled);

    QTcpServer server;
    CHECK(server.listen(QHostAddress::LocalHost, 0));
    const auto origin = "http://127.0.0.1:" + QString::number(server.serverPort());
    CHECK(config.assign("llm_url", origin + "/prefix/"));
    CHECK(config.assign("llm_model", "test"));
    CHECK(config.assign("llm_api_key_env", "OMARPN_FIXTURE_KEY"));
    qunsetenv("OMARPN_FIXTURE_KEY");
    client.configure(config);
    CHECK(client.start(chat, {}, [](Response) {}) == Error::Consent);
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
    auto answer = run(chat, openai);
    CHECK(answer.error == Error::None && answer.content == "{}" && answer.outputTokens == 5);
    CHECK(wire.startsWith("POST /prefix/chat/completions "));
    CHECK(body()["max_completion_tokens"] == 4096 && body()["messages"].toArray().size() == 2);
    CHECK(!body().contains("temperature") && !body().contains("options") && !body()["stream"].toBool(true));
    CHECK(!QJsonDocument(body()).toJson().contains("fixture-only"));
    CHECK(run(chat, R"({"choices":[{"finish_reason":"length"}]})").error == Error::Truncated);
    CHECK(run(chat, "bad").error == Error::Invalid);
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
