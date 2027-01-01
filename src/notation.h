#pragma once
#include <QMap>
#include <QString>

namespace Terminal {
enum class Mode { Rpn, Algebraic, Functional };
inline const QMap<QString, Mode> entryModes{
    {"rpn", Mode::Rpn}, {"alg", Mode::Algebraic}, {"fun", Mode::Functional}
};
}
