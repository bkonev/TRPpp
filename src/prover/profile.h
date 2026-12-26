/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Profiling counters for the temporal proof search      * */
/* *                                                        * */
/* *  Printed with --profile. They show where the run time   * */
/* *  goes: the initial step saturation, loop search and    * */
/* *  the step saturation after each loop, together with    * */
/* *  the number and size of loop searches.                 * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __PROFILE_H__
#define __PROFILE_H__

#include <chrono>
#include <iomanip>
#include <iostream>

namespace Profiling
{
    enum Phase
    {
        noPhase = 0,
        initialSaturation,  // step saturation before any loop search
        loopSearch,         // LoopList construction and search
        loopSaturation,     // step saturation after a temporal resolution step
        numberOfPhases
    };

    struct Counters
    {
        typedef std::chrono::steady_clock Clock;

        double seconds[numberOfPhases];
        Phase phase;
        Clock::time_point phaseStart;

        unsigned long rounds;               // rounds of the main loop
        unsigned long loopSearches;
        unsigned long successfulLoopSearches;
        unsigned long loopIterations;       // BFS iterations, all searches
        unsigned long maxLoopIterations;    // BFS iterations, worst search
        unsigned long currentLoopIterations;
        unsigned long loopClauses;          // clauses in the found loops
        unsigned long maxLoopClauses;
        unsigned long loopSearchResolvents; // resolvents generated in loop search
        unsigned long stoppedLoopSearches = 0;  // at their limit (schedule.h)
        unsigned long literalLoops = 0;     // used; not among the loop searches
        unsigned long candidateLoops = 0;   // used; among the successful ones
        unsigned long partialListLoops = 0; // of these: from a stopped iteration
        unsigned long stoppedSaturations = 0;   // at their limit (search.h)
        unsigned long finishedSaturations = 0;  // of those, later
        // --relevant-loops (see loop_search/loopsearch.h); with "count"
        // the numbers say what "candidates" would do at that point
        bool relevantLoops = false;                 // print the counters below
        unsigned long relevantCandidates = 0;       // loop candidates tested
        unsigned long relevantDropped = 0;          // found irrelevant
        unsigned long relevantEmptyIterations = 0;  // iterations with candidates, all irrelevant
        unsigned long relevantStopped = 0;          // searches ended by such an iteration
        unsigned long relevantSkipped = 0;          // searches not run: no relevant state
        unsigned long relevantBaseRemoved = 0;      // lhs: step clauses taken out, summed over iterations
        unsigned long relevantDeleted = 0;          // lhs: clauses deleted in saturate that the left-hand-side check keeps
        unsigned long timeLimit;            // seconds, 0 = none
        bool printProfile;                  // --profile
        bool printStatistics;               // not --quiet

        Counters()
        : phase(noPhase), rounds(0), loopSearches(0),
          successfulLoopSearches(0), loopIterations(0), maxLoopIterations(0),
          currentLoopIterations(0), loopClauses(0), maxLoopClauses(0),
          loopSearchResolvents(0), timeLimit(0), printProfile(false),
          printStatistics(true)
        {
            for (int i = 0; i < numberOfPhases; ++i)
            {
                seconds[i] = 0;
            }
        }
    };

    inline Counters&
    counters()
    {
        static Counters c;
        return c;
    }

    inline void
    endPhase()
    {
        Counters& c = counters();
        if (c.phase != noPhase)
        {
            c.seconds[c.phase] += std::chrono::duration<double>(
                    Counters::Clock::now() - c.phaseStart).count();
            c.phase = noPhase;
        }
    }

    inline void
    startPhase(Phase phase)
    {
        endPhase();
        Counters& c = counters();
        c.phase = phase;
        c.phaseStart = Counters::Clock::now();
    }

    // Seconds spent in a phase so far, including a phase in progress
    inline double
    secondsIn(Phase phase)
    {
        const Counters& c = counters();
        double s = c.seconds[phase];
        if (c.phase == phase)
        {
            s += std::chrono::duration<double>(
                    Counters::Clock::now() - c.phaseStart).count();
        }
        return s;
    }

    inline void
    startLoopSearch()
    {
        startPhase(loopSearch);
        Counters& c = counters();
        ++c.loopSearches;
        c.currentLoopIterations = 0;
    }

    // called once per BFS iteration of a loop search
    inline void
    loopIteration()
    {
        Counters& c = counters();
        ++c.loopIterations;
        ++c.currentLoopIterations;
        if (c.currentLoopIterations > c.maxLoopIterations)
        {
            c.maxLoopIterations = c.currentLoopIterations;
        }
    }

    inline void
    endLoopSearch(bool found, unsigned long loopSize,
            unsigned long resolvents)
    {
        endPhase();
        Counters& c = counters();
        c.loopSearchResolvents += resolvents;
        if (found)
        {
            ++c.successfulLoopSearches;
            c.loopClauses += loopSize;
            if (loopSize > c.maxLoopClauses)
            {
                c.maxLoopClauses = loopSize;
            }
        }
    }

    // One "Profile: <key> <value>" line per counter. totalResolvents is
    // the number of resolvents of the whole run.
    inline void
    print(std::ostream& os, unsigned long totalResolvents)
    {
        const Counters& c = counters();
        os << std::fixed << std::setprecision(3);
        os << "Profile: initial-saturation-seconds " << secondsIn(initialSaturation) << std::endl;
        os << "Profile: loop-search-seconds " << secondsIn(loopSearch) << std::endl;
        os << "Profile: loop-saturation-seconds " << secondsIn(loopSaturation) << std::endl;
        os << "Profile: rounds " << c.rounds << std::endl;
        os << "Profile: loop-searches " << c.loopSearches << std::endl;
        os << "Profile: successful-loop-searches " << c.successfulLoopSearches << std::endl;
        os << "Profile: stopped-loop-searches " << c.stoppedLoopSearches << std::endl;
        os << "Profile: literal-loops " << c.literalLoops << std::endl;
        os << "Profile: candidate-loops " << c.candidateLoops << std::endl;
        os << "Profile: partial-list-loops " << c.partialListLoops << std::endl;
        os << "Profile: stopped-saturations " << c.stoppedSaturations << std::endl;
        os << "Profile: finished-saturations " << c.finishedSaturations << std::endl;
        os << "Profile: loop-iterations " << c.loopIterations << std::endl;
        os << "Profile: max-loop-iterations " << c.maxLoopIterations << std::endl;
        os << "Profile: loop-clauses " << c.loopClauses << std::endl;
        os << "Profile: max-loop-clauses " << c.maxLoopClauses << std::endl;
        os << "Profile: loop-search-resolvents " << c.loopSearchResolvents << std::endl;
        os << "Profile: total-resolvents " << totalResolvents << std::endl;
        if (c.relevantLoops)
        {
            os << "Profile: relevant-candidates " << c.relevantCandidates << std::endl;
            os << "Profile: relevant-dropped " << c.relevantDropped << std::endl;
            os << "Profile: relevant-empty-iterations " << c.relevantEmptyIterations << std::endl;
            os << "Profile: relevant-stopped-searches " << c.relevantStopped << std::endl;
            os << "Profile: relevant-skipped-searches " << c.relevantSkipped << std::endl;
            os << "Profile: relevant-left-out-clauses " << c.relevantBaseRemoved << std::endl;
            os << "Profile: relevant-deleted-clauses " << c.relevantDeleted << std::endl;
        }
        os << "Profile: in-phase " << c.phase << std::endl;
    }
} // namespace Profiling

#endif // __PROFILE_H__
