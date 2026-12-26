#pragma once
#include <QMap>
#include <QUrl>
#include <functional>

namespace Terminal {
struct Config;
namespace Llm {
QUrl endpoint(const QString &text);
bool validSetting(const QString &key, const QString &text);

class Client {
public:
    using Confirm = std::function<bool(const QString &)>;
    explicit Client(const Config &config) { configure(config); }
    void configure(const Config &config);
    bool authorize(const Confirm &confirm);
    QString status() const;
    bool enabled() const { return base.isValid() && !settings.value("llm-model").isEmpty(); }

private:
    QMap<QString, QString> settings;
    QUrl base;
    bool approved = false;
};
}
}
