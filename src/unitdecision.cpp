#include "unitdecision.h"
#include <QJsonArray>
#include <QCoreApplication>
#include <cmath>
#include <utility>

namespace Terminal::Llm::UnitDecision {
namespace {
const QString arithmeticKey = "plain_arithmetic";
struct Unit {
    const char *name;
    QString symbol;
};

struct Category {
    QString description;
    QList<Unit> glossary;
    QStringList inputCategories{};
};

// The menu's thirteen physical categories have glossaries. Scalar options do not. Only locally defined strings reach the solver.
const QMap<QString, Category> &categories() {
    static const QMap<QString, Category> table{
        {"length", {"length or distance",
            {
                {QT_TR_NOOP("nanometer"), "nm"},
                {QT_TR_NOOP("micrometer"), "um"},
                {QT_TR_NOOP("millimeter"), "mm"},
                {QT_TR_NOOP("centimeter"), "cm"},
                {QT_TR_NOOP("meter"), "m"},
                {QT_TR_NOOP("kilometer"), "km"},
                {QT_TR_NOOP("inch"), "in"},
                {QT_TR_NOOP("foot"), "ft"},
                {QT_TR_NOOP("yard"), "yd"},
                {QT_TR_NOOP("mile"), "mi"},
                {QT_TR_NOOP("nautical mile"), "nmi"}
            }, {"speed","time"}}},
        {"area", {"area",
            {
                {QT_TR_NOOP("square millimeter"), "mm^2"},
                {QT_TR_NOOP("square centimeter"), "cm^2"},
                {QT_TR_NOOP("square meter"), "m^2"},
                {QT_TR_NOOP("square kilometer"), "km^2"},
                {QT_TR_NOOP("square inch"), "in^2"},
                {QT_TR_NOOP("square foot"), "ft^2"},
                {QT_TR_NOOP("square yard"), "yd^2"},
                {QT_TR_NOOP("square mile"), "mi^2"},
                {QT_TR_NOOP("hectare"), "ha"},
                {QT_TR_NOOP("acre"), "acre"}
            },
            {"length"}}},
        {"volume", {"volume or liquid capacity",
            {
                {QT_TR_NOOP("cubic centimeter"), "cm^3"},
                {QT_TR_NOOP("cubic meter"), "m^3"},
                {QT_TR_NOOP("cubic inch"), "in^3"},
                {QT_TR_NOOP("cubic foot"), "ft^3"},
                {QT_TR_NOOP("milliliter"), "mL"},
                {QT_TR_NOOP("liter"), "L"},
                {QT_TR_NOOP("US teaspoon"), "tsp"},
                {QT_TR_NOOP("US tablespoon"), "tbsp"},
                {QT_TR_NOOP("US fluid ounce"), "floz"},
                {QT_TR_NOOP("US cup"), "cup"},
                {QT_TR_NOOP("US pint"), "pt"},
                {QT_TR_NOOP("US quart"), "qt"},
                {QT_TR_NOOP("US gallon"), "gal"},
                {QT_TR_NOOP("imperial gallon"), "galUK"}
            }, {"length"}}},
        {"mass", {"mass or weight",
            {
                {QT_TR_NOOP("microgram"), "ug"},
                {QT_TR_NOOP("milligram"), "mg"},
                {QT_TR_NOOP("gram"), "g"},
                {QT_TR_NOOP("kilogram"), "kg"},
                {QT_TR_NOOP("metric ton"), "t"},
                {QT_TR_NOOP("ounce"), "oz"},
                {QT_TR_NOOP("pound"), "lb"},
                {QT_TR_NOOP("stone"), "st"}
            }}},
        {"time", {"time or duration",
            {
                {QT_TR_NOOP("nanosecond"), "ns"},
                {QT_TR_NOOP("microsecond"), "us"},
                {QT_TR_NOOP("millisecond"), "ms"},
                {QT_TR_NOOP("second"), "s"},
                {QT_TR_NOOP("minute"), "min"},
                {QT_TR_NOOP("hour"), "hr"},
                {QT_TR_NOOP("day"), "d"},
                {QT_TR_NOOP("week"), "wk"}
            }, {"length","speed"}}},
        {"speed", {"speed or distance per time",
            {
                {QT_TR_NOOP("meters per second"), "m/s"},
                {QT_TR_NOOP("kilometers per hour"), "km/hr"},
                {QT_TR_NOOP("feet per second"), "ft/s"},
                {QT_TR_NOOP("miles per hour"), "mph"},
                {QT_TR_NOOP("knot"), "knot"}
            },
            {"length","time"}}},
        {"temperature_interval", {"a temperature difference or change (rise or fall BY an amount)", {}}},
        {"temperature", {"an absolute temperature reading (including a rise or fall TO a reading)",
            {
                {QT_TR_NOOP("degree Celsius"), "degC"},
                {QT_TR_NOOP("degree Fahrenheit"), "degF"},
                {QT_TR_NOOP("kelvin"), "K"},
                {QT_TR_NOOP("degree Rankine"), "degR"}
            }}},
        {"angle", {"plane angle",
            {
                {QT_TR_NOOP("degree"), "deg"},
                {QT_TR_NOOP("radian"), "rad"},
                {QT_TR_NOOP("gradian"), "grad"},
                {QT_TR_NOOP("arcminute"), "arcmin"},
                {QT_TR_NOOP("arcsecond"), "arcsec"}
            }}},
        {"force_pressure", {"force or pressure",
            {
                {QT_TR_NOOP("newton"), "N"},
                {QT_TR_NOOP("kilonewton"), "kN"},
                {QT_TR_NOOP("pound-force"), "lbf"},
                {QT_TR_NOOP("pascal"), "Pa"},
                {QT_TR_NOOP("kilopascal"), "kPa"},
                {QT_TR_NOOP("megapascal"), "MPa"},
                {QT_TR_NOOP("bar"), "bar"},
                {QT_TR_NOOP("standard atmosphere"), "atm"},
                {QT_TR_NOOP("pounds per square inch"), "psi"},
                {QT_TR_NOOP("torr"), "torr"}
            }, {"mass","area"}}},
        {"energy_power", {"energy or power",
            {
                {QT_TR_NOOP("joule"), "J"},
                {QT_TR_NOOP("kilojoule"), "kJ"},
                {QT_TR_NOOP("calorie"), "cal"},
                {QT_TR_NOOP("kilocalorie"), "kcal"},
                {QT_TR_NOOP("watt-hour"), "Wh"},
                {QT_TR_NOOP("kilowatt-hour"), "kWh"},
                {QT_TR_NOOP("watt"), "W"},
                {QT_TR_NOOP("kilowatt"), "kW"},
                {QT_TR_NOOP("megawatt"), "MW"},
                {QT_TR_NOOP("mechanical horsepower"), "hp"}
            }, {"time"}}},
        {"frequency", {"frequency",
            {
                {QT_TR_NOOP("hertz"), "Hz"},
                {QT_TR_NOOP("kilohertz"), "kHz"},
                {QT_TR_NOOP("megahertz"), "MHz"},
                {QT_TR_NOOP("gigahertz"), "GHz"}
            }, {"time"}}},
        {"electrical", {"electrical quantities",
            {
                {QT_TR_NOOP("ampere"), "A"},
                {QT_TR_NOOP("milliampere"), "mA"},
                {QT_TR_NOOP("volt"), "V"},
                {QT_TR_NOOP("millivolt"), "mV"},
                {QT_TR_NOOP("kilovolt"), "kV"},
                {QT_TR_NOOP("ohm"), "ohm"},
                {QT_TR_NOOP("kilohm"), "kohm"},
                {QT_TR_NOOP("farad"), "F"},
                {QT_TR_NOOP("microfarad"), "uF"},
                {QT_TR_NOOP("coulomb"), "C"},
                {QT_TR_NOOP("henry"), "H"}
            }}},
        {"other_si", {"amount of substance (moles) or luminous intensity (candela)", {
                {QT_TR_NOOP("mole"), "mol"},
                {QT_TR_NOOP("candela"), "cd"}
            }}},
        {"currency", {"money, e.g. a price, cost, tax amount or total after discounts", {}}},
        {"percentage_ratio", {"a percentage, ratio or fraction, including a percent of a plain number", {}}},
        {"no_units_used", {"plain arithmetic or counting without measurements, money, percentages or ratios", {}}},
        {"unspecified_gallon", {"gallons without a specified standard", {}}},
        {"ambiguous", {"ambiguous units that need clarification", {}}}
    };
    return table;
}
}

QStringList shortlist(const Scores &scores) {
    if (scores.value(arithmeticKey) >= 0.90) return {"no_units_used"};
    // A volume classification cannot resolve which gallon the user meant.
    if (scores.value("unspecified_gallon") > 0.75) return {"unspecified_gallon"};
    QStringList result;
    for (auto it = scores.cbegin(); it != scores.cend(); ++it)
        if (it.key() != arithmeticKey && it.value() > 0.75) result << it.key();
    return result;
}

QJsonObject questions(const QStringList &finalists, const QString &countryHint) {
    QJsonObject result;
    const auto &table = categories();
    if (!finalists.isEmpty()) {
        QJsonObject options;
        for (const auto &name : finalists) {
            if (!table.contains(name)) return {};
            options.insert(name, table.value(name).description);
        }
        if (options.size() < 2 || options.size() != finalists.size()) return {};
        QString instruction = "Choose the primary unit category for the requested result. ";
        if (options.contains("no_units_used"))
            instruction += "Choose no_units_used for plain arithmetic with numbers and operators alone. ";
        instruction += "Choose ambiguous if different meanings of a unit would change the answer.";
        if (!countryHint.isEmpty()) instruction += ' ' + countryHint;
        return {{"units", QJsonObject{
            {"type","choice"},
            {"instructions",instruction},
            {"criteria",options}}}};
    }
    result.insert(arithmeticKey, QJsonObject{
        {"type","noul"},
        {"instructions","Is this plain numerical arithmetic without measurements, money, percentages or explicit ratios?"},
        {"criteria",QJsonObject{
            {"true","Bare numbers and arithmetic operators or words, including multiplication and division."},
            {"false","Measurements, units, prices, percentages, explicit ratios or other tasks."}}}});
    for (auto it = table.cbegin(); it != table.cend(); ++it) {
        const bool ambiguous = it.key() == "ambiguous";
        QString prompt = ambiguous ? "Does a unit in the question have multiple plausible meanings?" :
            "Is the primary unit category " + it.value().description + "? Prefer the requested result over intermediate inputs.";
        if (it.key() == "unspecified_gallon") {
            result.insert(it.key(), QJsonObject{{"type","score"},
                {"instructions","Does the question use gallons as an input or output without specifying which gallon? "
                                "Do not infer the standard from location. Explicit US, imperial, UK, _gal and _galUK are specified."},
                {"criteria",QJsonArray{"No gallons or the standard is specified", "Gallons with no standard specified"}}});
            continue;
        }
        if (it.key() == "no_units_used")
            prompt = "Is this plain arithmetic or counting without measurements, money, percentages or ratios? "
                     "Numbers and operators alone, such as 3 * 8 or 7 plus 2, fit.";
        else if (isPhysical(it.key()))
            prompt += " Require a measurement context. Numbers and operators alone do not fit.";
        if (ambiguous && !countryHint.isEmpty()) prompt += ' ' + countryHint;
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
    if (answers.size() != categories().size() + 1) return {};
    for (auto it = answers.begin(); it != answers.end(); ++it) {
        const auto answer = it.value().toObject();
        const bool arithmetic = it.key() == arithmeticKey;
        const QString type = arithmetic ? "noul" : "score";
        const auto score = answer.value(type).toDouble(-1);
        if ((!arithmetic && !categories().contains(it.key())) || answer.value("type") != type ||
            !std::isfinite(score) || score < 0 || score > 1) return {};
        result.insert(it.key(), score);
    }
    return result;
}

QString winner(const Scores &scores) {
    double first = -1, second = -1;
    QString best;
    for (auto it = scores.cbegin(); it != scores.cend(); ++it) {
        if (it.key() == arithmeticKey) continue;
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

bool isPhysical(const QString &category) {
    return !categories().value(category).glossary.isEmpty();
}

QString unitName(const QString &symbol) {
    for (const auto &category : categories())
        for (const auto &unit : category.glossary)
            if (unit.symbol == symbol) return QCoreApplication::translate("QObject", unit.name);
    return {};
}

QString hint(const QString &category) {
    if (category == "currency")
        return "Problem category: currency. Use scalar RPN for money. Omit currency signs and target.\n";
    if (category == "percentage_ratio")
        return "Problem category: percentages and ratios. Use scalar RPN. Omit target.\n";
    if (category == "no_units_used") return "No physical units used. Use scalar RPN.\n";
    const auto entry = categories().value(category);
    if (entry.glossary.isEmpty()) return {};
    // Keep model instructions in English regardless of the display language.
    const auto glossary = [](const QList<Unit> &units) {
        QString list;
        for (const auto &unit : units)
            list += QString::fromUtf8(unit.name) + " = " + unit.symbol + '\n';
        return list + '\n';
    };
    QString instructions = "Problem category: " + category + " (" + entry.description + ").\n"
        "For rpn and target use ONLY symbols to the right of = below. "
        "Copy each symbol exactly, including case and punctuation. "
        "Never invent abbreviations or copy a different spelling from the question. "
        "If a required unit is missing or unclear, ask for clarification.\n"
        "Allowed units:\n" + glossary(entry.glossary);
    for (const auto &related : entry.inputCategories)
        instructions += "Allowed " + related + " inputs:\n" + glossary(categories().value(related).glossary);
    if (category == "volume")
        instructions += "If gallons are unspecified, ask whether US or imperial. Never infer a gallon from locale.\n";
    instructions +=
        "For every given number you must identify its unit (or unitless) and explain its use in "
        "the JSON interpretation field.\n"
        "In rpn every measurement MUST be a single token: number_symbol. "
        "Join the original number and unit with an underscore, never a space.\n"
        "Leave unitless numbers bare. Never supply conversion factors or offsets. "
        "For a direct conversion, return only the original measured quantity unchanged in rpn. "
        "Never divide by the target unit to convert. OmaRPN performs the conversion.\n"
        "For target copy ONLY the symbol after =, never the unit name before =. "
        "Omit target if no output unit is requested. "
        "Never put convert in rpn. Omit the unit field.\n";
    QStringList targets;
    for (const auto &unit : entry.glossary) targets << unit.symbol;
    instructions += "If requested, target must be exactly one of: " + targets.join(", ") + "\n"
        "Choose from this list even if the question uses another spelling.\n";
    return instructions;
}
}
