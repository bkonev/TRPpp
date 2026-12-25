/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Copyright (C) 2001-2011                               * */
/* *  Boris Konev                                           * */
/* *  The University of Liverpool                           * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* *  This program is distributed in the hope that it will  * */
/* *  be useful, but WITHOUT ANY WARRANTY; without even     * */
/* *  the implied warranty of MERCHANTABILITY or FITNESS    * */
/* *  FOR A PARTICULAR PURPOSE.  See the GNU General Public * */
/* *  License for more details.                             * */
/* *                                                        * */
/* *  You should have received a copy of the GNU General    * */
/* *  Public License along with this program; if not, write * */
/* *  to the Free Software Foundation, Inc., 59 Temple      * */
/* *  Place, Suite 330, Boston, MA  02111-1307  USA         * */
/* *                                                        * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#include "stl_tim.h"
#include "subsumptionindex.h"
#include "keycomparator.h"
#include <cstdint>
#include <limits>
#include <unordered_set>
#include <vector>
#include "interrupthandler.h"
#include "proof/log.h"

namespace PropositionalProver
{
#ifdef DEBUG
    std::string
    ClauseSet::archiveKey(const PClause& clause)
    {
        // 4 bytes per literal: proposition id, sign and attribute type.
        std::string key;
        key.reserve(4 * clause->size());
        for (Clause::const_iterator it = clause->begin();
                it != clause->end();
                ++it)
        {
            const std::uint32_t code =
                (static_cast<std::uint32_t>(it->getProposition().getId()) << 3) |
                ((it->getSign() ? 1u : 0u) << 2) |
                static_cast<std::uint32_t>(it->getAttribute().getType());
            key.append(reinterpret_cast<const char*>(&code), sizeof(code));
        }
        return key;
    }
#endif // DEBUG

    // The first current-state literal of a loop-mode clause: its literals
    // are sorted with the step_next ones first.
    static inline Clause::const_iterator
    currentPartBegin(const LiteralRange& clause)
    {
        Clause::const_iterator i = clause.begin();
        const Clause::const_iterator iend = clause.end();
        while ((i != iend)
                && (i->getAttribute().getType() == Attribute::step_next))
        {
            ++i;
        }
        return i;
    }

    // Has the clause w or not l in its current part? (w is the waiting
    // literal, l the eventuality literal of a relevant loop search.)
    static inline bool
    trueAtRelevantStates(const LiteralRange& clause, const Literal& waiting,
            const Literal& goal)
    {
        const Clause::const_iterator iend = clause.end();
        for (Clause::const_iterator i = currentPartBegin(clause); i != iend; ++i)
        {
            if (i->getProposition() == waiting.getProposition())
            {
                if (i->getSign() == waiting.getSign())
                {
                    return true;
                }
            }
            else if (i->getProposition() == goal.getProposition())
            {
                if (i->getSign() != goal.getSign())
                {
                    return true;
                }
            }
        }
        return false;
    }

    clauseid_t
    ClauseSet::holdsOnRelevantStates(Clause::const_iterator begin,
            Clause::const_iterator end, bool* byGoal) const
    {
        if (byGoal)
        {
            *byGoal = true;
        }
        Assert((myRelevantLiterals.size() == 2) && myCurrentState,
                "holdsOnRelevantStates: no goal or no main clause set");
        const Literal& waiting = myRelevantLiterals[0];
        const Literal& goal = myRelevantLiterals[1];
        const Proposition& w = waiting.getProposition();
        const Proposition& l = goal.getProposition();
        std::vector<Literal>& query = myRelevantBuffer;
        query.clear();
        bool hasNotW = false;
        bool hasL = false;
        for (Clause::const_iterator i = begin; i != end; ++i)
        {
            if (i->getProposition() == w)
            {
                if (i->getSign() == waiting.getSign())
                {
                    return allOnes; // w: true at every relevant state
                }
                hasNotW = true;
            }
            else if (i->getProposition() == l)
            {
                if (i->getSign() != goal.getSign())
                {
                    return allOnes; // not l: true at every relevant state
                }
                hasL = true;
            }
            query.push_back(*i);
        }
        // The query is the range with not w and l, in the order of the
        // subsumption index: from the greatest literal to the least.
        // The range is in that order already (it is a part of a clause).
        const index_key_comparator less;
        const auto insert = [&query, &less](const Literal& literal)
        {
            query.push_back(literal);
            for (std::size_t k = query.size() - 1;
                    (k > 0) && less(query[k - 1], query[k]); --k)
            {
                std::swap(query[k - 1], query[k]);
            }
        };
        if (!hasNotW)
        {
            Literal notW = waiting;
            notW.negate();
            insert(notW);
        }
        if (!hasL)
        {
            insert(goal);
        }
#ifdef DEBUG
        for (std::size_t k = 1; k < query.size(); ++k)
        {
            Assert(less(query[k], query[k - 1]),
                    "holdsOnRelevantStates: the query is not in index order");
        }
#endif // DEBUG
        if (!byGoal)
        {
            return myCurrentState->universalSubsumesLiterals(query.data(),
                    query.data() + query.size());
        }
        PClause found;
        const clauseid_t result = myCurrentState->universalSubsumesLiterals(
                query.data(), query.data() + query.size(), &found);
        *byGoal = false;
        if (result)
        {
            for (Clause::const_iterator i = found->begin();
                    i != found->end(); ++i)
            {
                if ((i->getProposition() == w) || (i->getProposition() == l))
                {
                    *byGoal = true;
                    break;
                }
            }
        }
        return result;
    }

    std::vector<PClause>
    ClauseSet::relevantDeadClauses() const
    {
        std::vector<PClause> dead;
        const Active& active = get_first();
        for (Active::const_iterator c = active.begin(); c != active.end(); ++c)
        {
            // one index walk per active clause: the time limit must be
            // able to end this
            SignalHandling::processPending();
            const PClause clause = *c;
            const Clause::const_iterator now = currentPartBegin(*clause);
            if ((now != clause->end())
                    && holdsOnRelevantStates(now, clause->end()))
            {
                dead.push_back(clause);
            }
        }
        return dead;
    }

    // for the proof (--proof): the empty clause
    static void
    logContradiction(const PClause& clause, bool loopSearch)
    {
        if (!Proofs::Log::current)
        {
            return;
        }
        if (loopSearch)
            Proofs::Log::current->contradictionInLoop(clause);
        else
            Proofs::Log::current->contradiction(clause);
    }

    std::pair<bool, bool>
    ClauseSet::saturate(const ClauseSet::Flags& f)
    {
        // Relevant loop search with pruning (see stl_tim.h)
        const bool relevantPrune = f.loopSearch && myRelevantPrune
            && (myRelevantLiterals.size() == 2) && (myCurrentState != 0);
        Active& active = get_first();    // pritty names
        Passive& passive = get_second();

        bool anythingNew = false;

        // the resolvents of the current clause; those not deleted below
        // become clauses
        Resolvents newlist;
        // for the inner simplification; size and signature are such that
        // the test fails if the resolvent is deleted
        struct InnerCandidate
        {
            Signature signature;
            size_t size;
        };
        std::vector<InnerCandidate> innerCandidates;

        while (passive.size())
        {
            SignalHandling::processPending();
            if (myResolventLimit && myLimitedResolvents >= myResolventLimit)
            {
                myStopped = true;
                return std::make_pair(false, anythingNew);
            }
            // getting the next clause

            PClause current = passive.select();
                         TRACE(resolutionModule, {
                                 std::cerr << "Selected clause: ";
                                 current->dump(std::cerr);
                                 std::cerr << std::endl;
                                 });
            // An empty clause can be pushed from outside (a temporal
            // resolution conclusion for a loop in true); it has no
            // leading literal, so it must not reach the inferences.
            if (current->size() == 0)
            {
                logContradiction(current, f.loopSearch);
                return std::make_pair(true, true);
            }
            // checking whether it is redundand: DISCOUNT algorithm
            clauseid_t tmpResult = active.forwardSubsumption(*current);
            if (tmpResult)
            {
#ifdef COLLECT_STAT
                ourStatistics.addForwardSubsumptions(1);
#endif //COLLECT_STAT
                        TRACE(resolutionModule, {
                                std::cerr << "Clause ";
                                current->dump(std::cerr); 
                                std::cerr << " is subsumed by active clause " <<
                                    tmpResult << std::endl;
                                });
                continue;
            }
            if (f.shortener && !f.loopSearch)
            {
                // No active clause subsumes the shorter clause either: it
                // would subsume this one
                current = f.shortener->shorten(current,
#ifdef COLLECT_STAT
                        ourStatistics.getNumberOfResolvents()
#else
                        0
#endif //COLLECT_STAT
                        );
                if (current->size() == 0)
                {
                    logContradiction(current, f.loopSearch);
                    return std::make_pair(true, true);
                }
            }
#ifdef DEBUG
            // A clause deleted by backward subsumption must have been
            // rejected by forward subsumption (see stl_tim.h).
            Assert(myDeletedArchive.empty() ||
                    !myDeletedArchive.count(archiveKey(current)),
                    "forward subsumption admitted a clause deleted by "
                    "backward subsumption");
#endif // DEBUG
            // else
            // A new clause enters the active set: the clause set has
            // changed, even if no resolvent survives below.
            anythingNew = true;
            if (Proofs::Log::current)
            {
                // only a clause that gets here can become a parent
                if (f.loopSearch)
                    Proofs::Log::current->activatedInLoop(current);
                else
                    Proofs::Log::current->add(current);
            }
            // simplifying Active by current..
#ifdef DEBUG
            std::vector<PClause> deleted;
            active.backwardSubsumption(current, ourStatistics, &deleted);
            for (std::vector<PClause>::const_iterator d = deleted.begin();
                    d != deleted.end();
                    ++d)
            {
                myDeletedArchive.insert(archiveKey(*d));
            }
#else
            active.backwardSubsumption(current, ourStatistics);
#endif // DEBUG
            // adding to active..
            active.push_back(current);
            // generating of new clauses...
            newlist.clear();
            active.resolve(current, newlist);
            myLimitedResolvents += newlist.size();

            bool hasEmptyClause = false;
            for (size_t p = 0; p < newlist.size(); ++p)
            {
                if (newlist[p].size() == 0)
                {
                    hasEmptyClause = true;
                    break;
                }
            }

            // Inner simplification: a new clause is redundant if another
            // remaining new clause subsumes it. Each candidate pair is
            // first filtered by size and by the signatures.
            const bool useInnerScan = (newlist.size() > 1) && (!hasEmptyClause);
            innerCandidates.clear();
            if (useInnerScan)
            {
                for (size_t p = 0; p < newlist.size(); ++p)
                {
                    innerCandidates.push_back(InnerCandidate{
                            signatureOf(newlist[p]), newlist[p].size()});
                }
            }
            // a clause was deleted that the ordinary left-hand-side check
            // would have kept
            bool relevantDeletion = false;
            bool emptyKept = false;
            for (size_t p = 0; p < newlist.size(); ++p)
            {
                const LiteralRange clause = newlist[p];
                SignalHandling::processPending();
#ifdef COLLECT_STAT
                ourStatistics.addResolvents(1);
                if((clause.size() !=0) && (clause.getLeadingLiteral().getAttribute() == PropositionalProver::universal_attr))
                {
                    ourStatistics.addUniversalResolvents(1);
                }
#endif //COLLECT_STAT
                bool redundand = false;
                if (relevantPrune && trueAtRelevantStates(clause,
                            myRelevantLiterals[0], myRelevantLiterals[1]))
                {
                    // Relevant loop search for l with w = w_l: only what
                    // the clause set says at relevant states (w and not
                    // l) matters (loopsearch.h). A clause with w or
                    // not l in its current part, that is, with not w or l
                    // on its left-hand side, is true at every relevant
                    // state whatever follows: it is deleted, like a
                    // clause that fails the left-hand-side check.
#ifdef COLLECT_STAT
                    ourStatistics.addForwardSubsumptions(1);
#endif //COLLECT_STAT
                    ++myRelevantStatistics.deleted;
                    ++myRelevantStatistics.deletedByGoal;
                    relevantDeletion = true;
                    redundand = true;
                }
                // inner simplification of new clauses...
                else if (clause.size() == 0)
                {
                    if (emptyKept)
                    {
#ifdef COLLECT_STAT
                        ourStatistics.addIndividualSubsumptions(1);
#endif //COLLECT_STAT
                        redundand = true;
                    }
                    else
                    {
                        emptyKept = true;
                    }
                }
                else if (hasEmptyClause)
                {
#ifdef COLLECT_STAT
                    ourStatistics.addIndividualSubsumptions(1);
#endif //COLLECT_STAT
                    redundand = true;
                }
                else if (useInnerScan)
                {
                    const InnerCandidate self = innerCandidates[p];
                    for (size_t c = 0; c < innerCandidates.size(); ++c)
                    {
                        if ((innerCandidates[c].signature & ~self.signature) ||
                                (innerCandidates[c].size > self.size) ||
                                (c == p))
                        {
                            continue;
                        }
                        if (subsumes(newlist[c], clause))
                        {
#ifdef COLLECT_STAT
                            ourStatistics.addIndividualSubsumptions(1);
#endif //COLLECT_STAT
                            redundand = true;
                            break;
                        }
                    }
                }

                if (!redundand)
                {
                    // simplification of new clauses by active
                    tmpResult = active.forwardSubsumption(clause);
                    if(tmpResult)
                    {
#ifdef COLLECT_STAT
                        ourStatistics.addForwardSubsumptions(1);
#endif //COLLECT_STAT
                        redundand = true;
                        TRACE(resolutionModule, {
                                std::cerr << "Clause ";
                                current->dump(std::cerr); 
                                std::cerr << " is subsumed by active clause " <<
                                    tmpResult << std::endl;
                                });
                    }
                    else
                    {
                        tmpResult = passive.forwardSubsumption(clause);
                        if(tmpResult)
                        {
#ifdef COLLECT_STAT
                            ourStatistics.addForwardSubsumptions(1);
#endif //COLLECT_STAT
                            redundand = true;
                            TRACE(resolutionModule, {
                                    std::cerr << "Clause ";
                                    current->dump(std::cerr); 
                                    std::cerr << " is subsumed by passive clause " <<
                                        tmpResult << std::endl;
                                    });
                        }
                        else if (myCurrentState)
                        {
                            // Loop search. The main clause set is fixed
                            // and resolution only adds literals to
                            // left-hand sides, so testing each new clause
                            // once is enough.
                            if (relevantPrune)
                            {
                                // The relevant left-hand-side check: a
                                // universal clause of the main clause set
                                // is included in the current part
                                // together with not w and l, so the
                                // left-hand side is false at every
                                // relevant state. This contains the
                                // ordinary check. A clause with an empty
                                // current part is kept: LoopList::search
                                // has checked that not w or l is not
                                // subsumed.
                                const Clause::const_iterator now =
                                    currentPartBegin(clause);
                                bool byGoal = false;
                                tmpResult = (now == clause.end()) ? 0
                                    : holdsOnRelevantStates(now, clause.end(),
                                            &byGoal);
                                if (tmpResult && byGoal)
                                {
                                    // the universal clause found has
                                    // not w or l
                                    ++myRelevantStatistics.deleted;
                                    relevantDeletion = true;
                                }
                            }
                            else
                            {
                                tmpResult =
                                    myCurrentState->contradictsLeftHandSide(clause);
                            }
                            if(tmpResult)
                            {
#ifdef COLLECT_STAT
                                ourStatistics.addForwardSubsumptions(1);
#endif //COLLECT_STAT
                                redundand = true;
                            }
                        }
                    }
                }

                if (redundand)
                {
                    newlist.markDeleted(p);
                    if (useInnerScan)
                    {
                        innerCandidates[p] = InnerCandidate{
                            ~Signature(0), std::numeric_limits<size_t>::max()};
                    }
                }
            }
            if (relevantDeletion && !myRelevantScanned)
            {
                // The clause set is shared by all eventualities, so the
                // step clauses of the main clause set that are inactive
                // at every relevant state of this one are still in it,
                // and their resolvents are all deleted as above. Looking
                // for these clauses takes one test per active clause, so
                // it is done only when the search has deleted a quarter
                // as many clauses as there are active ones: then the
                // deletions have cost about as much as the look.
                // (Looking at the start of every search doubled the run
                // time where there are many eventualities and nothing to
                // delete; looking at the first deletion cost a third of
                // the loop-search time on the trp family.) LoopList takes
                // the clauses out again at the start of each later
                // iteration (removeRelevantDead).
                if (myRelevantScanAfter == 0)
                {
                    myRelevantScanAfter = myRelevantStatistics.deleted
                        + active.size() / 4;
                }
                if (myRelevantStatistics.deleted >= myRelevantScanAfter)
                {
                    myRelevantScanned = true;
                    myRelevantDead = relevantDeadClauses();
                    removeRelevantDead();
                }
            }
            // put what rests into passive
            bool success = false; //is empty clause generated?
            PClause contradiction; // the first one
            for (size_t p = 0; p < newlist.size(); ++p)
            {
                if (newlist.isDeleted(p))
                {
                    continue;
                }
                const PClause clause(newlist.makeClause(p));
                SignalHandling::processPending();
                // only if we put anything new into passive, 
                // we consider that something new was generated
                anythingNew = true;
                if (clause->size() == 0)
                    success = true;
                // Active is not simplified by the new clauses here: that
                // was tried, and it works reasonably well without.
                if (((!success) && (f.useFSR)) && (!f.loopSearch))
                {
                    // SimplifyByFS: a literal goes if an active clause
                    // subsumes the clause with this literal negated.
                    // (The order of literals does not depend on the sign.)
                    for(Clause::iterator tCi = clause->begin();
                            tCi != clause->end(); )
                    { 
                        SignalHandling::processPending();
                        tCi->negate();
                        tmpResult = active.forwardSubsumption(*clause);
                        // changing it back
                        tCi->negate();
                        if(tmpResult)
                        {
TRACE(FSRModule, {
                                    std::cerr << "clause ";
                                    clause->dump(std::cerr);
                                    std::cerr << " simplified by FSR(" << tmpResult <<") to " ;
});
                            tCi = clause->erase(tCi);
                            clause->addReduction(tmpResult);
                            if (clause->size() == 0)
                                success = true;
TRACE(FSRModule, {
                                    clause->dump(std::cerr);
                                    std::cerr << std::endl;
});
#ifdef COLLECT_STAT
                            ourStatistics.addFSR(1);
#endif //COLLECT_STAT
                        }
                        else
                        {
                            ++tCi;
                        }
                    }
                }

                if (clause->size() == 0 && !contradiction)
                {
                    contradiction = clause;
                }
                passive.push_back(clause); // still, we do not want to loos
                                           // the generated clauses (might
                                           // be useful)
            }
            if (success)
            {
                logContradiction(contradiction, f.loopSearch);
                // it is always the case: if empty clause is here, it's a 
                // new information
                return std::make_pair(true, true);
            }
        } // while(passive.size())
        return std::make_pair(false, anythingNew); // passive is empty, 
                                                   // empty clause not derived
    }
    
    std::ostream& ClauseSet::dump(std::ostream& os) const    
    {
        os << "order(" ;
        Proposition::const_iterator i = Proposition::begin();
        os << *i++;
        for(; i != Proposition::end(); ++i)
        {
            os << ", " << *i;
        }
        os << ")." << std::endl;
        get_first().dump(os);
        get_second().dump(os);
        return os;
    }

    Statistics ClauseSet::ourStatistics;
}
