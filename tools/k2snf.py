#!/usr/bin/env python3
"""k2snf.py IN OUT.trp [--index=N]

Modal logic K (also multi-modal K_m) satisfiability -> TRP++ SNF clauses.
The SNF problem is satisfiable iff the modal formula is satisfiable.

Input formats (chosen by content):
  TANCS   inputformula(name, hypothesis, F).  ...  (the TANCS comparisons):
          the hypotheses are conjoined, a conjecture C adds not C; global
          axioms are refused.  F uses ~ & | => <=> true false, box N : F
          and pos N : F (the diamond of agent N).
  ALC     (NOT F) (AND F ...) (OR F ...) (SOME R F) (ALL R F) *TOP* *BOTTOM*
          (the DL'98 concept satisfiability tests); a file of several
          concepts, each after a ";;; Size N" line, needs --index=N.

The encoding runs Ladner's depth-first search for a tree model.  The
formula is put in negation normal form; for every level d (nesting depth
of modal operators) and every subformula that occurs at level d there is
a label t<d>_<k>, and every atom p at level d is a proposition q<d>_p.
The state holds the worlds on the path from the root to the current
world, one per level:
  a<e>      the current world is at level >= e   (a<e+1> -> a<e>)
  r<d>_<i>  the world at level d has dealt with its i-th diamond
            (r<d>_<i+1> -> r<d>_<i>)
  labels    t -> conjuncts, t -> some disjunct     (always)
  root      the formula's label at level 0, a1 false, r0_1 false (initial)
In each step the current world at level d deals with its next diamond
<a>G: if its label is true, a child at level d+1 is made with G and every
H of a box [a]H that is true (step clauses); otherwise the step only marks
it as dealt with.  A world that has dealt with all its diamonds returns to
its parent; at the root the search is finished and stays so.  Labels of
the worlds below the current one keep their values.  Every step is forced
except the choice of the new child's labels, so a trace exists iff the
search succeeds iff the formula has a tree model.  The problem has no
eventualities.
"""
import re
import sys
import threading

# ---------------------------------------------------------------- parsing
# syntax trees: ('var', name) ('top',) ('bot',) ('not', F) ('and', [F..])
# ('or', [F..]) ('imp', F, G) ('iff', F, G) ('box', agent, F) ('dia', agent, F)


def parse_alc(text, index):
    if index is not None:
        parts = re.split(r'^;;; Size\s+(\d+)\s*$', text, flags=re.M)
        chunks = dict(zip(parts[1::2], parts[2::2]))
        if str(index) not in chunks:
            sys.exit('no ";;; Size %d" formula in the input' % index)
        text = chunks[str(index)]
    text = '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith(';'))
    toks = re.findall(r'\(|\)|[^\s()]+', text)
    pos = 0

    def expr():
        nonlocal pos
        t = toks[pos]
        pos += 1
        if t != '(':
            if t == '*TOP*':
                return ('top',)
            if t == '*BOTTOM*':
                return ('bot',)
            return ('var', t)
        op = toks[pos].upper()
        pos += 1
        if op in ('SOME', 'ALL'):
            role = toks[pos]
            pos += 1
            f = ('dia' if op == 'SOME' else 'box', role, expr())
        else:
            args = []
            while toks[pos] != ')':
                args.append(expr())
            if op == 'NOT' and len(args) == 1:
                f = ('not', args[0])
            elif op == 'AND':
                f = ('and', args)
            elif op == 'OR':
                f = ('or', args)
            else:
                sys.exit('unknown operator ' + op)
        if toks[pos] != ')':
            sys.exit('")" expected')
        pos += 1
        return f

    f = expr()
    if pos != len(toks):
        sys.exit('more than one formula; use --index=N')
    return f


def parse_tancs(text):
    text = '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('%'))
    toks = re.findall(r'<=>|=>|<=|[()~&|:,.]|[A-Za-z_][A-Za-z0-9_]*|\d+', text)
    pos = 0

    def peek():
        return toks[pos] if pos < len(toks) else None

    def take(t=None):
        nonlocal pos
        x = toks[pos]
        if t is not None and x != t:
            sys.exit('expected %s, found %s' % (t, x))
        pos += 1
        return x

    def iff():
        f = imp()
        while peek() == '<=>':
            take()
            f = ('iff', f, imp())
        return f

    def imp():
        f = disj()
        if peek() == '=>':
            take()
            return ('imp', f, imp())
        if peek() == '<=':
            take()
            return ('imp', imp(), f)
        return f

    def disj():
        args = [conj()]
        while peek() == '|':
            take()
            args.append(conj())
        return args[0] if len(args) == 1 else ('or', args)

    def conj():
        args = [unary()]
        while peek() == '&':
            take()
            args.append(unary())
        return args[0] if len(args) == 1 else ('and', args)

    def unary():
        t = take()
        if t == '~':
            return ('not', unary())
        if t == '(':
            f = iff()
            take(')')
            return f
        if t in ('box', 'pos'):
            agent = take()
            take(':')
            return ('box' if t == 'box' else 'dia', agent, unary())
        if t == 'true':
            return ('top',)
        if t == 'false':
            return ('bot',)
        if re.match(r'[A-Za-z_]', t):
            return ('var', t)
        sys.exit('unexpected ' + t)

    parts = []
    while peek() is not None:
        take('inputformula')
        take('(')
        take()
        take(',')
        role = take()
        take(',')
        f = iff()
        take(')')
        take('.')
        if role in ('hypothesis', 'hypotheses'):
            parts.append(f)
        elif role == 'conjecture':
            parts.append(('not', f))
        else:
            sys.exit('role %s is not supported (only local hypotheses)' % role)
    return ('and', parts)


# --------------------------------------------- negation normal form, shared

class Nodes:
    """hash-consed formulas in negation normal form:
    ('top',) ('bot',) ('lit', name, positive) ('and', ids) ('or', ids)
    ('box', agent, id) ('dia', agent, id)"""

    def __init__(self):
        self.table = {}
        self.node = []
        self.top = self.mk(('top',))
        self.bot = self.mk(('bot',))

    def mk(self, key):
        k = self.table.get(key)
        if k is None:
            k = self.table[key] = len(self.node)
            self.node.append(key)
        return k

    def junction(self, kind, ids):
        unit, zero = (self.top, self.bot) if kind == 'and' else (self.bot, self.top)
        out = set()
        for k in ids:
            n = self.node[k]
            if n[0] == kind:
                out.update(n[1])
            elif k != unit:
                out.add(k)
        if zero in out:
            return zero
        for k in out:
            n = self.node[k]
            if n[0] == 'lit' and self.table.get(('lit', n[1], not n[2])) in out:
                return zero
        if not out:
            return unit
        if len(out) == 1:
            return next(iter(out))
        return self.mk((kind, tuple(sorted(out))))

    def modal(self, kind, agent, k):
        if kind == 'box' and k == self.top:
            return self.top
        if kind == 'dia' and k == self.bot:
            return self.bot
        return self.mk((kind, agent, k))

    def nnf(self, f, pos=True):
        op = f[0]
        if op == 'var':
            return self.mk(('lit', f[1], pos))
        if op == 'top':
            return self.top if pos else self.bot
        if op == 'bot':
            return self.bot if pos else self.top
        if op == 'not':
            return self.nnf(f[1], not pos)
        if op in ('and', 'or'):
            kind = op if pos else ('or' if op == 'and' else 'and')
            return self.junction(kind, [self.nnf(g, pos) for g in f[1]])
        if op == 'imp':
            return self.nnf(('or', [('not', f[1]), f[2]]), pos)
        if op == 'iff':
            return self.nnf(('and', [('imp', f[1], f[2]), ('imp', f[2], f[1])]), pos)
        if op in ('box', 'dia'):
            kind = op if pos else ('dia' if op == 'box' else 'box')
            return self.modal(kind, str(f[1]), self.nnf(f[2], pos))
        sys.exit('unknown formula ' + op)


# ----------------------------------------------------------------- encoding

NAMES = {}


def name(s):
    """a proposition name for the atom s, different for different atoms"""
    if s not in NAMES:
        base = re.sub(r'[^a-z0-9_]', '_', s.lower())
        n, k = base, 1
        while n in NAMES.values():
            k += 1
            n = '%s_%d' % (base, k)
        NAMES[s] = n
    return NAMES[s]


def encode(N, root):
    # subformulas by level
    levels = [set()]
    todo = [(root, 0)]
    seen = {(root, 0)}
    while todo:
        k, d = todo.pop()
        while len(levels) <= d:
            levels.append(set())
        levels[d].add(k)
        n = N.node[k]
        subs = []
        if n[0] in ('and', 'or'):
            subs = [(c, d) for c in n[1]]
        elif n[0] in ('box', 'dia'):
            subs = [(n[2], d + 1)]
        for s in subs:
            if s not in seen:
                seen.add(s)
                todo.append(s)
    D = len(levels) - 1
    dias = [sorted(k for k in L if N.node[k][0] == 'dia') for L in levels]
    boxes = [sorted(k for k in L if N.node[k][0] == 'box') for L in levels]
    m = [len(x) for x in dias] + [0]

    def lit(k, d):
        n = N.node[k]
        if n[0] == 'top':
            return True
        if n[0] == 'bot':
            return False
        if n[0] == 'lit':
            return ('q%d_%s' % (d, name(n[1])), n[2])
        return ('t%d_%d' % (d, k), True)

    def a(e):
        return True if e <= 0 else False if e > D else ('a%d' % e, True)

    def r(d, i):
        return True if i <= 0 else ('r%d_%d' % (d, i), True)

    def neg(x):
        return (not x) if isinstance(x, bool) else (x[0], not x[1])

    out = []

    def clause(cur, nxt=(), kind='always'):
        body = []
        for x in cur:
            if x is True:
                return
            if x is not False:
                body.append(x[0] if x[1] else 'not ' + x[0])
        for x in nxt:
            if x is True:
                return
            if x is not False:
                body.append('next(%s)' % (x[0] if x[1] else 'not ' + x[0]))
        text = 'or([%s])' % ', '.join(body)
        out.append(text if kind == 'initial' else 'always(%s)' % text)

    def step(lhs, rhs):
        clause([neg(x) for x in lhs], [rhs])

    # initial state: the root, no world below it, nothing dealt with
    clause([lit(root, 0)], kind='initial')
    clause([neg(a(1))], kind='initial')
    clause([neg(r(0, 1))], kind='initial')
    # always: orders and labels
    for e in range(1, D):
        clause([neg(a(e + 1)), a(e)])
    for d in range(D + 1):
        for i in range(1, m[d]):
            clause([neg(r(d, i + 1)), r(d, i)])
        for k in sorted(levels[d]):
            n = N.node[k]
            if n[0] == 'and':
                for c in n[1]:
                    clause([neg(lit(k, d)), lit(c, d)])
            elif n[0] == 'or':
                clause([neg(lit(k, d))] + [lit(c, d) for c in n[1]])
    # steps of the search
    for d in range(D + 1):
        here = [a(d), neg(a(d + 1))]
        for i in range(1, m[d] + 1):
            cond = here + [r(d, i - 1), neg(r(d, i))]
            step(cond, r(d, i))
            k = dias[d][i - 1]
            _, agent, body = N.node[k]
            down = cond + [lit(k, d)]
            step(down, a(d + 1))
            if m[d + 1]:
                step(down, neg(r(d + 1, 1)))
            step(down, lit(body, d + 1))
            for b in boxes[d]:
                if N.node[b][1] == agent:
                    step(down + [lit(b, d)], lit(N.node[b][2], d + 1))
            stay = cond + [neg(lit(k, d))]
            step(stay, a(d))
            step(stay, neg(a(d + 1)))
        done = here + [r(d, m[d])]
        step(done, neg(a(d)) if d > 0 else neg(a(1)))
    # what keeps its value
    for e in range(1, D + 1):
        step([a(e + 1)], a(e))
        step([neg(a(e - 1))], neg(a(e)))
    for d in range(D + 1):
        for j in range(1, m[d] + 1):
            step([a(d), r(d, j)], r(d, j))
            step([a(d + 1), neg(r(d, j))], neg(r(d, j)))
            if j >= 2:
                step([a(d), neg(a(d + 1)), neg(r(d, j - 1))], neg(r(d, j)))
    for d in range(D + 1):
        props = set()
        for k in levels[d]:
            x = lit(k, d)
            if not isinstance(x, bool):
                props.add(x[0])
        for p in sorted(props):
            for x in ((p, True), (p, False)):
                step([a(d + 1), x], x)
                if m[d]:
                    step([a(d), neg(r(d, m[d])), x], x)
    if not out:
        out.append('always(or([t, not t]))')
    return 'and([\n' + ',\n'.join(out) + '\n]).\n', D


def main():
    files = [x for x in sys.argv[1:] if not x.startswith('--')]
    if len(files) != 2:
        sys.exit(__doc__)
    src, dst = files
    index = [int(x.split('=')[1]) for x in sys.argv if x.startswith('--index=')]
    text = open(src).read()
    if re.search(r'^\s*inputformula\s*\(', text, re.M):
        f = parse_tancs(text)
    else:
        f = parse_alc(text, index[0] if index else None)
    N = Nodes()
    root = N.nnf(f)
    snf, depth = encode(N, root)
    open(dst, 'w').write(snf)
    print(src, 'depth', depth, 'clauses', snf.count('\n') - 1)


if __name__ == '__main__':
    sys.setrecursionlimit(1000000)
    threading.stack_size(512 * 1024 * 1024)
    result = []

    def run():
        try:
            main()
        except SystemExit as e:
            result.append(e.code)
    t = threading.Thread(target=run)
    t.start()
    t.join()
    if result:
        sys.exit(result[0])
