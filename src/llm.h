#pragma once
#include <QMap>
#include <QUrl>
#include <functional>
#include <QObject>
#include <QDeadlineTimer>
#include <QJsonArray>
#include <QJsonObject>

class QNetworkReply;

namespace Terminal {
struct Config;
namespace Llm {
QUrl endpoint(const QString &text);
bool validSetting(const QString &key, const QString &text);

enum class Role { Solver, Decision, Embedding };
enum class Operation { Chat, Models, Embed };
enum class Error { None, Disabled, Busy, Consent, Credential, Budget, Timeout, Cancelled,
                   Redirect, Authentication, Network, TooLarge, Invalid, Truncated, Unsupported };

struct Request {
    Operation operation = Operation::Chat;
    Role role = Role::Solver;
    QString instructions, input;
    QJsonObject schema;
    QDeadlineTimer deadline = QDeadlineTimer::Forever;
};

struct Response {
    Error error = Error::None;
    QString content;
    QStringList models;
    QJsonArray embedding;
    qint64 inputTokens = -1, outputTokens = -1;
};

class Client : public QObject {
public:
    using Confirm = std::function<bool(const QString &)>;
    explicit Client(const Config &config) { configure(config); }
    void configure(const Config &config);
    bool authorize(const Confirm &confirm);
    QString status() const;
    using Completion = std::function<void(Response)>;
    // A successful start delivers one completion, including on cancellation.
    Error start(const Request &request, const Confirm &confirm, Completion done);
    void cancel() { cancel(Error::Cancelled); }
    bool busy() const { return active != nullptr; }
    bool enabled() const { return base.isValid() && !settings.value("llm_model").isEmpty(); }

private:
    void cancel(Error reason);
    void finish(Response result);
    QNetworkReply *active = nullptr;
    Completion completion;
    QByteArray buffer;
    QMap<QString, QString> settings;
    QUrl base;
    bool approved = false;
};
}
}
