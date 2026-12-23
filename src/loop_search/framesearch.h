/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Goal-directed loop search with frames and a SAT       * */
/* *  solver (doc/pdr/TRP_PDR_hybrid_proofs.tex, Section 6) * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __FRAMESEARCH_H__
#define __FRAMESEARCH_H__

#ifdef TRP_HAVE_CADICAL

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cadical.hpp>
#include "interrupthandler.h"
#include "stl_tim/attribute.h"

namespace TemporalProver
{
    // Counters printed with the statistics in --loop-search=frames mode
    struct FrameSearchStatistics
    {
        unsigned long goalCalls = 0;      // calls of Goal
        unsigned long quietCalls = 0;     // calls that found no certificate
        unsigned long sources = 0;        // relevant states taken as sources
        unsigned long certificates = 0;   // certificates returned
        unsigned long reaching = 0;       // sources shown to reach the goal
        unsigned long goodCubes = 0;      // lifted cubes of reaching states
        unsigned long budgetRunOut = 0;   // calls stopped by the budget
        unsigned long learnedCubes = 0;   // cubes learned from cores
        unsigned long pushedCubes = 0;    // cubes pushed one level up
        unsigned long infinityCubes = 0;  // cubes moved to the top frame
        unsigned long solverCalls = 0;
        unsigned long sourceQueries = 0;
        unsigned long blockQueries = 0;
        unsigned long pushQueries = 0;
        unsigned long generalizeQueries = 0;
        unsigned long depthRunOut = 0;    // calls stopped by the cap on k
        // final k of each call of Loop: 1, 2, 3, 4-7, 8-15, 16 and more;
        // [0] for calls that found a certificate, [1] for reaching ones
        unsigned long finalK[2][6] = {{0}};
        unsigned long droppedLiterals = 0;
        unsigned long maxLevel = 0;       // highest k reached by Loop
        unsigned long clausesAdded = 0;   // database clauses given to the solver
        double solverSeconds = 0;
    };

    // The search of Section 6 of the note, for every goal (eventuality
    // literal) l at once. One incremental CaDiCaL instance holds the
    // two-slice relation T_A(x,y) of the database: every universal clause
    // over x and over y, and now(c)(x) or next(c)(y) for every step clause c.
    // The database only grows in the sense of Lemma frameops(3) (a deleted
    // clause is implied by the clauses that replace it), so clauses are only
    // ever added to the solver, and frames are kept between calls and rounds.
    //
    // A frame cube a at level j for the goal l is the solver clause
    //   l(y) or not a(y) or not act(l,j),
    // so assuming act(l,j) for every j >= i gives (l or Al_i)(y). The top
    // frame ("infinity") holds cubes known to be certificates: they stay
    // certificates while the database grows.
    template<typename ClauseSet>
    class FrameSearch
    {
    public:
        typedef typename ClauseSet::Literal Literal;
        typedef typename ClauseSet::Proposition Proposition;
        typedef std::vector<Literal> LiteralList;

        // maxK caps k in Loop (0: no cap); a call of goal that would go
        // beyond it stops as if its budget had run out
        explicit FrameSearch(size_t maxK = 0)
        : mySolver(new CaDiCaL::Solver()), myMaxK(maxK)
        {
            mySolver->connect_terminator(&myTerminator);
        }

        ~FrameSearch()
        {
            mySolver->disconnect_terminator();
        }

        // gives the solver every clause of the clause set it has not seen
        void
        sync(const ClauseSet& clauseSet);

        // Goal(A, l) of the note, for the eventuality literal l and its
        // augmentation literal w. Returns the certificates found, each as
        // the clause not a (so the single conclusion is not w or l or not a).
        // An empty result with complete set means the call was quiet:
        // every relevant state reaches l. After budget relevant states
        // (0: no limit), or when Loop would go beyond the cap on k, the
        // call stops with complete unset; the certificates found so far
        // are still certificates.
        std::vector<LiteralList>
        goal(const Literal& l, const Literal& w, unsigned long budget,
                bool& complete);

        // Every certificate known for l, as clauses. Only all of them
        // together are a loop: the one returned by goal may need others
        std::vector<LiteralList>
        allCertificates(const Literal& l)
        {
            std::vector<LiteralList> result;
            for (const Cube& c : myFrames[toPLit(l)].infinity)
            {
                result.push_back(LiteralList());
                for (PLit p : c) result.back().push_back(toLiteral(-p));
            }
            return result;
        }

        const FrameSearchStatistics&
        getStatistics() const { return myStats; }

        void
        outputStatistics(std::ostream& os) const;

    private:
        // A literal over the propositions known to the search: +(k+1) or
        // -(k+1) for proposition number k
        typedef int PLit;
        // A cube: sorted literals
        typedef std::vector<PLit> Cube;
        // A state: +1 or -1 for every proposition
        typedef std::vector<signed char> State;

        struct Step
        {
            std::vector<PLit> now;
            std::vector<PLit> next;
        };

        struct Frames
        {
            PLit goal = 0;
            PLit w = 0;
            // levels[i] for i >= 1; levels[0] is not used
            std::vector<std::vector<Cube>> levels;
            std::vector<int> act;
            std::vector<Cube> infinity;
            int actInfinity = 0;
            // when Al_i last shrank, for each level i, and when a cube was
            // last added to the top frame (values of myClock)
            std::vector<unsigned long> changed;
            unsigned long infinityChanged = 0;
            // the push test of a cube at level i failed at this time; it
            // can only pass after Al_i shrinks or the database grows
            std::vector<std::map<Cube, unsigned long>> lastFailed;
        };

        struct Terminator : public CaDiCaL::Terminator
        {
            bool terminate() override
            {
                return SignalHandling::pendingSignal() != 0;
            }
        };

        enum class BlockResult { reaches, blocked };

        std::unique_ptr<CaDiCaL::Solver> mySolver;
        size_t myMaxK;
        Terminator myTerminator;
        FrameSearchStatistics myStats;

        std::unordered_map<long, int> myPropositionIndex;
        std::vector<Proposition> myPropositions;
        std::vector<int> myX;  // solver variable of each proposition at x
        std::vector<int> myY;  // and at y
        std::unordered_set<long> myAddedClauses;
        std::vector<Step> mySteps;
        std::map<PLit, Frames> myFrames;

        unsigned long myClock = 0;
        unsigned long myDatabaseChanged = 0;

        // per call of Goal: lifted cubes of states that reach the goal
        std::vector<Cube> myGood;
        int myCallAct = 0;


        int
        newVariable() { return mySolver->declare_one_more_variable(); }

        PLit
        toPLit(const Literal& literal);

        Literal
        toLiteral(PLit p) const
        {
            return Literal(myPropositions[std::abs(p) - 1], p > 0);
        }

        int xLit(PLit p) const { return p > 0 ? myX[p - 1] : -myX[-p - 1]; }
        int yLit(PLit p) const { return p > 0 ? myY[p - 1] : -myY[-p - 1]; }

        static bool
        holds(PLit p, const State& s)
        {
            return (p > 0) == (s[std::abs(p) - 1] > 0);
        }

        static bool
        holds(const Cube& cube, const State& s)
        {
            for (PLit p : cube)
            {
                if (!holds(p, s))
                    return false;
            }
            return true;
        }

        // a subset of b, both sorted
        static bool
        subset(const Cube& a, const Cube& b)
        {
            return std::includes(b.begin(), b.end(), a.begin(), a.end());
        }

        int
        solve(const std::vector<int>& assumptions);

        State
        stateAt(const std::vector<int>& variables);

        Cube
        stateCube(const State& s) const
        {
            Cube cube;
            for (size_t k = 0; k < s.size(); ++k)
            {
                cube.push_back(s[k] > 0 ? PLit(k + 1) : -PLit(k + 1));
            }
            return cube;
        }

        // the literals of the cube that the last unsatisfiable call used
        Cube
        failedPart(const Cube& cube);

        void
        ensureLevel(Frames& frames, size_t level);

        // (l or Al_i)(y): act(l,j) for j >= i and the top frame; for i = 0,
        // where Al_0 is empty, just l(y)
        std::vector<int>
        frameAssumptions(const Frames& frames, size_t i) const;

        // x not in Al_i: some cube at a level >= i contains x
        bool
        excluded(const Frames& frames, const State& x, size_t i) const;

        // adds the cube at the level. Al_m shrinks for m <= level, except
        // when the cube was just pushed unchanged from level - 1: then only
        // Al_level shrinks (pass level as from)
        void
        addCube(Frames& frames, const Cube& cube, size_t level, size_t from = 1);

        void
        addInfinityCube(Frames& frames, const Cube& cube);

        bool
        isGood(const State& s) const;

        // a cube g with x in g such that every state of g in W has the
        // edge to t (t is in W)
        Cube
        lift(const State& x, const State& t) const;

        void
        addGood(const Cube& cube);



        BlockResult
        block(Frames& frames, const State& x, size_t level);

        // exact pushing at the levels 1..k
        void
        push(Frames& frames, size_t k);

        // Relative induction: true if every state of the cube in W has all
        // its successors outside l and in Ex_j or the cube itself, that is
        // if the cube may be added at level j + 1 (once added there, its
        // states are excluded at level j, so the invariant holds). Then
        // core is the part of the cube the solver used, which has the same
        // property.
        bool
        inductive(Frames& frames, const Cube& cube, size_t j, Cube& core);

        // drops literals from a cube that may be added at level i while it
        // still may be
        Cube
        generalize(Frames& frames, const Cube& cube, size_t i);

        // Loop(x): a certificate containing x, or x reaches the goal, or
        // (after the cap on k) unknown
        enum class LoopResult { certificate, reaches, unknown };
        LoopResult
        loop(Frames& frames, const State& x, Cube& certificate);
        LoopResult
        loopK(Frames& frames, const State& x, Cube& certificate, size_t& lastK);
    };

    // IMPLEMENTATION

    template<typename ClauseSet>
    typename FrameSearch<ClauseSet>::PLit
    FrameSearch<ClauseSet>::toPLit(const Literal& literal)
    {
        const long id = static_cast<long>(literal.getProposition().getId());
        typename std::unordered_map<long, int>::const_iterator i =
            myPropositionIndex.find(id);
        int k;
        if (i == myPropositionIndex.end())
        {
            k = static_cast<int>(myPropositions.size());
            myPropositionIndex[id] = k;
            myPropositions.push_back(literal.getProposition());
            myX.push_back(newVariable());
            myY.push_back(newVariable());
        }
        else
        {
            k = i->second;
        }
        return literal.isPositive() ? (k + 1) : -(k + 1);
    }

    template<typename ClauseSet>
    void
    FrameSearch<ClauseSet>::sync(const ClauseSet& clauseSet)
    {
        for (typename ClauseSet::const_internal_rep_iterator i = clauseSet.begin();
                i != clauseSet.end(); ++i)
        {
            const typename ClauseSet::internal_clause_rep& clause = *i;
            if (clause->size() == 0)
                continue;
            if (!myAddedClauses.insert(static_cast<long>(clause->getId())).second)
                continue;
            bool universal = false;
            bool step = false;
            Step parts;
            for (typename ClauseSet::clause_const_iterator j = clause->begin();
                    j != clause->end(); ++j)
            {
                // Attribute::operator== depends on the inference mode, so
                // compare the types
                const PropositionalProver::Attribute::AttributeType a =
                    j->getAttribute().getType();
                if (a == PropositionalProver::Attribute::universal)
                {
                    universal = true;
                    parts.now.push_back(toPLit(*j));
                }
                else if (a == PropositionalProver::Attribute::step_now)
                {
                    step = true;
                    parts.now.push_back(toPLit(*j));
                }
                else if (a == PropositionalProver::Attribute::step_next)
                {
                    step = true;
                    parts.next.push_back(toPLit(*j));
                }
                else
                {
                    // initial clauses play no part in loop search
                    universal = step = false;
                    break;
                }
            }
            // a step clause whose next part is empty is universal (in
            // normal mode TRP++ identifies step_now and universal)
            if (step && parts.next.empty())
            {
                universal = true;
                step = false;
            }
            if (universal)
            {
                for (PLit p : parts.now)
                    mySolver->add(xLit(p));
                mySolver->add(0);
                for (PLit p : parts.now)
                    mySolver->add(yLit(p));
                mySolver->add(0);
                ++myStats.clausesAdded;
            }
            else if (step)
            {
                for (PLit p : parts.now)
                    mySolver->add(xLit(p));
                for (PLit p : parts.next)
                    mySolver->add(yLit(p));
                mySolver->add(0);
                mySteps.push_back(parts);
                ++myStats.clausesAdded;
            }
            if (universal || step)
            {
                myDatabaseChanged = ++myClock;
            }
        }
    }

    template<typename ClauseSet>
    int
    FrameSearch<ClauseSet>::solve(const std::vector<int>& assumptions)
    {
        while (true)
        {
            for (int a : assumptions)
                mySolver->assume(a);
            ++myStats.solverCalls;
            const std::chrono::steady_clock::time_point start =
                std::chrono::steady_clock::now();
            const int result = mySolver->solve();
            myStats.solverSeconds += std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - start).count();
            if (result == 10 || result == 20)
                return result;
            // interrupted (time limit or a signal): report it, then retry
            SignalHandling::processPending();
        }
    }

    template<typename ClauseSet>
    typename FrameSearch<ClauseSet>::State
    FrameSearch<ClauseSet>::stateAt(const std::vector<int>& variables)
    {
        State s(variables.size());
        for (size_t k = 0; k < variables.size(); ++k)
        {
            s[k] = mySolver->val(variables[k]) > 0 ? 1 : -1;
        }
        return s;
    }

    template<typename ClauseSet>
    typename FrameSearch<ClauseSet>::Cube
    FrameSearch<ClauseSet>::failedPart(const Cube& cube)
    {
        Cube part;
        for (PLit p : cube)
        {
            if (mySolver->failed(xLit(p)))
                part.push_back(p);
        }
        return part;
    }

    template<typename ClauseSet>
    void
    FrameSearch<ClauseSet>::ensureLevel(Frames& frames, size_t level)
    {
        while (frames.levels.size() <= level)
        {
            frames.levels.emplace_back();
            frames.act.push_back(newVariable());
            frames.changed.push_back(0);
            frames.lastFailed.emplace_back();
        }
    }

    template<typename ClauseSet>
    std::vector<int>
    FrameSearch<ClauseSet>::frameAssumptions(const Frames& frames, size_t i) const
    {
        std::vector<int> assumptions;
        if (i == 0)
        {
            assumptions.push_back(yLit(frames.goal));
            return assumptions;
        }
        for (size_t j = std::max<size_t>(i, 1); j < frames.levels.size(); ++j)
            assumptions.push_back(frames.act[j]);
        assumptions.push_back(frames.actInfinity);
        return assumptions;
    }

    template<typename ClauseSet>
    bool
    FrameSearch<ClauseSet>::excluded(const Frames& frames, const State& x, size_t i) const
    {
        for (const Cube& c : frames.infinity)
        {
            if (holds(c, x))
                return true;
        }
        for (size_t j = std::max<size_t>(i, 1); j < frames.levels.size(); ++j)
        {
            for (const Cube& c : frames.levels[j])
            {
                if (holds(c, x))
                    return true;
            }
        }
        return false;
    }

    template<typename ClauseSet>
    void
    FrameSearch<ClauseSet>::addCube(Frames& frames, const Cube& cube, size_t level,
            size_t from)
    {
        ensureLevel(frames, level);
        // a cube at least as general at a level >= level makes it redundant
        for (const Cube& c : frames.infinity)
        {
            if (subset(c, cube))
                return;
        }
        for (size_t j = level; j < frames.levels.size(); ++j)
        {
            for (const Cube& c : frames.levels[j])
            {
                if (subset(c, cube))
                    return;
            }
        }
        // cubes at levels <= level that it makes redundant
        for (size_t j = 1; j <= level; ++j)
        {
            std::vector<Cube>& cubes = frames.levels[j];
            cubes.erase(std::remove_if(cubes.begin(), cubes.end(),
                        [&cube](const Cube& c) { return subset(cube, c); }),
                    cubes.end());
        }
        frames.levels[level].push_back(cube);
        ++myClock;
        for (size_t m = std::max<size_t>(from, 1); m <= level; ++m)
            frames.changed[m] = myClock;
        mySolver->add(yLit(frames.goal));
        for (PLit p : cube)
            mySolver->add(-yLit(p));
        mySolver->add(-frames.act[level]);
        mySolver->add(0);
    }

    template<typename ClauseSet>
    void
    FrameSearch<ClauseSet>::addInfinityCube(Frames& frames, const Cube& cube)
    {
        for (const Cube& c : frames.infinity)
        {
            if (subset(c, cube))
                return;
        }
        frames.infinity.erase(std::remove_if(frames.infinity.begin(),
                    frames.infinity.end(),
                    [&cube](const Cube& c) { return subset(cube, c); }),
                frames.infinity.end());
        frames.infinity.push_back(cube);
        frames.infinityChanged = ++myClock;
        mySolver->add(yLit(frames.goal));
        for (PLit p : cube)
            mySolver->add(-yLit(p));
        mySolver->add(-frames.actInfinity);
        mySolver->add(0);
        ++myStats.infinityCubes;
    }

    template<typename ClauseSet>
    bool
    FrameSearch<ClauseSet>::isGood(const State& s) const
    {
        for (const Cube& g : myGood)
        {
            if (holds(g, s))
                return true;
        }
        return false;
    }

    template<typename ClauseSet>
    typename FrameSearch<ClauseSet>::Cube
    FrameSearch<ClauseSet>::lift(const State& x, const State& t) const
    {
        // T(u,t) for u in W holds iff now(c) is true at u for every step c
        // whose next part is false at t. Pick one true literal of x from
        // each such now(c).
        std::vector<char> chosen(x.size() * 2 + 2, 0);
        Cube cube;
        for (const Step& c : mySteps)
        {
            bool nextTrue = false;
            for (PLit p : c.next)
            {
                if (holds(p, t))
                {
                    nextTrue = true;
                    break;
                }
            }
            if (nextTrue)
                continue;
            bool covered = false;
            PLit pick = 0;
            for (PLit p : c.now)
            {
                const size_t index = std::abs(p) * 2 + (p > 0 ? 1 : 0);
                if (chosen[index])
                {
                    covered = true;
                    break;
                }
                if (pick == 0 && holds(p, x))
                    pick = p;
            }
            if (covered)
                continue;
            if (pick == 0)
            {
                // cannot happen when T(x,t): keep the whole state
                return stateCube(x);
            }
            chosen[std::abs(pick) * 2 + (pick > 0 ? 1 : 0)] = 1;
            cube.push_back(pick);
        }
        std::sort(cube.begin(), cube.end());
        return cube;
    }

    template<typename ClauseSet>
    void
    FrameSearch<ClauseSet>::addGood(const Cube& cube)
    {
        myGood.push_back(cube);
        ++myStats.goodCubes;
        // no longer a source in this call
        for (PLit p : cube)
            mySolver->add(-xLit(p));
        mySolver->add(-myCallAct);
        mySolver->add(0);
    }

    template<typename ClauseSet>
    typename FrameSearch<ClauseSet>::BlockResult
    FrameSearch<ClauseSet>::block(Frames& frames, const State& x, size_t level)
    {
        // proof obligations: (state, level); each state is a successor of
        // the one below it on the stack
        std::vector<std::pair<State, size_t>> stack;
        stack.push_back(std::make_pair(x, level));
        while (!stack.empty())
        {
            const State s = stack.back().first;
            const size_t i = stack.back().second;
            if (excluded(frames, s, i))
            {
                stack.pop_back();
                continue;
            }
            // Post(s) meets l or Al_{i-1}?
            const Cube sCube = stateCube(s);
            std::vector<int> assumptions = frameAssumptions(frames, i - 1);
            for (PLit p : sCube)
                assumptions.push_back(xLit(p));
            ++myStats.blockQueries;
            if (solve(assumptions) == 20)
            {
                // a core: every state of it in W has all its successors
                // outside l and Al_{i-1} (Lemma frameops(1)); make it more
                // general, and add it at the highest level it holds at
                Cube cube = generalize(frames, failedPart(sCube), i);
                size_t at = i;
                Cube core;
                while (at + 1 < frames.levels.size()
                        && inductive(frames, cube, at, core))
                {
                    cube = core;
                    ++at;
                }
                addCube(frames, cube, at);
                ++myStats.learnedCubes;
                stack.pop_back();
                continue;
            }
            const State t = stateAt(myY);
            if (holds(frames.goal, t) || isGood(t))
            {
                // every state on the stack reaches l: lift the path
                State next = t;
                for (size_t j = stack.size(); j-- > 0; )
                {
                    addGood(lift(stack[j].first, next));
                    next = stack[j].first;
                }
                return BlockResult::reaches;
            }
            // t is in Al_{i-1}, so i >= 2
            stack.push_back(std::make_pair(t, i - 1));
            SignalHandling::processPending();
        }
        return BlockResult::blocked;
    }

    template<typename ClauseSet>
    void
    FrameSearch<ClauseSet>::push(Frames& frames, size_t k)
    {
        ensureLevel(frames, k + 1);
        for (size_t i = 1; i <= k; ++i)
        {
            // repeat until no cube of level i can move: a push shrinks Al_i
            bool changed = true;
            while (changed)
            {
                changed = false;
                const std::vector<Cube> cubes = frames.levels[i];
                for (const Cube& a : cubes)
                {
                    std::vector<Cube>& level = frames.levels[i];
                    typename std::vector<Cube>::iterator position =
                        std::find(level.begin(), level.end(), a);
                    if (position == level.end())
                        continue;
                    const unsigned long version = std::max(myDatabaseChanged,
                            std::max(frames.infinityChanged, frames.changed[i]));
                    typename std::map<Cube, unsigned long>::const_iterator failed =
                        frames.lastFailed[i].find(a);
                    if (failed != frames.lastFailed[i].end()
                            && failed->second >= version)
                        continue;
                    // T(x,y), a(x) and (l or (Al_i and not a))(y)
                    ++myStats.pushQueries;
                    Cube general;
                    if (inductive(frames, a, i, general))
                    {
                        level.erase(position);
                        frames.lastFailed[i].erase(a);
                        addCube(frames, general, i + 1,
                                general.size() == a.size() ? i + 1 : 1);
                        ++myStats.pushedCubes;
                        changed = true;
                    }
                    else
                    {
                        frames.lastFailed[i][a] = myClock;
                    }
                }
            }
        }
    }

    template<typename ClauseSet>
    bool
    FrameSearch<ClauseSet>::inductive(Frames& frames, const Cube& cube, size_t j,
            Cube& core)
    {
        std::vector<int> assumptions = frameAssumptions(frames, j);
        for (PLit p : cube)
            assumptions.push_back(xLit(p));
        int selector = 0;
        if (j >= 1)
        {
            // (l or not cube)(y), for this query only
            selector = newVariable();
            mySolver->add(yLit(frames.goal));
            for (PLit p : cube)
                mySolver->add(-yLit(p));
            mySolver->add(-selector);
            mySolver->add(0);
            assumptions.push_back(selector);
        }
        const bool unsat = (solve(assumptions) == 20);
        if (unsat)
            core = failedPart(cube);
        if (selector != 0)
        {
            mySolver->add(-selector);
            mySolver->add(0);
        }
        return unsat;
    }

    template<typename ClauseSet>
    typename FrameSearch<ClauseSet>::Cube
    FrameSearch<ClauseSet>::generalize(Frames& frames, const Cube& cube, size_t i)
    {
        Cube result = cube;
        const Cube literals = cube;
        for (PLit p : literals)
        {
            typename Cube::iterator position =
                std::find(result.begin(), result.end(), p);
            if (position == result.end())
                continue;
            Cube candidate = result;
            candidate.erase(candidate.begin() + (position - result.begin()));
            ++myStats.generalizeQueries;
            Cube core;
            if (inductive(frames, candidate, i - 1, core))
            {
                myStats.droppedLiterals += result.size() - core.size();
                result = core;
            }
        }
        return result;
    }

    template<typename ClauseSet>
    typename FrameSearch<ClauseSet>::LoopResult
    FrameSearch<ClauseSet>::loop(Frames& frames, const State& x, Cube& certificate)
    {
        size_t lastK = 0;
        const LoopResult result = loopK(frames, x, certificate, lastK);
        if (result != LoopResult::unknown)
        {
            const size_t bucket = lastK <= 3 ? lastK - 1 : (lastK < 8 ? 3 : (lastK < 16 ? 4 : 5));
            ++myStats.finalK[result == LoopResult::certificate ? 0 : 1][bucket];
        }
        return result;
    }

    template<typename ClauseSet>
    typename FrameSearch<ClauseSet>::LoopResult
    FrameSearch<ClauseSet>::loopK(Frames& frames, const State& x, Cube& certificate,
            size_t& lastK)
    {
        // Block's results hold at every level, and the argument for
        // termination only needs k to grow, so start at the highest level
        // that holds a cube instead of at 1
        size_t start = 1;
        for (size_t j = 1; j < frames.levels.size(); ++j)
        {
            if (!frames.levels[j].empty())
                start = j;
        }
        if (myMaxK != 0)
            start = std::min(start, myMaxK);
        for (size_t k = start; ; ++k)
        {
            if (myMaxK != 0 && k > myMaxK)
            {
                ++myStats.depthRunOut;
                return LoopResult::unknown;
            }
            lastK = k;
            myStats.maxLevel = std::max<unsigned long>(myStats.maxLevel, k);
            if (block(frames, x, k) == BlockResult::reaches)
            {
                return LoopResult::reaches;
            }
            push(frames, k);
            for (size_t i = 1; i <= k; ++i)
            {
                if (!frames.levels[i].empty())
                    continue;
                // Ex_i = Ex_{i+1}: every cube at a level > i is a
                // certificate (Lemma fixpoint); they go to the top frame
                std::vector<Cube> found;
                for (size_t j = i + 1; j < frames.levels.size(); ++j)
                {
                    for (const Cube& c : frames.levels[j])
                        found.push_back(c);
                    frames.levels[j].clear();
                    frames.lastFailed[j].clear();
                }
                for (const Cube& c : found)
                    addInfinityCube(frames, c);
                for (const Cube& c : frames.infinity)
                {
                    if (holds(c, x))
                    {
                        certificate = c;
                        return LoopResult::certificate;
                    }
                }
                // x was blocked at level k >= i + 1, so this is not reached
                std::cerr << "FrameSearch: no certificate contains the source" << std::endl;
                std::abort();
            }
        }
    }

    template<typename ClauseSet>
    std::vector<typename FrameSearch<ClauseSet>::LiteralList>
    FrameSearch<ClauseSet>::goal(const Literal& l, const Literal& w,
            unsigned long budget, bool& complete)
    {
        complete = true;
        unsigned long sources = 0;
        ++myStats.goalCalls;
        const PLit goalLit = toPLit(l);
        const PLit wLit = toPLit(w);
        Frames& frames = myFrames[goalLit];
        if (frames.goal == 0)
        {
            frames.goal = goalLit;
            frames.w = wLit;
            frames.actInfinity = newVariable();
            ensureLevel(frames, 1);
        }
        myGood.clear();
        myCallAct = newVariable();
        // prefer successors that satisfy the goal
        mySolver->phase(yLit(goalLit));

        std::vector<Cube> certificates;
        while (true)
        {
            // a relevant state (w and not l) not yet handled in this call
            std::vector<int> assumptions;
            assumptions.push_back(myCallAct);
            assumptions.push_back(xLit(wLit));
            assumptions.push_back(-xLit(goalLit));
            ++myStats.sourceQueries;
            if (solve(assumptions) == 20)
                break;
            if (budget != 0 && sources == budget)
            {
                complete = false;
                ++myStats.budgetRunOut;
                break;
            }
            ++sources;
            const State x = stateAt(myX);
            ++myStats.sources;
            Cube certificate;
            bool found = false;
            for (const Cube& c : frames.infinity)
            {
                if (holds(c, x))
                {
                    certificate = c;
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                const LoopResult result = loop(frames, x, certificate);
                if (result == LoopResult::unknown)
                {
                    // too deep: give the goal to breadth-first search
                    complete = false;
                    break;
                }
                found = (result == LoopResult::certificate);
            }
            if (found)
            {
                certificates.push_back(certificate);
                ++myStats.certificates;
                for (PLit p : certificate)
                    mySolver->add(-xLit(p));
                mySolver->add(-myCallAct);
                mySolver->add(0);
            }
            else
            {
                ++myStats.reaching;
            }
            SignalHandling::processPending();
        }
        mySolver->unphase(yLit(goalLit));
        // the clauses of this call are never used again
        mySolver->add(-myCallAct);
        mySolver->add(0);
        myGood.clear();
        if (certificates.empty() && complete)
            ++myStats.quietCalls;

        std::vector<LiteralList> result;
        for (const Cube& c : certificates)
        {
            LiteralList clause;
            for (PLit p : c)
                clause.push_back(toLiteral(-p));
            result.push_back(clause);
        }
        return result;
    }

    template<typename ClauseSet>
    void
    FrameSearch<ClauseSet>::outputStatistics(std::ostream& os) const
    {
        size_t cubes = 0;
        size_t levels = 0;
        size_t infinity = 0;
        for (typename std::map<PLit, Frames>::const_iterator i = myFrames.begin();
                i != myFrames.end(); ++i)
        {
            for (const std::vector<Cube>& level : i->second.levels)
                cubes += level.size();
            levels = std::max(levels, i->second.levels.size());
            infinity += i->second.infinity.size();
        }
        os << "Frame search: goal calls " << myStats.goalCalls
           << " (quiet " << myStats.quietCalls
           << ", budget ran out " << myStats.budgetRunOut
           << ", too deep " << myStats.depthRunOut << ")"
           << ", sources " << myStats.sources
           << ", certificates " << myStats.certificates
           << ", reaching " << myStats.reaching << "\n";
        os << "Frame search: cubes learned " << myStats.learnedCubes
           << ", pushed " << myStats.pushedCubes
           << ", to the top frame " << myStats.infinityCubes
           << ", lifted " << myStats.goodCubes


           << "; kept " << cubes << " in " << levels << " levels and "
           << infinity << " at the top; max k " << myStats.maxLevel << "\n";
        os << "Frame search: solver calls " << myStats.solverCalls
           << " (source " << myStats.sourceQueries
           << ", block " << myStats.blockQueries
           << ", push " << myStats.pushQueries
           << ", generalize " << myStats.generalizeQueries
           << ")"
           << ", solver time " << myStats.solverSeconds << "s"
           << ", database clauses " << myStats.clausesAdded << "\n";
        os << "Frame search: final k (1,2,3,4-7,8-15,16+) certificate";
        for (int b = 0; b < 6; ++b) os << " " << myStats.finalK[0][b];
        os << ", reaches";
        for (int b = 0; b < 6; ++b) os << " " << myStats.finalK[1][b];
        os << "\n";
    }
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __FRAMESEARCH_H__
