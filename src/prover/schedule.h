/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  The order of the breadth-first loop searches          * */
/* *  (doc/hybrid_ideas/F_literal_loops.md)                 * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __SCHEDULE_H__
#define __SCHEDULE_H__

#include <algorithm>
#include <cstddef>
#include <limits>
#include <vector>

namespace TemporalProver
{
    // A search for a loop for one goal can take exponential time, even when
    // there is an easy loop for another goal. So the searches are stopped
    // after a number of resolvents, and are run again with a larger limit
    // only when no goal gives anything new.
    //
    // The limits go up in levels L, 4L, 16L, ... A level has two parts: in
    // the first, every goal gets up to L resolvents. In the second, the goals
    // get 3mL together, but one after the other: the first goal can use all
    // of it. Here m is the number of goals that were not done when the
    // clause set changed last. (Not of those that are not done now: they can
    // become fewer as fast as L grows. Then the second part stays the same,
    // and is spent on the same goal again at every level.) A goal that is
    // the only one left has no limit. So compared with searches without
    // limits, in the same order, the search spends at most a constant factor
    // more, however many goals there are (Theorem 2 of the note).
    //
    // A goal searched to the end without anything new is not searched again
    // until the clause set changes; one that was stopped is not searched
    // again with the same limit even then: another goal may be easier now.
    // But if it was stopped in the second part, with a much larger limit
    // than L, a new clause may have made it easy: then the first part of
    // the next level tries it again. The level does not go down. Each limit
    // is reached in the end, so no loop is missed. (A search that was
    // stopped goes on where it was if the clause set has not changed, see
    // LoopList::search.)
    class LoopSchedule
    {
    public:
        // first: the limit L of the first level; 0 for searches without
        // limits
        explicit LoopSchedule(unsigned long first = 0)
        : myLevel(first)
        { }

        void
        startRound()
        {
            ++myRound;
            myPending = 0;
            myUnfinished = false;
        }

        // the clause set has not changed since the goal was searched to the
        // end
        bool
        isDone(std::size_t goal, unsigned long version) const
        {
            return goal < myGoals.size() && myGoals[goal].done
                && myGoals[goal].version == version;
        }

        // The resolvents that a search for this goal may generate now (0:
        // no limit). False if the goal has had a search as long already.
        // version: of the clause set
        bool
        mayGenerate(std::size_t goal, unsigned long version, unsigned long& limit)
        {
            limit = 0;
            if (myLevel == 0)
                return true;
            Goal& g = at(goal);
            if (g.round != myRound)
            {
                // (several eventuality clauses can have the same goal)
                g.round = myRound;
                ++myPending;
            }
            limit = mySecondPart ? myLeft : myLevel;
            const bool easierNow = !mySecondPart && g.stoppedVersion != version;
            if ((easierNow ? g.stoppedLevel : g.stoppedAfter) < limit)
                return true;
            myUnfinished = true;
            return false;
        }

        // the search was stopped at the limit
        void
        stopped(std::size_t goal, unsigned long version, unsigned long limit)
        {
            Goal& g = at(goal);
            g.stoppedAfter = limit;
            g.stoppedLevel = myLevel;
            g.stoppedVersion = version;
            myUnfinished = true;
            use(limit);
        }

        // it was not
        void
        ended(std::size_t goal, unsigned long version, unsigned long resolvents)
        {
            Goal& g = at(goal);
            g.done = true;
            g.version = version;
            use(resolvents);
        }

        // After a round. True if the search must go on: there is something
        // new, or a goal has not been searched to the end.
        bool
        endRound(bool somethingNew)
        {
            if (somethingNew)
            {
                mySecondPart = false;
                myPendingAtFirst = 0;
                return true;
            }
            if (!myUnfinished)
                return false;
            myPendingAtFirst = std::max(myPendingAtFirst, myPending);
            if (myPending == 1)
            {
                // nothing can change before this goal has been searched to
                // the end
                mySecondPart = true;
                myLeft = std::numeric_limits<unsigned long>::max();
            }
            else if (!mySecondPart)
            {
                mySecondPart = true;
                myLeft = times(times(myLevel, myPendingAtFirst), 3);
            }
            else
            {
                mySecondPart = false;
                myLevel = times(myLevel, 4);
            }
            return true;
        }

    private:
        struct Goal
        {
            unsigned long stoppedAfter = 0;     // the last limit
            unsigned long stoppedLevel = 0;     // and the level it was in
            unsigned long stoppedVersion = 0;   // for this clause set
            bool done = false;
            unsigned long version = 0;
            unsigned long round = 0;            // the last one that counted it
        };

        std::vector<Goal> myGoals;
        unsigned long myLevel;
        bool mySecondPart = false;
        unsigned long myLeft = 0;       // of the second part
        unsigned long myRound = 0;
        // in this round
        std::size_t myPending = 0;      // goals that were not done
        bool myUnfinished = false;      // one of them still is not
        // myPending of the first round since something was new (m above)
        std::size_t myPendingAtFirst = 0;

        Goal&
        at(std::size_t goal)
        {
            if (goal >= myGoals.size())
                myGoals.resize(goal + 1);
            return myGoals[goal];
        }

        void
        use(unsigned long resolvents)
        {
            if (mySecondPart)
                myLeft -= std::min(myLeft, resolvents);
        }

        static unsigned long
        times(unsigned long a, unsigned long b)
        {
            const unsigned long most = std::numeric_limits<unsigned long>::max();
            return a > most / b ? most : a * b;
        }
    };
} // namespace TemporalProver

#endif // __SCHEDULE_H__
