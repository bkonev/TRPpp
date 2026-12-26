/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Leaving literals out of a clause while a SAT solver   * */
/* *  confirms that it still holds; for shortening.h and    * */
/* *  candidateloops.h                                      * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __LITERALREDUCTION_H__
#define __LITERALREDUCTION_H__

#ifdef TRP_HAVE_CADICAL

#include <cstdint>
#include <vector>
#include "steprelation.h"

namespace TemporalProver
{
    // A clause over a state x and the next one y holds if no step x, y of
    // the clause set refutes it; or, more generally, none of the steps with
    // some property (see Steps). minimize() leaves out one literal after the
    // other while this remains so.
    template<typename ClauseSet>
    class LiteralReduction : protected StepRelation<ClauseSet>
    {
        typedef StepRelation<ClauseSet> Relation;
    protected:
        typedef typename Relation::PLit PLit;
        typedef typename Relation::Literal Literal;

        using Relation::mySolver;
        using Relation::myPropositions;
        using Relation::xLit;
        using Relation::yLit;

        // The last steps that the solver has given: most calls would only
        // confirm that a literal is needed, and a step that is known
        // already often shows it
        typedef typename Relation::template Pool<32> Pool;
        Pool myPool;

        void
        updatePool()
        {
            myPool.update(myPropositions.size(), this->myUniversalClauses, this->mySteps);
        }

        // a literal of the clause that is made shorter
        struct Member
        {
            Literal literal;
            PLit p;
            bool next;      // at y, otherwise at x
            bool needed;    // the clause without it is not known to hold
        };

        // the steps that a clause is to hold in
        struct Steps
        {
            std::vector<int> assumptions;   // for the solver
            typename Pool::Bits known;      // those of the pool
        };

        // all steps; after updatePool()
        Steps
        allSteps() const
        {
            Steps result;
            for (std::size_t i = 0; i < Pool::words; ++i)
                result.known[i] = myPool.valid(i);
            return result;
        }

        // Does a step of the pool refute the clause?
        bool
        refutedByPool(const std::vector<Member>& members, const Steps& steps) const;

        // Does the clause hold without the literal number without (all are
        // used if there is no such number)? If so, keeps only the literals
        // that the solver has used. No if the solver gives up.
        bool
        reduce(std::vector<Member>& members, std::size_t without, Steps& steps);

        // for a clause that holds: leaves out literals until each is needed
        void
        minimize(std::vector<Member>& members, Steps& steps);

    private:
        // conflicts for one call
        static constexpr int conflictLimit = 1000;

        int
        solverLiteral(const Member& m) const { return m.next ? yLit(m.p) : xLit(m.p); }

        // the steps of the pool that satisfy it
        std::uint64_t
        satisfying(const Member& m, std::size_t word) const
        {
            return m.next ? myPool.atY(m.p, word) : myPool.atX(m.p, word);
        }

        // marks the literals without which a step of the pool refutes the
        // clause
        void
        markNeeded(std::vector<Member>& members, const Steps& steps) const;
    };

    // IMPLEMENTATION

    template<typename ClauseSet>
    bool
    LiteralReduction<ClauseSet>::refutedByPool(const std::vector<Member>& members,
            const Steps& steps) const
    {
        for (std::size_t i = 0; i < Pool::words; ++i)
        {
            std::uint64_t satisfied = 0;
            for (const Member& m : members)
                satisfied |= satisfying(m, i);
            if (steps.known[i] & ~satisfied)
                return true;
        }
        return false;
    }

    template<typename ClauseSet>
    void
    LiteralReduction<ClauseSet>::markNeeded(std::vector<Member>& members,
            const Steps& steps) const
    {
        for (std::size_t i = 0; i < Pool::words; ++i)
        {
            // the steps with exactly one of the literals
            std::uint64_t one = 0, more = 0;
            for (const Member& m : members)
            {
                const std::uint64_t values = satisfying(m, i);
                more |= one & values;
                one |= values;
            }
            one &= steps.known[i] & ~more;
            if (!one)
                continue;
            for (Member& m : members)
                m.needed = m.needed || (satisfying(m, i) & one);
        }
    }

    template<typename ClauseSet>
    bool
    LiteralReduction<ClauseSet>::reduce(std::vector<Member>& members,
            std::size_t without, Steps& steps)
    {
        std::vector<int> assumptions(steps.assumptions);
        for (std::size_t i = 0; i < members.size(); ++i)
        {
            if (i != without)
                assumptions.push_back(-solverLiteral(members[i]));
        }
        const int answer = this->solveWithin(conflictLimit, assumptions);
        if (answer == 10)
        {
            const std::size_t place = myPool.add(this->stateAt(this->myX),
                    this->stateAt(this->myY));
            steps.known[place / 64] |= std::uint64_t(1) << (place % 64);
        }
        if (answer != 20)
            return false;
        std::vector<Member> used;
        for (std::size_t i = 0; i < members.size(); ++i)
        {
            if (i != without && mySolver->failed(-solverLiteral(members[i])))
                used.push_back(members[i]);
        }
        members.swap(used);
        return true;
    }

    template<typename ClauseSet>
    void
    LiteralReduction<ClauseSet>::minimize(std::vector<Member>& members, Steps& steps)
    {
        for (std::size_t i = 0; i < members.size(); )
        {
            if (!members[i].needed)
                markNeeded(members, steps);
            if (members[i].needed)
                ++i;
            else if (reduce(members, i, steps))
                i = 0;      // those before it may have gone too
            else
                members[i].needed = true;
        }
    }
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __LITERALREDUCTION_H__
