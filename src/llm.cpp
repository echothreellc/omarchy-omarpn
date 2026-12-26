#include "llm.h"
#include "terminal.h"
#include <QHostAddress>

namespace Terminal::Llm {
QUrl endpoint(const QString &text) {
    static const QRegularExpression safe(R"(\Ahttps?://[a-zA-Z0-9.\[\]:_-]+(?:/[a-zA-Z0-9._~/-]*)?\z)");
    if (text.size() > 512 || !safe.match(text).hasMatch()) return {};
    QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || url.port() == 0 ||
        text.section('/', 2, 2).endsWith(':') || url.path().split('/').contains("..")) return {};
    if (url.scheme() == "http") {
        if (url.host() == "localhost") url.setHost("127.0.0.1");
        else {
            const auto authority = text.section('/', 2, 2);
            const auto literal = authority.startsWith('[') ? authority.section(']', 0, 0).mid(1)
                                                          : authority.section(':', 0, 0);
            if (literal != url.host() || !QHostAddress(literal).isLoopback()) return {};
        }
    }
    url.setPort(url.port(url.scheme() == "https" ? 443 : 80));
    return url.adjusted(QUrl::NormalizePathSegments | QUrl::StripTrailingSlash);
}

bool validSetting(const QString &key, const QString &text) {
    if (key == "llm-url") return endpoint(text).isValid();
    if (text.size() > 128) return false;
    if (key.endsWith("-model"))
        return QRegularExpression(R"(\A[A-Za-z0-9][A-Za-z0-9._:/@+-]*\z)").match(text).hasMatch();
    if (key == "llm-api-key-env")
        return QRegularExpression(R"(\A[A-Za-z_][A-Za-z0-9_]*\z)").match(text).hasMatch();
    if (key.endsWith("-keep-alive"))
        return QRegularExpression(R"(\A(?:auto|0|[1-9][0-9]{0,5}[sm])\z)").match(text).hasMatch();
    if (key == "llm-temperature")
        return text == "auto" || (QRegularExpression(R"(\A[0-2](?:\.[0-9]{1,6})?\z)").match(text).hasMatch()
                                  && text.toDouble() <= 2);
    if (key == "llm-context-size") return text == "auto" || (text.toInt() > 0 && text.toInt() <= 10000000);
    return false;
}

void Client::configure(const Config &config) {
    approved = false;
    settings.clear();
    for (auto it = Config::registry().cbegin(); it != Config::registry().cend(); ++it)
        if (it.key().startsWith("llm-")) settings.insert(it.key(), config.value(it.key()));
    base = config.enabled ? endpoint(settings.value("llm-url")) : QUrl{};
}

QString Client::status() const {
    QStringList lines{"llm = " + QString(enabled() ? "on" : "off"),
                      "llm-consent = " + QString(approved ? "yes" : "no")};
    for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
        const auto value = it.key() == "llm-url" ? base.toString(QUrl::FullyEncoded) : it.value();
        lines << it.key() + " = " + (value.isEmpty() ? "—" : value);
    }
    return lines.join('\n');
}

bool Client::authorize(const Confirm &confirm) {
    if (!enabled()) return false;
    if (approved) return true;
    QStringList binding{base.toString(QUrl::FullyEncoded)};
    for (const auto &key : {"llm-provider", "llm-model", "llm-decision-model", "llm-embedding-model", "llm-api-key-env"})
        if (!settings.value(key).isEmpty()) binding << key + QString("=") + settings.value(key);
    approved = confirm && confirm(QObject::tr("Allow requests to %1? [y/N]").arg(binding.join("  ")));
    return approved;
}
}
