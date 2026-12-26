#!/usr/bin/env python3
"""qbf2snf.py IN.qdimacs OUT.trp

Quantified Boolean formula (prenex CNF, QDIMACS) -> TRP++ SNF clauses.
The SNF problem is satisfiable iff the QBF is true.

The encoding walks through all values of the universal variables in the
order of a binary counter.  With the universal variables u1, ..., uk in
prefix order (u1 outermost), uk is the lowest bit:
  matrix clause                    -> always(clause)
  counter starts at 0              -> or([not ui])  for every i
  ui flips iff u(i+1) ... uk true  -> carry ci = u(i+1) & ... & uk (always),
                                      ui & ci -> next(not ui), ...
  existential y after um           -> y keeps its value unless um flips:
                                      not cm & y -> next(y), ...
  existential y before u1 or free  -> y never changes
In each run of 2^k steps every value of the universal variables occurs
once, and an existential variable changes only when a universal variable
quantified before it changes, so its values form a Skolem function: the
problem has a trace iff the QBF is true.  After 2^k steps the counter
starts again at 0.  Variables that occur in no clause are left out.  The
problem has no eventualities.
"""
import sys


def read_qdimacs(path):
    prefix = []         # [quantifier, [vars]]
    clauses = []
    cur = []
    for line in open(path):
        t = line.split()
        if not t or t[0][0] == 'c' or t[0] == 'p':      # comments may be c...
            continue
        if t[0] in ('a', 'e'):
            vs = [int(x) for x in t[1:] if x != '0']
            if prefix and prefix[-1][0] == t[0]:
                prefix[-1][1].extend(vs)
            else:
                prefix.append([t[0], vs])
            continue
        for x in t:
            x = int(x)
            if x == 0:
                clauses.append(cur)
                cur = []
            else:
                cur.append(x)
    if cur:
        clauses.append(cur)
    return prefix, clauses


def convert(prefix, clauses):
    cls = []
    for c in clauses:
        s = set(c)
        if any(-x in s for x in s):
            continue            # tautology
        cls.append(sorted(s, key=abs))
    used = {abs(x) for c in cls for x in c}
    universal = []          # in prefix order
    outer = {}              # existential var -> index of the last universal before it (0: none)
    quantified = set()
    for q, vs in prefix:
        for v in vs:
            if v in quantified:
                sys.exit('variable %d is quantified twice' % v)
            quantified.add(v)
            if v not in used:
                continue
            if q == 'a':
                universal.append(v)
            else:
                outer[v] = len(universal)
    for v in used - quantified:
        outer[v] = 0        # free variables are outermost existential ones
    k = len(universal)
    out = []

    def lit(x):
        return ('not x%d' % -x) if x < 0 else 'x%d' % x

    def carry(i):
        """the carry into u_i (1-based), as a literal text, or True"""
        if i == k:
            return True
        if i == k - 1:
            return 'x%d' % universal[k - 1]
        return 'c%d' % i

    def neg(t):
        return t[4:] if t.startswith('not ') else 'not ' + t

    for c in cls:
        out.append('always(or([%s]))' % ', '.join(lit(x) for x in c))
    for i in range(1, k - 1):
        ci, u, cn = 'c%d' % i, 'x%d' % universal[i], carry(i + 1)
        out.append('always(or([not %s, %s]))' % (ci, u))
        out.append('always(or([not %s, %s]))' % (ci, cn))
        out.append('always(or([%s, not %s, %s]))' % (ci, u, neg(cn)))
    for i in range(1, k + 1):
        u = 'x%d' % universal[i - 1]
        out.append('or([not %s])' % u)
        c = carry(i)
        if c is True:
            out.append('always(or([not %s, next(not %s)]))' % (u, u))
            out.append('always(or([%s, next(%s)]))' % (u, u))
        else:
            out.append('always(or([not %s, not %s, next(not %s)]))' % (u, c, u))
            out.append('always(or([%s, not %s, next(%s)]))' % (u, c, u))
            out.append('always(or([not %s, %s, next(%s)]))' % (u, c, u))
            out.append('always(or([%s, %s, next(not %s)]))' % (u, c, u))
    for v in sorted(outer):
        y = 'x%d' % v
        m = outer[v]
        if m == 0:
            out.append('always(or([not %s, next(%s)]))' % (y, y))
            out.append('always(or([%s, next(not %s)]))' % (y, y))
        elif carry(m) is not True:
            c = carry(m)
            out.append('always(or([%s, not %s, next(%s)]))' % (c, y, y))
            out.append('always(or([%s, %s, next(not %s)]))' % (c, y, y))
    if not out:
        out.append('always(or([t, not t]))')
    return 'and([\n' + ',\n'.join(out) + '\n]).\n', k, len(outer)


if __name__ == '__main__':
    files = [a for a in sys.argv[1:] if not a.startswith('--')]
    if len(files) != 2:
        sys.exit(__doc__)
    src, dst = files
    text, k, e = convert(*read_qdimacs(src))
    open(dst, 'w').write(text)
    print(src, 'universal', k, 'existential', e, 'clauses', text.count('\n') - 1)
