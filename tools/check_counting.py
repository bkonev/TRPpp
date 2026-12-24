#!/usr/bin/env python3
"""Checks a certificate of the counting rule (trp++ --counting-certificate=FILE).

    check_counting.py [--solver PATH] [--layers] [--input FILE] CERTIFICATE

The certificate states that no path of the database from an initial state
completes R rounds of the eventualities. This script checks it with its own
encoding and an external SAT solver (CaDiCaL or any solver that answers with
exit code 10 or 20):

  counter      the counter clauses are exactly the definitions of the flags,
               the round signal and the latches for the goals and R given
               (regenerated here, not trusted);
  initiation   every initial state with a successor satisfies the invariant;
  consecution  every step from a state of the invariant ends in one;
  exclusion    no state with a successor satisfies the invariant and the
               last latch.

With --layers it also checks the translation into temporal resolution
(doc/hybrid_ideas/E_counting_and_loops.md, Theorem 1): with I_j the invariant
with the latches c_1..c_j true and the others false, I_0 holds initially, and
from I_j a step without a completed round stays in I_j, and a step with one
reaches I_{j+1}; and no state of I_R has a successor. Then step resolution
excludes I_R, each I_j and not q is a loop for the round signal q once I_{j+1}
is excluded, and R loop conclusions refute the database.

Before saturation the waiting literals are the rule's own (cnt_w<j>), defined
from the eventuality clauses listed in the certificate; the checker rebuilds
these definitions too.

With --input FILE (the problem, as SNF clauses; for an LTL formula, the output
of ltl2snf) it also checks that every premise and every eventuality clause is a
clause of the input. The certificate then refutes the input on its own. This
holds for --counting=thread (the default) and early, which work on the input
clauses.

What is not checked otherwise: that the premises and the eventuality clauses
belong to the input or follow from it. After augmentation (--counting=late)
they are clauses of TRP++'s database, derived by resolution, augmentation and
the other rules, and named by their ids; nor is it checked then that each goal
(l, w) is an eventuality literal with its waiting literal.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile


def parse(path):
    cert = {'goals': [], 'premises': [], 'counter': [], 'invariant': [], 'eventualities': []}
    for line in open(path):
        words = line.split()
        if not words or words[0] == 'c':
            continue
        key = words[0]
        if key == 'rounds':
            cert['rounds'] = int(words[1])
        elif key == 'goal':
            cert['goals'].append((words[1], words[2]))
        elif key in ('premise', 'counter'):
            rest = words[2:] if key == 'premise' else words[1:]
            kind, lits = rest[0], rest[1:]
            bar = lits.index('|')
            entry = (kind, tuple(lits[:bar]), tuple(lits[bar + 1:]))
            cert['premises' if key == 'premise' else 'counter'].append(entry)
        elif key == 'eventuality':
            bar = words.index('|')
            cert['eventualities'].append((tuple(words[1:bar]), words[bar + 1]))
        elif key == 'invariant':
            cert['invariant'].append(tuple(words[1:]))
        elif key == 'target':
            cert['target'] = words[1]
        else:
            raise ValueError('unknown line: ' + line.strip())
    return cert


def read_snf(path):
    """The clauses of a problem, as sets: (kind, now, next) for initial,
    universal and step clauses, and (present, literal) for eventuality
    clauses."""
    text = re.sub(r'[;%#][^\n]*', ' ', open(path).read())
    tokens = re.findall(r'[A-Za-z_]\w*|[()\[\],.]', text)
    if ''.join(tokens) != re.sub(r'\s+', '', text):
        raise ValueError('not a set of SNF clauses: ' + path)
    clauses, eventualities = set(), set()
    pos = 0

    def take(*expected):
        nonlocal pos
        for t in expected:
            if pos >= len(tokens) or tokens[pos] != t:
                raise ValueError('not a set of SNF clauses: %s expected in %s' % (t, path))
            pos += 1

    def literal():
        nonlocal pos
        sign = ''
        if tokens[pos] == 'not':
            sign = '-'
            pos += 1
        bracket = tokens[pos] == '('
        if bracket:
            pos += 1
        name = tokens[pos]
        pos += 1
        if bracket:
            take(')')
        return sign + name

    if tokens[:1] == ['order']:
        pos = tokens.index('.') + 1
    take('and', '(', '[')
    while tokens[pos] != ']':
        always = tokens[pos] == 'always'
        if always:
            take('always', '(')
        take('or', '(', '[')
        now, nxt, goal = [], [], None
        while tokens[pos] != ']':
            if tokens[pos] in ('next', 'sometime'):
                operator = tokens[pos]
                take(operator, '(')
                if operator == 'next':
                    nxt.append(literal())
                else:
                    goal = literal()
                take(')')
            else:
                now.append(literal())
            if tokens[pos] == ',':
                take(',')
        take(']', ')')
        if always:
            take(')')
        if goal is not None:
            eventualities.add((frozenset(now), goal))
        else:
            kind = 'initial' if not always else 'step' if nxt else 'universal'
            clauses.add((kind, frozenset(now), frozenset(nxt)))
        if tokens[pos] == ',':
            take(',')
    take(']', ')', '.')
    return clauses, eventualities


def neg(lit):
    return lit[1:] if lit.startswith('-') else '-' + lit


def counter_clauses(goals, rounds, prefix, eventualities=()):
    """The counter of countingrule.h, as (kind, now, next) with sorted literals.
    With eventualities (before saturation), also the rule's own waiting
    literals: D or l or w for each eventuality clause, not w or next(l or w)."""
    e = lambda j: '%s_e%d' % (prefix, j)
    d = lambda j: '%s_d%d' % (prefix, j)
    c = lambda i: '%s_c%d' % (prefix, i)
    q = prefix + '_q'
    out = []
    add = lambda kind, now, nxt=(): out.append((kind, tuple(sorted(now)), tuple(sorted(nxt))))
    if eventualities:
        for present, l in eventualities:
            for gl, w in goals:
                if gl == l:
                    add('universal', list(present) + [l, w])
        for l, w in goals:
            add('step', [neg(w)], [l, w])
    for j, (l, w) in enumerate(goals):
        add('universal', [neg(e(j)), d(j), neg(w), l])
        add('universal', [e(j), neg(d(j))])
        add('universal', [e(j), w])
        add('universal', [e(j), neg(l)])
        add('universal', [neg(q), e(j)])
        add('initial', [neg(d(j))])
        add('step', [neg(e(j)), q], [d(j)])
        add('step', [neg(q)], [neg(d(j))])
        add('step', [e(j)], [neg(d(j))])
    add('universal', [q] + [neg(e(j)) for j in range(len(goals))])
    for i in range(1, rounds + 1):
        add('initial', [neg(c(i))])
        add('step', [neg(c(i))], [c(i)])
        add('step', ([neg(q)] if i == 1 else [neg(c(i - 1)), neg(q)]), [c(i)])
        add('step', [c(i), q], [neg(c(i))])
        if i > 1:
            add('step', [c(i), c(i - 1)], [neg(c(i))])
    return out


class Encoding:
    def __init__(self):
        self.var = {}

    def lit(self, name, time):
        positive = not name.startswith('-')
        atom = name if positive else name[1:]
        v = self.var.setdefault((atom, time), len(self.var) + 1)
        return v if positive else -v

    def fresh(self):
        v = len(self.var) + 1
        self.var[('#', v)] = v
        return v

    def clause(self, lits, time):
        return [self.lit(x, time) for x in lits]

    def database(self, clauses, initial):
        """Universal clauses at times 0 and 1, step clauses from 0 to 1, and
        (if initial) initial clauses at time 0."""
        out = []
        for kind, now, nxt in clauses:
            if kind == 'universal':
                out.append(self.clause(now, 0))
                out.append(self.clause(now, 1))
            elif kind == 'step':
                out.append(self.clause(now, 0) + self.clause(nxt, 1))
            elif initial:
                out.append(self.clause(now, 0))
        return out

    def negation(self, cnf, time):
        """Clauses that hold iff some clause of cnf is false at time."""
        out, selectors = [], []
        for c in cnf:
            s = self.fresh()
            selectors.append(s)
            out += [[-s, -self.lit(x, time)] for x in c]
        return out + [selectors]


def unsatisfiable(solver, clauses):
    n = max([abs(l) for c in clauses for l in c] + [1])
    with tempfile.NamedTemporaryFile('w', suffix='.cnf', delete=False) as f:
        f.write('p cnf %d %d\n' % (n, len(clauses)))
        for c in clauses:
            f.write(' '.join(map(str, c)) + ' 0\n')
        name = f.name
    try:
        r = subprocess.run([solver, '-q', name], stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL).returncode
    finally:
        os.remove(name)
    if r not in (10, 20):
        raise RuntimeError('the SAT solver failed (exit code %d)' % r)
    return r == 20


def layer(invariant, j, latch_index):
    """The invariant with the latches c_1..c_j true and the others false."""
    out = []
    for c in invariant:
        rest, satisfied = [], False
        for x in c:
            atom = x.lstrip('-')
            i = latch_index(atom)
            if i is None:
                rest.append(x)
            elif (i <= j) == (not x.startswith('-')):
                satisfied = True
        if not satisfied:
            out.append(rest)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('certificate')
    ap.add_argument('--solver', default=os.environ.get('CADICAL') or shutil.which('cadical'))
    ap.add_argument('--layers', action='store_true', help='also check the translation into loops')
    ap.add_argument('--input', metavar='FILE',
                    help='also check that the premises are clauses of this problem (SNF)')
    a = ap.parse_args()
    if not a.solver:
        sys.exit('no SAT solver: give --solver or set CADICAL')
    cert = parse(a.certificate)
    R, goals, target = cert['rounds'], cert['goals'], cert['target']
    suffix = '_c%d' % R
    if not target.endswith(suffix):
        sys.exit('FAIL: the target is not the last latch')
    prefix = target[:-len(suffix)]
    results = []

    own = any(w.startswith(prefix + '_w') for _, w in goals)
    if own:
        # the waiting literals are the rule's own: cnt_w0, cnt_w1, ... in the
        # order of the goals, each defined from the eventuality clauses
        results.append(('own waiting literals',
                        [w for _, w in goals] == ['%s_w%d' % (prefix, j) for j in range(len(goals))]
                        and all(any(l == g for g, _ in goals) for _, l in cert['eventualities'])))
    expected = counter_clauses(goals, R, prefix, cert['eventualities'] if own else ())
    given = [(k, tuple(sorted(n)), tuple(sorted(x))) for k, n, x in cert['counter']]
    results.append(('counter', sorted(expected) == sorted(given)))
    # the counter symbols must be new: not in the premises or the goals
    names = {x.lstrip('-') for _, n, x in cert['premises'] for x in n + x}
    names |= {x.lstrip('-') for g in goals for x in g if not (own and x.startswith(prefix + '_w'))}
    names |= {x.lstrip('-') for d, l in cert['eventualities'] for x in d + (l,)}
    results.append(('counter symbols new',
                    not any(x.startswith(prefix + '_') for x in names)))

    if a.input:
        clauses, eventualities = read_snf(a.input)
        foreign = [p for p in cert['premises']
                   if (p[0], frozenset(p[1]), frozenset(p[2])) not in clauses]
        # without waiting literals of its own, the goals are not the input's
        results.append(('premises are in the input', own and not foreign and all(
            (frozenset(d), l) in eventualities for d, l in cert['eventualities'])))

    enc = Encoding()
    everything = cert['premises'] + cert['counter']
    inv = cert['invariant']
    base = enc.database(everything, initial=False)
    with_init = enc.database(everything, initial=True)
    results.append(('initiation', unsatisfiable(a.solver, with_init + enc.negation(inv, 0))))
    results.append(('consecution', unsatisfiable(
        a.solver, base + [enc.clause(c, 0) for c in inv] + enc.negation(inv, 1))))
    results.append(('exclusion', unsatisfiable(
        a.solver, base + [enc.clause(c, 0) for c in inv] + [[enc.lit(target, 0)]])))

    if a.layers:
        def latch_index(atom):
            if atom.startswith(prefix + '_c') and atom[len(prefix) + 2:].isdigit():
                return int(atom[len(prefix) + 2:])
            return None
        loops = [x for x in everything
                 if not any(latch_index(y.lstrip('-')) is not None for y in x[1] + x[2])]
        lb = enc.database(loops, initial=False)
        li = enc.database(loops, initial=True)
        q = enc.lit(prefix + '_q', 0)
        layers = [layer(inv, j, latch_index) for j in range(R + 1)]
        ok = unsatisfiable(a.solver, li + enc.negation(layers[0], 0))
        for j in range(R):
            here = [enc.clause(c, 0) for c in layers[j]]
            ok = ok and unsatisfiable(a.solver, lb + here + [[-q]] + enc.negation(layers[j], 1))
            ok = ok and unsatisfiable(a.solver, lb + here + [[q]] + enc.negation(layers[j + 1], 1))
        # the last layer may have states, but none with a successor
        ok = ok and unsatisfiable(a.solver, lb + [enc.clause(c, 0) for c in layers[R]])
        results.append(('layers (%d loops for %s)' % (R, prefix + '_q'), ok))

    for name, ok in results:
        print('%-28s %s' % (name, 'ok' if ok else 'FAIL'))
    print('premises %d, counter clauses %d, invariant clauses %d, rounds %d'
          % (len(cert['premises']), len(cert['counter']), len(inv), R))
    sys.exit(0 if all(ok for _, ok in results) else 1)


if __name__ == '__main__':
    main()
