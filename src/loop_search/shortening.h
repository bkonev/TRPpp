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
#include "literalreduction.h"
#include "stl_tim/stl_tim.h"

namespace TemporalProver
{
    struct ShorteningStatistics
    {
        unsigned long asked = 0;        // clauses looked at
        unsigned long shortened = 0;    // clauses replaced by a shorter one
        unsigned long steps = 0;        // of these: step clauses
        unsigned long keptSteps = 0;    // that still are step clauses
        unsigned long removed = 0;      // literals
        unsigned long skipped = 0;      // the effort allowed was used up
    };

    // A clause that the saturation of the main clause set has selected is
    // replaced by a universal clause with some of its literals, if the
    // solver finds one that holds in every state x with a successor y; every
    // state of a model has a successor. The rest of a universal clause is
    // tried without one literal after the other, that of a step clause
    // first without its whole next part. If a step clause needs a literal
    // at the next moment, it stays as it is at first: shorter step clauses
    // made the loop searches harder on many formulas. But when one
    // saturation has made many resolvents (see stepsAfter), its own size is
    // the problem, and then step clauses are made shorter, too.
    //
    // The solver has the clauses with which the saturation began and the
    // shortened ones. The clause selected follows from them, so it need not
    // be added. The result follows too, and it subsumes the clause it
    // replaces: a simplification as forward subsumption resolution is, with
    // all consequences instead of one resolvent.
    template<typename ClauseSet>
    class Shortening : private LiteralReduction<ClauseSet>, public PropositionalProver::Shortener
    {
        typedef StepRelation<ClauseSet> Relation;
        typedef LiteralReduction<ClauseSet> Reduction;
    public:
        // stepsAfter: shorter step clauses after so many resolvents of one
        // saturation; 0: never
        explicit Shortening(unsigned long stepsAfter)
        : myStepsAfter(stepsAfter)
        { }

        // gives the solver every clause of the clause set it has not seen
        using Relation::sync;

        // a saturation begins; resolvents: how many there have been so far
        void
        startSaturation(unsigned long resolvents) { mySaturationStart = resolvents; }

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

        typedef typename Reduction::Member Member;
        typedef typename Reduction::Steps Steps;

        using Relation::toPLit;
        using Relation::effort;

        unsigned long myStepsAfter;
        unsigned long mySaturationStart = 0;
        unsigned long myStepEffort = 0;     // for clauses that stay step clauses

        // Some hundredths of a second at first, then a fraction of the time
        // that the resolvents have taken
        static unsigned long
        allowed(unsigned long resolvents) { return 3000000ul + 20ul * resolvents; }

        // of this, for clauses that stay step clauses
        static unsigned long
        allowedForSteps(unsigned long resolvents) { return 3000000ul + 2ul * resolvents; }

        ShorteningStatistics myStats;
    };

    // IMPLEMENTATION

    template<typename ClauseSet>
    PropositionalProver::PClause
    Shortening<ClauseSet>::shorten(const PropositionalProver::PClause& clause,
            unsigned long resolvents)
    {
        using PropositionalProver::Attribute;
        if (clause->size() == 0)
            return clause;
        std::vector<Member> members, next;
        for (const Literal& l : *clause)
        {
            const Attribute::AttributeType a = l.getAttribute().getType();
            if (a == Attribute::initial)
                return clause;
            const bool atNext = (a == Attribute::step_next);
            (atNext ? next : members).push_back(Member{l, toPLit(l), atNext, false});
        }
        if (effort() > allowed(resolvents))
        {
            ++myStats.skipped;
            return clause;
        }
        ++myStats.asked;
        this->updatePool();
        Steps steps = this->allSteps();
        const bool step = !next.empty();
        const bool staysStep = step && (this->refutedByPool(members, steps)
                || !this->reduce(members, members.size(), steps));
        if (staysStep && (myStepsAfter == 0 || resolvents - mySaturationStart < myStepsAfter
                    || myStepEffort > allowedForSteps(resolvents)))
            return clause;
        const unsigned long before = staysStep ? effort() : 0;
        if (staysStep)
            members.insert(members.begin(), next.begin(), next.end());
        this->minimize(members, steps);
        if (staysStep)
            myStepEffort += effort() - before;
        if (members.size() == clause->size())
            return clause;

        ++myStats.shortened;
        myStats.steps += step;
        myStats.removed += clause->size() - members.size();
        LiteralList literals;
        Proofs::RawClause logged;
        for (const Member& m : members)
        {
            literals.push_back(m.literal);
            (m.next ? logged.next : logged.now).push_back(Proofs::toLit(m.literal));
            if (m.next)
                logged.kind = 'S';
        }
        myStats.keptSteps += (logged.kind == 'S');
        const clauseid_t note =
            Provenance::addNote("shortened(" + std::to_string(clause->getId()) + ")");
        if (Proofs::Log::current)
        {
            // the clause itself makes it easier to see that the rest holds
            Proofs::Log::current->add(clause);
            Proofs::Log::current->consequences(note,
                    std::vector<Proofs::RawClause>(1, logged));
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
        if (myStats.keptSteps)
            os << ", " << myStats.keptSteps << " to step clauses";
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
