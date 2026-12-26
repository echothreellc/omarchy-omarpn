#pragma once
#include <QStringList>

// Shared by the F7 menus. The desktop lays out the commands in three columns.
inline const QStringList matrixMenuKeys{
    "size", "trn", "idn", "det", "trace", "inv", "abs", "dot", "cross",
    "rank", "cond", "rref", "lu", "lq", "qr", "lsq", "svl", "svd",
    "schur", "egv", "egvl",
    "row+", "row-", "rswp", "col+", "col-", "cswp"
};
