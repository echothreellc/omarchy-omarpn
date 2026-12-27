#include "budgets.h"
#include "channel.h"
#include "protocol.h"
#include "console.h"

#include <QCoreApplication>
#include <QPointer>
#include <QSocketNotifier>
#include <QTimer>
#include <QHash>
#include <mpfr.h>
#include <unistd.h>

namespace Mcp {
class Channel final : public QObject {
    Channels &server;
    QSocketNotifier reader, writer;
    QByteArray input, output;
    QTimer partial, blocked;
    const qint64 connection = ++server.sequence;
    QElapsedTimer age;
    using Flag = std::shared_ptr<std::atomic_bool>;
    struct Pending {
        Flag cancelled;
        QTimer *timer;
        qint64 request, started;
        Activity activity;
    };
    QHash<QByteArray, Pending> pending;
    bool closed = false;

    void complete(const QByteArray &id, const Response *response = nullptr) {
        if (!pending.contains(id)) return;
        auto job = pending.take(id);
        job.timer->deleteLater();
        *job.cancelled = true;
        server.console.connection(job.request, response ? response->status : -2,
                                  age.elapsed() - job.started, response ? response->activity : job.activity);
        if (response) reply(*response);
    }

    void finish() {
        if (closed) return;
        closed = true;
        reader.setEnabled(false);
        writer.setEnabled(false);
        while (!pending.isEmpty()) complete(pending.constBegin().key());
        if (reader.socket() != writer.socket()) QCoreApplication::quit();
        deleteLater();
    }

    void flush() {
        while (!output.isEmpty()) {
            auto n = write(writer.socket(), output.constData(), output.size());
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && errno == EAGAIN) {
                if (!blocked.isActive()) blocked.start(5000);
                writer.setEnabled(true);
                return;
            }
            if (n <= 0) return finish();
            output.remove(0, n);
        }
        blocked.stop();
        writer.setEnabled(false);
        if (!reader.isEnabled() && pending.isEmpty()) finish();
    }

    void reply(const Response &response) {
        if (closed || response.body.isEmpty()) return;
        if (response.body.size() > responseBytes || output.size() + response.body.size() >= 2 * responseBytes)
            return finish();
        output += response.body + '\n';
        flush();
    }

    void receive(const QByteArray &line) {
        const auto request = ++server.sequence;
        const auto started = age.elapsed();
        Frame frame;
        auto result = protocol({{}, {}, {}, line}, server.legacy, false, &frame);
        if (!frame.cancel.isEmpty()) complete(frame.cancel);
        if (pending.contains(frame.id)) return finish();
        if (auto *response = std::get_if<Response>(&result)) {
            server.console.connection(request, response->status, age.elapsed() - started, response->activity);
            return reply(*response);
        }

        auto job = std::get<Work>(std::move(result));
        server.console.connection(request, 100, 0, job.timeout.activity);
        if (server.outstanding >= 16) {
            server.console.connection(request, job.timeout.status, age.elapsed() - started, job.timeout.activity);
            return reply(job.timeout);
        }
        ++server.outstanding;
        const auto id = frame.id;
        auto flag = std::make_shared<std::atomic_bool>(false);
        auto *timer = new QTimer(this);
        pending.insert(id, {flag, timer, request, started, job.timeout.activity});
        timer->setSingleShot(true);
        timer->setTimerType(Qt::PreciseTimer);
        connect(timer, &QTimer::timeout, this, [this, id, flag, timeout = job.timeout] {
            if (flag->load()) return;
            complete(id, &timeout);
        });
        timer->start(evaluationMs);
        const QDeadlineTimer deadline(evaluationMs, Qt::PreciseTimer);
        // Keep the worker slot until completion, even after cancellation or disconnect.
        server.pool.start([owner = &server, channel = QPointer(this), id, flag, deadline,
                           job = std::move(job)] {
            auto response = flag->load() || deadline.hasExpired() ? job.timeout : job.run(*flag, deadline);
            QMetaObject::invokeMethod(owner, [owner, channel, id, flag, deadline, response,
                                               timeout = job.timeout] {
                --owner->outstanding;
                if (!channel || flag->load()) return;
                channel->complete(id, deadline.hasExpired() ? &timeout : &response);
            }, Qt::QueuedConnection);
        });
    }

    void readFrames() {
        char buffer[4096];
        const auto n = read(reader.socket(), buffer, sizeof buffer);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
        if (n < 0 || (!n && !input.isEmpty())) return finish();
        if (!n) {
            reader.setEnabled(false);
            return flush();
        }
        input.append(buffer, n);
        while (!closed) {
            const auto end = input.indexOf('\n');
            if ((end < 0 ? input.size() : end) > requestBytes) return finish();
            if (end < 0) {
                if (!input.isEmpty() && !partial.isActive()) partial.start(5000);
                break;
            }
            partial.stop();
            receive(input.left(end));
            input.remove(0, end + 1);
        }
    }

public:
    Channel(Channels &owner, int in, int out)
        : QObject(&owner), server(owner), reader(in, QSocketNotifier::Read),
          writer(out, QSocketNotifier::Write) {
        writer.setEnabled(false);
        age.start();
        server.console.connection(connection, 0, 0, {});
        for (auto timer : {&partial, &blocked}) {
            timer->setSingleShot(true);
            connect(timer, &QTimer::timeout, this, [this] { finish(); });
        }
        connect(&reader, &QSocketNotifier::activated, this, [this] { readFrames(); });
        connect(&writer, &QSocketNotifier::activated, this, [this] { flush(); });
    }
    ~Channel() override {
        while (!pending.isEmpty()) complete(pending.constBegin().key());
        server.console.connection(connection, -1, age.elapsed(), {});
        reader.setEnabled(false);
        writer.setEnabled(false);
        if (reader.socket() == writer.socket()) close(reader.socket());
    }
};

Channels::Channels(bool legacy, Console &console) : console(console), legacy(legacy) {
    pool.setMaxThreadCount(mpfr_buildopt_tls_p() ? 4 : 1);
}

Channels::~Channels() { shutdown(); }

void Channels::shutdown() {
    while (!children().isEmpty()) delete children().first();
    pool.waitForDone();
}

void Channels::attach(int input, int output) {
    new Channel(*this, input, output);
}
}
