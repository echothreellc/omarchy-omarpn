#include "tuipanel.h"
#include "decimal.h"
#include "tuiworkspace.h"

namespace Tui {
static QMap<QString, QString> unitLabels() {
    static const QMap<QString, QString> aliases{
        {"deg", "°"}, {"degC", "°C"}, {"degF", "°F"}, {"arcmin", "′"}, {"arcsec", "″"}
    };
    const QList<QPair<QString, QString>> groups{
        {QObject::tr("Length"), "nm um mm cm m km in ft yd mi nmi"},
        {QObject::tr("Area"), "mm^2 cm^2 m^2 km^2 in^2 ft^2 yd^2 mi^2 ha acre"},
        {QObject::tr("Volume"), "cm^3 m^3 in^3 ft^3 mL L tsp tbsp floz cup pt qt gal galUK"},
        {QObject::tr("Mass"), "ug mg g kg t oz lb st"},
        {QObject::tr("Time"), "ns us ms s min hr d wk"},
        {QObject::tr("Speed"), "m/s km/hr ft/s mph knot"},
        {QObject::tr("Temperature"), "degC degF K degR"},
        {QObject::tr("Angle"), "deg rad grad arcmin arcsec"},
        {QObject::tr("Force and pressure"), "N kN lbf Pa kPa MPa bar atm psi torr"},
        {QObject::tr("Energy and power"), "J kJ cal kcal Wh kWh W kW MW hp"},
        {QObject::tr("Frequency"), "Hz kHz MHz GHz"},
        {QObject::tr("Electrical units"), "A mA V mV kV ohm kohm F uF C H"},
        {QObject::tr("Other SI base units"), "mol cd"},
    };
    QMap<QString, QString> labels;
    for (const auto &[category, symbols] : groups)
        for (const auto &symbol : symbols.split(' '))
            labels.insert(symbol, aliases.contains(symbol) ? aliases.value(symbol) + "  ·  " + category : category);
    return labels;
}

void Panel::open(const QString &name, const Backend &engine) {
    *this = {};
    id = name;
    if (id == "F3") {
        title = QObject::tr("Base");
        const auto mode = engine.display();
        status = mode.value("base").toString() + "  ·  " + mode.value("wordSize").toString() + " bit";
        choices = {{"B", "BIN  ·  2", "bin"}, {"O", "OCT  ·  8", "oct"},
                   {"D", "DEC  ·  10", "dec"}, {"H", "HEX  ·  16", "hex"},
                   {"S", "X → STWS  (1–64 bit)", "stws"}, {"R", "RCWS → X", "rcws"}};
    }
    if (id == "F4") {
        title = QObject::tr("Angle");
        status = engine.angleUnit();
        choices = {{"D", "DEG  ·  360°", "deg"}, {"R", "RAD  ·  2π", "rad"},
                   {"G", "GRAD  ·  400", "grad"}};
    }
    if (id == "F6") {
        title = QObject::tr("Complex");
        status = engine.display().value("complexMode").toString() + "  ·  " + engine.angleUnit();
        choices = {{"E", QObject::tr("Enter complex number"), "components"},
                   {"I", QObject::tr("Imaginary unit"), "imaginaryUnit"},
                   {"R", "RECT  ·  (a,b)", "rect"}, {"P", "POLAR  ·  r ∠ θ", "polar"},
                   {"R→C", QObject::tr("Combine"), "r→c"}, {"C→R", QObject::tr("Split"), "c→r"},
                   {"RE", QObject::tr("Real part"), "re"}, {"IM", QObject::tr("Imaginary part"), "im"},
                   {"CONJ", QObject::tr("Conjugate"), "conj"}, {"ABS", QObject::tr("Magnitude"), "abs"},
                   {"ARG", QObject::tr("Angle"), "arg"}, {"SIGN", QObject::tr("Direction"), "sign"}};
    }
    if (id == "Alt+M") {
        title = QObject::tr("Memory");
        searchable = true;
        memory(engine);
    }
    if (id == "F5") {
        title = QObject::tr("Units");
        searchable = true;
        status = "X  " + (engine.hasX() ? engine.rows().last() : QString("—"));
        const auto labels = unitLabels();
        for (const auto &symbol : Decimal::unitSymbols())
            choices.append({symbol, labels.value(symbol, title), "unit:" + symbol});
    }
    filterChoices();
    updatePreview(engine);
}

void Panel::memory(const Backend &engine) {
    choices.clear();
    const auto vars = engine.variables();
    const auto regs = engine.memory();
    const auto action = QStringList{"RCL", "STO", "PURG"}.at(tab);
    status = "Tab  ·  " + action + "    A–F  /  " + QObject::tr("Variables");
    if (tab != 2) {
        for (int i = 0; i < regs.size(); ++i) {
            const auto name = QString("ABCDEF").mid(i, 1);
            choices.append({name, "A–F  ·  " + regs[i], tab ? "sto" + name : name, {},
                            tab ? QObject::tr("Replace %1? [y/N]").arg(name) : QString()});
        }
    }
    for (auto it = vars.cbegin(); it != vars.cend(); ++it) {
        const auto name = it.key();
        choices.append({name, QObject::tr("Variables") + "  ·  " + it.value().toString(),
                        action.toLower(), name, tab == 1 ? QObject::tr("Replace %1? [y/N]").arg(name) :
                        tab == 2 ? QObject::tr("Delete %1? [y/N]").arg(name) : QString()});
    }
}

void Panel::filterChoices() {
    selected = 0;
    matches.clear();
    QList<Choice> prefixes, parts;
    for (const auto &item : choices) {
        if (!filter.isEmpty() && item.key == filter) matches.prepend(item);
        else if (filter.isEmpty() || !item.key.compare(filter, Qt::CaseInsensitive))
            matches.append(item);
        else if (item.key.startsWith(filter, Qt::CaseInsensitive))
            prefixes.append(item);
        else if ((item.key + " " + item.label).contains(filter, Qt::CaseInsensitive))
            parts.append(item);
    }
    matches += prefixes;
    matches += parts;
    if (id == "Alt+M" && tab == 1 && !filter.isEmpty() &&
        (matches.isEmpty() || matches.first().key != filter))
        matches.append({filter, "X → " + filter, "sto", filter});
}

void Panel::navigate(const Event &event, int height, const Backend &engine) {
    const auto key = event.key;
    const int last = qMax(0, int(matches.size()) - 1);
    if (key == Key::Tab && id == "Alt+M") {
        tab = (tab + 1) % 3;
        memory(engine);
        filterChoices();
    } else if (key == Key::Home) selected = 0;
    else if (key == Key::End) selected = last;
    else if (key == Key::Up || key == Key::PageUp)
        selected = qMax(0, selected - (key == Key::Up ? 1 : height));
    else if (key == Key::Down || key == Key::PageDown)
        selected = qMin(last, selected + (key == Key::Down ? 1 : height));
    else if (key == Key::Text || key == Key::Backspace) {
        const auto ch = QString::fromWCharArray(&event.character, 1);
        if (searchable) {
            if (key == Key::Text) filter += ch;
            else if (!filter.isEmpty()) filter.chop(filter.back().isLowSurrogate() ? 2 : 1);
            filterChoices();
        } else if (key == Key::Text) {
            for (int i = 0; i < matches.size(); ++i)
                if (!matches[i].key.compare(ch, Qt::CaseInsensitive)) selected = i;
        }
    } else return;
    updatePreview(engine);
}

void Panel::apply(Backend &target, const Choice &item) {
    target.press(item.action, item.payload);
}

void Panel::updatePreview(const Backend &engine) {
    invalid = false;
    preview.clear();
    if (matches.isEmpty()) return;
    const auto &item = current();
    if (item.action.isEmpty()) return;
    if (item.action == "components") {
        preview = "(a,b)";
        return;
    }
    Backend copy;
    const auto options = engine.options();
    for (auto it = options.cbegin(); it != options.cend(); ++it) copy.configure(it.key(), it.value());
    if (!copy.restore(engine.save())) {
        invalid = true;
        preview = QObject::tr("Cannot read session");
        return;
    }
    apply(copy, item);
    invalid = !copy.error().isEmpty();
    if (invalid) preview = copy.error();
    else if (id == "Alt+M") {
        if (tab == 0) {
            View mode;
            mode.base = copy.display().value("base").toString();
            mode.wordSize = copy.display().value("wordSize").toString() + " bit";
            preview = valueType(copy.inspectLevel(1), mode) + "  ·  " + copy.rows().last();
        } else preview = tab == 1 ? engine.rows().last() + " → " + item.key : "PURG  " + item.key;
    } else if (id == "F3") {
        const auto mode = copy.display();
        preview = mode.value("base").toString() + "  ·  " + mode.value("wordSize").toString() + " bit";
        if (copy.hasX()) preview += "   X  " + copy.rows().last();
    } else if (id == "F4") preview = copy.angleUnit();
    else if (item.action == "polar" || item.action == "rect") {
        preview = copy.display().value("complexMode").toString();
        if (copy.hasX()) preview += "   X  " + copy.rows().last();
    } else if (item.action == "c→r") {
        const auto rows = copy.rows();
        preview = "Y  " + rows.at(rows.size() - 2) + "   X  " + rows.last();
    } else if (copy.hasX()) preview = "X  " + copy.rows().last();
}

void Workspace::panelInput(Event event, Screen &screen, QTextStream &output, QString &messages) {
    auto &p = view.panel;
    const auto key = event.key;
    if (key == Key::Escape || key == Key::Cancel || key == Key::Quit) {
        p = {};
        return;
    }
    if (key != Key::Enter) {
        p.navigate(event, screen.panelHeight(), engine);
        return;
    }
    if (p.matches.isEmpty() || p.invalid) return;
    auto item = p.current();
    if (item.action == "components") {
        QString real, imaginary;
        if (!screen.ask(QObject::tr("Real part"), real) ||
            !screen.ask(QObject::tr("Imaginary part"), imaginary)) return;
        item.action = "paste";
        item.payload = "(" + real + "," + imaginary + ")";
    }
    if (item.action.isEmpty()) return;
    if (!item.confirmation.isEmpty() && !screen.confirm(item.confirmation)) return;
    Panel::apply(engine, item);
    if (!engine.error().isEmpty()) {
        p.preview = engine.error();
        p.invalid = p.current().action != "components";
        return;
    }
    p = {};
    engine.resetProgramDisplay();
    refresh();
    output.seek(0);
    messages.clear();
    commands.sessions.persist();
    output.flush();
    view.message = messages.simplified();
}
}
