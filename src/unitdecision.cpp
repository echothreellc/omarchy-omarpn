#include "unitdecision.h"
#include <QJsonArray>
#include <cmath>
#include <utility>

namespace Terminal::Llm::UnitDecision {
namespace {
const QString arithmeticKey = "plain_arithmetic";
struct Category {
    QString description, glossary;
    QStringList inputCategories{};
};

// The menu's thirteen physical categories have glossaries. Scalar options do not. Only locally defined strings reach the solver.
const QMap<QString, Category> &categories() {
    static const QMap<QString, Category> table{
        {"length", {"length or distance",
            "nanometer=nm, micrometer=um, millimeter=mm, centimeter=cm, meter=m, kilometer=km, "
            "inch=in, foot=ft, yard=yd, mile=mi, nautical mile=nmi", {"speed","time"}}},
        {"area", {"area",
            "square millimeter=mm^2, square centimeter=cm^2, square meter=m^2, square kilometer=km^2, "
            "square inch=in^2, square foot=ft^2, square yard=yd^2, square mile=mi^2, hectare=ha, acre=acre",
            {"length"}}},
        {"volume", {"volume or liquid capacity",
            "cubic centimeter=cm^3, cubic meter=m^3, cubic inch=in^3, cubic foot=ft^3, "
            "milliliter=mL, liter=L, US teaspoon=tsp, US tablespoon=tbsp, US fluid ounce=floz, "
            "US cup=cup, US pint=pt, US quart=qt, US gallon=gal, imperial gallon=galUK", {"length"}}},
        {"mass", {"mass or weight",
            "microgram=ug, milligram=mg, gram=g, kilogram=kg, metric ton=t, ounce=oz, pound=lb, stone=st"}},
        {"time", {"time or duration",
            "nanosecond=ns, microsecond=us, millisecond=ms, second=s, minute=min, hour=hr, day=d, week=wk", {"length","speed"}}},
        {"speed", {"speed or distance per time",
            "meters per second=m/s, kilometers per hour=km/hr, feet per second=ft/s, miles per hour=mph, knot=knot",
            {"length","time"}}},
        {"temperature", {"temperature",
            "degree Celsius=degC, degree Fahrenheit=degF, kelvin=K, degree Rankine=degR"}},
        {"angle", {"plane angle",
            "degree=deg, radian=rad, gradian=grad, arcminute=arcmin, arcsecond=arcsec"}},
        {"force_pressure", {"force or pressure",
            "newton=N, kilonewton=kN, pound-force=lbf, pascal=Pa, kilopascal=kPa, megapascal=MPa, "
            "bar=bar, standard atmosphere=atm, pounds per square inch=psi, torr=torr", {"mass","area"}}},
        {"energy_power", {"energy or power",
            "joule=J, kilojoule=kJ, calorie=cal, kilocalorie=kcal, watt-hour=Wh, kilowatt-hour=kWh, "
            "watt=W, kilowatt=kW, megawatt=MW, mechanical horsepower=hp", {"time"}}},
        {"frequency", {"frequency",
            "hertz=Hz, kilohertz=kHz, megahertz=MHz, gigahertz=GHz", {"time"}}},
        {"electrical", {"electrical quantities",
            "ampere=A, milliampere=mA, volt=V, millivolt=mV, kilovolt=kV, ohm=ohm, kilohm=kohm, "
            "farad=F, microfarad=uF, coulomb=C, henry=H"}},
        {"other_si", {"amount of substance (moles) or luminous intensity (candela)", "mole=mol, candela=cd"}},
        {"currency", {"money, e.g. a price, cost, tax amount or total after discounts", {}}},
        {"percentage_ratio", {"a percentage, ratio or fraction, including a percent of a plain number", {}}},
        {"no_units_used", {"plain arithmetic or counting without measurements, money, percentages or ratios", {}}},
        {"ambiguous", {"ambiguous units that need clarification", {}}}
    };
    return table;
}
}

QStringList shortlist(const Scores &scores) {
    if (scores.value(arithmeticKey) >= 0.90) return {"no_units_used"};
    QStringList result;
    for (auto it = scores.cbegin(); it != scores.cend(); ++it)
        if (it.key() != arithmeticKey && it.value() > 0.75) result << it.key();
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
        QString instruction = "Choose the primary unit category for the requested result. ";
        if (options.contains("no_units_used"))
            instruction += "Choose no_units_used for plain arithmetic with numbers and operators alone. ";
        instruction += "Choose ambiguous if different meanings of a unit would change the answer.";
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
        if (it.key() == "no_units_used")
            prompt = "Is this plain arithmetic or counting without measurements, money, percentages or ratios? "
                     "Numbers and operators alone, such as 3 * 8 or 7 plus 2, fit.";
        else if (isPhysical(it.key()))
            prompt += " Require a measurement context. Numbers and operators alone do not fit.";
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

QString hint(const QString &category) {
    if (category == "currency")
        return "Problem category: currency. Use scalar RPN for money. Omit currency signs and target.\n";
    if (category == "percentage_ratio")
        return "Problem category: percentages and ratios. Use scalar RPN. Omit target.\n";
    if (category == "no_units_used") return "No physical units used. Use scalar RPN.\n";
    const auto entry = categories().value(category);
    if (entry.glossary.isEmpty()) return {};
    const auto glossary = [](QString list) {
        return list.replace(", ", "\n").replace("=", " = ") + "\n\n";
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
        instructions += "If gallons are unspecified, ask whether US or imperial.\n";
    instructions +=
        "For every given number you must identify its unit (or unitless) and explain its use in "
        "the JSON interpretation field.\n"
        "In rpn every measurement MUST be a single token: number_symbol. "
        "Join the original number and unit with an underscore, never a space.\n"
        "Leave unitless numbers bare. Never supply conversion factors or offsets. "
        "Put the requested output symbol in target. Omit target if no output unit is requested. "
        "Never put convert in rpn. Omit the unit field. OmaRPN handles conversions.\n";
    return instructions;
}
}
