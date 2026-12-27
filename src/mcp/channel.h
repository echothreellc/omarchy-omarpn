#pragma once

#include <QThreadPool>

namespace Mcp {
class Channel;
class Channels : public QObject {
public:
    explicit Channels(bool legacy);
    ~Channels() override;
    void attach(int input, int output);

private:
    friend class Channel;
    QThreadPool pool;
    bool legacy;
    int outstanding = 0;
};
}
