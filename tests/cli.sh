#!/bin/bash
set -euo pipefail
trap 'printf "CLI test failed at line %s: %s\n" "$LINENO" "$BASH_COMMAND" >&2' ERR
"$BASH" -n "$0"
cli=$1
export XDG_STATE_HOME
XDG_STATE_HOME=$(mktemp -d "$PWD/cli-state.XXXXXX")
trap 'rm -rf "$XDG_STATE_HOME"' EXIT
export XDG_CONFIG_HOME="$XDG_STATE_HOME/config"
export XDG_CACHE_HOME="$XDG_STATE_HOME/cache"
history_file=$XDG_STATE_HOME/omarpn-cli/history
[[ $("$cli" --mode fun 'Sqrt[3^2+4^2]') == 5 ]]
[[ $("$cli" --full --mode fun 'Log[2,8]') == 3 ]]
[[ $("$cli" --mode rpn 9 4 -) == 5 ]]
[[ $(printf '2+3\n4*5\n' | "$cli" --mode alg) == 20 ]]
[[ $(printf 'Sqrt[25]\nSin[Pi/2]\n' | "$cli" --mode fun) == 1 ]]
if bad=$("$cli" --json --mode fun '1/0'); then exit 1; fi
[[ $bad == *'"error":"Division by zero"'* ]]
for args in '--mode' '--mode bad' '--mode alg --mode fun 5' '--mode fun 5 6' '--mode fun sqrt[25]' '--keys --mode fun 5' '--mode fun --list-sessions' '--mode alg --file missing' '--alg 5' '--fun 5'; do
    read -ra flags <<< "$args"
    if "$cli" "${flags[@]}" </dev/null >/dev/null 2>&1; then exit 1; fi
done
# HP 48G Advanced User's Reference 3-54–56, 3-129, 3-246, 3-260,
# 3-270–271, 3-282–284 and 3-336. Verify arrow aliases and stack order.
for op in row+ row- col+ col- rswp cswp rci rcij sub repl geti puti '->row' 'row->' '->col' 'col->' →row row→ →col col→; do
    "$cli" help "$op" >/dev/null
    for name in "$op" "'$op'"; do
        if "$cli" "1 $name sto" 2>/dev/null; then exit 1; fi
    done
done
[[ $("$cli" '[[1 2 3][4 5 6]] ->col col→ →row row->') == '[[1 2 3][4 5 6]]' ]]
[[ $("$cli" '[[1 2 3][4 5 6]] 2 col- stack') == $'Y 2  [[1 3][4 6]]\nX 1  [2 5]' ]]
[[ $("$cli" '[[1 2][3 4]] -3 1 2 rcij') == '[[1 2][0 -2]]' ]]
[[ $("$cli" '[[1 2][3 4]] {2 2} geti stack') == $'  3  [[1 2][3 4]]\nY 2  { 1 1 }\nX 1  4' ]]
[[ $("$cli" "<< -> a << 'a' 1 7 puti 8 puti drop drop a >> >> fill sto [0 0] fill") == '[7 8]' ]]
[[ $("$cli" '[[1 2 3][4 5 6]] {2 3} {1 2} sub') == '[[2 3][5 6]]' ]]
[[ $("$cli" '[[1 2][3 4]] {1 2} [[7][8]] repl') == '[[1 7][3 8]]' ]]
[[ $("$cli" '[[1 2]] 1 row- ' 2>&1 || true) == *'Invalid array dimensions'* ]]
# HP 48G User's Guide 14-2–3, 14-7, 14-10–11. Named forms from the
# Advanced User's Reference 3-59, 3-128, 3-143, 3-245, 3-266 and 3-353.
[[ $("$cli" '[[1 2][3 4]] [[5 6][7 8]] *') == '[[19 22][43 50]]' ]]
[[ $("$cli" '[[1 2 3][4 5 6]] [1 0 -1] *') == '[-2 -2]' ]]
[[ $("$cli" '[[1 2]] trn') == '[[1][2]]' ]]
[[ $("$cli" '[[1 2]] size') == '{ 1 2 }' ]]
[[ $("$cli" '[[1 2 3][4 5 6]] {2 1} get') == 4 ]]
[[ $("$cli" '[[1 2 3][4 5 6]] 4 99 put') == '[[1 2 3][99 5 6]]' ]]
[[ $("$cli" '[1 2] {2} 3 put 2 get') == 3 ]]
[[ $("$cli" '2 idn') == '[[1 0][0 1]]' ]]
[[ $("$cli" '{2 3} 7 con') == '[[7 7 7][7 7 7]]' ]]
[[ $("$cli" '[1 2 3] {2 2} rdm') == '[[1 2][3 0]]' ]]
[[ $("$cli" '{2 3} ranm size') == '{ 2 3 }' ]]
[[ $("$cli" "[[1 2]] data sto 'data' trn data") == '[[1][2]]' ]]
[[ $("$cli" "[[1 2]] data sto 'data' {2 2} rdm 'data' idn data") == '[[1 0][0 1]]' ]]
[[ $("$cli" "<< -> mat << 'mat' 5 con 'mat' {1 2} 9 put mat >> >> fill sto [[1 2]] fill") == '[[5 9]]' ]]
[[ $("$cli" "'gram(m)=trn(m)*m' define [[1 2][3 4]] gram") == '[[10 14][14 20]]' ]]
[[ $("$cli" "'idn(2)' eval") == '[[1 0][0 1]]' ]]
# HP 48G User's Guide 14-10–12 and 14-15 (LSQ). Verify residuals.
[[ $("$cli" '[[1 2][3 4]] dup [5 11] swap / * [5 11] - abs') == 0 ]]
[[ $("$cli" '[[1 2][3 4]] dup inv *') == '[[1 0][0 1]]' ]]
[[ $("$cli" '[[1 0][1 1][1 2]] dup trn swap dup [1 1 4] swap lsq * [1 1 4] - * abs') == 0 ]]
[[ $("$cli" "[5 11] b sto [[1 2][3 4]] a sto 'lsq(b,a)' eval") == '[1 2]' ]]
[[ $("$cli" "[[1 2][3 4]] a sto 'trace(a)+det(a)' eval") == 3 ]]
[[ $("$cli" '[[1 2][2 4]] inv' 2>&1 || true) == *'Singular matrix'* ]]
# HP 48G User's Guide 14-9 and 14-20. Include rank-deficient RREF.
[[ $("$cli" '[[1 2 3][2 4 6]] rank') == 1 ]]
[[ $("$cli" '[[1 2][3 4]] cond') == 21 ]]
[[ $("$cli" '[[0 1 2][1 0 3]] rref') == '[[1 0 3][0 1 2]]' ]]
[[ $("$cli" '[[0 1 2][0 2 4]] rref dup rref same') == 1 ]]
[[ $("$cli" "[[1 2][3 4]] mat sto 'rank(rref(mat))+cond(mat)' eval") == 23 ]]
[[ $("$cli" '[[1 2][2 4]] cond' 2>&1 || true) == *'Infinite result'* ]]
# HP 48G User's Guide 14-21. Three-cycles distinguish P from its transpose.
for op in lu lq; do
    [[ $("$cli" "[[0 2 0][0 0 1][3 0 0]] dup $op 4 roll * 3 roll 3 roll * same") == 1 ]]
done
[[ $("$cli" '[[0 0 3][2 0 0][0 1 0]] dup qr 4 roll swap * 3 roll 3 roll * same') == 1 ]]
[[ $("$cli" '[[3][4]] qr drop drop dup trn * 2 idn same') == 1 ]]
[[ $("$cli" '[[3 4]] lq drop dup trn * 2 idn same') == 1 ]]
# HP 48G User's Guide 14-22. Compare invariant subspaces via their
# projectors. Individual vectors can differ by signs or rotations.
[[ $("$cli" '{ 1 1024 } 1 con svl') == '[32]' ]]
python3 - "$cli" <<'PY'
from decimal import Decimal as D, getcontext
import json, subprocess, sys
getcontext().prec = 90
def transpose(a):
    return list(zip(*a))
def product(a, b):
    return [[sum(x*y for x,y in zip(row,col,strict=True)) for col in transpose(b)] for row in a]
def close(a, b):
    for row, target in zip(a,b,strict=True):
        for x,y in zip(row,target,strict=True):
            assert abs(x-y) < D('1e-60'), (x,y)
def check(a, expected=None):
    m,n = len(a),len(a[0])
    literal = '[' + ''.join('['+' '.join(map(str,row))+']' for row in a) + ']'
    def rows(op):
        data = json.loads(subprocess.check_output([sys.argv[1], '--json', literal+' '+op]))
        return data['typed']['rows']
    result = rows('svd')
    assert result['2'] == rows('svl')['0']
    s = list(map(D,result['2']['values']))
    assert len(s) == min(m,n) and s == sorted(s,reverse=True) and s[-1] >= 0
    if expected is not None:
        assert s == expected
    u,v = [[[D(x) for x in row] for row in result[i]['values']] for i in ('0','1')]
    for q,k in [(u,m),(v,n)]:
        assert len(q) == k and all(len(row) == k for row in q)
        close(product(q,transpose(q)), [[int(i==j) for i in range(k)] for j in range(k)])
    sigma = [[s[i] if i == j else 0 for j in range(n)] for i in range(m)]
    close(product(product(u,sigma),v),a)
    return v
a = [[3,4,0],[0,0,5]]
v = check(a,[5,5])
close(product(transpose(v[:2]),v[:2]), [[D('0.36'),D('0.48'),0],[D('0.48'),D('0.64'),0],[0,0,1]])
check(transpose(a),[5,5])
check([[0,0],[0,0]],[0,0])
check([[1,2,3],[2,4,6],[3,6,9]],[14,0,0])
check([[1,3,7],[2,-1,6]])
# Dependent last row used to leave a spurious normalized null column.
check([[-9,9,7,-1,-3,-9,0],[-2,-4,-7,7,4,-1,1],[-6,0,-5,9,-1,5,-8],
           [-1,-9,-6,3,-5,-3,-6],[2,-5,-9,-2,-9,1,-2],[-3,0,1,-8,7,0,8],[-18,18,14,-2,-6,-18,0]])
# HP 48G User's Guide 14-21–22. Check the Schur identity and each right
# eigenvector without requiring a particular basis or eigenvalue order.
def eigen(a, expected):
    n = len(a)
    literal = '[' + ''.join('['+' '.join(map(str,row))+']' for row in a) + ']'
    def factors(op):
        data = json.loads(subprocess.check_output([sys.argv[1], '--json', literal+' '+op]))
        return data['typed']['rows']
    def matrix(row):
        return [list(map(D,r)) for r in row['values']]
    result = factors('schur')
    q,t = matrix(result['0']),matrix(result['1'])
    close(product(q,transpose(q)), [[int(i==j) for i in range(n)] for j in range(n)])
    close(product(product(q,t),transpose(q)),a)
    assert all(t[i][j]==0 for i in range(n) for j in range(i-1))
    blocks = [i for i in range(1,n) if t[i][i-1]]
    if expected is None:
        assert len(blocks)==1
        i = blocks[0]
        assert (t[i][i]-t[i-1][i-1])**2 + 4*t[i][i-1]*t[i-1][i] < 0
        return
    assert not blocks
    result = factors('egv')
    assert result['1'] == factors('egvl')['0']
    v = matrix(result['0'])
    values = list(map(D,result['1']['values']))
    close([sorted(values)],[expected])
    close([values],[[t[i][i] for i in range(n)]])
    close(product(a,v),[[row[i]*values[i] for i in range(n)] for row in v])
    for col in transpose(v):
        assert max(map(abs,col)) == 1 and 1 in col
    return v,values
root = D(33).sqrt()
eigen([[1,2],[3,4]],[(5-root)/2,(5+root)/2])
eigen([[1,8],[1,4]],[(5-D(41).sqrt())/2,(5+D(41).sqrt())/2])
eigen([[2,1,1],[1,2,1],[1,1,2]],[1,1,4])
eigen([[0,1,0],[0,0,1],[6,-11,6]],[1,2,3])
eigen([[0,1,0],[0,0,1],[1,-3,3]],[1,1,1])
eigen([[1,2,3],[2,4,6],[3,6,9]],[0,0,14])
# A repeated root with a two-dimensional eigenspace. Residuals alone
# would accept two copies of the same vector.
v,values = eigen([[2,-1,0,-1,0,0],[0,4,0,0,0,0],[-2,6,3,2,2,6],
                  [0,-3,0,1,0,0],[0,2,0,0,5,8],[0,0,0,0,0,1]],[1,1,2,3,4,5])
a,b = [col for col,value in zip(transpose(v),values) if value == 1]
assert any(abs(x*y2-y*x2) > D('1e-40') for x,y in zip(a,b) for x2,y2 in zip(a,b))
eigen([[0,1,0],[0,0,1],[1,0,0]],None)
eigen([[1,2,3,4],[2,1,4,3],[3,4,1,2],[4,3,2,1]],[-4,-2,0,10])
PY
[[ $("$cli" "[[2 3][0 6]] mat sto 'egvl(mat)' eval") == '[2 6]' ]]
for op in schur egv egvl svl svd lu lq qr rank cond rref det trace lsq trn idn con rdm ranm; do
    "$cli" help "$op" >/dev/null
    for name in "$op" "'$op'"; do
        if "$cli" "1 $name sto" 2>/dev/null; then exit 1; fi
    done
done
if "$cli" "1 data sto 'data' idn" 2>/dev/null; then exit 1; fi
# HP 48G User's Guide 13-4–5. Cartesian subset, CROSS requires three elements.
[[ $("$cli" '[1 2 3] [4 5 6] dot') == 32 ]]
[[ $("$cli" '[1 0 0] [0 1 0] cross') == '[0 0 1]' ]]
[[ $("$cli" '[3 4] enter abs /') == '[0.6 0.8]' ]]
[[ $("$cli" "'magnitude(v)=sqrt(dot(v,v))' define [3 4] magnitude") == 5 ]]
[[ $("$cli" "'normal(a,b)=cross(a,b)' define [1 2 3] [4 5 6] normal") == '[-3 6 -3]' ]]
[[ $("$cli" "[3 4] vec sto 'abs(-vec*2)' eval") == 10 ]]
[[ $("$cli" '<< dup dot >> lengthSquared sto [1 2 3] lengthSquared') == 14 ]]
[[ $("$cli" help dot) == *'[1 2 3] [4 5 6] dot → 32'* ]]
[[ $("$cli" help cross) == *'3D'*'[1 0 0] [0 1 0] cross → [0 0 1]'* ]]
for op in dot cross; do
    for bad in "1 $op sto" "1 '$op' sto" "'$op(v)=v' define" "'$op(v)'" "'$op(a,b,c)'"; do
        if "$cli" "$bad" 2>/dev/null; then exit 1; fi
    done
done
# HP 48G User's Guide 14-2. Array rows can be adjacent or separated.
[[ $("$cli" '[[1 2] [3 4]] [[1 2][3 4]] same') == 1 ]]
[[ $("$cli" '[1 2] [[1 2]] same') == 0 ]]
[[ $("$cli" '[1 2] [[1][2]] 2 pick 3 roll same') == 1 ]]
[[ $("$cli" '<< -> obj << obj [1 2] same >> >> checkIt sto [1 2] checkIt') == 1 ]]
[[ $("$cli" --full '[[1.234567890123456789 1/3]] data sto data') == '[[1.234567890123456789 1/3]]' ]]
"$cli" --json '[[1/3 2] [3 4]] dup stoA data sto data rcl [1 2] { [3] } regs' | python3 -c '
import json, sys
d = json.load(sys.stdin)["typed"]
m = d["rows"]["0"]
assert m == d["variables"]["data"] == d["registers"]["A"]
assert m == {"type":"matrix", "shape":[2,2], "values":[["1/3","2"],["3","4"]]}
assert d["rows"]["1"] == {"type":"vector", "shape":[2], "values":["1","2"]}
assert d["rows"]["2"]["items"]["0"]["values"] == ["3"]
'
[[ $("$cli" '[1 (3,4)] 1 get') == '(1,0)' ]]
# HP 48G User's Guide 13-4–5. x48ng GX gives (-5,10), without conjugation.
[[ $("$cli" '[(1,2)] [(3,4)] dot') == '(-5,10)' ]]
[[ $("$cli" '[3 (0,4)] abs') == 5 ]]
[[ $("$cli" '[(0,1) 0 0] [0 1 0] cross') == '[(0,0) (0,0) (0,1)]' ]]
[[ $("$cli" '[1] (0,1) * (0,1) /') == '[(1,0)]' ]]
# HP 48G User's Guide 14-9–11. x48ng GX conjugates during TRN.
[[ $("$cli" '[[1 2]] conj') == '[[1 2]]' ]]
[[ $("$cli" '[(0,1) 2] [[1][1]] lsq') == '[(1,0.5)]' ]]
[[ $("$cli" '[[(1,1) 2][3 4]] svl') == '[5.508250365 0.8118977278]' ]]
[[ $("$cli" '[[(1,2) 3]] trn') == '[[(1,-2)][(3,0)]]' ]]
[[ $("$cli" '[[(1,2) 3]] trn conj') == '[[(1,2)][(3,0)]]' ]]
[[ $("$cli" '[[(1,2) 3]] [1 2] *') == '[(7,2)]' ]]
[[ $("$cli" '[[1]] (0,1) 1 rci') == '[[(0,1)]]' ]]
# HP 48G User's Guide 14-10–15. x48ng GX determinant and square solve.
[[ $("$cli" '[[(1,2) 3][4 5]] det') == '(-7,10)' ]]
[[ $("$cli" '[(5,1) (11,-2)] [[(1,1) 2][3 (4,-1)]] /') == '[(1,0) (2,0)]' ]]
[[ $("$cli" '[[0 (0,1)][1 0]] dup inv *') == '[[(1,0) (0,0)][(0,0) (1,0)]]' ]]
[[ $("$cli" '[2 4] [[1 (0,1)][2 (0,2)]] lsq') == '[(1,0) (0,-1)]' ]]
[[ $("$cli" '[(1,1) (1,2)] [[1 1][1 1.00000000000000000001]] /') == '[(1,-1e20) (0,1e20)]' ]]
# HP 48G Advanced User's Reference 3-128, 3-245 and 3-310.
# Check identities, since unitary factors can differ by a phase.
python3 - "$cli" <<'PY'
import json, subprocess, sys

def decode(x):
    if isinstance(x, list):
        return [decode(t) for t in x]
    return complex(float(x['real']),float(x['imaginary'])) if isinstance(x,dict) else float(x)

def factors(op):
    output = subprocess.check_output([sys.argv[1], '--json', literal+' '+op])
    rows = json.loads(output)['typed']['rows']
    return [decode(rows[str(i)]['values']) for i in range(len(rows))]

def mul(a,b):
    return [[sum(x*y for x,y in zip(r,c)) for c in zip(*b)] for r in a]

def adj(a):
    return [[z.conjugate() for z in c] for c in zip(*a)]

def close(a,b):
    assert len(a)==len(b) and all(len(r)==len(s) for r,s in zip(a,b))
    assert all(abs(x-y)<1e-12 for r,s in zip(a,b) for x,y in zip(r,s)),(literal,a,b)

def diag(m,n,d):
    return [[d[i] if i==j else 0 for j in range(n)] for i in range(m)]

def unitary(q):
    close(mul(adj(q),q),diag(len(q),len(q),[1]*len(q)))

for literal in ['[[(1,1) 2][3 4]]', '[[(0,1) 2 3][0 0 0]]',
                '[[0 (2,-3)][1 2][4 5]]', '[[(0,1) 2 1][3 4 1][1 0 (0,-2)]]']:
    a, = factors('')
    m,n = len(a),len(a[0])
    q,r,p = factors('qr')
    unitary(q)
    close(mul(a,p),mul(q,r))
    l,q,p = factors('lq')
    unitary(q)
    close(mul(p,a),mul(l,q))
    u,v,d = factors('svd')
    unitary(u)
    unitary(v)
    assert [d] == factors('svl') and d == sorted(d, reverse=True)
    close(mul(mul(u,diag(m,n,d)),v),a)
    if m==n:
        l,u,p = factors('lu')
        close(mul(p,a),mul(l,u))
        q,t = factors('schur')
        unitary(q)
        close(mul(mul(q,t),adj(q)),a)
        v,d = factors('egv')
        close(mul(a,v),mul(v,diag(n,n,d)))
for literal in ['[[0 -1][1 0]]', '[[1 1e-600][-1e-600 1]]']:
    v,d = factors('egv')
    assert [d] == factors('egvl')
    if literal.startswith('[[0'):
        assert set(d)=={1j,-1j}
        close(mul([[0,-1],[1,0]],v),mul(v,diag(2,2,d)))
PY
[[ $("$cli" '[[(1,1) 2][(2,2) 4]] svl') == '[5.477225575 0]' ]]
[[ $("$cli" '[[1 1e-600][-1e-600 1]] egvl') == '[(1,1e-600) (1,-1e-600)]' ]]
[[ $("$cli" '[[(1,0) 1][0 1]] egv') == '[(1,0) (1,0)]' ]]
[[ $("$cli" '[[(2,0) 1][4 2]] svl') == '[5 0]' ]]
[[ $("$cli" '[[0 (0,1)][1 0]] det') == '(0,-1)' ]]
[[ $("$cli" '[[(1,2) 3][4 5]] trace') == '(6,2)' ]]
[[ $("$cli" '[(1,2)] 1 3 put') == '[(3,0)]' ]]
[[ $("$cli" '[(1,2)] 1 [3] repl') == '[(3,0)]' ]]
[[ $("$cli" '[1] (2,3) 1 row+') == '[(2,3) (1,0)]' ]]
[[ $("$cli" '[[(1,1) 2][3 (4,-1)]] [(5,1) (11,-2)] 2 pick / *') == '[(5,1) (11,-2)]' ]]
for bad in '[(1,)]' '[1 clear 2]' '[[1 2][3]]' '[1 2'; do
    if "$cli" --json "42 $bad" >"$XDG_STATE_HOME/bad-array"; then exit 1; fi
    grep -Fq '"rows":["42"]' "$XDG_STATE_HOME/bad-array"
done
# HP 48G Advanced User's Reference 3-21–23 and 3-26–27. OmaRPN requires
# explicit complex inputs and selects the positive-zero side on a cut.
# References from mpmath at 250 digits.
[[ $("$cli" 'deg (1,2) sin') == '(3.165778513,1.959601041)' ]]
[[ $("$cli" 'grad (1,2) cos') == '(2.032723007,-3.051897799)' ]]
[[ $("$cli" 'rad (1,2) tan') == '(0.03381282608,1.014793616)' ]]
[[ $("$cli" '(1,2) asin') == '(0.4270785864,1.528570919)' ]]
[[ $("$cli" '(1,2) acos') == '(1.14371774,-1.528570919)' ]]
[[ $("$cli" '(1,2) atan') == '(1.338972522,0.4023594781)' ]]
[[ $("$cli" '(1,2) sinh') == '(-0.489056259,1.403119251)' ]]
[[ $("$cli" '(1,2) cosh') == '(-0.6421481247,1.068607421)' ]]
[[ $("$cli" '(1,2) tanh') == '(1.166736257,-0.2434582012)' ]]
[[ $("$cli" '(1,2) asinh') == '(1.469351744,1.063440024)' ]]
[[ $("$cli" '(1,2) acosh') == '(1.528570919,1.14371774)' ]]
[[ $("$cli" '(1,2) atanh') == '(0.1732867951,1.178097245)' ]]
[[ $("$cli" '(2,0) asin') == '(1.570796327,1.316957897)' ]]
[[ $("$cli" '(-2,0) acos') == '(3.141592654,-1.316957897)' ]]
[[ $("$cli" '(0,-2) atan') == '(1.570796327,-0.5493061443)' ]]
[[ $("$cli" '(0,-2) asinh') == '(1.316957897,-1.570796327)' ]]
[[ $("$cli" '(-2,0) acosh') == '(1.316957897,3.141592654)' ]]
[[ $("$cli" '(2,0) atanh') == '(0.5493061443,1.570796327)' ]]
[[ $("$cli" '(1,1e-600) acos') == '(1e-300,-1e-300)' ]]
[[ $("$cli" 'pi 2 / 1 r->c cos') == '(0,-1.175201194)' ]]
[[ $("$cli" 'pi neg 1 r->c sin') == '(0,-1.175201194)' ]]
[[ $("$cli" '1 pi 2 / r->c sinh') == '(0,1.543080635)' ]]
[[ $("$cli" '1 pi 2 / neg r->c cosh') == '(0,-1.175201194)' ]]
[[ $("$cli" 'pi 2 / 1e-90 r->c tan') == '(0,1e90)' ]]
[[ $("$cli" '1e-90 pi 2 / r->c tanh') == '(1e90,0)' ]]
[[ $("$cli" '(0,1) tan') == '(0,0.761594156)' ]]
[[ $("$cli" '(0,0) sin') == '(0,0)' ]]
[[ $("$cli" "'f(z)=sin(asin(z))' define (2,3) f") == '(2,3)' ]]
[[ $("$cli" '<< acosh cosh >> testCosh sto (-2,3) testCosh') == '(-2,3)' ]]
# Explicit complex domain and principal branches (HP 48G User's Guide 12-11–13).
[[ $("$cli" '-8 3 root') == -2 ]]
[[ $("$cli" '(-8,0) 3 root') == '(1,1.732050808)' ]]
[[ $("$cli" '(-16,0) 4 root') == '(1.414213562,1.414213562)' ]]
[[ $("$cli" '(-8,0) 1/3 ^ (-8,0) 3 root same') == 1 ]]
[[ $("$cli" '(3,4) 0.5 ^') == '(2,1)' ]]
[[ $("$cli" '(-4,0) 0.5 ^') == '(0,2)' ]]
[[ $("$cli" '(-4,0) -2 root') == '(0,-0.5)' ]]
[[ $("$cli" '(-4,-1e-400) 1/2 ^') == '(2.5e-401,-2)' ]]
[[ $("$cli" '(-4,1e-400) 2 root') == '(2.5e-401,2)' ]]
[[ $("$cli" '(-1,1) 2/3 ^ re') == 0 ]]
[[ $("$cli" '(4,0) π ^') == '(77.88023365,0)' ]]
[[ $("$cli" '(0,1) (4,0) ^') == '(1,0)' ]]
[[ $("$cli" '(4,0) 1/2 root') == '(16,0)' ]]
[[ $("$cli" '2 (0,1) ^') == '(0.7692389014,0.6389612763)' ]]
[[ $("$cli" '4 (0,2) root') == '(0.7692389014,-0.6389612763)' ]]
[[ $("$cli" '(0.6,0.8) (0,1) ^ im') == 0 ]]
[[ $("$cli" '(1,1e-600) (0,1) ^ im') == 5e-1201 ]]
[[ $("$cli" '(0,0) 0.5 ^') == '(0,0)' ]]
[[ $("$cli" '(1e10000,0) 2 root') == '(1e5000,0)' ]]
[[ $("$cli" "'f(z,w)=root(z,w)' define (-4,0) (2,0) f") == '(0,2)' ]]
# HP 48G User's Guide 12-13. Explicit complex domain, principal branches.
[[ $("$cli" '(-4,0) sqrt') == '(0,2)' ]]
[[ $("$cli" '(0,0) sqrt') == '(0,0)' ]]
[[ $("$cli" '(3,-4) sqrt') == '(2,-1)' ]]
[[ $("$cli" '(-4,1e-200) sqrt') == '(2.5e-201,2)' ]]
[[ $("$cli" '(-4,-1e-200) sqrt') == '(2.5e-201,-2)' ]]
[[ $("$cli" '(0,1) 4 ^') == '(1,0)' ]]
[[ $("$cli" '(0,1) 1e100 ^') == '(1,0)' ]]
[[ $("$cli" '(0,0) 0 ^') == '(1,0)' ]]
[[ $("$cli" '(0,0) 3 ^') == '(0,0)' ]]
[[ $("$cli" '(3,4) -1 ^') == '(0.12,-0.16)' ]]
[[ $("$cli" '(3,4) -2 ^') == '(-0.0112,-0.0384)' ]]
[[ $("$cli" '(3,4) 2 ^') == '(-7,24)' ]]
[[ $("$cli" '(0,0) exp') == '(1,0)' ]]
[[ $("$cli" '(1,1e-100) ln') == '(5e-201,1e-100)' ]]
[[ $("$cli" '(0.6,0.8) ln re') == 0 ]]
[[ $("$cli" '(-1,-1e-100) ln im pi +') == 0 ]]
[[ $("$cli" '(-1,1e-100) ln im pi -') == 0 ]]
[[ $("$cli" "(-4,0) z sto 'sqrt(z)^2' eval") == '(-4,0)' ]]
[[ $("$cli" '<< ln exp >> testLog sto (3,4) testLog') == '(3,4)' ]]
# HP 48G User's Guide 12-11–14. Polar input stays rectangular in OmaRPN.
[[ $("$cli" '(3,4) abs') == 5 ]]
[[ $("$cli" '-7 abs') == 7 ]]
[[ $("$cli" '-3/4 abs') == 3/4 ]]
[[ $("$cli" '(-3,4) sign') == '(-0.6,0.8)' ]]
[[ $("$cli" '(0,0) sign') == '(0,0)' ]]
[[ $("$cli" '(3e-10000,4e-10000) abs') == 5e-10000 ]]
[[ $("$cli" '(3e9000,4e9000) sign') == '(0.6,0.8)' ]]
[[ $("$cli" '(-1,0) arg') == 180 ]]
[[ $("$cli" '(-1,-1) arg') == -135 ]]
[[ $("$cli" 'grad (0,-2) arg') == -100 ]]
[[ $("$cli" 'rad (-1,0) arg pi -') == 0 ]]
[[ $("$cli" 'rad -2 arg pi -') == 0 ]]
[[ $("$cli" 'deg polar (1,1)') == '1.414213562 ∠ 45°' ]]
[[ $("$cli" 'polar (3,4) rect') == '(3,4)' ]]
[[ $("$cli" --full 'polar (1,1e-80)') == '(1,1e-80)' ]]
[[ $("$cli" 'polar (3,4) z sto z 1 + rect') == '(4,4)' ]]
[[ $("$cli" "(0,2) z sto 'arg(z)+abs(z)' eval") == 92 ]]
[[ $("$cli" --json 'polar (1,1)') == *'"complexMode":"POLAR"'*'"rows":["1.414213562 ∠ 45°"]'*'"imaginary":"1","real":"1"'* ]]
[[ $("$cli" 'polar status') == *POLAR ]]
# HP 48G User's Guide 12-13–14. Portable decimal-point pairs and ASCII aliases.
[[ $("$cli" '3 4 r->c') == '(3,4)' ]]
[[ $("$cli" '(3,4) c→r -') == -1 ]]
[[ $("$cli" '(3,4) c->r r→c') == '(3,4)' ]]
[[ $("$cli" '(3,4) re') == 3 ]]
[[ $("$cli" '(3,4) im') == 4 ]]
[[ $("$cli" '(3,4) conj') == '(3,-4)' ]]
[[ $("$cli" '(3,4) neg') == '(-3,-4)' ]]
[[ $("$cli" '(3,4) (1,-2) -') == '(2,6)' ]]
[[ $("$cli" '(3,4) (1,-2) /') == '(-1,2)' ]]
[[ $("$cli" '(3,4) inv') == '(0.12,-0.16)' ]]
# Both components land exactly halfway between stored decimals. Round to even.
[[ $("$cli" '(1e63,1e63) (0.5,1.5) + 1e63 - (0,1e63) -') == '(0,2)' ]]
[[ $("$cli" '(3,4) sq') == '(-7,24)' ]]
[[ $("$cli" '(3,4) enter conj *') == '(25,0)' ]]
[[ $("$cli" '2 (0,1) /') == '(0,-2)' ]]
[[ $("$cli" '(1e9000,1e9000) enter /') == '(1,0)' ]]
[[ $("$cli" '(+.5,-2E+1) 1/2 +') == '(1,-20)' ]]
[[ $("$cli" '(3,6) 1/3 *') == '(1,2)' ]]
[[ $("$cli" '(2,0) 2 ==') == 1 ]]
[[ $("$cli" '(2,0) 2 same') == 0 ]]
[[ $("$cli" '(2,1) 2 !=') == 1 ]]
[[ $("$cli" '<< 1 4 for i (0,1) * next >> spin sto (3,4) spin') == '(3,4)' ]]
[[ $("$cli" "'diff(a,b)=a-b' define (3,4) (1,-2) diff") == '(2,6)' ]]
[[ $("$cli" "(3,4) z sto 'im(conj(z))' eval") == -4 ]]
"$cli" --json '(1.234567890123,4) dup stoA z sto z { (3,4) } regs' | python3 -c '
import json, sys
d = json.load(sys.stdin)
t = d["typed"]
assert t["rows"]["0"] == t["variables"]["z"] == t["registers"]["A"] == dict(type="complex", real="1.234567890123", imaginary="4")
assert t["rows"]["1"]["items"]["0"]["imaginary"] == "4"
assert d["rows"][0] == "(1.23456789,4)"
'
for op in 'r->c' 'c->r' r→c c→r re im conj abs arg polar rect; do
    "$cli" help "$op" >/dev/null
    if "$cli" "1 '$op' sto" 2>/dev/null; then exit 1; fi
done
for name in re im conj abs arg polar rect; do
    for expr in "1 $name sto" "<< 1 >> '$name' sto" "'$name(x)=x' define" "'f($name)=1' define" \
                "<< 1 2 for $name 1 next >>" "<< -> $name << 1 >> >>"; do
        if "$cli" "$expr" 2>/dev/null; then exit 1; fi
    done
done
[[ $("$cli" '1 Re sto 2 IM sto Re IM +') == 3 ]]
# HP 48G Advanced User's Reference 3-333–334, 3-395. ASCII arrows are OmaRPN aliases.
[[ $("$cli" '"Score: " 12 +') == '"Score: 12"' ]]
[[ $("$cli" '12 " points" +') == '"12 points"' ]]
[[ $("$cli" '"X" →str ->str "" +') == '"X"' ]]
[[ $("$cli" '"7 3 -" str->') == 4 ]]
[[ $("$cli" '10 "3 -" str→') == 7 ]]
[[ $("$cli" '"\"X\"" str→') == '"X"' ]]
[[ $("$cli" '<< "X  #  >> _°" >> msg sto msg rcl ->str str-> eval') == '"X  #  >> _°"' ]]
[[ $("$cli" '<< -> item << "a" item + >> >> prefix sto "b" prefix') == '"ab"' ]]
[[ $("$cli" '"hello" label sto label rcl "hello" same') == 1 ]]
[[ $("$cli" 'hex #FFh ->str') == '"#FFh"' ]]
[[ $("$cli" '1/3 ->str') == '"1/3"' ]]
[[ $("$cli" '2_m ->str') == '"2_m"' ]]
[[ $("$cli" '"« → n « n square » »" str→ 5 swap eval') == 25 ]]
[[ $("$cli" '7 "" str->') == 7 ]]
[[ $("$cli" '"1 2 +" eval') == '"1 2 +"' ]]
printf '%s\n' '"a # b" # ignored' > "$XDG_STATE_HOME/strings.rpn"
[[ $("$cli" -f "$XDG_STATE_HOME/strings.rpn") == '"a # b"' ]]
for op in '→str' 'str→' '->str' 'str->'; do
    "$cli" help "$op" >/dev/null
    if "$cli" "1 '$op' sto" 2>/dev/null; then exit 1; fi
done
# HP 48G Advanced User's Reference 3-51, 3-88, 3-123. The CLI renders plain lines.
[[ $("$cli" '"Hello" 1 disp') == Hello ]]
[[ $("$cli" '42 cllcd stack') == 'X 1  42' ]]
[[ $("$cli" '<< "Ready" 1 disp 7 freeze >> show sto show') == Ready ]]
[[ $("$cli" '<< cllcd "X" 1 disp "O" 3 disp 7 freeze >> board sto board') == $'X\n\nO' ]]
[[ $("$cli" '<< "gone" 1 disp >> brief sto 42 brief') == 42 ]]
[[ $("$cli" '42 "gone" 1 disp cllcd 7 freeze') == '' ]]
[[ $("$cli" '42 "Title" 1 disp "hidden" 3 disp 1 freeze') == $'Title\n42' ]]
[[ $("$cli" '"first" 1 disp "second" 1 disp') == second ]]
[[ $("$cli" '"\"quoted\"" 1 disp') == '"quoted"' ]]
[[ $("$cli" --json '42 "Hi" 1 disp 7 freeze') == *'"freeze":7'*'"lcd":["Hi","","","","","",""]'*'"rows":["42"]'* ]]
for op in disp cllcd freeze; do
    "$cli" help "$op" >/dev/null
    if "$cli" "1 '$op' sto" 2>/dev/null; then exit 1; fi
done
# HP 48G Advanced User's Reference 3-154–156, 3-196. No prompts in machine output.
for op in input msgbox; do
    "$cli" help "$op" >/dev/null
    if "$cli" "1 '$op' sto" 2>/dev/null; then exit 1; fi
done
if snapshot=$("$cli" --json '"Move?" "1" input'); then exit 1; fi
[[ $snapshot == *'"error":"Program prompts require an interactive terminal"'*'"rows":["\"Move?\"","\"1\""]'* ]]
if snapshot=$("$cli" --keys 'paste "Hello"' msgbox); then exit 1; fi
[[ $snapshot == *'"error":"Program prompts require an interactive terminal"'* ]]
if printf '%s\n' '"Prompt" "" input' '99' | "$cli" 2>/dev/null; then exit 1; fi
# HP 48G Advanced User's Reference 3-159–160 and 3-373–374.
[[ $("$cli" key </dev/null) == 0 ]]
[[ $("$cli" '42 0.01 wait') == 42 ]]
if "$cli" '0 wait' </dev/null 2>/dev/null; then exit 1; fi
for op in key wait; do
    "$cli" help "$op" >/dev/null
    if "$cli" "1 '$op' sto" 2>/dev/null; then exit 1; fi
done
examples=$(cd "$(dirname "$0")/../docs/examples" && pwd)
printf '%s\n' '« → n «' '  n 3 - # ignored »' '» » diff sto' '10 diff' > "$XDG_STATE_HOME/program.rpn"
[[ $("$cli" --file "$XDG_STATE_HOME/program.rpn") == 7 ]]
printf '%s\n' '# comment' '<< 5' '4 +' > "$XDG_STATE_HOME/program.rpn"
if error=$("$cli" --file "$XDG_STATE_HOME/program.rpn" 2>&1); then exit 1; fi
[[ $error == *'program.rpn:2: <<: Invalid program'* ]]
# HP 48G Advanced User's Reference 3-97, 3-256, 3-261, 3-316.
[[ $("$cli" "42 'score' sto score 1 + 'score' sto score") == 43 ]]
[[ $("$cli" "3 « dup * » eval") == 9 ]]
[[ $("$cli" "2 'sq(5)' eval +") == 27 ]]
[[ $("$cli" "« 7 » 'fn' sto 'fn' rcl") == '<< 7 >>' ]]
[[ $("$cli" "« 7 » 'fn' sto 'fn' eval") == 7 ]]
[[ $("$cli" "{1 2 3} 'items' sto items 2 get") == 2 ]]
for name in sq rand dup; do
    "$cli" help "$name" >/dev/null
    if "$cli" "2 '$name' sto" 2>/dev/null; then exit 1; fi
done
# HP 48 Handbook pp. 46–47. Round-trip T(3) without executing the source.
transfer="$XDG_STATE_HOME/program.asc"
native="$XDG_STATE_HOME/portable.rpn"
echo '<< [[(1,2) 3]] trn conj >>' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval") == '[[(1,2)][(3,0)]]' ]]
echo '<< [[1 2][3 4]] ->row row-> ->col col-> -3 1 2 rcij >>' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == *'\141ROW ROW\141 \141COL COL\141 -3 1 2 RCIJ'* ]]
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval") == '[[1 2][0 -2]]' ]]
echo '<< [5 11] [[1 2][3 4]] dup det drop dup trace drop lsq >>' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == *'DUP DET DROP DUP TRACE DROP LSQ'* ]]
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval") == '[1 2]' ]]
echo '<< [[1 2][3 4]] dup cond drop rref rank >>' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == *'DUP COND DROP RREF RANK'* ]]
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval") == 2 ]]
echo '<< [[1 2][2 2]] lu drop * lq drop * qr >>' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == *'LU DROP * LQ DROP * QR'* ]]
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval size") == '{ 2 2 }' ]]
echo '<< [[1 0][0 2]] dup svl drop svd >>' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == *'DUP SVL DROP SVD'* ]]
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval") == '[2 1]' ]]
echo '<< [[2 3][0 6]] schur egv drop drop egvl >>' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == *'SCHUR EGV DROP DROP EGVL'* ]]
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval") == '[1 1]' ]]
for literal in '[1/3]' '[[1][2 3]]'; do
    echo "<< $literal >>" > "$native"
    if "$cli" --export-hp48 "$native" 2>/dev/null; then exit 1; fi
done
echo '<< (3,4) conj c->r r->c dup re swap im - >>' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $("$cli" --import-hp48 "$transfer") == '« (3,4) conj c→r r→c dup re swap im - »' ]]
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval") == 7 ]]
printf '%s\n' '<< -> n << n square >> >> power sto 7 power' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == '%%HP: T(3)A(D)F(.);'*'\171'*'\141 n'*'n SQ'*"'power' STO"* ]]
[[ $("$cli" "$("$cli" --import-hp48 "$transfer") eval") == 49 ]]
ascii='<< -> n << n 1 ->list list-> drop ->str str-> 1 != 1 <= 0 >= >> >>'
unicode='« → n « n 1 →list list→ drop →str str→ 1 ≠ 1 ≤ 0 ≥ » »'
[[ $("$cli" "2 $ascii eval") == 1 && $("$cli" "2 $unicode eval") == 1 ]]
echo "$ascii" > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
echo "$unicode" > "$native"
[[ $("$cli" --export-hp48 "$native") == "$(cat "$transfer")" ]]
[[ $("$cli" --import-hp48 "$transfer") == "$unicode" ]]
printf '%s\n' '%%HP: T(3)A(D)F(.);' '\<< "DUP  #  SQ" DUP + \>>' > "$transfer"
[[ $("$cli" --import-hp48 "$transfer") == '« "DUP  #  SQ" dup + »' ]]
printf '%s\n' '« pi 4 sqrt + »' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == *'\171 \135 4 \131 + \187' ]]
[[ $("$cli" --import-hp48 "$transfer") == '« pi 4 sqrt + »' ]]
# HP 48G Advanced User's Reference 3-154–156. INPUT names are list-local.
[[ $("$cli" '2 v sto 3 alg sto 4 alpha sto v alg + alpha +') == 9 ]]
printf '%s\n' '« → v « "Move?" { alg α v "12" { -1 2 } } input v » »' > "$native"
"$cli" --export-hp48 "$native" > "$transfer"
[[ $(cat "$transfer") == *'\141 v '*'{ ALG \140 V "12" { -1 2 } } INPUT v '* ]]
[[ $("$cli" --import-hp48 "$transfer") == "$(cat "$native")" ]]
[[ $("$cli" '2 fun sto 3 rpn sto fun rpn +') == 5 ]]
for flag in fun rpn obj; do
    printf '"Formula?" { %s v } input\n' "$flag" > "$native"
    if "$cli" --export-hp48 "$native" >/dev/null 2>&1; then exit 1; fi
done
if snapshot=$("$cli" --json '"Move?" { v } input'); then exit 1; fi
[[ $snapshot == *'"error":"Program prompts require an interactive terminal"'*'"rows":["\"Move?\"","{ v }"]'* ]]
# Generate nested portable objects with a repeatable mix of escaped characters.
seed=4829107
symbols=('π' '√' '≤' '≥' '≠' '→' 'é' 'ÿ')
for depth in {1..16}; do
    body='1 "'
    for ((j=0; j<depth; j++)); do
        seed=$(((1664525 * seed + 1013904223) % 4294967296))
        body+=${symbols[seed >> 29]}
    done
    body+='"'
    for ((j=0; j<depth; j++)); do body="{ $body }"; done
    printf '« %s »\n' "$body" > "$native"
    "$cli" --export-hp48 "$native" > "$transfer"
    [[ $("$cli" --import-hp48 "$transfer") == "« $body »" ]]
done
for escape in '\\' '\031' '\127' '\160' '\256' '\0x1' '\01'; do
    printf '%s\n' '%%HP: T(3)A(D)F(.);' "« \"$escape\" »" > "$transfer"
    if "$cli" --import-hp48 "$transfer" > "$native" 2>/dev/null; then exit 1; fi
    [[ ! -s $native ]]
done
for game in "$examples"/*.rpn; do
    "$cli" --export-hp48 "$game" > "$transfer"
    "$cli" --import-hp48 "$transfer" > "$native"
    [[ $("$cli" --export-hp48 "$native") == "$(cat "$transfer")" ]]
done
for bad in '1 undo' '« 1' '« /results »' '« "😀" »' '« 1/2 »'; do
    echo "$bad" > "$native"
    if "$cli" --export-hp48 "$native" 2>/dev/null; then exit 1; fi
done
for bad in "« 'dup' STO »" "« 'DUP' STO »" "« 'A' STO »" '%%HP: T(2)A(D)F(.);' '« DUP' '%%HP: T(3)A(D)F(.);\999'; do
    echo "$bad" > "$transfer"
    if "$cli" --import-hp48 "$transfer" 2>/dev/null; then exit 1; fi
done
# Rock, Paper, Scissors, Lizard, Spock. Check all ordered pairs.
sed '$d' "$examples/rps.rpn" > "$XDG_STATE_HOME/rps.rpn"
cp "$XDG_STATE_HOME/rps.rpn" "$XDG_STATE_HOME/pairs.rpn"
cp "$XDG_STATE_HOME/rps.rpn" "$XDG_STATE_HOME/rule.rpn"
echo '3 4 rpRule' >> "$XDG_STATE_HOME/rule.rpn"
[[ $("$cli" -f "$XDG_STATE_HOME/rule.rpn") == '"Scissors behead Lizard"' ]]
echo '« 1 5 for human 1 5 for rival human rival rpResult next next » eval 25 →list' >> "$XDG_STATE_HOME/pairs.rpn"
[[ $("$cli" -f "$XDG_STATE_HOME/pairs.rpn") == '{ 0 -1 1 1 -1 1 0 -1 -1 1 -1 1 0 1 -1 -1 1 -1 0 1 1 -1 1 -1 0 }' ]]
# Exercise scoring independent of the randomly dealt hands.
sed '$d' "$examples/blackjack.rpn" > "$XDG_STATE_HOME/deal.rpn"
printf '%s\n' '11 1 bjTotal 12 1 bjTotal -' >> "$XDG_STATE_HOME/deal.rpn"
[[ $("$cli" -f "$XDG_STATE_HOME/deal.rpn") == 9 ]]
printf '%s\n' '21 21 1 1 bjResult' >> "$XDG_STATE_HOME/deal.rpn"
[[ $("$cli" -f "$XDG_STATE_HOME/deal.rpn") == '"Push: two blackjacks"' ]]
printf '%s\n' '21 21 0 1 bjResult' >> "$XDG_STATE_HOME/deal.rpn"
[[ $("$cli" -f "$XDG_STATE_HOME/deal.rpn") == '"Dealer blackjack"' ]]
# HP 48G Advanced User's Reference 3-128, 3-169, 3-234, 3-245, 3-310, 3-395.
[[ $("$cli" '{7 4 9} 2 get') == 4 ]]
[[ $("$cli" '{7 4 9} {2} 8 put') == '{ 7 8 9 }' ]]
[[ $("$cli" '{7 {8 9}} size') == 2 ]]
[[ $("$cli" '{7 4 7} 4 pos') == 2 ]]
[[ $("$cli" '{7 4 7} 7 pos') == 1 ]]
[[ $("$cli" '{7 4 7} 9 pos') == 0 ]]
[[ $("$cli" '7 4 9 3 ->list') == '{ 7 4 9 }' ]]
[[ $("$cli" '{7 4 9} list-> stack') == $'  4  7\n  3  4\nY 2  9\nX 1  3' ]]
[[ $("$cli" '0 →list list→') == 0 ]]
[[ $("$cli" '0 ->list') == '{ }' ]]
[[ $("$cli" '{1 2} {3 4} +') == '{ 1 2 3 4 }' ]]
[[ $("$cli" '1 {2} + "end" +') == '{ 1 2 "end" }' ]]
[[ $("$cli" '{1 {2}} enter same') == 1 ]]
[[ $("$cli" '{1 {2}} {2} pos') == 2 ]]
[[ $("$cli" '"a😀b" size') == 3 ]]
[[ $("$cli" '"a😀b" "b" pos') == 3 ]]
[[ $("$cli" '"a😀b" "x" pos') == 0 ]]
[[ $("$cli" '7 size') == 1 ]]
[[ $("$cli" '{ 1 "a  } {" {2} } ->str str-> 2 get') == '"a  } {"' ]]
[[ $("$cli" '{« → n « n 3 - » »} 1 get 8 swap eval') == 5 ]]
[[ $("$cli" '{1/3 #1h 2_m} list→ →list') == '{ 1/3 #1d 2_m }' ]]
[[ $("$cli" "{0 0} board sto 'board' 2 7 put 'board' 2 get") == 7 ]]
[[ $("$cli" "<< -> board << 'board' 2 8 put 'board' 2 get >> >> change sto {0 0} change") == 8 ]]
[[ $("$cli" '<< { 0 0 } 1 9 put >> fill sto fill') == '{ 9 0 }' ]]
# Commands reserve only their exact spellings, even with optional name quotes.
for name in CLLCD DISP FREEZE INPUT MSGBOX KEY WAIT GET PUT SIZE POS Pos GeT; do
    [[ $("$cli" "42 '$name' sto $name rcl") == 42 ]]
    [[ $("$cli" "<< -> $name << $name 1 + >> >> inc sto 2 inc") == 3 ]]
done
for op in CLLCD DISP FREEZE INPUT MSGBOX KEY WAIT GET PUT SIZE POS '→STR' 'STR→' '→LIST' 'LIST→'; do
    if "$cli" help "$op" 2>/dev/null; then exit 1; fi
    if "$cli" "$op" </dev/null 2>/dev/null; then exit 1; fi
done
[[ $("$cli" --json '{1 2} board sto board rcl') == *'"rows":["{ 1 2 }"]'*'"variables":{"board":"{ 1 2 }"}'* ]]
printf '%s\n' '{1 # comment' '  { "a # b" 3 }' '} 2 get 1 get' > "$XDG_STATE_HOME/list.rpn"
[[ $("$cli" -f "$XDG_STATE_HOME/list.rpn") == '"a # b"' ]]
for op in get put size pos '->list' '→list' 'list→' 'list->'; do
    "$cli" help "$op" >/dev/null
    for name in "$op" "'$op'"; do
        if "$cli" "1 $name sto" 2>/dev/null; then exit 1; fi
    done
done
for expr in '1 1 get' '1 2 pos' '2_m size' "'missing' 1 get" "'x+1' 1 get" '{1} 0 2 put'; do
    if "$cli" "$expr" 2>/dev/null; then exit 1; fi
done
# Compare complete output, including the final line ending.
"$cli" --list-sessions | diff -u <(printf '(unnamed)\n') -
[[ $("$cli" --list-sessions --json) == '{"default_session":null,"sessions":[null]}' ]]
if "$cli" --list-sessions extra 2>/dev/null; then exit 1; fi
mkdir -p "$XDG_CONFIG_HOME/omarpn-cli"
printf 'default_session = work\n' > "$XDG_CONFIG_HOME/omarpn-cli/config"
[[ $("$cli" --list-sessions) == $'(unnamed)\nwork (default, not saved)' ]]
[[ $("$cli" --json --list-sessions) == '{"default_session":"work","sessions":[null]}' ]]
[[ $("$cli" --list-sessions --no-config) == '(unnamed)' ]]
: > "$XDG_CONFIG_HOME/omarpn-cli/config"
for name in '' .. ../outside /tmp/escape 'two words' --fresh; do
    if "$cli" --session "$name" </dev/null 2>/dev/null; then exit 1; fi
done
if "$cli" --session work 10 </dev/null 2>/dev/null; then exit 1; fi
if "$cli" --session work </dev/null 2>/dev/null; then exit 1; fi
[[ ! -e $XDG_STATE_HOME/omarpn-cli/sessions ]]
[[ $("$cli" help) == *'start … next'*'help [command]'* ]]
[[ $("$cli" help sqrt) == *'49 sqrt → 7'* ]]
[[ $("$cli" --help root) == *'y x root'*'27 3 root → 3'* ]]
[[ $("$cli" -h pick) == *'3 pick → 10 20 30 10'* ]]
[[ $("$cli" 'help stoF') == *'register F'* ]]
if error=$("$cli" help bogus 2>&1); then exit 1; fi
[[ $error == *'Unknown help topic: bogus'* ]]
[[ $("$cli" "5 'radius' sto 'radius' rcl square pi *") == 78.53981634 ]]
[[ $("$cli" 5 radius sto vars) == 'radius = 5' ]]
[[ $("$cli" --json 5 radius sto) == *'"variables":{"radius":"5"}'* ]]
[[ $("$cli" '10 4 / lastx *') == 10 ]]
[[ $("$cli" help lastx) == *'10 4 / lastx → 2.5 4'* ]]
[[ $("$cli" '10 4 / lastarg -') == 6 ]]
[[ $("$cli" help lastarg) == *'10 4 / lastarg → 2.5 10 4'* ]]
[[ $("$cli" --json 80 25 % lastarg) == *'"rows":["80","20","80","25"]'* ]]
for name in for start next step while repeat do until if iferr case same define then else end result stack regs status lastx lastarg pick mean median "'median'" var nsig clsig stosig rclsig "'stosig'" "'rclsig'" minsig psdev pi e tau phi euler sin A F bad-name "'sin'" "'A'" "'vars'" "'sto'"; do
    if error=$("$cli" 5 "$name" sto 2>&1); then exit 1; fi
    [[ $error == *'Invalid variable name'* ]]
done
[[ $("$cli" '<< -> a b << if a b > then a else b end >> >> larger sto 9 3 larger') == 9 ]]
[[ $("$cli" '<< if 0 then 1 0 / else 4 end >> choose sto choose') == 4 ]]
[[ $("$cli" '1/2 0.5 ==') == 1 ]]
[[ $("$cli" '1/2 0.5 same') == 0 ]]
[[ $("$cli" '<< 0 inv >> bad sto « 0 inv » other sto bad rcl other rcl same') == 1 ]]
[[ $("$cli" '<< if same then 7 else 8 end >> compareIt sto 3 3 compareIt') == 7 ]]
[[ $("$cli" "'cube(x)=x^3' define 3 cube") == 27 ]]
[[ $("$cli" "'diff(a,b) = a - b' define 10 3 diff") == 7 ]]
[[ $("$cli" "'cube(x)=x^3' define 'cube(2)+1' eval") == 9 ]]
[[ $("$cli" "2 x sto 'x^2 + 3*x - 1' eval") == 9 ]]
[[ $("$cli" "'2^3^2' eval") == 512 ]]
[[ $("$cli" "'-2^2+2^-2' eval") == -3.75 ]]
[[ $("$cli" "'root(81,4)+mod(7,3)' eval") == 4 ]]
[[ $("$cli" "rad 'sin(pi/2)' eval") == 1 ]]
[[ $("$cli" "'constant()=+2.5e1' define 'constant()' eval") == 25 ]]
[[ $("$cli" "3 x sto 'cube(x)=x^3' define 2 cube x rcl +") == 11 ]]
[[ $("$cli" "'cube(x)=x^3' define << cube 1 + >> incCube sto 2 incCube") == 9 ]]
[[ $("$cli" "<< -> x << 'x + 1' eval >> >> inc sto 4 inc") == 5 ]]
[[ $("$cli" "'cube(x)=x^3' define cube rcl") == "'cube(x)=x^3'" ]]
[[ $("$cli" "'recip(x)=1/x' define << iferr recip then drop 42 end >> safe sto 0 safe") == 42 ]]
[[ $("$cli" --json "'cube(x)=x^3' define 3 cube") == *'"rows":["27"]'*"\"variables\":{\"cube\":\"'cube(x)=x^3'\"}"* ]]
[[ $("$cli" help define) == *"'cube(x)=x^3' define"* ]]
[[ $("$cli" help eval) == *"'2+3*4' eval"* ]]
[[ $("$cli" help same) == *'1/2 0.5 same → 0'* ]]
[[ $("$cli" '0.3333333333333333333333333333333333333333333333333333333333333333 1/3 <') == 1 ]]
[[ $("$cli" '1_m 2_m !=') == 1 ]]
[[ $("$cli" '1 1 ≠') == 0 ]]
[[ $("$cli" '3 3 ≤') == 1 ]]
[[ $("$cli" '3 4 ≥') == 0 ]]
[[ $("$cli" '4 3 <=') == 0 ]]
[[ $("$cli" '4 4 >=') == 1 ]]
[[ $("$cli" '<< 0 1 5 for i i + next >> total sto total') == 15 ]]
[[ $("$cli" '<< 5 2 for i i next >> once sto once') == 5 ]]
[[ $("$cli" '<< while enter 0 > repeat 1 - end >> down sto 3 down') == 0 ]]
[[ $("$cli" '<< while 0 repeat 0 inv end >> skip sto 9 skip') == 9 ]]
[[ $("$cli" '<< 0 5 1 for i i + -2 step >> odds sto odds') == 9 ]]
[[ $("$cli" '<< 1 6 for i i 2 step >> odds sto odds') == 5 ]]
[[ $("$cli" '<< 1 6 for i i -1 step >> once sto once') == 1 ]]
[[ $("$cli" help step) == *'for'*'step'* ]]
[[ $("$cli" '<< 1 1 3 start 2 * next >> tripleDouble sto tripleDouble') == 8 ]]
[[ $("$cli" '<< 0 5 2 start 1 + next >> once sto once') == 1 ]]
if "$cli" help START 2>/dev/null; then exit 1; fi
if "$cli" '<< 1 2 START 3 NEXT >> oldLoop sto oldLoop' 2>/dev/null; then exit 1; fi
[[ $("$cli" '<< 1 2 start 3 next >> example sto example rcl') == '<< 1 2 start 3 next >>' ]]
[[ $("$cli" help start) == *'start'*'next'*'increment step'* ]]
[[ $("$cli" '<< 1 5 1 start 2 * -2 step >> powers sto powers') == 8 ]]
[[ $("$cli" '<< 0 1 6 start 1 + 2 step >> countIt sto countIt') == 3 ]]
[[ $("$cli" help next) == *'for'*'next'* ]]
[[ $("$cli" '<< do 1 + until enter 3 >= end >> up sto 0 up') == 3 ]]
[[ $("$cli" '<< do 1 + until enter 3 >= end >> up sto 5 up') == 6 ]]
[[ $("$cli" '<< iferr inv then drop 0 end >> safeInv sto 0 safeInv') == 0 ]]
[[ $("$cli" '<< iferr inv then drop 0 else 2 * end >> twiceInv sto 4 twiceInv') == 0.5 ]]
[[ $("$cli" '<< case enter 0 < then neg end end >> positive sto -3 positive') == 3 ]]
[[ $("$cli" "-7 sign") == -1 ]]
[[ $("$cli" "0 sign") == 0 ]]
[[ $("$cli" "3 neg") == -3 ]]
[[ $("$cli" "'neg(3)+sign(-4)' eval") == -4 ]]
[[ $("$cli" "1 3 / toq neg sign") == -1 ]]
[[ $("$cli" '<< case 0 then 1 end 2 then 3 end 4 end >> choose sto choose') == 3 ]]
[[ $("$cli" help case) == *'case test then'*'default'* ]]
[[ $("$cli" help iferr) == *'iferr … then … [else …] end'* ]]
[[ $("$cli" help until) == *'do … until … end'* ]]
[[ $("$cli" help repeat) == *'while'*'repeat'* ]]
if error=$("$cli" --json '<< while 1 repeat end >> spin sto 42 spin'); then exit 1; fi
[[ $error == *'Program limit exceeded'* && $error == *'"rows":["42"]'* ]]
[[ $("$cli" help then) == *'if'*'else'* ]]
if "$cli" '3_m 4_s <' 2>/dev/null; then exit 1; fi
if "$cli" '#1 1 ==' 2>/dev/null; then exit 1; fi
[[ $("$cli" "« 3 ^ » 'cube' sto 3 cube") == 27 ]]
[[ $("$cli" '« → a b « a b - » » diff sto 10 4 diff') == 6 ]]
[[ $("$cli" '<< → a « a square » >> sqTest sto 4 sqTest rcl eval') == 16 ]]
if "$cli" '« → a « a » bad sto' 2>/dev/null; then exit 1; fi
[[ $("$cli" "<< 3 ^ >> 'cube' sto 3 cube 4 square +") == 43 ]]
[[ $("$cli" "<< -> a b << a square b square + sqrt >> >> 'hypot' sto 3 4 hypot") == 5 ]]
[[ $("$cli" '<< -> a b << a b - >> >> diff sto 10 4 diff') == 6 ]]
[[ $("$cli" '<< -> a << a 2 * >> >> twice sto 10 twice') == 20 ]]
[[ $("$cli" '<< -> a << a >> >> id sto id rcl') == '<< -> a << a >> >>' ]]
if error=$("$cli" '<< -> a b << a b + >> >> sum2 sto 1 sum2' 2>&1); then exit 1; fi
[[ $error == *'Not enough arguments'* ]]
[[ $("$cli" "<< 3 ^ >> cube sto 3 'cube' rcl eval") == 27 ]]
[[ $("$cli" '<< square >> sqTest sto << sqTest rcl eval 1 + >> f sto 4 f') == 17 ]]
[[ $("$cli" help eval) == *'1/8 eval → 0.125'*'cube rcl eval → 27'* ]]
[[ $("$cli" '<< 3 ^ >> cube sto cube rcl') == '<< 3 ^ >>' ]]
[[ $("$cli" '<< + 2 / >> avg sto 10 20 avg') == 15 ]]
[[ $("$cli" '<< scale rcl * >> times sto 3 scale sto 4 times') == 12 ]]
[[ $("$cli" '<< 2 * >> twice sto vars') == 'twice = << 2 * >>' ]]
for bad in '<< 2' '<< 2 >> >>' '<< 2 >> pi sto' "<< 2 >> 'sqrt' sto" '<< 2 >> A sto' '<< 2 >> /history sto'; do
    if "$cli" "$bad" 2>/dev/null; then exit 1; fi
done
if error=$("$cli" --json '<< 1 0 / >> bad sto 9 bad'); then exit 1; fi
[[ $error == *'"rows":["9"]'* && $error == *'Division by zero'* ]]
[[ $("$cli" 3/4 2/3 +) == 17/12 ]]
[[ $("$cli" 1/3 1/3 + 1/3 +) == 1 ]]
[[ $("$cli" 0.125 toq) == 1/8 ]]
[[ $("$cli" pi 2 / toqpi) == π/2 ]]
[[ $("$cli" 1/8 eval) == 0.125 ]]
if error=$("$cli" --json 3/4 1/0); then exit 1; fi
[[ $error == *'"rows":["3/4"]'* && $error == *'Division by zero'* ]]
# HP 48G Advanced User's Reference 3-363–366.
for op in utpn utpt utpc utpf; do
    "$cli" help "$op" >/dev/null
    for name in "$op" "'$op'"; do
        if "$cli" "1 $name sto" 2>/dev/null; then exit 1; fi
    done
done
[[ $("$cli" '2 4 4 utpn') == 0.1586552539 ]]
[[ $("$cli" '2 2 utpc') == 0.3678794412 ]]
[[ $("$cli" '1 1 utpt') == 0.25 ]]
[[ $("$cli" '2 4 2 utpf') == 0.25 ]]
[[ $("$cli" --json '8 2 4 2 << utpf >> eval lastarg') == *'"rows":["8","0.25","2","4","2"]'* ]]
# HP 48G Advanced User's Reference 3-37 and 3-177.
for op in expfit logfit pwrfit bestfit; do
    "$cli" help "$op" >/dev/null
    for name in "$op" "'$op'"; do
        if "$cli" "1 $name sto" 2>/dev/null; then exit 1; fi
    done
done
[[ $("$cli" '[[1 2][2 5][4 8]] stosig logfit 8 predy') == 11 ]]
[[ $("$cli" '[[0 3][1 6][2 12]] stosig expfit 3 predy') == 24 ]]
[[ $("$cli" '[[1 3][2 12][3 27]] stosig pwrfit lr stack') == $'Y 2  3\nX 1  2' ]]
[[ $("$cli" '[[1 3][2 12][3 27]] stosig bestfit 4 predy') == 48 ]]
[[ $("$cli" '[[1 4][2 2][3 1]] stosig bestfit status') == *'Fit model = expfit' ]]
[[ $("$cli" '[[1 3][2 12][3 27]] stosig << bestfit 48 predx >> eval') == 4 ]]
[[ $("$cli" '[[1 3][2 12][3 27]] stosig bestfit undo status') == *'Fit model = linfit' ]]
# HP 48G User's Guide H-12 and H-18. Predictions refit without prior LR.
for op in linfit lr predx predy; do
    "$cli" help "$op" >/dev/null
    for name in "$op" "'$op'"; do
        if "$cli" "1 $name sto" 2>/dev/null; then exit 1; fi
    done
done
[[ $("$cli" '[[1 3][2 5]] stosig linfit lr stack') == $'Y 2  1\nX 1  2' ]]
[[ $("$cli" '[[1 3][2 5]] stosig 4 predy') == 9 ]]
[[ $("$cli" '[[1 3][2 5]] stosig 9 predx') == 4 ]]
[[ $("$cli" '[[1 65][2 70][3 75][4 85][5 90]] stosig 1 2 colsig linfit lr stack') == $'Y 2  57.5\nX 1  6.5' ]]
[[ $("$cli" '[[1 3][2 5]] stosig << linfit lr drop drop 4 predy >> eval') == 9 ]]
[[ $("$cli" '[[1 3][2 3]] stosig << iferr 5 predx then 8 predy end >> eval') == 3 ]]
# HP 48G User's Guide H-4. Select columns before entry or after STOΣ.
for op in colsig xcol ycol corr cov; do
    "$cli" help "$op" >/dev/null
    for name in "$op" "'$op'"; do
        if "$cli" "1 $name sto" 2>/dev/null; then exit 1; fi
    done
done
[[ $("$cli" '3 1 colsig [[1 2 3][2 4 7]] stosig cov') == 2 ]]
[[ $("$cli" '[[1 2 3][2 4 7]] stosig 3 xcol cov') == 4 ]]
[[ $("$cli" '[[1 2 3][2 4 7]] stosig 3 ycol cov') == 2 ]]
[[ $("$cli" '[[1 4][2 2][3 0]] stosig corr') == -1 ]]
[[ $("$cli" '[[1 4][2 2][3 0]] stosig cov') == -2 ]]
[[ $("$cli" '[[1 2][2 4]] stosig << iferr 0 xcol then cov end >> eval') == 1 ]]
# HP 48G User's Guide H-13. Median is an OmaRPN extension.
[[ $("$cli" '[[1 65][3 75]] stosig mean') == '[2 70]' ]]
[[ $("$cli" '[[3 10][1 30]] stosig median') == '[2 20]' ]]
[[ $("$cli" '3 sig+ 1 sig+ 7 sig+ median') == 3 ]]
[[ $("$cli" '[[3 10][1 30]] stosig << median >> eval drop sig-') == '[1 30]' ]]
# At 64 significant digits the exact median lies halfway between integers.
# The lower even neighbor wins for 0.5 and the upper even neighbor for 1.5.
prefix=1$(printf '%062d' 0)
[[ $("$cli" "[[0 0][1 2${prefix:1}1]] stosig cov ${prefix}0 -") == 0 ]]
[[ $("$cli" "[[${prefix}0][${prefix}1]] stosig median ${prefix}0 -") == 0 ]]
[[ $("$cli" "[[${prefix}1][${prefix}2]] stosig median ${prefix}2 -") == 0 ]]
[[ $("$cli" help median) == *'OmaRPN extension'* ]]
# HP 48G User's Guide G-36, G-46 and H-39.
[[ $("$cli" '[[1 65][2 70]] stosig [3 75] sig+ rclsig') == '[[1 65][2 70][3 75]]' ]]
[[ $("$cli" '[[1 2]] stosig [[1 2]] stosig nsig') == 1 ]]
[[ $("$cli" '[[1 2]] stosig rclsig {1 1} 9 put drop rclsig') == '[[1 2]]' ]]
[[ $("$cli" '[1 2] sig+ [[3 4][5 6]] sig+ sig-') == '[5 6]' ]]
[[ $("$cli" '10 sig+ rclsig') == '[[10]]' ]]
[[ $("$cli" '[[1 2]] stosig << iferr [3] sig+ then rclsig end >> eval') == '[[1 2]]' ]]
for op in stosig rclsig; do "$cli" help "$op" >/dev/null; done
[[ $("$cli" '10 sig+ 20 sig+ 30 sig+ sdev') == 10 ]]
[[ $("$cli" '10 sig+ 20 sig+ sig-') == 20 ]]
[[ $("$cli" '10 sig+ clsig nsig') == 0 ]]
if error=$("$cli" --json 5 sig+ 7 var); then exit 1; fi
[[ $error == *'"observations":1'* && $error == *'"rows":["7"]'* ]]
[[ $("$cli" 100_km 1_mi convert) == 62.13711922_mi ]]
[[ $("$cli" 1_hr 1_s convert) == 3600_s ]]
[[ $("$cli" 32_degF 1_degC convert) == 0_degC ]]
[[ $("$cli" 32_°F 1_°C convert) == 0_degC ]]
[[ $("$cli" --full 0_°C 1_°F convert) == 32_degF ]]
[[ $("$cli" --json 32_°F) == *'"rows":["32_degF"]'* ]]
[[ $("$cli" '« 1_°C convert » celsius sto celsius rcl') == '<< 1_degC convert >>' ]]
[[ $("$cli" 1_N ubase) == '1_kg*m/s^2' ]]
[[ $("$cli" 2_ft 3_in +) == 27_in ]]
if error=$("$cli" --json 2_m 1_s convert); then exit 1; fi
[[ $error == *'"rows":["2_m","1_s"]'* && $error == *'Incompatible units'* ]]
[[ $("$cli" --json 10 20 30 3 pick) == *'"rows":["10","20","30","10"]'* ]]
[[ $("$cli" 10 20 1 pick) == 20 ]]
[[ $("$cli" 10 20 2 pick) == 10 ]]
if error=$("$cli" --json 10 2 pick); then exit 1; fi
[[ $error == *'"rows":["10","2"]'* && $error == *'Invalid stack level'* ]]
[[ $("$cli" stack) == 'Empty stack' ]]
[[ $("$cli" 10 20 30 stack) == $'  3  10\nY 2  20\nX 1  30' ]]
[[ $("$cli" --full 1.234567890123456 2 stack) == $'Y 2  1.234567890123456\nX 1  2' ]]
stack=$("$cli" {1..100} stack)
[[ $stack == $'100  1\n 99  2\n'*$'\n 10  91\n  9  92\n'*$'\nY 2  99\nX 1  100' ]]
[[ $("$cli" 7 stoA 1/3_m stoF regs) == $'A = 7\nB = 0\nC = 0\nD = 0\nE = 0\nF = 1/3_m' ]]
[[ $("$cli" --full 1.234567890123456 stoB regs) == *'B = 1.234567890123456'* ]]
[[ $("$cli" --json 42 stoA regs) == *'"registers":{"A":"42"'* ]]
[[ $("$cli" 17 mem sto mem rcl) == 17 ]]
[[ $("$cli" 8 stws rad hex 7 sig+ 1 status) == $'Angle = RAD\nBase = HEX\nWord size (bits) = 8\nSignificant digits = 10\nStack depth = 1\nObservations = 1\nFit model = linfit' ]]
[[ $(printf '5 stoC\nregs\n' | "$cli") == *'C = 5'* ]]
[[ $("$cli" 12 5 -) == 7 ]]
[[ $("$cli" '12 3 /') == 4 ]]
[[ $("$cli" 2 3 ^) == 8 ]]
if error=$("$cli" --json 5 '!'); then exit 1; fi
[[ $error == *'"rows":["5"]'* ]]
[[ $("$cli" --full euler) == 2.718281828459045235360287471352662497757247093699959574966967628 ]]
if "$cli" e >/dev/null 2>&1; then exit 1; fi
[[ $("$cli" --keys 1 e 3 enter) == *'"rows":["1000"]'* ]]
[[ $("$cli" 42 stoE E) == 42 ]]
[[ $("$cli" grad 100 sin) == 1 ]]
[[ $("$cli" grad 99.999999999999 tan) == 6.366197724e13 ]]
[[ $("$cli" rad 90_° sin) == 1 ]]
[[ $("$cli" grad status) == 'Angle = GRAD'* ]]
[[ $("$cli" rad tau sin) == 0 ]]
[[ $("$cli" phi) == 1.618033989 ]]
[[ $("$cli" 0 fact) == 1 ]]
[[ $("$cli" 5 fact) == 120 ]]
if error=$("$cli" --json 1.5 fact); then exit 1; fi
[[ $error == *'"rows":["1.5"]'* && $error == *'Factorial needs an integer'* ]]
[[ $("$cli" 27 3 root) == 3 ]]
[[ $("$cli" -2.5 1e2 '*') == -250 ]]
[[ $(printf '3 square\n4 square\n+ sqrt\n' | "$cli") == 5 ]]
[[ $("$cli" --full 1 3 /) == 0.3333333333333333333333333333333333333333333333333333333333333333 ]]
[[ $("$cli" --json 12 3 /) == *'"rows":["4"]'* ]]
if error=$("$cli" 1 0 / 2 2>&1); then exit 1; fi
[[ $error == '/: Division by zero' ]]
if error=$("$cli" --json 1 0 /); then exit 1; fi
[[ $error == *'"rows":["1","0"]'* ]]
snapshots=$(printf 'paste 5\nenter\n+\n' | "$cli" --keys)
[[ $(wc -l <<< "$snapshots") == 3 && $snapshots == *'"rows":["10"]'* ]]

# Script files share one isolated stack across lines.
script_file="$XDG_STATE_HOME/test script.rpn"
[[ $("$cli" -f 5 -v) == "$("$cli" --version)" ]]
[[ $("$cli" -- -7 3 -) == -10 ]]
[[ $("$cli" 5 -- 7) == 7 ]]
[[ $("$cli" 5 -- 7 stack) == $'Y 2  5\nX 1  7' ]]
[[ $("$cli" 5 -- 7 +) == 12 ]]
[[ $("$cli" 3 4 + --json) == *'"rows":["7"]'* ]]
[[ $("$cli" --keys -- 3 enter 4 +) == "$("$cli" --keys 3 enter 4 +)" ]]
for flag in --version -v --json --fresh --no-config --help; do
    if error=$("$cli" -- "$flag" 2>&1); then exit 1; fi
    [[ $error == "$flag:"* ]]
    if error=$("$cli" -f "$script_file" -- "$flag" 2>&1); then exit 1; fi
    [[ $error == "$script_file: Argument 1:"* ]]
done
if "$cli" --full --json 42 2>/dev/null; then exit 1; fi
if "$cli" --session a --session b 2>/dev/null; then exit 1; fi
if error=$("$cli" --bogus 2>&1); then exit 1; fi
[[ $error == *'Invalid option: --bogus'* ]]
printf '<< 1_°C convert >> celsius sto\n212_°F celsius\n' > "$script_file"
[[ $("$cli" -f "$script_file") == 100_degC ]]
printf '#!/usr/bin/env -S omarpn-cli -f\n# Hypotenuse\n\n3 square\n4 square # second side\n+ sqrt\n' > "$script_file"
[[ $("$cli" --file "$script_file") == 5 ]]
[[ $("$cli" -f "$script_file" --json) == *'"rows":["5"]'* ]]
printf 'square swap square + sqrt\n' > "$script_file"
[[ $("$cli" -f "$script_file" 3 4) == 5 ]]
[[ $("$cli" --file "$script_file" 5 12 --json) == *'"rows":["13"]'* ]]
printf '%s\n' '-' > "$script_file"
[[ $("$cli" -f "$script_file" -7 3) == -10 ]]
[[ $("$cli" --no-color -f "$script_file" -- -7 3) == -10 ]]
[[ $("$cli" -f "$script_file" 1/2 1/3) == 1/6 ]]
[[ $("$cli" -f "$script_file" 5_m 2_m) == 3_m ]]
[[ $("$cli" --full -f "$script_file" 1.00000000000000000001 1) == "$("$cli" --full 1e-20)" ]]
printf 'stack\n' > "$script_file"
[[ $("$cli" -f "$script_file" '[1 2]' '"two words"') == $'Y 2  [1 2]\nX 1  "two words"' ]]
[[ $("$cli" -f "$script_file" '(3,4)' '#FFh') == $'Y 2  (3,4)\nX 1  #255d' ]]
# Invalid arguments must fail before the script can clear the initial stack.
printf 'clear 99\n' > "$script_file"
for bad in '' 'clear' '1 2 +' '1 2' '[1 2'; do
    if error=$("$cli" --json -f "$script_file" 7 "$bad" 2>"$XDG_STATE_HOME/diagnostic"); then exit 1; fi
    [[ $error == *'"rows":["7"]'* && $(<"$XDG_STATE_HOME/diagnostic") == "$script_file: Argument 2: "* ]]
done
[[ $("$cli" -f "$script_file" {1..100}) == 99 ]]
if error=$("$cli" -f "$script_file" {1..101} 2>&1); then exit 1; fi
[[ $error == "$script_file: Argument 101: Stack full" ]]
printf 'hex #FFh\n#1h -\n10\nstack\n# end\n' > "$script_file"
[[ $("$cli" -f "$script_file") == $'Y 2  #FEh\nX 1  10' ]]
printf '1 3 /\n' > "$script_file"
[[ $("$cli" --full -f "$script_file") == "$("$cli" --full 1 3 /)" ]]
printf '9\n\n# fail here\n0 /\nclear\n' > "$script_file"
if error=$("$cli" -f "$script_file" 2>&1); then exit 1; fi
[[ $error == "$script_file:4: /: Division by zero" ]]
if error=$("$cli" --json --file "$script_file" 2>"$XDG_STATE_HOME/diagnostic"); then exit 1; fi
[[ $error == *'"rows":["9","0"]'* && $(<"$XDG_STATE_HOME/diagnostic") == "$script_file:4: /: Division by zero" ]]
if "$cli" --file 2>/dev/null; then exit 1; fi
if "$cli" -f "$script_file.missing" 2>/dev/null; then exit 1; fi
if "$cli" -f "$script_file" --session work 2>/dev/null; then exit 1; fi
if "$cli" -f "$script_file" 1 2 + 2>/dev/null; then exit 1; fi
[[ ! -e $history_file ]]
if (( BASH_VERSINFO[0] >= 4 )) && command -v timeout >/dev/null &&
    [[ $(script --version 2>/dev/null) == *util-linux* ]]; then
    start_cli_pty() {
        local name=$1
        shift
        # Keep coproc syntax out of the Bash 3 parser. All names are fixed below.
        eval 'coproc '"$name"' { "$@"; }'
    }
    reference=$(printf '/help percent.dis\t\n/help percent.unknown\n/quit\n' |
        XDG_STATE_HOME="$XDG_STATE_HOME/reference" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $reference == *'Price after discount'*'120 1 25 100 / - * → 90'*'Unknown help topic: percent.unknown'* ]]
    [[ $(head -1 "$XDG_STATE_HOME/reference/omarpn-cli/history") == '/help percent.discount' ]]
    ask=$(printf '3 4 +\n/ask\n/as\tprivate !! <<\n' |
        XDG_STATE_HOME="$XDG_STATE_HOME/ask" NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $ask == *$'\033[36m/ask\033[0m'*'Restart without --no-config to configure /ask.'* ]]
    [[ $(cat "$XDG_STATE_HOME/ask/omarpn-cli/history") == '3 4 +' ]]
    llm=$(printf '/config set llm_url http://localhost:11434/v1\n/config set llm_model demo\n/llm sta\t\n/llm us\t\n/llm insp\t on\n/llm inspect off\n/llm invalid\n/quit\n' |
        XDG_CONFIG_HOME="$XDG_STATE_HOME/llm" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-color' /dev/null)
    [[ $llm == *'llm = on'*'llm_consent = auto'*'127.0.0.1:11434/v1'*'No requests yet.'*'scrollback'*'No inspection data'*'/llm status'* ]]
    llm=$(printf '/llm status\n/llm usage\n/llm usage invalid\n/llm retr\tsta\t\n/llm retrieval pro\t\n/llm retrieval ver\t\n/llm retrieval rep\t\n/llm retrieval pru\t\n/llm retrieval prune bad\n/llm retrieval verify bad\n/llm retrieval probe bad\n/llm retrieval test private !! <<\n/llm retrieval test\n/llm inspect on\n/llm inspect invalid\n/llm inspect off\n3 4 +\n/llm invalid\n/quit\n' |
        XDG_STATE_HOME="$XDG_STATE_HOME/llm-history" NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $llm == *$'\033[36m/llm\033[0m'*'llm = off'*'No requests yet.'*'/llm status | usage'* ]]
    [[ $(cat "$XDG_STATE_HOME/llm-history/omarpn-cli/history") == '3 4 +' ]]
    prefs=$(printf '/con\tset CiSi\t16\n/config get precision\n/config set precision 21\n/config reset\nn\n/quit\n' |
        XDG_CONFIG_HOME="$XDG_STATE_HOME/prefs" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-color' /dev/null)
    [[ $prefs == *'precision = 16'*'Invalid setting'*'Reset all preferences?'* ]]
    [[ $(cat "$XDG_STATE_HOME/prefs/omarpn-cli/config") == 'precision = 16' ]]
    [[ $("$cli" "7 'quit' sto << quit rcl >> check sto check") == 7 ]]
    [[ $("$cli" '<< 42 >> quit sto quit') == 42 ]]
    if "$cli" '<< /quit >>' 2>/dev/null; then exit 1; fi
    # Slash commands belong to the prompt. Ordinary RPN names, division and
    # slash-bearing literals remain independent of dispatch and highlighting.
    for name in help history results; do
        [[ $("$cli" "8 '$name' sto $name rcl 2 /") == 4 ]]
        [[ $("$cli" "<< 12 3 / >> $name sto $name") == 4 ]]
    done
    session=$(printf '12 3\n/\n1/3\n1_m/s\n/hist\t\n/res\t\n/he\tsqrt\n/unknown\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/slash" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[1;32m4\033[0m'*$'\033[36m/history\033[0m'*$'\033[36m/results\033[0m'*'49 sqrt → 7'*$'\033[31m/unknown\033[0m'* ]]
    [[ $(cat "$XDG_STATE_HOME/slash/omarpn-cli/history") == $'12 3\n/\n1/3\n1_m/s\n/help sqrt\n/unknown' ]]
    # Exit is a terminal command. Bare quit is an ordinary RPN name.
    for no_color in 1 ""; do
        session=$(printf 'quit\n/quit extra\n7 quit sto\nquit rcl\n/help /qu\t\n/qu\t\n' |
            NO_COLOR="$no_color" XDG_STATE_HOME="$XDG_STATE_HOME/exit-$no_color" \
            OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
        [[ $session == *'Exit the interactive calculator.'* ]]
        if [[ -z $no_color ]]; then
            [[ $session == *$'\033[1;32m7\033[0m'*$'\033[36m/quit\033[0m'* ]]
        else
            [[ $session == *'X 1  7'* && $session != *$'\033[36m'* ]]
        fi
        [[ $(cat "$XDG_STATE_HOME/exit-$no_color/omarpn-cli/history") == $'quit\n/quit extra\n7 quit sto\nquit rcl\n/help /quit' ]]
    done
    # Plain-text assertions need predictable output. Color tests override this locally.
    export NO_COLOR=1
    [[ $(printf '7\n\nstack\n' | "$cli") == 'X 1  7' ]]
    session=$(printf '\n1/3_m\n  \n<<\n/cancel\n\nundo\n/quit\n' |
        XDG_STATE_HOME="$XDG_STATE_HOME/idle" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --no-color' /dev/null)
    [[ $session == *$'Y 2  1/3_m\r\nX 1  1/3_m'* && $session != *'Z 3'* ]]
    [[ $(cat "$XDG_STATE_HOME/idle/omarpn-cli/history") == $'1/3_m\nundo' ]]
    session=$(printf '[[12345 67890 12345 67890][1/3 4 5 6]]\nstack\n/full\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec 'stty cols 22; "$OMARPN_CLI" --fresh --no-config --no-color' /dev/null)
    [[ $session == *$'X 1  [[2 × 4]]\r\n'* ]]
    [[ $session == *$'X 1  Matrix (2 × 4)\r\n              1      2\r\n       1  12345  67890\r\n       2    1/3      4\r\n\r\n              3      4\r\n       1  12345  67890\r\n       2      5      6\r\n'* ]]
    [[ $session == *'X 1  [[12345 67890 12345 67890][1/3 4 5 6]]'* ]]
    session=$(printf '[5 6] [[5 2][2 3]] 5 6 /\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-config --no-color' /dev/null)
    [[ $session == *$'  3  [5 6]\r\nY 2  [[5 2][2 3]]\r\nX 1  0.8333333333\r\n'* ]]
    # Wait until libedit owns Backspace so the terminal driver cannot consume it.
    start_cli_pty ERASE env XDG_STATE_HOME="$XDG_STATE_HOME/backspace" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --no-color' /dev/null
    session=
    erase_prompt() {
        local output
        IFS= read -r -d '>' -t 4 -u "${ERASE[0]}" output
        session+="$output>"
    }
    erase_prompt
    printf '\1777\n' >&"${ERASE[1]}"
    erase_prompt
    printf '89\177\n' >&"${ERASE[1]}"
    erase_prompt
    # Wait for the marker and its erase redraw before timing a fresh press.
    printf 'test\177\177\177\177\177\010\010z\177' >&"${ERASE[1]}"
    IFS= read -r -d z -t 4 -u "${ERASE[0]}" erased
    [[ $erased != *'>'* ]]
    IFS= read -r -N 1 -t 4 -u "${ERASE[0]}" redraw
    sleep 0.85
    for input in $'\177' $'stack\n' $'undo\n' $'\010' $'stack\n'; do
        printf '%s' "$input" >&"${ERASE[1]}"
        erase_prompt
    done
    printf '/quit\n' >&"${ERASE[1]}"
    cat <&"${ERASE[0]}" >/dev/null
    [[ $session == *$'stack\r\nX 1  7\r\n'*$'undo\r\nY 2  7\r\nX 1  8\r\n'*$'stack\r\nX 1  7\r\n'* ]]
    [[ $(cat "$XDG_STATE_HOME/backspace/omarpn-cli/history") == $'7\n8\nstack\nundo\nstack' ]]
    session=$(printf '%s\n' "\"it's  X\" ->st"$'\t' '/quit' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *"X 1  \"it's  X\""* ]]
    session=$(printf '%s\n' '9 << "Ready" 1 disp 7 freeze >> show sto show' '1 +' '/quit' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *$'\r\nReady\r\nRPN> 1 +\r\nX 1  10'* ]]
    session=$(OMARPN_CLI="$cli" TERM=xterm timeout 6 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null <<'EOF'
"Move?" "5" input

"X wins" msgbox

"Name?" "A" input
da
"Literal?" "" input
!1
/history
/quit
EOF
    )
    [[ $session == *$'Move?\r\n> 5\r\nX 1  "5"'*$'X wins\r\nPress Enter to continue\r\n> '* ]]
    [[ $session == *'X 1  "Ada"'*'X 1  "!1"'*'4  "Literal?" "" input'* ]]
    session=$(printf '"Formula?" { fun v ob\t} input\nsqrt[9]\n\001\013Sqrt[25]\neval\n"Formula?" { v obj alg } input eval\nsqrt(81)\n"Sum?" { rpn obj v } input eval\n3 4 +\n/history\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 7 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'Invalid syntax'*"X 1  fun'Sqrt[25]'"*'X 1  5'*'X 1  9'*'X 1  7'*'1  "Formula?" { fun v obj } input'* ]]
    [[ $("$cli" "fun'Sin[Pi / 2]' formula sto formula rcl eval 90 sin +") == 2 ]]
    [[ $("$cli" '7 obj sto obj') == 7 ]]
    session=$(printf '"Formula?" { fun v } input\nsqrt[4]\n\001\013Sqrt[-1]\n"Sum?" { v alg } input\n2+3\n"Stack?" { rpn v } input\n1 0 /\n/history\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 7 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'[FUN] Formula?'*'Invalid syntax'*'X 1  "Sqrt[-1]"'*'[ALG] Sum?'*'X 1  "2+3"'*'[RPN] Stack?'*'X 1  "1 0 /"'* ]]
    [[ $session == *'3  "Stack?" { rpn v } input'*'RPN> /quit'* ]]
    session=$(printf '"Name" { alp\t} input\nAda\n/history\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'X 1  "Ada"'*'"Name" { alpha } input'* ]]
    session=$(printf 'X\nY\nZ\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec \
        '"$OMARPN_CLI" "\"A\" { -2 \"abc\" } input \"B\" { \"abc\" 2 } input \"C\" { { -1 1 } \"abc\" alg alpha } input stack"' /dev/null)
    [[ $session == *'3  "aXc"'*'Y 2  "aYbc"'*'X 1  "Zbc"'* ]]
    session=$(printf '1)\n\001\0131 0 /\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec \
        '"$OMARPN_CLI" "\"Value\" { v } input"' /dev/null)
    [[ $session == *'Invalid syntax'*'Value'*'> 1)'*'"1 0 /"'* ]]
    session=$(printf '8 << rad "Move?" "" input >> ask sto ask\n\0072 +\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'ask: Program cancelled'*'X 1  8'*'X 1  10'* ]]
    printf '%s\n' '<< "Board" 1 disp "Move?" "" input str-> 2 * >> turn sto turn' > "$XDG_STATE_HOME/turn.rpn"
    session=$(printf '4\n' | OMARPN_CLI="$cli" RPN_FILE="$XDG_STATE_HOME/turn.rpn" TERM=dumb timeout 5 script -qec '"$OMARPN_CLI" -f "$RPN_FILE"' /dev/null)
    [[ $session == *$'Board\r\nMove?\r\n> 4\r\n8\r' ]]
    session=$(printf '1hS' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" "0 wait key -1 wait stack"' /dev/null)
    [[ $session == *$'4  82.1\r\n  3  22\r\nY 2  1\r\nX 1  41.4'* ]]
    # HP 48G/GX Pocket Guide pp. 38–39. Ignore CSI, SS3 and unsupported
    # input without treating the final arrow byte as an alpha key.
    session=$(printf '\033[A\033OB@/*. +' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '
        before=$(stty -g)
        "$OMARPN_CLI" "0 wait 0 wait 0 wait 0 wait 0 wait stack" &&
            test "$(stty -g)" = "$before"' /dev/null)
    [[ $session == *$'5  65.1\r\n  4  75.1\r\n  3  93.1\r\nY 2  94.1\r\nX 1  95.1'* ]]
    session=$(printf '0 wait\n\0073 4 +\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'wait: Program cancelled'*'X 1  7'* ]]
    session=$({ printf '0 wait\n\033'; sleep .3; printf '3 4 +\n/quit\n'; } |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'wait: Program cancelled'*'X 1  7'* ]]
    # A real window size enables inline LCD updates, including for --file.
    lcd_session() {
        printf '%s' "$1" | OMARPN_CLI="$cli" TERM="$2" LCD_COLS="$3" RPN_FILE="$XDG_STATE_HOME/lcd.rpn" \
            timeout 5 script -qec 'stty rows 24 cols "$LCD_COLS"; "$OMARPN_CLI" -f "$RPN_FILE"' /dev/null
    }
    cat > "$XDG_STATE_HOME/lcd.rpn" <<'EOF'
<< "First turn" 1 disp 0 wait drop
   cllcd "Next" 2 disp 0.01 wait
   cllcd "Done" 1 disp 7 freeze >> play sto play
EOF
    session=$(lcd_session x xterm 80)
    [[ $session == *'┌────────────────────────┐'*'│ First turn             │'*$'\033[9A\r┌'*'│ Next                   │'*$'\033[9A\r┌'*'│ Done                   │'* ]]
    [[ $session != *$'\033[36m'* && $session != *$'\033[2J'* ]]
    session=$(NO_COLOR='' lcd_session x xterm 80)
    [[ $session == *$'\033[36m┌'*$'\033[0m'* ]]
    for terminal in 'dumb 80' 'xterm 25'; do
        session=$(lcd_session x $terminal)
        [[ $session == *$'First turn\r\n\r\n\r\nNext\r\n\r\nDone'* && $session != *$'\033'* ]]
    done
    cat > "$XDG_STATE_HOME/lcd.rpn" <<'EOF'
<< "Board" 1 disp "Move?" "" input 2 disp
   "OK" msgbox "Done" 3 disp 7 freeze >> play sto play
EOF
    session=$(lcd_session $'4\n\n' xterm 80)
    [[ $session == *'Move?'*'> 4'*$'\033[1A\r\033[2K\033[1A\r\033[2K\033[9A'*'│ 4 '*'Press Enter to continue'*$'\033[9A'*'│ Done '* ]]
    play_example() {
        printf '%s' "$2" | OMARPN_CLI="$cli" RPN_FILE="$1" TERM=xterm timeout 6 script -qec '"$OMARPN_CLI" -f "$RPN_FILE"' /dev/null
    }
    [[ $(play_example "$examples/rps.rpn" q) == *'Game closed'* ]]
    # Force the computer to choose Rock. Changing modes resets all scores.
    echo '« drop 1 » rpDraw sto rps' >> "$XDG_STATE_HOME/rps.rpn"
    session=$(play_example "$XDG_STATE_HOME/rps.rpn" 1412302455q)
    [[ $session == *'Use 1-3'*'Both chose Rock'*'Paper covers Rock'*'You 1  CPU 1  Tie 1'*'Rock crushes Scissors'* ]]
    [[ $session == *'You 0  CPU 0  Tie 0'*'5 Spock'*'Rock crushes Lizard'*'Spock vaporizes Rock'*'You 2  CPU 1  Tie 0'*'You win the match!'* ]]
    [[ $(play_example "$XDG_STATE_HOME/rps.rpn" 11q) == *'You 0  CPU 0  Tie 1'*'Even match'* ]]
    [[ $(play_example "$XDG_STATE_HOME/rps.rpn" 13q) == *'You 0  CPU 1  Tie 0'*'CPU wins the match'* ]]
    session=$(play_example "$examples/tictactoe.rpn" 1114253)
    [[ $session == *'O  Retry '*'X | X | X'*'X wins!'* ]]
    [[ $(play_example "$examples/tictactoe.rpn" 1142586) == *'O wins!'* ]]
    [[ $(play_example "$examples/tictactoe.rpn" 112539) == *'X wins!'* ]]
    [[ $(play_example "$examples/tictactoe.rpn" 1123546879) == *'Draw!'* ]]
    # Easy must never choose an occupied square, even with only one free.
    sed '$d' "$examples/tictactoe.rpn" > "$XDG_STATE_HOME/board.rpn"
    printf '%s\n' '1 -1 1 1 -1 -1 -1 0 1 ttEasy' >> "$XDG_STATE_HOME/board.rpn"
    [[ $("$cli" -f "$XDG_STATE_HOME/board.rpn") == 8 ]]
    session=$(play_example "$examples/tictactoe.rpn" 9210)
    [[ $session == *'Computer: Easy'*'Computer: Expert'*'X | '*'Game ended'* ]]
    [[ $session != *'Retry'* ]]
    # Expert takes the center, blocks X, then completes its own diagonal.
    session=$(play_example "$examples/tictactoe.rpn" 3124)
    [[ $session == *'4 | O | 6'*'X | X | O'*'O wins!'* ]]
    # Opposite corners create two potential X forks. Force a reply on an edge.
    session=$(play_example "$examples/tictactoe.rpn" 3190)
    [[ $session == *'4 | O | O'*'7 | 8 | X'*'Game ended'* ]]
    [[ $(play_example "$examples/tictactoe.rpn" 312768) == *'Draw!'* ]]
    # Deal T, A, 6, 6, 4. H then S gives 20 against the dealer's soft 17.
    sed '$d' "$examples/blackjack.rpn" > "$XDG_STATE_HOME/deal.rpn"
    cat >> "$XDG_STATE_HOME/deal.rpn" <<'EOF'
<< -> n << drop case
    n 52 == then 10 end n 51 == then 1 end
    n 50 == then 6 end n 49 == then 6 end 4
end >> >> bjDraw sto
blackjack
EOF
    session=$(play_example "$XDG_STATE_HOME/deal.rpn" $'10\nhS20\nsq')
    [[ $session == *'A ?'*'Dealer   17'*'You      20'*'You win!'* ]]
    [[ $session != *'Dealer hits...'* ]]
    [[ $session == *'Bank 110  +10'*'Bank 90  -20'*'Balance: 90'*'Hands: 2'* ]]
    session=$(play_example "$XDG_STATE_HOME/deal.rpn" $'0\n101\n-5\n12\177\nsq')
    [[ $session == *'Retry bet'*'Over balance'*'Invalid.'*'Bank 100  Bet 1'*'Balance: 99'* ]]
    session=$(play_example "$XDG_STATE_HOME/deal.rpn" As)
    [[ $session == *'Bank 0  -100'*'Bankrupt | Hands: 1'* ]]
    # A long session crosses the unattended program limit many times.
    session=$(play_example "$XDG_STATE_HOME/deal.rpn" "$(printf '1\ns%.0s' {1..20})q")
    [[ $session == *'Balance: 80'*'Hands: 20'* ]]
    # A natural pays 3:2, including half chips on odd bets.
    sed 's/n 50 == then 6 end/n 50 == then 1 end/' "$XDG_STATE_HOME/deal.rpn" > "$XDG_STATE_HOME/natural.rpn"
    session=$(play_example "$XDG_STATE_HOME/natural.rpn" $'5\nq')
    [[ $session == *'Bank 107.5  +7.5'*'Blackjack! You win'*'Balance: 107.5'* ]]
    sed 's/n 50 == then 6 end/n 50 == then 7 end/' "$XDG_STATE_HOME/deal.rpn" > "$XDG_STATE_HOME/push.rpn"
    session=$(play_example "$XDG_STATE_HOME/push.rpn" $'10\nsq')
    [[ $session == *'Push'*'Balance: 100'*'Hands: 1'* ]]
    # A real shuffle can end immediately on either natural.
    session=$(play_example "$examples/blackjack.rpn" $'10\nsq')
    [[ $session == *'BLACKJACK'*'Dealer   '*'You      '*'Cashed out'*'Hands: 1'* ]]
    # Coast to impact, brake to a soft landing, or exhaust the fuel climbing.
    session=$(play_example "$examples/lunar.rpn" 000000)
    [[ $session == *'Down    36 m/s'*'Time    11.11 s'*'Crash landing'* ]]
    session=$(play_example "$examples/lunar.rpn" 0055555555)
    [[ $session == *'Down    2.4 m/s'*'Fuel    28'*'Soft landing!'* ]]
    session=$(play_example "$examples/lunar.rpn" 99999999)
    [[ $session == *'Up      '*'Fuel    0'*'Crash landing'* ]]
    # Starting 1 m above ground at 3 m/s with acceleration -3.78 m/s²,
    # first contact is at 10/21 seconds even though h(2) is positive.
    sed '$d' "$examples/lunar.rpn" > "$XDG_STATE_HOME/contact.rpn"
    echo '1 3 20 9 ldStep stack' >> "$XDG_STATE_HOME/contact.rpn"
    [[ $("$cli" -f "$XDG_STATE_HOME/contact.rpn") == *$'3  1.2\nY 2  17.85714286\nX 1  0.4761904762' ]]
    # Nine Fathom Watch. Predict the contact one step beyond the ping.
    [[ $(play_example "$examples/watch.rpn" q) == *'NINE FATHOM WATCH'*'Patrol abandoned'* ]]
    sed '$d' "$examples/watch.rpn" > "$XDG_STATE_HOME/watch.rpn"
    echo '5 5 1 0 6 nfPatrol' >> "$XDG_STATE_HOME/watch.rpn"
    patrol() { play_example "$XDG_STATE_HOME/watch.rpn" "$1"; }
    [[ $(patrol 1575) == *'Fix 65 E 6fm'*'Direct hit!'*'Turns 2  Shots 1'* ]]
    [[ $(patrol 1565q) == *'Miss!'*'Patrol abandoned'* ]]
    [[ $(patrol 4565q) == *'Sub 55 9fm'*'Miss!'*'Turns 2  Shots 1'* ]]
    [[ $(patrol 5995020q) == *'Beyond range 3'*'Shot cancelled'*'Turns 0  Shots 0'* ]]
    [[ $(patrol 363636q) == *'Sub 95'*'Shoals!'*'Turns 2  Shots 0'* ]]
    [[ $(patrol 103826q) == *'Bat 16 Lock 0/6'*'Sub 57'*'Sub 67'*'Fix 95 W'* ]]
    [[ $(patrol 111) == *'Enemy lock! Lost'* ]]
    [[ $(patrol 55505550555) == *'Out of torpedoes'* ]]
    [[ $(patrol 0000000000000000030) == *'Need 2 battery'*'Battery exhausted'* ]]
    # Fix the cave hazards to test warnings, shots, movement and resource limits.
    [[ $(play_example "$examples/echohunt.rpn" q) == *'Hunt abandoned'* ]]
    sed '$d' "$examples/echohunt.rpn" > "$XDG_STATE_HOME/cave.rpn"
    echo '2 7 ehPlay' >> "$XDG_STATE_HOME/cave.rpn"
    session=$(play_example "$XDG_STATE_HOME/cave.rpn" 05)
    [[ $session == *'Growl! Pit in 7'*'Signal: rooms 1-6'*'Glasswing caught!'* ]]
    [[ $(play_example "$XDG_STATE_HOME/cave.rpn" 2) == *'Glasswing got you!'* ]]
    [[ $(play_example "$XDG_STATE_HOME/cave.rpn" 3) == *'Lost in the chasm'* ]]
    [[ $(play_example "$XDG_STATE_HOME/cave.rpn" 444) == *'Out of bolts'* ]]
    [[ $(play_example "$XDG_STATE_HOME/cave.rpn" 0000000) == *'Light extinguished'* ]]
    session=$(play_example "$XDG_STATE_HOME/cave.rpn" 13q)
    [[ $session == *'Room 6'*'Room 12'*'Hunt abandoned'* ]]
    # Fleet Command. Check a random deployment, then force the first
    # eligible computer shot on fixed boards for repeatable end games.
    session=$(play_example "$examples/fleet.rpn" 100q)
    [[ $session == *'TARGET'*'Col? 1:_'*'FLEET'*'TARGET'*'Retired'* ]]
    sed '$d' "$examples/fleet.rpn" > "$XDG_STATE_HOME/fleet.rpn"
    cat >> "$XDG_STATE_HOME/fleet.rpn" <<'EOF'
<< drop 1 >> fcRoll sto
{ 1 1 1 2 2 0  3 3 0 0 0 0  0 0 0 0 0 0
  0 0 0 0 0 0  0 0 0 0 0 0  0 0 0 0 0 0 } enter fcPlay
EOF
    session=$(play_example "$XDG_STATE_HOME/fleet.rpn" 1111121314152122)
    [[ $session == *'11 hit'*'Repeat!'*'CPU 1/7'*'13 sunk'*'Victory'*'You 7/7'*'22 sunk'*'CPU 6/7'* ]]
    session=$(play_example "$XDG_STATE_HOME/fleet.rpn" 6162636465665152)
    [[ $session == *'61 miss'*'Defeat'*'1 S S S S S .'*'CPU 7/7'*'15 sunk'* ]]
    # At cell 6 the only untried neighbor is 12. Cell 7 wraps to the
    # next row and must be excluded even when choosing the last candidate.
    sed '$d' "$examples/fleet.rpn" > "$XDG_STATE_HOME/aim.rpn"
    cat >> "$XDG_STATE_HOME/aim.rpn" <<'EOF'
<< 0 + >> fcRoll sto
{ 4 4 4 4 4 5  0 0 0 0 0 1  0 0 0 0 0 0
  0 0 0 0 0 0  0 0 0 0 0 0  0 0 0 0 0 0 } fcAim
EOF
    [[ $("$cli" -f "$XDG_STATE_HOME/aim.rpn") == 12 ]]
    # Repeated digits are credited at most once each. The sum hint costs one turn.
    [[ $(play_example "$examples/signallock.rpn" q) == *'Link closed'*'Code '* ]]
    sed '$d' "$examples/signallock.rpn" > "$XDG_STATE_HOME/lock.rpn"
    echo '1122 slPlay' >> "$XDG_STATE_HOME/lock.rpn"
    session=$(play_example "$XDG_STATE_HOME/lock.rpn" 0012111122)
    [[ $session == *'Sum 6'*'Sum unavailable'*'1211  Hit 1  Near 2'*'Signal decoded!'*'Turn 3/8'* ]]
    session=$(play_example "$XDG_STATE_HOME/lock.rpn" 11111111111111111111111111111111)
    [[ $session == *'1111  Hit 2  Near 0'*'Out of turns'*'Code 1122   Turn 8/8'* ]]
    session=$(printf '{ 3\n4 } 2 ge\t\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'...> '*'X 1  4'* ]]
    session=$(printf '[[1 2]\n[3 4]] det\n[7\n/cancel\n[3\n4] abs\nstack\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'...> '*'Y 2  -2'*'X 1  5'* ]]
    # Transfer completions, paths with spaces and explicit replacement approval.
    session=$(printf '[1 2]\n/exp\tvec\t~/two words.csv\n[3 4]\n/export vector ~/two words.csv\nn\n/imp\tvect\t~/two w\t\nstack\n/quit\n' |
        HOME="$XDG_STATE_HOME" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $(cat "$XDG_STATE_HOME/two words.csv") == '1,2' && $session == *'Replace '*'[y/N]? '*'X 1  [1 2]'* ]]
    session=$(printf '[3 4]\n/export vector ~/two words.csv\ny\n/import vector ~/two words.csv\n/quit\n' |
        HOME="$XDG_STATE_HOME" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh' /dev/null)
    [[ $(cat "$XDG_STATE_HOME/two words.csv") == '3,4' && $session == *'Imported '* ]]
    [[ $("$cli" --mode alg 'sqrt(3^2+4^2)') == 5 ]]
    if bad=$("$cli" --json --mode alg '1/0'); then exit 1; fi
    [[ $bad == *'"error":"Division by zero"'* ]]
    if "$cli" --keys --mode alg 5 >/dev/null 2>&1; then exit 1; fi
    if "$cli" --mode alg 5 6 >/dev/null 2>&1; then exit 1; fi
    if "$cli" --mode alg '3 4 +' >/dev/null 2>&1; then exit 1; fi
    session=$(printf '/alg\n/fun\n/mode alg\n/rpn\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'RPN> /alg'*'RPN> /fun'*'RPN> /mode alg'*'ALG> /rpn'*'ALG> /quit'* ]]
    session=$(printf '/mode fun\nSqrt[25]\n/mode rpn\n\033[A\n/mode alg\nsqrt(81)\n/mode rpn\n\020\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'FUN> /mode rpn'*'X 1  5'*'RPN> /mode alg'*'ALG> /mode rpn'*'X 1  9'*'RPN> /quit'* && $session != *'Invalid number'* ]]
    session=$(printf '/mode \t\tfun\nSqrt[25]\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'alg  Algebraic · sqrt(25)'*'fun  Functional · Sqrt[25]'*'rpn  Postfix · 25 sqrt'*'X 1  5'* ]]
    session=$(printf '/mode\n/mode al\t\n/mode\n/mode invalid\n/help /mode\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'Current mode: RPN'*'Available modes: RPN, ALG, FUN'*'Current mode: ALG'*'/mode [rpn | alg | fun]'*'ALG> /help /mode'*'Show or change the entry mode.'* ]]
    session=$(printf '/mode fun\nSq\t81]\nsqrt[9]\n/mode rpn\n90 sin\n/history\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'FUN>'*'X 1  9'*'Invalid expression'*'Sqrt[]'*'X 1  1'*'1  Sqrt[81]'* ]]
    session=$(printf '/mode alg\nsqr\t9)\n2+\n/mode rpn\n2 *\n/history\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'ALG> sqr'*'t(9)'*'X 1  3'*'Invalid expression'*'X 1  6'*'1  sqrt(9)'* ]]
    session=$(printf "%s\n" 7 "'2+3" stack "'2+3' eval" "'2+" /history /quit |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session != *'...> '* && $session == *'Y 2  7'*'X 1  5'*'Invalid expression'*"2  '2+3"*"4  '2+3' eval"* ]]
    # A complete draft is evaluated and remembered once. Discarded lines never run.
    session=$(OMARPN_CLI="$cli" TERM=xterm timeout 6 script -qec '"$OMARPN_CLI" --no-config --no-color --fresh' /dev/null <<'EOF'
<< -> x
« x
inv
/back
/show
square »
>> power2 sto
3 power2
'double(x) = \
x * 2' define
4 double
clear 99 \
/cancel
stack
1 2 \
+
!!
/history
/quit
EOF
    )
    [[ $session == *'...> /show'$'\r\n<< -> x\r\n« x\r\n'*'...> >> power2 sto'*'X 1  9'*'X 1  8'* ]]
    [[ $session == *'RPN> stack'$'\r\nY 2  9\r\nX 1  8'*'X 1  3'*'RPN> !!'$'\r\n1 2 +'* ]]
    [[ $session == *'1  << -> x « x square » >> power2 sto'*'2  3 power2'*"3  'double(x) = x * 2' define"*'6  1 2 +'* ]]
    session=$(printf '+\n<<\n2 *\n>> twice sto\n4 twice\n/quit\n' |
        XDG_STATE_HOME="$XDG_STATE_HOME/multi" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --session multiline' /dev/null)
    [[ $(cat "$XDG_STATE_HOME/multi/omarpn-cli/sessions/multiline/history") == $'<< 2 * >> twice sto\n4 twice' ]]
    session=$(printf '5 twice\n/results <<\n/quit\n' |
        XDG_STATE_HOME="$XDG_STATE_HOME/multi" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --session multiline' /dev/null)
    [[ $session == *'X 1  10'*'No matching results'* ]]
    # Only automatic output is folded. Both explicit stack reports show all levels.
    session=$(printf '1 2 3 4 5 6 7 8 9 10\n11 12\nstack\n/full stack\n/full 2\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *$'9 10\r\n 10  1\r\n'*$'11 12\r\n  ⋮  2 more\r\n 10  3\r\n'* ]]
    [[ $session == *$'RPN> stack\r\n 12  1\r\n 11  2\r\n'*$'RPN> /full stack\r\n 12  1\r\n'* ]]
    [[ $session == *$'RPN> /full 2\r\nY 2  11\r\n'* && $(grep -c '⋮' <<< "$session") == 1 ]]
    # Verify live painting before submitting, then edit and check the raw history.
    start_cli_pty PAINT env NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/paint" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null
    read -r -d '>' -t 4 -u "${PAINT[0]}" prompt
    printf '12_s' >&"${PAINT[1]}"
    # The PTY can echo the input before libedit takes over. Wait for
    # the colored redraw itself, regardless of how many raw echoes precede it.
    painted=
    while [[ $painted != *$'\033[32m12\033[0m\033[35m_' ]]; do
        IFS= read -r -d s -t 4 -u "${PAINT[0]}" painted
    done
    printf '\033[D\033[D3\nradius sto\n2_badunit\n<<\n2 *\n>> twice sto\n/quit\n' >&"${PAINT[1]}"
    session=$(cat <&"${PAINT[0]}")
    [[ $session == *$'\033[1;32m123_s\033[0m'*$'\033[33mradius\033[0m'*$'\033[36msto\033[0m'* ]]
    [[ $session == *$'\033[31m_badunit\033[0m'*$'\033[36m*\033[0m'* ]]
    [[ $(cat "$XDG_STATE_HOME/paint/omarpn-cli/history") == $'123_s\nradius sto\n2_badunit\n<< 2 * >> twice sto' ]]
    session=$(printf '2 idn svl\tsize\n[[3 4]] svd\tsize\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/singular" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[36msvl\033[0m'*'{ 2 }'*$'\033[36msvd\033[0m'*'{ 1 }'* ]]
    [[ $(cat "$XDG_STATE_HOME/singular/omarpn-cli/history") == $'2 idn svl size\n[[3 4]] svd size' ]]
    session=$(printf '2 idn sch\tsize\n2 idn eg\t size\n2 idn egvl\tsize\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/eigen" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[36mschur\033[0m'*'{ 2 2 }'*$'\033[36megv\033[0m'*'{ 2 }'*$'\033[36megvl\033[0m'*'{ 2 }'* ]]
    [[ $(cat "$XDG_STATE_HOME/eigen/omarpn-cli/history") == $'2 idn schur size\n2 idn egv size\n2 idn egvl size' ]]
    session=$(printf '[[1 2]] stosi\t\nmedi\t\n[[1][2 3]] median\nrclsi\t\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/stats" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[36mstosig\033[0m'*$'\033[36mmedian\033[0m'*'[1 2]'*$'\033[31m[[1][2 3]]\033[0m'*$'\033[36mrclsig\033[0m'*'[[1 2]]'* ]]
    [[ $(cat "$XDG_STATE_HOME/stats/omarpn-cli/history") == $'[[1 2]] stosig\nmedian\n[[1][2 3]] median\nrclsig' ]]
    session=$(printf '[[1 2 3][2 4 7]] stosig\n3 1 colsi\t\ncor\t\n0 xc\t\ncov\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/pairs" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[36mcolsig\033[0m'*$'\033[36mcorr\033[0m'*$'\033[36mxcol\033[0m'*'Invalid array index'*$'\033[36mcov\033[0m'* ]]
    [[ $(cat "$XDG_STATE_HOME/pairs/omarpn-cli/history") == $'[[1 2 3][2 4 7]] stosig\n3 1 colsig\ncorr\n0 xcol\ncov' ]]
    session=$(printf 'cov\n2 yc\t\ncov\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/pairs" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[1;32m2\033[0m'*$'\033[36mycol\033[0m'*$'\033[1;32m4\033[0m'* ]]
    session=$(printf '[[1 3][2 5]] stosig\nlinf\t\nlr\n[1] predy\n4 predy\t\n9 predx\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/fit" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[36mlinfit\033[0m'*$'\033[36mlr\033[0m'*'Invalid number'*$'\033[36mpredy\033[0m'*$'\033[1;32m9\033[0m'*$'\033[36mpredx\033[0m'*$'\033[1;32m4\033[0m'* ]]
    [[ $(cat "$XDG_STATE_HOME/fit/omarpn-cli/history") == $'[[1 3][2 5]] stosig\nlinfit\nlr\n[1] predy\n4 predy\n9 predx' ]]
    session=$(printf '[[0 3][1 6][2 12]] stosig\nlogf\t\nlr\nexpf\t\npwrf\t\nbestf\t\nstatus\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/models" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[36mlogfit\033[0m'*'Log requires a positive value'*$'\033[36mexpfit\033[0m'*$'\033[36mpwrfit\033[0m'*$'\033[36mbestfit\033[0m'*' = expfit'* ]]
    [[ $(cat "$XDG_STATE_HOME/models/omarpn-cli/history") == $'[[0 3][1 6][2 12]] stosig\nlogfit\nlr\nexpfit\npwrfit\nbestfit\nstatus' ]]
    session=$(printf '2 4 4 utpn\t\n1 1 utpt\n0 2 utpc\n2 4 2 utpf\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/tails" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[36mutpn\033[0m'*$'\033[36mutpt\033[0m'*$'\033[36mutpc\033[0m'*'Invalid number'*$'\033[36mutpf\033[0m'*$'\033[1;32m0.25\033[0m'* ]]
    [[ $(cat "$XDG_STATE_HOME/tails/omarpn-cli/history") == $'2 4 4 utpn\n1 1 utpt\n0 2 utpc\n2 4 2 utpf' ]]
    session=$(printf '3 predy\n/quit\n' |
        NO_COLOR= XDG_STATE_HOME="$XDG_STATE_HOME/models" OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[1;32m24\033[0m'* ]]
    # Exercise the live editor, including the last repaint before Return.
    session=$(printf '%s\n' '[1 (3,4)]' '[(1,)]' '[1/2  -2e3]' '[[3][4]] qr' '{[[1 2] [3 4]] [5 6]}' \
        '[[1][2 3]]' '[1 dup]' '[1_m]' '(2,-3e4)' '(1,)' 'π/2' '1/0' '1/2_m' \
        '#2b' 'hex #FF #101b' '#A' 'dec' '<< hex #FA >> #FF' '"[1 dup]"' "'1 + 2'" '/quit' |
        NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config --fresh' /dev/null)
    for literal in '[1 (3,4)]' '[1/2  -2e3]' '[[1 2] [3 4]]' '[5 6]' '(2,-3e4)' 'π/2' '#FF' '#101b' '#A' '#FA'; do
        [[ $session == *$'\033[32m'"$literal"$'\033[0m'* ]]
    done
    for literal in '[(1,)]' '[[1][2 3]]' '[1 dup]' '[1_m]' '(1,)' '1/0' '#2b' '#FF'; do
        [[ $session == *$'\033[31m'"$literal"$'\033[0m'* ]]
    done
    [[ $session == *$'\033[32m[[3][4]]\033[0m \033[36mqr\033[0m'* ]]
    [[ $session == *$'\033[32m1/2\033[0m\033[35m_m\033[0m'* ]]
    [[ $session == *$'\033[33m"[1 dup]"\033[0m'*$'\033[33m\'1 + 2\'\033[0m'* ]]
    session=$(printf '/mode fun\nSqrt[25]\nsqrt[9]\n/mode alg\nsqrt(49)\n/quit\n' |
        XDG_STATE_HOME="$XDG_STATE_HOME/notation" NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *$'\033[36mSqrt'*$'\033[31msqrt'*$'\033[36msqrt'* ]]
    [[ $(cat "$XDG_STATE_HOME/notation/omarpn-cli/history") == $'Sqrt[25]\nsqrt[9]\nsqrt(49)' ]]
    printf 'highlight = off\n' > "$XDG_CONFIG_HOME/omarpn-cli/config"
    session=$(printf '/mode fun\nSqrt[25]\n/mode alg\nsqrt(49)\n/quit\n' |
        NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'Sqrt[25]'*$'\033[1;32m5\033[0m'*'sqrt(49)'*$'\033[1;32m7\033[0m'* ]]
    llm=$(printf '/llm status\n/quit\n' | NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $llm == *'llm = off'* && $llm != *$'\033[36m/llm'* ]]
    session=$(printf '[3 (0,4)] abs\n/quit\n' | NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *$'\033[1;32m5\033[0m'* && $session != *$'\033[32m[3 (0,4)]'* ]]
    session=$(printf '49 sqrt\n[[3 4]] svd\n2 idn svl\n[[2 3][0 6]] schur egv drop egvl\n[[7 8]] stosig rclsig median\n[[1 4][2 2]] stosig 1 2 colsig cov\nlinfit lr 3 predy\n[[1 3][2 12][3 27]] stosig bestfit 4 predy\n2 4 2 utpf\n/quit\n' | NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *$'\033[1;36mRPN>'*'49 sqrt'*$'\033[1;32m7\033[0m'* && $session != *$'\033[36msqrt'* ]]
    [[ $session == *'[[3 4]] svd'*'[5]'*'2 idn svl'*'[1 1]'* && $session != *$'\033[36msv'* ]]
    [[ $session == *'bestfit 4 predy'*$'\033[1;32m48\033[0m'* && $session != *$'\033[36mbestfit'* ]]
    [[ $session == *'2 4 2 utpf'*$'\033[1;32m0.25\033[0m'* && $session != *$'\033[36mutpf'* ]]
    [[ $session == *'linfit lr 3 predy'*$'\033[1;32m0\033[0m'* && $session != *$'\033[36mpredy'* ]]
    [[ $session == *'1 2 colsig cov'*$'\033[1;32m-1\033[0m'* && $session != *$'\033[36mcolsig'* ]]
    [[ $session == *'[[7 8]] stosig rclsig median'*'[7 8]'* && $session != *$'\033[36mstosig'* && $session != *$'\033[36mmedian'* ]]
    [[ $session == *'schur egv drop egvl'*'[1 1]'* && $session != *$'\033[36megv'* ]]
    : > "$XDG_CONFIG_HOME/omarpn-cli/config"
    # The editor must account for invisible prompt bytes during completion and search.
    start_cli_pty COLOR env NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null
    read -r -d '>' -t 4 -u "${COLOR[0]}" prompt
    [[ $prompt == *$'\033[1;36mRPN' ]]
    printf '49 sqr\t\n2\n\022sqrt\n0 /\n/quit\n' >&"${COLOR[1]}"
    session=$(cat <&"${COLOR[0]}")
    [[ $session == *$'\033[36mY 2\033[0m  \033[36m2\033[0m\r\n\033[1;32mX 1\033[0m  \033[1;32m7\033[0m'* ]]
    [[ $session == *$'\033[31m/: Division by zero\033[0m'* ]]
    session=$(printf '3 4 +\n/quit\n' |
        NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-color --fresh' /dev/null)
    [[ $session != *$'\033['* && $session == *'X 1  7'* ]]
    session=$(printf '3 4 +\n/quit\n' |
        NO_COLOR= OMARPN_CLI="$cli" TERM=dumb timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session != *$'\033['* && $session == *'X 1  7'* ]]
    session=$(printf '9 square\n/full ACK\t\n/help SQR\t\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --no-color --fresh' /dev/null)
    [[ $session == *'X 1  81'*'principal square root'* ]]
    session=$(printf '9 square\n/help sqr\t\n/help bogus\nundo\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'49 sqrt → 7'*'Unknown help topic: bogus'*$'X 1  9\r\n'* ]]
    session=$(printf '[1 2] [3 4] dot\t\n[1 0 0] [0 1 0] cro\t\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *$'X 1  11\r\n'*$'X 1  [0 0 1]\r\n'* ]]
    session=$(printf '2 id\ttrn\tsize\n[1 2 3] {2 2} rd\t\n{2 3} ranm\tsize\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'X 1  { 2 2 }'*'X 1  [[1 2][3 0]]'*'X 1  { 2 3 }'* ]]
    session=$(printf '[[1 2][3 4]] -3 1 2 rcij\t\n1 2 rsw\t\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'X 1  [[1 2][0 -2]]'*'X 1  [[0 -2][1 2]]'* ]]
    session=$(printf '2 idn tra\t\n3 idn det\t\n[3 3] [[1 0 1][0 1 1]] lsq\t\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'X 1  2'*'X 1  1'*'X 1  [1 1 2]'* ]]
    session=$(printf '2 idn rre\tcond\n2 idn rank\t\n[[1 2][3 4]] cond\t\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'X 1  1'*'X 1  2'*'X 1  21'* ]]
    session=$(printf '2 idn lu\tsize\n[[3 4]] lq\tsize\n[[1 2 3]] qr\tsize\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'X 1  { 2 2 }'*'X 1  { 1 1 }'*'X 1  { 3 3 }'* ]]
    # Standalone Esc needs a gap before the next key. Ctrl+G does not.
    session=$({ printf '99\033'; sleep .3; printf '49 sqrt\n88\001\007100 sqrt\n<<\n2\007n\n * >> twice sto\n3 twice\n<<\n3\007y\n12 3 /\n/quit\n'; } |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh --no-color' /dev/null)
    [[ $session == *'X 1  7'*'X 1  10'*'Discard draft?'*'X 1  6'*'Discard draft?'*'X 1  4'* ]]
    # Tab inserts text, with a trailing space for a unique match.
    session=$(printf "49 sqr\t\neul\tln\n60_mp\t1_m/s conv\t\n2 radi_us sto\nradi_\trcl\n'rad\trcl +\nsq\t\trt\n/quit\n" |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *$'X 1  7\r\n'* && $session == *$'X 1  1\r\n'* && $session == *$'X 1  26.8224_m/s\r\n'* ]]
    [[ $session == *$'X 1  4\r\n'* && $session == *sqrt*square* && $session != *'Invalid '* ]]
    session=$(printf '7\n12 3 /\n\033[A\033[A\033[B\033[D\033[D\033[D\033[D\033[D\033[C0\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *$'Y 2  4\r\nX 1  40\r\n'* ]]
    session=$(printf '\033[A\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *$'Y 2  40\r\nX 1  40\r\n'* ]]
    start_cli_pty MODES env OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-config --no-color' /dev/null
    modes_pid=$MODES_PID
    read -r -d '>' -t 4 -u "${MODES[0]}" prompt
    # Wait for each new editor before sending Ctrl+R. Between prompts
    # the terminal can interpret it as a request to reprint the line.
    {
        printf '/mode fun\nSqrt[25]\n/mode rpn\n123\n' >&"${MODES[1]}"
        session=
        for result in 123 7; do
            until [[ $prompt == *"X 1  $result"*RPN ]]; do
                read -r -d '>' -t 4 prompt
                session+="$prompt>"
            done
            if [[ $result == 123 ]]; then
                printf '\022Sqr\0073 4 +\n' >&"${MODES[1]}"
            fi
        done
        printf '\022Sqr\n/quit\n' >&"${MODES[1]}"
        session+=$(cat)
    } <&"${MODES[0]}"
    wait "$modes_pid"
    [[ $session == *'X 1  7'*'RPN> '*'X 1  5'*'RPN> /quit'* && $session != *'Invalid number'* ]]
    # Wait for the prompt so the terminal passes Ctrl+R to libedit instead
    # of consuming it as the line discipline's reprint character.
    start_cli_pty SEARCH env OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null
    read -r -d '>' -t 4 -u "${SEARCH[0]}" prompt
    printf '\022 /\022\n\022120\007stack\n/quit\n' >&"${SEARCH[1]}"
    session=$(cat <&"${SEARCH[0]}")
    [[ $session == *$'stack\r\n  5  7\r\n  4  4\r\n  3  40\r\nY 2  40\r\nX 1  4\r\n'* ]]
    state_file=$XDG_STATE_HOME/omarpn-cli/session
    [[ $(stat -c %a "$state_file") == 600 ]]
    printf 'clear 8 stws rad hex 42 dup stoA 2 +\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null >/dev/null
    before=$(sha256sum "$history_file" "$state_file")
    session=$(printf '9\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *$'X 1  9\r\n'* && $session != *'X 1  44'* ]]
    [[ $("$cli" A) == 0 && $(printf 'A\n' | "$cli") == 0 ]]
    [[ $(sha256sum "$history_file" "$state_file") == "$before" ]]
    session=$(printf 'A rcws pi cos #FF\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *$'  5  44\r\n  4  42\r\n  3  8\r\nY 2  -1\r\nX 1  #FFh\r\n'* ]]
    [[ $(stat -c %a "$history_file") == 600 ]]
    session=$(printf '3 dup stoA\n4\n+\nstack\nregs\nstatus\nundo\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *$'stack\r\nX 1  7\r\n'* && $session == *$'regs\r\nA = 3\r\n'* ]]
    [[ $session == *$'status\r\nAngle = DEG\r\n'* && $session == *$'undo\r\nY 2  3\r\nX 1  4\r\n'* ]]
    # Load a legacy file, exceed the limit, then restart with raw commands.
    { echo "#omarpn-history 50"; seq 100; } > "$history_file"
    session=$(printf '101\n/history\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *$'    2  2\r\n'* && $session == *$'  100  100\r\n  101  101\r\n'* ]]
    session=$(printf '/history 2\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *$'   99  100\r\n  100  101\r\n'* && $session != *'  98  99'* ]]
    session=$(printf '17\n17\n/history\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *$'   1  17\r\n'* && $session != *'   2  17'* ]]
    session=$(printf '!!\n9 sqrt\n!!\n4\n!1\n!-2\nsquare\n!sq\n!?sqrt?\n!99\n+\n/history 2\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'!!: History entry not found'* && $session == *'!99: History entry not found'* ]]
    [[ $session == *$'!!\r\n9 sqrt\r\n'* && $session == *$'!1\r\n9 sqrt\r\n'* ]]
    [[ $session == *$'!-2\r\n4\r\n'* && $session == *$'!sq\r\nsquare\r\n'* ]]
    [[ $session == *$'!?sqrt?\r\n9 sqrt\r\n'* && $session == *$'X 1  259\r\n'* ]]
    [[ $session == *$'    6  9 sqrt\r\n    7  +\r\n'* ]]
    session=$(printf '3\nfact\n!!\n5\nfact 2 /\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *$'X 1  6\r\n'* && $session == *$'!!\r\nfact\r\nX 1  720\r\n'* && $session == *$'X 1  60\r\n'* ]]
    diff <(seq 2 101) "$history_file"
    printf 'clear 10 sig+ 20 sig+\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null >/dev/null
    session=$(printf 'mean\nclsig\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *$'X 1  15\r\n'* ]]
    printf 'clear 11 radius sto\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null >/dev/null
    session=$(printf 'vars\nradi\trcl\nradius purg\nradius rcl\nundo\nradius rcl +\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *'radius = 11'* && $session == *'Unknown variable'* && $session == *$'X 1  22\r\n'* ]]
    # Quit between undo and redo, including an isolated session in between.
    original_state_home=$XDG_STATE_HOME
    XDG_STATE_HOME="$original_state_home/restart"
    printf '10 4 /\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null >/dev/null
    session=$(printf 'undo\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *$'X 1  2.5\r\n'*$'Y 2  10\r\nX 1  4\r\n'* ]]
    printf '99\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null >/dev/null
    session=$(printf 'redo\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *$'Y 2  10\r\nX 1  4\r\n'*$'X 1  2.5\r\n'* ]]
    XDG_STATE_HOME="$original_state_home/results"
    session=$(printf '10 4 /\n49 sqrt\nclear\n/results 1\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *'2  49 sqrt  →  7'* && $session != *'10 4 /  →'* ]]
    session=$(printf '/results SQRT\n2 result\n99 result\nundo\nstack\n1 result 2 *\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *'2  49 sqrt  →  7'*'X 1  7'*'Result not found'*'Empty stack'*'X 1  5'* ]]
    [[ $session != *'10 4 /  →'* ]]
    session=$(printf '/results\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *'1  10 4 /  →  2.5'*'2  49 sqrt  →  7'*'3  1 result 2 *  →  5'* ]]
    session=$(printf '/results\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'No matching results'* ]]
    # One-time precision inspection must not disturb the next undo or report.
    precise=0.$(printf '3%.0s' {1..64})
    session=$(printf '/full\n1 3 /\n/ful\t\ndup stoA\nenter\nthird sto\n5\n/full 2\n/full sta\t\n/full regs\n/full vars\n/full results\n/full 0\n/full 3\nundo\n/results\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'Empty stack'*"X 1  $precise"*"/full 2"$'\r\n'"Y 2  $precise"$'\r\nRPN>'* ]]
    [[ $session == *"Y 2  $precise"$'\r\nX 1  5'*"A = $precise"*"third = $precise"*"1  1 3 /  →  $precise"* ]]
    [[ $session == *'Invalid stack level'*'Invalid stack level'*$'undo\r\nX 1  0.3333333333\r\n'*$'2  5  →  5\r\nRPN>'* ]]
    # Cross a process boundary with a nonzero 64th digit hidden by display rounding.
    near_one=$(printf '1.%062d1' 0)
    printf '1 3 / dup stoA\n%s\n/quit\n' "$near_one" |
        XDG_STATE_HOME="$XDG_STATE_HOME/precision" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config' /dev/null >/dev/null
    session=$(printf '/full stack\n1 -\nA\n/full\n/full results\n/quit\n' |
        XDG_STATE_HOME="$XDG_STATE_HOME/precision" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config' /dev/null)
    [[ $session == *"Y 2  $precise"$'\r\n'"X 1  $near_one"$'\r\n'*'X 1  1e-63'*"X 1  $precise"* ]]
    [[ $session == *"$near_one  →  $near_one"* ]]
    # Interactive scripts share the current calculator and roll back on failure.
    run_file="$XDG_STATE_HOME/add two.rpn"
    printf '#!/usr/bin/env -S omarpn-cli -f\n# use x\n2 + # increment\ndup stoA\n' > "$run_file"
    printf 'clear\n77 dup stoA\n0 /\n' > "$XDG_STATE_HOME/bad.rpn"
    session=$(printf '5\n/run %s/add t\t\n/quit\n' "$XDG_STATE_HOME" |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-config --no-color' /dev/null)
    [[ $session == *'X 1  7'* ]]
    session=$(printf '+\n5\n/run %s\n/run %s/bad.rpn\nA +\n/quit\n' "$run_file" "$XDG_STATE_HOME" |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session scripts' /dev/null)
    [[ $session == *'X 1  7'*'bad.rpn:3: /: Division by zero'*'X 1  14'* ]]
    session=$(printf 'undo\n/results\n/history\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session scripts' /dev/null)
    [[ $session == *$'Y 2  7\r\nX 1  7'*'2 +  →  7'*'2  /run '* && $session != *'77 stoA'* ]]
    # Each name owns a stack, undo steps, results and command history.
    printf '+\n42 stoA\n49 sqrt\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session work-1' /dev/null >/dev/null
    session=$(printf '+\nstack\n/history\n/results\n99\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session lab' /dev/null)
    [[ $session == *'RPN[lab]>'*'Empty stack'*'No matching results'* && $session != *'49 sqrt'* ]]
    session=$(printf '/history\n/results\nundo\nA\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session work-1 --no-color' /dev/null)
    [[ $session == *'X 1  7'*'RPN[work-1]>'*'2  49 sqrt'*'49 sqrt  →  7'*'X 1  49'*'X 1  42'* ]]
    [[ $("$cli" --list-sessions) == $'(unnamed)\nlab\nscripts\nwork-1' ]]
    printf 'default_session = lab\n' > "$XDG_CONFIG_HOME/omarpn-cli/config"
    "$cli" --list-sessions | diff -u <(printf '(unnamed)\nlab (default)\nscripts\nwork-1\n') -
    [[ $("$cli" --list-sessions --json) == '{"default_session":"lab","sessions":[null,"lab","scripts","work-1"]}' ]]
    : > "$XDG_CONFIG_HOME/omarpn-cli/config"
    [[ $(stat -c %a "$XDG_STATE_HOME/omarpn-cli/sessions/work-1/session") == 600 ]]
    if OMARPN_CLI="$cli" timeout 5 script -qec '"$OMARPN_CLI" --fresh --session work-1' /dev/null </dev/null >/dev/null; then exit 1; fi
    session=$(printf 'stack\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *'RPN> stack'*'X 1  5'* && $session != *'X 1  42'* ]]
    # Switch while keeping the calculator, libedit and disk histories together.
    XDG_STATE_HOME=$original_state_home/management
    managed=$XDG_STATE_HOME/omarpn-cli/sessions
    run_session() {
        OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --no-config' /dev/null
    }
    session=$(printf '[1 (3,4)]\n[(1,)]\n/history\n/quit\n' |
        XDG_STATE_HOME="$original_state_home/complex-array" run_session)
    [[ $session == *'Invalid array'*'[1 (3,4)]'* ]]
    [[ $(cat "$original_state_home/complex-array/omarpn-cli/history") == $'[1 (3,4)]\n[(1,)]' ]]
    session=$(printf '[[1/3 2][3 4]]\n/session copy first\n/session copy second --full\n/session use first\nstack\n/session use second\nundo\nredo\nstack\n/quit\n' |
        XDG_STATE_HOME="$original_state_home/arrays" run_session)
    [[ $session == *'Switched to session first'*$'X 1  Matrix (2 × 2)\r\n            1  2\r\n       1  1/3  2\r\n       2    3  4'*'Switched to session second'*$'X 1  Matrix (2 × 2)\r\n            1  2\r\n       1  1/3  2\r\n       2    3  4'* ]]
    [[ $("$cli" help /session) == *'/session copy NAME [--full]'*'/session delete NAME'* ]]
    session=$(printf "42\\n/session -\\n/ses\\tne\\tlab\\n8 stoA\\n3 length sto\\n<< 2 * >> twice sto\\n'cube(x)=x^3' define\\n9 sqrt\\n/session\\n/session co\\tarchive --f\\t\\n/session copy draft\\n/session re\\tengineering\\n/session list\\n/session -\\n!!\\ny\\n/session -\\n/session use dra\\t\\n/session\\nA\\nlength rcl\\n2 cube\\n/session use\\n/quit\\n" | run_session)
    [[ $session == *'No previous session'*'Created session lab'*'Variables = 1'*'Programs = 1'*'Functions = 1'* ]]
    [[ $session == *'Renamed session engineering'*'* engineering'*'Switched to session (unnamed)'*'RPN > 42'*'[y/N]?'*'X 1  42'*'Switched to session engineering'* ]]
    [[ $session == *'Session = draft'*'History = 0 / 100'*'Results = 0 / 100'*'Undo = 0'*'X 1  8'*'X 1  3'*'X 1  8'* ]]
    [[ $(cat "$XDG_STATE_HOME/omarpn-cli/history") == 42 ]]
    [[ ! -d $managed/lab && $(stat -c %a "$managed/archive/history") == 600 ]]
    cmp "$managed/engineering/history" "$managed/archive/history"
    session=$(printf '/session use archive\n/history\n/results\nundo\n/session use engineering\n\033[A\n/session -\nredo\n/quit\n' | run_session)
    [[ $session == *'5  9 sqrt'*'9 sqrt  →  3'*'X 1  9'*'RPN[engineering]>'*'9 sqrt'*'X 1  3'*'RPN[archive]> redo'*'X 1  3'* ]]
    session=$(printf '/session rename fail\n/session new ../bad\n/session use missing\n/session new draft\n/session copy draft\n/session use draft\n/session rename archive\n/session delete draft\n/session delete archive\n\n/session list\n/session delete archive\ny\n/quit\n' | run_session)
    [[ $session == *'Cannot rename the unnamed session'*'Invalid session name'*'Session unavailable'*'Session already exists'*'Session already active'* ]]
    [[ $session == *'Delete session'*'Last modified'*'archive'*'Deleted session archive'* && ! -e $managed/archive ]]
    # Migrate only on a changed save. Future formats remain untouched.
    fixtures="$(dirname "${BASH_SOURCE[0]}")/fixtures"
    # Simulate an interrupted save before rename during an upgrade.
    (
        export XDG_STATE_HOME="$original_state_home/recovery" XDG_CONFIG_HOME="$original_state_home/recovery"
        profile="$XDG_STATE_HOME/omarpn-cli"
        saved="$profile/sessions/recover"
        mkdir -p "$saved"
        cp "$fixtures/legacy-session.bin" "$saved/session"
        printf '#omarpn-history 50\n9 sqrt\n' > "$saved/history"
        printf 'precision = 6\n' > "$profile/config"
        printf 'partial' > "$saved/.save-ABC123"
        recover() {
            OMARPN_CLI="$cli" TERM=xterm timeout 8 script -qec '"$OMARPN_CLI" --session recover --no-color' /dev/null
        }
        session=$(printf '/history\n/config get precision\nredo\n/quit\n' | recover)
        [[ $session == *'9 sqrt'*'precision = 6'*'X 1  9'* ]]
        [[ $(head -c 8 "$saved/session") == $'OMARPN\x01H' ]]
        session=$(printf 'undo\nredo\n/quit\n' | recover)
        [[ $session == *'X 1  42'*'X 1  9'* ]]
        grep -Fxq '9 sqrt' "$saved/history"
        # A truncated published record must never be silently replaced.
        head -c 32 "$fixtures/session-v1.bin" > "$saved/session"
        before=$(sha256sum "$saved/session" "$saved/history" "$profile/config")
        if printf '42\n/quit\n' | recover >/dev/null; then exit 1; fi
        [[ $(sha256sum "$saved/session" "$saved/history" "$profile/config") == "$before" ]]
    )
    mkdir "$managed/legacy" "$managed/future"
    cp "$fixtures/legacy-session.bin" "$managed/legacy/session"
    printf '/session use legacy\n/quit\n' | run_session >/dev/null
    cmp "$managed/legacy/session" "$fixtures/legacy-session.bin"
    session=$(printf '/session use legacy\nredo\n/quit\n' | run_session)
    [[ $session == *'X 1  9'* ]]
    [[ $(head -c 8 "$managed/legacy/session") == $'OMARPN\x01H' ]]
    python3 - "$fixtures/session-v1.bin" "$managed/future/session" <<'PYTHON'
import hashlib, pathlib, sys
data = bytearray(pathlib.Path(sys.argv[1]).read_bytes()[:-32])
data[6] = 2
pathlib.Path(sys.argv[2]).write_bytes(data + hashlib.sha256(data).digest())
PYTHON
    future=$(sha256sum "$managed/future/session")
    session=$(printf '/session use future\nstack\n/quit\n' | run_session)
    [[ $session == *'Cannot read session'*'X 1  42'* ]]
    [[ $(sha256sum "$managed/future/session") == "$future" ]]
    mkdir "$managed/broken"
    printf 'invalid' > "$managed/broken/session"
    ln -s "$managed/draft" "$managed/link"
    session=$(printf '/session use broken\n/session use link\n/session copy draft --oops\nstack\n/quit\n' | run_session)
    [[ $session == *'Cannot read session'*'Invalid session name'*'RPN> stack'*'X 1  42'* ]]
    [[ $(cat "$managed/broken/session") == invalid ]]
    session=$(printf '/session\n/session list\n/session new hidden\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --fresh' /dev/null)
    [[ $session == *'Session = --fresh'*'unavailable with --fresh'* && ! -d $managed/hidden ]]
    # A blocked history lock must report failure and leave the old file intact.
    mkdir -p "$managed/retry/history.lock"
    printf '17\n' > "$managed/retry/history"
    if session=$(printf '+\n23\n/quit\n!\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec \
        '"$OMARPN_CLI" --no-config --session retry' /dev/null); then exit 1; fi
    [[ $session == *'Cannot save session'*'/retry/history'* && $(cat "$managed/retry/history") == 17 ]]
    rmdir "$managed/retry/history.lock"
    session=$(printf '/session use retry\nstack\n19 +\n/quit\n' | run_session)
    [[ $session == *'Switched to session retry'*'X 1  23'*'X 1  42'* ]]
    [[ $(cat "$managed/retry/history") == $'17\nstack\n19 +' ]]
    # Hold a live prompt while another terminal tries to open or delete it.
    start_cli_pty BUSY env OMARPN_CLI="$cli" TERM=xterm timeout 12 script -qec '"$OMARPN_CLI" --no-config --session draft' /dev/null
    read -r -d '>' -t 4 -u "${BUSY[0]}" prompt
    session=$(printf '/session use draft\n/session delete draft\nstack\n/quit\n' | run_session)
    [[ $session == *'already open'*'already open'*'RPN> stack'*'X 1  42'* && -d $managed/draft ]]
    if OMARPN_CLI="$cli" timeout 4 script -qec '"$OMARPN_CLI" --no-config --session draft' /dev/null </dev/null >/dev/null; then exit 1; fi
    printf '/quit\n' >&"${BUSY[1]}"
    cat <&"${BUSY[0]}" >/dev/null
    session=$(printf '/session use draft\n/quit\n' | run_session)
    [[ $session == *'Switched to session draft'* ]]
    # Creation runs startup with configured defaults. Switching back must not replay it.
    session_config=$XDG_STATE_HOME/session-config
    mkdir -p "$session_config/omarpn-cli"
    printf 'default_session = home\nangle = grad\n' > "$session_config/omarpn-cli/config"
    printf '7\n' > "$session_config/omarpn-cli/startup.rpn"
    with_startup() {
        XDG_CONFIG_HOME="$session_config" OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null
    }
    session=$(printf '+\n/session new trial\n/session\n/session -\n/session rename moved\n/session -\n/session -\n/quit\n' | with_startup)
    [[ $session == *'Created session trial'*'X 1  7'*'History = 0 / 100'*'Angle = GRAD'* ]]
    [[ $session == *'Switched to session home'*'Update default_session'*'Renamed session moved'*'Switched to session moved'* && $session != *'Y 2'* ]]
    [[ ! -d $managed/home && $(head -1 "$session_config/omarpn-cli/config") == 'default_session = home' ]]
    printf '9\n0 /\n' > "$session_config/omarpn-cli/startup.rpn"
    session=$(printf '+\n55\n/session new failed\nstack\n/session use trial\n/session delete home\ny\n/session -\n/quit\n' | with_startup)
    [[ $session == *'Division by zero'*'RPN[home]> stack'*'X 1  55'*'Switched to session trial'*'Update default_session'*'Deleted session home'*'No previous session'* ]]
    [[ ! -d $managed/failed && ! -d $managed/home ]]
    # An unexpected file must survive deletion attempts.
    printf 'keep' > "$managed/moved/other"
    session=$(printf '/session delete moved\n/quit\n' | run_session)
    [[ $session == *'Session unavailable'* && $(cat "$managed/moved/other") == keep ]]
    XDG_STATE_HOME=$original_state_home
    mkdir -p "$XDG_CONFIG_HOME/omarpn-cli"
    config=$XDG_CONFIG_HOME/omarpn-cli/config
    cat > "$config" <<'EOF'
# Personal settings
default_session = desk
color = never
precision = 5 # significant digits
stack_depth = 1
angle = rad
base = hex
word_size = 8
history_size = 2
undo_size = 2
results_size = 2
precision = 99
bogus = true
EOF
    session=$(printf '+\nstatus\n2 3\nstack\npi\n/history\ndeg\n/quit\n' |
        NO_COLOR= OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *'config:12: Invalid setting'*'config:13: Invalid setting'* ]]
    [[ $session == *$'  ⋮  1 more\r\nX 1  3\r\n'* ]]
    [[ $session == *'RPN[desk]>'*'Angle = RAD'*'Base = HEX'*'Word size (bits) = 8'* ]]
    [[ $session == *$'X 1  3\r\nRPN[desk]> stack\r\nY 2  2\r\nX 1  3'*'X 1  3.1416'* && $session != *$'\033['* ]]
    [[ $(cat "$XDG_STATE_HOME/omarpn-cli/sessions/desk/history") == $'pi\ndeg' ]]
    session=$(printf 'status\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI"' /dev/null)
    [[ $session == *'X 1  3.1416'*'Angle = DEG'* ]]
    session=$(printf '+\nstatus\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session other' /dev/null)
    [[ $session == *'RPN[other]>'*'Angle = RAD'* ]]
    session=$(printf 'status\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'RPN> status'*'Angle = RAD'*'Stack depth = 0'* ]]
    session=$(printf 'status\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-config' /dev/null)
    [[ $session == *'Angle = DEG'*'Base = DEC'* && $session != *'Invalid setting'* ]]
    [[ $("$cli" pi 2>&1) == 3.141592654 ]]
    printf "« 3 ^ » 'cube' sto\n3 cube\n" > "$script_file"
    [[ $("$cli" -f "$script_file") == 27 ]]
    session=$(printf '+\n/run %s\n/help cub\t\n2 cub\t\n/quit\n' "$script_file" |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --session programs' /dev/null)
    [[ $session == *'X 1  27'*'cube = << 3 ^ >>'*'X 1  8'* ]]
    session=$(printf '4 cube\ncube purg\nvars\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --session programs' /dev/null)
    [[ $session == *'X 1  64'* && $session != *'cube = '* ]]
    session=$(printf "+\n'cube(x)=x^3' defi\t\n/help cub\t\n3 cub\t\n/quit\n" |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --session algebra' /dev/null)
    [[ $session == *"cube = 'cube(x)=x^3'"*'X 1  27'* ]]
    session=$(printf "'cube(4)' eval\n/quit\n" |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-config --session algebra' /dev/null)
    [[ $session == *'Y 2  27'*'X 1  64'* ]]
    printf "'cube(x)=x^3' define\n'2+cube(3)' eval\n" > "$script_file"
    [[ $("$cli" -f "$script_file") == 29 ]]
    # Prompt fields follow the live calculator, including session switches.
    cat > "$config" <<'EOF'
color = never
stack_depth = 1
prompt = [{session} {angle} {base}/{word_size} depth={depth}] >
prompt = {unknown}
EOF
    session=$(printf '+\n2 3\nrad hex\n/session use desk\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session demo' /dev/null)
    [[ $session == *'config:4: Invalid setting'*'[demo DEG DEC/64 depth=0] > 2 3'* ]]
    [[ $session == *'[demo DEG DEC/64 depth=2] > rad hex'*'[demo RAD HEX/64 depth=2] > /session use desk'* ]]
    [[ $session == *'[desk DEG HEX/8 depth=3] > /quit'* ]]
    session=$(printf '/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'[(fresh) DEG DEC/64 depth=0] > /quit'* ]]
    printf 'prompt = {mode}>\n' > "$config"
    session=$(printf '/mode fun\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-color' /dev/null)
    [[ $session == *'RPN> /mode fun'*'FUN> /quit'* ]]
    session=$(printf '/config set entry_mode alg\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-color' /dev/null)
    [[ $session == *'RPN> /quit'* ]]
    session=$(printf 'Sqrt[49]\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --mode fun --fresh --no-color' /dev/null)
    [[ $session == *'FUN> Sqrt[49]'*'X 1  7'* ]]
    session=$(printf 'sqrt(81)\n/mode fun\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-color' /dev/null)
    [[ $session == *'ALG> sqrt(81)'*'X 1  9'*'FUN> /quit'* ]]
    session=$(printf '/config unset entry_mode\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-color' /dev/null)
    [[ $session == *'ALG> /quit'* ]]
    [[ $(cat "$config") != *entry_mode* ]]
    printf 'prompt = {mode} {angle}>\n' > "$config"
    session=$(printf '/mode alg\n/mode fun\nPower[2,3]\n/mode rpn\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-color' /dev/null)
    [[ $session == *'RPN DEG> /mode alg'*'ALG DEG> /mode fun'*'FUN RAD> Power[2,3]'*'X 1  8'*'RPN DEG> /quit'* ]]
    printf 'prompt = {session} >\n' > "$config"
    session=$(printf '/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --no-color' /dev/null)
    [[ $session == *'(unnamed) > /quit'* ]]
    # Startup runs after session restore, including when no config file exists.
    export XDG_CONFIG_HOME="$XDG_STATE_HOME/startup-config"
    mkdir -p "$XDG_CONFIG_HOME/omarpn-cli"
    startup=$XDG_CONFIG_HOME/omarpn-cli/startup.rpn
    printf '+\n42\n/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session boot' /dev/null >/dev/null
    printf '# initialize\n2 *\n9.80665 gravity sto\n' > "$startup"
    session=$(printf '/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session boot' /dev/null)
    [[ $session == *'X 1  84'*'RPN[boot]>'* ]]
    session=$(printf 'vars\n/results\n/history\n/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session boot --no-startup' /dev/null)
    [[ $session == *'X 1  84'*'gravity = 9.80665'*'42  →  42'* && $session != *'2 *'* ]]
    printf 'clear\n77 gravity sto\n1 0 /\n' > "$startup"
    session=$(printf 'gravity rcl\n/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session boot' /dev/null)
    [[ $session == *'startup.rpn:3: /: Division by zero'*'X 1  84'*'X 1  9.80665'* ]]
    printf '9.80665 gravity sto\n' > "$startup"
    printf 'undo\n/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session boot' /dev/null >/dev/null
    session=$(printf 'redo\n/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --session boot' /dev/null)
    [[ $session == *'X 1  84'*'X 1  9.80665'* ]]
    session=$(printf 'vars\n/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'gravity = 9.80665'* ]]
    session=$(printf 'vars\n/quit\n' | OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh --no-config' /dev/null)
    [[ $session != *'gravity = '* ]]
    [[ -z $("$cli" vars) ]]
    printf '« 2 * » twice sto\n' > "$startup"
    session=$(printf '7 twice\n/quit\n' |
        OMARPN_CLI="$cli" TERM=xterm timeout 5 script -qec '"$OMARPN_CLI" --fresh' /dev/null)
    [[ $session == *'X 1  14'* ]]
else
    printf '%s\n' 'Skipping CLI PTY tests (requires Bash 4+, timeout, and util-linux script).'
fi
