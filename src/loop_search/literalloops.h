/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Literal loops: loops made of single literals, found   * */
/* *  by a SAT solver (doc/hybrid_ideas/F_literal_loops.md) * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __LITERALLOOPS_H__
#define __LITERALLOOPS_H__

#ifdef TRP_HAVE_CADICAL

#include <algorithm>
#include <array>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>
#include "interrupthandler.h"
#include "steprelation.h"

namespace TemporalProver
{
    struct LiteralLoopStatistics
    {
        unsigned long searches = 0;
        unsigned long quiet = 0;        // no change since the last search
        unsigned long skipped = 0;      // the effort allowed was used up
        unsigned long stopped = 0;      // it ran out during the search
        unsigned long found = 0;        // loops, all with a new conclusion
        unsigned long conclusions = 0;
        unsigned long reused = 0;       // literals refuted without the solver
        unsigned long impossible = 0;   // literals found by impossible()
    };

    // A waiting state for the goal l is one with w_l and without l. Its
    // successors have l, or are waiting states again. A literal loop for l
    // is a set P of literals such that every successor of a waiting state
    // with a literal of P has a literal of P, and not l. The waiting states with
    // a literal of P are then a loop in not l, and the clauses not w_l or l
    // or not p for p in P are its conclusions. The union of two literal
    // loops is one, so there is a greatest one. search() finds it: it
    // starts from all literals; a step x, y of the clause set from a
    // waiting state x, where y has l or no literal of the set, refutes
    // every literal that is true at x; without such a step the set is a
    // loop. Every call of the solver but the last two refutes a literal (l
    // and not w_l are left out at once), so there are at most 2n calls for n
    // propositions, while breadth-first search may need exponentially many
    // clauses for the same loop. It is no replacement: most loops, but not
    // all, are of this form.
    template<typename ClauseSet>
    class LiteralLoops : private StepRelation<ClauseSet>
    {
        typedef StepRelation<ClauseSet> Relation;
    public:
        typedef typename Relation::Literal Literal;
        typedef typename Relation::LiteralList LiteralList;

        LiteralLoops() { myValid.fill(0); }

        // gives the solver every clause of the clause set it has not seen
        using Relation::sync;

        // The greatest literal loop for the goal l with the waiting literal
        // w. The result has the clause not p for every p in P that some
        // waiting state has (the conclusions for the others hold already);
        // it is empty if there is no such p, and has just the empty clause
        // if every waiting state is in the loop. getMembers() then has not p
        // for every p in P: they are a loop only together, and only in the
        // waiting states.
        // resolvents: how many the prover has generated so far. The searches
        // stop when their effort is out of proportion to it (see allowed).
        std::vector<LiteralList>
        search(const Literal& l, const Literal& w, unsigned long resolvents);

        const std::vector<LiteralList>&
        getMembers() const { return myMembers; }

        // The literals p that no state with a successor has, for which there
        // is no universal clause not p yet; empty also if the effort allowed
        // is used up. Every state of a model has a successor, so not p holds in all.
        // (Step resolution derives these clauses too, sooner or later.)
        LiteralList
        impossible(unsigned long resolvents);

        // what has been done so far no longer counts for allowed()
        void
        forgetEffort() { myEffortBefore = effort(); }

        const LiteralLoopStatistics&
        getStatistics() const { return myStats; }

        void
        outputStatistics(std::ostream& os) const;

    private:
        typedef typename Relation::PLit PLit;
        typedef typename Relation::State State;
        typedef typename Relation::Step Step;

        using Relation::mySolver;
        using Relation::myPropositions;
        using Relation::myUniversalClauses;
        using Relation::mySteps;
        using Relation::myX;
        using Relation::myY;
        using Relation::toPLit;
        using Relation::toLiteral;
        using Relation::xLit;
        using Relation::yLit;
        using Relation::holds;
        using Relation::solve;
        using Relation::stateAt;

        // The last steps x, y that the solver has given, for all goals: most
        // literals are refuted by a step that is known already. Step number
        // k is bit k of the values of the propositions at x and at y.
        static constexpr size_t poolWords = 8;
        typedef std::array<std::uint64_t, poolWords> PoolBits;
        std::vector<PoolBits> myPoolX;
        std::vector<PoolBits> myPoolY;
        PoolBits myValid;               // the steps that satisfy all clauses
        size_t myPoolNext = 0;
        size_t myPoolUniversals = 0;    // clauses the steps are checked with
        size_t myPoolSteps = 0;

        static std::uint64_t
        poolValues(const std::vector<PoolBits>& at, PLit p, size_t word)
        {
            const std::uint64_t values = at[std::abs(p) - 1][word];
            return p > 0 ? values : ~values;
        }

        // drops the steps that a new clause excludes
        void
        updatePool();

        void
        addToPool(const State& x, const State& y);

        // The set P during the search
        std::vector<PLit> mySet;
        std::vector<char> myInSet;      // by index()

        static size_t
        index(PLit p)
        {
            return 2 * static_cast<size_t>(std::abs(p)) - (p > 0 ? 2 : 1);
        }

        // The solver prefers to make the literals true that it is told: in
        // a step to or from a state with many literals of a set, one call
        // says something about all of them.
        struct Phases
        {
            CaDiCaL::Solver& solver;
            std::vector<int> literals;
            void add(int literal)
            {
                literals.push_back(literal);
                solver.phase(literal);
            }
            void clear()
            {
                for (int literal : literals)
                    solver.unphase(literal);
                literals.clear();
            }
            ~Phases() { clear(); }
        };

        // removes the literals that the steps of the pool refute
        void
        refuteByPool(PLit goal, PLit waiting);

        // Makes mySet the greatest literal loop, or empties it if no waiting
        // state has a literal of it; false if stopped
        bool
        greatestLoop(PLit goal, PLit waiting, unsigned long limit);

        // the clauses not p of the result of search()
        std::vector<LiteralList>
        conclusions(PLit goal, PLit waiting);

        // is there a step or state with one of these literals at x?
        int
        solveWithOneOf(const std::vector<PLit>& literals,
                const std::vector<int>& assumptions)
        {
            std::vector<int> atX;
            for (PLit p : literals)
                atX.push_back(xLit(p));
            return solve(assumptions, atX);
        }

        // The effort so far. It does not depend on the machine: the memory
        // accesses that CaDiCaL counts (ticks), and for every search and
        // call the literals and step clauses.
        unsigned long
        effort() const
        {
            const std::int64_t ticks = mySolver->get_statistic_value("ticks");
            return (ticks > 0 ? static_cast<unsigned long>(ticks) : 0)
                + (myStats.searches + this->mySolverCalls)
                    * (2 * myPropositions.size() + mySteps.size());
        }

        // The effort allowed: some hundredths of a second at first, then
        // at most about as much time again as the resolvents have taken
        unsigned long
        allowed(unsigned long resolvents) const
        {
            return myEffortBefore + 1000000ul + 20ul * resolvents;
        }
        unsigned long myEffortBefore = 0;

        std::vector<LiteralList> myMembers;
        // the number of clauses when a goal was searched with no result
        std::map<PLit, size_t> myQuiet;
        std::set<PLit> myImpossible;    // reported before
        LiteralLoopStatistics myStats;
    };

    // IMPLEMENTATION

    template<typename ClauseSet>
    void
    LiteralLoops<ClauseSet>::updatePool()
    {
        if (myPoolX.size() < myPropositions.size())
        {
            // the old steps have no values for the new propositions
            myPoolX.resize(myPropositions.size());
            myPoolY.resize(myPropositions.size());
            myValid.fill(0);
        }
        for (; myPoolUniversals < myUniversalClauses.size(); ++myPoolUniversals)
        {
            const std::vector<PLit>& clause = myUniversalClauses[myPoolUniversals];
            for (size_t i = 0; i < poolWords; ++i)
            {
                std::uint64_t atX = 0, atY = 0;
                for (PLit p : clause)
                {
                    atX |= poolValues(myPoolX, p, i);
                    atY |= poolValues(myPoolY, p, i);
                }
                myValid[i] &= atX & atY;
            }
        }
        for (; myPoolSteps < mySteps.size(); ++myPoolSteps)
        {
            const Step& clause = mySteps[myPoolSteps];
            for (size_t i = 0; i < poolWords; ++i)
            {
                std::uint64_t satisfied = 0;
                for (PLit p : clause.now)
                    satisfied |= poolValues(myPoolX, p, i);
                for (PLit p : clause.next)
                    satisfied |= poolValues(myPoolY, p, i);
                myValid[i] &= satisfied;
            }
        }
    }

    template<typename ClauseSet>
    void
    LiteralLoops<ClauseSet>::addToPool(const State& x, const State& y)
    {
        // a free place, or the places in turn
        size_t place = 64 * poolWords;
        for (size_t i = 0; i < poolWords && place == 64 * poolWords; ++i)
        {
            for (size_t bit = 0; bit < 64 && ~myValid[i]; ++bit)
            {
                if (!(myValid[i] >> bit & 1))
                {
                    place = 64 * i + bit;
                    break;
                }
            }
        }
        if (place == 64 * poolWords)
        {
            place = myPoolNext;
            myPoolNext = (myPoolNext + 1) % (64 * poolWords);
        }
        const size_t i = place / 64;
        const std::uint64_t bit = std::uint64_t(1) << (place % 64);
        const auto set = [i, bit](PoolBits& values, bool value) {
            if (value)
                values[i] |= bit;
            else
                values[i] &= ~bit;
        };
        for (size_t k = 0; k < x.size(); ++k)
        {
            set(myPoolX[k], x[k] > 0);
            set(myPoolY[k], y[k] > 0);
        }
        myValid[i] |= bit;
    }

    template<typename ClauseSet>
    void
    LiteralLoops<ClauseSet>::refuteByPool(PLit goal, PLit waiting)
    {
        while (!mySet.empty())
        {
            // the steps from a waiting state to a state with the goal or
            // without a literal of the set
            PoolBits leaving;
            for (size_t i = 0; i < poolWords; ++i)
            {
                const std::uint64_t steps = myValid[i]
                    & poolValues(myPoolX, waiting, i) & ~poolValues(myPoolX, goal, i);
                const std::uint64_t toGoal = poolValues(myPoolY, goal, i);
                std::uint64_t inSet = 0;
                for (PLit p : mySet)
                {
                    if (!(steps & ~toGoal & ~inSet))
                        break;
                    inSet |= poolValues(myPoolY, p, i);
                }
                leaving[i] = steps & (toGoal | ~inSet);
            }
            size_t kept = 0;
            for (PLit p : mySet)
            {
                bool refuted = false;
                for (size_t i = 0; i < poolWords && !refuted; ++i)
                    refuted = (poolValues(myPoolX, p, i) & leaving[i]) != 0;
                if (refuted)
                    myInSet[index(p)] = 0;
                else
                    mySet[kept++] = p;
            }
            if (kept == mySet.size())
                return;
            myStats.reused += mySet.size() - kept;
            mySet.resize(kept);
        }
    }

    template<typename ClauseSet>
    bool
    LiteralLoops<ClauseSet>::greatestLoop(PLit goal, PLit waiting, unsigned long limit)
    {
        // all literals, but for those that no waiting state has
        mySet.clear();
        myInSet.assign(2 * myPropositions.size(), 0);
        for (PLit k = 1; k <= static_cast<PLit>(myPropositions.size()); ++k)
        {
            for (PLit p : {k, -k})
            {
                if (p != goal && p != -waiting && mySolver->fixed(xLit(p)) >= 0)
                {
                    mySet.push_back(p);
                    myInSet[index(p)] = 1;
                }
            }
        }
        refuteByPool(goal, waiting);

        // steps between states with many literals of the set refute the
        // most, or show that there is a loop
        Phases phases{*mySolver, {}};
        std::vector<int> assumptions;
        // first without the steps to the goal, then without those to a
        // state without a literal of the set
        for (bool toGoal : {true, false})
        {
            while (!mySet.empty())
            {
                assumptions = {xLit(waiting), -xLit(goal)};
                if (toGoal)
                {
                    assumptions.push_back(yLit(goal));
                }
                else
                {
                    for (PLit p : mySet)
                        assumptions.push_back(-yLit(p));
                }
                phases.clear();
                for (PLit p : mySet)
                {
                    if (p < 0 && myInSet[index(-p)])
                        continue;       // both are in the set
                    phases.add(xLit(p));
                    phases.add(yLit(p));
                }
                if (solveWithOneOf(mySet, assumptions) == 20)
                {
                    // whatever the next state is like: then no waiting
                    // state has a literal of the set
                    bool always = true;
                    for (size_t k = 2; k < assumptions.size() && always; ++k)
                        always = !mySolver->failed(assumptions[k]);
                    if (always)
                        mySet.clear();
                    break;
                }
                const size_t before = mySet.size();
                addToPool(stateAt(myX), stateAt(myY));
                refuteByPool(goal, waiting);
                if (mySet.size() == before)
                    throw std::logic_error("literal loops: a step refutes nothing");
                if (!mySet.empty() && effort() >= limit)
                    return false;
            }
        }
        return true;
    }

    template<typename ClauseSet>
    std::vector<typename LiteralLoops<ClauseSet>::LiteralList>
    LiteralLoops<ClauseSet>::conclusions(PLit goal, PLit waiting)
    {
        std::vector<LiteralList> result;
        const std::vector<int> assumptions = {xLit(waiting), -xLit(goal)};
        bool everyState = false;
        for (PLit p : mySet)
            everyState = everyState || myInSet[index(-p)];
        if (everyState)
        {
            // p or not p: is there a waiting state at all?
            if (solve(assumptions) == 10)
            {
                myMembers.push_back(LiteralList());
                result.push_back(LiteralList());
            }
            return result;
        }
        std::vector<PLit> open = mySet;
        while (!open.empty())
        {
            if (solveWithOneOf(open, assumptions) == 20)
                break;
            const State x = stateAt(myX);
            std::vector<PLit> rest;
            for (PLit p : open)
            {
                if (holds(p, x))
                    result.push_back(LiteralList(1, toLiteral(-p)));
                else
                    rest.push_back(p);
            }
            open.swap(rest);
        }
        for (PLit p : mySet)
            myMembers.push_back(LiteralList(1, toLiteral(-p)));
        return result;
    }

    template<typename ClauseSet>
    typename LiteralLoops<ClauseSet>::LiteralList
    LiteralLoops<ClauseSet>::impossible(unsigned long resolvents)
    {
        LiteralList result;
        const unsigned long limit = allowed(resolvents);
        if (effort() >= limit)
            return result;
        updatePool();
        for (const std::vector<PLit>& clause : myUniversalClauses)
            if (clause.size() == 1)
                myImpossible.insert(-clause[0]);
        std::vector<PLit> open;
        for (PLit k = 1; k <= static_cast<PLit>(myPropositions.size()); ++k)
        {
            for (PLit p : {k, -k})
            {
                bool seen = myImpossible.count(p) != 0;
                for (size_t i = 0; i < poolWords && !seen; ++i)
                    seen = (myValid[i] & poolValues(myPoolX, p, i)) != 0;
                if (!seen)
                    open.push_back(p);
            }
        }
        // a step from a state with one of them, until there is none
        Phases phases{*mySolver, {}};
        while (!open.empty())
        {
            phases.clear();
            for (PLit p : open)
                phases.add(xLit(p));
            if (solveWithOneOf(open, std::vector<int>()) == 20)
                break;
            const State x = stateAt(myX);
            addToPool(x, stateAt(myY));
            open.erase(std::remove_if(open.begin(), open.end(),
                        [&x](PLit p) { return holds(p, x); }), open.end());
            if (!open.empty() && effort() >= limit)
                return result;
        }
        for (PLit p : open)
        {
            myImpossible.insert(p);
            result.push_back(toLiteral(p));
        }
        myStats.impossible += result.size();
        return result;
    }

    template<typename ClauseSet>
    std::vector<typename LiteralLoops<ClauseSet>::LiteralList>
    LiteralLoops<ClauseSet>::search(const Literal& l, const Literal& w,
            unsigned long resolvents)
    {
        std::vector<LiteralList> result;
        myMembers.clear();
        const PLit goal = toPLit(l);
        const PLit waiting = toPLit(w);
        const typename std::map<PLit, size_t>::const_iterator quiet = myQuiet.find(goal);
        if (quiet != myQuiet.end() && quiet->second == this->numberOfClauses())
        {
            ++myStats.quiet;
            return result;
        }
        if (myImpossible.count(goal))
        {
            // No state has l, so all waiting states together are a loop and
            // there is nothing to search for. This takes one call, so it is
            // done even if the effort allowed is used up: is there a
            // waiting state?
            ++myStats.searches;
            if (solve({xLit(waiting), -xLit(goal)}) == 10)
            {
                myMembers.push_back(LiteralList());
                result.push_back(LiteralList());
                ++myStats.found;
                ++myStats.conclusions;
            }
            else
            {
                myQuiet[goal] = this->numberOfClauses();
            }
            return result;
        }
        const unsigned long limit = allowed(resolvents);
        if (effort() >= limit)
        {
            ++myStats.skipped;
            return result;
        }
        ++myStats.searches;
        updatePool();
        if (!greatestLoop(goal, waiting, limit))
        {
            ++myStats.stopped;
            return result;
        }
        if (!mySet.empty())
            result = conclusions(goal, waiting);
        if (result.empty())
        {
            myQuiet[goal] = this->numberOfClauses();
        }
        else
        {
            ++myStats.found;
            myStats.conclusions += result.size();
        }
        return result;
    }

    template<typename ClauseSet>
    void
    LiteralLoops<ClauseSet>::outputStatistics(std::ostream& os) const
    {
        const std::ios_base::fmtflags flags = os.flags();
        const std::streamsize precision = os.precision();
        os << "Literal loops: " << myStats.found << " (" << myStats.conclusions
           << " conclusions) in " << myStats.searches << " searches";
        if (myStats.impossible)
            os << ", literals false in every state: " << myStats.impossible;
        if (myStats.skipped + myStats.stopped)
            os << ", " << myStats.skipped + myStats.stopped << " searches given up";
        os << ", solver calls " << this->mySolverCalls << ", solver time "
           << std::fixed << std::setprecision(3) << this->mySolverSeconds << "s" << std::endl;
        os.flags(flags);
        os.precision(precision);
    }
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __LITERALLOOPS_H__
