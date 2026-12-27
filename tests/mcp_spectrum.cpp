#include "spectrum.h"

int main() {
    using Mcp::spectrum;
    const Decimal::Fraction failure{{}, {}, Decimal::Error::Undefined};
    const Decimal::Fraction one{"1", {}}, three{"3", {}};
    if (!spectrum({}, false).isEmpty() ||
        !spectrum({{failure}}, false).isEmpty() ||
        !spectrum({{one, failure}}, false).isEmpty() ||
        !spectrum({{one, one}}, false).isEmpty() ||
        spectrum({{one, three}}, false) != QJsonArray{"1", "3"} ||
        spectrum({{one, one}}, true) != QJsonArray{"1", "1"}) return 1;
}
