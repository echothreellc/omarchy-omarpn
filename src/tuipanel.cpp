#include "tuipanel.h"
#include <algorithm>
#include "decimal.h"
#include "matrixmenu.h"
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

static QString optionText(const QString &name, int value) {
    if (name == "notation")
        return QStringList{QObject::tr("Automatic"), QObject::tr("Fixed"), QObject::tr("Scientific"),
                           QObject::tr("Engineering")}.at(value);
    if (name == "separator")
        return QStringList{QObject::tr("Automatic"), QObject::tr("Comma"), QObject::tr("Point")}.at(value);
    if (name == "group") return value ? "✓" : "–";
    return QString::number(value);
}

void Panel::open(const QString &name, const Backend &engine, const Terminal::Config &config) {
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
    if (id == "F7") {
        title = QObject::tr("Matrix");
        searchable = true;
        choices = {{"matrix", QObject::tr("New matrix"), "grid"},
                   {"vector", QObject::tr("New vector"), "grid"}};
        QList<QStringList> rows;
        bool vector;
        if (engine.readArray(rows, vector)) choices.prepend({"edit", QObject::tr("Edit x"), "grid"});
        for (const auto &key : matrixMenuKeys)
            choices.append({key, commandHelp(key).usage, key});
    }
    if (id == "F8") {
        title = QObject::tr("Statistics");
        bool vector = false;
        engine.readArray(observations, vector, true);
        statistics(engine);
    }
    if (id == "F12") {
        title = QObject::tr("Settings") + "  ·  Tab  " + QObject::tr("Preferences");
        searchable = true;
        const auto d = engine.display();
        status = engine.angleUnit() + "   " + d.value("base").toString() + "   " +
                 d.value("wordSize").toString() + " bit   " + d.value("complexMode").toString();
        choices = {{"F1", QObject::tr("OmaRPN introduction"), "open"}, {"F3", QObject::tr("Base"), "open"},
                   {"F4", QObject::tr("Angle"), "open"}, {"F5", QObject::tr("Units"), "open"},
                   {"F6", QObject::tr("Complex"), "open"}, {"F7", QObject::tr("Matrix"), "open"},
                   {"F8", QObject::tr("Statistics"), "open"},
                   {"F11", QObject::tr("Stack Inspector"), "open"}, {"Alt+M", QObject::tr("Memory"), "open"}};
        Backend startup;
        startup.startSession(config.defaults);
        const auto defaults = QObject::tr("Startup defaults");
        choices.append({"config", defaults, "info", "precision=" + QString::number(config.precision) +
                        " word_size=" + QString::number(config.defaults.wordSize)});
        choices.append({"config", defaults + "  ·  " + QObject::tr("Base") + " / " + QObject::tr("Angle"),
                        "info", "base=" + startup.display().value("base").toString() +
                        " angle=" + startup.angleUnit()});
        const auto options = engine.options();
        auto option = [&](const QString &key, const QString &label) {
            const int value = options.value(key).toInt();
            choices.append({key, label + "  ·  " + optionText(key, value), "option", QString::number(value)});
        };
        option("group", QObject::tr("Group thousands"));
        option("separator", QObject::tr("Decimal separator"));
        option("notation", QObject::tr("Number format"));
        option("significant", QObject::tr("Significant digits"));
        option("places", QObject::tr("Decimal places"));
        choices.append({"OmaRPN", QObject::tr("App information"), "info", "OmaRPN " OMARPN_VERSION "  ·  MIT"});
    }
    filterChoices();
    updatePreview(engine);
}

static QString datasetStatus(const Backend &engine) {
    const auto d = engine.display(true);
    return QString("ΣDAT %1×%2  X=%3 Y=%4  %5")
        .arg(d.value("observations").toInt()).arg(d.value("statColumns").toInt())
        .arg(d.value("xColumn").toInt()).arg(d.value("yColumn").toInt())
        .arg(d.value("fitModel").toString());
}

void Panel::statistics(const Backend &engine) {
    choices.clear();
    status = datasetStatus(engine);
    searchable = !tab;
    title = QObject::tr("Statistics") + "  ·  Tab " + (tab ? "↩" : "ΣDAT");
    if (tab) {
        if (observations.isEmpty()) {
            status = QObject::tr("No observations");
            return;
        }
        title += QString("   ← %1 →").arg(column + 1);
        QList<int> widths(observations.first().size(), 0);
        for (const auto &row : observations)
            for (int c = column; c < row.size(); ++c)
                widths[c] = qMax(widths[c], int(row[c].size()));
        for (const auto &row : observations) {
            QStringList cells;
            for (int c = column; c < row.size(); ++c)
                cells.append(row[c].leftJustified(widths[c]));
            choices.append(Choice{QString::number(choices.size() + 1), cells.join("   "), {}});
        }
        return;
    }
    const QMap<QString, QString> labels{
        {"mean", QObject::tr("Mean")}, {"median", QObject::tr("Median")},
        {"minsig", QObject::tr("Minimum")}, {"maxsig", QObject::tr("Maximum")},
        {"stosig", QObject::tr("Replace the dataset with the matrix in x.")},
        {"sig+", QObject::tr("Add x")}, {"sig-", QObject::tr("Remove the latest observation and push it onto the stack.")},
        {"lr", QObject::tr("Regression") + "  ·  Y = b   X = m"},
        {"xcol", "← X →  " + QObject::tr("Independent column")},
        {"ycol", "← Y →  " + QObject::tr("Dependent column")}
    };
    for (const auto &key : QString("mean median tot minsig maxsig sdev psdev var pvar nsig "
            "corr cov lr predx predy xcol ycol colsig linfit logfit expfit pwrfit bestfit "
            "sig+ sig- rclsig stosig clsig utpn utpt utpc utpf").split(' ')) {
        auto label = labels.value(key);
        if (label.isEmpty()) label = key.startsWith("utp") ? commandHelp(key).usage : topicSummary(engine, key);
        if (key == "xcol" || key == "ycol") {
            const auto n = engine.display(true).value(key == "xcol" ? "xColumn" : "yColumn").toString();
            choices.append({key, label, key, n});
        } else {
            const auto confirm = key == "clsig" ? QObject::tr("Delete %1?").arg("ΣDAT") :
                                 key == "stosig" ? QObject::tr("Replace %1?").arg("ΣDAT") : QString();
            choices.append({key, label, key, {}, confirm});
        }
    }
    // Preserve the mean preview when opening Statistics.
    choices.insert(1, Choice{"edit", QObject::tr("Edit data"), "grid"});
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
                            tab ? QObject::tr("Replace %1?").arg(name) : QString()});
        }
    }
    for (auto it = vars.cbegin(); it != vars.cend(); ++it) {
        const auto name = it.key();
        choices.append({name, QObject::tr("Variables") + "  ·  " + it.value().toString(),
                        action.toLower(), name, tab == 1 ? QObject::tr("Replace %1?").arg(name) :
                        tab == 2 ? QObject::tr("Delete %1?").arg(name) : QString()});
    }
}

void Panel::filterChoices() {
    selected = 0;
    matches.clear();
    QList<Choice> exact, prefixes, parts;
    for (const auto &item : choices) {
        if (filter.isEmpty() || item.key == filter) matches.append(item);
        else if (!item.key.compare(filter, Qt::CaseInsensitive)) exact.append(item);
        else if (item.key.startsWith(filter, Qt::CaseInsensitive))
            prefixes.append(item);
        else if ((item.key + " " + item.label).contains(filter, Qt::CaseInsensitive))
            parts.append(item);
    }
    matches += exact;
    matches += prefixes;
    matches += parts;
    if (id == "Alt+M" && tab == 1 && !filter.isEmpty() &&
        (matches.isEmpty() || matches.first().key != filter))
        matches.append({filter, "X → " + filter, "sto", filter});
}

void Panel::navigate(const Event &event, int height, const Backend &engine) {
    const auto key = event.key;
    const int last = qMax(0, int(matches.size()) - 1);
    if (id == "F12" && (key == Key::Left || key == Key::Right) && !matches.isEmpty() &&
        current().action == "option") {
        const auto name = current().key;
        const int limit = name == "significant" ? 20 : name == "places" ? 15 :
                          name == "notation" ? 3 : name == "separator" ? 2 : 1;
        const int value = current().payload.toInt() + (key == Key::Right ? 1 : -1);
        matches[selected].payload = QString::number(qBound(name == "significant" ? 1 : 0, value, limit));
    } else if (key == Key::Tab && id == "F8") {
        tab = !tab;
        filter.clear();
        statistics(engine);
        filterChoices();
    } else if (id == "F8" && (key == Key::Left || key == Key::Right) && !matches.isEmpty()) {
        const int delta = key == Key::Left ? -1 : 1;
        const int count = observations.isEmpty() ? Backend::arrayLimit : observations.first().size();
        if (tab) {
            column = qBound(0, column + delta, count - 1);
            statistics(engine);
            matches = choices;
        } else if (current().action == "xcol" || current().action == "ycol") {
            matches[selected].payload = QString::number(qBound(1, current().payload.toInt() + delta, count));
        }
    } else if ((key == Key::Tab || key == Key::BackTab) && id == "Alt+M") {
        tab = (tab + (key == Key::Tab ? 1 : 2)) % 3;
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
            const auto prior = matches.isEmpty() ? QString() : current().key;
            filterChoices();
            if (id == "Alt+P" && key == Key::Backspace)
                for (int i = 0; i < matches.size(); ++i)
                    if (matches[i].key == prior) selected = i;
        } else if (key == Key::Text) {
            for (int i = 0; i < matches.size(); ++i)
                if (!matches[i].key.compare(ch, Qt::CaseInsensitive)) selected = i;
        }
    } else return;
    updatePreview(engine);
}

void Panel::apply(Backend &target, const Choice &item) {
    if (item.action == "option") target.configure(item.key, item.payload.toInt());
    else target.press(item.action, item.payload);
}

void Panel::updatePreview(const Backend &engine) {
    invalid = false;
    preview.clear();
    if (matches.isEmpty()) return;
    const auto &item = current();
    if (item.action == "session" || item.action == "manage") return;
    if (id == "debug") {
        preview = item.payload.isEmpty() ? item.label : item.payload;
        return;
    }
    if (item.action == "result") {
        preview = engine.inspectResult(item.key.toULongLong()).value("literal").toString();
        return;
    }
    if (item.action == "grid" || item.action == "edit") { preview = item.label; return; }
    if (item.action == "source" || item.action == "preference") { preview = item.payload; return; }
    if (item.action == "open" || item.action == "info") {
        preview = item.action == "info" ? item.payload : item.label;
        return;
    }
    if (id == "F8" && tab) {
        preview = QString("[%1,%2]  ").arg(selected + 1).arg(column + 1) + observations[selected][column];
        return;
    }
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
    else if (item.action == "option") {
        preview = QObject::tr("This launch") + "  ← " + optionText(item.key, item.payload.toInt()) + " →";
        if (copy.hasX()) preview += "   X  " + copy.rows().last();
    } else if (id == "Alt+M") {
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
    } else if (id == "F8" && (Backend::fitModels.contains(item.action) ||
               QStringList{"xcol", "ycol", "colsig", "sig+", "stosig", "clsig", "bestfit"}.contains(item.action))) {
        preview = datasetStatus(copy);
    } else if (item.action == "c→r" || item.action == "lr") {
        const auto rows = copy.rows();
        preview = "Y  " + rows.at(rows.size() - 2) + "   X  " + rows.last();
    } else if (copy.hasX()) preview = "X  " + copy.rows().last();
}

void Workspace::sessionPreview(bool refreshList) {
    auto &p = view.panel;
    if (refreshList && p.invalid && p.matches.isEmpty()) {
        browserRefresh.restart();
        return;
    }
    if (refreshList) {
        const auto selected = p.matches.isEmpty() ? QString() : p.current().key;
        p.choices.clear();
        auto names = CliSessions::names();
        names.prepend(QString());
        if (!config.session.isEmpty() && !names.contains(config.session)) names.append(config.session);
        for (const auto &name : names) {
            const auto info = commands.sessions.preview(name, false);
            const auto label = name.isEmpty() ? QObject::tr("(unnamed)") : name;
            p.choices.append({label, info.flags, "session", name});
        }
        p.filterChoices();
        if (!selected.isEmpty()) {
            const auto found = std::find_if(p.matches.cbegin(), p.matches.cend(),
                [&](const auto &item) { return item.key == selected; });
            if (found == p.matches.cend()) {
                p.matches.clear();
                p.preview = QObject::tr("Session unavailable") + "  " + selected;
                p.invalid = true;
                browserRefresh.restart();
                return;
            }
            p.selected = found - p.matches.cbegin();
        }
    }
    browserRefresh.restart();
    if (p.matches.isEmpty()) return;
    const auto info = commands.sessions.preview(p.current().payload);
    p.identity = info.identity;
    p.invalid = !info.error.isEmpty();
    p.preview = p.invalid ? info.error : info.details;
}

void Workspace::openPanel(const QString &name) {
    auto &p = view.panel;
    if (name == "Alt+P") {
        p = {};
        p.id = name;
        p.searchable = true;
        p.title = QObject::tr("Programs") + "  ·  " + QObject::tr("Functions");
        p.status = "Tab  " + QObject::tr("Actions") + "    " + view.session;
        for (const auto &def : engine.definitions()) {
            const auto signature = def.kind == Backend::Definition::Program ? QString("RPN") :
                def.declared + "(" + def.parameters.join(", ") + ")";
            p.choices.append({def.name, signature, "source", def.source});
        }
        p.filterChoices();
        p.updatePreview(engine);
        return;
    }
    if (name == "Alt+S") {
        if (fresh) {
            view.message = QObject::tr("Session management unavailable with --fresh");
            return;
        }
        p = {};
        p.id = name;
        p.title = QObject::tr("Sessions");
        p.status = view.session + "   Tab  " + QObject::tr("Actions");
        p.searchable = true;
        sessionPreview(true);
        return;
    }
    if (name != "Alt+H" && name != "Alt+R") {
        p.open(name, engine, config);
        return;
    }
    p = {};
    p.id = name;
    p.searchable = true;
    const auto &history = commands.sessions.history();
    p.title = QObject::tr("History") + QString(" [%1]").arg(history.lines.size());
    if (name == "Alt+R") {
        const auto rows = engine.results(true);
        p.title = QObject::tr("Results") + QString(" [%1]  ·  Tab  ").arg(rows.size()) + QObject::tr("History");
        p.status = QObject::tr("Space  Inspect") + "   → " + QObject::tr("Enter  Review") +
                   "   Ctrl+Y " + QObject::tr("Copy") + "   Alt+Y " + QObject::tr("Expression");
        for (auto it = rows.crbegin(); it != rows.crend(); ++it) {
            const auto number = QString::number(it->number);
            p.choices.append({number, it->expression + "  →  " + it->value, "result", number});
        }
        p.filterChoices();
        p.updatePreview(engine);
        return;
    }
    p.title += "  ·  Tab  " + QObject::tr("Results");
    p.status = QObject::tr("Enter  Review");
    for (int i = history.lines.size() - 1; i >= 0; --i) {
        const auto text = QString::fromUtf8(history.lines.at(i));
        p.choices.append({QString::number(history.first + i), history.label(i), "edit", text});
    }
    p.filterChoices();
    p.updatePreview(engine);
}

void Workspace::sessionInput(Event event, Screen &screen, QTextStream &output, QString &messages) {
    auto &p = view.panel;
    const bool actions = p.id == "sessionActions";
    const auto &active = commands.sessions.name();
    if (event.key == Key::Tab) {
        if (actions) { openPanel("Alt+S"); return; }
        const auto target = p.matches.isEmpty() ? active : p.current().payload;
        const auto identity = p.matches.isEmpty() ? commands.sessions.preview(active, false).identity : p.identity;
        p = {};
        p.id = "sessionActions";
        p.identity = identity;
        p.title = QObject::tr("Actions") + "  ·  " + (target.isEmpty() ? QObject::tr("(unnamed)") : target);
        p.status = QObject::tr("Active") + "  " + view.session;
        auto add = [&](const QString &key, const QString &label) {
            p.choices.append({key, label, "manage", target});
        };
        if (target != active) add("use", "/session use " + target);
        if (config.enabled) add("default", QObject::tr("Set as default"));
        add("new", "/session new NAME");
        add("-", "/session -");
        add("copy", "/session copy NAME  ·  " + view.session);
        add("--full", "/session copy NAME --full  ·  " + view.session);
        if (!active.isEmpty()) add("rename", "/session rename NAME  ·  " + view.session);
        if (!target.isEmpty() && target != active) add("delete", "/session delete " + target);
        p.searchable = true;
        p.filterChoices();
        return;
    }
    if (event.key != Key::Enter) {
        p.navigate(event, screen.panelHeight(), engine);
        if (!actions) sessionPreview(false);
        return;
    }
    if (p.matches.isEmpty()) return;
    const QString target = p.current().payload;
    const QString op = actions ? p.current().key : "use";
    if (op == "use" && target == active) { p = {}; return; }
    const bool switching = op == "use" || op == "new" || op == "-";
    if (switching && !draft.text.empty() && !screen.confirm(QObject::tr("Discard draft?"))) return;
    if (op == "use" || op == "delete" || op == "default") {
        const auto now = commands.sessions.preview(target);
        if (now.identity.isEmpty() || now.identity != p.identity || !now.error.isEmpty()) {
            p.preview = now.error.isEmpty() ? QObject::tr("Session unavailable") : now.error;
            p.invalid = true;
            return;
        }
    }
    QString command = "/session " + op;
    if (op == "default") command = target.isEmpty() ? "/config unset default_session" :
                                                     "/config set default_session " + target;
    else if (op == "use" || op == "delete") command += " " + target;
    else if (op != "-") {
        QString name;
        if (!screen.ask(QObject::tr("Session name"), name)) return;
        if (!CliSessions::validName(name)) {
            p.preview = QObject::tr("Invalid session name");
            p.invalid = true;
            return;
        }
        command = op == "--full" ? "/session copy " + name + " --full" : command + " " + name;
    }
    messages.clear();
    output.seek(0);
    const auto reply = commands.submit(command);
    if (!reply.evaluation.ok()) present(reply, output);
    output.flush();
    if (switching && reply.action == Terminal::Action::Display) {
        draft.set({});
        saved = {};
        historyIndex = -1;
        view.review = false;
    }
    p = {};
    refresh();
    view.message = messages.simplified();
    if (op == "default") {
        openPanel("Alt+S");
        view.panel.status = view.message;
    }
}

void Workspace::panelInput(Event event, Screen &screen, QTextStream &output, QString &messages) {
    auto &p = view.panel;
    if (event.key == Key::BackTab && p.id != "Alt+M") event.key = Key::Tab;
    const auto key = event.key;
    if (key == Key::Escape || key == Key::Cancel || key == Key::Quit) {
        p = {};
        return;
    }
    if (p.id == "Alt+P" && (key == Key::Tab || p.tab)) {
        programActions(event, screen);
        return;
    }
    if (p.id == "Alt+S" || p.id == "sessionActions") {
        sessionInput(event, screen, output, messages);
        return;
    }
    if ((p.id == "Alt+H" || p.id == "Alt+R") && key == Key::Tab) {
        openPanel(p.id == "Alt+H" ? "Alt+R" : "Alt+H");
        return;
    }
    if (p.id == "Alt+R" && !p.matches.isEmpty() &&
        (key == Key::Right || key == Key::Yank || key == Key::CopyExpression ||
         (key == Key::Text && event.character == ' '))) {
        const auto number = p.current().key.toULongLong();
        const auto rows = engine.results(true);
        const auto row = std::find_if(rows.cbegin(), rows.cend(),
                                      [number](const auto &item) { return item.number == number; });
        if (row == rows.cend()) return;
        const auto &expression = row->expression;
        if (key == Key::Right) {
            draft.replace(0, draft.text.size(), expression.toStdWString());
            draft.recalled = row->mode;
            historyIndex = -1;
            view.review = true;
            p = {};
            return;
        }
        const auto fields = engine.inspectResult(number);
        if (fields.isEmpty()) return;
        const auto text = key == Key::CopyExpression ? expression : fields.value("literal").toString();
        if (key != Key::Text && screen.copyText(text)) return;
        auto &inspection = view.inspector.emplace();
        inspection.result = fields;
        inspection.expression = expression;
        inspection.expanded = true;
        if (key != Key::Text) {
            screen.nativeSelection();
            inspection.plain = text;
        } else if (fields.contains("cells")) inspection.array = fields;
        return;
    }
    if (p.id == "F12" && key == Key::Tab) {
        if (p.tab) p.open("F12", engine, config);
        else {
            p.tab = 1;
            p.title = QObject::tr("Preferences") + "  ·  Tab  " + QObject::tr("Settings");
            p.status = config.enabled ? "Enter  /config set    Del  /config unset" : "--no-config";
            p.choices.clear();
            p.filter.clear();
            for (auto it = Terminal::Config::registry().cbegin(); it != Terminal::Config::registry().cend(); ++it) {
                const auto name = it.key();
                const auto saved = config.value(name);
                auto label = (config.saved.contains(name) ? "*  " : "   ") + saved;
                const auto range = it->range + "   " + QObject::tr("Built-in") + " " + it->initial +
                                   "   " + commands.settingDetails(name);
                p.choices.append({name, label, config.enabled ? "preference" : "info", range});
            }
            p.filterChoices();
            p.updatePreview(engine);
        }
        return;
    }
    if ((key == Key::Enter || key == Key::Delete) && !p.matches.isEmpty() &&
        p.current().action == "preference") {
        const auto name = p.current().key;
        QString value;
        if (key == Key::Delete) {
            if (!screen.confirm(QObject::tr("Restore %1?").arg(name))) return;
        } else {
            if (!screen.ask(name + "  " + p.preview, value) || value.isEmpty()) return;
            if (!Terminal::Config().assign(name, value)) {
                p.preview = QObject::tr("Invalid setting");
                return;
            }
        }
        messages.clear();
        output.seek(0);
        const bool ok = commands.configure(key == Key::Delete ? "unset " + name : "set " + name + " " + value);
        output.flush();
        if (!ok) { p.preview = messages.simplified(); return; }
        refresh();
        p = {};
        view.message = messages.simplified();
        return;
    }
    if (key != Key::Enter) {
        p.navigate(event, screen.panelHeight(), engine);
        return;
    }
    if (p.matches.isEmpty() || p.invalid) return;
    auto item = p.current();
    if (item.action == "grid") {
        auto &grid = view.grid.emplace();
        grid.title = item.label;
        grid.vector = item.key == "vector";
        if (item.key == "edit") {
            const bool data = p.id == "F8";
            if (!engine.readArray(grid.values, grid.vector, data)) {
                view.grid.reset();
                p.preview = QObject::tr("Invalid array dimensions");
                return;
            }
            if (grid.values.isEmpty()) grid.values.append(QStringList{"0"});
            if (data) grid.title += "  ·  ΣDAT";
            grid.destination = data ? "replaceStatistics" : "replaceArray";
        }
        p = {};
        return;
    }
    if (item.action == "source") {
        view.source.emplace().load(item.key, item.payload);
        view.source->session = commands.sessions.name();
        return;
    }
    if (item.action == "edit") {
        const int index = int(item.key.toULongLong() - commands.sessions.history().first);
        draft.replace(0, draft.text.size(), item.payload.toStdWString());
        draft.recalled = commands.historyMode(index, commands.mode);
        historyIndex = -1;
        view.review = true;
        p = {};
        return;
    }
    if (item.action == "info") return;
    if (item.action == "open") {
        p = {};
        if (item.key == "F1") view.menu.open(Page::Shortcuts, false);
        else if (item.key == "F11") view.inspector.emplace();
        else p.open(item.key, engine, config);
        return;
    }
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
    if (item.action != "option" && !engine.error().isEmpty()) {
        p.preview = engine.error();
        p.invalid = p.current().action != "components";
        return;
    }
    p = {};
    finishEdit(output, messages);
}
}
