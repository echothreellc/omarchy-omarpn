#include "hp48.h"
#include "backend.h"
#include "decimal.h"
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>

namespace {
// HP 48 Handbook, ASCII File Transfer and Character Translations, pp. 46–47.
// Use T(3) decimal escapes so even the source delimiters survive ASCII links.
const QString header = "%%HP: T(3)A(D)F(.);";
const QMap<QChar, int> special{
    {u'√', 131}, {u'≤', 137}, {u'≥', 138}, {u'≠', 139}, {u'α', 140}, {u'→', 141}, {u'π', 135}
};

QString encode(const QString &source) {
    QString text;
    for (QChar ch : source) {
        const int code = special.value(ch, ch.unicode());
        if (code > 255 || (ch.unicode() >= 127 && ch.unicode() <= 160)) return {};
        if (code > 126 || ch == '\\') text += QString("\\%1").arg(code, 3, 10, QChar('0'));
        else text += ch;
    }
    return text;
}

QString decode(const QString &source) {
    static const QMap<QString, QString> escapes{
        {"<<", "«"}, {">>", "»"}, {"->", "→"}, {"<=", "≤"}, {">=", "≥"},
        {"=/", "≠"}, {"v/", "√"}, {"pi", "π"}, {"Ga", "α"}
    };
    QString text;
    for (int i = 0; i < source.size(); ++i) {
        if (source[i] != '\\') {
            text += source[i];
            continue;
        }
        const auto pair = source.mid(i + 1, 2);
        if (escapes.contains(pair)) {
            text += escapes[pair];
            i += 2;
        } else if (i + 1 < source.size() && source[i + 1] == '\\') {
            text += '\\';
            ++i;
        } else {
            const auto digits = source.mid(i + 1, 3);
            bool ok;
            const int code = digits.toInt(&ok);
            if (!ok || digits.size() != 3 || !digits.front().isDigit() || code < 32 || code > 255) return {};
            if (code >= 127 && code <= 160 && !special.values().contains(code)) return {};
            text += special.key(code, QChar(code));
            i += 3;
        }
    }
    return text;
}

// Only map commands with a known spelling on the 48. Names are case sensitive.
bool isCommand(const QString &word) {
    static const auto commands = Backend::controlWords + QString(
        "dup drop over swap roll pick clear lastarg rand sq inv neg sign abs arg rect re im conj r→c c→r mod ln log exp "
        "sin cos tan asin acos atan sinh cosh tanh asinh acosh atanh and or xor not "
        "sto rcl eval same get put size pos →list list→ →str str→ disp cllcd freeze "
        "dot cross det trace rank cond rref lu lq qr svl svd schur egv egvl lsq trn idn con rdm ranm row+ row- col+ col- rswp cswp rci rcij "
        "→row row→ →col col→ geti puti sub repl "
        "input msgbox key wait").split(' ');
    return commands.contains(word);
}

const QMap<QString, QString> aliases{
    {"<<", "«"}, {">>", "»"}, {"->", "→"}, {"->str", "→str"}, {"str->", "str→"},
    {"->row", "→row"}, {"row->", "row→"}, {"->col", "→col"}, {"col->", "col→"},
    {"->list", "→list"}, {"list->", "list→"}, {"!=", "≠"}, {"<=", "≤"}, {">=", "≥"},
    {"r->c", "r→c"}, {"c->r", "c→r"}, {"square", "sq"}, {"enter", "dup"}, {"random", "rand"}
};
const QMap<QString, QString> symbols{{"sqrt", "√"}, {"pi", "π"}, {"purg", "PURGE"}};

QString translate(QString word, bool importing, bool inList = false) {
    if (inList) {
        // Native prompt grammars have no HP 48 flag encoding.
        if (word == "rpn" || word == "fun" || word == "obj") return {};
        if (word == "α" || (!importing && word == "alpha")) return "α";
        if (importing && (word == "ALG" || word == "V")) return word.toLower();
        if (!importing && (word == "alg" || word == "v")) return word.toUpper();
    }
    static const QStringList punctuation = QString("« » → { } + - * / ^ == ≠ ≤ ≥ < >").split(' ');
    static const QRegularExpression number(R"(^[+-]?(?:\d+\.?\d*|\.\d+)(?:[Ee][+-]?\d+)?$)");
    static const QRegularExpression name(R"(^[A-Za-z][A-Za-z0-9]*$)");
    if (word.startsWith('"')) {
        if (!word.endsWith('"') || word.contains('\\') || word.contains(QChar::ReplacementCharacter)) return {};
        return word;
    }
    if (word.startsWith('[')) {
        // Only decimal arrays are portable. Validate nested literals too.
        Backend array;
        array.press("paste", word);
        if (word.contains('/') || !array.error().isEmpty()) return {};
        return importing ? word.toLower() : word.toUpper();
    }
    if (word.startsWith('(') && Decimal::parseComplex(word).error == Decimal::Error::None)
        return importing ? word.toLower() : word.toUpper();
    if (number.match(word).hasMatch()) return importing ? word.toLower() : word.toUpper();
    if (!importing) word = aliases.value(word, word);
    if (punctuation.contains(word)) return word;
    if (importing) {
        if (symbols.values().contains(word)) return symbols.key(word);
        if (word == word.toUpper() && isCommand(word.toLower())) return word.toLower();
    } else {
        if (symbols.contains(word)) return symbols[word];
        if (isCommand(word)) return word.toUpper();
    }
    const bool quoted = word.size() > 2 && word.startsWith('\'') && word.endsWith('\'');
    const auto id = quoted ? word.sliced(1, word.size() - 2) : word;
    if (!name.match(id).hasMatch() || Backend::variableName(id).isEmpty() ||
        (id.size() == 1 && QString("ABCDEF").contains(id)) ||
        (id == id.toUpper() && isCommand(id.toLower())) || symbols.values().contains(id)) return {};
    return word;
}
}

int translateHp48(const QString &path, bool importing, QTextStream &output, QTextStream &errors) {
    auto fail = [&](const QString &detail) {
        errors << path << ": " << detail << Qt::endl;
        return 1;
    };
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(file.errorString());
    auto source = QString::fromUtf8(file.readAll()).trimmed();
    if (file.error() != QFileDevice::NoError) return fail(file.errorString());
    if (importing && source.startsWith("%%HP")) {
        if (!source.startsWith(header)) return fail(QObject::tr("Invalid program"));
        source = decode(source.sliced(header.size()));
    }
    QStringList words;
    // Flags are unquoted names only in lists. Preserve the case of local
    // names in programs, even in program objects embedded in lists.
    QStringList containers;
    auto convert = [&](const QString &word, bool toNative) {
        if (word == "{" || word == "«" || word == "<<") containers.append(word);
        if ((word == "}" || word == "»" || word == ">>") && !containers.isEmpty()) containers.removeLast();
        return translate(word, toNative, !containers.isEmpty() && containers.last() == "{");
    };
    for (const auto &line : source.split('\n')) {
        if (!importing && line.startsWith("#!")) continue;
        for (const auto &word : Backend::tokenize(line, false)) {
            if (!importing && word == "#") break;
            const auto translated = convert(word, importing);
            if (translated.isEmpty()) return fail(word + ": " + QObject::tr("Invalid program"));
            if (!importing && Backend::variableActions.contains(word) && !words.isEmpty()
                && !words.last().startsWith('\'')) {
                const auto name = translate("'" + words.last() + "'", false);
                if (name.isEmpty()) return fail(word + ": " + QObject::tr("Invalid variable name"));
                words.last() = name;
            }
            words.append(translated);
        }
    }
    // A transfer holds one object. Enclose a script's definitions and invocation
    // in a program so receiving a file never executes it.
    if (words.isEmpty()) return fail(QObject::tr("Invalid program"));
    int depth = 0;
    bool single = words.first() == "«";
    for (int i = 0; i < words.size(); ++i) {
        if (words[i] == "«") ++depth;
        if (words[i] == "»") --depth;
        if (!depth && i + 1 < words.size()) single = false;
    }
    if (!single && !importing) {
        words.prepend("«");
        words.append("»");
    }
    QStringList native;
    containers.clear();
    for (const auto &word : words) native.append(importing ? word : convert(word, true));
    Backend check;
    check.press("paste", native.join(' '));
    if (native.first() != "«" || !check.error().isEmpty()) return fail(QObject::tr("Invalid program"));
    const auto text = words.join(' ');
    if (importing) output << text << '\n';
    else {
        const auto ascii = encode(text);
        if (ascii.isEmpty()) return fail(QObject::tr("Invalid string"));
        output << header << '\n' << ascii << '\n';
    }
    return 0;
}
