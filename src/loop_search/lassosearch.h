/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Lasso search: bounded search for an ultimately        * */
/* *  periodic model with a SAT solver, run next to the     * */
/* *  prover in a thread of its own (unless --no-lasso)     * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __LASSOSEARCH_H__
#define __LASSOSEARCH_H__

#ifdef TRP_HAVE_CADICAL

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <vector>
#include <cadical.hpp>
#include "proof/model.h"
#include "misc/memoryguard.h"

namespace TemporalProver
{
    // A problem in SNF as plain data, so that the search thread shares
    // nothing with the prover. A literal is +(k+1) or -(k+1) for
    // proposition number k.
    struct LassoProblem
    {
        int propositions = 0;
        std::vector<std::string> names;
        std::vector<std::vector<int>> initial;
        std::vector<std::vector<int>> universal;
        struct Step
        {
            std::vector<int> now;
            std::vector<int> next;
        };
        std::vector<Step> steps;
        // always(D or sometime(goal)); sometime includes the present
        struct Eventuality
        {
            std::vector<int> d;
            int goal;
        };
        std::vector<Eventuality> eventualities;
        bool emptyClause = false;
    };

    template<typename ClauseSet>
    LassoProblem
    makeLassoProblem(const ClauseSet& clauseSet)
    {
        LassoProblem problem;
        std::unordered_map<long, int> index;
        auto lit = [&](const typename ClauseSet::Literal& l)
        {
            const long id = static_cast<long>(l.getProposition().getId());
            auto i = index.find(id);
            int k;
            if (i == index.end())
            {
                k = problem.propositions++;
                index[id] = k;
                problem.names.push_back(l.getProposition().getName());
            }
            else
            {
                k = i->second;
            }
            return l.isPositive() ? k + 1 : -(k + 1);
        };
        typedef PropositionalProver::Attribute Attribute;
        for (auto i = clauseSet.begin(); i != clauseSet.end(); ++i)
        {
            const auto& clause = *i;
            if (clause->size() == 0)
            {
                problem.emptyClause = true;
                continue;
            }
            std::vector<int> init, now, next;
            bool initial = false;
            for (auto j = clause->begin(); j != clause->end(); ++j)
            {
                switch (j->getAttribute().getType())
                {
                    case Attribute::initial:
                        initial = true;
                        init.push_back(lit(*j));
                        break;
                    case Attribute::universal:
                    case Attribute::step_now:
                        now.push_back(lit(*j));
                        break;
                    case Attribute::step_next:
                        next.push_back(lit(*j));
                        break;
                }
            }
            if (initial)
                problem.initial.push_back(init);
            else if (next.empty())
                problem.universal.push_back(now);
            else
                problem.steps.push_back(LassoProblem::Step{now, next});
        }
        for (auto i = clauseSet.eventuality_begin(); i != clauseSet.eventuality_end(); ++i)
        {
            LassoProblem::Eventuality e;
            for (auto j = i->present_begin(); j != i->present_end(); ++j)
                e.d.push_back(lit(*j));
            e.goal = lit(i->getEventuality());
            problem.eventualities.push_back(e);
        }
        return problem;
    }

    // Looks for a lasso s_0 ... s_{k-1} with a back edge from s_{k-1} to
    // some s_l, for k = 1, 2, ..., with one incremental solver:
    //   - the initial clauses at s_0, the universal clauses at every s_i;
    //   - now(c)(s_i) or next(c)(s_{i+1}) for every step c and i < k-1;
    //   - L, a copy of the loop start: lambda_l implies L = s_l, and the
    //     steps from s_{k-1} to L (only for the current k);
    //   - for each eventuality D or sometime(g) and each i: D(s_i) or
    //     f_{g,i}, where f_{g,i} implies g(s_i) or f_{g,i+1}, and at the
    //     last position g(s_{k-1}) or "g holds somewhere in the loop".
    // Any model is a lasso that satisfies the problem: every position
    // after the last one is a position of the loop again.
    class LassoSearch
    {
    public:
        // maxLength: give up after this length (0: no limit). The search
        // also gives up once the encoding holds maxLiterals literals: every
        // state adds as many literals as the problem has, so without a
        // limit a long run would fill the memory with states. The clauses
        // the solver learns are not counted there; maxMemory (bytes, for
        // the whole process, see MemoryGuard) covers them.
        explicit LassoSearch(const LassoProblem& problem, int maxLength = 0,
                long maxLiterals = 20000000, unsigned long maxMemory = 1ul << 30)
        : myProblem(problem), myMaxLength(maxLength), myMaxLiterals(maxLiterals),
          myMemory(maxMemory)
        { }

        ~LassoSearch()
        {
            stop();
        }

        // starts the search in a thread; found is called (in that thread)
        // with the length and the start of the loop when a model is found.
        // The prover does not depend on this search: if there is no thread
        // or no memory for it, it ends without a model.
        template<typename Found>
        void
        start(Found found)
        {
            try
            {
                myThread = std::thread([this, found]() {
                        int length = 0, loop = 0;
                        bool model = false;
                        try
                        {
                            model = run(length, loop);
                        }
                        catch (const std::bad_alloc&)
                        {
                            myFull = true;
                        }
                        if (model)
                            found(length, loop);
                        myFinished = true;
                    });
            }
            catch (const std::system_error&)
            {
                myFinished = true;
            }
        }

        // whether the search has ended (and found has returned)
        bool
        isFinished() const { return myFinished; }

        // waits for the search to end by itself
        void
        wait()
        {
            if (myThread.joinable())
                myThread.join();
        }

        void
        stop()
        {
            myStop = true;
            if (myThread.joinable())
                myThread.join();
        }

        // after found has been called
        const Proofs::Model&
        getModel() const { return myModel; }

        // there is no model up to this length
        int
        getBound() const { return myBound; }

        // whether the search gave up because of its memory limits
        bool
        isFull() const { return myFull; }

    private:
        struct Terminator : public CaDiCaL::Terminator
        {
            const MemoryGuard* memory;
            std::atomic<bool>* stop;
            std::atomic<bool>* full;
            std::chrono::steady_clock::time_point next;
            bool
            terminate() override
            {
                if (stop->load())
                    return true;
                const auto now = std::chrono::steady_clock::now();
                if (now < next)
                    return false;
                next = now + std::chrono::milliseconds(10);
                if (!memory->exceeded())
                    return false;
                *full = true;
                return true;
            }
        };

        LassoProblem myProblem;
        Proofs::Model myModel;
        int myMaxLength;
        long myMaxLiterals;
        MemoryGuard myMemory;
        std::thread myThread;
        std::atomic<bool> myStop{false};
        std::atomic<int> myBound{0};
        std::atomic<bool> myFull{false};
        std::atomic<bool> myFinished{false};

        // the literals one more state adds for good (the clauses that hold
        // for one length only are removed again)
        long
        literalsPerState() const
        {
            const long n = myProblem.propositions;
            long count = 6 * n + 2;                      // lambda, inLoop
            for (const auto& c : myProblem.universal)
                count += static_cast<long>(c.size()) + 1;
            for (const auto& c : myProblem.steps)
                count += static_cast<long>(c.now.size() + c.next.size()) + 1;
            for (const auto& e : myProblem.eventualities)
                count += static_cast<long>(e.d.size()) + 2;
            std::set<int> goals;
            for (const auto& e : myProblem.eventualities)
                goals.insert(e.goal);
            count += 13 * static_cast<long>(goals.size()); // f, seen
            return count;
        }

        bool
        run(int& length, int& loop)
        {
            if (myProblem.emptyClause)
                return false;
            CaDiCaL::Solver solver;
            Terminator terminator;
            terminator.memory = &myMemory;
            terminator.stop = &myStop;
            terminator.full = &myFull;
            solver.connect_terminator(&terminator);
            const int n = myProblem.propositions;
            auto fresh = [&]() { return solver.declare_more_variables(1); };
            std::vector<std::vector<int>> state;          // state[i][p]
            std::vector<int> loopCopy(n);                  // L
            for (int p = 0; p < n; ++p)
                loopCopy[p] = fresh();
            std::vector<int> lambda, inLoop;
            // eventuality goals: one chain per distinct goal literal
            std::map<int, int> goalIndex;
            for (const auto& e : myProblem.eventualities)
                goalIndex.emplace(e.goal, static_cast<int>(goalIndex.size()));
            std::vector<int> goals(goalIndex.size());
            for (const auto& g : goalIndex)
                goals[g.second] = g.first;
            std::vector<std::vector<int>> f(goals.size());     // f[g][i]
            std::vector<std::vector<int>> seen(goals.size());  // g in loop at some j <= i
            auto at = [&](int i, int p) { return p > 0 ? state[i][p - 1] : -state[i][-p - 1]; };
            auto atL = [&](int p) { return p > 0 ? loopCopy[p - 1] : -loopCopy[-p - 1]; };
            const long perState = literalsPerState();
            long literals = 0;
            for (int k = 1; !myStop && (myMaxLength == 0 || k <= myMaxLength); ++k)
            {
                literals += perState;
                if ((myMaxLiterals > 0 && k > 1 && literals > myMaxLiterals)
                        || myMemory.exceeded())
                {
                    myFull = true;
                    return false;
                }
                const int i = k - 1;
                state.emplace_back(n);
                for (int p = 0; p < n; ++p)
                    state[i][p] = fresh();
                if (i == 0)
                {
                    for (const auto& c : myProblem.initial)
                    {
                        for (int p : c) solver.add(at(0, p));
                        solver.add(0);
                    }
                }
                for (const auto& c : myProblem.universal)
                {
                    for (int p : c) solver.add(at(i, p));
                    solver.add(0);
                }
                if (i > 0)
                {
                    for (const auto& c : myProblem.steps)
                    {
                        for (int p : c.now) solver.add(at(i - 1, p));
                        for (int p : c.next) solver.add(at(i, p));
                        solver.add(0);
                    }
                }
                // lambda_i: the loop starts at s_i; then L = s_i
                lambda.push_back(fresh());
                for (int p = 1; p <= n; ++p)
                {
                    solver.clause(-lambda[i], -at(i, p), atL(p));
                    solver.clause(-lambda[i], at(i, p), -atL(p));
                }
                // inLoop_i: some lambda_l with l <= i
                inLoop.push_back(fresh());
                if (i == 0)
                    solver.clause(-inLoop[0], lambda[0]);
                else
                    solver.clause(-inLoop[i], inLoop[i - 1], lambda[i]);
                for (size_t g = 0; g < goals.size(); ++g)
                {
                    f[g].push_back(fresh());
                    if (i > 0)
                        solver.clause(-f[g][i - 1], at(i - 1, goals[g]), f[g][i]);
                    // seen[g][i]: g holds at a position j <= i of the loop
                    seen[g].push_back(fresh());
                    const int here = fresh();
                    solver.clause(-here, at(i, goals[g]));
                    solver.clause(-here, inLoop[i]);
                    if (i == 0)
                        solver.clause(-seen[g][0], here);
                    else
                        solver.clause(-seen[g][i], seen[g][i - 1], here);
                }
                for (const auto& e : myProblem.eventualities)
                {
                    for (int p : e.d) solver.add(at(i, p));
                    solver.add(f[goalIndex[e.goal]][i]);
                    solver.add(0);
                }
                // the clauses for this k only
                const int act = fresh();
                for (const auto& c : myProblem.steps)
                {
                    solver.add(-act);
                    for (int p : c.now) solver.add(at(i, p));
                    for (int p : c.next) solver.add(atL(p));
                    solver.add(0);
                }
                solver.add(-act);
                for (int l = 0; l <= i; ++l) solver.add(lambda[l]);
                solver.add(0);
                for (size_t g = 0; g < goals.size(); ++g)
                {
                    solver.add(-act);
                    solver.add(-f[g][i]);
                    solver.add(at(i, goals[g]));
                    solver.add(seen[g][i]);
                    solver.add(0);
                }
                solver.assume(act);
                const int result = solver.solve();
                if (result == 10)
                {
                    length = k;
                    myModel.names = myProblem.names;
                    for (const std::vector<int>& s : state)
                    {
                        myModel.states.push_back(std::vector<bool>());
                        for (int v : s) myModel.states.back().push_back(solver.val(v) > 0);
                    }
                    loop = 0;
                    for (int l = 0; l <= i; ++l)
                    {
                        if (solver.val(lambda[l]) > 0)
                        {
                            loop = l;
                            break;
                        }
                    }
                    myModel.loop = static_cast<size_t>(loop);
                    return true;
                }
                if (result != 20)
                    return false;   // stopped: length k is not decided
                myBound = k;
                solver.clause(-act);
            }
            return false;
        }
    };
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __LASSOSEARCH_H__
