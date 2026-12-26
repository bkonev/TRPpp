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
#ifndef __OPTIONS_H__
#define __OPTIONS_H__

#include <iostream>
#include <string>

#include "genoptions.h"
#include "builder/ordering.h"
#include "misc/exception.h"

namespace Exceptions
{
    class OptionException : public Exception
    {
    public:
        virtual void 
        module(std::ostream& os) const
        {
            os << "Program options";
        }
    }; // class ClauseSetException
    class WrongOption : public OptionException
    {
    private:
        const std::string myOption;
    public:
        WrongOption(const std::string& option)
        : myOption (option)
        { }
        virtual void 
        what (std::ostream& os) const
        {
            os << myOption;
        }
    }; //class IndexInconsistent
}

// Which clauses are concluded from a loop (see ClassicalRule)
// dfk: the eventualities are replaced by sometime(not w_l) and each loop
// clause C is concluded as it is (Degtyarev, Fisher and Konev, TABLEAUX 2002)
enum class LoopConclusion { pair, single, both, dfk };

// The input: SNF clauses, an LTL formula, or decided by its first word; and
// the dialect of an LTL formula
enum class InputFormat { automatic, snf, ltl };
enum class LtlSyntax { trp, spot, nusmv };

// How loops are found: bfs is the breadth-first loop search of Dixon by
// saturation (LoopList); frames is the SAT-based goal-directed frame search
// of doc/pdr/TRP_PDR_hybrid_proofs.tex, Section 6 (FrameSearch), available
// when TRP++ is built with CaDiCaL
enum class LoopSearchMethod { bfs, frames };

// Breadth-first loop search restricted to the relevant states (see
// loop_search/loopsearch.h): off; count (nothing changes, the candidates
// that the next level would drop are counted); candidates (irrelevant loop
// candidates are dropped); lhs (also the relevant left-hand-side check
// inside the loop-mode saturation)
enum class RelevantLoops { off, count, candidates, lhs };

// Loops made of some candidates of a breadth-first search (CandidateLoops):
// off; first (used as soon as there is one); on (the search first goes on
// for a while, since a later iteration may give a greater loop)
enum class CandidateLoopsUse { off, first, on };

// Seconds that stand for no limit. (Not infinity: the build uses
// -ffast-math, which does not support it.)
constexpr double noTimeLimit = 1e9;

class
TRPPPOptions
{
public:
    TRPPPOptions(int argc, char** argv);

    const std::string&
    getFileName() const  { return myFileName; }

    // the input: SNF clauses, an LTL formula, or decided by its first word
    InputFormat
    getInputFormat() const { return myInputFormat; }

    // the dialect of an LTL input
    LtlSyntax
    getLtlSyntax() const { return myLtlSyntax; }

    // translate an LTL input as the OCaml clausifier (--ltl-legacy)
    bool
    isLtlLegacy() const { return myLtlLegacy; }

    const std::string&
    getOrderFileName() const  { return myOrderFile; }

    // how the propositions are ordered without such a file
    Ordering
    getOrdering() const { return myOrdering; }

    bool
    isShowInput() const  { return myShowInput; }

    bool
    isShowResult() const { return myShowResult; }

    bool 
    isQuiet() const      { return myQuiet; }

    bool
    isUsePretest() const { return myUsePretest; }

    bool
    isDFS() const        { return myDFS; }

    // --select-by=RR: as DFS, but each round of eventuality searches
    // starts after the eventuality whose search gave something new
    bool
    isRoundRobin() const { return myRoundRobin; }

    bool
    isUseFSR() const { return myUseFSR; }

    bool
    isProfile() const { return myProfile; }

    LoopConclusion
    getLoopConclusion() const { return myLoopConclusion; }

    LoopSearchMethod
    getLoopSearch() const { return myLoopSearch; }

    // --relevant-loops
    RelevantLoops
    getRelevantLoops() const { return myRelevantLoops; }

    // apply the induction rule (invariants by forward IC3) once, before the
    // first saturation, within this many seconds
    bool
    isInduction() const { return myInduction; }
    int
    getInductionBudget() const { return myInductionBudget; }

    // apply the induction rule after augmentation (--induction-aug), with
    // the "pending or done" clause candidates and/or the literal targets
    bool
    isInductionAug() const { return myInductionAugPending || myInductionAugUnits; }
    bool
    isInductionAugPending() const { return myInductionAugPending; }
    bool
    isInductionAugUnits() const { return myInductionAugUnits; }

    // apply the induction rule before the first saturation with candidate
    // literals only (--induction-candidates; on by default in a build with
    // CaDiCaL)
    bool
    isInductionCandidates() const { return myInductionCandidates; }

    // apply the counting rule (--counting) in a thread next to the search (the default),
    // or before the first saturation and/or after augmentation; each time
    // within this many seconds (noTimeLimit: no limit), for up to this many
    // rounds; write its certificate to this file ("" for none)
    bool
    isCountingThread() const { return myCountingThread; }
    bool
    isCountingEarly() const { return myCountingEarly; }
    bool
    isCountingLate() const { return myCountingLate; }
    double
    getCountingBudget() const { return myCountingBudget; }
    unsigned long
    getCountingMaxRounds() const { return myCountingMaxRounds; }
    // --loop-walk: the counting rule takes turns with a search for loops
    bool
    isLoopWalk() const { return myLoopWalk; }
    bool
    isLoopWalkOnly() const { return myLoopWalkOnly; }
    const std::string&
    getCountingCertificate() const { return myCountingCertificate; }
    // where to write the proof or model; "" for nowhere
    const std::string&
    getProofFile() const { return myProofFile; }

    // look for a lasso model with a SAT solver in a second thread (on by
    // default in a build with CaDiCaL; off with --no-lasso, and with
    // --show-result, which asks for the prover's clauses)
    bool
    isLasso() const { return myLasso; }

    // for testing: only the lasso search, up to this length (0: off)
    bool
    isLassoOnly() const { return myLassoOnly != 0; }
    int
    getLassoOnly() const { return myLassoOnly; }

    // --literal-loops: before the breadth-first search for a goal, look for
    // a loop made of single literals (LiteralLoops); needs CaDiCaL
    bool
    isLiteralLoops() const { return myLiteralLoops; }

    // --early-loops: these loops, and literals that are false in every
    // state, also before the first saturation
    bool
    isEarlyLoops() const { return myEarlyLoops; }

    // --candidate-loops: after every iteration of a breadth-first loop
    // search, look for a loop among its candidates; needs CaDiCaL
    CandidateLoopsUse
    getCandidateLoops() const { return myCandidateLoops; }

    // --shorten: derived clauses are made shorter with a SAT solver
    // (Shortening); needs CaDiCaL
    bool
    isShorten() const { return myShorten; }

    // --shorten-steps: with it, step clauses that stay step clauses are made
    // shorter, too, after so many resolvents of one saturation; 0: never
    unsigned long
    getShortenSteps() const { return myShortenSteps; }

    // --shorten-candidates: also the candidates of the breadth-first loop
    // search, after every iteration (CandidateLoops)
    bool
    isShortenCandidates() const { return myShortenCandidates; }

    // --partial-lists: a search stopped at its limit looks for a loop among
    // the candidates of the unfinished iteration (LoopList)
    bool
    isPartialLists() const { return myPartialLists; }

    // --loop-limit: breadth-first searches are stopped after this many
    // resolvents, and run again with more when no goal gives anything new
    // (LoopSchedule); 0 means no limit
    unsigned long
    getLoopLimit() const { return myLoopLimit; }

    // --saturation-limit: a saturation after a loop is stopped after this
    // many resolvents, at first; 0: never (see Prover::saturateWithin)
    unsigned long
    getSaturationLimit() const { return mySaturationLimit; }

    // relevant states per call of the frame search before it gives the
    // goal to breadth-first search for the round; 0 means no limit
    unsigned long
    getFramesBudget() const { return myFramesBudget; }

    // the highest level k the frame search may reach before it gives the
    // goal to breadth-first search for the round; 0 means no limit
    unsigned long
    getFramesMaxK() const { return myFramesMaxK; }

    // seconds; 0 means no limit
    unsigned int
    getTimeLimit() const { return myTimeLimit; }

private:
    void
    reportFailure(std::string s = "");

    std::string
    myFileName;

    InputFormat
    myInputFormat;

    LtlSyntax
    myLtlSyntax;

    bool
    myLtlLegacy;

    std::string 
    myOrderFile;

    Ordering
    myOrdering;

    bool 
    myShowInput;

    bool
    myShowResult;

    bool 
    myQuiet;

    bool 
    myDFS;

    bool
    myRoundRobin = false;

    bool
    myUsePretest;

    bool
    myUseFSR;

    bool
    myProfile;

    LoopConclusion
    myLoopConclusion;

    LoopSearchMethod
    myLoopSearch;

    RelevantLoops
    myRelevantLoops = RelevantLoops::off;

    bool
    myLasso;

    bool
    myInduction;

    int
    myInductionBudget;

    bool
    myInductionAugPending;

    bool
    myInductionAugUnits;

    bool
    myInductionCandidates;

    bool
    myCountingThread = false;

    bool
    myCountingEarly = false;

    bool
    myCountingLate = false;

    double
    myCountingBudget = 10;

    unsigned long
    myCountingMaxRounds = 1000;

    bool
    myLoopWalk = true;
    bool
    myLoopWalkOnly = false;

    std::string
    myCountingCertificate;
    std::string
    myProofFile;

    int
    myLassoOnly;

    unsigned long
    myFramesBudget;

    unsigned long
    myFramesMaxK;

    bool
    myLiteralLoops;

    bool
    myEarlyLoops;

    CandidateLoopsUse
    myCandidateLoops;

    bool
    myShorten;

    unsigned long
    myShortenSteps;

    bool
    myShortenCandidates;
    bool
    myPartialLists;

    unsigned long
    myLoopLimit;

    unsigned long
    mySaturationLimit;

    unsigned int
    myTimeLimit;
};
#endif //  __OPTIONS_H__
