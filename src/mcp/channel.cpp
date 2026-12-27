#include "channel.h"
#include "protocol.h"
#include <QHash>

#include <QCoreApplication>
#include <QPointer>
#include <QSocketNotifier>
#include <QTimer>
#include <fcntl.h>
#include <mpfr.h>
#include <unistd.h>

namespace Mcp {
class Channel final : public QObject {
    Channels &server;
    QSocketNotifier reader, writer;
    QByteArray input, output;
    using Flag = std::shared_ptr<std::atomic_bool>;
    struct Pending {
        Flag cancelled;
        QTimer *timer;
    };
    QHash<QByteArray, Pending> pending;
    bool closed = false;

    void cancel(const QByteArray &id) {
        if (!pending.contains(id)) return;
        auto job = pending.take(id);
        job.timer->deleteLater();
        *job.cancelled = true;
    }

    void finish() {
        if (closed) return;
        closed = true;
        reader.setEnabled(false);
        writer.setEnabled(false);
        for (const auto &job : pending) *job.cancelled = true;
        pending.clear();
        if (reader.socket() == STDIN_FILENO) QCoreApplication::quit();
        deleteLater();
    }

    void flush() {
        while (!output.isEmpty()) {
            auto n = write(writer.socket(), output.constData(), output.size());
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && errno == EAGAIN) {
                writer.setEnabled(true);
                return;
            }
            if (n <= 0) return finish();
            output.remove(0, n);
        }
        writer.setEnabled(false);
        if (!reader.isEnabled() && pending.isEmpty()) finish();
    }

    void reply(const Response &response) {
        if (closed || response.body.isEmpty()) return;
        if (response.body.size() > 32768 || output.size() + response.body.size() >= 131072)
            return finish();
        output += response.body + '\n';
        flush();
    }

    void receive(const QByteArray &line) {
        Frame frame;
        auto result = protocol({{}, {}, {}, line}, server.legacy, false, &frame);
        if (!frame.cancel.isEmpty()) cancel(frame.cancel);
        if (pending.contains(frame.id)) return finish();
        if (auto *response = std::get_if<Response>(&result)) return reply(*response);

        auto job = std::get<Work>(std::move(result));
        if (server.outstanding >= 16) return reply(job.timeout);
        ++server.outstanding;
        const auto id = frame.id;
        auto flag = std::make_shared<std::atomic_bool>(false);
        auto *timer = new QTimer(this);
        pending.insert(id, {flag, timer});
        timer->setSingleShot(true);
        timer->setTimerType(Qt::PreciseTimer);
        connect(timer, &QTimer::timeout, this, [this, id, flag, timeout = job.timeout] {
            if (flag->load()) return;
            cancel(id);
            reply(timeout);
        });
        timer->start(250);
        const QDeadlineTimer deadline(250, Qt::PreciseTimer);
        // Keep the worker slot until completion, even after cancellation or disconnect.
        server.pool.start([owner = &server, channel = QPointer(this), id, flag, deadline,
                           job = std::move(job)] {
            auto response = flag->load() || deadline.hasExpired() ? job.timeout : job.run(*flag, deadline);
            QMetaObject::invokeMethod(owner, [owner, channel, id, flag, deadline, response,
                                               timeout = job.timeout] {
                --owner->outstanding;
                if (!channel || flag->load()) return;
                channel->cancel(id);
                channel->reply(deadline.hasExpired() ? timeout : response);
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
            if ((end < 0 ? input.size() : end) > 16384) return finish();
            if (end < 0) break;
            receive(input.left(end));
            input.remove(0, end + 1);
        }
    }

public:
    Channel(Channels &owner, int in, int out)
        : QObject(&owner), server(owner), reader(in, QSocketNotifier::Read),
          writer(out, QSocketNotifier::Write) {
        writer.setEnabled(false);
        connect(&reader, &QSocketNotifier::activated, this, [this] { readFrames(); });
        connect(&writer, &QSocketNotifier::activated, this, [this] { flush(); });
    }
    ~Channel() override {
        for (const auto &job : pending) *job.cancelled = true;
        reader.setEnabled(false);
        writer.setEnabled(false);
        if (reader.socket() == writer.socket()) close(reader.socket());
    }
};

Channels::Channels(bool legacy) : legacy(legacy) {
    pool.setMaxThreadCount(mpfr_buildopt_tls_p() ? 4 : 1);
}

Channels::~Channels() {
    qDeleteAll(children());
    pool.waitForDone();
}

void Channels::attach(int input, int output) {
    new Channel(*this, input, output);
}
}
