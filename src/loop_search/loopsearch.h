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
#ifndef __LOOPSEARCH_H__
#define __LOOPSEARCH_H__

#include "prover/profile.h"
#include <vector>
#include <utility>
#include <iostream>
//#include <map>
#include "trim/trim.h"
#include "config.h"
#include "modules.h"
#include "misc/tracer.h"
#include "misc/assert.h"
#include "interrupthandler.h"
#include "getopt/options.h"
#include "temporal_resolution/waitingliteral.h"
#include "proof/log.h"

namespace TemporalProver
{
    using namespace TRIMs;

    // this class implements loop search. 
    // When created, the object grabs into internal data structures
    // the clause set and the eventuality literal. 
    // The actual loop search is implemented by search method.
    //
    // RELEVANT LOOP SEARCH (--relevant-loops=candidates or lhs)
    //
    // Notation of doc/pdr/TRP_PDR_hybrid_proofs.tex: A is the main clause
    // set, W its states (the valuations that satisfy its universal
    // clauses), Post(u) the successors of u, l the eventuality literal,
    // w = w_l its waiting literal. The search computes lists L_k of
    // candidates; Z_k is the set of states of W that falsify some clause
    // of L_k, Z_0 = W, and without the option Z_(k+1) = f(Z_k) with
    //     f(Z) = { u in W : Post(u) is inside Z and not l }
    // (Theorem "Loop search"). Its greatest fixpoint H is the set of
    // states from which l is never reached.
    //
    // A state u of W is relevant if u |= w and not l; Rel is the set of
    // relevant states. By the Relevance theorem (Section 6) the prover
    // needs to know only Rel and H together: if no relevant state is in
    // H, the model construction works for l, and the single conclusion
    // "not w or l or C" of a loop clause C says something only at
    // relevant states. The option therefore computes Y_k = Rel and Z_k
    // only, in two ways.
    //
    // (a) candidates. A candidate C is dropped if not w or l or C is a
    //     tautology or is subsumed by a universal clause of A
    //     (ClauseSet::holdsOnRelevantStates): then C holds at every
    //     relevant state. If no candidate is left, the answer is "no
    //     loop". The hypotheses of the next iteration and the stopping
    //     test use the list that is left.
    // (b) lhs. Also, inside the loop-mode saturation, a new clause whose
    //     current part holds at every relevant state by the same test is
    //     deleted (this contains the left-hand-side check; see
    //     ClauseSet::setRelevantGoal). Every candidate is then tested
    //     when it is derived, so (a) finds nothing more to drop. Once
    //     enough clauses have been deleted in this way, the step
    //     clauses of A that fail the test are taken out of the search
    //     as well, as getForLoop leaves out those that fail the
    //     left-hand-side check.
    //
    // Why this is correct. Write L'_k for the lists with the option and
    // Y'_k for the relevant states that falsify some clause of L'_k.
    //
    // 1. The relevant part of an iterate depends only on the relevant
    //    part of the one before. A contains the augmentation clause
    //    not w or next(l or w), or a clause that subsumes it. So for a
    //    relevant u every successor satisfies l or is relevant, and
    //    u is in f(Z) iff Post(u) is inside (Rel and Z) and not l.
    //    Hence Y_(k+1) = g(Y_k) with g(Y) = Rel and f(Y).
    // 2. Y'_k = Y_k, by induction on k. The proofs of the restriction
    //    lemma (loop mode) and of the lemma on the left-hand-side check
    //    are for one fixed state u of W at a time, and use of u only
    //    that the clauses deleted or left out have a current part that
    //    is true at u, and that this property is closed under adding
    //    literals. For a relevant u both hold for the clauses of (b).
    //    The hypothesis next(C or l) of a dropped C would be true at
    //    every successor of u (step 1), so leaving it out changes
    //    nothing at u. So the candidates false at a relevant u are those
    //    of the full search, up to candidates that are true at u, and a
    //    dropped candidate is true at every relevant state.
    // 3. Answer "no loop" (no candidate left, or no relevant state at
    //    all): Y_(k+1) is empty and contains Rel and H, so no relevant
    //    state is in H. This is what the Satisfiable answer needs
    //    (Relevance theorem, part 1), with or without a loop elsewhere.
    // 4. Answer "loop L'_(k+1)" (every clause of L'_k is subsumed by one
    //    of L'_(k+1)). Every clause derived is still a consequence of
    //    the step clauses and the hypotheses that are left, so with Z'_k
    //    for the states of W that falsify some clause of L'_k,
    //    Z'_(k+1) is inside f(Z'_k); the test gives Z'_k inside
    //    Z'_(k+1), so Z'_(k+1) is inside f(Z'_(k+1)) and hence inside H:
    //    the list is a loop in Dixon's sense, a smaller one than the
    //    full search returns, and all the usual conclusions are sound.
    //    Its relevant part Y'_(k+1) contains Rel and H (steps 1, 2), so
    //    nothing relevant is lost. (The pair alone is refused all the
    //    same: step 6 needs the single conclusion.)
    // 5. "Loop in true" (the saturation gives the empty clause): every
    //    relevant state is in the next iterate, the conclusion is
    //    not w or l. search() has checked that this clause is not
    //    subsumed already; if it is, there is no relevant state.
    // 6. Progress. A returned C has passed the test, so not w or l or C
    //    is not subsumed by a universal clause of A: a search that
    //    returns a loop always adds a clause (the debug build checks
    //    this in Prover::search). In a quiet round every search has
    //    answered "no loop", and step 3 applies to every eventuality.
    // 7. Termination, with or without the option: the minimal candidates
    //    of an iteration depend only on A, l and the states that the
    //    hypotheses describe, so these states decrease, and one
    //    iteration after they are stable the syntactic stopping test
    //    fires (doc/hybrid_ideas/review_completeness.md, Theorem 8; it
    //    closes point F1 of the document).
    // Nothing is kept between searches, so nothing depends on how A
    // grows. The refutations are unchanged in kind: every clause added
    // to A is a loop conclusion of a certificate.
    //
    template<typename ClauseSet>
    class LoopList : private std::vector<typename ClauseSet::UClause>
    {
    public:
        typedef std::vector<typename ClauseSet::UClause> _Base;
        typedef typename ClauseSet::Literal Literal;
        typedef typename ClauseSet::Provenance Provenance;
        typedef typename _Base::iterator iterator;
        typedef typename _Base::const_iterator const_iterator;
        // Note
        // I tried this data structure to keep found loops and to 
        // return false in case when the recently found loop and the 
        // kept loop coiside. However, it turned out that it does not
        // pay of.
        //
        //typedef std::map<Literal, _Base> Loops;
        // End of note

        // The first argument holds the clauses needed for loop search (see
        // ClauseSet::getForLoop). It is changed during the search and
        // restored afterwards.
        LoopList(ClauseSet&, const Literal&, const TRPPPOptions& );

        // returns true, if a loop was found. The search stops after this
        // many resolvents (0: no limit): then the result is false and
        // wasStopped() is true, and another call goes on from the last
        // complete iteration, if the clause set is still the same
        bool 
        search(unsigned long limit = 0);

        bool
        wasStopped() const
        {
            return myStopped;
        }

        // true, if loop was found (thus, it is possible to check later)
        bool 
        loopFound() const
        {
            return myLoopFound;
        }

        // The output is taken through the following functions.
        // If loop search was successful, one can use iterator in order
        // to find all the clauses forming the loop one by one
        // E.g. for(const_iterator i = loop.begin(); i != loop.end(), ++i)
        // {
        //   ....
        // }
        //
        // in this case, i will point to a clause.
        
        // loop begins
        const_iterator
        begin() const
        {
            // this is allowed if a loop was found. Note that 
            // release version of the program does not include this
            // test.
            Assert(loopFound(), "Attempt to get loop wich is not found");
            return internal_begin();
        }

        // loop ends
        const_iterator
        end() const
        {
            // this is allowed if a loop was found. Note that 
            // release version of the program does not include this
            // test.
            Assert(loopFound(), "Attempt to get loop wich is not found");
            return internal_end();
        }

        // used internally in order to put clauses into it
        void
        push_back(typename ClauseSet::UClause uclause)
        {
            return _Base::push_back(uclause);
        }
    private:
        // internal data structures
        ClauseSet& myClauseSet;
        Literal myLiteral;
        bool myLoopFound;
        bool myStopped = false;
        TRPPPOptions myOptions;

        // deactivated
        // static Loops ourLoops;
        


        // this procedure actually searches for a loop
        bool 
        inferenceBFS();

        // --relevant-loops: counts the candidates in the list that hold
        // at every relevant state and, if drop, removes them from it
        void
        relevantCandidates(_Base& candidates, bool drop);

        // for the proof (--proof): the loop in this list has been found
        void
        logLoop() const
        {
            if (!Proofs::Log::current)
            {
                return;
            }
            std::vector<Proofs::PClause> members;
            for (const_iterator i = internal_begin(); i != internal_end(); ++i)
            {
                members.push_back(i->getInternalRep());
            }
            Proofs::Log::current->loopFound(Proofs::toLit(myLiteral), members);
        }

        // this search has had an iteration with no relevant candidate
        bool myRelevantStop = false;

        // these functions look ugly, but I suppose this is the
        // safest way of preventing begin/end to be called in the case
        // when assertion is "on" and myLoopFound == false
        // as this functions are private, they cannot be used from
        // outside of the class
        const_iterator 
        internal_begin() const { return _Base::begin(); }

        const_iterator
        internal_end() const { return _Base::end(); }
    };
    // IMPLEMENTATION
    template<typename ClauseSet> 
    LoopList<ClauseSet>::LoopList(
            ClauseSet& clauseSet,
            const Literal& literal, const TRPPPOptions& options)
    : myClauseSet(clauseSet), myLiteral(literal), myLoopFound(false),
      myOptions(options)
    { }

    template<typename ClauseSet> 
    inline bool 
    LoopList<ClauseSet>::inferenceBFS()
    {
        // definitions
        typedef typename ClauseSet::LiteralList LiteralList;

        static LiteralList emptyLiteralList;
        if (!myStopped)
        {
            // initially, the list contains false (empty clause)
            this->push_back(ClauseSet::make_uclause(emptyLiteralList, Provenance::loopEmpty));
        }
        // otherwise it is the one of the iteration that was stopped
        myStopped = false;

//int loopSearchIterations = 0;

        // main loop
        while(true)
        {
            SignalHandling::processPending();
            Profiling::loopIteration();
                        TRACE(loopsearchModule, {
                                    std::cerr << "Next LoopSearch iteration" << std::endl;
                                });
//if(++loopSearchIterations == 2)
//{
//    setTrace(resolutionModule);
//    setTrace(FSRModule);
//}
            // Each iteration starts from the same clauses: the changes made
            // below are undone at its end.
            myClauseSet.startRecording();
            if (Proofs::Log::current)
            {
                Proofs::Log::current->startIteration();
            }
            // --relevant-loops=lhs: without the step clauses that an
            // earlier iteration has found to be inactive at every
            // relevant state (rollback restores them)
            myClauseSet.removeRelevantDead();
            typename _Base::const_iterator iend = this->internal_end();

            // adding myLiteral to each clause from the list clauseList,
            for (typename _Base::const_iterator i = this->internal_begin();
                    i != iend;
                    i++)
            {
                SignalHandling::processPending();
                LiteralList literalList(i->begin(), i->end());
                literalList.push_back(myLiteral);
                // making the result a step clause and putting it into the
                // clause set
                typename ClauseSet::SClause tmpClause =
                    ClauseSet::make_sclause(emptyLiteralList, literalList,
                            Provenance(Provenance::loopCandidate, i->getId()));
                myClauseSet.push_back(tmpClause);
            }
            // recall: mode is loopSearch
            if (myClauseSet.saturate(myOptions).first)
            {
                myClauseSet.rollback();
                // empty loop
                this->clear(); 
                logLoop();
                return true;
            }

            if (myClauseSet.isStopped())
            {
                myClauseSet.rollback();
                myStopped = true;
                return false;
            }

            // extract clauses of the form ...=>next(False), i.e.
            // with empty 'step_next' part
            _Base newClauseList(myClauseSet.getLoopCandidate());
            myClauseSet.rollback();
            if (myOptions.getRelevantLoops() != RelevantLoops::off)
            {
                // step (a) of the comment at the top: with nothing left,
                // the test below answers "no loop"
                relevantCandidates(newClauseList,
                        myOptions.getRelevantLoops() != RelevantLoops::count);
            }
            // 
                                    TRACE(loopsearchModule, {
                                            std::cerr << "Loop candidate: ";
                                            for (typename _Base::const_iterator ixi = newClauseList.begin(); ixi != newClauseList.end(); ++ixi) 
                                            {
                                                std::cerr << "  ";
                                                ixi->getInternalRep()->dump(std::cerr);
                                                std::cerr << std::endl;
                                            }
                                            std::cerr << std::endl;
                                            });
            // 
            if (newClauseList.size() == 0)
            {
                // no loop
                this->clear();
                return false;
            }
            // subsumption check
            // I need these constants because newClauseList{Begin,End} must
            // be constant iterators. 
            typename _Base::const_iterator newClauseListBegin = newClauseList.begin();
            typename _Base::const_iterator newClauseListEnd = newClauseList.end();
            if (ClauseSet::subsumesOrEqual(newClauseListBegin,
                        newClauseListEnd, this->internal_begin(), this->internal_end()))
            {
                // although this is not needed (any of the lists form 
                // a loop, I get the new one for compatibility reasons)
                this->clear();
                //std::copy(newClauseList.begin(), newClauseList.end(), std::back_inserter(*this));

                for (typename _Base::const_iterator ixi = newClauseList.begin(); ixi != newClauseList.end(); ++ixi) 
                {
                    this->_Base::push_back(*ixi);
                }
                logLoop();
                return true;
            }
            // else 
            // copying newClauseList into *this
            this->clear();
            //std::copy(newClauseList.begin(), newClauseList.end(), std::back_inserter(*this));
            for (typename _Base::const_iterator ixi = newClauseList.begin(); ixi != newClauseList.end(); ++ixi) 
            {
                this->_Base::push_back(*ixi);
            }
        }
        
    }

    template<typename ClauseSet> 
    void
    LoopList<ClauseSet>::relevantCandidates(_Base& candidates, bool drop)
    {
        if (candidates.empty())
        {
            return;
        }
        Profiling::Counters& counters = Profiling::counters();
        _Base kept;
        for (typename _Base::const_iterator c = candidates.begin();
                c != candidates.end(); ++c)
        {
            // one index walk per candidate: the time limit must be able
            // to end this
            SignalHandling::processPending();
            ++counters.relevantCandidates;
            if (myClauseSet.holdsOnRelevantStates(c->getInternalRep()))
            {
                ++counters.relevantDropped;
            }
            else
            {
                kept.push_back(*c);
            }
        }
        // with lhs, the saturation has deleted these candidates already
        Assert((myOptions.getRelevantLoops() != RelevantLoops::lhs)
                || (kept.size() == candidates.size()),
                "relevant loop search: the saturation kept a candidate "
                "that holds at every relevant state");
        if (kept.empty())
        {
            ++counters.relevantEmptyIterations;
            if (!myRelevantStop)
            {
                myRelevantStop = true;
                ++counters.relevantStopped;
            }
        }
        if (drop)
        {
            candidates.swap(kept);
        }
    }

    template<typename ClauseSet>
    bool
    LoopList<ClauseSet>::search(unsigned long limit)
    {
        const RelevantLoops relevant = myOptions.getRelevantLoops();
        // Tells the clause set w_l and l for the duration of the search.
        struct RelevantGoal
        {
            ClauseSet& clauseSet;
            const bool set;
            typename ClauseSet::RelevantStatistics before;
            RelevantGoal(ClauseSet& c, const Literal& l, RelevantLoops level)
            : clauseSet(c), set(level != RelevantLoops::off),
              before(c.getRelevantStatistics())
            {
                if (set)
                {
                    Profiling::counters().relevantLoops = true;
                    clauseSet.setRelevantGoal(
                            waitingLiteralOf<ClauseSet>(l), l,
                            level == RelevantLoops::lhs);
                }
            }
            ~RelevantGoal()
            {
                if (set)
                {
                    clauseSet.clearRelevantGoal();
                    const typename ClauseSet::RelevantStatistics&
                        after = clauseSet.getRelevantStatistics();
                    Profiling::Counters& counters = Profiling::counters();
                    counters.relevantDeleted += after.deleted - before.deleted;
                    counters.relevantBaseRemoved += after.leftOut - before.leftOut;
                }
            }
        } relevantGoal(myClauseSet, myLiteral, relevant);
        if (relevant != RelevantLoops::off)
        {
            // Is there a relevant state at all? If not w or l is subsumed
            // by a universal clause of the main clause set, there is
            // none, and the answer is "no loop" (step 3 of the comment at
            // the top).
            static const typename ClauseSet::LiteralList noLiterals;
            const typename ClauseSet::UClause empty =
                ClauseSet::make_uclause(noLiterals, Provenance::relevance);
            if (myClauseSet.holdsOnRelevantStates(empty.getInternalRep()))
            {
                ++Profiling::counters().relevantSkipped;
                if (relevant != RelevantLoops::count)
                {
                    this->clear();
                    myLoopFound = false;
                    return false;
                }
            }
        }
        // preparation to search..
        // saving the operation mode // TODO: mode should not be global
        typename ClauseSet::OperationMode saveMode = ClauseSet::getMode();
        ClauseSet::setMode(ClauseSet::loopSearch);
        // perform search
        myClauseSet.setResolventLimit(limit);
        myLoopFound = inferenceBFS();
        myClauseSet.setResolventLimit(0);
        // restoring operation mode
        ClauseSet::setMode(saveMode);

        /* this code is deactivated as it brings very little gain in 
         * case when there are redundand loops and causes quite some
         * slow down for the case when there are no redundand loops
         *
        // befoure we return the loop, we check whether we have already tried
        // it for the same literal and if so, whether we have found the 
        // same loop. In the later case, we return false
        Loops::const_iterator oldLoop = ourLoops.find(myLiteral);
        if(oldLoop != ourLoops.end()) // we already did something for this literal
        {
            //
            if ((ClauseSet::subsumesOrEqual(oldLoop->second.begin(),
                  oldLoop->second.end(), this->internal_begin(),
                  this->internal_end())) &&
                (ClauseSet::subsumesOrEqual(this->internal_begin(),
                  this->internal_end(), oldLoop->second.begin(),
                  oldLoop->second.end())))
            {
                this->clear();
                myLoopFound = false;
            }
        }
        if(myLoopFound)
        {
            // this means that the newly founded loop is valuable,
            // I have to keep it
            ourLoops[myLiteral] = *this;
        }
        */

        return myLoopFound;
    }

    /*
    // I do not know, whether this would work if I include 
    // this file from more than one place. For now it seems to be
    // OK, if a problem appears, it should be solved by other
    // template instantiation method.
    // 
    // Anyway, this is deactivated 
    // template<typename ClauseSet> typename LoopList<ClauseSet>::Loops LoopList<ClauseSet>::ourLoops; 
    */

} // namespace LoopSearchs
#endif // __LOOPSEARCH_H__
