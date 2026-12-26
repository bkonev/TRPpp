#!/usr/bin/env python3
"""qbfgen.py calibrate D V SEED          print the clause count near 50% true
   qbfgen.py make D V M N SEED OUTDIR    write N instances, print their truth values
   qbfgen.py solve FILE.qdimacs          print the truth value of a QBF

Random QBFs, model B of Gent and Walsh (1999): the prefix is
forall X1 exists Y1 ... forall XD exists YD with V variables in every block;
each clause has 4 different variables chosen uniformly, random signs, and at
least 2 existential literals (other clauses are drawn again).  Truth values
come from a small QDPLL (unit propagation, universal reduction)."""
import os
import random
import sys


def prefix(D, V):
    blocks = []
    n = 0
    for _ in range(D):
        for q in 'ae':
            blocks.append((q, list(range(n + 1, n + V + 1))))
            n += V
    return blocks, n


def gen(D, V, M, rng):
    blocks, n = prefix(D, V)
    quant = {v: q for q, vs in blocks for v in vs}
    cls = []
    while len(cls) < M:
        vs = rng.sample(range(1, n + 1), 4)
        if sum(quant[v] == 'e' for v in vs) < 2:
            continue
        cls.append([v if rng.random() < 0.5 else -v for v in vs])
    return blocks, n, cls


def solve(blocks, cls):
    order = [(q, v) for q, vs in blocks for v in vs]
    level = {v: i for i, (q, v) in enumerate(order)}
    quant = {v: q for q, v in order}

    def simplify(cls, x):
        out = []
        for c in cls:
            if x in c:
                continue
            out.append([y for y in c if y != -x])
        return out

    def reduce(c):
        # universal reduction: drop universal literals after every existential one
        ex = [level[abs(y)] for y in c if quant[abs(y)] == 'e']
        last = max(ex) if ex else -1
        return [y for y in c if quant[abs(y)] == 'e' or level[abs(y)] < last]

    def rec(cls, i):
        while True:
            cls = [reduce(c) for c in cls]
            if any(not c for c in cls):
                return False
            if not cls:
                return True
            unit = next((c[0] for c in cls if len(c) == 1), None)
            if unit is None:
                break
            cls = simplify(cls, unit)
        free = {abs(y) for c in cls for y in c}
        while order[i][1] not in free:
            i += 1
        q, v = order[i]
        for x in (v, -v):
            r = rec(simplify(cls, x), i + 1)
            if q == 'e' and r:
                return True
            if q == 'a' and not r:
                return False
        return q == 'a'

    return rec(cls, 0)


def read(path):
    """a QDIMACS file -> (blocks, clauses); free variables are outermost existential"""
    blocks, cls, cur, seen = [], [], [], set()
    for line in open(path):
        t = line.split()
        if not t or t[0][0] == 'c' or t[0] == 'p':      # comments may be c...
            continue
        if t[0] in ('a', 'e'):
            vs = [int(x) for x in t[1:] if x != '0']
            seen.update(vs)
            if blocks and blocks[-1][0] == t[0]:
                blocks[-1][1].extend(vs)
            else:
                blocks.append((t[0], vs))
            continue
        for x in map(int, t):
            if x == 0:
                cls.append(cur)
                cur = []
            else:
                cur.append(x)
    if cur:
        cls.append(cur)
    free = sorted({abs(x) for c in cls for x in c} - seen)
    if free:
        blocks.insert(0, ('e', free))
    cls = [sorted(set(c)) for c in cls if not any(-x in c for x in c)]
    return blocks, cls


def write(path, blocks, n, cls, note):
    with open(path, 'w') as f:
        f.write('c %s\np cnf %d %d\n' % (note, n, len(cls)))
        for q, vs in blocks:
            f.write('%s %s 0\n' % (q, ' '.join(map(str, vs))))
        for c in cls:
            f.write(' '.join(map(str, c)) + ' 0\n')


if __name__ == '__main__':
    sys.setrecursionlimit(100000)
    if len(sys.argv) < 3 or sys.argv[1] not in ('calibrate', 'make', 'solve'):
        sys.exit(__doc__)
    if sys.argv[1] == 'solve':
        print(sys.argv[2], 'true' if solve(*read(sys.argv[2])) else 'false')
    elif sys.argv[1] == 'calibrate':
        D, V, seed = map(int, sys.argv[2:5])
        rng = random.Random(seed)
        lo, hi = 1, 40 * D * V
        while hi - lo > 1:
            mid = (lo + hi) // 2
            t = sum(solve(*gen(D, V, mid, rng)[0::2]) for _ in range(30))
            print('M', mid, 'true', t, '/ 30', flush=True)
            if t >= 15:
                lo = mid
            else:
                hi = mid
        print('D', D, 'V', V, 'M', lo)
    else:
        D, V, M, N, seed = map(int, sys.argv[2:7])
        out = sys.argv[7]
        os.makedirs(out, exist_ok=True)
        rng = random.Random(seed)
        for k in range(1, N + 1):
            blocks, n, cls = gen(D, V, M, rng)
            name = 'qbfB-d%d-v%d-m%d-%02d' % (D, V, M, k)
            write(os.path.join(out, name + '.qdimacs'), blocks, n, cls,
                  'model B, D=%d V=%d M=%d seed=%d #%d' % (D, V, M, seed, k))
            print(name, 'true' if solve(blocks, cls) else 'false', flush=True)
