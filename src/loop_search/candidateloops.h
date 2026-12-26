/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Loops made of the candidates of one iteration of the  * */
/* *  breadth-first loop search, found by a SAT solver      * */
/* *  (doc/hybrid_ideas/H_candidate_loops.md)               * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __CANDIDATELOOPS_H__
#define __CANDIDATELOOPS_H__

#ifdef TRP_HAVE_CADICAL

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <set>
#include <stdexcept>
#include <vector>
#include "interrupthandler.h"
#include "literalreduction.h"
#include "loopsearch.h"
#include "temporal_resolution/waitingliteral.h"

namespace TemporalProver
{
    struct CandidateLoopStatistics
    {
        unsigned long searches = 0;
        unsigned long skipped = 0;      // the effort allowed was used up
        unsigned long stopped = 0;      // it ran out during the search
        unsigned long found = 0;        // loops
        unsigned long whole = 0;        // of these: all candidates
        unsigned long refuted = 0;      // candidates refuted by the solver
        unsigned long reused = 0;       // and without it
        // shorten(): candidates looked at, of these made shorter, and the
        // literals removed (without not w and l)
        unsigned long asked = 0;
        unsigned long shortened = 0;
        unsigned long removed = 0;
    };

    // A state is relevant for the goal l with the waiting literal w if it
    // has w and not l. A set S of clauses is a loop at the relevant states
    // if every successor of a relevant state that falsifies a clause of S
    // falsifies a clause of S, and l. Successors of relevant states without
    // l are relevant again, so l is never reached from such a state, and
    // not w or l or C holds in every model for each C in S.
    //
    // The breadth-first search describes a loop by all its candidates
    // together: it has found one when an iteration changes nothing. But
    // often some of the candidates are a loop long before. The union of two
    // loops is a loop, so there is a greatest one among them. find() starts
    // from all candidates; a step x, y of the clause set from a relevant
    // state x, where y has l or satisfies all clauses of the set, refutes every
    // clause that is false at x; without such a step the set is a loop.
    // Every call of the solver but the last two refutes a clause.
    //
    // The candidates of iteration k+1 describe the relevant states whose
    // successors all falsify the goal and a candidate of iteration k. Often
    // a part of a candidate holds at every other relevant state just as well;
    // shorten() looks for it. The states described remain the same, but the
    // next iteration starts from shorter clauses, and has less to do.
    template<typename ClauseSet>
    class CandidateLoops : private LiteralReduction<ClauseSet>, public LoopFinder<ClauseSet>
    {
        typedef StepRelation<ClauseSet> Relation;
        typedef LiteralReduction<ClauseSet> Reduction;
    public:
        typedef typename Relation::Literal Literal;
        typedef typename ClauseSet::UClause UClause;
        typedef typename LoopFinder<ClauseSet>::Answer Answer;

        // shortenCandidates: --shorten-candidates
        explicit CandidateLoops(bool shortenCandidates)
        : myShortenCandidates(shortenCandidates)
        { }

        // gives the solver every clause of the clause set it has not seen
        using Relation::sync;

        // how many resolvents the prover has generated before the next
        // searches
        void
        setResolvents(unsigned long resolvents) { myResolvents = resolvents; }

        bool
        shorten(std::vector<UClause>& candidates, const std::vector<UClause>& hypotheses,
                const Literal& l) override;

        Answer
        find(std::vector<UClause>& candidates, const Literal& l, unsigned long resolvents,
                bool decide) override;

        const CandidateLoopStatistics&
        getStatistics() const { return myStats; }

        void
        outputStatistics(std::ostream& os) const;

    private:
        typedef typename Relation::PLit PLit;

        using Relation::mySolver;
        using Relation::myPropositions;
        using Relation::myX;
        using Relation::myY;
        using Relation::toPLit;
        using Relation::xLit;
        using Relation::yLit;
        using Relation::solve;
        using Relation::stateAt;
        using Relation::effort;
        // most candidates are refuted by a step that is known already
        using Reduction::myPool;
        typedef typename Reduction::Pool Pool;
        typedef typename Reduction::Member Member;
        typedef typename Reduction::Steps Steps;

        struct Candidate
        {
            std::vector<PLit> literals;
            // variables of the solver: if this one is true, the clause or
            // the goal holds at y,
            int atY;
            // and if this one is, the clause is false at x
            int falseAtX;
            bool inSet;
        };
        std::vector<Candidate> myCandidates;
        std::size_t myInSet = 0;

        void
        addCandidate(const UClause& clause, PLit goal);

        // removes the candidates that the steps of the pool refute
        void
        refuteByPool(PLit goal, PLit waiting);

        // Makes the set the greatest loop, or empties it; false if stopped.
        // decide: not before it is known whether all candidates are a loop
        bool
        greatestLoop(PLit goal, PLit waiting, unsigned long limit, bool decide);

        // removes variables that are only used in clauses that hold if they
        // are false: the solver may forget these clauses
        void
        retire(int variable)
        {
            mySolver->add(-variable);
            mySolver->add(0);
        }

        // the steps from a relevant state to a state where the goal or every
        // hypothesis holds. active: a variable for the clauses that say so
        Steps
        leavingSteps(const std::vector<UClause>& hypotheses, PLit goal, PLit waiting,
                int active);

        // for one candidate; the literals not w and l are always removed
        UClause
        shorten(const UClause& candidate, PLit goal, PLit waiting, Steps& steps);

        // Some hundredths of a second at first, then a small part of the
        // time that the resolvents have taken, and more for every success
        unsigned long
        allowed(unsigned long resolvents) const
        {
            return 3000000ul + 5ul * resolvents + 20000000ul * myStats.found;
        }

        // For shorten(), which has an account of its own: more for every
        // literal removed. (Not for the resolvents: where it helps, there
        // are fewer of them.) Twice as much gains nothing more, half as
        // much is too little
        bool
        mayShorten() const
        {
            return myShortenEffort <= 3000000ul + 5000ul * myStats.removed;
        }

        const bool myShortenCandidates;
        unsigned long myShortenEffort = 0;
        unsigned long myResolvents = 0;
        CandidateLoopStatistics myStats;
    };

    // IMPLEMENTATION

    template<typename ClauseSet>
    void
    CandidateLoops<ClauseSet>::addCandidate(const UClause& clause, PLit goal)
    {
        Candidate c;
        for (const Literal& l : *clause.getInternalRep())
            c.literals.push_back(toPLit(l));
        c.atY = this->newVariable();
        c.falseAtX = this->newVariable();
        c.inSet = true;
        mySolver->add(-c.atY);
        mySolver->add(yLit(goal));
        for (PLit p : c.literals)
            mySolver->add(yLit(p));
        mySolver->add(0);
        for (PLit p : c.literals)
        {
            mySolver->add(-c.falseAtX);
            mySolver->add(-xLit(p));
            mySolver->add(0);
        }
        myCandidates.push_back(c);
    }

    template<typename ClauseSet>
    void
    CandidateLoops<ClauseSet>::refuteByPool(PLit goal, PLit waiting)
    {
        constexpr std::size_t words = Pool::words;
        // the steps at which each candidate holds, at x and at y
        std::vector<typename Pool::Bits> atX(myCandidates.size()), atY(myCandidates.size());
        for (std::size_t c = 0; c < myCandidates.size(); ++c)
        {
            atX[c].fill(0);
            atY[c].fill(0);
            for (PLit p : myCandidates[c].literals)
            {
                for (std::size_t i = 0; i < words; ++i)
                {
                    atX[c][i] |= myPool.atX(p, i);
                    atY[c][i] |= myPool.atY(p, i);
                }
            }
        }
        std::size_t before;
        do
        {
            before = myInSet;
            // the steps from a relevant state to a state with the goal or
            // where every candidate of the set holds
            typename Pool::Bits leaving;
            leaving.fill(~std::uint64_t(0));
            for (std::size_t c = 0; c < myCandidates.size(); ++c)
            {
                if (!myCandidates[c].inSet)
                    continue;
                for (std::size_t i = 0; i < words; ++i)
                    leaving[i] &= atY[c][i];
            }
            for (std::size_t i = 0; i < words; ++i)
            {
                leaving[i] = (leaving[i] | myPool.atY(goal, i))
                    & myPool.valid(i) & myPool.atX(waiting, i) & ~myPool.atX(goal, i);
            }
            for (std::size_t c = 0; c < myCandidates.size(); ++c)
            {
                if (!myCandidates[c].inSet)
                    continue;
                std::uint64_t falseAtX = 0;
                for (std::size_t i = 0; i < words; ++i)
                    falseAtX |= leaving[i] & ~atX[c][i];
                if (falseAtX)
                {
                    myCandidates[c].inSet = false;
                    --myInSet;
                    ++myStats.reused;
                }
            }
        }
        while (myInSet != before && myInSet != 0);
    }

    template<typename ClauseSet>
    bool
    CandidateLoops<ClauseSet>::greatestLoop(PLit goal, PLit waiting, unsigned long limit,
            bool decide)
    {
        this->updatePool();
        refuteByPool(goal, waiting);
        while (myInSet != 0)
        {
            if (effort() - myShortenEffort >= limit
                    && !(decide && myInSet == myCandidates.size()))
                return false;
            std::vector<int> assumptions{xLit(waiting), -xLit(goal)}, oneOf;
            for (const Candidate& c : myCandidates)
            {
                if (c.inSet)
                {
                    assumptions.push_back(c.atY);
                    oneOf.push_back(c.falseAtX);
                }
            }
            if (solve(assumptions, oneOf) == 20)
                break;
            const typename Relation::State x = stateAt(myX);
            myPool.add(x, stateAt(myY));
            const std::size_t before = myInSet;
            for (Candidate& c : myCandidates)
            {
                if (c.inSet && std::none_of(c.literals.begin(), c.literals.end(),
                            [&x](PLit p) { return Relation::holds(p, x); }))
                {
                    c.inSet = false;
                    --myInSet;
                    ++myStats.refuted;
                }
            }
            if (myInSet == before)
                throw std::logic_error("candidate loops: a step refutes nothing");
        }
        return true;
    }

    template<typename ClauseSet>
    typename CandidateLoops<ClauseSet>::Answer
    CandidateLoops<ClauseSet>::find(std::vector<UClause>& candidates, const Literal& l,
            unsigned long resolvents, bool decide)
    {
        const unsigned long limit = allowed(myResolvents + resolvents);
        if (!decide && effort() - myShortenEffort >= limit)
        {
            ++myStats.skipped;
            return Answer::none;
        }
        ++myStats.searches;
        const PLit goal = toPLit(l);
        const PLit waiting = toPLit(waitingLiteralOf<ClauseSet>(l));
        myCandidates.clear();
        for (const UClause& c : candidates)
            addCandidate(c, goal);
        myInSet = myCandidates.size();

        Answer answer = Answer::none;
        if (!greatestLoop(goal, waiting, limit, decide))
            ++myStats.stopped;
        else if (myInSet != 0)
        {
            // Is there a relevant state with a successor in the loop?
            // Otherwise all its conclusions hold already
            std::vector<int> oneOf;
            for (const Candidate& c : myCandidates)
                if (c.inSet)
                    oneOf.push_back(c.falseAtX);
            if (solve(std::vector<int>{xLit(waiting), -xLit(goal)}, oneOf) == 10)
            {
                myPool.add(stateAt(myX), stateAt(myY));
                ++myStats.found;
                answer = (myInSet == myCandidates.size()) ? Answer::all : Answer::some;
                myStats.whole += (answer == Answer::all);
                std::vector<UClause> loop;
                for (std::size_t c = 0; c < myCandidates.size(); ++c)
                    if (myCandidates[c].inSet)
                        loop.push_back(candidates[c]);
                candidates.swap(loop);
            }
            else if (decide && myInSet == myCandidates.size())
                answer = Answer::closed;
        }
        for (const Candidate& c : myCandidates)
        {
            retire(c.atY);
            retire(c.falseAtX);
        }
        return answer;
    }

    template<typename ClauseSet>
    typename CandidateLoops<ClauseSet>::Steps
    CandidateLoops<ClauseSet>::leavingSteps(const std::vector<UClause>& hypotheses,
            PLit goal, PLit waiting, int active)
    {
        Steps result = this->allSteps();
        typename Pool::Bits all;
        all.fill(~std::uint64_t(0));
        for (const UClause& h : hypotheses)
        {
            mySolver->add(-active);
            mySolver->add(yLit(goal));
            typename Pool::Bits holds;
            holds.fill(0);
            for (const Literal& l : *h.getInternalRep())
            {
                const PLit p = toPLit(l);
                mySolver->add(yLit(p));
                for (std::size_t i = 0; i < Pool::words; ++i)
                    holds[i] |= myPool.atY(p, i);
            }
            mySolver->add(0);
            for (std::size_t i = 0; i < Pool::words; ++i)
                all[i] &= holds[i];
        }
        for (std::size_t i = 0; i < Pool::words; ++i)
        {
            result.known[i] &= (all[i] | myPool.atY(goal, i))
                & myPool.atX(waiting, i) & ~myPool.atX(goal, i);
        }
        result.assumptions = {active, xLit(waiting), -xLit(goal)};
        return result;
    }

    template<typename ClauseSet>
    typename CandidateLoops<ClauseSet>::UClause
    CandidateLoops<ClauseSet>::shorten(const UClause& candidate, PLit goal, PLit waiting,
            Steps& steps)
    {
        std::vector<Member> members;
        for (const Literal& l : *candidate.getInternalRep())
        {
            const PLit p = toPLit(l);
            if (p != goal && p != -waiting)
                members.push_back(Member{l, p, false, false});
        }
        const std::size_t size = members.size();
        ++myStats.asked;
        this->minimize(members, steps);
        if (members.size() == candidate.getInternalRep()->size())
            return candidate;
        ++myStats.shortened;
        myStats.removed += size - members.size();
        typename ClauseSet::LiteralList literals;
        for (const Member& m : members)
            literals.push_back(m.literal);
        return ClauseSet::make_uclause(literals, typename ClauseSet::Provenance(
                    ClauseSet::Provenance::note, ClauseSet::Provenance::addNote("shortened("
                        + std::to_string(candidate.getId()) + ")")));
    }

    template<typename ClauseSet>
    bool
    CandidateLoops<ClauseSet>::shorten(std::vector<UClause>& candidates,
            const std::vector<UClause>& hypotheses, const Literal& l)
    {
        if (!myShortenCandidates || !mayShorten())
            return false;
        const unsigned long before = effort();
        const unsigned long shortenedBefore = myStats.shortened;
        const unsigned long effortBefore = myShortenEffort;
        const PLit goal = toPLit(l);
        const PLit waiting = toPLit(waitingLiteralOf<ClauseSet>(l));
        this->updatePool();
        const int active = this->newVariable();
        Steps steps = leavingSteps(hypotheses, goal, waiting, active);
        std::vector<UClause> result;
        std::set<std::vector<PLit>> known;
        for (const UClause& c : candidates)
        {
            const UClause shorter = mayShorten() ? shorten(c, goal, waiting, steps) : c;
            myShortenEffort = effortBefore + (effort() - before);
            std::vector<PLit> literals;
            for (const Literal& m : *shorter.getInternalRep())
                literals.push_back(toPLit(m));
            std::sort(literals.begin(), literals.end());
            if (known.insert(literals).second)
                result.push_back(shorter);
        }
        retire(active);
        candidates.swap(result);
        return myStats.shortened != shortenedBefore;
    }

    template<typename ClauseSet>
    void
    CandidateLoops<ClauseSet>::outputStatistics(std::ostream& os) const
    {
        const std::ios_base::fmtflags flags = os.flags();
        const std::streamsize precision = os.precision();
        os << "Loops made of candidates: " << myStats.found << " (" << myStats.whole
           << " of all candidates) in " << myStats.searches << " searches";
        if (myStats.skipped + myStats.stopped)
            os << ", " << myStats.skipped + myStats.stopped << " searches given up";
        if (myStats.shortened)
            os << ", candidates made shorter " << myStats.shortened << " of " << myStats.asked
               << " (" << myStats.removed << " literals removed)";
        os << ", solver calls " << this->mySolverCalls << ", solver time "
           << std::fixed << std::setprecision(3) << this->mySolverSeconds << "s" << std::endl;
        os.flags(flags);
        os.precision(precision);
    }
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __CANDIDATELOOPS_H__
