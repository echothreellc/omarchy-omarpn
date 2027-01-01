#pragma once
#include <QMap>
#include <QString>

// Stable codes in saved results. Zero denotes an older, untagged expression.
enum class EntryMode : quint8 { Rpn = 1, Algebraic = 2, Functional = 3 };

namespace Terminal {
using Mode = EntryMode;
inline const QMap<QString, Mode> entryModes{
    {"rpn", Mode::Rpn}, {"alg", Mode::Algebraic}, {"fun", Mode::Functional}
};
}
