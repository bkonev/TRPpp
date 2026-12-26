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
#ifndef __STL_TIM_H__    
#define __STL_TIM_H__    

#include <iostream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include "misc/compound_container.h"
#include "proposition.h"
#include "literal.h"
#include "literallist.h"
#include "clause.h"
#include "clauseset.h"
#include "infer.h"
#include "timstat.h"


namespace PropositionalProver
{
    // Puts shorter clauses in the place of derived ones (--shorten): see
    // loop_search/shortening.h
    class Shortener
    {
    public:
        virtual ~Shortener() = default;

        // The clause, which is about to become active, or a clause with some
        // of its literals that holds in every model of the clause set and
        // subsumes it. It can be the empty clause. resolvents: how many there
        // have been so far
        virtual PClause
        shorten(const PClause& clause, unsigned long resolvents) = 0;
    };

    class ClauseSet : public compound_container<Active, Passive>
    {
    public:
        // counters of the pruning of relevant loop search in saturate()
        // (see setRelevantGoal), since the program started
        struct RelevantStatistics
        {
            // new clauses deleted because of not w or l (the
            // left-hand-side check would have kept them, unless another
            // universal clause contradicts the left-hand side as well)
            unsigned long deleted = 0;
            unsigned long deletedByGoal = 0;   // of these: w or not l on the left
            // active step clauses taken out, summed over iterations
            unsigned long leftOut = 0;
        };
    private:
        static Statistics ourStatistics;

        // In loop search: the active clauses of the main clause set (see
        // setCurrentState), otherwise 0.
        const Active* myCurrentState = 0;

        // Relevant loop search, see setRelevantGoal
        // w and l, or empty. (Not two Literal members: the default
        // constructor of Literal makes a proposition.)
        std::vector<Literal> myRelevantLiterals;
        bool myRelevantPrune = false;
        // relevantDeadClauses has been called for this goal; its result
        bool myRelevantScanned = false;
        // the value of myRelevantStatistics.deleted from which it is
        // called (0: not yet decided)
        unsigned long myRelevantScanAfter = 0;
        std::vector<PClause> myRelevantDead;
        mutable std::vector<Literal> myRelevantBuffer;
        RelevantStatistics myRelevantStatistics;

        // Progress and the archive of deleted clauses (fix F2 of
        // doc/pdr/TRP_PDR_hybrid_proofs.tex).
        //
        // saturate() reports progress (result.second) whenever a clause
        // enters the active set. Reporting progress only for surviving
        // resolvents is wrong: a loop conclusion can enter the active
        // set without producing any, and the prover then answers
        // "Satisfiable" using loop searches made on the old clause set
        // (see doc/pdr/counterexamples/wrong_sat_{1,2}.in).
        //
        // For termination, a clause must never re-enter the active set.
        // A clause identical to an active one, or subsumed by one, is
        // rejected by forward subsumption. A clause deleted by backward
        // subsumption always has an active subsumer (backward deletion
        // is the only way a clause leaves the active set, and the
        // subsumption relation it uses is transitive), so forward
        // subsumption rejects it too, provided forward subsumption
        // detects every case that backward subsumption deletes.
        //
        // Debug builds check this: every clause deleted by backward
        // subsumption is recorded, keyed by its literals (proposition,
        // sign, attribute type), and an assertion fails if a recorded
        // clause is about to enter the active set again.
#ifdef DEBUG
        std::unordered_set<std::string> myDeletedArchive;

        static std::string
        archiveKey(const PClause& clause);
#endif // DEBUG
        // see setResolventLimit
        unsigned long myResolventLimit = 0;
        unsigned long myLimitedResolvents = 0;
        bool myStopped = false;
    public:
        // this is a way to say to the inference machine what and how to do
        struct Flags
        { 
            // by default, no Forward Subsumption Resolution, normal mode
            Flags()
            : useFSR(false), loopSearch(false)
            { }
            bool useFSR;
            bool loopSearch;
            Shortener* shortener = 0;   // or none; not in loop search
        };
        static PClause 
        make_clause(const LiteralList& ll, const Provenance& provenance)
        {
            return PClause(Clause::make(SortedLiteralList(ll), provenance));
        }
        // Makes saturate() delete step clauses P => next D such that a
        // universal clause of clauseSet contradicts P. clauseSet is not
        // copied: it must not change or be destroyed while this clause
        // set, or a copy of it, is being saturated.
        void
        setCurrentState(const ClauseSet& clauseSet)
        {
            myCurrentState = &clauseSet.get_first();
        }
        // Changes whenever an active clause is added or removed
        unsigned long
        getVersion() const { return get_first().getVersion(); }

        // ---------------------------------------------------------------
        // Relevant loop search (--relevant-loops; the argument is in
        // loop_search/loopsearch.h).
        //
        // During a loop search for the eventuality literal l with waiting
        // literal w = w_l, a state of the main clause set is relevant if
        // it satisfies w and not l. setRelevantGoal names w and l for the
        // tests below; with prune, the loop-mode saturate() also deletes
        // every new clause whose left-hand side is false at every
        // relevant state, as far as holdsOnRelevantStates shows (this
        // contains the left-hand-side check), and, once that has
        // deleted enough clauses that the left-hand-side check would
        // have kept, takes the active clauses with such a left-hand
        // side out (removeRelevantDead). This needs setCurrentState.
        // clearRelevantGoal ends it.
        //
        // The literals not w and l, which are false at every relevant
        // state, are not removed from left-hand sides, although that
        // would be correct: a clause without them is no longer subsumed
        // by the clauses of the main clause set that have them, and on
        // the one benchmark where it made a difference the loop search
        // made 6% more resolvents (doc/hybrid_ideas/results_relevant_loops.md).
        void
        setRelevantGoal(const Literal& waiting, const Literal& goal, bool prune)
        {
            myRelevantLiterals.clear();
            myRelevantLiterals.push_back(waiting);
            myRelevantLiterals.push_back(goal);
            myRelevantPrune = prune;
            myRelevantScanned = false;
            myRelevantScanAfter = 0;
            myRelevantDead.clear();
        }

        void
        clearRelevantGoal()
        {
            myRelevantLiterals.clear();
            myRelevantPrune = false;
            myRelevantScanned = false;
            myRelevantScanAfter = 0;
            myRelevantDead.clear();
        }

        // The literals of the range are current-state literals (a loop
        // candidate, or the current part of a step clause, which is the
        // negation of its left-hand side). Returns a number other than 0
        // if their disjunction is shown to hold at every relevant state:
        // it contains w or not l (allOnes), or a universal clause of the
        // main clause set is included in it together with not w and l
        // (the number of that clause). In the second case the clause
        // "not w or l or range" is subsumed in the main clause set. 0
        // means that neither is the case, not that a relevant state
        // falsifies the range. If byGoal is given, *byGoal says whether
        // w, l or their negations were used: the result is allOnes, or
        // the universal clause found has not w or l. (Another universal
        // clause without them may be included in the range all the
        // same.)
        static const clauseid_t allOnes = static_cast<clauseid_t>(-1);
        clauseid_t
        holdsOnRelevantStates(Clause::const_iterator begin,
                Clause::const_iterator end, bool* byGoal = 0) const;

        // With a goal set: the active clauses with a current part that
        // holds at every relevant state by the test above (in a clause
        // set for loop search: the step clauses of the main clause set
        // that are inactive at every relevant state).
        std::vector<PClause>
        relevantDeadClauses() const;

        // Removes from the active clauses those that the loop-mode
        // saturate() has found by relevantDeadClauses since
        // setRelevantGoal (none before it has deleted enough clauses
        // that the left-hand-side check would have kept). rollback()
        // puts them back, so this is called at the start of each
        // iteration of a loop search.
        void
        removeRelevantDead()
        {
            for (std::vector<PClause>::const_iterator c = myRelevantDead.begin();
                    c != myRelevantDead.end(); ++c)
            {
                get_first().remove(*c);
            }
            myRelevantStatistics.leftOut += myRelevantDead.size();
        }

        // the same for a clause without step_next literals
        clauseid_t
        holdsOnRelevantStates(const PClause& c) const
        {
            return holdsOnRelevantStates(c->begin(), c->end());
        }

        const RelevantStatistics&
        getRelevantStatistics() const { return myRelevantStatistics; }

        // rollback() undoes all changes made since startRecording(), when
        // there must be no passive clauses (see Active).
        void
        startRecording()
        {
            Assert(get_second().empty(), "ClauseSet: passive clauses left");
            get_first().startRecording();
        }

        void
        rollback()
        {
            get_first().rollback();
            get_second().clear(); // not empty after a contradiction
#ifdef DEBUG
            myDeletedArchive.clear();
#endif // DEBUG
        }

        // saturate the set of clauses..
        std::pair<bool, bool>
        saturate(const Flags& f = Flags());

        // From now on, saturate() ends early when it has generated this
        // many resolvents since this call (0: no limit); isStopped() then
        // tells. The clauses that are left stay passive: the next call goes
        // on with them, unless the clause set is rolled back.
        void
        setResolventLimit(unsigned long limit)
        {
            myResolventLimit = limit;
            myLimitedResolvents = 0;
            myStopped = false;
        }

        bool
        isStopped() const { return myStopped; }

        // the resolvents since then
        unsigned long
        getLimitedResolvents() const { return myLimitedResolvents; }

        // this limit instead, if it is less
        void
        lowerResolventLimit(unsigned long limit)
        {
            if (myResolventLimit == 0 || limit < myResolventLimit)
                myResolventLimit = limit;
        }
        // For a proof, after a saturation was stopped: the clauses that are
        // left are known to the SAT solvers already
        void
        logPassive() const;

        // dump kept information
        std::ostream& dump(std::ostream& os) const;

        const Statistics&
        getStatistics() const
        {
            return ourStatistics;
        }
    }; // class ClauseSet
} // namespace PropositionalProver
#endif // __STL_TIM_H__    
