/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Forward reachability on a clause set by IC3           * */
/* *  (property-directed reachability)                      * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __REACHABILITY_H__
#define __REACHABILITY_H__

#ifdef TRP_HAVE_CADICAL

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <queue>
#include <set>
#include <unordered_set>
#include <vector>
#include <cadical.hpp>

namespace TemporalProver
{
    // Is a state in which a literal holds reachable from an initial state?
    // The states are the assignments that satisfy the universal clauses,
    // the steps are given by the step clauses. The propositions are
    // 1..n, a literal is +p or -p; see InductionRule::InputClause for the
    // clauses. A cube is a conjunction of literals; a lemma is a blocked
    // cube, that is, the clause of the negated literals.
    //
    // State propositions. A step clause restricts the second state only
    // by the literals of its next part. So if x steps to y, and z agrees
    // with y on every proposition that occurs in a next part, x also steps
    // to z. Hence whether a state can be entered, and then left towards
    // the target by a suitable choice of the others, depends only on these
    // propositions. With those of the initial clauses they are called
    // state propositions here, and cubes are over them only.
    //
    // Definitions. A proposition g that is not a state proposition and has
    // the universal clauses of g <-> (a_1 and ... and a_k), for literals g
    // and a_i, is defined by the a_i (as long as no cycle arises). The
    // remaining propositions are inputs. Values of the state propositions
    // and inputs determine the rest, and all universal clauses but those of
    // the definitions, called constraints, have to be checked.
    //
    // Predecessors. When x steps to y in the cube, lift() gives a cube
    // around x all of whose states step into the cube, or do so with
    // the inputs of x. (See there.) So a path found is a real one.
    template<typename InputClause>
    class Reachability
    {
    public:
        typedef int PLit;
        typedef std::vector<PLit> Cube; // sorted

        explicit Reachability(CaDiCaL::Terminator* terminator)
        : myTerminator(terminator)
        {
            myLemmas.resize(2);         // level 0 (initial states) is not used
        }

        unsigned long calls = 0;
        unsigned long limit = static_cast<unsigned long>(-1);   // of calls, then it stops

        // The clause set, over the propositions 1..n. keep: propositions that
        // clauses added later may mention, besides the state propositions.
        // latches: n+1..n+latches are for addLatch
        void
        load(int n, const std::vector<InputClause>& clauses, const std::vector<int>& keep,
                int latches = 0)
        {
            myClauses = clauses;
            grow(n);
            for (size_t i = 0; i < myClauses.size(); ++i)
            {
                if (myClauses[i].kind == InputClause::initial)
                    for (PLit p : myClauses[i].now) addState(std::abs(p));
                for (PLit p : myClauses[i].next) addState(std::abs(p));
                enter(i);
            }
            findDefinitions();
            findFree(myStateProps);
            simplify(keep);
            for (const InputClause& c : myClauses)
            {
                if (c.kind != InputClause::initial) continue;
                myPermanent.push_back(-myActInit);
                for (PLit p : c.now) myPermanent.push_back(X(p));
                myPermanent.push_back(0);
            }
            grow(n + latches);
            rebuild();
        }

        // Adds the initial and step clauses of a new state proposition.
        // They must define next(p), so that the lemmas stay true
        void
        addLatch(int p, const std::vector<InputClause>& clauses)
        {
            addState(p);
            for (const InputClause& c : clauses)
            {
                myClauses.push_back(c);
                enter(myClauses.size() - 1);
                Cube clause;
                if (c.kind == InputClause::initial) clause.push_back(-myActInit);
                for (PLit l : c.now) clause.push_back(X(l));
                for (PLit l : c.next) clause.push_back(Y(l));
                addPermanent(clause);
            }
            findFree(std::vector<int>(1, p));
        }

        // Excludes the states that are in none of the cubes (over the
        // propositions of load). A cube of several literals gets a name.
        // The lemmas stay, as there are only fewer states
        void
        addExclusion(const std::vector<Cube>& cubes)
        {
            InputClause some;
            some.kind = InputClause::universal;
            some.id = -1;
            Cube clause;
            for (const Cube& cube : cubes)
            {
                if (cube.size() == 1)
                {
                    some.now.push_back(cube[0]);
                    continue;
                }
                const int name = myN + 1;
                grow(name);
                myX[name] = fresh();
                myY[name] = fresh();
                Definition& d = myDefinitions[name];
                d.output = name;
                d.inputs = cube;
                myOrder.push_back(name);
                myOrderNext.push_back(name);
                for (int side = 0; side < 2; ++side)
                {
                    // a solver only uses the name positively
                    for (PLit p : cube)
                    {
                        clause.assign(1, side ? -Y(name) : -X(name));
                        clause.push_back(side ? Y(p) : X(p));
                        addPermanent(clause);
                    }
                }
                some.now.push_back(name);
            }
            for (int side = 0; side < 2; ++side)
            {
                clause.clear();
                for (PLit p : some.now) clause.push_back(side ? Y(p) : X(p));
                addPermanent(clause);
            }
            myConstraints.push_back(myClauses.size());
            myClauses.push_back(some);
            myClauseMark.push_back(0);
        }

        // adds a clause known to be an invariant (the negated cube)
        void
        addInvariant(const Cube& cube)
        {
            myInvariant.push_back(cube);
            addClause(cube, 0);
        }

        // after prove has returned 0: the cubes of an inductive set of
        // clauses that excludes the target
        std::vector<Cube>
        invariant() const
        {
            std::vector<Cube> result = myInvariant;
            result.insert(result.end(), myFixpoint.begin(), myFixpoint.end());
            return result;
        }

        // From now on the paths start in this state (a value for every state
        // proposition), and the frames are empty
        void
        start(const Cube& state)
        {
            myStart = state;
            std::fill(myInitialUnit.begin(), myInitialUnit.end(), 0);
            for (PLit p : state) myInitialUnit[index(p)] = 1;
            myLemmas.assign(2, std::vector<Cube>());
            myAct.assign(1, 0);
            myAct.push_back(fresh());
            maintain();
        }

        // The frames, to go on from the same start state later. Lemmas stay
        // true when states are excluded meanwhile
        struct Frames
        {
            Cube start;
            std::vector<std::vector<Cube>> lemmas;
        };

        Frames
        frames() const { return Frames{myStart, myLemmas}; }

        void
        resume(const Frames& frames)
        {
            start(frames.start);
            myLemmas = frames.lemmas;
            while (myAct.size() < myLemmas.size()) myAct.push_back(fresh());
            for (size_t j = 1; j < myLemmas.size(); ++j)
                for (const Cube& cube : myLemmas[j])
                {
                    addClause(cube, j);
                    ++myAdded;
                }
        }

        // an initial state: 10, with the values of the state propositions;
        // 20: there is none; 0: stopped
        int
        initialState(Cube& state)
        {
            mySolver->assume(myActInit);
            const int r = solve();
            if (r == 10) readState(state, false);
            return r;
        }

        // after prove has returned 1: follows the path from the start state
        // to its last state, whose state propositions state gets. The
        // states before it are added to passed, with the values of all
        // propositions (by number). false if stopped
        bool
        follow(Cube& state, std::vector<std::vector<bool>>& passed)
        {
            state = myStart;
            for (size_t i = 1; i < myPath.size(); ++i)
            {
                for (PLit p : state) mySolver->assume(X(p));
                for (PLit p : myPath[i]) mySolver->assume(Y(p));
                if (solve() != 10) return false;
                readModel();
                passed.push_back(std::vector<bool>(myNow.begin(), myNow.end()));
                readState(state, true);
            }
            return true;
        }

        // 10: the state has a successor; 20: it has none, nor has any state
        // in the cube core, which contains it; 0: stopped
        int
        successor(const Cube& state, Cube& core)
        {
            for (PLit p : state) mySolver->assume(X(p));
            int r = solve();
            if (r != 20) return r;
            core.clear();
            for (PLit p : state) if (mySolver->failed(X(p))) core.push_back(p);
            for (size_t k = 0; k < core.size() && core.size() > 1; )
            {
                Cube smaller;
                for (size_t i = 0; i < core.size(); ++i) if (i != k) smaller.push_back(core[i]);
                for (PLit p : smaller) mySolver->assume(X(p));
                r = solve();
                if (r == 0) return 0;
                if (r == 10) { ++k; continue; }
                Cube next;
                for (PLit p : smaller) if (mySolver->failed(X(p))) next.push_back(p);
                core = next;
                k = std::min(k, core.size());
            }
            return 20;
        }

        // after prove(l) has returned 0: those cubes of the fixed point that
        // the proof that l stays false needs. false if stopped
        bool
        inductiveCore(PLit l, std::vector<Cube>& result)
        {
            std::vector<int> selectors;
            for (const Cube& cube : myFixpoint)
            {
                selectors.push_back(fresh());
                mySolver->add(-selectors.back());
                for (PLit p : cube) mySolver->add(-X(p));
                mySolver->add(0);
            }
            std::vector<char> taken(myFixpoint.size(), 0);
            std::vector<Cube> open(1, Cube(1, l));
            result.clear();
            while (!open.empty())
            {
                const Cube cube = open.back();
                open.pop_back();
                for (int s : selectors) mySolver->assume(s);
                for (PLit p : cube) mySolver->assume(Y(p));
                if (solve() != 20) return false;
                for (size_t i = 0; i < selectors.size(); ++i)
                {
                    if (taken[i] || !mySolver->failed(selectors[i])) continue;
                    taken[i] = 1;
                    if (myFixpoint[i] == Cube(1, l)) continue;
                    result.push_back(myFixpoint[i]);
                    open.push_back(myFixpoint[i]);
                }
            }
            return true;
        }

        // 0: no state with the state literal l is reachable; 1: one is;
        // -1: stopped. The frames are kept for the next call
        int
        prove(PLit l)
        {
            const Cube target(1, l);
            myFixpoint.clear();
            myPath.assign(1, target);
            // excluded by the invariant or the universal clauses?
            mySolver->assume(X(l));
            int r = solve();
            if (r != 10) return r == 20 ? 0 : -1;
            r = meetsInit(target);
            if (r != 20) return r == 10 ? 1 : -1;
            while (true)
            {
                r = block(target);
                if (r != 0) return r;
                r = propagate();
                if (r != 0) return r > 0 ? 0 : -1;
            }
        }

    private:
        struct Definition
        {
            PLit output = 0;            // output <-> and of the inputs
            std::vector<PLit> inputs;
        };

        struct Obligation
        {
            size_t level;
            unsigned long depth;        // steps to the target
            unsigned long number;
            long node;                  // its place in the tree of paths
            Cube cube;
            bool
            operator<(const Obligation& other) const
            {
                // the top of the queue: the lowest level, then the deepest
                if (level != other.level) return level > other.level;
                if (depth != other.depth) return depth < other.depth;
                return number < other.number;
            }
        };

        CaDiCaL::Terminator* myTerminator;
        int myN = 0;
        std::vector<InputClause> myClauses;

        std::vector<char> myIsState;            // by proposition
        std::vector<int> myStateProps;
        std::vector<int> myInputs;              // neither state nor defined
        std::vector<Definition> myDefinitions;  // by proposition
        std::vector<int> myOrder;               // defined propositions, inputs first
        std::vector<int> myOrderNext;           // those that the constraints need
        std::vector<size_t> myConstraints;      // universal clauses
        std::vector<int> myFixed;               // state propositions that are not free
        std::vector<std::vector<size_t>> myEntering; // step clauses by next proposition
        std::vector<char> myInitialUnit;        // by index(literal)

        // the solver
        std::unique_ptr<CaDiCaL::Solver> mySolver;
        int myVars = 0;
        std::vector<int> myX, myY;              // by proposition; 0: none
        std::vector<int> myPermanent;           // clauses, each ended by 0
        int myActInit = 0;
        std::vector<int> myAct;                 // by level
        size_t myAdded = 0;                     // lemmas since it was made

        std::vector<std::vector<Cube>> myLemmas; // by the last level they hold at
        std::vector<Cube> myInvariant;
        std::vector<Cube> myFixpoint;
        Cube myStart;                           // empty: the initial clauses
        std::vector<Cube> myPath;
        std::vector<double> myActivity;         // by index(literal)

        // the last model, by index of the proposition
        std::vector<char> myNow, myNext;

        // lift()
        std::vector<int> myCost;
        std::vector<unsigned> myMark, myClauseMark;
        unsigned myStamp = 0;

        static size_t index(PLit p) { return 2 * static_cast<size_t>(std::abs(p)) + (p < 0); }
        static size_t var(PLit p) { return static_cast<size_t>(std::abs(p)); }
        int X(PLit p) const { return p > 0 ? myX[var(p)] : -myX[var(p)]; }
        int Y(PLit p) const { return p > 0 ? myY[var(p)] : -myY[var(p)]; }
        int fresh() { return ++myVars; }

        int
        solve()
        {
            if (calls >= limit || myTerminator->terminate())
            {
                mySolver->reset_assumptions();  // and the constraint
                return 0;
            }
            ++calls;
            const int r = mySolver->solve();
            return r == 10 || r == 20 ? r : 0;
        }

        void
        grow(int n)
        {
            myN = n;
            const size_t size = static_cast<size_t>(n) + 1;
            myIsState.resize(size, 0);
            myInitialUnit.resize(2 * size, 0);
            myActivity.resize(2 * size, 0);
            myEntering.resize(size);
            myDefinitions.resize(size);
            myX.resize(size, 0);
            myY.resize(size, 0);
            myCost.resize(size, 0);
            myMark.resize(size, 0);
            myNow.resize(size, 0);
            myNext.resize(size, 0);
        }

        void
        addState(int p)
        {
            if (myIsState[p]) return;
            myIsState[p] = 1;
            myStateProps.push_back(p);
            myX[p] = fresh();
            myY[p] = fresh();
        }

        void
        enter(size_t i)
        {
            const InputClause& c = myClauses[i];
            if (c.kind == InputClause::initial && c.now.size() == 1)
                myInitialUnit[index(c.now[0])] = 1;
            for (PLit p : c.next)
                if (myEntering[var(p)].empty() || myEntering[var(p)].back() != i)
                    myEntering[var(p)].push_back(i);
            myClauseMark.resize(myClauses.size(), 0);
        }

        void
        addPermanent(const Cube& clause)
        {
            for (int l : clause) mySolver->add(l);
            mySolver->add(0);
            myPermanent.insert(myPermanent.end(), clause.begin(), clause.end());
            myPermanent.push_back(0);
        }

        // The universal clauses at x, the step clauses, and the constraints
        // at y with the definitions they need. The solver eliminates
        // defined propositions; readModel computes their values
        void
        simplify(const std::vector<int>& keep)
        {
            const size_t size = static_cast<size_t>(myN) + 1;
            std::vector<char> wanted(size, 0);
            for (size_t i : myConstraints)
                for (PLit p : myClauses[i].now) wanted[var(p)] = 1;
            for (size_t k = myOrder.size(); k-- > 0; )
                if (wanted[myOrder[k]])
                    for (PLit p : myDefinitions[myOrder[k]].inputs) wanted[var(p)] = 1;
            for (int g : myOrder) if (wanted[g]) myOrderNext.push_back(g);
            for (int p = 1; p <= myN; ++p)
            {
                if (!myIsState[p] && myDefinitions[p].output == 0) myInputs.push_back(p);
                if (!myX[p]) myX[p] = fresh();
                if (!myY[p] && wanted[p]) myY[p] = fresh();
            }
            myActInit = fresh();
            CaDiCaL::Solver solver;
            solver.connect_terminator(myTerminator);
            // only what keeps the clauses equivalent over the frozen
            // variables, and makes no new variables
            for (const char* option : {"decompose", "congruence", "sweep", "factor", "block",
                    "cover", "condition", "lucky", "walk"})
                solver.set(option, 0);
            const auto add = [&](const std::vector<PLit>& now, const std::vector<PLit>& next) {
                for (PLit p : now) solver.add(X(p));
                for (PLit p : next) solver.add(Y(p));
                solver.add(0);
            };
            const std::vector<PLit> none;
            for (const InputClause& c : myClauses)
                if (c.kind != InputClause::initial) add(c.now, c.next);
            for (size_t i : myConstraints) add(none, myClauses[i].now);
            for (int g : myOrderNext)
            {
                const Definition& d = myDefinitions[g];
                std::vector<PLit> all(1, d.output);
                for (PLit p : d.inputs)
                {
                    all.push_back(-p);
                    add(none, {-d.output, p});
                }
                add(none, all);
            }
            const auto freeze = [&solver](int v) { if (v) { solver.add(v); solver.add(-v); solver.add(0); solver.freeze(v); } };
            for (int p : myStateProps) freeze(myX[p]), freeze(myY[p]);
            for (int p : myInputs) freeze(myX[p]), freeze(myY[p]);
            for (int p : keep) freeze(myX[p]);
            struct Collect : public CaDiCaL::ClauseIterator
            {
                std::vector<int>* out;
                bool
                clause(const std::vector<int>& c) override
                {
                    out->insert(out->end(), c.begin(), c.end());
                    out->push_back(0);
                    return true;
                }
            } collect;
            collect.out = &myPermanent;
            if (solver.simplify(1) == 20)
                myPermanent.assign(1, 0);
            else
                solver.traverse_clauses(collect);
        }

        void
        findDefinitions()
        {
            const size_t size = static_cast<size_t>(myN) + 1;
            std::vector<size_t> universal;
            std::unordered_set<unsigned long long> binary;
            auto key = [size](PLit a, PLit b) {
                unsigned long long i = index(a), j = index(b);
                if (i > j) std::swap(i, j);
                return i * (2 * size) + j;
            };
            for (size_t i = 0; i < myClauses.size(); ++i)
            {
                const InputClause& c = myClauses[i];
                if (c.kind != InputClause::universal) continue;
                universal.push_back(i);
                if (c.now.size() == 2) binary.insert(key(c.now[0], c.now[1]));
            }
            // longer clauses first: a gate rather than an equivalence, and
            // a constant only when there is nothing else
            std::stable_sort(universal.begin(), universal.end(), [this](size_t a, size_t b) {
                    return myClauses[a].now.size() > myClauses[b].now.size(); });
            for (size_t i : universal)
            {
                const std::vector<PLit>& c = myClauses[i].now;
                for (PLit g : c)
                {
                    if (myIsState[var(g)] || myDefinitions[var(g)].output != 0) continue;
                    bool all = true;
                    for (PLit p : c)
                        if (p != g && !binary.count(key(-g, -p))) { all = false; break; }
                    if (!all) continue;
                    Definition& d = myDefinitions[var(g)];
                    d.output = g;
                    for (PLit p : c) if (p != g) d.inputs.push_back(-p);
                    break;
                }
            }
            // inputs first; a definition that closes a cycle is dropped
            myOrder.clear();
            std::vector<char> colour(size, 0);
            for (int root = 1; root <= myN; ++root)
            {
                if (colour[root] || myDefinitions[root].output == 0) continue;
                std::vector<std::pair<int, size_t>> stack(1, std::make_pair(root, 0));
                colour[root] = 1;
                while (!stack.empty())
                {
                    const int g = stack.back().first;
                    Definition& d = myDefinitions[g];
                    if (stack.back().second == d.inputs.size())
                    {
                        colour[g] = 2;
                        if (d.output != 0) myOrder.push_back(g);
                        stack.pop_back();
                        continue;
                    }
                    const int a = std::abs(d.inputs[stack.back().second++]);
                    if (myDefinitions[a].output == 0 || colour[a] == 2) continue;
                    if (colour[a] == 1)
                    {
                        d = Definition();       // g is an input after all
                        stack.back().second = 0;
                        continue;
                    }
                    colour[a] = 1;
                    stack.push_back(std::make_pair(a, 0));
                }
            }
            // the universal clauses that no definition covers
            std::unordered_set<unsigned long long> covered;
            for (int g : myOrder)
                for (PLit a : myDefinitions[g].inputs)
                    covered.insert(key(-myDefinitions[g].output, a));
            myConstraints.clear();
            for (size_t i : universal)
            {
                const std::vector<PLit>& c = myClauses[i].now;
                bool covers = c.size() == 2 && covered.count(key(c[0], c[1]));
                for (size_t k = 0; k < c.size() && !covers; ++k)
                {
                    const Definition& d = myDefinitions[var(c[k])];
                    if (d.output != c[k] || d.inputs.size() + 1 != c.size()) continue;
                    covers = true;
                    for (PLit p : c)
                        if (p != c[k] && std::find(d.inputs.begin(), d.inputs.end(), -p) == d.inputs.end())
                            covers = false;
                }
                if (!covers) myConstraints.push_back(i);
            }
        }

        // Free state propositions: for every first state of a step, some
        // value satisfies all step clauses with the proposition in the next
        // part, whatever the rest of the second state is. (1) p occurs
        // there with one sign only; or (2) p is alone in these next parts,
        // and no two of the clauses, one for p and one for not p, can both
        // ask for it, as with a definition of next(p)
        void
        findFree(const std::vector<int>& props)
        {
            for (int p : props)
            {
                std::vector<size_t> sign[2];
                bool alone = true;
                for (size_t i : myEntering[p])
                {
                    const InputClause& c = myClauses[i];
                    alone = alone && c.next.size() == 1;
                    for (PLit l : c.next) if (var(l) == static_cast<size_t>(p)) sign[l < 0].push_back(i);
                }
                bool free = sign[0].empty() || sign[1].empty();
                if (!free && alone)
                {
                    free = true;
                    for (size_t a : sign[0])
                        for (size_t b : sign[1])
                        {
                            const std::vector<PLit>& other = myClauses[b].now;
                            bool tautology = false;
                            for (PLit l : myClauses[a].now)
                                if (std::find(other.begin(), other.end(), -l) != other.end())
                                    tautology = true;
                            free = free && tautology;
                        }
                }
                if (!free) myFixed.push_back(p);
            }
        }

        // The solver has the permanent clauses, with the initial ones under
        // an activation literal, and the lemmas, each under the literal of
        // its level. Frame i assumes the levels >= i
        void
        rebuild()
        {
            mySolver.reset(new CaDiCaL::Solver);
            mySolver->configure("plain");
            mySolver->connect_terminator(myTerminator);
            for (int l : myPermanent) mySolver->add(l);
            myAct.assign(1, 0);
            while (myAct.size() < myLemmas.size()) myAct.push_back(fresh());
            for (const Cube& cube : myInvariant) addClause(cube, 0);
            myAdded = 0;
            for (size_t i = 1; i < myLemmas.size(); ++i)
                for (const Cube& cube : myLemmas[i]) addClause(cube, i);
        }

        // level 0: for good
        void
        addClause(const Cube& cube, size_t level)
        {
            if (level) mySolver->add(-myAct[level]);
            for (PLit p : cube) mySolver->add(-X(p));
            mySolver->add(0);
        }

        void
        assumeFrame(size_t i)
        {
            if (i == 0) assumeInitial();
            else for (size_t j = i; j < myAct.size(); ++j) mySolver->assume(myAct[j]);
        }

        void
        assumeInitial()
        {
            if (myStart.empty()) mySolver->assume(myActInit);
            for (PLit p : myStart) mySolver->assume(X(p));
        }

        void
        readState(Cube& state, bool next)
        {
            state.clear();
            for (int p : myStateProps)
                state.push_back(mySolver->val(next ? myY[p] : myX[p]) > 0 ? p : -p);
        }

        bool
        isInitiallyFalse(const Cube& cube) const
        {
            for (PLit p : cube) if (myInitialUnit[index(-p)]) return true;
            return false;
        }

        // 10 if an initial state is in the cube, 20 if none, 0 if stopped
        int
        meetsInit(const Cube& cube)
        {
            if (isInitiallyFalse(cube)) return 20;
            if (!myStart.empty()) return 10;    // all its literals hold there
            mySolver->assume(myActInit);
            for (PLit p : cube) mySolver->assume(X(p));
            return solve();
        }

        // Is there a step into the cube from a state of frame i-1 outside
        // it? 20: no, 10: yes, 0: stopped
        int
        relative(const Cube& cube, size_t i)
        {
            for (PLit p : cube) mySolver->constrain(-X(p));
            mySolver->constrain(0);
            assumeFrame(i - 1);
            for (PLit p : cube) mySolver->assume(Y(p));
            return solve();
        }

        void
        readModel()
        {
            for (int p : myStateProps)
            {
                myNow[p] = mySolver->val(myX[p]) > 0;
                myNext[p] = mySolver->val(myY[p]) > 0;
            }
            for (int p : myInputs)
            {
                myNow[p] = mySolver->val(myX[p]) > 0;
                if (myY[p]) myNext[p] = mySolver->val(myY[p]) > 0;
            }
            evaluate(myNow, myOrder);
            evaluate(myNext, myOrderNext);
        }

        void
        evaluate(std::vector<char>& state, const std::vector<int>& order) const
        {
            for (int g : order)
            {
                const Definition& d = myDefinitions[g];
                bool all = true;
                for (PLit p : d.inputs) if (!holds(state, p)) { all = false; break; }
                state[g] = all == (d.output > 0);
            }
        }

        static bool
        holds(const std::vector<char>& state, PLit p) { return (state[var(p)] != 0) == (p > 0); }

        // Chooses, for a state, true literals of the given clauses and what
        // makes them true, down to state propositions and inputs: every
        // state with the same inputs that agrees with this one on the
        // state propositions found satisfies the clauses. Those are added
        // to result. Prefers what needs few of them
        void
        justify(const std::vector<char>& state, const std::vector<int>& order,
                const std::vector<size_t>& clauses,
                std::vector<int>& result)
        {
            static const int maxCost = 1000000;
            for (int p : myStateProps) myCost[p] = 1;
            for (int g : order)
            {
                const Definition& d = myDefinitions[g];
                int cost;
                if (holds(state, d.output))
                {
                    cost = 0;
                    for (PLit p : d.inputs) cost = std::min(maxCost, cost + myCost[var(p)]);
                }
                else
                {
                    cost = maxCost;
                    for (PLit p : d.inputs)
                        if (!holds(state, p)) cost = std::min(cost, myCost[var(p)]);
                }
                myCost[g] = cost;
            }
            const unsigned stamp = ++myStamp;
            std::vector<int> open;
            auto take = [&](PLit p) {
                if (myMark[var(p)] == stamp) return;
                myMark[var(p)] = stamp;
                if (myIsState[var(p)]) result.push_back(std::abs(p));
                else if (myDefinitions[var(p)].output != 0) open.push_back(std::abs(p));
            };
            auto takeOne = [&](const std::vector<PLit>& literals, bool value) {
                PLit best = 0;
                for (PLit p : literals)
                {
                    if (holds(state, p) != value) continue;
                    if (myMark[var(p)] == stamp) return;
                    if (best == 0 || myCost[var(p)] < myCost[var(best)]) best = p;
                }
                if (best != 0) take(best);
            };
            for (size_t i : clauses)
            {
                takeOne(myClauses[i].now, true);
                while (!open.empty())
                {
                    const Definition& d = myDefinitions[open.back()];
                    open.pop_back();
                    if (holds(state, d.output)) for (PLit p : d.inputs) take(p);
                    else takeOne(d.inputs, false);
                }
            }
        }

        // The model has a step from x to y in the cube. Gives a cube C with
        // x in it such that for every state z of C, z with the inputs of x
        // steps into the cube; as the inputs of the second state of a step
        // are not restricted, what steps to z steps to that state too.
        // Let N be the propositions of the cube, the state propositions
        // that are not free, and those that (with the inputs of y) make
        // the constraints true at y. A second state is made of the
        // values of y on N, suitable values of the others, which are free,
        // and the inputs of y. It satisfies all universal clauses, and all
        // step clauses but those over N alone that y makes false. C makes
        // the first parts of these true, and the constraints at x
        Cube
        lift(const Cube& cube)
        {
            std::vector<int> second;
            if (!myConstraints.empty()) justify(myNext, myOrderNext, myConstraints, second);
            for (PLit p : cube) second.push_back(std::abs(p));
            second.insert(second.end(), myFixed.begin(), myFixed.end());
            const unsigned stamp = ++myStamp;
            for (int p : second) myMark[p] = stamp;
            std::vector<size_t> demands;
            for (int p : second)
            {
                for (size_t i : myEntering[p])
                {
                    if (myClauseMark[i] == stamp) continue;
                    myClauseMark[i] = stamp;
                    bool demand = true;
                    for (PLit l : myClauses[i].next)
                        if (myMark[var(l)] != stamp || holds(myNext, l)) demand = false;
                    if (demand) demands.push_back(i);
                }
            }
            demands.insert(demands.end(), myConstraints.begin(), myConstraints.end());
            std::vector<int> first;
            justify(myNow, myOrder, demands, first);
            Cube result;
            for (int p : first) result.push_back(myNow[p] ? p : -p);
            std::sort(result.begin(), result.end());
            return result;
        }

        // The literals of the cube that the last answer (20) of relative
        // needed, and enough to be disjoint from the initial states
        bool
        shrink(const Cube& cube, Cube& result)
        {
            Cube core;
            for (PLit p : cube) if (mySolver->failed(Y(p))) core.push_back(p);
            result = cube;
            if (core.size() == cube.size()) return true;
            if (!isInitiallyFalse(core))
            {
                PLit initial = 0;
                for (PLit p : cube)
                    if (myInitialUnit[index(-p)]
                            && (initial == 0 || myActivity[index(p)] > myActivity[index(initial)]))
                        initial = p;
                if (initial != 0)
                {
                    core.push_back(initial);
                    std::sort(core.begin(), core.end());
                }
                else
                {
                    const int r = meetsInit(core);
                    if (r == 0) return false;
                    if (r == 10) return true;
                }
            }
            result = core;
            return true;
        }

        // Makes the cube smaller, so that it stays disjoint from the initial
        // states and inductive relative to frame i-1 (Bradley's down, with
        // counterexamples to generalization: Hassan, Bradley and Somenzi,
        // FMCAD 2013). false if stopped
        bool
        generalize(Cube& cube, size_t i, int depth)
        {
            Cube order = cube;
            std::stable_sort(order.begin(), order.end(), [this](PLit a, PLit b) {
                    return myActivity[index(a)] < myActivity[index(b)]; });
            std::set<PLit> needed;
            for (PLit p : order)
            {
                if (cube.size() <= 1) break;
                if (std::find(cube.begin(), cube.end(), p) == cube.end()) continue;
                Cube smaller;
                for (PLit l : cube) if (l != p) smaller.push_back(l);
                const int r = down(smaller, i, depth, needed);
                if (r == 0) return false;
                if (r == 20) cube = smaller;
                else needed.insert(p);
            }
            return true;
        }

        int
        down(Cube& cube, size_t i, int depth, const std::set<PLit>& needed)
        {
            static const int maxCounterexamples = 3;
            int counterexamples = 0;
            while (true)
            {
                int r = meetsInit(cube);
                if (r != 20) return r;
                r = relative(cube, i);
                if (r == 0) return 0;
                if (r == 20)
                {
                    Cube smaller;
                    if (!shrink(cube, smaller)) return 0;
                    cube = smaller;
                    return 20;
                }
                if (depth > 0) return 10;
                readModel();
                Cube joined;
                for (PLit p : cube) if (holds(myNow, p)) joined.push_back(p);
                if (counterexamples < maxCounterexamples && i > 1)
                {
                    Cube state = lift(cube);
                    r = meetsInit(state);
                    if (r == 0) return 0;
                    if (r == 20) r = relative(state, i - 1) ;
                    else r = 10;
                    if (r == 0) return 0;
                    if (r == 20)
                    {
                        ++counterexamples;
                        Cube lemma;
                        if (!shrink(state, lemma)) return 0;
                        size_t j = i - 1;
                        if (!generalize(lemma, j, depth + 1)) return 0;
                        if (!raise(lemma, j)) return 0;
                        addLemma(lemma, j);
                        continue;
                    }
                }
                counterexamples = 0;
                if (joined.size() == cube.size() || joined.empty()) return 10;
                for (PLit p : needed)
                    if (std::find(cube.begin(), cube.end(), p) != cube.end()
                            && std::find(joined.begin(), joined.end(), p) == joined.end())
                        return 10;
                cube = joined;
            }
        }

        // the highest level (from i up) that the cube can be blocked at
        bool
        raise(const Cube& cube, size_t& i)
        {
            while (i + 1 < myLemmas.size())
            {
                const int r = relative(cube, i + 1);
                if (r == 0) return false;
                if (r == 10) break;
                ++i;
            }
            return true;
        }

        static bool
        subsumes(const Cube& a, const Cube& b)
        {
            return a.size() <= b.size() && std::includes(b.begin(), b.end(), a.begin(), a.end());
        }

        void
        addLemma(const Cube& cube, size_t level)
        {
            for (size_t j = 1; j <= level; ++j)
            {
                std::vector<Cube>& lemmas = myLemmas[j];
                lemmas.erase(std::remove_if(lemmas.begin(), lemmas.end(),
                            [&cube](const Cube& other) { return subsumes(cube, other); }),
                        lemmas.end());
            }
            myLemmas[level].push_back(cube);
            for (PLit p : cube) myActivity[index(p)] += 1;
            addClause(cube, level);
            ++myAdded;
        }

        // the level up to which a lemma blocks the cube already (0: none)
        size_t
        blockedUpTo(const Cube& cube, size_t from) const
        {
            for (size_t j = myLemmas.size(); j-- > from; )
                for (const Cube& lemma : myLemmas[j])
                    if (subsumes(lemma, cube)) return j;
            return 0;
        }

        // blocks the target at the last level. 0: done, 1: reachable, -1:
        // stopped
        int
        block(const Cube& target)
        {
            const size_t last = myLemmas.size() - 1;
            std::priority_queue<Obligation> open;
            unsigned long number = 0;
            std::vector<std::pair<Cube, long>> tree(1, std::make_pair(target, -1));
            open.push(Obligation{last, 0, number++, 0, target});
            while (!open.empty())
            {
                Obligation o = open.top();
                open.pop();
                const size_t blocked = blockedUpTo(o.cube, o.level);
                if (blocked)
                {
                    if (blocked < last)
                    {
                        o.level = blocked + 1;
                        open.push(o);
                    }
                    continue;
                }
                int r = relative(o.cube, o.level);
                if (r == 0) return -1;
                if (r == 10)
                {
                    readModel();
                    const Cube state = lift(o.cube);
                    r = meetsInit(state);
                    if (r == 0) return -1;
                    tree.push_back(std::make_pair(state, o.node));
                    if (r == 10)
                    {
                        myPath.clear();
                        for (long i = static_cast<long>(tree.size()) - 1; i >= 0; i = tree[static_cast<size_t>(i)].second)
                            myPath.push_back(tree[static_cast<size_t>(i)].first);
                        return 1;
                    }
                    const Obligation next{o.level - 1, o.depth + 1, number++,
                        static_cast<long>(tree.size()) - 1, state};
                    open.push(o);
                    open.push(next);
                    continue;
                }
                Cube lemma;
                if (!shrink(o.cube, lemma) || !generalize(lemma, o.level, 0)) return -1;
                size_t level = o.level;
                if (!raise(lemma, level)) return -1;
                addLemma(lemma, level);
                if (level < last)
                {
                    o.level = level + 1;
                    open.push(o);
                }
                maintain();
            }
            return 0;
        }

        // one more level; moves lemmas up. 1: a level is empty, and the
        // lemmas above it are inductive; 0: none is; -1: stopped
        int
        propagate()
        {
            for (double& a : myActivity) a *= 0.5;
            myLemmas.push_back(std::vector<Cube>());
            myAct.push_back(fresh());
            const size_t last = myLemmas.size() - 1;
            for (size_t i = 1; i < last; ++i)
            {
                const std::vector<Cube> lemmas = myLemmas[i];
                for (const Cube& cube : lemmas)
                {
                    // it may have been removed for a stronger one
                    if (std::find(myLemmas[i].begin(), myLemmas[i].end(), cube) == myLemmas[i].end())
                        continue;
                    const int r = relative(cube, i + 1);
                    if (r == 0) return -1;
                    if (r == 10) continue;
                    Cube smaller;
                    if (!shrink(cube, smaller)) return -1;
                    addLemma(smaller, i + 1);
                }
                if (myLemmas[i].empty())
                {
                    for (size_t j = i + 1; j <= last; ++j)
                        myFixpoint.insert(myFixpoint.end(), myLemmas[j].begin(), myLemmas[j].end());
                    return 1;
                }
            }
            maintain();
            return 0;
        }

        // drops the clauses of removed lemmas now and then
        void
        maintain()
        {
            size_t live = 0;
            for (const std::vector<Cube>& lemmas : myLemmas) live += lemmas.size();
            if (myAdded > 2 * live + 3000) rebuild();
        }
    };
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __REACHABILITY_H__
