#include "unitdecision.h"
#include <QJsonArray>
#include <cmath>
#include <utility>

namespace Terminal::Llm::UnitDecision {
namespace {
struct Category {
    QString description, symbols;
};

// The menu's thirteen categories. Only locally defined strings reach the solver.
const QMap<QString, Category> &categories() {
    static const QMap<QString, Category> table{
        {"length", {"length or distance", "nm um mm cm m km in ft yd mi nmi"}},
        {"area", {"area", "mm^2 cm^2 m^2 km^2 in^2 ft^2 yd^2 mi^2 ha acre"}},
        {"volume", {"volume or liquid capacity", "cm^3 m^3 in^3 ft^3 mL L tsp tbsp floz cup pt qt gal galUK"}},
        {"mass", {"mass or weight", "ug mg g kg t oz lb st"}},
        {"time", {"time or duration", "ns us ms s min hr d wk"}},
        {"speed", {"speed or distance per time", "m/s km/hr ft/s mph knot"}},
        {"temperature", {"temperature", "degC degF K degR"}},
        {"angle", {"plane angle", "deg rad grad arcmin arcsec"}},
        {"force_pressure", {"force or pressure", "N kN lbf Pa kPa MPa bar atm psi torr"}},
        {"energy_power", {"energy or power", "J kJ cal kcal Wh kWh W kW MW hp"}},
        {"frequency", {"frequency", "Hz kHz MHz GHz"}},
        {"electrical", {"electrical quantities", "A mA V mV kV ohm kohm F uF C H"}},
        {"other_si", {"amount of substance (moles) or luminous intensity (candela)", "mol cd"}},
        {"no_units_used", {"no physical units used, e.g. pure arithmetic or counting", {}}},
        {"ambiguous", {"ambiguous units that need clarification", {}}}
    };
    return table;
}
}

QStringList shortlist(const Scores &scores) {
    QStringList result;
    for (auto it = scores.cbegin(); it != scores.cend(); ++it)
        if (it.value() > 0.75) result << it.key();
    return result;
}

QJsonObject questions(const QStringList &finalists) {
    QJsonObject result;
    const auto &table = categories();
    if (!finalists.isEmpty()) {
        QJsonObject options;
        for (const auto &name : finalists) {
            if (!table.contains(name)) return {};
            options.insert(name, table.value(name).description);
        }
        if (options.size() < 2 || options.size() != finalists.size()) return {};
        return {{"units", QJsonObject{
            {"type","choice"},
            {"instructions","Choose the primary unit category for the requested result. "
                            "Choose ambiguous if different meanings of a unit would change the answer."},
            {"criteria",options}}}};
    }
    for (auto it = table.cbegin(); it != table.cend(); ++it) {
        const bool ambiguous = it.key() == "ambiguous";
        const QString prompt = ambiguous ? "Does a unit in the question have multiple plausible meanings?" :
            "Is the primary unit category " + it.value().description + "? Prefer the requested result over intermediate inputs.";
        const auto levels = ambiguous ?
            QJsonArray{"No ambiguity or no units", "Different meanings would change the answer"} :
            QJsonArray{"Does not fit","Fits"};
        result.insert(it.key(), QJsonObject{{"type","score"},{"instructions",prompt},{"criteria",levels}});
    }
    return result;
}

Scores decode(const QJsonObject &answers, const QStringList &finalists) {
    Scores result;
    if (!finalists.isEmpty()) {
        const auto answer = answers.value("units").toObject();
        const auto choice = answer.value("choice").toString();
        const auto probabilities = answer.value("probabilities").toObject();
        if (answers.size() != 1 || answer.value("type") != "choice" || !finalists.contains(choice) ||
            probabilities.size() != finalists.size() || finalists.size() < 2) return {};
        double sum = 0;
        for (const auto &name : finalists) {
            const auto probability = probabilities.value(name).toDouble(-1);
            if (!categories().contains(name) || !std::isfinite(probability) ||
                probability < 0 || probability > 1) return {};
            result.insert(name, probability);
            sum += probability;
        }
        // Some providers round the reported probabilities.
        if (std::abs(sum - 1) > 0.001 || result.size() != finalists.size()) return {};
        for (double probability : std::as_const(result))
            if (probability > result.value(choice)) return {};
        return result;
    }
    if (answers.size() != categories().size()) return {};
    for (auto it = answers.begin(); it != answers.end(); ++it) {
        const auto answer = it.value().toObject();
        const auto score = answer.value("score").toDouble(-1);
        if (!categories().contains(it.key()) || answer.value("type") != "score" ||
            !std::isfinite(score) || score < 0 || score > 1) return {};
        result.insert(it.key(), score);
    }
    return result;
}

QString winner(const Scores &scores) {
    double first = -1, second = -1;
    QString best;
    for (auto it = scores.cbegin(); it != scores.cend(); ++it) {
        if (it.value() > first) {
            second = first;
            first = it.value();
            best = it.key();
        } else if (it.value() > second) second = it.value();
    }
    // Decimal scores at the inclusive margin can differ by a rounding error.
    if (scores.size() < 2 || first < 0.70 || first - second + 1e-15 < 0.15)
        return "ambiguous";
    return best;
}

QString hint(const QString &category) {
    if (category == "no_units_used") return "No physical units used. Use scalar RPN.\n";
    const auto entry = categories().value(category);
    if (entry.symbols.isEmpty()) return {};
    return "Unit hint: " + entry.description + ". Relevant units: " + entry.symbols +
        ". Keep RPN numbers scalar. Put any result unit in the optional unit field.\n";
}
}
