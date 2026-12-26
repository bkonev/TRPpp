#!/usr/bin/env python3
"""Tests of trp_check, the proof checker of TRP++.

    test_trp_check.py [--checker ./trp_check] [--rounds N] [--seed S] [--jobs J]
    test_trp_check.py --speed STEPS      time for a proof with that many r steps

1. Hand-made proofs for every rule, and wrong lines with the expected reason.
2. Systematic changes of these proofs. A small second checker, written in this
   file (class Second), must give the same verdict for each of them.
3. Random small problems. A brute force search decides them; a small prover
   makes proofs (all rules, including counters and induction) which must be
   accepted for the unsatisfiable ones. Randomly changed proofs of satisfiable
   problems must never be accepted, and, what is stronger, every fact that the
   checker let pass before the line it rejected must be true in random models
   of the problem, after these are expanded to the introduced propositions as
   the format describes it.
4. Models from the brute force search, and changed ones, are compared with an
   evaluation in this file.
5. Random bytes in the proof, the model or the problem; the program must end
   properly (use a checker compiled with -fsanitize=address,undefined).
"""
import argparse, itertools, os, random, re, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

ARGS = None
RUNS = 0


# --------------------------------------------------------------------- running
def run(problem, text, directory):
    global RUNS
    RUNS += 1
    base = os.path.join(directory, "t%d" % RUNS)
    if isinstance(text, str):
        text = text.encode("utf-8")
    if isinstance(problem, str):
        problem = problem.encode("utf-8")
    with open(base + ".snf", "wb") as f:
        f.write(problem)
    with open(base + ".prf", "wb") as f:
        f.write(text)
    p = subprocess.run([ARGS.checker, base + ".snf", base + ".prf"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    os.unlink(base + ".snf")
    os.unlink(base + ".prf")
    out = p.stdout.decode("utf-8", "replace")
    err = p.stderr.decode("utf-8", "replace")
    ok = ((p.returncode == 0 and out in ("VERIFIED Unsatisfiable\n", "VERIFIED Satisfiable\n"))
          or (p.returncode == 1 and re.match(r"REJECTED: line \d+: .+\n\Z", out))
          or (p.returncode == 2 and out == "" and err.startswith(("trp_check:", "usage:"))))
    if not ok or "Sanitizer" in err or "runtime error" in err:
        raise SystemExit("BAD RUN %d\n%s\n%s\n%s" % (p.returncode, out, err, text[:3000]))
    return p.returncode, (out or err).strip()


def rejected_line(answer):
    return int(re.match(r"REJECTED: line (\d+)", answer).group(1))


# -------------------------------------------------------------------- problems
# A literal is a number, propositions 1..n have the names below. A clause is
# (kind, frozenset, frozenset); for E the second set has one literal.
NAMES = ["", "p", "q_1", "r", "s", "t", "u"]


def cl(kind, now=(), nxt=()):
    return (kind, frozenset(now), frozenset(nxt))


def snf(clauses, rng=None):
    def lit(l):
        if l > 0:
            return NAMES[l]
        return ("not(%s)" if rng and rng.random() < .3 else "not %s") % NAMES[-l]
    out = []
    for kind, now, nxt in clauses:
        now, nxt = list(now), list(nxt)
        if rng:
            rng.shuffle(now), rng.shuffle(nxt)
        parts = [lit(l) for l in now]
        parts += [("next(%s)" if kind == "S" else "sometime(%s)") % lit(l) for l in nxt]
        body = "or([%s])" % ", ".join(parts)
        out.append(body if kind == "I" else "always(%s)" % body)
    return "and([\n  %s\n]).\n" % ",\n  ".join(out)


def sat(lits, val):  # val: tuple of booleans, index 0 unused
    return any(val[abs(l)] == (l > 0) for l in lits)


def valuations(n):
    return [(None,) + v for v in itertools.product((False, True), repeat=n)]


class Graph:
    """States of the brute force: a valuation and the set of eventualities that
    are pending. The problem is satisfiable iff there is a reachable cycle in
    which every eventuality is not pending at least once."""

    def __init__(self, clauses, n):
        self.ev = [c for c in clauses if c[0] == "E"]
        vals = [v for v in valuations(n) if all(sat(c[1], v) for c in clauses if c[0] == "U")]
        step = [c for c in clauses if c[0] == "S"]
        succ = {v: [w for w in vals if all(sat(c[1], v) or sat(c[2], w) for c in step)] for v in vals}
        self.init = [(v, self.pend(frozenset(), v)) for v in vals if all(sat(c[1], v) for c in clauses if c[0] == "I")]
        self.next = {}
        todo = list(self.init)
        while todo:
            s = todo.pop()
            if s in self.next:
                continue
            self.next[s] = [(w, self.pend(s[1], w)) for w in succ[s[0]]]
            todo += self.next[s]
        self.reach = {}
        for s in self.next:  # reachability by at least one step
            seen, todo = set(), list(self.next[s])
            while todo:
                t = todo.pop()
                if t not in seen:
                    seen.add(t)
                    todo += self.next[t]
            self.reach[s] = seen
        self.good = []  # states on a fair cycle
        for s in self.next:
            if s in self.reach[s]:
                scc = [t for t in self.reach[s] if s in self.reach[t]]
                if all(any(k not in t[1] for t in scc) for k in range(len(self.ev))):
                    self.good.append(s)

    def pend(self, pending, v):
        return frozenset(k for k, c in enumerate(self.ev)
                         if (k in pending or not sat(c[1], v)) and not sat(c[2], v))

    def walk(self, rng, start, goal):  # a random path from start (excluded) to goal(included), >= 1 step
        path, s = [], start
        for _ in range(rng.randrange(3)):
            t = rng.choice(self.next[s])
            if goal not in self.reach[t]:
                break
            path.append(t)
            s = t
        if path and s == goal:
            return path
        before = {}
        todo = [s]
        for u in todo:
            for t in rng.sample(self.next[u], len(self.next[u])):
                if t not in before:
                    before[t] = u
                    todo.append(t)
        back = [goal]
        while before[back[-1]] != s:
            back.append(before[back[-1]])
        return path + back[::-1]

    def model(self, rng):  # (list of valuations, index to go back to)
        starts = [(i, g) for i in self.init for g in self.good if i == g or g in self.reach[i]]
        if not starts:
            return None
        i, g = rng.choice(starts)
        path = [i] if i == g else [i] + self.walk(rng, i, g)
        back = len(path) - 1
        scc = [t for t in self.reach[g] if g in self.reach[t]]
        s = g
        for k in range(len(self.ev)):
            t = rng.choice([t for t in scc if k not in t[1]])
            path += self.walk(rng, s, t)
            s = t
        path += self.walk(rng, s, g)
        path.pop()  # g again
        return [v for v, _ in path], back


# ------------------------------------------------ evaluation by unrolling
def clause_true(c, states, back, truth):
    """truth(state, literal); the sequence is states[:back] + states[back:]^w"""
    k = len(states)
    at = lambda i: states[i if i < k else back + (i - back) % (k - back)]
    has = lambda lits, i: any(truth(at(i), l) for l in lits)
    kind, now, nxt = c
    if kind == "I":
        return has(now, 0)
    for i in range(k + 1):
        if has(now, i):
            continue
        if kind == "U" or kind == "S" and not has(nxt, i + 1):
            return False
        if kind == "E" and not any(has(nxt, j) for j in range(i, i + 2 * k + 2)):
            return False
    return True


# --------------------------------------------------------- the second checker
class Wrong(Exception):
    pass


def need(condition, why=""):
    if not condition:
        raise Wrong(why)


def number(word):
    need(re.match(r"(0|-?[1-9][0-9]*)\Z", word), "number " + word)
    need(abs(int(word)) < 2 ** 31)
    return int(word)


class Second:
    """The rules of the format once more, without any thought of speed. Facts
    are kept as sets of (literal, 0 or 1), 1 being the next state."""

    def __init__(self, clauses, text):
        self.problem = set((k, frozenset(self.name(l) for l in a), frozenset(self.name(l) for l in b)) for k, a, b in clauses)
        self.problem_names = set(NAMES[abs(l)] for c in clauses for s in c[1:] for l in s)
        self.names, self.used, self.ids, self.facts = {}, set(), set(), {}
        self.wait, self.allowed = {}, set()
        self.text = text.encode("utf-8") if isinstance(text, str) else text
        self.clauses = clauses

    @staticmethod
    def name(l):
        return (l > 0, NAMES[abs(l)])

    def verdict(self):
        try:
            return self.check()
        except Wrong:
            return None

    def check(self):
        need(self.text.endswith(b"\n"))
        need(not re.search(rb"[\x00-\x08\x0b-\x1f\x7f]", self.text))
        lines = self.text.decode("latin-1").split("\n")[:-1]
        head = re.split(r"[ \t]+", lines[0])
        need(head in (["trp-proof", "1"], ["trp-model", "1"]))
        self.lines = []
        for t in lines[1:]:
            w = re.split(r"[ \t]+", t)
            if w[0] == "c" and len(w) > 1 or t == "c":
                self.lines.append(("c?", w, t))
            else:
                need(t == "" or "" not in w, "outer blank")
                self.lines.append((w[0], w[1:], t))
        if head[0] == "trp-model":
            return self.model()
        self.proof()
        return "Unsatisfiable"

    def declare(self, w, t):
        n = number(w[0])
        need(n == len(self.names) + 1)
        name = re.match(r"v[ \t]+[0-9]+[ \t]+([^\t]+)\Z", t)
        need(name and name.group(1) not in self.names.values())
        self.names[n] = name.group(1)

    def model(self):
        states, back = [], None
        for word, w, t in self.lines:
            need(back is None)
            if word in ("", "c?"):
                continue
            if word == "v":
                need(not states and len(w) > 1)
                self.declare(w, t)
            elif word == "s":
                l = [number(x) for x in w]
                need(l and l[-1] == 0 and 0 not in l[:-1])
                l = set(l[:-1])
                need(set(map(abs, l)) == set(self.names) and len(l) == len(self.names))
                states.append(set(self.names[p] for p in l if p > 0))
            else:
                need(word == "b" and len(w) == 1)
                back = number(w[0])
                need(0 <= back < len(states))
        need(back is not None)
        for c in self.clauses:
            need(clause_true(c, states, back, lambda s, l: (NAMES[abs(l)] in s) == (l > 0)))
        return "Satisfiable"

    # words as a stack
    def lit(self, w, zero=False):
        need(w)
        l = number(w.pop(0))
        need(abs(l) in self.names or zero and l == 0)
        self.used.add(abs(l))
        return l

    def lits(self, w):
        r = set()
        while True:
            l = self.lit(w, True)
            if l == 0:
                return frozenset(r)
            r.add(l)

    def clause(self, w):
        need(w)
        kind = w.pop(0)
        need(kind in ("I", "U", "S", "E"))
        a, b = self.lits(w), frozenset()
        if kind == "S":
            b = self.lits(w)
        if kind == "E":
            b = frozenset([self.lit(w)])
            need(w and w.pop(0) == "0")
        return kind, a, b

    def new_id(self, w):
        need(w)
        n = number(w.pop(0))
        need(n > 0 and n not in self.ids)
        return n

    def new_prop(self, w):
        need(w)
        p = number(w.pop(0))
        need(p in self.names and p not in self.used and self.names[p] not in self.problem_names)
        self.used.add(p)
        return p

    def old(self, w, kinds):
        need(w)
        n = number(w.pop(0))
        need(n in self.facts and self.facts[n][0] in kinds, "fact %d" % n)
        return self.facts[n]

    def add(self, n, c):
        self.ids.add(n)
        self.facts[n] = c

    def step(self, w, block):
        n = self.new_id(w)
        c = self.clause(w)
        need(c[0] != "E" and (not block or c[0] == "S"))
        hints = [number(x) for x in w]
        need(hints and hints[-1] == 0 and 0 not in hints[:-1])
        true = set((-l, 0) for l in c[1]) | set((-l, 1) for l in c[2])
        done = any((-l, s) in true for l, s in true)
        for h in hints[:-1]:
            need(abs(h) in self.facts, "hint")
            f = self.facts[abs(h)]
            need(f[0] in "USln" or f[0] == "I" and c[0] == "I")
            need(h > 0 or f[0] == "U")
            f = set((l, int(h < 0)) for l in f[1]) if f[0] in "IUn" else \
                set((l, 0) for l in f[1]) | set((l, 1) for l in f[2]) if f[0] == "S" else \
                set((l, 1) for l in f[1] | {f[2]})
            if not done:
                need(not f & true)
                left = [(l, s) for l, s in f if (-l, s) not in true]
                need(len(left) < 2)
                true.update(left)
                done = not left
        need(done)
        self.add(n, c)
        return n

    def proof(self):
        lines = self.lines + [("end of file", [], "")]
        at = 0
        while True:
            word, w, t = lines[at]
            at += 1
            if word in ("", "c?"):
                continue
            if word == "v":
                need(len(w) > 1)
                self.declare(w, t)
                continue
            if word in ("l", "n"):
                at = self.block(word, w, lines, at)
                continue
            if word == "i":
                n = self.new_id(w)
                c = self.clause(w)
                named = (c[0],) + tuple(frozenset((l > 0, self.names[abs(l)]) for l in s) for s in c[1:])
                need(named in self.problem)
                self.add(n, c)
            elif word == "w":
                need(len(w) == 2)
                w.reverse()
                l = self.lit(w)
                p = self.new_prop(w)
                self.wait[p] = l
                self.allowed |= {("S", frozenset([-p]), frozenset([l, p])), ("E", frozenset([-p]), frozenset([l])),
                                 ("E", frozenset(), frozenset([-p]))}
            elif word == "d":
                need(w)
                first = w.pop(0)
                lits = self.lits(w)
                need(not w)
                w = [first]
                self.allowed |= conjunction_facts(self.new_prop(w), lits)
            elif word == "k":
                self.counter(w)
            elif word == "a":
                n = self.new_id(w)
                c = self.clause(w)
                if w:
                    e = self.old(w, "E")
                    l, = e[2]
                    need(any(self.wait[p] == l and c == ("U", e[1] | {l, p}, frozenset()) for p in self.wait))
                else:
                    need(c in self.allowed)
                self.add(n, c)
            elif word == "r":
                self.step(w, False)
                w = []
            elif word == "x":
                need(len(w) > 1)
                while len(w) > 1:
                    n = number(w[0])
                    self.old(w, "IUSE")
                    del self.facts[n]
                need(w.pop() == "0")
            elif word == "q":
                f = self.old(w, "IUS")
                need(not f[1] and not f[2] and not w and at == len(lines) - 1)
                return
            else:
                raise Wrong("word " + word)
            need(not w)

    def counter(self, w):
        need(w)
        R = number(w.pop(0))
        need(R > 0)
        rounds = []
        while True:
            l = self.lit(w, True)
            if l == 0:
                break
            p = self.lit(w)
            need(self.wait.get(p) == l)
            rounds.append((l, p, self.new_prop(w), self.new_prop(w)))
        q = self.new_prop(w)
        need(len(w) == R + 1)
        cs = [self.new_prop(w) for _ in range(R)]
        need(w.pop() == "0")
        self.allowed |= counter_facts(rounds, q, cs)

    def block(self, kind, w, lines, at):
        g = None
        if kind == "l":
            _, D, (g,) = self.old(w, "E")
        need(not w)
        before = set(self.facts)
        members, proved = {}, set()
        phase = 0
        while True:
            word, w, t = lines[at]
            at += 1
            if word == "c?":
                word, w = "c", re.split(r"[ \t]+", t)[1:]  # a blank at the end gives an empty word
            need(word in ("h", "r", "p", "c", "e"), "in block " + word)
            need("hrpce".index(word) >= phase)
            phase = "hrpce".index(word)
            if phase > 0:
                need(members)
            if phase > 2:
                need(proved == set(members))
            if word == "h":
                n = self.new_id(w)
                members[n] = self.lits(w)
                self.add(n, (kind, members[n], g))
            elif word == "r":
                self.step(w, True)
                w = []
            elif word == "p":
                need(w)
                n = number(w.pop(0))
                need(n in members and n not in proved)
                proved.add(n)
                if kind == "n":
                    need(self.old(w, "IU")[1] <= members[n])
                f = self.old(w, "S")
                need(not f[2] and f[1] <= members[n] if kind == "l" else not f[1] and f[2] <= members[n])
            elif word == "c":
                n = self.new_id(w)
                c = self.lits(w)
                need(w)
                h = number(w.pop(0))
                need(h in members and w and w.pop(0) == "0")
                need(members[h] <= c and (kind == "n" or not D or D | {g} <= c))
                self.add(n, ("U", c, frozenset()))
                before.add(n)
            else:
                need(not w)
                self.facts = {n: f for n, f in self.facts.items() if n in before}
                return at
            need(not w)


def conjunction_facts(p, lits):
    return {cl("U", [-p, l]) for l in lits} | {cl("U", [p] + [-l for l in lits])}


def counter_facts(rounds, q, cs):
    """The list of the format, word by word."""
    r = [cl("U", [q] + [-e for _, _, e, _ in rounds]), cl("E", [], [cs[-1]])]
    for l, w, e, d in rounds:
        r += [cl("U", [-e, d, -w, l]), cl("U", [e, -d]), cl("U", [e, w]), cl("U", [e, -l]), cl("U", [-q, e]),
              cl("I", [-d]), cl("S", [-e, q], [d]), cl("S", [-q], [-d]), cl("S", [e], [-d])]
    for i, c in enumerate(cs):
        before = cs[i - 1] if i else None
        r += [cl("I", [-c]), cl("S", [-c], [c]), cl("S", ([-before] if i else []) + [-q], [c]), cl("S", [c, q], [-c])]
        if i:
            r.append(cl("S", [c, before], [-c]))
    return set(r)


# ------------------------------------------------------ facts in real models
def expand(states, back, line):
    """Adds the values of the propositions of a line w, d or k to a lasso of dicts."""
    w = [int(x) for x in line.split()[1:]]
    val = lambda s, l: s[abs(l)] == (l > 0)
    if line.startswith("d"):
        return [dict(s, **{}) | {w[0]: all(val(s, l) for l in w[1:-1])} for s in states], back
    if line.startswith("w"):
        p, l = w
        k = len(states)
        out = []
        for i, s in enumerate(states):
            later = states[i + 1:] + states[back:]
            out.append(dict(s, **{}))
            out[-1][p] = not val(s, l) and any(val(t, l) for t in later)
        return out, back
    R, w = w[0], w[1:]
    rounds = []
    while w[0]:
        rounds.append(w[:4])
        w = w[4:]
    q, cs = w[1], w[2:2 + R]
    out, seen, i = [], {}, 0
    d, c = [False] * len(rounds), [False] * R
    while True:
        if i == len(states):
            i = back
        if i >= back:
            key = (i, tuple(d), tuple(c))
            if key in seen:
                return out, seen[key]
            seen[key] = len(out)
        s = dict(states[i])
        e = [d[j] or not val(s, r[1]) or val(s, r[0]) for j, r in enumerate(rounds)]
        full = all(e)
        for j, r in enumerate(rounds):
            s[r[2]], s[r[3]] = e[j], d[j]
        s[q] = full
        for j in range(R):
            s[cs[j]] = c[j]
        out.append(s)
        d = [e[j] and not full for j in range(len(rounds))]
        c = [c[j] or full and (j == 0 or c[j - 1]) for j in range(R)]
        i += 1


def false_fact(lines, model, names):
    """The first fact outside blocks in these (accepted) lines that is false in
    the model, a lasso of valuations of the propositions of the problem."""
    states, back = model
    number_of = {n: i for i, n in enumerate(names)}
    rng = random.Random(1)
    declared = {}
    for t in lines:
        if t.startswith("v "):
            declared[int(t.split()[1])] = t.split(None, 2)[2]
    states = [{p: s[number_of[n]] if n in number_of and number_of[n] < len(s) else rng.random() < .5
               for p, n in declared.items()} for s in states]
    inside = False
    count = 0
    for t in lines:
        w = t.split()
        if not w:
            continue
        if w[0] in "wkd":
            states, back = expand(states, back, t)
        if w[0] in "ln":
            inside = True
        elif w[0] == "e":
            inside = False
        c = None
        if w[0] in "iar" and not inside:
            nums = w[3:]
            z = nums.index("0")
            now, rest = [int(x) for x in nums[:z]], nums[z + 1:]
            nxt = [int(x) for x in rest[:rest.index("0")]] if w[2] in "SE" else []
            c = (w[2], now, nxt)
        elif w[0] == "c" and inside:
            c = ("U", [int(x) for x in w[2:w.index("0")]], [])
        if c:
            count += 1
            if not clause_true(c, states, back, lambda s, l: s[abs(l)] == (l > 0)):
                return t, count
    return None, count


# ----------------------------------------------------------- the small prover
class NotDerivable(Exception):
    pass


class Prover:
    """Refutes a problem by the graph of its valuations: valuations without a
    successor and those from which an eventuality is out of reach are removed,
    each by a clause that is derived with the rules of the format."""

    def __init__(self, clauses, n, rng, counter=0, induction=False, defined=0):
        self.rng, self.lines = rng, ["trp-proof 1"]
        self.next_id = rng.choice([1, 1, 7, 100000])
        self.facts = {}  # id -> clause
        self.n = 0
        self.junk = []
        names = NAMES[1:n + 1]
        extra = ["w%d" % i for i in range(12)]
        # numbers of the problem's propositions in the file: a permutation
        order = list(range(1, n + 1))
        rng.shuffle(order)
        self.number = {p: i + 1 for i, p in enumerate(order)}
        for p in order:
            self.declare(names[p - 1])
        self.extra = iter(extra)
        for c in clauses:
            self.emit_fact("i", (c[0],) + tuple(frozenset((1 if l > 0 else -1) * self.number[abs(l)] for l in s) for s in c[1:]))
        self.E = [i for i, c in self.facts.items() if c[0] == "E" and not c[1]]
        waits = []
        for i, c in list(self.facts.items()):
            if c[0] == "E" and c[1]:
                l, = c[2]
                w = self.declare(next(self.extra))
                self.lines.append("w %d %d" % (w, l))
                self.emit_fact("a", ("U", c[1] | {l, w}, frozenset()), " %d" % i)
                self.emit_fact("a", cl("S", [-w], [l, w]))
                self.E.append(self.emit_fact("a", cl("E", [-w], [l])))
                if rng.random() < .5:
                    self.E.append(self.emit_fact("a", cl("E", [], [-w])))
                waits.append((l, w))
        if counter:
            if not waits:
                l, = self.facts[self.E[0]][2] if self.E else [1]
                w = self.declare(next(self.extra))
                self.lines.append("w %d %d" % (w, l))
                if self.E:
                    self.emit_fact("a", cl("U", [l, w]), " %d" % self.E[0])
                self.emit_fact("a", cl("S", [-w], [l, w]))
                waits.append((l, w))
            waits = waits[:1] if rng.random() < .7 else []
            rounds = [(l, w, self.declare(next(self.extra)), self.declare(next(self.extra))) for l, w in waits]
            q = self.declare(next(self.extra))
            cs = [self.declare(next(self.extra)) for _ in range(counter)]
            self.lines.append("k %d %s 0 %d %s 0" % (counter, " ".join("%d %d %d %d" % r for r in rounds), q, " ".join(map(str, cs))))
            self.lines[-1] = re.sub(" +", " ", self.lines[-1])
            new = sorted(counter_facts(rounds, q, cs), key=lambda c: (c[0], sorted(c[1]), sorted(c[2])))
            rng.shuffle(new)
            for c in new:
                i = self.emit_fact("a", c)
                if c[0] == "E":
                    self.E.insert(0, i)
        for _ in range(defined):
            lits = [rng.choice([p, -p]) for p in rng.sample(range(1, self.n + 1), rng.randint(0, min(3, self.n)))]
            p = self.declare(next(self.extra))
            self.lines.append("d %d %s0" % (p, "".join("%d " % l for l in lits)))
            new = sorted(conjunction_facts(p, lits), key=lambda c: sorted(c[1]))
            rng.shuffle(new)
            for c in new:
                self.emit_fact("a", c)
        self.induction = induction

    def declare(self, name):
        self.n += 1
        self.lines.append("v %d %s" % (self.n, name))
        return self.n

    def new_id(self):
        self.next_id += self.rng.choice([1, 1, 1, 2, 5000])
        return self.next_id

    def emit_fact(self, word, c, tail=""):
        i = self.new_id()
        a, b = list(c[1]), list(c[2])
        self.rng.shuffle(a), self.rng.shuffle(b)
        t = "%s %d %s %s0" % (word, i, c[0], "".join("%d " % l for l in a))
        if c[0] in "SE":
            t += " %s0" % "".join("%d " % l for l in b)
        self.lines.append(t + tail)
        self.facts[i] = c
        return i

    # ----- propositional derivations
    def available(self, kind):
        r = [(h, [(l, 1) for l in s]) for h, s in self.loop_h] + [(h, [(l, 0) for l in s]) for h, s in self.ind_h]
        for i, (k, a, b) in self.facts.items():
            if k == "U":
                r += [(i, [(l, 0) for l in a]), (-i, [(l, 1) for l in a])]
            elif k == "S":
                r.append((i, [(l, 0) for l in a] + [(l, 1) for l in b]))
            elif k == "I" and kind == "I":
                r.append((i, [(l, 0) for l in a]))
        self.rng.shuffle(r)
        return r

    loop_h, ind_h = (), ()

    def derive(self, c, facts=None):
        """Emits r lines for the clause c and returns its id."""
        kind = c[0]
        facts = facts if facts is not None else self.available(kind)
        true = set((-l, 0) for l in c[1]) | set((-l, 1) for l in c[2])
        hints, change = [], True
        if any((-l, s) in true for l, s in true):
            return self.emit_fact("r", c, " 0")
        branch = None
        while change:
            change = False
            branch = None
            for h, lits in facts:
                if any(x in true for x in lits):
                    continue
                left = [(l, s) for l, s in lits if (-l, s) not in true]
                if not left:
                    return self.emit_fact("r", c, " " + " ".join(map(str, hints + [h, 0])))
                if len(left) == 1:
                    true.add(left[0])
                    hints.append(h)
                    change = True
                else:
                    if kind == "I":  # split over the state x only
                        left = [x for x in left if x[1] == 0]
                    if left and (branch is None or len(left) < len(branch)):
                        branch = left
        if branch is None:
            raise NotDerivable()
        if kind == "U":  # first as a step clause, which may be split over both states
            i = self.derive(("S", c[1], frozenset()), None)
            return self.emit_fact("r", c, " %d 0" % i)
        l, s = self.rng.choice(branch)
        parts = []
        for x in (l, -l):
            parts.append(self.derive((kind, c[1] | ({x} if s == 0 else set()), c[2] | ({x} if s == 1 else set())), facts))
        i = self.emit_fact("r", c, " %d %d 0" % tuple(parts))
        for x in parts:
            del self.facts[x]
            if not self.loop_h and not self.ind_h:
                self.junk.append(x)
        return i

    def clear(self):
        if self.junk and self.rng.random() < .7:
            self.lines.append("x %s 0" % " ".join(map(str, self.junk)))
            self.junk = []

    # ----- the search
    def refute(self):
        vals = [v for v in valuations(self.n) if all(sat(c[1], v) for c in self.facts.values() if c[0] == "U")]
        step = [c for c in self.facts.values() if c[0] == "S"]
        init = set(v for v in vals if all(sat(c[1], v) for c in self.facts.values() if c[0] == "I"))
        if len(vals) > 40:
            return None
        succ = {v: set(w for w in vals if all(sat(c[1], v) or sat(c[2], w) for c in step)) for v in vals}
        vals = set(vals)
        out = lambda v: frozenset(-p if v[p] else p for p in range(1, self.n + 1))
        S = lambda v: succ[v] & vals
        reduced = not self.induction
        while vals & init:
            dead = [v for v in sorted(vals, key=str) if not S(v)]
            if dead:
                self.derive(("U", out(dead[0]), frozenset()))
                vals.remove(dead[0])
                self.clear()
                continue
            if not reduced:
                reduced = True
                reached, todo = set(), list(vals & init)
                while todo:
                    v = todo.pop()
                    if v not in reached:
                        reached.add(v)
                        todo += S(v)
                gone = sorted(vals - reached, key=str)
                if gone:
                    base = [self.derive(("I", out(v), frozenset())) for v in gone]
                    self.block("n", None, [out(v) for v in gone], base, [out(v) for v in gone])
                    vals = reached
                    continue
            for e in self.E:
                D, (g,) = self.facts[e][1:]
                L = set(vals)
                while True:
                    M = set(v for v in L if all(w in L and not sat([g], w) for w in S(v)))
                    if M == L:
                        break
                    L = M
                bad = [v for v in L if not D or not sat(D | {g}, v)]
                if bad:
                    members = sorted(L, key=str)
                    self.block("l", e, [out(v) for v in members], None, [out(v) for v in bad])
                    vals -= set(bad)
                    break
            else:
                return False
        self.clear()
        i = self.derive(cl("I"))
        self.lines.append("q %d" % i)
        return True

    def block(self, kind, e, members, base, conclusions):
        self.lines.append("l %d" % e if kind == "l" else "n")
        outside = dict(self.facts)
        g = list(self.facts[e][2]) if kind == "l" else []
        h = {}
        for m in members:
            i = self.new_id()
            h[m] = i
            self.lines.append("h %d %s0" % (i, "".join("%d " % l for l in m)))
        if kind == "l":
            self.loop_h = [(i, m | set(g)) for m, i in h.items()]
        else:
            self.ind_h = [(i, m) for m, i in h.items()]
        p = []
        for k, m in enumerate(members):
            t = m
            if self.rng.random() < .3:  # try a proper subset
                t = m - {self.rng.choice(sorted(m))}
            for t in (t, m):
                size, facts = len(self.lines), dict(self.facts)
                try:
                    i = self.derive(("S", t, frozenset()) if kind == "l" else ("S", frozenset(), t))
                    break
                except NotDerivable:
                    del self.lines[size:]
                    self.facts = facts
                    if t == m:
                        raise
            p.append("p %d %d" % (h[m], i) if kind == "l" else "p %d %d %d" % (h[m], base[k], i))
        self.rng.shuffle(p)
        self.lines += p
        self.facts = outside
        for c in conclusions:
            i = self.new_id()
            self.lines.append("c %d %s0 %d 0" % (i, "".join("%d " % l for l in c), h[c]))
            self.facts[i] = ("U", c, frozenset())
        self.lines.append("e")
        self.loop_h, self.ind_h = (), ()

    def text(self):
        return "\n".join(self.lines) + "\n"


# ------------------------------------------------------------------- mutation
def mutations(text):
    """All small changes of a file: lines dropped, repeated, exchanged, and words
    dropped, repeated, negated, replaced by a neighbour or another kind."""
    lines = text.split("\n")[:-1]
    join = lambda l: "\n".join(l) + "\n"
    ids = sorted(set(l.split()[1] for l in lines if l and l[0] in "iarhc" and len(l.split()) > 1 and l.split()[1].isdigit()))
    for i, line in enumerate(lines):
        put = lambda *new: join(lines[:i] + list(new) + lines[i + 1:])
        yield put()
        yield put(line, line)
        yield put(line, "")
        if i + 1 < len(lines):
            yield join(lines[:i] + [lines[i + 1], line] + lines[i + 2:])
        w = line.split(" ")
        for j, x in enumerate(w):
            word = lambda *new: put(" ".join(w[:j] + list(new) + w[j + 1:]))
            yield word()
            yield word(x, x)
            if re.match(r"-?\d+\Z", x):
                n = int(x)
                for y in {-n, n + 1, n - 1, 0} - {n}:
                    yield word(str(y))
                    if j + 1 == len(w) or j == 1:
                        yield word(str(y), x)
                if line[0] in "alprxqnc":
                    for y in ids:
                        if y != x:
                            yield word(y)
            for y in ("I", "U", "S", "E") if x in ("I", "U", "S", "E") else "iarhpcxqlnewkvsb" if j == 0 and len(x) == 1 else ():
                if x != y:
                    yield word(y)


def random_mutation(text, rng):
    lines = text.split("\n")[:-1]
    for _ in range(rng.choice([1, 1, 1, 2])):
        i = rng.randrange(1, len(lines))
        kind = rng.randrange(8)
        w = lines[i].split(" ")
        nums = [j for j, x in enumerate(w) if re.match(r"-?\d+\Z", x)]
        if kind == 0:
            del lines[i]
            if len(lines) < 2:
                break
        elif kind == 1:
            lines.insert(rng.randrange(1, len(lines)), lines.pop(i))
        elif not nums or w[0] == "v":
            continue
        else:
            j = rng.choice(nums)
            if kind == 2:
                w[j] = str(-int(w[j]))
            elif kind == 3:
                del w[j]
            elif kind == 4:
                w[j] = str(int(w[j]) + rng.choice([-1, 1]))
            elif kind == 5:
                w.insert(j, str(rng.choice([1, -1]) * rng.randrange(1, 5)))
            elif kind == 6:
                other = [int(l.split()[1]) for l in lines if re.match(r"[iarhc] \d", l)]
                if other:
                    w[j] = str(rng.choice(other))
            else:
                k = [j for j, x in enumerate(w) if x in ("I", "U", "S", "E")]
                if k:
                    w[k[0]] = rng.choice("IUSE")
            lines[i] = " ".join(w)
    return "\n".join(lines) + "\n"


# ------------------------------------------------------------ 1. fixed proofs
def fixed():
    """name -> (clauses, proof)"""
    p, q, r = 1, 2, 3
    F = {}
    F["loop, D empty"] = ([cl("I", [p]), cl("S", [-p], [p]), cl("E", [], [-p])], """trp-proof 1
c p, always (p -> next p), sometime not p
v 1 p
i 1 I 1 0
i 2 S -1 0 1 0
i 3 E 0 -1 0
l 3
h 4 -1 0
r 5 S -1 0 0 2 4 0
p 4 5
c 6 -1 0 4 0
e

r 7 I 0 1 6 0
q 7
""")
    F["waiting, D not empty"] = ([cl("I", [p]), cl("E", [-p], [q]), cl("U", [-q])], """trp-proof 1
v 1 p
v 2 q_1
v 3 waiting for q
i 1 I 1 0
i 2 E -1 0 2 0
i 3 U -2 0
w 3 2
a 4 U -1 2 3 0 2
a 5 S -3 0 2 3 0
a 6 E -3 0 2 0
a 7 E 0 -3 0
x 7 2 0
l 6
h 8 -3 0
r 9 S -3 0 0 -3 5 8 0
p 8 9
c 10 2 -3 0 8 0
e
r 11 U -3 0 3 10 0
r 12 I 0 1 3 4 11 0
q 12
""")
    F["loop, several members"] = ([cl("I", [p]), cl("S", [-p], [q]), cl("S", [-q], [p]), cl("U", [-p, -r]), cl("U", [-q, -r]),
                                   cl("E", [-p, -q], [r])], """trp-proof 1
v 1 r
v 2 q_1
v 3 p
i 10 I 3 0
i 20 S -3 0 2 0
i 30 S -2 0 3 0
i 40 U -3 -1 0
i 50 U -2 -1 0
i 60 E -3 -2 0 1 0
v 4 w
w 4 1
a 70 U -3 -2 1 4 0 60
r 61 S -3 0 -1 0 20 -50 0
r 62 S -3 0 2 0 20 0
l 60
h 71 -3 0
h 72 -2 0
r 73 S -2 0 0 30 71 -40 0
r 74 S -3 0 0 62 72 61 0
p 72 73
p 71 74
c 80 -3 -2 1 0 71 0
c 81 -3 -2 1 -4 0 72 0
e
q 1
""")
    F["induction"] = ([cl("I", [p]), cl("I", [q]), cl("S", [-p], [q]), cl("S", [-q], [p]), cl("E", [], [-p])], """trp-proof 1
v 1 p
v 2 q_1
i 1 I 1 0
i 2 I 2 0
i 3 S -1 0 2 0
i 4 S -2 0 1 0
i 5 E 0 -1 0
n
h 6 1 0
h 7 2 0
r 8 S 0 1 0 7 4 0
r 9 S 0 2 0 6 3 0
p 6 1 8
p 7 2 9
c 10 1 0 6 0
c 11 2 -1 0 7 0
e
l 5
h 12 0
r 13 S 0 0 -10 12 0
p 12 13
c 14 0 12 0
e
q 14
""")
    F["names for conjunctions"] = ([cl("I", [p, q]), cl("S", [-p], [q]), cl("S", [-q], [p]), cl("U", [-p, -r]),
                                    cl("U", [-q, -r]), cl("E", [], [r])], """trp-proof 1
v 1 p
v 2 q_1
v 3 r
v 4 none
i 1 I 1 2 0
i 2 S -1 0 2 0
i 3 S -2 0 1 0
i 4 U -1 -3 0
i 5 U -2 -3 0
i 6 E 0 3 0
d 4 -1 -2 0
a 7 U -4 -1 0
a 8 U -4 -2 0
a 9 U 4 1 2 0
r 10 U 4 -3 0 4 5 9 0
r 11 S 4 0 -4 0 -7 -8 2 3 9 0
l 6
h 12 4 0
r 13 S 4 0 0 11 -10 12 0
p 12 13
c 14 4 0 12 0
e
r 15 I 0 14 7 8 1 0
q 15
""")
    k = [cl("I", [p]), cl("S", [-p], [p]), cl("E", [], [-p])]
    F["counter facts"] = (k, """trp-proof 1
v 1 p
v 2 w
v 3 e
v 4 d
v 5 q
v 6 c1
v 7 c2
w 2 -1
k 2 -1 2 3 4 0 5 6 7 0
a 1 U -3 4 -2 -1 0
a 2 U 3 -4 0
a 3 U 3 2 0
a 4 U 3 1 0
a 5 U -5 3 0
a 6 I -4 0
a 7 S -3 5 0 4 0
a 8 S -5 0 -4 0
a 9 S 3 0 -4 0
a 10 U 5 -3 0
a 11 I -6 0
a 12 S -6 0 6 0
a 13 S -5 0 6 0
a 14 S 6 5 0 -6 0
a 15 I -7 0
a 16 S -7 0 7 0
a 17 S -6 -5 0 7 0
a 18 S 7 5 0 -7 0
a 19 S 7 6 0 -7 0
a 20 E 0 7 0
q 1
""")
    F["no rounds"] = (k, "trp-proof 1\nv 1 q\nv 2 c\nk 1 0 1 2 0\na 1 U 1 0\na 2 S -1 0 2 0\na 3 E 0 2 0\n"
                         "r 4 U 1 -1 0 0\nr 5 S 0 2 0 1 2 0\nr 6 S -2 0 2 0 1 2 0\nq 4\n")
    return F


OPEN = {"loop, several members", "counter facts", "no rounds"}  # correct lines, but no refutation


def expected_rejections():
    F = fixed()
    A, B, M, N, K, C = (F[n] for n in ("loop, D empty", "waiting, D not empty", "loop, several members", "induction",
                                       "counter facts", "names for conjunctions"))
    big = "9" * 40
    # problem and proof, text to replace, new text, a part of the reason
    return [
        (A, "trp-proof 1\n", "trp-proof 2\n", "version"),
        (A, "trp-proof 1\n", "c hello\ntrp-proof 1\n", "first line"),
        (A, "q 7\n", "", "without a line q"),
        (A, "q 7\n", "q 7", "middle of a line"),
        (A, "q 7\n", "q 7\n\n", "text after"),
        (A, "q 7\n", "q 7\nq 7\n", "text after"),
        (A, "q 7\n", "q 6\n", "not the empty clause"),
        (A, "q 7\n", "q 3\n", "not of kind"),
        (A, "q 7\n", "q 8\n", "there is no fact 8"),
        (A, "q 7\n", "q -7\n", "positive"),
        (A, "q 7\n", "q 7 0\n", "line should end"),
        (A, "q 7\n", "x 7 0\nq 7\n", "no longer available"),
        (A, "q 7\n", "x 6 6 0\nq 7\n", "no longer available"),
        (A, "q 7\n", "x 0\nq 7\n", "positive"),
        (A, "q 7\n", "x 6 0\nr 6 I 0 7 0\nq 6\n", "second time"),
        (A, "q 7\n", "r 4 I 0 7 0\nq 4\n", "second time"),
        (A, "q 7\n", "r 8 I 0 1 5 0\nq 8\n", "no longer available"),
        (A, "q 7\n", "p 4 5\nq 7\n", "outside a block"),
        (A, "\n", "\r\n", "carriage return"),
        (A, "c p,", "c \0 p,", "control character"),
        (A, "i 1 I 1 0", "i 1 I\0 1 0", "control character"),
        (A, "i 1 I 1 0", "i 1 I 1\0 0", "control character"),
        (A, "i 1 I 1 0", "i 1 I 1 0 ", "blank at the end"),
        (A, "i 1 I 1 0", " i 1 I 1 0", "blank at the start"),
        (A, "i 1 I 1 0", "i 1 I 01 0", "leading zero"),
        (A, "i 1 I 1 0", "i 1 I +1 0", "not a number"),
        (A, "i 1 I 1 0", "i 1 I 1 -0", "minus zero"),
        (A, "i 1 I 1 0", "i 1 I 1x 0", "not a number"),
        (A, "i 1 I 1 0", "i 1 I 2 0", "not declared"),
        (A, "i 1 I 1 0", "i 1 I -2 0", "not declared"),
        (A, "i 1 I 1 0", "i 1 I %s 0" % big, "too large"),
        (A, "i 1 I 1 0", "i 1 I -%s 0" % big, "too large"),
        (A, "i 1 I 1 0", "i 1 I 2147483647 0", "not declared"),
        (A, "i 1 I 1 0", "i 2147483648 I 1 0", "too large"),
        (A, "i 1 I 1 0", "i 0 I 1 0", "positive"),
        (A, "i 1 I 1 0", "i -1 I 1 0", "positive"),
        (A, "i 1 I 1 0", "i 1 I 1", "line ends"),
        (A, "i 1 I 1 0", "i 1 U 1 0", "not a clause of the problem"),
        (A, "i 1 I 1 0", "i 1 I -1 0", "not a clause of the problem"),
        (A, "i 1 I 1 0", "i 1 X 1 0", "unknown kind of clause"),
        (A, "i 2 S -1 0 1 0", "i 1 S -1 0 1 0", "second time"),
        (A, "i 3 E 0 -1 0", "i 3 E 0 0", "needs a literal"),
        (A, "i 3 E 0 -1 0", "i 3 E 0 -1 -1 0", "one literal"),
        (A, "v 1 p", "v 2 p", "next number is 1"),
        (A, "v 1 p", "v 1 p\nv 2 p", "twice"),
        (A, "v 1 p", "v 1 p\nv 1 q", "next number is 2"),
        (A, "v 1 p", "v 1", "line ends"),
        (A, "v 1 p", "v 1 P", "does not occur there"),
        (A, "l 3", "l 2", "another kind"),
        (A, "l 3", "l 4", "there is no fact"),
        (A, "l 3", "l 3\n", "empty line in a block"),
        (A, "h 4 -1 0\n", "", "at least one line h"),
        (A, "h 4 -1 0\n", "c hello\nh 4 -1 0\n", "at least one line h"),
        (A, "h 4 -1 0\n", "l 3\nh 4 -1 0\n", "at least one line h"),
        (A, "h 4 -1 0\n", "h 3 -1 0\n", "second time"),
        (A, "h 4 -1 0\n", "h 4 1 0\n", "hint 4 (number 2 of the step): its literal next(p) is true already"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 U -1 0 2 4 0", "all have kind S"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S -1 0 0 2 -4 0", "only a fact of kind U"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S -1 0 0 2 0", "end without a refutation"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S -1 0 0 1 2 4 0", "only to derive a clause of kind I"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S 0 0 2 4 0", "2 of its literals have no value"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S -1 0 0 2 4 99 0", "there is no fact 99"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S -1 0 0 2 4 3 0", "kind E cannot be a hint"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S -1 0 0 2 4 1 0", "only to derive a clause of kind I"),
        (A, "r 7 I 0 1 6 0", "r 7 I 0 1 6 5 0", "no longer available"),
        (A, "r 7 I 0 1 6 0", "x 2 0\nr 7 I 0 1 6 2 0", "no longer available"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S -1 0 0 2 3 4 0", "kind E cannot be a hint"),
        (A, "r 5 S -1 0 0 2 4 0", "r 5 S -1 0 0 2 5 0", "there is no fact 5"),
        (A, "p 4 5\n", "", "no line p"),
        (A, "p 4 5\n", "p 4 5\np 4 5\n", "second line p"),
        (A, "p 4 5\n", "p 5 5\n", "another kind"),
        (A, "p 4 5\n", "p 4 4\n", "another kind"),
        (A, "p 4 5\n", "p 4 2\n", "second set of the step clause is not empty"),
        (A, "p 4 5\n", "p 4 5\nr 9 S -1 0 0 2 4 0\n", "unexpected line 'r'"),
        (A, "c 6 -1 0 4 0", "c 6 1 0 4 0", "does not contain the member"),
        (A, "c 6 -1 0 4 0", "c 6 0 4 0", "does not contain the member"),
        (A, "c 6 -1 0 4 0", "c 5 -1 0 4 0", "second time"),
        (A, "c 6 -1 0 4 0", "c 6 -1 0 4", "line ends"),
        (A, "c 6 -1 0 4 0", "c 6 -1 0 1 0", "another kind"),
        (A, "c 6 -1 0 4 0\ne\n", "c 6 -1 0 4 0\n", "empty line in a block"),
        (A, "c 6 -1 0 4 0\ne\n\nr 7 I 0 1 6 0\nq 7\n", "c 6 -1 0 4 0\n", "inside a block"),
        (A, "r 7 I 0 1 6 0", "r 7 U 0 1 6 0", "only to derive a clause of kind I"),
        (A, "r 7 I 0 1 6 0", "r 7 S 0 0 1 6 0", "only to derive a clause of kind I"),
        (A, "r 7 I 0 1 6 0", "r 7 I 0 -1 6 0", "only a fact of kind U"),
        (A, "r 7 I 0 1 6 0", "r 7 I 0 1 -6 0", "without a refutation"),
        (A, "r 7 I 0 1 6 0", "r 7 I 0 0", "without a refutation"),
        (A, "r 7 I 0 1 6 0", "r 7 E 0 -1 0 1 6 0", "cannot be derived by r"),
        (A, "r 7 I 0 1 6 0", "r 7 I 0 1 1 6 0", "is true already"),
        (B, "w 3 2", "w 3 -3", "not new"),
        (B, "w 3 2", "w 3 0", "not 0"),
        (B, "w 3 2", "w -3 2", "positive"),
        (B, "w 3 2", "w 4 2", "not declared"),
        (B, "w 3 2", "w 1 2", "occurs in the problem"),
        (B, "w 3 2", "r 99 U 3 -3 0 0\nw 3 2", "used before"),
        (B, "w 3 2", "w 3 2\nw 3 2", "used before"),
        (B, "a 4 U -1 2 3 0 2", "a 4 U -1 2 3 0", "not one of the facts"),
        (B, "a 4 U -1 2 3 0 2", "a 4 U -1 2 3 0 1", "another kind"),
        (B, "a 4 U -1 2 3 0 2", "a 4 U 2 3 0 2", "not the clause D, l, w"),
        (B, "a 4 U -1 2 3 0 2", "a 4 U -1 3 0 2", "not the clause D, l, w"),
        (B, "a 4 U -1 2 3 0 2", "a 4 U -1 2 0 2", "not the clause D, l, w"),
        (B, "a 4 U -1 2 3 0 2", "a 4 U -1 2 3 0 2 0", "line should end"),
        (B, "a 5 S -3 0 2 3 0", "a 5 S -3 0 3 0", "not one of the facts"),
        (B, "a 5 S -3 0 2 3 0", "a 5 S 0 2 3 0", "not one of the facts"),
        (B, "a 7 E 0 -3 0", "a 7 E 0 3 0", "not one of the facts"),
        (B, "c 10 2 -3 0 8 0", "c 10 -3 0 8 0", "literal g of the eventuality"),
        (B, "l 6\nh 8 -3 0", "l 2\nh 8 -3 0", "no longer available"),
        (M, "c 80 -3 -2 1 0 71 0", "c 80 -3 -2 0 71 0", "literal g"),
        (M, "c 80 -3 -2 1 0 71 0", "c 80 -3 1 0 71 0", "literals D"),
        (M, "30 71 -40 0", "30 71 0", "without a refutation"),  # the line h has g, too
        (M, "p 71 74", "p 71 73", "not a subset of the member"),
        (N, "p 6 1 8", "p 6 2 8", "base case is not a subset"),
        (N, "p 6 1 8", "p 6 3 8", "base case is not a fact"),
        (N, "p 6 1 8", "p 6 6 8", "base case is not a fact"),
        (N, "p 6 1 8", "p 6 1 9", "second set of the step clause is not a subset"),
        (N, "p 6 1 8", "p 6 1 3", "first set of the step clause is not empty"),
        (N, "p 6 1 8", "p 6 8", "base case is not a fact"),
        (N, "r 8 S 0 1 0 7 4 0", "r 8 S 0 1 0 -7 4 0", "only a fact of kind U"),
        (N, "c 11 2 -1 0 7 0", "c 11 -1 0 7 0", "does not contain the clause"),
        (N, "h 12 0", "h 12 0\nh 15 1 0 7", "line should end"),
        (N, "r 13 S 0 0 -10 12 0", "r 13 S 0 0 -10 7 12 0", "no longer available"),
        (K, "k 2 -1", "k 0 -1", "positive"),
        (K, "k 2 -1", "k 3 -1", "new proposition is expected"),
        (K, "k 2 -1", "k 1 -1", "R propositions"),
        (K, "k 2 -1", "k 2 1", "was not introduced"),
        (K, "k 2 -1 2 3 4 0", "k 2 -1 2 3 3 0", "used before"),
        (K, "k 2 -1 2 3 4 0", "k 2 -1 2 3 1 0", "occurs in the problem"),
        (K, "k 2 -1 2 3 4 0", "k 2 -1 2 3 0", "new proposition is expected"),
        (K, "0 5 6 7 0", "0 5 6 5 0", "used before"),
        (K, "a 9 S 3 0 -4 0", "a 9 S -3 0 -4 0", "not one of the facts"),
        (K, "a 20 E 0 7 0", "a 20 E 0 6 0", "not one of the facts"),
        (K, "a 1 U -3", "a 1 U -3 5", "not one of the facts"),
        (C, "d 4 -1 -2 0", "d 4 -1 -2", "line ends"),
        (C, "d 4 -1 -2 0", "d 4 -1 -2 0 0", "line should end"),
        (C, "d 4 -1 -2 0", "d -4 -1 -2 0", "positive"),
        (C, "d 4 -1 -2 0", "d 5 -1 -2 0", "not declared"),
        (C, "d 4 -1 -2 0", "d 3 -1 -2 0", "occurs in the problem"),
        (C, "d 4 -1 -2 0", "d 4 -1 -4 0", "used before"),
        (C, "d 4 -1 -2 0", "d 4 -1 -2 0\nd 4 -1 -2 0", "used before"),
        (C, "d 4 -1 -2 0", "d 4 -1 0", "not one of the facts"),
        (C, "d 4 -1 -2 0", "d 4 -1 2 0", "not one of the facts"),
        (C, "d 4 -1 -2 0\na 7 U -4 -1 0", "a 7 U -4 -1 0", "not one of the facts"),
        (C, "a 7 U -4 -1 0", "a 7 U 4 -1 0", "not one of the facts"),
        (C, "a 7 U -4 -1 0", "a 7 U -4 1 0", "not one of the facts"),
        (C, "a 7 U -4 -1 0", "a 7 U -4 -1 -2 0", "not one of the facts"),
        (C, "a 7 U -4 -1 0", "a 7 S -4 0 -1 0", "not one of the facts"),
        (C, "a 7 U -4 -1 0", "a 7 U -4 0", "not one of the facts"),
        (C, "a 9 U 4 1 2 0", "a 9 U 4 1 0", "not one of the facts"),
        (C, "a 9 U 4 1 2 0", "a 9 U 4 1 2 3 0", "not one of the facts"),
        (C, "a 9 U 4 1 2 0", "a 9 I 4 1 2 0", "not one of the facts"),
    ]


SYNTAX = [  # text of the problem, does the reader take it as p; always(not p, next p); sometime not p?
    ("order(p).and([or([p]),always(or([not(p),next(p)])),always(or([sometime(not p)]))]).", True),
    ("order([p, zz]).\nand([or([p,]),always(or([not ( p ) next(p)])),\nalways(or([sometime(not(p))]))]). % end", True),
    ("; and\n# or([\n%\nand([,or([p,p]),always(or([not p,not p,next(p),next(p)])),always(or([sometime(not p)]))]).", True),
    ("and([or([p]),always(or([not p,next(p)])),always(or([sometime(not p)]))])", None),
    ("and([or([p]),always(or([not p,next(p)])),always(or([sometime(not p)])),]).", None),
    ("and([or([p]),always(or([not p,next(p)])),always(or([sometime(not p)]))]). x", None),
    ("and([or([p]),always(or([next(p),not p])),always(or([sometime(not p)]))]).", None),
    ("and([or([p]),always(or([not p,next(p),])),always(or([sometime(not p)]))]).", None),
    ("and([or([p]),always(or([not not p,next(p)])),always(or([sometime(not p)]))]).", None),
    ("and([or([p]),always(or([nott p,next(p)])),always(or([sometime(not p)]))]).", None),
    ("and([or([p]),or([not p,next(p)]),always(or([sometime(not p)]))]).", None),
    ("and([or([p]),always(or([not p,next(p)])),always(or([sometime(not p),sometime(p)]))]).", None),
    ("and([or([next]),always(or([not p,next(p)])),always(or([sometime(not p)]))]).", None),
    ("and([or([p\0]),always(or([not p,next(p)])),always(or([sometime(not p)]))]).", None),
    ("and([or([p]),always(or([not p,next(p)]))]).", False),
    ("and([or([p,p2]),always(or([not p,next(p)])),always(or([sometime(not p)]))]).", False),
    ("and([]).", False), ("", None),
]


# ----------------------------------------------------------------- the parts
class Tester:
    def __init__(self, directory, pool):
        self.dir, self.pool = directory, pool
        self.errors = 0

    def error(self, what, problem, text, answer=""):
        self.errors += 1
        print("ERROR: %s\n%s%s\n%s\n" % (what, problem, text if len(str(text)) < 4000 else str(text)[:4000] + "...", answer))
        if self.errors > 5:
            raise SystemExit("too many errors")

    def many(self, jobs):  # jobs: (problem text, file text); in the order given
        return self.pool.map(lambda j: run(j[0], j[1], self.dir), jobs)

    def part1(self):
        n = 0
        for name, (clauses, text) in fixed().items():
            code, answer = run(snf(clauses), text, self.dir)
            n += 1
            last = len(text.split("\n")) - 1
            good = code == 1 and rejected_line(answer) == last if name in OPEN else code == 0
            if not good:
                self.error("correct proof '%s'" % name, snf(clauses), text, answer)
        for (clauses, text), old, new, reason in expected_rejections():
            assert old in text, old
            changed = text.replace(old, new) if old == "\n" else text.replace(old, new, 1)
            code, answer = run(snf(clauses), changed, self.dir)
            n += 1
            if code != 1 or reason not in answer:
                self.error("expected a rejection with '%s'" % reason, snf(clauses), changed, answer)
        text = fixed()["loop, D empty"][1]
        for problem, good in SYNTAX:
            code, answer = run(problem, text, self.dir)
            n += 1
            if code != {True: 0, False: 1, None: 2}[good]:
                self.error("reader of the problem", problem, "", answer)
        for args in ([], ["x"], ["/nonexistent", "/nonexistent"], ["a", "b", "c"], [self.dir, self.dir]):
            p = subprocess.run([ARGS.checker] + args, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            if p.returncode != 2 or p.stdout:
                self.error("wrong call", str(args), "")
        print("1. fixed proofs, wrong lines and problem syntax: %d runs" % n)

    def part2(self):
        n = accepted = 0
        for name, (clauses, text) in fixed().items():
            jobs = sorted(set(mutations(text)))
            if ARGS.sample < 1:
                jobs = random.Random(ARGS.seed).sample(jobs, int(len(jobs) * ARGS.sample))
            a, b = self.compare(clauses, jobs)
            n, accepted = n + a, accepted + b
        # every short clause as a fact for w, d and k
        clauses, text = fixed()["counter facts"]
        head = text[:text.index("a 1 ")].replace("v 7 c2\n", "v 7 c2\nv 8 n\n") + "d 8 1 -2 0\n"
        rounds, q, cs = [(-1, 2, 3, 4)], 5, [6, 7]
        good = counter_facts(rounds, q, cs) | {cl("S", [-2], [-1, 2]), cl("E", [-2], [-1]), cl("E", [], [-2])}
        good |= conjunction_facts(8, [1, -2])
        lits = [l for p in range(1, 9) for l in (p, -p)]
        sets = [frozenset(s) for k in range(4) for s in itertools.combinations(lits, k)]
        every = [("I", s, frozenset()) for s in sets] + [("U", s, frozenset()) for s in sets]
        every += [("S", s, t) for s in sets for t in sets if len(s) < 3 and len(s) + len(t) < 4]
        every += [("E", s, frozenset([l])) for s in sets for l in lits if len(s) < 3]
        rng = random.Random(ARGS.seed)
        every = [c for c in every if c in good or rng.random() < ARGS.sample / 3]
        line = lambda c: "a 1 %s %s0%s\n" % (c[0], "".join("%d " % l for l in c[1]),
                                             "" if c[0] in "IU" else " %s0" % "".join("%d " % l for l in c[2]))
        for c, (code, answer) in zip(every, self.many([(snf(clauses), head + line(c)) for c in every])):
            n += 1
            if (rejected_line(answer) == head.count("\n") + 2) != (c in good):
                self.error("fact for a line w, d or k", snf(clauses), head + line(c), answer)
        print("2. systematic changes: %d runs, %d of them still proofs for both checkers" % (n, accepted))

    def compare(self, clauses, jobs):
        """Both checkers must give the same verdict."""
        accepted = 0
        problem = snf(clauses)
        for text, (code, answer) in zip(jobs, self.many([(problem, t) for t in jobs])):
            second = Second(clauses, text).verdict()
            if (answer[9:] if code == 0 else None) != second:
                self.error("the second checker says %s" % second, problem, text, answer)
            accepted += code == 0
        return len(jobs), accepted

    def part34(self):
        rng = random.Random(ARGS.seed)
        count = dict.fromkeys("unsat sat proofs counter induction changed facts models changed_models skipped".split(), 0)
        for round_ in range(ARGS.rounds):
            n = rng.choice([1, 2, 2, 3])
            clauses = []
            lit = lambda: rng.choice([1, -1]) * rng.randint(1, n)
            some = lambda k: [lit() for _ in range(rng.randrange(k))]
            for kind, most in (("I", 3), ("U", 3), ("S", 2 + 2 * n), ("E", 4)):
                for _ in range(rng.randrange(most)):
                    now = some(4 if kind in "IU" else 3)
                    if kind in "IU" and not now and rng.random() < .95:
                        now = [lit()]
                    clauses.append(cl(kind, now, [lit()] if kind == "E" else [lit()] + some(2) if kind == "S" else []))
            problem = snf(clauses, rng)
            graph = Graph(clauses, n)
            models = [m for m in (graph.model(rng) for _ in range(4)) if m]
            count["sat" if models else "unsat"] += 1
            # proofs
            counter = rng.choice([0, 0, 0, 1, 1, 2]) if n < 3 else 0
            induction = rng.random() < .4
            prover = Prover(clauses, n, rng, counter, induction, 0 if counter else rng.choice([0, 0, 1, 2]))
            verdict = prover.refute()
            if verdict is None:
                count["skipped"] += 1
                continue
            if verdict != (not models):
                self.error("test program: prover and brute force disagree", problem, prover.text())
                continue
            text = prover.text()
            if not verdict:  # look at all the facts: the last line is wrong
                text += "q 2147483647\n"
            code, answer = run(problem, text, self.dir)
            if code != (0 if verdict else 1) or not verdict and rejected_line(answer) != text.count("\n"):
                self.error("proof of the small prover not accepted", problem, text, answer)
                continue
            count["proofs"] += verdict
            count["counter"] += verdict and counter > 0
            count["induction"] += verdict and "\nn\n" in text
            changed = [text] * (not verdict)
            if text.count("\n") < 1500:
                changed += [random_mutation(text, rng) for _ in range(ARGS.changes)]
            if models:  # a changed end, so that there is something to accept
                ids = re.findall(r"^[iarhc] (\d+)", text, re.M)
                changed = [re.sub(r"q 2147483647\n\Z", lambda _: "q %s\n" % rng.choice(ids), t) if rng.random() < .5 and ids else t for t in changed]
            for t, (code, answer) in zip(changed, self.many([(problem, t) for t in changed])):
                count["changed"] += 1
                if code == 0 and models:
                    self.error("SATISFIABLE PROBLEM REFUTED", problem, t, answer)
                if len(t) < 20000 and (Second(clauses, t).verdict() is not None) != (code == 0):
                    self.error("the second checker disagrees", problem, t, answer)
                if models and code == 1:
                    lines = t.split("\n")[:rejected_line(answer) - 1]
                    for m in models:
                        wrong, k = false_fact(lines, m, NAMES)
                        count["facts"] += k
                        if wrong:
                            self.error("accepted fact is false in a model: %s %s" % (wrong, m), problem, t, answer)
            # models
            for states, back in models:
                names = list(range(1, n + 1))
                rng.shuffle(names)
                lines = ["trp-model 1"] + ["v %d %s" % (i + 1, NAMES[p]) for i, p in enumerate(names)]
                for s in states:
                    l = [i + 1 if s[p] else -i - 1 for i, p in enumerate(names)]
                    rng.shuffle(l)
                    lines.append(" ".join(["s"] + [str(x) for x in l] + ["0"]))
                lines.append("b %d" % back)
                text = "\n".join(lines) + "\n"
                code, answer = run(problem, text, self.dir)
                count["models"] += 1
                if answer != "VERIFIED Satisfiable":
                    self.error("correct model rejected", problem, text, answer)
                jobs = [random_mutation(text, rng) for _ in range(ARGS.changes // 3 + 1)]
                jobs += [re.sub(r"(?<=[ ])-?%d(?= )" % (rng.randrange(n) + 1), lambda m: str(-int(m.group())), text, count=0)
                         .replace("v -", "v ")]
                jobs += [re.sub(r"b \d+", "b %d" % rng.randrange(len(states)), text)]
                a, _ = self.compare(clauses, jobs)
                count["changed_models"] += a
        print("3./4. random problems: " + ", ".join("%s %d" % (k.replace("_", " "), v) for k, v in count.items()))
        if ARGS.rounds >= 100 and not (count["proofs"] and count["counter"] and count["induction"] and count["models"]):
            self.error("some rule was not tested", "", "")


    def part5(self):
        rng = random.Random(ARGS.seed)
        files = list(fixed().values())
        model = b"trp-model 1\nv 1 p\nv 2 q_1\ns 1 -2 0\ns -1 2 0\nb 0\n"
        pieces = [b"\0", b"\r", b"\n", b" ", b"\t", b"-", b"0", b"9" * 30, b"2147483647", b"-2147483647", b"2147483648", b"\xff", b"x" * 99]
        jobs = []
        for _ in range(10 * ARGS.rounds):
            clauses, text = rng.choice(files)
            two = [snf(clauses).encode(), rng.choice([text.encode()] * 4 + [model])]
            k = rng.choice([0, 1, 1, 1])
            for _ in range(rng.choice([1, 1, 2, 5])):
                i = rng.randrange(len(two[k]))
                j = i + rng.choice([0, 0, 1, 1, 2, 20, 10 ** 6])
                two[k] = two[k][:i] + rng.choice(pieces + [bytes([rng.randrange(256)]), b""]) + two[k][j:] or b" "
            jobs.append((two[0], two[1], k, clauses))
        verdicts = {0: 0, 1: 0, 2: 0}
        for (problem, text, k, clauses), (code, answer) in zip(jobs, self.many([j[:2] for j in jobs])):
            verdicts[code] += 1
            if k == 1 and code != (1 if Second(clauses, text).verdict() is None else 0):
                self.error("the second checker disagrees", problem, text, answer)
        print("5. random bytes: %d runs, exit status %s" % (len(jobs), verdicts))


# ---------------------------------------------------------------------- speed
def speed(steps, directory):
    """A proof with many r steps: walks through a ring of n propositions, with
    clauses of a few literals, forgetting facts that are no longer needed."""
    n, rng = 1000, random.Random(1)
    name = lambda i: "p%d" % (i % n + 1)
    problem = "and([or([p1]),always(or([not p1])),%s]).\n" % ",".join("always(or([not %s, next(%s)]))" % (name(i), name(i + 1)) for i in range(n))
    problem = problem.replace("next(p1)", "next(p1), next(p2)")
    snf_name, proof_name = os.path.join(directory, "speed.snf"), os.path.join(directory, "speed.prf")
    with open(snf_name, "w") as f:
        f.write(problem)
    with open(proof_name, "w") as f:
        f.write("trp-proof 1\n" + "".join("v %d %s\n" % (i + 1, name(i)) for i in range(n)))
        f.write("i 1 I 1 0\ni 2 U -1 0\n")
        for i in range(n):
            f.write("i %d S -%d 0 %s0\n" % (i + 3, i + 1, "%d " % (i + 2) if i + 1 < n else "1 2 "))
        keep = []
        for s in range(steps):
            i = rng.randrange(n - 1)
            extra = [rng.randrange(1, n + 1) for _ in range(6)]
            new = n + 3 + s
            hints = [i + 3]
            if keep and rng.random() < .5:  # weaken an earlier fact
                j, now, nxt = rng.choice(keep)
                now = now + extra[:1]
                hints = [j]
            else:
                now, nxt = [-i - 1] + extra[:3], [i + 2] + extra[3:]
            f.write("r %d S %s 0 %s 0 %s 0\n" % (new, " ".join(map(str, now)), " ".join(map(str, nxt)), " ".join(map(str, hints))))
            keep.append((new, now[:12], nxt) if len(now) <= 12 else (i + 3, [-i - 1], [i + 2]))
            if len(keep) == 100000:
                gone = [k for k, _, _ in keep if k > n + 2]
                f.write("x %s 0\n" % " ".join(map(str, gone)))
                keep = []
        f.write("r 2147483647 I 0 1 2 0\nq 2147483647\n")
    size = os.path.getsize(proof_name) / 1e6
    t = time.time()
    p = subprocess.run([ARGS.checker, snf_name, proof_name], stdout=subprocess.PIPE)
    t = time.time() - t
    import resource
    print("%s: %d steps, %.0f MB, %.2f s, %.0f MB/s, peak memory %d" % (p.stdout.decode().strip(), steps, size, t, size / t,
          resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss))


def main():
    global ARGS
    a = argparse.ArgumentParser()
    a.add_argument("--checker", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "trp_check"))
    a.add_argument("--rounds", type=int, default=150, help="number of random problems")
    a.add_argument("--changes", type=int, default=12, help="number of changed files for each proof")
    a.add_argument("--sample", type=float, default=0.1, help="part of the systematic changes to be tried")
    a.add_argument("--seed", type=int, default=1)
    a.add_argument("--jobs", type=int, default=2)
    a.add_argument("--speed", type=int, default=0, metavar="STEPS")
    ARGS = a.parse_args()
    with tempfile.TemporaryDirectory() as directory, ThreadPoolExecutor(ARGS.jobs) as pool:
        if ARGS.speed:
            return speed(ARGS.speed, directory)
        t = Tester(directory, pool)
        t.part1()
        t.part2()
        t.part34()
        t.part5()
    print("%d runs, %s" % (RUNS, "%d ERRORS" % t.errors if t.errors else "all as expected"))
    return 1 if t.errors else 0


if __name__ == "__main__":
    sys.exit(main())
