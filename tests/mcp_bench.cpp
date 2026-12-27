// Offline scaling fixtures. No user-supplied shapes or expressions.
#include "decimal.h"
#include <QElapsedTimer>
#include <sys/resource.h>
#include <cstdio>

template<class F>
void measure(const char *name, int n, F work) {
    printf("%s %d", name, n);
    for (int i = 0; i < 3; ++i) {
        QElapsedTimer timer;
        timer.start();
        const auto result = work();
        printf(" %.3f", timer.nsecsElapsed()/1e6);
        if (result.isEmpty()) qFatal("empty result");
    }
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    printf(" rss=%ld\n", usage.ru_maxrss);
    fflush(stdout);
}

int main() {
    for (int n : {32, 1024, 4096}) {
        QStringList v(n, QString(64, '9'));
        measure("dot", n, [&]{ return Decimal::dotProduct(v,v).decimal; });
        if (n <= 1024) measure("norm", n, [&]{ return Decimal::vectorNorm(v).value; });
        measure("add", n, [&]{
            QStringList out;
            for (auto &x : v) out << Decimal::calculate("+",x,x,360).value;
            return out;
        });
    }
    for (int n : {2, 8, 16, 32}) {
        QStringList a, b(n, "1");
        for (int i = 0; i < n*n; ++i)
            a << QString::number(i/n == i%n ? 1000 : (i/n * (i%n) + 7)%17);
        measure("mul", n, [&]{
            QStringList out;
            for (int i = 0; i < n*n; ++i)
                out << Decimal::dotProduct(a.mid(i/n*n,n),a.mid(i%n*n,n)).decimal;
            return out;
        });
        for (auto key : {"det","inv","solve"})
            measure(key, n, [&]{return Decimal::linearSystem(key,a,n,b);});
        if (n <= 16) measure("eig", n, [&]{return Decimal::factor("egvl",a,n);});
    }
    QStringList near{"1","1","1","1.0000000000000000000000000000000000000001"};
    printf("near determinant %s\n", qPrintable(Decimal::linearSystem("det",near,2,{}).first().decimal));
}
