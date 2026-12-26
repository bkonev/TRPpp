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
#include "options.h"
#include <cctype>
#include <sstream>
#include "config.h"
#include "modules.h"
#include "misc/tracer.h"

TRPPPOptions::TRPPPOptions(int argc, char** argv)
{
    gengetopt_args_info args_info; 

    if(cmdline_parser(argc, argv, &args_info) != 0)
    {
        reportFailure("Failed to parse the command line\n");
    }

    if(args_info.inputs_num != 1)
    {
        reportFailure(args_info.inputs_num == 0 ? std::string("No input file\n")
                : "One input file expected, " + std::to_string(args_info.inputs_num)
                    + " given (the value of a long option is written --option=value)\n");
    }

    myFileName = args_info.inputs[0];

    if(args_info.snf_flag + args_info.ltl_flag + args_info.auto_flag > 1)
    {
        reportFailure("Give at most one of --snf, --ltl and --auto\n");
    }
    myInputFormat = args_info.snf_flag ? InputFormat::snf
        : (args_info.ltl_flag ? InputFormat::ltl : InputFormat::automatic);
    myLtlSyntax = LtlSyntax::trp;
    if(args_info.ltl_syntax_given)
    {
        const std::string s = args_info.ltl_syntax_arg;
        if(s == "spot")
            myLtlSyntax = LtlSyntax::spot;
        else if(s == "nusmv")
            myLtlSyntax = LtlSyntax::nusmv;
        else if(s != "trp")
            reportFailure("--ltl-syntax must be trp, spot or nusmv\n");
    }
    myLtlLegacy = args_info.ltl_legacy_flag;

    myShowInput  = args_info.show_input_flag;
    myShowResult = args_info.show_result_flag;
    myQuiet      = args_info.quiet_flag;

    if(myQuiet)
    {
        if (myShowInput || myShowResult)
        {
            reportFailure("Incompatible options\n");
        }
        else
        {
            myShowInput = false;
            myShowResult = false;
        }
    }

    if(args_info.select_by_given)
    {
        if(std::string("DFS") == args_info.select_by_arg)
        {
            myDFS = true;
        }
        else 
            if(std::string("BFS") == args_info.select_by_arg)
            {
                myDFS = false;
            }
            else if(std::string("RR") == args_info.select_by_arg)
            {
                myDFS = true;
                myRoundRobin = true;
            }
            else
            {
                reportFailure(std::string("Illegal value for the \"select-by\" option: ")+ args_info.select_by_arg + "\n");
            }
    }
    else
    {
        // the default: RR
        myDFS = true;
        myRoundRobin = true;
    }

    myUsePretest = args_info.pretest_flag;

    myUseFSR = args_info.FSR_flag;

    myProfile = args_info.profile_flag;

    myLoopConclusion = LoopConclusion::single;
    if(args_info.loop_conclusion_given)
    {
        const std::string value(args_info.loop_conclusion_arg);
        if(value == "pair")
        {
            myLoopConclusion = LoopConclusion::pair;
        }
        else if(value == "single")
        {
            myLoopConclusion = LoopConclusion::single;
        }
        else if(value == "both")
        {
            myLoopConclusion = LoopConclusion::both;
        }
        else if(value == "dfk")
        {
            myLoopConclusion = LoopConclusion::dfk;
        }
        else
        {
            reportFailure("Illegal value for the \"loop-conclusion\" option: " + value + "\n");
        }
    }

    if(args_info.frames_budget_arg < 0)
    {
        reportFailure("--frames-budget must not be negative\n");
    }
    myFramesBudget = static_cast<unsigned long>(args_info.frames_budget_arg);
    if(args_info.frames_max_k_arg < 0)
    {
        reportFailure("--frames-max-k must not be negative\n");
    }
    myFramesMaxK = static_cast<unsigned long>(args_info.frames_max_k_arg);
    myInduction = args_info.induction_flag;
    myInductionBudget = args_info.induction_budget_arg;
    if(myInductionBudget < 0)
    {
        reportFailure("--induction-budget must not be negative\n");
    }
    // The defaults must be values that every build can run
#ifdef TRP_HAVE_CADICAL
    std::string inductionAug("pending");
    std::string inductionCandidates("on");
    std::string counting("thread");
#else
    std::string inductionAug("off");
    std::string inductionCandidates("off");
    std::string counting("off");
#endif
    if(args_info.induction_aug_given)
    {
        // without a value: all
        inductionAug = args_info.induction_aug_arg ? args_info.induction_aug_arg : "all";
    }
    if(inductionAug != "off" && inductionAug != "all"
            && inductionAug != "pending" && inductionAug != "units")
    {
        reportFailure("Illegal value for the \"induction-aug\" option: " + inductionAug + "\n");
    }
    myInductionAugPending = (inductionAug == "all" || inductionAug == "pending");
    myInductionAugUnits = (inductionAug == "all" || inductionAug == "units");
    if(args_info.induction_candidates_given)
    {
        // without a value: on
        inductionCandidates = args_info.induction_candidates_arg ? args_info.induction_candidates_arg : "on";
    }
    if(inductionCandidates != "on" && inductionCandidates != "off")
    {
        reportFailure("Illegal value for the \"induction-candidates\" option: " + inductionCandidates + "\n");
    }
    myInductionCandidates = (inductionCandidates == "on");
    if(args_info.counting_given)
    {
        // without a value: thread
        counting = args_info.counting_arg ? args_info.counting_arg : "thread";
    }
    if(counting != "off" && counting != "thread" && counting != "early"
            && counting != "late" && counting != "both")
    {
        reportFailure("Illegal value for the \"counting\" option: " + counting + "\n");
    }
    // the thread, like the lasso search, ends the program without a
    // saturated clause set to show
    myCountingThread = (counting == "thread" && !myShowResult);
    myCountingEarly = (counting == "early" || counting == "both");
    myCountingLate = (counting == "late" || counting == "both");
    myCountingBudget = args_info.counting_budget_arg;
    if(myCountingBudget < 0)
    {
        reportFailure("--counting-budget must not be negative\n");
    }
    if(myCountingThread && !args_info.counting_budget_given)
    {
        myCountingBudget = noTimeLimit;
    }
    if(args_info.counting_max_rounds_arg < 1)
    {
        reportFailure("--counting-max-rounds must be at least 1\n");
    }
    myCountingMaxRounds = static_cast<unsigned long>(args_info.counting_max_rounds_arg);
    const std::string loopWalk = args_info.loop_walk_given && args_info.loop_walk_arg
        ? args_info.loop_walk_arg : "on";
    if(loopWalk != "on" && loopWalk != "off" && loopWalk != "only")
    {
        reportFailure("Illegal value for the \"loop-walk\" option: " + loopWalk + "\n");
    }
    myLoopWalk = (loopWalk != "off");
    myLoopWalkOnly = (loopWalk == "only");
    if(args_info.proof_given)
    {
        myProofFile = args_info.proof_arg;
        if(myProofFile.empty())
        {
            reportFailure("--proof needs the name of a file\n");
        }
    }
    if(args_info.counting_certificate_given)
    {
        myCountingCertificate = args_info.counting_certificate_arg;
    }
#ifndef TRP_HAVE_CADICAL
    if(myCountingThread || myCountingEarly || myCountingLate)
    {
        reportFailure("--counting needs a TRP++ built with CaDiCaL\n");
    }
#endif
#ifndef TRP_HAVE_CADICAL
    if(myInduction || myInductionAugPending || myInductionAugUnits || myInductionCandidates)
    {
        reportFailure("--induction, --induction-candidates and --induction-aug need a TRP++ built with CaDiCaL\n");
    }
#endif
    // The lasso search is on by default in a build with CaDiCaL. It ends the
    // program when it finds a model, before there is a saturated clause set
    // to show, so --show-result turns it off.
#ifdef TRP_HAVE_CADICAL
    myLasso = !args_info.no_lasso_flag && !myShowResult;
#else
    myLasso = false;
#endif
    myLassoOnly = args_info.lasso_only_arg;
    if(myLassoOnly < 0)
    {
        reportFailure("--lasso-only must not be negative\n");
    }
#ifndef TRP_HAVE_CADICAL
    if(myLassoOnly)
    {
        reportFailure("--lasso-only needs a TRP++ built with CaDiCaL\n");
    }
#endif
    myLoopSearch = LoopSearchMethod::bfs;
    if(args_info.loop_search_given)
    {
        const std::string value(args_info.loop_search_arg);
        if(value == "bfs")
        {
            myLoopSearch = LoopSearchMethod::bfs;
        }
        else if(value == "frames")
        {
#ifdef TRP_HAVE_CADICAL
            myLoopSearch = LoopSearchMethod::frames;
#else
            reportFailure("--loop-search=frames needs a TRP++ built with CaDiCaL\n");
#endif
        }
        else
        {
            reportFailure("Illegal value for the \"loop-search\" option: " + value + "\n");
        }
        if(myLoopSearch == LoopSearchMethod::frames
                && myLoopConclusion != LoopConclusion::single
                && myLoopConclusion != LoopConclusion::both)
        {
            reportFailure("--loop-search=frames needs --loop-conclusion=single or both\n");
        }
    }

    // as for the frame search: a literal loop is only looked for if it has
    // a new conclusion not w_l or l or not p
    const bool singleConclusion = (myLoopConclusion == LoopConclusion::single
            || myLoopConclusion == LoopConclusion::both);
#ifdef TRP_HAVE_CADICAL
    myLiteralLoops = singleConclusion;
#else
    myLiteralLoops = false;
#endif
    if(args_info.literal_loops_given)
    {
        // without a value: on
        const std::string value(args_info.literal_loops_arg ? args_info.literal_loops_arg : "on");
        if(value != "on" && value != "off")
        {
            reportFailure("Illegal value for the \"literal-loops\" option: " + value + "\n");
        }
        myLiteralLoops = (value == "on");
#ifndef TRP_HAVE_CADICAL
        if(myLiteralLoops)
        {
            reportFailure("--literal-loops needs a TRP++ built with CaDiCaL\n");
        }
#endif
        if(myLiteralLoops && !singleConclusion)
        {
            reportFailure("--literal-loops needs --loop-conclusion=single or both\n");
        }
    }
    myEarlyLoops = myLiteralLoops;
    if(args_info.early_loops_given)
    {
        // without a value: on
        const std::string value(args_info.early_loops_arg ? args_info.early_loops_arg : "on");
        if(value != "on" && value != "off")
        {
            reportFailure("Illegal value for the \"early-loops\" option: " + value + "\n");
        }
        myEarlyLoops = (value == "on");
        if(myEarlyLoops && !myLiteralLoops)
        {
            reportFailure("--early-loops needs --literal-loops\n");
        }
    }
    // as for the literal loops
#ifdef TRP_HAVE_CADICAL
    myCandidateLoops = singleConclusion ? CandidateLoopsUse::on : CandidateLoopsUse::off;
#else
    myCandidateLoops = CandidateLoopsUse::off;
#endif
    if(args_info.candidate_loops_given)
    {
        // without a value: on
        const std::string value(args_info.candidate_loops_arg ? args_info.candidate_loops_arg : "on");
        if(value == "on")
        {
            myCandidateLoops = CandidateLoopsUse::on;
        }
        else if(value == "first")
        {
            myCandidateLoops = CandidateLoopsUse::first;
        }
        else if(value == "off")
        {
            myCandidateLoops = CandidateLoopsUse::off;
        }
        else
        {
            reportFailure("Illegal value for the \"candidate-loops\" option: " + value + "\n");
        }
#ifndef TRP_HAVE_CADICAL
        if(myCandidateLoops != CandidateLoopsUse::off)
        {
            reportFailure("--candidate-loops needs a TRP++ built with CaDiCaL\n");
        }
#endif
        if(myCandidateLoops != CandidateLoopsUse::off && !singleConclusion)
        {
            reportFailure("--candidate-loops needs --loop-conclusion=single or both\n");
        }
    }
#ifdef TRP_HAVE_CADICAL
    myShorten = true;
#else
    myShorten = false;
#endif
    if(args_info.shorten_given)
    {
        // without a value: on
        const std::string value(args_info.shorten_arg ? args_info.shorten_arg : "on");
        if(value != "on" && value != "off")
        {
            reportFailure("Illegal value for the \"shorten\" option: " + value + "\n");
        }
        myShorten = (value == "on");
#ifndef TRP_HAVE_CADICAL
        if(myShorten)
        {
            reportFailure("--shorten needs a TRP++ built with CaDiCaL\n");
        }
#endif
    }
    if(args_info.shorten_steps_arg < 0)
    {
        reportFailure("--shorten-steps must not be negative\n");
    }
    myShortenSteps = static_cast<unsigned long>(args_info.shorten_steps_arg);
    myShortenCandidates = myShorten && myCandidateLoops != CandidateLoopsUse::off;
    if(args_info.shorten_candidates_given)
    {
        // without a value: on
        const std::string value(args_info.shorten_candidates_arg ? args_info.shorten_candidates_arg : "on");
        if(value != "on" && value != "off")
        {
            reportFailure("Illegal value for the \"shorten-candidates\" option: " + value + "\n");
        }
        myShortenCandidates = (value == "on");
        if(myShortenCandidates && myCandidateLoops == CandidateLoopsUse::off)
        {
            reportFailure("--shorten-candidates needs --candidate-loops\n");
        }
    }
    myPartialLists = myCandidateLoops != CandidateLoopsUse::off;
    if(args_info.partial_lists_given)
    {
        // without a value: on
        const std::string value(args_info.partial_lists_arg ? args_info.partial_lists_arg : "on");
        if(value != "on" && value != "off")
        {
            reportFailure("Illegal value for the \"partial-lists\" option: " + value + "\n");
        }
        myPartialLists = (value == "on");
        if(myPartialLists && myCandidateLoops == CandidateLoopsUse::off)
        {
            reportFailure("--partial-lists needs --candidate-loops\n");
        }
    }
    if(args_info.loop_limit_arg < 0)
    {
        reportFailure("--loop-limit must not be negative\n");
    }
    myLoopLimit = static_cast<unsigned long>(args_info.loop_limit_arg);
    if(args_info.saturation_limit_arg < 0)
    {
        reportFailure("--saturation-limit must not be negative\n");
    }
    mySaturationLimit = static_cast<unsigned long>(args_info.saturation_limit_arg);

    std::string relevantLoops("candidates");
    if(args_info.relevant_loops_given)
    {
        relevantLoops = args_info.relevant_loops_arg;
    }
    if(relevantLoops == "off")
    {
        myRelevantLoops = RelevantLoops::off;
    }
    else if(relevantLoops == "count")
    {
        myRelevantLoops = RelevantLoops::count;
    }
    else if(relevantLoops == "candidates")
    {
        myRelevantLoops = RelevantLoops::candidates;
    }
    else if(relevantLoops == "lhs")
    {
        myRelevantLoops = RelevantLoops::lhs;
    }
    else
    {
        reportFailure("Illegal value for the \"relevant-loops\" option: " + relevantLoops + "\n");
    }
    // The relevant states are those of the single conclusion
    // not w_l or l or C. The pair alone has other sources (it is
    // false on an edge into a loop, not at a state of it), and with
    // dfk the eventuality literal is not w_l itself. This holds for the
    // value in force, given or default: a default gives way.
    if(myRelevantLoops != RelevantLoops::off
            && myLoopConclusion != LoopConclusion::single
            && myLoopConclusion != LoopConclusion::both)
    {
        if(args_info.relevant_loops_given)
        {
            reportFailure("--relevant-loops needs --loop-conclusion=single or both\n");
        }
        myRelevantLoops = RelevantLoops::off;
    }

    myTimeLimit = 0;
    if(args_info.time_limit_given)
    {
        if(args_info.time_limit_arg <= 0)
        {
            reportFailure("The time limit must be a positive number of seconds\n");
        }
        myTimeLimit = static_cast<unsigned int>(args_info.time_limit_arg);
    }

    const std::string ordering(args_info.ordering_given ? args_info.ordering_arg : "product");
    if(ordering == "input")
    {
        myOrdering = Ordering::input;
    }
    else if(ordering == "product")
    {
        myOrdering = Ordering::product;
    }
    else if(ordering == "degree")
    {
        myOrdering = Ordering::degree;
    }
    else
    {
        reportFailure("Illegal value for the \"ordering\" option: " + ordering + "\n");
    }

    if(args_info.order_given)
    {
        myOrderFile = args_info.order_arg;
    }
    else 
    {
        myOrderFile = "";
    }
#ifdef USE_TRACING
    if(args_info.trace_given)
    {
        std::string argString(args_info.trace_arg);
        // Module names may be separated by whitespace or punctuation,
        // e.g. "-ttempres,loopsearch" (as with the Boost tokenizer
        // used before).
        for (std::string::iterator c = argString.begin();
                c != argString.end(); ++c)
        {
            if (std::ispunct(static_cast<unsigned char>(*c)))
            {
                *c = ' ';
            }
        }
        std::istringstream iss(argString);
        std::string token;
        while (iss >> token)
        {
            if(token == "index")
            {
                setTrace(indexModule);
            }
            else
                if(token == "tempres")
                {
                    setTrace(tempresModule);
                }
                else
                    if(token == "loopsearch")
                    {
                        setTrace(loopsearchModule);
                    }
                    else
                        if(token == "resolution")
                        {
                            setTrace(resolutionModule);
                        }
                        else
                            if(token == "subsumption")
                            {
                                setTrace(subsumptionModule);
                            }
                            else
                                if(token == "forward")
                                {
                                    setTrace(forwardsubsumptionModule);
                                }
                                else
                                    if(token == "backward")
                                    {
                                        setTrace(backwardsubsumptionModule);
                                    }
                                    else 
                                        if(token == "pretest")
                                        {
                                            setTrace(pretestModule);
                                        }
                                        else
                                            if(token == "FSR")
                                            {
                                                setTrace(FSRModule);
                                            } 
                                            else 
                                            {
                                                reportFailure(std::string("Tracing of ") + token + " unsupported\n");
                                            }
        }
    }
#endif
}

void
TRPPPOptions::reportFailure(std::string s )
{
    throw Exceptions::WrongOption(s + "Try trp++ --help");
}
