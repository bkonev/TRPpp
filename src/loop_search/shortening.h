/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Shorter clauses in place of derived ones, found by a  * */
/* *  SAT solver (doc/hybrid_ideas/G_clause_shortening.md)  * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __SHORTENING_H__
#define __SHORTENING_H__

#ifdef TRP_HAVE_CADICAL

#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
#include "proof/log.h"
#include "steprelation.h"
#include "stl_tim/stl_tim.h"

namespace TemporalProver
{
    struct ShorteningStatistics
    {
        unsigned long asked = 0;        // clauses looked at
        unsigned long shortened = 0;    // clauses replaced by a shorter one
        unsigned long steps = 0;        // of these: step clauses
        unsigned long removed = 0;      // literals
        unsigned long skipped = 0;      // the effort allowed was used up
    };

    // A clause that the saturation of the main clause set has selected is
    // replaced by a universal clause with some of its literals, if the
    // solver finds one that holds in every state x with a successor y; every
    // state of a model has a successor. The rest of a universal clause is
    // tried without one literal after the other, that of a step clause
    // first without its whole next part. A step clause that keeps a literal
    // at the next moment stays as it is: shorter step clauses made the loop
    // searches harder on many formulas.
    //
    // The solver has the clauses with which the saturation began and the
    // shortened ones. The clause selected follows from them, so it need not
    // be added. The result follows too, and it subsumes the clause it
    // replaces: a simplification as forward subsumption resolution is, with
    // all consequences instead of one resolvent.
    template<typename ClauseSet>
    class Shortening : private StepRelation<ClauseSet>, public PropositionalProver::Shortener
    {
        typedef StepRelation<ClauseSet> Relation;
    public:
        // gives the solver every clause of the clause set it has not seen
        using Relation::sync;

        // The clause itself, or a shorter one. resolvents: how many the
        // prover has generated so far. Nothing is done while the effort is
        // out of proportion to it (see allowed)
        PropositionalProver::PClause
        shorten(const PropositionalProver::PClause& clause, unsigned long resolvents) override;

        const ShorteningStatistics&
        getStatistics() const { return myStats; }

        void
        outputStatistics(std::ostream& os) const;

    private:
        typedef typename Relation::PLit PLit;
        typedef typename Relation::Literal Literal;
        typedef typename Relation::LiteralList LiteralList;
        typedef PropositionalProver::Provenance Provenance;

        using Relation::mySolver;
        using Relation::myPropositions;
        using Relation::myUniversalClauses;
        using Relation::mySteps;
        using Relation::myX;
        using Relation::myY;
        using Relation::toPLit;
        using Relation::xLit;
        using Relation::solveWithin;
        using Relation::stateAt;

        // most calls would only confirm that a literal is needed, and a
        // step that is known already often shows it
        typedef typename Relation::template Pool<32> Pool;
        Pool myPool;

        // a literal of the clause that is made shorter, at x
        struct Member
        {
            Literal literal;
            PLit p;
            bool needed;    // the clause without it is not known to hold
        };

        // Is there a step in the pool from a state without these literals?
        bool
        refutedByPool(const std::vector<Member>& members) const;

        // marks the literals without which a step of the pool refutes the
        // clause
        void
        markNeeded(std::vector<Member>& members) const;

        // Does the clause hold without the literal number without (all are
        // used if there is no such number)? If so, keeps only the literals
        // that the solver has used. No if the solver gives up.
        bool
        reduce(std::vector<Member>& members, std::size_t without);

        // The effort so far, independent of the machine: the memory
        // accesses that CaDiCaL counts (ticks), and for every call the
        // propositions and clauses
        unsigned long
        effort() const
        {
            const std::int64_t ticks = mySolver->get_statistic_value("ticks");
            return (ticks > 0 ? static_cast<unsigned long>(ticks) : 0)
                + this->mySolverCalls * (4 * myPropositions.size() + this->numberOfClauses());
        }

        // Some hundredths of a second at first, then a fraction of the time
        // that the resolvents have taken
        static unsigned long
        allowed(unsigned long resolvents) { return 3000000ul + 20ul * resolvents; }

        // conflicts for one call
        static constexpr int conflictLimit = 1000;

        ShorteningStatistics myStats;
    };

    // IMPLEMENTATION

    template<typename ClauseSet>
    bool
    Shortening<ClauseSet>::refutedByPool(const std::vector<Member>& members) const
    {
        for (std::size_t i = 0; i < Pool::words; ++i)
        {
            std::uint64_t satisfied = 0;
            for (const Member& m : members)
                satisfied |= myPool.atX(m.p, i);
            if (myPool.valid(i) & ~satisfied)
                return true;
        }
        return false;
    }

    template<typename ClauseSet>
    void
    Shortening<ClauseSet>::markNeeded(std::vector<Member>& members) const
    {
        for (std::size_t i = 0; i < Pool::words; ++i)
        {
            // the steps from a state with exactly one of the literals
            std::uint64_t one = 0, more = 0;
            for (const Member& m : members)
            {
                const std::uint64_t values = myPool.atX(m.p, i);
                more |= one & values;
                one |= values;
            }
            one &= myPool.valid(i) & ~more;
            if (!one)
                continue;
            for (Member& m : members)
                m.needed = m.needed || (myPool.atX(m.p, i) & one);
        }
    }

    template<typename ClauseSet>
    bool
    Shortening<ClauseSet>::reduce(std::vector<Member>& members, std::size_t without)
    {
        std::vector<int> assumptions;
        for (std::size_t i = 0; i < members.size(); ++i)
        {
            if (i != without)
                assumptions.push_back(-xLit(members[i].p));
        }
        const int answer = solveWithin(conflictLimit, assumptions);
        if (answer == 10)
            myPool.add(stateAt(myX), stateAt(myY));
        if (answer != 20)
            return false;
        std::vector<Member> used;
        for (std::size_t i = 0; i < members.size(); ++i)
        {
            if (i != without && mySolver->failed(-xLit(members[i].p)))
                used.push_back(members[i]);
        }
        members.swap(used);
        return true;
    }

    template<typename ClauseSet>
    PropositionalProver::PClause
    Shortening<ClauseSet>::shorten(const PropositionalProver::PClause& clause,
            unsigned long resolvents)
    {
        using PropositionalProver::Attribute;
        if (clause->size() == 0)
            return clause;
        std::vector<Member> members;
        bool step = false;
        for (const Literal& l : *clause)
        {
            const Attribute::AttributeType a = l.getAttribute().getType();
            if (a == Attribute::initial)
                return clause;
            if (a == Attribute::step_next)
                step = true;
            else
                members.push_back(Member{l, toPLit(l), false});
        }
        if (effort() > allowed(resolvents))
        {
            ++myStats.skipped;
            return clause;
        }
        ++myStats.asked;
        myPool.update(myPropositions.size(), myUniversalClauses, mySteps);
        if (step && (refutedByPool(members) || !reduce(members, members.size())))
            return clause;
        for (std::size_t i = 0; i < members.size(); )
        {
            if (!members[i].needed)
                markNeeded(members);
            if (members[i].needed)
                ++i;
            else if (reduce(members, i))
                i = 0;      // those before it may have gone too
            else
                members[i].needed = true;
        }
        if (members.size() == clause->size())
            return clause;

        ++myStats.shortened;
        myStats.steps += step;
        myStats.removed += clause->size() - members.size();
        LiteralList literals;
        std::vector<Proofs::Lit> logged;
        for (const Member& m : members)
        {
            literals.push_back(m.literal);
            logged.push_back(Proofs::toLit(m.literal));
        }
        const clauseid_t note =
            Provenance::addNote("shortened(" + std::to_string(clause->getId()) + ")");
        if (Proofs::Log::current)
        {
            // the clause itself makes it easier to see that the rest holds
            Proofs::Log::current->add(clause);
            Proofs::Log::current->consequences(note,
                    std::vector<std::vector<Proofs::Lit>>(1, logged));
        }
        const PropositionalProver::PClause result =
            PropositionalProver::ClauseSet::make_clause(literals,
                    Provenance(Provenance::note, note));
        this->add(result);
        return result;
    }

    template<typename ClauseSet>
    void
    Shortening<ClauseSet>::outputStatistics(std::ostream& os) const
    {
        const std::ios_base::fmtflags flags = os.flags();
        const std::streamsize precision = os.precision();
        os << "Shortened clauses: " << myStats.shortened << " of " << myStats.asked << " ("
           << myStats.steps << " step clauses, " << myStats.removed << " literals removed)";
        if (myStats.skipped)
            os << ", " << myStats.skipped << " clauses passed over";
        os << ", solver calls " << this->mySolverCalls << ", solver time "
           << std::fixed << std::setprecision(3) << this->mySolverSeconds << "s" << std::endl;
        os.flags(flags);
        os.precision(precision);
    }
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __SHORTENING_H__
