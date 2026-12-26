#pragma once
#include "knowledge.h"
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
class Workspace;
namespace Llm {
bool networkHttp(const QUrl &url);
QUrl endpoint(const QString &text);
bool validSetting(const QString &key, const QString &text);

QJsonObject strictObject(const QByteArray &bytes);
enum class Role { Solver, Decision, Embedding };
enum class Operation { Chat, Models, Embed, Show };
enum class Error { None, Disabled, Busy, Consent, Credential, Budget, Timeout, Cancelled,
                   Redirect, Authentication, Network, TooLarge, Invalid, Truncated, ClarificationLimit, Unsupported };

QString failure(Error error);

struct Request {
    Operation operation = Operation::Chat;
    Role role = Role::Solver;
    QString instructions, input;
    Knowledge::Selection references;
    QJsonObject schema;
    QDeadlineTimer deadline = QDeadlineTimer::Forever;
};

struct Evidence {
    QString revision, sent;
    QJsonArray levels;
    bool advertisedThinking = false, tools = false;
    bool json = false, schemaExample = false, embedding = false;
    int context = 0;
    qint64 inputTokens = -1, outputTokens = -1;
};

struct Response {
    Error error = Error::None;
    QString content;
    QStringList models;
    QMap<QString, QString> revisions, quantization;
    Evidence metadata;
    QJsonArray embedding;
    qint64 totalTokens = -1, loadMs = -1, generationMs = -1, validationMs = -1;
    qint64 inputTokens = -1, outputTokens = -1;
};

class Client : public QObject {
public:
    using Confirm = std::function<bool(const QString &)>;
    explicit Client(const Config &config) { configure(config); }
    void configure(const Config &config);
    bool authorize(const Confirm &confirm);
    void clearInspection();
    QString status() const;
    QString capabilities() const;
    using Wait = std::function<void(Client &)>;
    QString diagnostics(const QString &action, const Confirm &confirm, const Wait &wait);
    static QString prefix(Role role);
    using Completion = std::function<void(Response)>;
    // A successful start delivers one completion, including on cancellation.
    Error start(const Request &request, const Confirm &confirm, Completion done);
    void cancel() { cancel(Error::Cancelled); }
    bool busy() const { return active != nullptr; }
    bool enabled() const { return base.isValid() && !settings.value("llm_model").isEmpty(); }

private:
    friend class Terminal::Workspace;
    struct Inspection {
        bool enabled = false;
        QStringList attempts;
        qint64 input = 0, output = 0, total = 0;
    } inspection;
    bool armed = false;
    void beginInspection();
    QString inspect(const QString &action);
    void record(const Request &request, const Response &response, const QString &validation,
                qint64 elapsed, const QStringList &tokens = {}, bool repair = false);
    QString binding() const;
    Error send(const Request &request, const Confirm &confirm, Completion done, bool diagnostic);
    quint64 generation = 0;
    void cancel(Error reason);
    void finish(Response result);
    QNetworkReply *active = nullptr;
    Completion completion;
    QByteArray buffer;
    QMap<Role, Evidence> evidence;
    QMap<QString, QString> settings;
    QUrl base;
    bool approved = false;
};
}
}
