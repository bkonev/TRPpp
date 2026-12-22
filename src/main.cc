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
#include <iostream>
#include <iomanip>
#include <memory>
#include <unistd.h>
#include "adaptor/stl_tim_adaptor.h"
#include "trim/trim.h"
#include "misc/timer.h"  
#include "builder/parse.h"
#include "builder/generic_builder.h"
#include "builder/builder.h"
#include "loop_search/loopsearch.h"
#include "prover/search.h"
#include "loop_search/loopsearch.h"
#include "temporal_resolution/classicalrule.h"
//#include "temporal_resolution/DFKrule.h"
#include "prover/search.h"
#include "loop_search/lassosearch.h"
#include "prover/temporalstat.h"
#include "interrupthandler.h"
#include "getopt/options.h"
#include "ltl/translate.h"
#include <csignal>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "modules.h"
#include "misc/tracer.h"
#include "misc/exception.h"

/*
#ifdef DEBUG
#define BOOST_INCLUDE_MAIN 
#include <boost/test/test_tools.hpp>
#endif // DEBUG
*/


using namespace TRIMs;
using namespace Parsers;

using ClauseSet = TRIM<Adaptors::Adaptor>;
using Proposition = ClauseSet::Proposition;
using Literal = ClauseSet::Literal;
using LiteralList = ClauseSet::LiteralList;
using IClause = ClauseSet::IClause;
using UClause = ClauseSet::UClause;
using SClause = ClauseSet::SClause;
using EClause = ClauseSet::EClause;

using Builder = Builders::Builder<ClauseSet>;


// The time limit (--time-limit) while the input is read and translated:
// nothing polls for signals yet, so the handler reports and stops itself, as
// HandleSIGINT does later (only write and _exit are safe here). The text is
// made before the alarm is set.
static std::string timeLimitReport;

static void
timeLimitWhileReading(int)
{
    const ssize_t ignored = write(STDOUT_FILENO, timeLimitReport.data(), timeLimitReport.size());
    (void)ignored;
    _exit(3);
}

// I use this function instead of main since I emply boost's mechanism
// to catch "uncought" exceptions. If something bad happens, and I do
// not catch this, hopefully, boost will do. This usually gives more
// information than just "segmentation fault" of "abort"

//#ifdef DEBUG
//int test_main(int argc, char **argv)
//#else
int main(int argc, char **argv)
//#endif
{
    Timer timer;

    extern int trp_yydebug;
    trp_yydebug = 0;

    // Initiating data structures
    // (The reason for this operator is that TRIM<> provides 
    //  with some static functions that might be used befoure
    //  any clause set is constructed (e.g. to construct such a set),
    //  and these function relay on some (static) data structures)
    //
    ClauseSet::InitiateStatic();

    try 
    {
        // parse command line options
        TRPPPOptions cmdOptions(argc, argv);

        // the time limit covers everything from here on
        if (cmdOptions.getTimeLimit())
        {
            timeLimitReport = "Time limit reached\n";
            if (!cmdOptions.isQuiet())
            {
                timeLimitReport += "Elapsed time " + std::to_string(cmdOptions.getTimeLimit())
                    + ".000s\n";
            }
            std::signal(SIGALRM, timeLimitWhileReading);
            alarm(cmdOptions.getTimeLimit());
        }

        // parse the file: SNF clauses as they are, an LTL formula after
        // its translation into SNF (--snf, --ltl, --auto)
        std::string snf;   // the clauses, if not read from the file; parsed in place
        std::unique_ptr<TRPParser<Builder>> parserOwner;
        bool ltl = cmdOptions.getInputFormat() == InputFormat::ltl;
        std::string text;
        if (cmdOptions.getInputFormat() != InputFormat::snf)
        {
            std::ifstream in(cmdOptions.getFileName(), std::ios::binary);
            if (!in)
            {
                std::cerr << "Cannot open \"" << cmdOptions.getFileName() << "\"" << std::endl;
                return 1;
            }
            text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            if (cmdOptions.getInputFormat() == InputFormat::automatic)
                ltl = !Ltl::looksLikeSnf(text);
        }
        if (ltl)
        {
            Ltl::Options translation;   // -r -s
            translation.safeNames = true;
            translation.syntax = cmdOptions.getLtlSyntax() == LtlSyntax::spot ? Ltl::Syntax::Spot
                : cmdOptions.getLtlSyntax() == LtlSyntax::nusmv ? Ltl::Syntax::NuSMV : Ltl::Syntax::Trp;
            if (cmdOptions.isLtlLegacy())
                translation.improvements = Ltl::Improvements();
            try
            {
                snf = Ltl::translate(text, translation);
            }
            catch (const Ltl::Error& e)
            {
                std::cerr << "LTL input: " << e.what() << std::endl;
                return 1;
            }
        }
        else if (cmdOptions.getInputFormat() == InputFormat::automatic)
        {
            // not from the file again: a pipe can only be read once
            snf.swap(text);
        }
        if (cmdOptions.getInputFormat() != InputFormat::snf)
        {
            // (never empty: looksLikeSnf has seen a word, or it is a translation)
            FILE* input = fmemopen(&snf[0], snf.size(), "r");
            if (!input)
            {
                std::cerr << "Cannot read the clauses from memory" << std::endl;
                return 1;
            }
            parserOwner.reset(new TRPParser<Builder>(input, cmdOptions.getOrderFileName()));
        }
        else
        {
            parserOwner.reset(new TRPParser<Builder>(cmdOptions.getFileName(),
                                     cmdOptions.getOrderFileName()));
        }
        TRPParser<Builder>& parser = *parserOwner;
        if(parser.parseOk())
        {
            //get the set of clauses
        ClauseSet clauseSet = parser.getClauseSet();
        // construct the prover object (for convinience, first, I 
        // give a name to the type
        using Prover = TemporalProver::Prover<ClauseSet,
          TemporalProver::LoopList<ClauseSet>,
          TemporalProver::ClassicalRule<ClauseSet>>;
    
        // then, make an instance)
        Prover prover(clauseSet);
        // dumping ClauseSet (if required)
        if(cmdOptions.isShowInput())
        {
            std::cout << "At the begining.." << std::endl;
            prover.getClauseSet().dump(std::cout);
            std::cout << std::endl;
        }
        // end dumping
        
        // this captures ^C if a user presses it. 
        // allows to see prover statistics on the fly
        HandleSIGINT<Timer, Prover> handleSIGINT(&timer, &prover);
        
        // profiling and the time limit (see interrupthandler.h)
        Profiling::counters().printProfile = cmdOptions.isProfile();
        Profiling::counters().printStatistics = !cmdOptions.isQuiet();
        Profiling::counters().timeLimit = cmdOptions.getTimeLimit();

        // call the prover
        timer.start();
#ifdef TRP_HAVE_CADICAL
        // the lasso search (on unless --no-lasso) looks for a model in a
        // thread of its own; the first of the two to finish answers
        std::unique_ptr<TemporalProver::LassoSearch> lasso;
        if (cmdOptions.isLassoOnly())
        {
            // for testing the lasso search on its own: no prover. This
            // thread waits and handles ^C and the time limit.
            TemporalProver::LassoSearch only(TemporalProver::makeLassoProblem(clauseSet),
                    cmdOptions.getLassoOnly());
            bool found = false;
            int foundLength = 0;
            only.start([&found, &foundLength](int length, int) { found = true; foundLength = length; });
            while (!only.isFinished())
            {
                SignalHandling::processPending();
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            only.wait();
            alarm(0);
            std::cout << (found ? "Satisfiable" : "Unknown") << std::endl;
            if (!cmdOptions.isQuiet())
            {
                std::cout << "Lasso search: " << (found ? "model of length " : "no model up to length ")
                    << (found ? foundLength : only.getBound())
                    << (!found && only.isFull() ? " (stopped at its memory limit)" : "")
                    << std::endl;
            }
            return 0;
        }
        if (cmdOptions.isLasso())
        {
            lasso.reset(new TemporalProver::LassoSearch(
                        TemporalProver::makeLassoProblem(clauseSet)));
            const bool quiet = cmdOptions.isQuiet();
            const bool profile = cmdOptions.isProfile();
            const auto start = std::chrono::steady_clock::now();
            lasso->start([quiet, profile, start](int length, int loop)
                {
                    if (SignalHandling::answered().test_and_set())
                    {
                        return;
                    }
                    const double seconds = std::chrono::duration<double>(
                            std::chrono::steady_clock::now() - start).count();
                    std::cout << "Satisfiable" << std::endl;
                    if (!quiet)
                    {
                        std::cout << "Elapsed time " << std::fixed << std::setprecision(3)
                            << seconds << "s" << std::endl;
                        std::cout << "Lasso search: model of length " << length
                            << ", loop from state " << loop << std::endl;
                    }
                    if (profile)
                    {
                        std::cout << "Profile: lasso-length " << length << std::endl;
                    }
                    std::cout.flush();
                    std::_Exit(0);
                });
        }
#endif
        bool result = prover.search(cmdOptions);
#ifdef TRP_HAVE_CADICAL
        if (SignalHandling::answered().test_and_set())
        {
            // the lasso search or the counting thread is reporting
            SignalHandling::waitForTheEnd();
        }
        if (lasso)
        {
            lasso->stop();
        }
        prover.stopThreads();
#endif
        alarm(0);
        timer.stop();
    
        std::cout << (result?"Unsatisfiable":"Satisfiable") << std::endl;     
        if(!cmdOptions.isQuiet())
        {
            std::cout << "Elapsed time " << std::fixed << std::setprecision(3) << timer.elapsedSeconds() << "s" << std::endl;
            // statistics:
#ifdef COLLECT_STAT
            prover.outputStatistics(std::cout);
#endif // COLLECT_STAT
#ifdef TRP_HAVE_CADICAL
            if (lasso)
            {
                std::cout << "Lasso search: no model up to length "
                    << lasso->getBound()
                    << (lasso->isFull() ? " (stopped at its memory limit)" : "")
                    << std::endl;
            }
#endif
        }
        if(cmdOptions.isProfile())
        {
            prover.outputProfile(std::cout);
        }
        // dumping ClauseSet (if needed)
        if(cmdOptions.isShowResult())
        {
            std::cout << "At the end.." << std::endl;
            prover.getClauseSet().dump(std::cout);
            std::cout << std::endl;
        }
        // end dumping
        return 0;
        }
        else
        {
            return 1;
        }
    }
    catch(const char * ex)
    {
        std::cerr << ex << std::endl;
        exit(1);
    }
    catch (const std::string& s) 
    {
        std::cerr << s << std::endl;
        exit(1);
    }
    catch (Exceptions::EmptyClauseInInput &e)
    {
        std::cout << ("Unsatisfiable") << std::endl;     
        std::cout << ("Empty clause in the input") << std::endl;     
    }
    catch (Exceptions::Exception &e)
    {
        // a wrong option, an input error or (debug) a failed assertion:
        // there is no answer, so say so in the exit status too
        std::cerr << e.module() << ": " << e.what() << std::endl;
        return 1;
    }
    // basically, we never reach this point, 
    // put here in order to switch off warnings
    return 0;
}
