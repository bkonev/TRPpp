/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Loops found by walking forward from the initial       * */
/* *  states                                                * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __LOOPWALK_H__
#define __LOOPWALK_H__

#ifdef TRP_HAVE_CADICAL

#include <algorithm>
#include <set>
#include <vector>
#include "temporal_resolution/reachability.h"

namespace TemporalProver
{
    // Every goal g_1, ..., g_m (literals) holds infinitely often in every
    // model. The walk goes from an initial state to a state with some goal,
    // on to one with another goal, until all have been met, and then starts
    // another round. Let x be its last state.
    //  - When x has no successor, step resolution gives a universal clause
    //    that excludes x and states like it.
    //  - When no state with g_j can be reached from x, IC3 gives a set I of
    //    clauses, true at x and preserved by every step, such that no
    //    state of I with g_j has a successor: a loop for g_j. No model visits a
    //    state of I, so one of the clauses of I is false in every state
    //    ("exclusion").
    // Either way the walk goes back to its last state that is left. When no
    // initial state is left, the clause set is unsatisfiable. When the walk comes
    // back to a state and has met all goals since, it has found a model.
    //
    // Only loops that matter are looked for: those with a state that can be
    // reached. (For one goal this is the algorithm rlive of Xia, Cimatti,
    // Griggio and Li, CAV 2024.) The exclusions also help the counting rule, since every
    // loop lowers the number of rounds that are possible. See
    // doc/hybrid_ideas/J_loop_walk.md.
    template<typename InputClause>
    class LoopWalk
    {
    public:
        typedef Reachability<InputClause> Engine;
        typedef typename Engine::PLit PLit;
        typedef typename Engine::Cube Cube;

        // every state of a model is in one of the cubes. goal: the literal
        // of the loop, or 0 for states without a successor
        struct Exclusion
        {
            PLit goal;
            std::vector<Cube> cubes;
        };

        explicit LoopWalk(CaDiCaL::Terminator* terminator)
        : myEngine(terminator)
        { }

        unsigned long loops = 0, deadEnds = 0, moves = 0;
        unsigned long calls() const { return myEngine.calls; }

        const std::vector<Exclusion>& exclusions() const { return myExclusions; }

        // after run has returned 1: the states of the model, with the
        // values of the propositions by number; after the last comes
        // states[loop]
        std::vector<std::vector<bool>> states;
        size_t loop = 0;

        // n: the number of propositions
        void
        load(int n, std::vector<InputClause> clauses, const std::vector<PLit>& goals)
        {
            myGoals = goals;
            myActivity.assign(goals.size(), 0);
            myFirst = n + 1;
            // b_j: g_j held at the previous moment
            for (size_t j = 0; j < goals.size(); ++j)
            {
                const PLit b = myFirst + static_cast<int>(j);
                InputClause c;
                c.kind = InputClause::step;
                c.id = -1;
                c.now.assign(1, -goals[j]);
                c.next.assign(1, b);
                clauses.push_back(c);
                c.now.assign(1, goals[j]);
                c.next.assign(1, -b);
                clauses.push_back(c);
            }
            myEngine.load(n + static_cast<int>(goals.size()), clauses, std::vector<int>());
        }

        // 0: unsatisfiable, 1: a model exists, -1: stopped, by the
        // terminator or after callLimit more calls of the solver; the walk
        // can then go on
        int
        run(unsigned long callLimit)
        {
            myEngine.limit = myEngine.calls + callLimit;
            while (true)
            {
                if (myTrail.empty())
                {
                    Cube state;
                    const int r = myEngine.initialState(state);
                    if (r != 10) return r == 20 ? 0 : -1;
                    Position first;
                    first.state = forget(state);
                    first.seen.assign(myGoals.size(), 0);
                    myTrail.push_back(first);
                }
                if (!mySearching) myTarget = choose(myTrail.back());
                const size_t j = myTarget;
                const PLit target = myFirst + static_cast<int>(j);
                if (!mySearching)
                {
                    Cube core;
                    const int r = myEngine.successor(myTrail.back().state, core);
                    if (r == 0) return -1;
                    if (r == 20)
                    {
                        ++deadEnds;
                        std::vector<Cube> cubes;
                        for (PLit p : core) cubes.push_back(Cube(1, -p));
                        if (!exclude(0, cubes)) return 0;
                        continue;
                    }
                    if (myTrail.back().frames.start.empty())
                        myEngine.start(myTrail.back().state);
                    else
                        myEngine.resume(myTrail.back().frames);
                    mySearching = true;
                }
                const int r = myEngine.prove(target);
                if (r < 0) return -1;
                if (r == 0)
                {
                    std::vector<Cube> cubes;
                    if (!myEngine.inductiveCore(target, cubes)) return -1;
                    ++loops;
                    mySearching = false;
                    myActivity[j] += (myBump *= 1.05);
                    if (myBump > 1e100)
                    {
                        for (double& a : myActivity) a *= 1e-100;
                        myBump = 1;
                    }
                    if (!exclude(myGoals[j], cubes)) return 0;
                    continue;
                }
                Position next;
                if (!myEngine.follow(next.state, next.passed)) return -1;
                ++moves;
                mySearching = false;
                myTrail.back().frames = myEngine.frames();
                next.state = forget(next.state);
                visit(next, myTrail.back().seen);
                // the same state again, with all goals on the way?
                std::vector<char> between = next.visited;
                size_t missing = 0;
                for (char v : between) if (!v) ++missing;
                myTrail.push_back(std::move(next));
                for (size_t i = myTrail.size() - 1; i-- > 0; )
                {
                    if (missing == 0 && myTrail[i].state == myTrail.back().state)
                    {
                        for (size_t k = 0; k < myTrail.size(); ++k)
                        {
                            states.insert(states.end(), myTrail[k].passed.begin(), myTrail[k].passed.end());
                            if (k == i) loop = states.size();
                        }
                        return 1;
                    }
                    if (missing)
                        for (size_t g = 0; g < between.size(); ++g)
                            if (!between[g] && myTrail[i].visited.size() && myTrail[i].visited[g])
                            {
                                between[g] = 1;
                                --missing;
                            }
                }
            }
        }

    private:
        struct Position
        {
            Cube state;                 // the state propositions
            std::vector<char> seen;     // the goals met in this round
            std::vector<char> visited;  // those met since the last position
            // the states from the last position up to this one, without it
            std::vector<std::vector<bool>> passed;
            typename Engine::Frames frames; // of the search from here, if it has begun
        };

        Engine myEngine;
        std::vector<PLit> myGoals;
        int myFirst = 0;                    // b_1
        std::vector<Position> myTrail;
        size_t myTarget = 0;
        // how often there was a loop for each goal; recent ones count more
        std::vector<double> myActivity;
        double myBump = 1;
        bool mySearching = false;           // from the last position; the frames are its own
        std::vector<Exclusion> myExclusions;

        // The goal to look for next: of those missing in this round, the one
        // that had most loops. What fails, fails soon
        size_t
        choose(const Position& x) const
        {
            size_t best = myGoals.size();
            for (size_t j = 0; j < myGoals.size(); ++j)
                if (!x.seen[j] && (best == myGoals.size() || myActivity[j] > myActivity[best])) best = j;
            return best;
        }

        // the goals on the way to the position, after those seen before
        void
        visit(Position& position, const std::vector<char>& seen) const
        {
            position.visited.assign(myGoals.size(), 0);
            position.seen = seen;
            bool all = true;
            for (size_t g = 0; g < myGoals.size(); ++g)
            {
                for (const std::vector<bool>& state : position.passed)
                    if (state[static_cast<size_t>(std::abs(myGoals[g]))] == (myGoals[g] > 0))
                    {
                        position.visited[g] = position.seen[g] = 1;
                        break;
                    }
                if (!position.seen[g]) all = false;
            }
            if (all) position.seen.assign(myGoals.size(), 0);   // a new round
        }

        // the past goals do not matter for what comes
        Cube
        forget(Cube state) const
        {
            for (PLit& p : state)
                if (p >= myFirst && p < myFirst + static_cast<int>(myGoals.size())) p = -p;
            return state;
        }

        // false: no state is left
        bool
        exclude(PLit goal, const std::vector<Cube>& cubes)
        {
            myExclusions.push_back(Exclusion{goal, cubes});
            if (cubes.empty()) return false;
            myEngine.addExclusion(cubes);
            size_t left = 0;
            while (left < myTrail.size() && isIn(cubes, myTrail[left].state)) ++left;
            // (the last position always goes)
            myTrail.resize(std::min(left, myTrail.size() - 1));
            return true;
        }

        // is the state (sorted by proposition) in one of the cubes?
        static bool
        isIn(const std::vector<Cube>& cubes, const Cube& state)
        {
            const std::set<PLit> literals(state.begin(), state.end());
            for (const Cube& cube : cubes)
            {
                bool in = true;
                for (PLit p : cube) if (!literals.count(p)) { in = false; break; }
                if (in) return true;
            }
            return false;
        }
    };
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __LOOPWALK_H__
