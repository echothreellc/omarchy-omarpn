#pragma once

#include <QThreadPool>

namespace Mcp {
class Console;
class Channel;
class Channels : public QObject {
public:
    Channels(bool legacy, Console &console);
    void shutdown();
    ~Channels() override;
    void attach(int input, int output);

private:
    friend class Channel;
    QThreadPool pool;
    Console &console;
    qint64 sequence = 0;
    bool legacy;
    int outstanding = 0;
};
}
