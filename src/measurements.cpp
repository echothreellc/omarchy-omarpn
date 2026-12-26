#include "measurements.h"
#include "decimal.h"
#include <QRegularExpression>

namespace Terminal::Llm {
QStringList Measurements::groups() const {
    QStringList result;
    for (const auto &item : inputs) {
        if (result.size() == item.group) result << item.token();
        else result.last() += " " + item.token() + " +";
    }
    return result;
}

QStringList Measurements::directConversion(const QString &text) const {
    if (invalid || !ambiguity.isEmpty() || inputs.isEmpty() || targetStart < 0 ||
        inputs.last().group != 0) return {};
    static const QRegularExpression prefix(R"(^\s*(?:(?:convert|what is)\s+)?$)",
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression suffix(R"(^\s*[?.!]?\s*$)");
    const auto &first = inputs.first();
    const auto &last = inputs.last();
    const auto end = last.offset + last.source.size();
    if (!prefix.match(text.left(first.offset)).hasMatch() || targetStart <= end ||
        !text.mid(end,targetStart-end).trimmed().isEmpty() ||
        !suffix.match(text.mid(targetEnd)).hasMatch()) return {};
    // A negative sign on a mixed measurement can apply to the entire group.
    if (inputs.size() > 1)
        for (const auto &item : inputs)
            if (item.number.startsWith('-')) return {};
    return groups().first().split(' ');
}

static QString identifier(qsizetype index) {
    return QString(QChar('A' + int(index)));
}

QStringList Measurements::references() const {
    QStringList labels;
    for (const auto &item : inputs) {
        if (item.group == labels.size()) labels << identifier(item.group) + " = ";
        else labels.last() += " + ";
        labels.last() += item.number + " " + item.unit;
    }
    return labels;
}

QString Measurements::substitute(QString text) const {
    // Replace from right to left to keep all original source offsets valid.
    for (auto i = inputs.size(); i > 0;) {
        const auto &last = inputs[--i];
        while (i > 0 && inputs[i-1].group == last.group) --i;
        const auto start = inputs[i].offset;
        text.replace(start, last.offset + last.source.size() - start, identifier(last.group));
    }
    return text;
}

bool Measurements::alreadyKnown(const QString &question) const {
    const auto words = question.simplified().toLower();
    static const QRegularExpression targetQuestion(
        R"(^(what|which) (is the )?(target|output|desired|requested) units?\??$)");
    if (!target.isEmpty() && targetQuestion.match(words).hasMatch()) return true;
    if (inputs.size() != 1) return false;
    const auto unit = inputs.first().unit;
    static const QRegularExpression angleQuestion(
        R"(^(is (the angle|it|a) in )?(degrees or radians|radians or degrees)\??$)");
    return (unit == "deg" || unit == "rad") && angleQuestion.match(words).hasMatch();
}

bool Measurements::extraFactor(const QStringList &tokens, const QString &text) const {
    if (inputs.isEmpty() || target.isEmpty()) return false;
    // A model-supplied numeric scale can duplicate the engine conversion.
    // Leave named constants and unit literals to the restricted evaluator.
    static const QRegularExpression scalar(R"((?<![\w.])[+-]?\d+(?:\.\d+)?(?![\w.]))");
    QStringList supplied;
    auto matches = scalar.globalMatch(substitute(text));
    while (matches.hasNext()) supplied << matches.next().captured();
    for (const auto &token : tokens) {
        const auto match = scalar.match(token);
        if (match.hasMatch() && match.captured() == token && !supplied.removeOne(token)) return true;
    }
    return false;
}

bool Measurements::expand(QStringList &tokens) const {
    const auto expressions = groups();
    QStringList resolved;
    bool referenced = false;
    for (const auto &token : std::as_const(tokens)) {
        if (token.size() == 1 && token[0] >= 'A' && token[0] <= 'Z') {
            const auto index = token[0].unicode() - 'A';
            if (index >= expressions.size()) return false;
            referenced = true;
            resolved << expressions[index].split(' ');
        } else resolved << token;
        if (resolved.size() > 128) return false;
    }
    if (referenced)
        for (const auto &token : std::as_const(tokens))
            if (token.contains('_')) return false;
    if (!binds(resolved)) return false;
    tokens = resolved;
    return true;
}

bool Measurements::binds(const QStringList &tokens) const {
    QStringList pending;
    for (const auto &input : inputs) pending << input.token();
    for (const auto &token : tokens)
        if (token == "convert" || (token.contains('_') && !pending.removeOne(token))) return false;
    return pending.isEmpty() && !invalid && ambiguity.isEmpty();
}

static QString canonical(QString word) {
    if (Decimal::unitSymbols().contains(word)) return word;
    static const QHash<QString, QString> names{
        {"mile","mi"},{"yard","yd"},{"foot","ft"},{"feet","ft"},{"inch","in"},{"inches","in"},
        {"meter","m"},{"metre","m"},{"kilometer","km"},{"kilometre","km"},{"centimeter","cm"},
        {"centimetre","cm"},{"millimeter","mm"},{"millimetre","mm"},{"hour","hr"},{"hrs","hr"},
        {"minute","min"},{"second","s"},{"sec","s"},{"day","d"},{"week","wk"},{"liter","L"},
        {"litre","L"},{"milliliter","mL"},{"millilitre","mL"},{"gram","g"},{"kilogram","kg"},
        {"lbs","lb"},{"tonne","t"},{"kelvin","K"},{"celsius","degC"},{"fahrenheit","degF"},
        {"°c","degC"},{"°f","degF"},{"°","deg"},{"radian","rad"},{"gradian","grad"},
        {"us gallon","gal"},{"imperial gallon","galUK"},{"fluid ounce","floz"},
        {"metric ton","t"},{"fl oz","floz"},{"kph","km/hr"}
    };
    word = word.simplified().toLower();
    if (!names.contains(word) && word.endsWith('s')) word.chop(1);
    return names.value(word);
}

Measurements recognize(const QString &text, const QHash<QString, QString> &answers) {
    Measurements out;
    static const QRegularExpression pattern(
        R"((?<![\w.,])(?:([+-]?\d+(?:\.\d+)?)(_|[ \t]*)|\b(?:in|to|into|as)\s+)(square\s+|cubic\s+)?((?:US|Imperial|fluid|metric|fl)\s+[a-z]+|degrees?\s+(?:Celsius|Fahrenheit)|°[CF]?|[a-z]+(?:\^-?\d+)?)(?:(?:/|\s+per\s+)([a-z]+))?(?![a-z]))",
        QRegularExpression::CaseInsensitiveOption);
    const bool conversion = text.startsWith("convert ",Qt::CaseInsensitive);
    const bool trig = text.contains(QRegularExpression(R"(\b(sin|cos|tan|angle))", QRegularExpression::CaseInsensitiveOption));
    auto resolve = [&](QString word, bool compound = false) -> QString {
        const auto lower = word.toLower().simplified();
        if (lower.startsWith("degree ") || lower.startsWith("degrees ")) return canonical(lower.section(' ',1));
        QStringList choices;
        if (lower == "gallon" || lower == "gallons" || word == "gal") choices = {"gal","galUK"};
        if (lower == "pound" || lower == "pounds") choices = {"lb","GBP"};
        if (lower == "ton" || lower == "tons") choices = {"t","short ton","long ton"};
        if (lower == "ounce" || lower == "ounces" || word == "oz") choices = {"oz","floz"};
        if (lower == "degree" || lower == "degrees" || word == "°") {
            if (trig) return "deg";
            choices = {"deg","degC","degF"};
        }
        if (word == "m" && !compound && text.contains(QRegularExpression(R"(\b(time|duration|hours?|hr|seconds?)\b)",
                                                            QRegularExpression::CaseInsensitiveOption)))
            choices = {"m","min"};
        if (choices.isEmpty()) return canonical(word);
        const auto answer = answers.value(choices.first()).simplified();
        for (const auto &choice : choices) {
            if (choice.compare(answer, Qt::CaseInsensitive) == 0 || canonical(answer) == choice) {
                if (choice == "GBP") return {};
                if (!Decimal::validUnit(choice)) out.invalid = true;
                return choice;
            }
        }
        if (out.ambiguity.isEmpty()) {
            out.ambiguity = lower;
            out.choices = choices;
        }
        return {};
    };
    qsizetype end = 0;
    auto matches = pattern.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        const auto number = match.captured(1);
        // Reject a partial literal, e.g. a valid prefix followed by another unit.
        if (match.captured(2) == "_" && match.capturedEnd() < text.size() &&
            QString("*/^_0123456789").contains(text.at(match.capturedEnd()))) out.invalid = true;
        const bool literal = match.captured(2) == "_";
        auto word = match.captured(4);
        if (!literal && word == "in" && !number.isEmpty() &&
            QRegularExpression(R"(^\s*(?!to\b|into\b|in\b|and\b)\w)").match(text.mid(match.capturedEnd())).hasMatch()) {
            // "5 in 2 hours" uses a preposition.
            continue;
        }
        QString unit = literal ? word : resolve(word, match.hasCaptured(5) || !match.captured(3).isEmpty());
        if (unit.isEmpty()) {
            if (literal || word.contains('^') || (conversion && out.ambiguity.isEmpty() &&
                (number.isEmpty() || answers.isEmpty()))) out.invalid = true;
            continue;
        }
        if (!match.captured(3).isEmpty()) unit += match.captured(3).startsWith('s', Qt::CaseInsensitive) ? "^2" : "^3";
        if (match.hasCaptured(5)) unit += "/" + (literal ? match.captured(5) : resolve(match.captured(5), true));
        if (!Decimal::validUnit(unit)) {
            if (out.ambiguity.isEmpty()) out.invalid = true;
            continue;
        }
        if (number.isEmpty()) {
            if (!out.target.isEmpty() && out.target != unit) out.invalid = true;
            out.target = unit;
            out.targetStart = match.capturedStart();
            out.targetEnd = match.capturedEnd();
            continue;
        }
        qsizetype group = 0;
        if (!out.inputs.isEmpty()) {
            const auto gap = text.mid(end, match.capturedStart()-end).trimmed().toLower();
            const auto &previous = out.inputs.last();
            const bool mixed = (gap.isEmpty() || gap == "and") && previous.unit != unit &&
                Decimal::quantity("convert","1",unit,"1",previous.unit).number.error == Decimal::Error::None;
            group = previous.group + !mixed;
        }
        out.inputs.append({match.captured(), number, unit, match.capturedStart(), group});
        end = match.capturedEnd();
    }
    static const QRegularExpression interval(
        R"(\b(difference|change|interval|increase|decrease|rise|drop|warmer|cooler|delta|rises|drops|falls)\b)",
        QRegularExpression::CaseInsensitiveOption);
    if (interval.match(text).hasMatch())
        for (const auto &item : out.inputs)
            if (QStringList{"degC","degF","degR","K"}.contains(item.unit)) out.invalid = true;
    // Only use a dimension as a tie-breaker for a single direct conversion.
    if (!out.choices.isEmpty() && !out.target.isEmpty() && out.inputs.isEmpty() &&
        !answers.contains(out.choices.first()) && conversion) {
        QString compatible;
        for (const auto &choice : out.choices) {
            if (!Decimal::validUnit(choice) ||
                Decimal::quantity("convert","1",out.target,"1",choice).number.error != Decimal::Error::None)
                continue;
            if (!compatible.isEmpty()) return out;
            compatible = choice;
        }
        if (!compatible.isEmpty() && out.choices.first() != "t") {
            auto clarified = answers;
            clarified.insert(out.choices.first(), compatible);
            const auto resolved = recognize(text, clarified);
            if (!resolved.directConversion(text).isEmpty()) return resolved;
        }
    }
    if (out.inputs.size() > 16) out.invalid = true;
    return out;
}
}
