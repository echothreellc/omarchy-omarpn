#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

struct CommandHelp {
    QString usage;
    QString example;
    QString note = {};
};

inline CommandHelp commandHelp(const QString &topic) {
    static const QHash<QString, CommandHelp> topics{
        {"start", {"first last start … next     first last start … increment step", "<< 1 1 3 start 2 * next >> tripleDouble sto tripleDouble → 8",
                   QObject::tr("Run at least once without a named counter. Use next to add 1 or step to take an increment from the stack.")}},
        {"for", {"first last for i … next", "<< 0 1 5 for i i + next >> total sto total → 15",
                 QObject::tr("Run once, then increment the local counter by 1 and repeat while it is at most the finish value.")}},
        {"step", {"first last for i … increment step     first last start … increment step", "<< 0 5 1 for i i + -2 step >> odds sto odds → 9",
                  QObject::tr("step takes a nonzero increment from the stack each time. A negative increment counts down.")}},
        {"do", {"do … until … end", "<< do 1 + until enter 3 >= end >> up sto 0 up → 3",
                QObject::tr("Run the body at least once. end removes the test value and repeats the loop if it is zero.")}},
        {"while", {"while … repeat … end", "<< while enter 0 > repeat 1 - end >> down sto 3 down → 0",
                   QObject::tr("repeat removes the test value. Run the body and test again while the value is nonzero.")}},
        {"case", {"case test then … end [test then … end …] [default] end",
                  "<< case enter 0 < then neg end end >> positive sto -3 positive → 3",
                  QObject::tr("Run the first branch with a nonzero test. If none matches, run the optional default.")}},
        {"iferr", {"iferr … then … [else …] end", "<< iferr inv then drop 0 end >> safeInv sto 0 safeInv → 0",
                   QObject::tr("Run then on error or the optional else on success. The failed command leaves its arguments on the stack.")}},
        {"if", {"if … then … [else …] end", "<< if 1 then 7 else 9 end >> choose sto choose → 7",
                QObject::tr("then removes x. A nonzero value runs the first branch, zero runs the optional else branch.")}},
        {"same", {"y x same → 0 | 1", "1/2 0.5 same → 0",
                  QObject::tr("Return 1 if both objects have the same type and stored contents, otherwise 0.")}},
        {"==", {"y x == → 0 | 1", "1/2 0.5 == → 1"}},
        {"≠", {"y x ≠  (y x !=)", "3 4 ≠ → 1"}},
        {"≤", {"y x ≤  (y x <=)", "3 3 ≤ → 1"}},
        {"≥", {"y x ≥  (y x >=)", "3 4 ≥ → 0"}},
        {"<", {"y x < → 0 | 1", "3 4 < → 1"}},
        {">", {"y x > → 0 | 1", "3 4 > → 0"}},
        {"+", {"y x + → y + x", "7 3 + → 10     \"X\" 2 + → \"X2\"",
               QObject::tr("Lists concatenate in y, x order. Otherwise a string joins the displayed operands.")}},
        {"get", {"list index get → item     'name' index GET → item", "{ 7 4 9 } 2 get → 4",
                 QObject::tr("Read one element. Positions start at 1.")}},
        {"put", {"list index item put → list     'name' index item PUT", "{ 7 4 9 } 2 8 put → { 7 8 9 }",
                 QObject::tr("Replace one element. A quoted list name updates the variable and returns nothing.")}},
        {"size", {"list size → n     \"text\" SIZE → n", "{ 7 { 8 9 } } size → 2",
                  QObject::tr("Count top-level elements or Unicode characters.")}},
        {"pos", {"list item pos → n     \"text\" \"part\" POS → n", "{ 7 4 7 } 4 pos → 2",
                 QObject::tr("Return the first position, starting at 1, or 0 if absent.")}},
        {"→LIST", {"x₁ … xₙ n →LIST → { x₁ … xₙ }     ->list", "7 4 9 3 ->list → { 7 4 9 }",
                   QObject::tr("Pack n objects in stack order. OmaRPN accepts ASCII arrows.")}},
        {"LIST→", {"{ x₁ … xₙ } LIST→ → x₁ … xₙ n     list->", "{ 7 4 9 } list-> → 7 4 9 3",
                   QObject::tr("Expand one level and put the count on top. OmaRPN accepts ASCII arrows.")}},
        {"key", {"key → 0 | rc 1     KEY", "key → 0",
                 QObject::tr("Poll the terminal. Return 0 if idle, or a row-column code followed by 1.")}},
        {"wait", {"seconds wait     0 wait → rc.p     -1 wait → rc.p     WAIT", "42 0.1 wait → 42",
                  QObject::tr("Pause for seconds. With 0 or -1, wait for a key and return its HP code including the plane. The CLI has no menu.")}},
        {"input", {"\"prompt\" \"initial\" input → \"reply\"     INPUT", "\"Move?\" \"5\" input",
                   QObject::tr("Edit the initial text and press Enter to return a string. Ctrl+G cancels. Only the two-string form is supported.")}},
        {"msgbox", {"\"message\" msgbox     MSGBOX", "\"X wins\" msgbox",
                    QObject::tr("Show up to 75 characters in the terminal and wait for Enter.")}},
        {"disp", {"y x disp     y x DISP", "\"Hello\" 1 disp → Hello",
                  QObject::tr("Display y on line x (1–7). OmaRPN shows direct output automatically. Use freeze in programs.")}},
        {"cllcd", {"cllcd     CLLCD", "42 cllcd stack → X 1  42",
                   QObject::tr("Clear the seven display lines and keep the stack.")}},
        {"freeze", {"mask freeze     mask FREEZE", "<< \"Ready\" 1 disp 7 freeze >> show sto show → Ready",
                    QObject::tr("Keep display areas until the next CLI submission. Add 1 for status, 2 for stack and 4 for menu (unused).")}},
        {"→STR", {"x →STR → \"text\"     x ->str", "42 →STR → \"42\"",
                   QObject::tr("Convert using the display format. Strings stay unchanged. ->str is an OmaRPN alias.")}},
        {"STR→", {"\"text\" STR→     \"text\" str->", "\"7 3 -\" STR→ → 4",
                   QObject::tr("Execute trusted RPN text with program limits. str-> is an OmaRPN alias.")}},
        {"-", {"y x - → y − x", "7 3 - → 4"}},
        {"*", {"y x * → y × x", "7 3 * → 21"}},
        {"/", {"y x / → y ÷ x", "12 3 / → 4"}},
        {"^", {"y x ^ → yˣ", "2 3 ^ → 8"}},
        {"%", {"y x % → y (y × x / 100)", "80 25 % → 80 20", QObject::tr("Calculate x percent of y and keep y.")}},
        {"mod", {"y x mod → y mod x", "17 5 mod → 2", QObject::tr("Find the remainder of y divided by x.")}},
        {"root", {"y x root → y^(1/x)", "27 3 root → 3", QObject::tr("Take the xth root of y.")}},
        {"sqrt", {"x sqrt → √x", "49 sqrt → 7", QObject::tr("Take the square root of x (x ≥ 0).")}},
        {"square", {"x square → x²", "7 square → 49"}},
        {"inv", {"x inv → 1/x", "4 inv → 0.25"}},
        {"neg", {"x neg → −x", "3 neg → -3"}},
        {"sign", {"x sign → −1, 0, 1", "-3 sign → -1"}},
        {"fact", {"x fact → x!", "5 fact → 120", QObject::tr("Calculate the factorial of x.")}},
        {"convert", {"y_unit 1_target convert → y_target", "1_hr 1_s convert → 3600_s", QObject::tr("Convert y to the unit of x.")}},
        {"ubase", {"x_unit ubase → SI", "1_N ubase → 1_kg*m/s^2"}},
        {"toq", {"x toq → p/q", "0.125 toq → 1/8"}},
        {"toqpi", {"x toqpi → (p/q)π", "pi 2 / toqpi → π/2"}},
        {"define", {"'name(x)=expression' define", "'cube(x)=x^3' define 3 cube → 27",
                    QObject::tr("Store a quoted equation as a function. Push its arguments from left to right.")}},
        {"eval", {"'expression' eval     p/q eval → x     name rcl eval", "'2+3*4' eval → 14     1/8 eval → 0.125     << 3 ^ >> cube sto 3 cube rcl eval → 27",
                  QObject::tr("Evaluate an expression, run a program or convert a fraction to decimal.")}},
        {"pi", {"pi → π", "pi → 3.141592654"}},
        {"euler", {"euler → e", "euler ln → 1"}},
        {"tau", {"tau → 2π", "tau pi / → 2"}},
        {"phi", {"phi → (1 + √5)/2", "phi → 1.618033989"}},
        {"random", {"random → x", "random → 0 ≤ x < 1", QObject::tr("Push a random number from 0 up to but excluding 1.")}},
        {"ln", {"x ln → ln(x)", "euler ln → 1"}},
        {"log", {"x log → log₁₀(x)", "100 log → 2"}},
        {"logx", {"y x logx → logₓ(y)", "8 2 logx → 3", QObject::tr("Find the logarithm of y to base x.")}},
        {"exp", {"x exp → eˣ", "0 exp → 1"}},
        {"ten", {"x ten → 10ˣ", "3 ten → 1000"}},
        {"deg", {"deg → DEG", "deg 30 sin → 0.5", QObject::tr("Choose degrees, radians or gradians.")}},
        {"rad", {"rad → RAD", "rad pi 2 / sin → 1", QObject::tr("Choose degrees, radians or gradians.")}},
        {"grad", {"grad → GRAD", "grad 100 sin → 1", QObject::tr("Choose degrees, radians or gradians.")}},
        {"sin", {"x sin → sin(x)", "deg 30 sin → 0.5"}},
        {"cos", {"x cos → cos(x)", "deg 60 cos → 0.5"}},
        {"tan", {"x tan → tan(x)", "deg 45 tan → 1"}},
        {"asin", {"x asin → arcsin(x)", "deg 0.5 asin → 30"}},
        {"acos", {"x acos → arccos(x)", "deg 0.5 acos → 60"}},
        {"atan", {"x atan → arctan(x)", "deg 1 atan → 45"}},
        {"sinh", {"x sinh → sinh(x)", "0 sinh → 0"}},
        {"cosh", {"x cosh → cosh(x)", "0 cosh → 1"}},
        {"tanh", {"x tanh → tanh(x)", "0 tanh → 0"}},
        {"asinh", {"x asinh → sinh⁻¹(x)", "2 sinh asinh → 2"}},
        {"acosh", {"x acosh → cosh⁻¹(x)", "1 acosh → 0"}},
        {"atanh", {"x atanh → tanh⁻¹(x)", "0 atanh → 0"}},
        {"enter", {"x enter → x x", "5 enter → 5 5"}},
        {"swap", {"y x swap → x y", "2 7 swap → 7 2", QObject::tr("Swap the top two numbers. x is on top, y is below it.")}},
        {"over", {"y x over → y x y", "2 7 over → 2 7 2", QObject::tr("Copy y to the top.")}},
        {"drop", {"y x drop → y", "2 7 drop → 2", QObject::tr("Discard the entry or remove x.")}},
        {"pick", {"… n pick → … xₙ", "10 20 30 3 pick → 10 20 30 10", QObject::tr("Copy level n to the top. Level 1 is x.")}},
        {"roll", {"… xₙ … x₁ n roll → … x₁ xₙ", "10 20 30 3 roll → 20 30 10", QObject::tr("Enter a depth to move that level to the top.")}},
        {"lastarg", {"lastarg → x | y x", "10 4 / lastarg → 2.5 10 4", QObject::tr("Recall the operands of the last calculation in their original order.")}},
        {"lastx", {"lastx → x", "10 4 / lastx → 2.5 4", QObject::tr("Recall x from before the last calculation.")}},
        {"clear", {"… clear → ∅", "2 7 clear → ∅", QObject::tr("Clear stack")}},
        {"undo", {"undo", "5 square undo → 5", QObject::tr("Undo / redo")}},
        {"redo", {"redo", "5 square undo redo → 25", QObject::tr("Undo / redo")}},
        {"sto", {"x 'name' sto → ∅", "5 radius sto radius rcl → 5", QObject::tr("Store x in a named variable and remove x from the stack.")}},
        {"rcl", {"'name' rcl → x", "5 radius sto radius rcl → 5", QObject::tr("Push the value of a named variable.")}},
        {"purg", {"'name' purg", "5 radius sto radius purg", QObject::tr("Delete a named variable.")}},
        {"bin", {"bin → BIN", "bin 10 r2b → #1010b"}},
        {"oct", {"oct → OCT", "oct 10 r2b → #12o"}},
        {"dec", {"dec → DEC", "dec #Ah → #10d"}},
        {"hex", {"hex → HEX", "hex 10 r2b → #Ah"}},
        {"stws", {"x stws (1–64)", "8 stws rcws → 8", QObject::tr("Store a word size of 1–64 bits or recall it.")}},
        {"rcws", {"rcws → x", "8 stws rcws → 8", QObject::tr("Word size (bits)")}},
        {"r2b", {"x r2b → #x", "hex 255 r2b → #FFh", QObject::tr("Round x to an unsigned word at the current width.")}},
        {"b2r", {"#x b2r → x", "#FFh b2r → 255", QObject::tr("Convert the visible bits to an ordinary decimal number.")}},
        {"and", {"y x and → y ∧ x", "#6 #3 and → #2d"}},
        {"or", {"y x or → y ∨ x", "#6 #3 or → #7d"}},
        {"xor", {"y x xor → y ⊕ x", "#6 #3 xor → #5d"}},
        {"not", {"x not → ¬x", "8 stws #2 not → #253d"}},
        {"nand", {"y x nand → ¬(y ∧ x)", "8 stws #6 #3 nand → #253d"}},
        {"nor", {"y x nor → ¬(y ∨ x)", "8 stws #6 #3 nor → #248d"}},
        {"shl", {"y x shl → y << x", "8 1 shl → #16d", QObject::tr("Shift y left or right by x bits, filling with zeros.")}},
        {"shr", {"y x shr → y >> x", "8 1 shr → #4d", QObject::tr("Shift y left or right by x bits, filling with zeros.")}},
        {"asr", {"y x asr", "8 stws 128 1 asr → #192d", QObject::tr("Shift right, copying the highest bit into the gaps.")}},
        {"rol", {"y x rol", "8 stws 129 1 rol → #3d", QObject::tr("Rotate y left by x bits.")}},
        {"ror", {"y x ror", "8 stws 1 1 ror → #128d", QObject::tr("Rotate y right by x bits.")}},
        {"maskl", {"x maskl", "8 stws 3 maskl → #224d", QObject::tr("Set x bits at the left or right end of an empty word.")}},
        {"maskr", {"x maskr", "8 stws 3 maskr → #7d", QObject::tr("Set x bits at the left or right end of an empty word.")}},
        {"bset", {"y x bset", "8 0 bset → #9d", QObject::tr("Set bit x of y. The rightmost bit is 0.")}},
        {"bclr", {"y x bclr", "8 3 bclr → #0d", QObject::tr("Clear bit x of y.")}},
        {"btst", {"y x btst", "8 3 btst → #1d", QObject::tr("Check whether bit x of y is set.")}},
        {"popcount", {"x popcount", "7 popcount → #3d", QObject::tr("Count the set bits in x. In binary, 1011 has three ones.")}},
        {"tsec", {"tsec → Unix (s)", "tsec", QObject::tr("Push Unix time in seconds or milliseconds.")}},
        {"tmsc", {"tmsc → Unix (ms)", "tmsc", QObject::tr("Push Unix time in seconds or milliseconds.")}},
        {"sig+", {"x sig+ → ∅", "10 sig+ nsig → 1", QObject::tr("Add x")}},
        {"sig-", {"sig- → x", "10 sig+ sig- → 10", QObject::tr("Remove the latest observation and push it onto the stack.")}},
        {"nsig", {"nsig → n", "10 sig+ 20 sig+ nsig → 2", QObject::tr("Observations")}},
        {"clsig", {"clsig", "10 sig+ clsig nsig → 0", QObject::tr("Clear observations")}},
        {"mean", {"mean → Σx/n", "10 sig+ 20 sig+ mean → 15"}},
        {"tot", {"tot → Σx", "10 sig+ 20 sig+ tot → 30"}},
        {"minsig", {"minsig → min(x)", "10 sig+ 20 sig+ minsig → 10"}},
        {"maxsig", {"maxsig → max(x)", "10 sig+ 20 sig+ maxsig → 20"}},
        {"sdev", {"sdev → s (n ≥ 2)", "10 sig+ 20 sig+ 30 sig+ sdev → 10", QObject::tr("Sample std. dev.")}},
        {"psdev", {"psdev → σ", "10 sig+ 20 sig+ psdev → 5", QObject::tr("Population std. dev.")}},
        {"var", {"var → s² (n ≥ 2)", "10 sig+ 20 sig+ var → 50", QObject::tr("Sample variance")}},
        {"pvar", {"pvar → σ²", "10 sig+ 20 sig+ pvar → 25", QObject::tr("Population variance")}},
        {"stack", {"stack", "10 20 stack", QObject::tr("Show all stack levels with x at level 1.")}},
        {"regs", {"regs", "42 stoA regs", QObject::tr("Show registers A–F.")}},
        {"status", {"status", "deg status", QObject::tr("Show modes, precision, stack depth and observation count.")}},
        {"vars", {"vars", "5 radius sto vars → radius = 5", QObject::tr("Show named variables.")}},
        {"help", {"help [command]", "help sqrt"}},
        {"results", {"results [N | text]", "results sqrt", QObject::tr("List recent results or search expressions.")}},
        {"result", {"N result → x", "2 result", QObject::tr("Push saved result N without repeating the calculation.")}},
        {":full", {":full [N | stack | regs | vars | results]", ":full 2", QObject::tr("Show stored precision once. Without an argument, show x.")}},
        {":run", {":run PATH", ":run triangle.rpn", QObject::tr("Run an RPN file on the current stack. A failure restores the previous state.")}},
        {"history", {"history [N]", "history 10", QObject::tr("Show the last N commands. Use !! to repeat the last command or !42 to run entry 42.")}},
        {"quit", {"quit", {}, QObject::tr("Exit the interactive calculator.")}},
    };
    if (topic == "GET" || topic == "PUT" || topic == "SIZE" || topic == "POS") return topics.value(topic.toLower());
    if (topic == "->list") return topics.value("→LIST");
    if (topic == "list->") return topics.value("LIST→");
    if (topic == "INPUT" || topic == "MSGBOX" || topic == "KEY" || topic == "WAIT") return topics.value(topic.toLower());
    if (topic == "DISP" || topic == "CLLCD" || topic == "FREEZE") return topics.value(topic.toLower());
    if (topic == "->str") return topics.value("→STR");
    if (topic == "str->") return topics.value("STR→");
    if (topic == "next") return topics.value("for");
    if (topic == "until") return topics.value("do");
    if (topic == "repeat") return topics.value("while");
    if (topic == "then" || topic == "else" || topic == "end") return topics.value("if");
    if (topic == "!=") return topics.value("≠");
    if (topic == "<=") return topics.value("≤");
    if (topic == ">=") return topics.value("≥");
    if (topic == "!" || topic == "!!") return topics.value("history");
    const auto reg = topic.right(1);
    if (!reg.isEmpty() && QString("ABCDEF").contains(reg)) {
        if (topic == reg) return {reg + " → x", QString("42 sto%1 drop %1 → 42").arg(reg), QObject::tr("Recall register %1.").arg(reg)};
        if (topic == "sto" + reg) return {"x " + topic + " → x", "42 " + topic + " → 42", QObject::tr("Store x in register %1 and keep x on the stack.").arg(reg)};
    }
    auto entry = topics.value(topic);
    if (QStringList{"and", "or", "xor", "not", "nand", "nor"}.contains(topic))
        entry.note = QObject::tr("Ordinary numbers use true or false. Zero is false. With #, compare each bit.");
    if (QStringList{"bin", "oct", "dec", "hex"}.contains(topic))
        entry.note = QObject::tr("Choose how words are displayed. Ordinary numbers stay decimal.");
    return entry;
}
