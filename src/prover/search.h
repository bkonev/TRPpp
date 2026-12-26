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
#ifndef __SEARCH_H__
#define __SEARCH_H__

#include <functional>
#include <iostream>
#include <memory>
#include "trim/trim.h"
#include "temporal_resolution/temporalrule.h"
#include "temporal_resolution/classicalrule.h"
#include "loop_search/candidateloops.h"
#include "loop_search/framesearch.h"
#include "loop_search/literalloops.h"
#include "loop_search/shortening.h"
#include "temporal_resolution/inductionrule.h"
#include "temporal_resolution/countingrule.h"
//#include "temporal_resolution/DFKrule.h"
#include "temporalstat.h"
#include "profile.h"
#include "schedule.h"
#include "getopt/options.h"
#include "modules.h"
#include "interrupthandler.h"
#include "proof/log.h"
#include "proof/model.h"
#include "proof/writer.h"
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace TemporalProver
{

    // this class is instantiated with classes that implement
    // basic Clause operations (ClauseSet), loopsearch (LoopList), and
    // temporal resolution (TemporalRule)
    //
    template<typename ClauseSet, typename LoopList, typename TemporalRule>
    class Prover
    {
    public:
        // constructor: gets the clause set
        Prover(const ClauseSet&);
        // search for contradiction
        bool 
        search(const TRPPPOptions&);

        // used by outputStatistics
        const TemporalStatistics&
        getStatistics() const
        {
            return myStatistics;
        }

        // returns the kept clause set (used for e.g. output)
        const ClauseSet&
        getClauseSet() const
        {
            return myClauseSet;
        }

        // prints statistics
        void 
        outputStatistics(std::ostream& os) const
        {
            os << this->getClauseSet().getInternalStatistics();
            os << this->getStatistics();
#ifdef TRP_HAVE_CADICAL
            if (myFrameSearch)
            {
                myFrameSearch->outputStatistics(os);
            }
            if (myLiteralLoops && (myLiteralLoops->getStatistics().found
                        || myLiteralLoops->getStatistics().impossible))
            {
                myLiteralLoops->outputStatistics(os);
            }
            if (myCandidateLoops && (myCandidateLoops->getStatistics().found
                        || myCandidateLoops->getStatistics().shortened))
            {
                myCandidateLoops->outputStatistics(os);
            }
            if (myShortening && myShortening->getStatistics().shortened)
            {
                myShortening->outputStatistics(os);
            }
            if (myInduction)
            {
                myInduction->outputStatistics(os);
            }
            if (myInductionCandidates)
            {
                myInductionCandidates->outputStatistics(os);
            }
            if (myInductionAug)
            {
                myInductionAug->outputStatistics(os);
            }
            if (myCountingThread)
            {
                myCountingThread->outputStatistics(os);
            }
            if (myCountingEarly)
            {
                myCountingEarly->outputStatistics(os);
            }
            if (myCounting)
            {
                myCounting->outputStatistics(os);
            }
#endif
        }

        // ends the searches that run in threads of their own
        void
        stopThreads()
        {
#ifdef TRP_HAVE_CADICAL
            if (myCountingThread)
                myCountingThread->stop();
#endif
        }

        // the counting rule has answered, but its certificate
        // (--counting-certificate) could not be written
        bool
        isCertificateLost() const
        {
#ifdef TRP_HAVE_CADICAL
            return (myCountingEarly && myCountingEarly->getStatistics().certificateLost)
                || (myCounting && myCounting->getStatistics().certificateLost);
#else
            return false;
#endif
        }

        // To be called before search: what to do, in another thread, when a
        // search next to the prover finds a model. It has to find out
        // whether somebody else has answered; if not, it reports and
        // ends the program. how: a line for the user
        typedef std::function<void(const Proofs::Model& model, const std::string& how)> ModelFound;
        void
        setModelFound(const ModelFound& modelFound) { myModelFound = modelFound; }

        // prints the profiling counters (--profile)
        void
        outputProfile(std::ostream& os) const
        {
            Profiling::print(os, resolventsSoFar());
#ifdef TRP_HAVE_CADICAL
            if (myShortening)
            {
                os << "Profile: shortened-clauses "
                    << myShortening->getStatistics().shortened << std::endl;
            }
#endif
        }

    private:
        typedef typename ClauseSet::Provenance Provenance;

        unsigned long
        resolventsSoFar() const
        {
#ifdef COLLECT_STAT
            return myClauseSet.getInternalStatistics().getNumberOfResolvents();
#else
            return 0;
#endif
        }

        // private data structures: 
        // statistics
        TemporalStatistics myStatistics;
        ModelFound myModelFound;
        // set of clauses
        ClauseSet myClauseSet;
        // The clauses for loop search, made from version
        // myLoopSearchVersion of myClauseSet. They are the same for all
        // eventualities, so they are only made again after a change.
        std::unique_ptr<ClauseSet> myLoopSearchClauseSet;
        unsigned long myLoopSearchVersion = 0;
#ifdef TRP_HAVE_CADICAL
        // --loop-search=frames: the solver and the frames, kept for the
        // whole search
        std::unique_ptr<FrameSearch<ClauseSet>> myFrameSearch;
        // --literal-loops: the solver, kept for the whole search
        std::unique_ptr<LiteralLoops<ClauseSet>> myLiteralLoops;
        // --candidate-loops: the solver, kept for the whole search
        std::unique_ptr<CandidateLoops<ClauseSet>> myCandidateLoops;
        // --shorten: the solver, kept for the whole search
        std::unique_ptr<Shortening<ClauseSet>> myShortening;

        // --induction: the rule, kept for its statistics
        std::unique_ptr<InductionRule<ClauseSet>> myInduction;
        // --induction-candidates: the cheap application before the first
        // saturation
        std::unique_ptr<InductionRule<ClauseSet>> myInductionCandidates;
        // --induction-aug: the application after augmentation
        std::unique_ptr<InductionRule<ClauseSet>> myInductionAug;
        // --counting: the counting rule before the first saturation and
        // after augmentation, kept for their statistics
        std::unique_ptr<CountingRule<ClauseSet>> myCountingEarly;
        std::unique_ptr<CountingRule<ClauseSet>> myCounting;
        // --counting=thread: the counting rule next to this search
        std::unique_ptr<CountingThread<ClauseSet>> myCountingThread;
#endif
        // eventuality literals (proposition, sign) whose frame search ran
        // out of budget: breadth-first search for them from then on
        std::set<std::pair<long, bool>> myGoalsBFS;
        // the budget of relevant states for the next call of the frame
        // search: --frames-budget, halved (down to 10, or to the option if
        // that is less) whenever a call runs out of it, since goals of one problem tend to be alike
        unsigned long myFramesBudget = 0;
        // the eventuality a round of loop searches starts with (see
        // --select-by=RR)
        std::size_t myFirstEventuality = 0;
        // --loop-limit: how long the breadth-first searches may take, and
        // those that were stopped, by goal, to go on with. They are for
        // version myStoppedVersion of myClauseSet
        LoopSchedule mySchedule;
        std::map<std::size_t, std::unique_ptr<LoopList>> myStoppedSearches;
        unsigned long myStoppedVersion = 0;

        // Saturates the main clause set by step resolution (see
        // ClauseSet::saturate for the result)
        std::pair<bool, bool>
        saturate(const TRPPPOptions& options)
        {
#ifdef TRP_HAVE_CADICAL
            if (myShortening)
            {
                myShortening->sync(myClauseSet);
                myShortening->startSaturation(resolventsSoFar());
                return myClauseSet.saturate(options, myShortening.get());
            }
#endif
            return myClauseSet.saturate(options);
        }

        // --saturation-limit. A saturation of the main clause set makes the
        // loop searches complete, but most of what it derives after a loop
        // is needed neither for the next loop nor for the contradiction. So
        // it is stopped after some resolvents, and the loop searches go on
        // with the active clauses. These are consequences of the clause set,
        // so a loop found is a loop. When a round finds none, the saturation
        // is finished; if it activates a clause, another round follows.
        // So before the answer "Satisfiable" the clause set is saturated,
        // and all searches of the last round had the same active clauses.
        unsigned long mySaturationLimit = 0;    // 0: none
        bool mySaturationPending = false;

        // the same, but stopped after so many resolvents (0: no limit)
        std::pair<bool, bool>
        saturateWithin(unsigned long limit, const TRPPPOptions& options)
        {
            myClauseSet.setResolventLimit(limit);
            const std::pair<bool, bool> result = saturate(options);
            mySaturationPending = myClauseSet.isStopped();
            // It stops after resolvents only, so an active clause is new
            Assert(!mySaturationPending || result.second,
                    "a saturation was stopped before anything new");
            myClauseSet.setResolventLimit(0);
            if (mySaturationPending)
            {
                ++Profiling::counters().stoppedSaturations;
                myClauseSet.logPassive();
            }
            return result;
        }

        // The saturations before the first loop search have a larger limit
        std::pair<bool, bool>
        saturateFirst(const TRPPPOptions& options)
        {
            return saturateWithin(20 * mySaturationLimit, options);
        }

        // After a loop. The limit grows by a quarter whenever it is reached
        std::pair<bool, bool>
        saturateAfterLoop(const TRPPPOptions& options)
        {
            const std::pair<bool, bool> result = saturateWithin(mySaturationLimit, options);
            if (mySaturationPending)
                mySaturationLimit += mySaturationLimit / 4;
            return result;
        }

#ifdef TRP_HAVE_CADICAL
        // the counting rule's walk has found a model
        void
        answerWithModel(const CountingRule<ClauseSet>& rule) const
        {
            const Proofs::Model& model = rule.getModel();
            if (myModelFound)
                myModelFound(model, "Loop walk: model of length "
                        + std::to_string(model.states.size())
                        + ", loop from state " + std::to_string(model.loop));
        }

        // the counting rule has succeeded: the empty clause
        void
        concludeFromCounting(const CountingRule<ClauseSet>& rule)
        {
            const clauseid_t note = Provenance::addNote(rule.getInfo());
            if (Proofs::Log::current)
            {
                Proofs::Log::current->counting(note, rule.getProof());
            }
            myClauseSet.push_back(ClauseSet::make_uclause(
                        typename ClauseSet::LiteralList(), Provenance(Provenance::note, note)));
        }
#endif

        // For the proof: a loop found by a SAT solver, first the clauses
        // that conclusions are drawn from (the conclusions count on their
        // order), then all clauses of the loop. outside: literals that belong
        // to every one of these clauses
        void
        logLoop(const typename ClauseSet::Literal& l,
                const std::vector<typename ClauseSet::UClause>& used,
                const std::vector<std::vector<typename ClauseSet::Literal>>& all,
                const std::vector<typename ClauseSet::Literal>& outside =
                    std::vector<typename ClauseSet::Literal>())
        {
            if (!Proofs::Log::current)
            {
                return;
            }
            std::vector<std::vector<Proofs::Lit>> members;
            for (const typename ClauseSet::UClause& c : used)
            {
                members.push_back(Proofs::literalsOf(*c.getInternalRep()));
            }
            for (const std::vector<typename ClauseSet::Literal>& c : all)
            {
                members.push_back(std::vector<Proofs::Lit>());
                for (const typename ClauseSet::Literal& p : c)
                    members.back().push_back(Proofs::toLit(p));
            }
            for (std::vector<Proofs::Lit>& m : members)
            {
                for (const typename ClauseSet::Literal& p : outside)
                    m.push_back(Proofs::toLit(p));
            }
            Proofs::Log::current->frameLoopFound(Proofs::toLit(l), members);
        }

        // for logLoop: the loop is one in the states with the waiting literal
        // of l and without l only
        static std::vector<typename ClauseSet::Literal>
        outsideRelevantStates(const typename ClauseSet::Literal& l)
        {
            typename ClauseSet::Literal notW = TemporalRule::waitingLiteral(l);
            notW.negate();
            return {notW, l};
        }

#ifdef TRP_HAVE_CADICAL
        // The clauses of a loop for l made of single literals (LiteralLoops),
        // if there is one with a new conclusion
        std::vector<typename ClauseSet::UClause>
        findLiteralLoop(const typename ClauseSet::Literal& l, unsigned long resolvents)
        {
            std::vector<typename ClauseSet::UClause> loop;
            const typename ClauseSet::Literal w = TemporalRule::waitingLiteral(l);
            myLiteralLoops->sync(myClauseSet);
            for (const std::vector<typename ClauseSet::Literal>& c :
                    myLiteralLoops->search(l, w, resolvents))
            {
                loop.push_back(ClauseSet::make_uclause(
                            typename ClauseSet::LiteralList(c.begin(), c.end()),
                            Provenance::frame));
            }
            if (!loop.empty())
            {
                ++Profiling::counters().literalLoops;
                logLoop(l, loop, myLiteralLoops->getMembers(), outsideRelevantStates(l));
            }
            return loop;
        }

        // --early-loops: the conclusions of literal loops, and universal
        // clauses not p for the literals p that no state has, as long as
        // there are new ones; after augmentation, before the first
        // saturation, which may not end without them
        void
        findEarlyLoops(const TRPPPOptions& options)
        {
            // one search for all eventuality clauses with the same literal
            std::map<std::pair<long, bool>, typename ClauseSet::const_e_iterator> goals;
            for (typename ClauseSet::const_e_iterator i = myClauseSet.eventuality_begin();
                    i != myClauseSet.eventuality_end(); ++i)
            {
                goals.insert(std::make_pair(std::make_pair(
                                static_cast<long>(i->getEventuality().getProposition().getId()),
                                i->getEventuality().isPositive()), i));
            }
            // the effort allowed is that after so many resolvents
            const unsigned long resolvents = 50000;
            for (bool somethingNew = true; somethingNew; )
            {
                somethingNew = false;
                SignalHandling::processPending();
                myLiteralLoops->sync(myClauseSet);
                const typename LiteralLoops<ClauseSet>::LiteralList impossible =
                    myLiteralLoops->impossible(resolvents);
                if (!impossible.empty())
                {
                    const clauseid_t note = Provenance::addNote("false in every state");
                    std::vector<Proofs::RawClause> logged;
                    std::vector<typename ClauseSet::UClause> clauses;
                    for (typename ClauseSet::Literal p : impossible)
                    {
                        p.negate();
                        logged.push_back(Proofs::RawClause());
                        logged.back().now.push_back(Proofs::toLit(p));
                    }
                    if (Proofs::Log::current)
                        Proofs::Log::current->consequences(note, logged);
                    for (typename ClauseSet::Literal p : impossible)
                    {
                        p.negate();
                        clauses.push_back(ClauseSet::make_uclause(
                                    typename ClauseSet::LiteralList(1, p),
                                    Provenance(Provenance::note, note, clauses.size())));
                        myClauseSet.push_back(clauses.back());
                    }
                    somethingNew = true;
                }
                for (const auto& goal : goals)
                {
                    const std::vector<typename ClauseSet::UClause> loop =
                        findLiteralLoop(goal.second->getEventuality(), resolvents);
                    if (!loop.empty())
                    {
                        TemporalRule::generateResolvents(loop.begin(), loop.end(),
                                *goal.second, myClauseSet, options.getLoopConclusion());
                        somethingNew = true;
                    }
                }
            }
            // the searches after the saturation may begin afresh
            myLiteralLoops->forgetEffort();
        }
#endif

        ClauseSet&
        getLoopSearchClauseSet()
        {
            if (!myLoopSearchClauseSet ||
                    (myLoopSearchVersion != myClauseSet.getVersion()))
            {
                myLoopSearchClauseSet.reset(new ClauseSet());
                myLoopSearchClauseSet->getForLoop(myClauseSet);
                myLoopSearchVersion = myClauseSet.getVersion();
            }
            return *myLoopSearchClauseSet;
        }
    };


    // IMPLEMENTATION
    template<typename ClauseSet, typename LoopList, typename TemporalRule>
    Prover<ClauseSet, LoopList, TemporalRule>::Prover(const ClauseSet& clauseSet)
    : myClauseSet(clauseSet)
    { }

    template<typename ClauseSet, typename LoopList, typename TemporalRule>
    bool
    Prover<ClauseSet, LoopList, TemporalRule>::search(const TRPPPOptions& options)
    {
        // first, trying to solve by pure step resolution
        ClauseSet::setMode(ClauseSet::normal);
        mySaturationLimit = options.getSaturationLimit();
#ifdef TRP_HAVE_CADICAL
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        // The counting rule before the first saturation works on the input
        // clauses, copied before any other rule adds to them: the premises
        // of its certificate are then clauses of the input, and not
        // invariants that the certificate does not justify.
        if (options.isCountingThread())
        {
            // The counting rule before the first saturation (see below),
            // but next to the search: it concludes the empty clause from a
            // copy of the input, so if it succeeds, the input is
            // unsatisfiable whatever the search has done meanwhile. The
            // first to finish answers.
            myCountingThread.reset(new CountingThread<ClauseSet>(myClauseSet,
                        options.isLoopWalk(), options.isLoopWalkOnly()));
            const bool quiet = options.isQuiet();
            const bool profile = options.isProfile();
            const std::string proofFile = options.getProofFile();
            myCountingThread->start(options.getCountingBudget(), options.getCountingMaxRounds(),
                    options.getCountingCertificate(),
                    [quiet, profile, start, proofFile](const CountingRule<ClauseSet>& rule)
                {
                    const double seconds = std::chrono::duration<double>(
                            std::chrono::steady_clock::now() - start).count();
                    std::cout << "Unsatisfiable" << std::endl;
                    if (!quiet)
                    {
                        std::cout << "Elapsed time " << std::fixed << std::setprecision(3)
                            << seconds << "s" << std::endl;
                        rule.outputStatistics(std::cout);
                    }
                    if (profile)
                        std::cout << "Profile: counting-rounds "
                            << rule.getStatistics().rounds << std::endl;
                    std::cout.flush();
                    const int status = rule.getStatistics().certificateLost ? 4 : 0;
                    if (proofFile.empty())
                        std::_Exit(status);
                    // only the clauses of the input, which nobody changes
                    std::_Exit(std::max(status, Proofs::report("Proof", "steps", proofFile, quiet, [&rule, &proofFile]() {
                                return Proofs::writeCounting(*Proofs::Log::current, rule.getProof(), proofFile);
                            })));
                },
                [this](const CountingRule<ClauseSet>& rule)
                {
                    answerWithModel(rule);
                });
        }
        if (options.isCountingEarly())
        {
            myCountingEarly.reset(new CountingRule<ClauseSet>());
            myCountingEarly->setWalk(options.isLoopWalk(), options.isLoopWalkOnly());
            myCountingEarly->prepare(myClauseSet,
                    std::vector<typename CountingRule<ClauseSet>::Waiting>(), true);
        }
        // the induction rule goes before saturation: its invariants also
        // prune it
        if (options.isInductionCandidates())
        {
            // The cheap form of the induction rule: the candidates are
            // the literals that unit propagation derives from the initial
            // and universal clauses; the largest subset I of them that is
            // preserved by every step from a state of I is concluded
            // (InductionRule::houdini). Sound as the rule itself: I holds
            // initially and is inductive, and the final check confirms
            // both for what is concluded.
            myInductionCandidates.reset(new InductionRule<ClauseSet>());
            std::vector<typename ClauseSet::UClause> invariants =
                myInductionCandidates->apply(myClauseSet, options.getInductionBudget(), 1.0,
                        false, false, true);
            myInductionCandidates->release();
            for (const typename ClauseSet::UClause& c : invariants)
                myClauseSet.push_back(c);
        }
        if (options.isInduction())
        {
            // the induction rule: invariants of the initial states as
            // universal clauses (the saturation below takes them in)
            myInduction.reset(new InductionRule<ClauseSet>());
            std::vector<typename ClauseSet::UClause> invariants =
                myInduction->apply(myClauseSet, options.getInductionBudget(), 1.0);
            myInduction->release();
                                TRACE(tempresModule, {
                                std::cerr << "induction rule:" << std::endl;
                                for (const typename ClauseSet::UClause& c : invariants)
                                    c.getInternalRep()->dump(std::cerr);
                                std::cerr << std::endl;
                                });
            for (const typename ClauseSet::UClause& c : invariants)
                myClauseSet.push_back(c);
        }
        if (options.isCountingEarly())
        {
            // The counting rule before the first saturation, which may not
            // end on large inputs: it defines waiting literals of its own
            // from the eventuality clauses (see countingrule.h) and leaves
            // the clause set alone unless it concludes the empty clause.
            if (myCountingEarly->run(options.getCountingBudget(),
                        options.getCountingMaxRounds(), options.getCountingCertificate()))
            {
                concludeFromCounting(*myCountingEarly);
                std::pair<bool, bool> early = saturateFirst(options);
                if (early.first)
                    return true;
            }
            // (with -r the saturated clause set is wanted)
            else if (myCountingEarly->hasModel() && !options.isShowResult())
                answerWithModel(*myCountingEarly);
        }
        if (options.isShorten())
        {
            myShortening.reset(new Shortening<ClauseSet>(options.getShortenSteps()));
        }
        if (options.getCandidateLoops() != CandidateLoopsUse::off)
        {
            myCandidateLoops.reset(new CandidateLoops<ClauseSet>(options.isShortenCandidates()));
        }
        if (options.isLiteralLoops())
        {
            myLiteralLoops.reset(new LiteralLoops<ClauseSet>());
        }
        if (options.isEarlyLoops())
        {
            // The augmentation, otherwise after the first saturation, defines
            // new propositions, so it can come first
            TemporalRule::preprocess(myClauseSet, options.getLoopConclusion());
            Profiling::startPhase(Profiling::loopSearch);
            findEarlyLoops(options);
            Profiling::endPhase();
        }
#endif
        Profiling::startPhase(Profiling::initialSaturation);
        std::pair<bool, bool> result = saturateFirst(options); // saturate
                                                               // with step
                                                               // rules
        Profiling::endPhase();
        if (result.first)
            return true; // done
                                TRACE(tempresModule, {
								std::cerr << "after saturation by step rules"
                                               << std::endl;
								myClauseSet.dump(std::cerr);
								std::cerr << std::endl;
                                });
        // this fails.
        //
        // --induction-aug: the eventuality literals, taken before the
        // preprocessing, which may replace the eventuality clauses (dfk)
        std::vector<typename ClauseSet::Literal> eventualityLiterals;
        if (options.isInductionAug() || options.isCountingLate())
        {
            for (typename ClauseSet::const_e_iterator i = myClauseSet.eventuality_begin();
                    i != myClauseSet.eventuality_end(); ++i)
            {
                eventualityLiterals.push_back(i->getEventuality());
            }
            std::sort(eventualityLiterals.begin(), eventualityLiterals.end(), ClauseSet::Literal::byKey);
            eventualityLiterals.erase(
                    std::unique(eventualityLiterals.begin(), eventualityLiterals.end()),
                    eventualityLiterals.end());
        }
        // Then, augmentation
        if (!options.isEarlyLoops())
        {
            TemporalRule::preprocess(myClauseSet, options.getLoopConclusion());
        }
                                TRACE(tempresModule, {
								std::cerr<< "after augmentation" << std::endl;
								myClauseSet.dump(std::cerr);
								std::cerr << std::endl;
                                });
        // again, saturate with step rules
        Profiling::startPhase(Profiling::initialSaturation);
        result = saturateFirst(options);
        Profiling::endPhase();
        if (result.first)
                return true; // should not work, but who knows..
                                TRACE(tempresModule, {
								std::cerr << "after saturation by step rules" <<
                                                std::endl;
								myClauseSet.dump(std::cerr);
								std::cerr << std::endl;
                                });
#ifdef TRP_HAVE_CADICAL
        if (options.isInductionAug())
        {
            // The induction rule over the augmented vocabulary. The
            // clause set now contains the augmentation clauses
            //   D or l or w_l   and   not w_l or next(l or w_l),
            // and the rule works on it exactly as before augmentation:
            // it looks for a set I of clauses, now possibly with waiting
            // literals, such that the initial and universal clauses imply
            // I (in every initial state with a successor), and I with the
            // universal and step clauses implies I at the next moment. Then
            // I holds at every moment of every model of the current clause
            // set, whatever its waiting literals do, so adding always(I)
            // changes no model: the
            // models of the augmented set are the canonical expansions
            // of the models of the input and more, and all later
            // reasoning (loop conclusions included) is about this set.
            // Every clause concluded is checked again for both
            // conditions by InductionRule::check, which names the
            // premises: its certificate.
            //
            // What is new are the "pending or done" clauses w_l or m:
            // they are facts about the initial states (so step resolution
            // and loop search, which reason backwards, cannot find them)
            // and about waiting literals (so the rule before augmentation
            // cannot state them). Without them a loop for one
            // eventuality splits on "pending or done" for every other
            // one, which is exponential (schuppan/O2formula).
            std::vector<typename InductionRule<ClauseSet>::Waiting> waiting;
            if (options.isInductionAugPending())
            {
                for (const typename ClauseSet::Literal& l : eventualityLiterals)
                {
                    waiting.push_back(std::make_pair(l, TemporalRule::waitingLiteral(l)));
                }
            }
            {
                Profiling::startPhase(Profiling::initialSaturation);
                myInductionAug.reset(new InductionRule<ClauseSet>());
                std::vector<typename ClauseSet::UClause> invariants =
                    myInductionAug->apply(myClauseSet, options.getInductionBudget(), 1.0,
                            options.isInductionAugUnits(), true,
                            options.isInductionAugPending(), waiting);
                myInductionAug->release();
                                TRACE(tempresModule, {
                                std::cerr << "induction rule after augmentation:" << std::endl;
                                for (const typename ClauseSet::UClause& c : invariants)
                                    c.getInternalRep()->dump(std::cerr);
                                std::cerr << std::endl;
                                });
                if (!invariants.empty())
                {
                    for (const typename ClauseSet::UClause& c : invariants)
                        myClauseSet.push_back(c);
                    result = saturateFirst(options);
                }
                Profiling::endPhase();
                if (result.first)
                    return true;
            }
        }
        if (options.isCountingLate())
        {
            // The counting rule (countingrule.h): if no path from an
            // initial state completes R rounds of the eventualities, the
            // clause set has no model. The rule concludes the empty clause,
            // whose information names the premises; the certificate can be
            // written for an independent check (--counting-certificate).
            std::vector<typename CountingRule<ClauseSet>::Waiting> waiting;
            for (const typename ClauseSet::Literal& l : eventualityLiterals)
            {
                waiting.push_back(std::make_pair(l, TemporalRule::waitingLiteral(l)));
            }
            myCounting.reset(new CountingRule<ClauseSet>());
            if (myCounting->apply(myClauseSet, waiting, options.getCountingBudget(),
                        options.getCountingMaxRounds(), options.getCountingCertificate()))
            {
                concludeFromCounting(*myCounting);
                result = saturateFirst(options);
                if (result.first)
                    return true;
            }
        }
        if (options.getLoopSearch() == LoopSearchMethod::frames)
        {
            myFrameSearch.reset(new FrameSearch<ClauseSet>(options.getFramesMaxK()));
            myFramesBudget = options.getFramesBudget();
        }
#endif
        mySchedule = LoopSchedule(options.getLoopLimit());
        // The goals of the schedule: eventuality clauses with the same
        // literal have the same loops, and the same single conclusions
        std::vector<std::size_t> scheduleGoals;
        {
            std::map<std::pair<long, bool>, std::size_t> first;
            std::size_t position = 0;
            for (typename ClauseSet::const_e_iterator i = myClauseSet.eventuality_begin();
                    i != myClauseSet.eventuality_end(); ++i, ++position)
            {
                const std::pair<long, bool> key(
                        static_cast<long>(i->getEventuality().getProposition().getId()),
                        i->getEventuality().isPositive());
                scheduleGoals.push_back(options.getLoopConclusion() == LoopConclusion::single
                        ? first.insert(std::make_pair(key, position)).first->second
                        : position);
            }
        }
        // main loop
        while(true)
        {
            SignalHandling::processPending();
            ++Profiling::counters().rounds;
            bool somethingNew = false;
            // The pretest's "Satisfiable" shortcut is unsound: on
            // doc/pdr/counterexamples/pretest_unsound.in it would answer
            // Satisfiable for an unsatisfiable problem, because the
            // complement of a present literal can become maximal only
            // after later loop conclusions. pretestOk therefore stays
            // true: the pretest is only traced and never ends the search.
            bool pretestOk = true;
            // for each eventuality clause
            // for optimality:
            typename ClauseSet::const_e_iterator iend =
                                            myClauseSet.eventuality_end();
            typename ClauseSet::const_e_iterator ibegin =
                                            myClauseSet.eventuality_begin();

            // At each iteration of the main loop, we test whether the 
            // left-hand-side at least one eventuality rule is not 
            // guaranteed to be false.
            if (options.isUsePretest())
            {
                bool pretestPassed = false;
                for(typename ClauseSet::const_e_iterator i = ibegin;
                        i != iend;
                        ++i)
                {
                    if(! myClauseSet.notMaximal(i->present_begin(), i->present_end()))
                    {
                                TRACE(pretestModule, {
                                std::cerr << "Pretest: negation of one of ";
                                for(typename ClauseSet::EClause::const_present_iterator iii = i->present_begin(); iii != i->present_end(); ++iii)
                                {
                                   iii->dump(std::cerr);
                                   std::cerr << " ";
                                }
                                std::cerr << "is maximal in the cluase set." << std::endl;
                                });
                        pretestPassed = true;
                        break;
                    }
                }
            TRACE(pretestModule, {
                    std::cerr << (pretestPassed ? "Pretest passed"
                            : "Pretest failed (ignored: the shortcut is unsound)")
                            << std::endl;
                    });
                (void)pretestPassed; // used only when tracing
            }

            if(! pretestOk)
            {
                return false; // our pretest shows that none of the 
                              // possible eventuality rules can be
                              // applies

            }

            // frame search: one call per eventuality literal and round
            std::set<std::pair<long, bool>> goalsDone;
            // A round tries every eventuality once, starting with
            // myFirstEventuality; it ends early (DFS) when one gives
            // something new, and the search ends after a round in which
            // none does.
            const std::size_t numberOfEventualities = iend - ibegin;
            mySchedule.startRound();
            for (std::size_t k = 0; k < numberOfEventualities; ++k)
            {
                const std::size_t position =
                    (myFirstEventuality + k) % numberOfEventualities;
                const typename ClauseSet::const_e_iterator i = ibegin + position;
                SignalHandling::processPending();
                // pre-test on whether we want to find this loop
                // if any of the literals in the list are not maximal,
                // we do not need to consider this eventuality fule
                // trying to find a loop in i->getEventuality()
                const unsigned long resolventsBefore = resolventsSoFar();
                bool loopExists = false;
                std::unique_ptr<LoopList> loopListOwner;
                // the loop clauses found by a SAT solver: certificates of
                // the frame search, or a literal loop
                std::vector<typename ClauseSet::UClause> frameLoop;
                bool frames =
                    (options.getLoopSearch() == LoopSearchMethod::frames);
                const std::pair<long, bool> goalKey(
                        static_cast<long>(i->getEventuality().getProposition().getId()),
                        i->getEventuality().isPositive());
                if (frames && myGoalsBFS.count(goalKey))
                {
                    frames = false;
                }
#ifdef TRP_HAVE_CADICAL
                if (frames)
                {
                    const typename ClauseSet::Literal l = i->getEventuality();
                    if (!goalsDone.insert(goalKey).second)
                    {
                        continue;
                    }
                    Profiling::startLoopSearch();
                    myFrameSearch->sync(myClauseSet);
                    bool complete = true;
                    const unsigned long budgetRunOut =
                        myFrameSearch->getStatistics().budgetRunOut;
                    std::vector<std::vector<typename ClauseSet::Literal>> certificates =
                        myFrameSearch->goal(l, TemporalRule::waitingLiteral(l),
                                myFramesBudget, complete);
                    if (myFrameSearch->getStatistics().budgetRunOut != budgetRunOut)
                    {
                        myFramesBudget = std::max(myFramesBudget / 2,
                                std::min(myFramesBudget, 10ul));
                    }
                    if (!complete && certificates.empty())
                    {
                        // the budget or the cap on k ran out: breadth-first
                        // search for every eventuality with this literal
                        // from now on, starting with this one (the same
                        // goal tends to run out again in later rounds)
                        Profiling::endLoopSearch(false, 0,
                                resolventsSoFar() - resolventsBefore);
                        myGoalsBFS.insert(goalKey);
                        frames = false;
                    }
                    else
                    {
                        // certificates found before the budget ran out are
                        // certificates too
                        for (const std::vector<typename ClauseSet::Literal>& c : certificates)
                        {
                            frameLoop.push_back(ClauseSet::make_uclause(
                                        typename ClauseSet::LiteralList(c.begin(), c.end()),
                                        Provenance::frame));
                        }
                        loopExists = !certificates.empty();
                        if (loopExists)
                        {
                            logLoop(l, frameLoop, myFrameSearch->allCertificates(l));
                        }
                        Profiling::endLoopSearch(loopExists, frameLoop.size(),
                                resolventsSoFar() - resolventsBefore);
                    }
                }
#endif
                if (!frames && mySchedule.isDone(scheduleGoals[position], myClauseSet.getVersion()))
                {
                    continue;
                }
#ifdef TRP_HAVE_CADICAL
                // a loop made of single literals, if there is one with a
                // conclusion that does not hold yet
                bool literals = false;
                if (!frames && myLiteralLoops)
                {
                    Profiling::startPhase(Profiling::loopSearch);
                    frameLoop = findLiteralLoop(i->getEventuality(), resolventsBefore);
                    Profiling::endPhase();
                    literals = loopExists = !frameLoop.empty();
                }
#else
                const bool literals = false;
#endif
                if (!frames && !literals)
                {
                    unsigned long limit = 0;
                    if (!mySchedule.mayGenerate(scheduleGoals[position], myClauseSet.getVersion(), limit))
                    {
                        continue;
                    }
                    if (mySaturationPending)
                    {
                        // That a search without a limit ends has been proved
                        // for saturated clause sets only
                        if (limit == 0 || limit == std::numeric_limits<unsigned long>::max())
                            limit = 1000000;
                    }
                    Profiling::startLoopSearch();
                    if (myStoppedVersion != myClauseSet.getVersion())
                    {
                        myStoppedSearches.clear();
                        myStoppedVersion = myClauseSet.getVersion();
                    }
                    loopListOwner = std::move(myStoppedSearches[scheduleGoals[position]]);
                    if (!loopListOwner)
                    {
                        loopListOwner.reset(new LoopList(getLoopSearchClauseSet(), i->getEventuality(), options));
                    }
#ifdef TRP_HAVE_CADICAL
                    if (myCandidateLoops)
                    {
                        myCandidateLoops->sync(myClauseSet);
                        myCandidateLoops->setResolvents(resolventsBefore);
                        const bool wait = options.getCandidateLoops() != CandidateLoopsUse::first;
                        loopListOwner->setFinder(myCandidateLoops.get(), wait ? 20000 : 0,
                                options.isPartialLists());
                    }
#endif
                    loopExists = loopListOwner->search(limit);
                    if (loopExists && loopListOwner->isFromFinder())
                    {
                        ++Profiling::counters().candidateLoops;
                        logLoop(i->getEventuality(), std::vector<typename ClauseSet::UClause>(
                                    loopListOwner->begin(), loopListOwner->end()),
                                std::vector<std::vector<typename ClauseSet::Literal>>(),
                                outsideRelevantStates(i->getEventuality()));
                    }
                    Profiling::endLoopSearch(loopExists,
                            loopExists ? loopListOwner->end() - loopListOwner->begin() : 0,
                            resolventsSoFar() - resolventsBefore);
                    if (loopListOwner->wasStopped())
                    {
                        ++Profiling::counters().stoppedLoopSearches;
                        mySchedule.stopped(scheduleGoals[position], myClauseSet.getVersion(), limit);
                        myStoppedSearches[scheduleGoals[position]] = std::move(loopListOwner);
                    }
                    else
                    {
                        mySchedule.ended(scheduleGoals[position], myClauseSet.getVersion(),
                                resolventsSoFar() - resolventsBefore);
                    }
                }
#ifdef COLLECT_STAT
                myStatistics.addToLoopSearches(1);
                if(loopExists)
                {
                    myStatistics.addToSuccessfulLoopSearches(1);
                }
#endif // COLLECT_STAT
TRACE(loopsearchModule, {
								if (loopExists && (frames || literals))
								{
								std::cerr << (literals ? "Literal loop" : "Certificates") << " for eventuality literal ";
								i->getEventuality().dump(std::cerr);
								std::cerr << std::endl;
								for (const typename ClauseSet::UClause& c : frameLoop)
								    c.getInternalRep()->dump(std::cerr);
								std::cerr << std::endl;
								}
								else if (loopExists)
								{
								std::cerr << "Loop found for eventuality literal " ;
								i->getEventuality().dump(std::cerr);
								std::cerr << std::endl;
								std::cerr << "Loop:" << std::endl;
								for (typename LoopList::const_iterator iii = loopListOwner->begin();
								         iii != loopListOwner->end();
								         ++iii)
								    iii->getInternalRep()->dump(std::cerr);
								std::cerr << std::endl;
								}
								else
								{
								
								std::cerr << "no loop for " << std::endl;
								i->getEventuality().dump(std::cerr);
								std::cerr << std::endl;
								}
});
                if (loopExists)
                {
                    if (frames || literals)
                    {
                        TemporalRule::generateResolvents(frameLoop.begin(), frameLoop.end(), *i, myClauseSet,
                                options.getLoopConclusion());
                    }
                    else
                    {
                        TemporalRule::generateResolvents(loopListOwner->begin(), loopListOwner->end(), *i, myClauseSet,
                                options.getLoopConclusion());
                    }
TRACE(tempresModule, {
								std::cerr << "after temporal resolution application " << std::endl;
								myClauseSet.dump(std::cerr);
								std::cerr << std::endl;
});
                    ClauseSet::setMode(ClauseSet::normal);
                    // checking whether it gives a proof or is really new..
                    Profiling::startPhase(Profiling::loopSaturation);
                    result = saturateAfterLoop(options); // saturate with step rules
                    Profiling::endPhase();
TRACE(tempresModule, {
								std::cerr << "after saturation by step rules" << std::endl;
								myClauseSet.dump(std::cerr);
								std::cerr << std::endl;
});
                    if (result.first) // we deduced a contradiction
                    {
#ifdef COLLECT_STAT
                        myStatistics.addToNonredundandLoopSearches(1);
#endif
                        return true;
                    }
                    // --relevant-loops=candidates or lhs: a returned loop
                    // clause has a single conclusion that no universal
                    // clause subsumed, so it must have entered the clause
                    // set (loopsearch.h, step 6)
                    Assert(frames || literals || result.second
                            || (options.getRelevantLoops() != RelevantLoops::candidates
                                && options.getRelevantLoops() != RelevantLoops::lhs),
                            "relevant loop search: a loop added nothing new");
#ifdef TRP_HAVE_CADICAL
                    if (literals && !result.second)
                    {
                        // cannot happen: every conclusion of a literal loop
                        // is false in some state. As below, a round must not
                        // end in "Satisfiable" because of it
                        Assert(false, "a literal loop added nothing new");
                        std::cerr << "Warning: a literal loop added nothing new; "
                                  << "literal loops are off from now on" << std::endl;
                        myLiteralLoops.reset();
                        somethingNew = true;
                    }
#endif
                    if(frames && !result.second)
                    {
                        // cannot happen: the single conclusion of a
                        // certificate is false at its source, a state of W
                        // (Theorem goal, progress). If it does, the frame
                        // search and the clause set disagree, and a round
                        // that is quiet otherwise must not end in
                        // "Satisfiable": breadth-first search decides this
                        // goal from now on, in another round
                        std::cerr << "Warning: frame search certificates added nothing new; "
                                  << "using breadth-first search" << std::endl;
                        myGoalsBFS.insert(goalKey);
                        somethingNew = true;
                    }
                    if(result.second) // no condradiction, but generated
                                      // clauses are not subsumed by old ones
                    {
                        myStatistics.addToNonredundandLoopSearches(1);
                        somethingNew = true;
                        if(options.isDFS())
                        {
                            // --select-by=RR: the next round starts with
                            // the eventuality after this one, not with
                            // the first, whose search would most likely
                            // just repeat the last round's
                            if (options.isRoundRobin())
                            {
                                myFirstEventuality =
                                    (position + 1) % numberOfEventualities;
                            }
                            break;
                        }
                    }
                }
            }
            if (!somethingNew && mySaturationPending)
            {
                ++Profiling::counters().finishedSaturations;
                ClauseSet::setMode(ClauseSet::normal);
                Profiling::startPhase(Profiling::loopSaturation);
                const std::pair<bool, bool> rest = saturateWithin(0, options);
                Profiling::endPhase();
                if (rest.first)
                    return true;
                somethingNew = rest.second;
            }
            if (!mySchedule.endRound(somethingNew))
            {
TRACE(tempresModule, {
								std::cerr << "nothing new was generated" << std::endl;;
});
                return false; // nothing new -> no proof (clauseset is saturated)
            }
TRACE(tempresModule, {
								std::cerr << "after applications of temporal resolutions" << std::endl;
								myClauseSet.dump(std::cerr);
								std::cerr << std::endl;
});
        }
    }
} // namespace TemporalProver
#endif // __SEARCH_H__
