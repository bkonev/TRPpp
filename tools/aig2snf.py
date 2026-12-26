#!/usr/bin/env python3
"""aig2snf.py IN.aig OUT.trp [--no-coi] [--max-clauses=N]

AIGER 1.9 (binary or ASCII) with a justice property -> TRP++ SNF clauses.
The SNF problem is satisfiable iff there is an infinite trace from an initial
state that satisfies the invariant constraints in every state and every
justice literal (of the first justice property) and every fairness literal
infinitely often: iff the liveness property fails.

  input i, latch l, AND gate a     -> propositions i<n>, l<n>, a<n>
  a = b & c                        -> always(or([not a, b])), always(or([not a, c])),
                                      always(or([a, not b, not c]))
  latch l, next f                  -> always(or([not f, next(l)])), always(or([f, next(not l)]))
  reset 0 / 1 / uninitialised      -> or([not l]) / or([l]) / nothing
  constraint c                     -> always(or([c]))
  justice or fairness literal j    -> always(or([sometime(j)]))

With the cone of influence (default), only the variables that the
constraints, justice and fairness literals depend on are kept; the others
can always be given values, so the result is equisatisfiable.
With --max-clauses=N, nothing is written if the result has more than N clauses.

Used for the liveness circuits of the hardware model checking competitions
(doc/liveness_circuits.md).
"""
import sys


def read_aiger(path):
    data = open(path, 'rb').read()
    nl = data.index(b'\n')
    header = data[:nl].split()
    kind = header[0]
    nums = [int(x) for x in header[1:]] + [0] * 8
    M, I, L, O, A, B, C, J, F = nums[:9]
    pos = nl + 1

    def line():
        nonlocal pos
        e = data.index(b'\n', pos)
        s = data[pos:e]
        pos = e + 1
        return s.split()

    binary = kind == b'aig'
    if not binary and kind != b'aag':
        raise SystemExit('not AIGER: ' + path)
    inputs = []
    if binary:
        inputs = [2 * (k + 1) for k in range(I)]
    else:
        inputs = [int(line()[0]) for _ in range(I)]
    latches = []    # (lit, next, reset)
    for k in range(L):
        t = [int(x) for x in line()]
        if binary:
            lit = 2 * (I + k + 1)
            nxt = t[0]
            reset = t[1] if len(t) > 1 else 0
        else:
            lit, nxt = t[0], t[1]
            reset = t[2] if len(t) > 2 else 0
        latches.append((lit, nxt, reset))
    for _ in range(O):
        line()
    for _ in range(B):
        line()
    constraints = [int(line()[0]) for _ in range(C)]
    jsizes = [int(line()[0]) for _ in range(J)]
    justice = [[int(line()[0]) for _ in range(n)] for n in jsizes]
    fairness = [int(line()[0]) for _ in range(F)]
    ands = []       # (lhs, rhs0, rhs1)
    if binary:
        def number():
            nonlocal pos
            x, shift = 0, 0
            while True:
                b = data[pos]
                pos += 1
                x |= (b & 0x7f) << shift
                if b < 0x80:
                    return x
                shift += 7
        for k in range(A):
            lhs = 2 * (I + L + k + 1)
            r0 = lhs - number()
            r1 = r0 - number()
            ands.append((lhs, r0, r1))
    else:
        for _ in range(A):
            t = [int(x) for x in line()]
            ands.append((t[0], t[1], t[2]))
    return dict(M=M, inputs=inputs, latches=latches, constraints=constraints,
                justice=justice, fairness=fairness, ands=ands)


def convert(aig, coi=True):
    names = {}
    for i in aig['inputs']:
        names[i >> 1] = 'i%d' % (i >> 1)
    for (l, _, _) in aig['latches']:
        names[l >> 1] = 'l%d' % (l >> 1)
    for (a, _, _) in aig['ands']:
        names[a >> 1] = 'a%d' % (a >> 1)
    gate = {a >> 1: (b, c) for (a, b, c) in aig['ands']}
    latch = {l >> 1: (n, r) for (l, n, r) in aig['latches']}
    goals = aig['justice'][0] if aig['justice'] else []
    roots = list(aig['constraints']) + list(goals) + list(aig['fairness'])
    keep = set()
    if coi:
        stack = [r >> 1 for r in roots]
        while stack:
            v = stack.pop()
            if v == 0 or v in keep:
                continue
            keep.add(v)
            if v in gate:
                stack += [gate[v][0] >> 1, gate[v][1] >> 1]
            elif v in latch:
                stack.append(latch[v][0] >> 1)
    else:
        keep = set(names)
    out = []

    def lit(x):
        """a literal of the current state, or True/False for the constants"""
        if x >> 1 == 0:
            return bool(x & 1)
        s = names[x >> 1]
        return ('not ' + s) if x & 1 else s

    def neg(x):
        return x ^ 1

    def clause(lits, nxt=(), kind='always'):
        body = []
        for x in lits:
            v = lit(x)
            if v is True:
                return              # satisfied
            if v is False:
                continue
            body.append(v)
        for x in nxt:
            v = lit(x)
            if v is True:
                return
            if v is False:
                continue
            body.append('next(%s)' % v)
        text = 'or([%s])' % ', '.join(body)
        out.append(text if kind == 'initial' else 'always(%s)' % text)

    for v in sorted(keep):
        x = 2 * v
        if v in gate:
            b, c = gate[v]
            clause([neg(x), b])
            clause([neg(x), c])
            clause([x, neg(b), neg(c)])
        elif v in latch:
            n, r = latch[v]
            clause([neg(n)], [x])
            clause([n], [neg(x)])
            if r == 0:
                clause([neg(x)], kind='initial')
            elif r == 1:
                clause([x], kind='initial')
    for c in aig['constraints']:
        clause([c])
    for j in list(goals) + list(aig['fairness']):
        v = lit(j)
        if v is True:
            continue
        if v is False:
            out.append('or([])')    # never true: no fair trace
            continue
        out.append('always(or([sometime(%s)]))' % v)
    if not out:
        out.append('always(or([t, not t]))')
    return 'and([\n' + ',\n'.join(out) + '\n]).\n', len(keep)


if __name__ == '__main__':
    files = [a for a in sys.argv[1:] if not a.startswith('--')]
    if len(files) != 2:
        sys.exit(__doc__)
    src, dst = files
    limit = [int(a.split('=')[1]) for a in sys.argv if a.startswith('--max-clauses=')]
    text, kept = convert(read_aiger(src), '--no-coi' not in sys.argv)
    clauses = text.count('\n') - 1
    if limit and clauses > limit[0]:
        print(src, 'variables kept', kept, 'clauses', clauses, 'SKIPPED')
    else:
        open(dst, 'w').write(text)
        print(src, 'variables kept', kept, 'clauses', clauses)
