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
inline constexpr int maxInteractiveRounds = 5;
bool networkHttp(const QUrl &url);
QUrl endpoint(const QString &text);
bool validSetting(const QString &key, const QString &text);

QJsonObject strictObject(const QByteArray &bytes);
enum class Role { Solver, Decision, Embedding };
enum class Operation { Chat, Models, Embed, Show, SystemOne };
enum class Error { None, Disabled, Busy, Consent, Credential, Budget, Timeout, Cancelled,
                   Redirect, Authentication, Network, TooLarge, Invalid, Truncated, AmbiguousUnits, ClarificationLimit, Unsupported, CacheUnavailable, BackendUnavailable };

QString failure(Error error);
bool systemOneModel(const QString &model);
const QStringList &decisionTopics();

struct Request {
    Operation operation = Operation::Chat;
    Role role = Role::Solver;
    QString instructions, input;
    QStringList batch, unitFinalists;
    QString countryHint;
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
    QMap<QString, double> unitScores;
    QStringList models;
    QMap<QString, QString> revisions, quantization;
    Evidence metadata;
    QJsonArray embedding;
    QList<float> vectors;
    int dimension = 0;
    qint64 totalTokens = -1, loadMs = -1, generationMs = -1, validationMs = -1;
    qint64 inputTokens = -1, outputTokens = -1;
};

struct Index {
    QStringList ids;
    QList<float> values;
    int dimension = 0;
    QString revision, rebuilt;
    QString invalidation;
    int hits = 0, misses = 0, stale = 0;
    qint64 buildMs = -1;
};
struct Candidate {
    QString id;
    double score;
    double bonus = 0;
};

Knowledge::Selection choose(const QList<Candidate> &ranked, const QString &question, bool hybrid,
                            int budget, const QString &model, QList<Candidate> *ordered = nullptr,
                            const QString &physicalCategory = {});

enum class Approval { Decline, Session, Always };
struct QuestionDestination {
    QUrl url;
    QString provider, solver, decision, embedding, keyVariable;
    QString probeText = {};
    QString diagnosticCommand = {};
    int requests = 0;
    bool fullBuild = false;
    QString fingerprint = {};
};

class Client : public QObject {
public:
    using Confirm = std::function<bool(const QString &)>;
    explicit Client(const Config &config) { configure(config); }
    void configure(const Config &config);
    QuestionDestination questionDestination() const;
    bool authorize(const Confirm &confirm, bool embedding = false);
    void clearInspection();
    QString status() const;
    QString capabilities() const;
    using Wait = std::function<void(Client &)>;
    std::function<Approval(const QuestionDestination &)> confirmProvider;
    std::function<void(const QString &)> progress;
    std::function<bool()> reserveEmbedding;
    std::function<void(bool, qint64, const Response &)> embeddingAttempt;
    std::function<void(const QList<Candidate> &)> observeRanking;
    QString retrieval(const QString &action, const QString &question, const Confirm &confirm, const Wait &wait);
    QString diagnostics(const QString &action, const Wait &wait);
    static QString prefix(Role role);
    using Completion = std::function<void(Response)>;
    // A successful start delivers one completion, including on cancellation.
    Error start(const Request &request, const Confirm &confirm, Completion done);
    void cancel() { cancel(Error::Cancelled); }
    const QString &diagnosticStep() const { return currentStep; }
    bool busy() const { return active != nullptr; }
    bool enabled() const { return base.isValid() && !settings.value("llm_model").isEmpty(); }

private:
    friend class Terminal::Workspace;
    struct TokenCount {
        qint64 sum = 0;
        bool known = false, missing = false;
        void add(qint64 value);
        QString display() const;
    };
    struct Usage {
        qint64 requests = 0;
        TokenCount input, output;
    };
    QMap<QString, Usage> usage;
    QString usageReport() const;
    struct Inspection {
        bool enabled = false;
        QStringList attempts;
        qint64 input = 0, output = 0, total = 0;
    } inspection;
    Index index, functionIndex;
    qint64 databaseBytes = -1;
    QString statusLocal() const;
    QByteArray cacheKey(bool functions = false) const;
    bool canEmbed() const { return base.isValid() && !settings.value("llm_embedding_model").isEmpty(); }
    Error search(const QString &question, bool rebuild, const Confirm &confirm, const Wait &wait,
                 Knowledge::Selection &selection, QDeadlineTimer deadline, bool examples = true, bool functions = true,
                 const QString &physicalCategory = {}, const QString &maintenance = {});
    bool armed = false;
    void beginInspection();
    QString inspect(const QString &action);
    void record(const Request &request, const Response &response, const QString &validation,
                qint64 elapsed, const QStringList &tokens = {});
    QString binding() const;
    Error send(const Request &request, const Confirm &confirm, Completion done, bool diagnostic);
    QString currentStep;
    quint64 generation = 0;
    void cancel(Error reason);
    void finish(Response result);
    QNetworkReply *active = nullptr;
    Completion completion;
    QByteArray buffer;
    QMap<Role, Evidence> evidence;
    QMap<QString, QString> settings;
    QUrl base;
    bool providerConfigured = false;
    std::function<bool(const QString &, const QString &)> saveApproval;
    QString approvalId(const QString &key, const QString &fingerprint = {}) const;
    bool askApproval(const QString &key, const QuestionDestination &target);
    bool trustCertificate(const QString &fingerprint);
    void resetApprovals();
    QString trustedFingerprint;
    bool approved = false;
    bool diagnosticsApproved = false;
    bool needsDiagnosticConsent() const;
    bool authorizeDiagnostics(const QString &action, int requests, const QString &sample = {}, bool fullBuild = false);
};
}
}
