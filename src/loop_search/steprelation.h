/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  The step relation of a clause set in a SAT solver     * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __STEPRELATION_H__
#define __STEPRELATION_H__

#ifdef TRP_HAVE_CADICAL

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cadical.hpp>
#include "interrupthandler.h"
#include "stl_tim/attribute.h"
#include "stl_tim/clause.h"

namespace TemporalProver
{
    // The base of the loop searches that use a SAT solver (FrameSearch,
    // LiteralLoops) and of Shortening. One incremental CaDiCaL instance holds
    // the two-slice relation T(x,y) of the clause set: every universal clause
    // over x and over y, and now(c)(x) or next(c)(y) for every step clause c.
    // The clause set only grows in the sense of
    // doc/pdr/TRP_PDR_hybrid_proofs.tex, Lemma frameops(3) (a deleted clause is
    // implied by the clauses that replace it), so clauses are only ever added
    // to the solver.
    template<typename ClauseSet>
    class StepRelation
    {
    public:
        typedef typename ClauseSet::Literal Literal;
        typedef typename ClauseSet::Proposition Proposition;
        typedef std::vector<Literal> LiteralList;

        // gives the solver every clause of the clause set it has not seen
        void
        sync(const ClauseSet& clauseSet);

        // gives the solver this clause of the clause set, unless it has seen it
        void
        add(const typename ClauseSet::internal_clause_rep& clause);

    protected:
        // A literal over the propositions known to the search: +(k+1) or
        // -(k+1) for proposition number k
        typedef int PLit;
        // A state: +1 or -1 for every proposition
        typedef std::vector<signed char> State;

        struct Step
        {
            std::vector<PLit> now;
            std::vector<PLit> next;
        };

        // Steps x, y that the solver has given, for questions that one of
        // them may answer without another call: step number k is bit k of
        // the values of the propositions at x and at y. When there are
        // too many, a new step takes the place of an old one.
        template<std::size_t numberOfWords>
        class Pool
        {
        public:
            static constexpr std::size_t words = numberOfWords;
            typedef std::array<std::uint64_t, words> Bits;

            Pool() { myValid.fill(0); }

            // Which steps are there, and satisfy all clauses (of the last
            // update)?
            std::uint64_t valid(std::size_t word) const { return myValid[word]; }

            // the steps with p at x, and at y
            std::uint64_t atX(PLit p, std::size_t word) const { return values(myX, p, word); }
            std::uint64_t atY(PLit p, std::size_t word) const { return values(myY, p, word); }

            // for the propositions and clauses that are new since the last
            // update: drops the steps they exclude
            void
            update(std::size_t propositions,
                    const std::vector<std::vector<PLit>>& universals,
                    const std::vector<Step>& steps);

            // returns the number of the new step
            std::size_t
            add(const State& x, const State& y);

        private:
            std::vector<Bits> myX;
            std::vector<Bits> myY;
            Bits myValid;
            std::size_t myNext = 0;
            std::size_t myUniversals = 0;   // clauses the steps are checked with
            std::size_t mySteps = 0;

            static std::uint64_t
            values(const std::vector<Bits>& at, PLit p, std::size_t word)
            {
                const std::uint64_t v = at[std::abs(p) - 1][word];
                return p > 0 ? v : ~v;
            }
        };

        struct Terminator : public CaDiCaL::Terminator
        {
            bool terminate() override
            {
                return SignalHandling::pendingSignal() != 0;
            }
        };

        std::unique_ptr<CaDiCaL::Solver> mySolver;
        Terminator myTerminator;

        std::unordered_map<long, int> myPropositionIndex;
        std::vector<Proposition> myPropositions;
        std::vector<int> myX;  // solver variable of each proposition at x
        std::vector<int> myY;  // and at y
        std::unordered_set<long> myAddedClauses;
        clauseid_t myLastId = 0;    // when sync was called
        std::vector<std::vector<PLit>> myUniversalClauses;
        std::vector<Step> mySteps;

        unsigned long mySolverCalls = 0;
        // propositions and clauses, for every call (see effort)
        unsigned long myCallEffort = 0;
        double mySolverSeconds = 0;

        StepRelation()
        : mySolver(new CaDiCaL::Solver())
        {
            // The solver is called many thousand times. Before each call it
            // would try some simple assignments of all variables, which
            // takes longer than most of our questions, and its ticks do not
            // count that.
            mySolver->set("lucky", 0);
            mySolver->connect_terminator(&myTerminator);
        }

        ~StepRelation()
        {
            mySolver->disconnect_terminator();
        }

        StepRelation(const StepRelation&) = delete;
        StepRelation& operator=(const StepRelation&) = delete;

        // the number of clauses in the solver: it grows with every change
        size_t
        numberOfClauses() const
        {
            return myUniversalClauses.size() + mySteps.size();
        }

        // The effort so far, independent of the machine: the memory
        // accesses that CaDiCaL counts (ticks), and for every call the
        // propositions and clauses
        unsigned long
        effort() const
        {
            const std::int64_t ticks = mySolver->get_statistic_value("ticks");
            return (ticks > 0 ? static_cast<unsigned long>(ticks) : 0) + myCallEffort;
        }

        void
        countCall()
        {
            ++mySolverCalls;
            myCallEffort += 4 * myPropositions.size() + numberOfClauses();
        }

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

        // 10 (satisfiable) or 20. If there is a constraint, one of its
        // literals must be true.
        int
        solve(const std::vector<int>& assumptions,
                const std::vector<int>& constraint = std::vector<int>());

        // The same without a constraint, but 0 if the solver has not
        // answered after this many conflicts, or is interrupted
        int
        solveWithin(int conflicts, const std::vector<int>& assumptions);

        // the state that the last satisfiable call gives to x or y
        // (stateAt(myX), stateAt(myY))
        State
        stateAt(const std::vector<int>& variables);
    };

    // IMPLEMENTATION

    template<typename ClauseSet>
    typename StepRelation<ClauseSet>::PLit
    StepRelation<ClauseSet>::toPLit(const Literal& literal)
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
    StepRelation<ClauseSet>::sync(const ClauseSet& clauseSet)
    {
        // Has any clause been made since the last call? Often not, and with
        // thousands of goals looking at all clauses for each takes long.
        const clauseid_t id = PropositionalProver::Clause::reserveId();
        const bool same = id == myLastId + 1;
        myLastId = id;
        if (same)
            return;
        for (typename ClauseSet::const_internal_rep_iterator i = clauseSet.begin();
                i != clauseSet.end(); ++i)
        {
            add(*i);
        }
    }

    template<typename ClauseSet>
    void
    StepRelation<ClauseSet>::add(const typename ClauseSet::internal_clause_rep& clause)
    {
        if (clause->size() == 0)
            return;
        if (!myAddedClauses.insert(static_cast<long>(clause->getId())).second)
            return;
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
                // initial clauses say nothing about steps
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
            myUniversalClauses.push_back(parts.now);
        }
        else if (step)
        {
            for (PLit p : parts.now)
                mySolver->add(xLit(p));
            for (PLit p : parts.next)
                mySolver->add(yLit(p));
            mySolver->add(0);
            mySteps.push_back(parts);
        }
    }

    template<typename ClauseSet>
    int
    StepRelation<ClauseSet>::solve(const std::vector<int>& assumptions,
            const std::vector<int>& constraint)
    {
        while (true)
        {
            // the solver keeps neither for the next call
            for (int c : constraint)
                mySolver->constrain(c);
            if (!constraint.empty())
                mySolver->constrain(0);
            for (int a : assumptions)
                mySolver->assume(a);
            countCall();
            const std::chrono::steady_clock::time_point start =
                std::chrono::steady_clock::now();
            const int result = mySolver->solve();
            mySolverSeconds += std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - start).count();
            if (result == 10 || result == 20)
                return result;
            // interrupted (time limit or a signal): report it, then retry
            SignalHandling::processPending();
        }
    }

    template<typename ClauseSet>
    int
    StepRelation<ClauseSet>::solveWithin(int conflicts, const std::vector<int>& assumptions)
    {
        for (int a : assumptions)
            mySolver->assume(a);
        mySolver->limit("conflicts", conflicts);    // for one call
        countCall();
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        const int result = mySolver->solve();
        mySolverSeconds += std::chrono::duration<double>(
                std::chrono::steady_clock::now() - start).count();
        if (result != 10 && result != 20)
        {
            SignalHandling::processPending();
            return 0;
        }
        return result;
    }

    template<typename ClauseSet>
    template<std::size_t numberOfWords>
    void
    StepRelation<ClauseSet>::Pool<numberOfWords>::update(std::size_t propositions,
            const std::vector<std::vector<PLit>>& universals, const std::vector<Step>& steps)
    {
        if (myX.size() < propositions)
        {
            // the old steps have no values for the new propositions
            myX.resize(propositions);
            myY.resize(propositions);
            myValid.fill(0);
        }
        for (; myUniversals < universals.size(); ++myUniversals)
        {
            for (std::size_t i = 0; i < words; ++i)
            {
                std::uint64_t x = 0, y = 0;
                for (PLit p : universals[myUniversals])
                {
                    x |= atX(p, i);
                    y |= atY(p, i);
                }
                myValid[i] &= x & y;
            }
        }
        for (; mySteps < steps.size(); ++mySteps)
        {
            const Step& clause = steps[mySteps];
            for (std::size_t i = 0; i < words; ++i)
            {
                std::uint64_t satisfied = 0;
                for (PLit p : clause.now)
                    satisfied |= atX(p, i);
                for (PLit p : clause.next)
                    satisfied |= atY(p, i);
                myValid[i] &= satisfied;
            }
        }
    }

    template<typename ClauseSet>
    template<std::size_t numberOfWords>
    std::size_t
    StepRelation<ClauseSet>::Pool<numberOfWords>::add(const State& x, const State& y)
    {
        // a free place, or the places in turn
        std::size_t place = 64 * words;
        for (std::size_t i = 0; i < words && place == 64 * words; ++i)
        {
            for (std::size_t bit = 0; bit < 64 && ~myValid[i]; ++bit)
            {
                if (!(myValid[i] >> bit & 1))
                {
                    place = 64 * i + bit;
                    break;
                }
            }
        }
        if (place == 64 * words)
        {
            place = myNext;
            myNext = (myNext + 1) % (64 * words);
        }
        const std::size_t i = place / 64;
        const std::uint64_t bit = std::uint64_t(1) << (place % 64);
        const auto set = [i, bit](Bits& values, bool value) {
            if (value)
                values[i] |= bit;
            else
                values[i] &= ~bit;
        };
        for (std::size_t k = 0; k < x.size(); ++k)
        {
            set(myX[k], x[k] > 0);
            set(myY[k], y[k] > 0);
        }
        myValid[i] |= bit;
        return place;
    }

    template<typename ClauseSet>
    typename StepRelation<ClauseSet>::State
    StepRelation<ClauseSet>::stateAt(const std::vector<int>& variables)
    {
        State s(variables.size());
        for (size_t k = 0; k < variables.size(); ++k)
        {
            s[k] = mySolver->val(variables[k]) > 0 ? 1 : -1;
        }
        return s;
    }
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __STEPRELATION_H__
