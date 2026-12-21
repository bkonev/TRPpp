/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  LTL to SNF translation: reductions of the SNF         * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
//
// The translation names subformulas by new propositions and defines
// them by clauses of the form always (not p or ...). Some of these
// names are not needed:
//
//  top:    a name p with the initial clause p and the step clause
//          not p or next p is true at all times (it names a top-level
//          always): every clause with p is true, and not p is false.
//
//  alias:  a name y whose only definition is not y or z (a literal)
//          stands for z: every occurrence of y is replaced by z.
//
//  inline: a name y is eliminated by resolution: every clause with y
//          (its uses) is resolved with every clause with not y (its
//          definitions), where the resolvents are SNF clauses and are
//          no more, and no longer, than the clauses they replace.
//
// Elimination is sound: the definitions hold at all times and not y
// occurs only in them, in the present, so y can be read as the
// conjunction of the rest of its definitions (alias: as z). A use with
// next y takes the definitions under next, which they must allow
// (present literals only); a use with sometime y needs a single
// definition, not y or l. A resolvent must be a clause of SNF: an
// initial clause has present literals only, and a clause has next
// literals or one sometime literal, not both. A name that occurs with
// one sign only is pure: its clauses can be satisfied by it and go.
//
// Only new propositions are eliminated: the SNF still speaks of the
// propositions of the formula.

#include <algorithm>
#include <deque>
#include <set>
#include <unordered_map>
#include "ltl/snf.h"

namespace Ltl
{
    namespace
    {
        enum Position { present = 0, next = 1, sometime = 2 };

        const size_t npos = static_cast<size_t>(-1);

        Position
        positionOf(const Node* l)
        {
            return l->kind == Kind::Lit ? present : l->kind == Kind::Next ? next : sometime;
        }

        const Node*
        baseOf(const Node* l)
        {
            return l->kind == Kind::Lit ? l : l->a;
        }

        class Reducer
        {
        public:
            Reducer(Store& store, unsigned firstName, const Improvements& improvements)
            : myStore(store), myFirstName(firstName), myImprovements(improvements) { }

            // false: a clause is not of the expected form; nothing changes
            bool load(const Clauses& c);
            void removeTrueNames();
            void eliminate();
            Clauses result() const;

        private:
            struct Entry
            {
                Clause literals;
                bool initial;
                bool dead;
                bool clean;         // no literal twice, no literal with its complement
                size_t order;       // the place of the clause it comes from
                size_t sub;         // and its place among those
                size_t nexts;       // its next literals
                size_t sometimes;   // and sometime literals
                std::unordered_map<const Node*, size_t> index;   // of a long clause, once looked up
            };
            struct Occurrence
            {
                size_t clause;
                size_t index;   // of the literal
            };
            struct Count
            {
                size_t literals, nexts, sometimes;
            };

            Store& myStore;
            unsigned myFirstName;
            Improvements myImprovements;
            std::vector<Entry> myClauses;
            std::vector<std::vector<Occurrence>> myUses;   // occurrences of the new propositions
            std::deque<unsigned> myQueue;
            std::vector<bool> myQueued;
            size_t mySub = 0;

            bool isName(unsigned atom) const { return atom >= myFirstName; }
            const Node* at(Position p, const Node* lit);
            const Node* complementOf(const Node* lit) { return at(positionOf(lit), myStore.complement(baseOf(lit))); }
            size_t add(Clause literals, bool initial, bool clean, size_t order, size_t sub);
            void noteUses(size_t id);
            bool isClean(const Clause& literals);
            size_t find(size_t id, const Node* lit);
            void enqueue(unsigned atom);
            void enqueueNames(const Clause& literals, unsigned except);
            bool tryEliminate(unsigned y);
            bool resolve(const Occurrence& use, const Occurrence& definition, Count& count, Clause* resolvent);
            bool normalise(Clause& literals);
        };

        const Node*
        Reducer::at(Position p, const Node* lit)
        {
            return p == present ? lit : p == next ? myStore.mkNext(lit) : myStore.mkSometime(lit);
        }

        bool
        Reducer::load(const Clauses& c)
        {
            const ClauseSet* sets[] = { &c.initial, &c.universal, &c.step, &c.eventuality };
            for (int k = 0; k < 4; ++k)
                for (size_t j = 0; j < sets[k]->size(); ++j)
                {
                    Clause literals(sets[k]->begin(j), sets[k]->end(j));
                    for (const Node* l : literals)
                        if (baseOf(l)->kind != Kind::Lit)
                            return false;
                    const bool clean = isClean(literals);
                    add(std::move(literals), k == 0, clean, myClauses.size(), 0);
                }
            return true;
        }

        size_t
        Reducer::add(Clause literals, bool initial, bool clean, size_t order, size_t sub)
        {
            const size_t id = myClauses.size();
            myClauses.push_back(Entry{std::move(literals), initial, false, clean, order, sub, 0, 0, {}});
            noteUses(id);
            return id;
        }

        // the occurrences of new propositions in clause id, and its next
        // and sometime literals
        void
        Reducer::noteUses(size_t id)
        {
            Entry& e = myClauses[id];
            e.nexts = e.sometimes = 0;
            e.index.clear();
            for (size_t i = 0; i < e.literals.size(); ++i)
            {
                const Node* l = e.literals[i];
                if (positionOf(l) == next) ++e.nexts;
                if (positionOf(l) == sometime) ++e.sometimes;
                const unsigned atom = baseOf(l)->atom;
                if (!isName(atom)) continue;
                if (myUses.size() <= atom - myFirstName)
                    myUses.resize(atom - myFirstName + 1);
                myUses[atom - myFirstName].push_back(Occurrence{id, i});
            }
        }

        bool
        Reducer::isClean(const Clause& literals)
        {
            const unsigned seen = myStore.newStamp();
            for (const Node* l : literals)
            {
                if (l->stamp == seen) return false;
                l->stamp = seen;
            }
            for (const Node* l : literals)
                if (complementOf(l)->stamp == seen) return false;
            return true;
        }

        // Where lit is in clause id (npos: not there). A long clause keeps
        // a table: each time one of its names is eliminated, all its other
        // names are tried again, and a disjunction of thousands of names
        // must not be searched from the start at each try.
        size_t
        Reducer::find(size_t id, const Node* lit)
        {
            Entry& e = myClauses[id];
            if (e.literals.size() <= 16)
            {
                for (size_t i = 0; i < e.literals.size(); ++i)
                    if (e.literals[i] == lit) return i;
                return npos;
            }
            if (e.index.empty())
                for (size_t i = 0; i < e.literals.size(); ++i)
                    e.index.emplace(e.literals[i], i);   // the first, if twice
            const auto it = e.index.find(lit);
            return it == e.index.end() ? npos : it->second;
        }

        // A name with the initial clause p and the step clause not p or
        // next p is true at all times.
        void
        Reducer::removeTrueNames()
        {
            bool changed = false;
            while (true)
            {
                std::set<unsigned> units, steps;
                for (const Entry& e : myClauses)
                {
                    if (e.dead) continue;
                    if (e.initial && e.literals.size() == 1 && e.literals[0]->kind == Kind::Lit
                            && e.literals[0]->positive && isName(e.literals[0]->atom))
                        units.insert(e.literals[0]->atom);
                    if (!e.initial && e.literals.size() == 2)
                    {
                        const Node* x = e.literals[0];
                        const Node* y = e.literals[1];
                        if (x->kind == Kind::Lit && !x->positive && y->kind == Kind::Next
                                && y->a == myStore.complement(x))
                            steps.insert(x->atom);
                    }
                }
                std::vector<bool> isTrue;
                bool any = false;
                for (unsigned p : units)
                    if (steps.count(p))
                    {
                        if (isTrue.size() <= p) isTrue.resize(p + 1);
                        isTrue[p] = true;
                        any = true;
                    }
                if (!any)
                    break;
                changed = true;
                for (Entry& e : myClauses)
                {
                    if (e.dead) continue;
                    Clause kept;
                    for (const Node* l : e.literals)
                    {
                        const Node* b = baseOf(l);
                        if (b->atom < isTrue.size() && isTrue[b->atom])
                        {
                            if (b->positive) { e.dead = true; break; }   // true
                            continue;                                    // false
                        }
                        kept.push_back(l);
                    }
                    if (!e.dead)
                        e.literals.swap(kept);
                }
            }
            if (!changed)
                return;
            // the clauses lost literals: where the names are
            myUses.clear();
            for (size_t id = 0; id < myClauses.size(); ++id)
                if (!myClauses[id].dead)
                    noteUses(id);
        }

        void
        Reducer::enqueue(unsigned atom)
        {
            const unsigned k = atom - myFirstName;
            if (myQueued.size() <= k) myQueued.resize(k + 1);
            if (myQueued[k]) return;
            myQueued[k] = true;
            myQueue.push_back(atom);
        }

        void
        Reducer::enqueueNames(const Clause& literals, unsigned except)
        {
            for (const Node* l : literals)
            {
                const unsigned atom = baseOf(l)->atom;
                if (isName(atom) && atom != except)
                    enqueue(atom);
            }
        }

        void
        Reducer::eliminate()
        {
            for (unsigned a = myFirstName; a < myFirstName + myUses.size(); ++a)
                enqueue(a);
            while (!myQueue.empty())
            {
                const unsigned y = myQueue.front();
                myQueue.pop_front();
                myQueued[y - myFirstName] = false;
                if (y - myFirstName < myUses.size())
                    tryEliminate(y);
            }
        }

        // Repeated literals once (the first), the present ones first, then
        // the next ones, then the sometime one. False: a tautology.
        bool
        Reducer::normalise(Clause& literals)
        {
            const unsigned seen = myStore.newStamp();
            Clause kept;
            for (const Node* l : literals)
            {
                if (l->stamp == seen) continue;
                l->stamp = seen;
                kept.push_back(l);
            }
            for (const Node* l : kept)
                if (at(positionOf(l), myStore.complement(baseOf(l)))->stamp == seen)
                    return false;
            std::stable_sort(kept.begin(), kept.end(), [](const Node* x, const Node* y) {
                return positionOf(x) < positionOf(y);
            });
            literals.swap(kept);
            return true;
        }

        bool
        Reducer::tryEliminate(unsigned y)
        {
            std::vector<Occurrence>& uses = myUses[y - myFirstName];
            std::vector<Occurrence> live;
            for (const Occurrence& o : uses)
                if (!myClauses[o.clause].dead) live.push_back(o);
            std::sort(live.begin(), live.end(), [](const Occurrence& a, const Occurrence& b) {
                return a.clause != b.clause ? a.clause < b.clause : a.index < b.index;
            });
            uses = live;
            if (live.empty())
                return false;

            std::vector<Occurrence> positive, negative;
            for (size_t i = 0; i < live.size(); ++i)
            {
                if (i > 0 && live[i].clause == live[i - 1].clause)
                    return false;   // twice in a clause
                const Entry& e = myClauses[live[i].clause];
                const Node* l = e.literals[live[i].index];
                if (baseOf(l)->positive)
                    positive.push_back(live[i]);
                else if (positionOf(l) == present && !e.initial)
                    negative.push_back(live[i]);
                else
                    return false;
            }

            std::vector<Entry> resolvents;
            if (!positive.empty() && !negative.empty())
            {
                const Clause& first = myClauses[negative[0].clause].literals;
                const bool alias = negative.size() == 1 && first.size() == 2
                    && positionOf(first[1 - negative[0].index]) == present;
                if (!(alias && myImprovements.alias) && !myImprovements.inline_)
                    return false;
                if (!alias && positive.size() * negative.size() > 64)
                    return false;
                // first count, then build: a long clause is not copied for
                // a try that fails
                size_t removedLiterals = 0, removedEventualities = 0;
                for (const std::vector<Occurrence>* side : { &positive, &negative })
                    for (const Occurrence& o : *side)
                    {
                        removedLiterals += myClauses[o.clause].literals.size();
                        removedEventualities += myClauses[o.clause].sometimes;
                    }
                size_t count = 0, literals = 0, eventualities = 0;
                for (const Occurrence& p : positive)
                {
                    const Entry& use = myClauses[p.clause];
                    const Position where = positionOf(use.literals[p.index]);
                    for (const Occurrence& n : negative)
                    {
                        const Clause& definition = myClauses[n.clause].literals;
                        for (size_t i = 0; i < definition.size(); ++i)
                            if (i != n.index && positionOf(definition[i]) != present
                                    && (where != present || use.initial))
                                return false;
                        if (where == sometime && (negative.size() != 1 || definition.size() != 2))
                            return false;
                        Count c;
                        if (!resolve(p, n, c, nullptr))
                            continue;   // a tautology
                        if (c.sometimes > 1 || (c.sometimes == 1 && c.nexts > 0))
                            return false;   // not a clause of SNF
                        ++count;
                        literals += c.literals;
                        eventualities += c.sometimes;
                    }
                }
                if (!alias && (count > positive.size() + negative.size()
                               || literals > removedLiterals || eventualities > removedEventualities))
                    return false;
                for (const Occurrence& p : positive)
                    for (const Occurrence& n : negative)
                    {
                        Count c;
                        Clause r;
                        if (resolve(p, n, c, &r))
                        {
                            const Entry& use = myClauses[p.clause];
                            resolvents.push_back(Entry{std::move(r), use.initial, false, true, use.order, 0, 0, 0, {}});
                        }
                    }
            }
            // (a pure name: its clauses go, with no resolvents)

            for (const Occurrence& o : live)
            {
                myClauses[o.clause].dead = true;
                myClauses[o.clause].index.clear();
                enqueueNames(myClauses[o.clause].literals, y);
            }
            uses.clear();
            for (Entry& r : resolvents)
            {
                enqueueNames(r.literals, y);
                add(std::move(r.literals), r.initial, true, r.order, ++mySub);
            }
            return true;
        }

        // The resolvent of a use of y with a definition: the use with the
        // rest of the definition in the place of y, normalised (false: a
        // tautology), and its size; built only if resolvent is not null.
        // For clean clauses only the rest is looked up in the use, which
        // can be long.
        bool
        Reducer::resolve(const Occurrence& p, const Occurrence& n, Count& count, Clause* resolvent)
        {
            const Entry& use = myClauses[p.clause];
            const Entry& definition = myClauses[n.clause];
            const Position where = positionOf(use.literals[p.index]);
            Clause rest;
            for (size_t i = 0; i < definition.literals.size(); ++i)
                if (i != n.index)
                    rest.push_back(at(where, definition.literals[i]));

            if (!use.clean || !definition.clean)
            {
                Clause r(use.literals.begin(), use.literals.begin() + p.index);
                r.insert(r.end(), rest.begin(), rest.end());
                r.insert(r.end(), use.literals.begin() + p.index + 1, use.literals.end());
                if (!normalise(r))
                    return false;
                count = Count{r.size(), 0, 0};
                for (const Node* l : r)
                {
                    if (positionOf(l) == next) ++count.nexts;
                    if (positionOf(l) == sometime) ++count.sometimes;
                }
                if (resolvent) resolvent->swap(r);
                return true;
            }

            // Neither clause repeats a literal or has one with its
            // complement, so the resolvent can only repeat a literal of
            // the use (once: the first copy) or have a literal of the rest
            // with its complement in the use.
            count = Count{use.literals.size() - 1, use.nexts - (where == next), use.sometimes - (where == sometime)};
            Clause added;                  // the literals of the rest that stay
            std::vector<size_t> repeated;  // the literals of the use that go
            for (const Node* l : rest)
            {
                if (find(p.clause, complementOf(l)) != npos)
                    return false;
                const size_t j = find(p.clause, l);
                if (j != npos && j < p.index)
                    continue;
                if (j != npos)
                    repeated.push_back(j);
                else
                {
                    ++count.literals;
                    if (positionOf(l) == next) ++count.nexts;
                    if (positionOf(l) == sometime) ++count.sometimes;
                }
                added.push_back(l);
            }
            if (!resolvent)
                return true;
            // as normalise orders it: by position, otherwise in place
            std::sort(repeated.begin(), repeated.end());
            Clause byPosition[3];
            size_t k = 0;
            for (size_t i = 0; i < use.literals.size(); ++i)
            {
                if (i == p.index)
                    for (const Node* l : added)
                        byPosition[positionOf(l)].push_back(l);
                else if (k < repeated.size() && repeated[k] == i)
                    ++k;
                else
                    byPosition[positionOf(use.literals[i])].push_back(use.literals[i]);
            }
            resolvent->clear();
            for (const Clause& c : byPosition)
                resolvent->insert(resolvent->end(), c.begin(), c.end());
            return true;
        }

        // the live clauses in order, each once, by kind
        Clauses
        Reducer::result() const
        {
            std::vector<size_t> ids;
            for (size_t id = 0; id < myClauses.size(); ++id)
                if (!myClauses[id].dead) ids.push_back(id);
            std::stable_sort(ids.begin(), ids.end(), [this](size_t x, size_t y) {
                const Entry& a = myClauses[x];
                const Entry& b = myClauses[y];
                return a.order != b.order ? a.order < b.order : a.sub < b.sub;
            });
            Clauses c;
            std::set<std::pair<bool, Clause>> seen;
            for (size_t id : ids)
            {
                const Entry& e = myClauses[id];
                Clause sorted = e.literals;
                std::sort(sorted.begin(), sorted.end());
                if (!seen.insert(std::make_pair(e.initial, sorted)).second)
                    continue;
                ClauseSet* set = &c.universal;
                if (e.initial) set = &c.initial;
                else
                    for (const Node* l : e.literals)
                    {
                        if (positionOf(l) == sometime) { set = &c.eventuality; break; }
                        if (positionOf(l) == next) set = &c.step;
                    }
                set->literals.insert(set->literals.end(), e.literals.begin(), e.literals.end());
                set->start.push_back(set->literals.size());
            }
            return c;
        }
    } // namespace

    void
    reduce(Clauses& clauses, Store& store, unsigned firstName, const Improvements& improvements)
    {
        Reducer reducer(store, firstName, improvements);
        if (!reducer.load(clauses))
            return;
        if (improvements.top)
            reducer.removeTrueNames();
        if (improvements.alias || improvements.inline_)
            reducer.eliminate();
        clauses = reducer.result();
    }
} // namespace Ltl
