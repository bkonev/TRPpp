/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  The counting rule: k-liveness for rounds of the       * */
/* *  eventualities, with a checkable certificate           * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __COUNTINGRULE_H__
#define __COUNTINGRULE_H__

#ifdef TRP_HAVE_CADICAL

#include <algorithm>
#include <limits>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <new>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>
#include <cadical.hpp>
#include "getopt/options.h"
#include "proof/model.h"
#include "proof/writer.h"
#include "temporal_resolution/inductionrule.h"
#include "temporal_resolution/loopwalk.h"
#include "temporal_resolution/reachability.h"

namespace TemporalProver
{
    // Counters printed with the statistics when --counting is given
    struct CountingStatistics
    {
        bool applied = false;
        bool own = false;               // before saturation, with its own waiting literals
        bool thread = false;            // next to the prover (CountingThread)
        unsigned long eventualities = 0;
        unsigned long propositions = 0;
        unsigned long lastBound = 0;    // R that was tried last (from 1 on)
        int lastResult = 0;             // 0 proved, 1 reachable, -1 stopped
        unsigned long seeded = 0;       // Houdini invariants given to IC3
        unsigned long rounds = 0;       // the bound that was proved (0: none)
        unsigned long invariant = 0;    // clauses of the certificate
        unsigned long premises = 0;     // clauses of the database it rests on
        unsigned long solverCalls = 0;
        bool walk = false;              // with the loop walk
        unsigned long loops = 0;        // its loops, dead ends and moves
        unsigned long deadEnds = 0;
        unsigned long moves = 0;
        unsigned long exclusions = 0;   // that the certificate rests on
        unsigned long walkCalls = 0;
        bool model = false;             // the walk has found one
        bool rejected = false;          // the final check failed: nothing concluded
        bool checkStopped = false;      // no time for the final check
        bool certificateWritten = false;
        bool certificateLost = false;   // asked for, but not written
        bool concluded = false;
        double seconds = 0;
    };

    // The counting rule (k-liveness, Claessen and Soerensson, FMCAD 2012,
    // applied to the rounds of the eventualities).
    //
    // Let A be the database after augmentation, with the eventuality
    // literals l_1..l_m and their waiting literals w_1..w_m, and let
    // r_j = not w_j or l_j. In the canonical expansion of every model of the
    // input, r_j holds infinitely often: when w_j holds, l_j holds later
    // and r_j with it. A round is completed when every r_j has held since
    // the last round; flags d_j, local to the rule, remember the r_j seen:
    //   e_j <-> d_j or r_j,   q <-> e_1 and ... and e_m,
    //   d_j false initially,  next d_j <-> e_j and not q.
    // Latches c_1..c_R count the rounds:
    //   c_i false initially,  next c_i <-> c_i or (c_{i-1} and q), c_0 true.
    // These are definitions of new symbols, so every model of the input
    // gives a path of A with the counter that completes infinitely many
    // rounds and makes c_R true.
    //
    // Rule. If a clause set I over the propositions of A and the counter
    //   (initiation)  is implied in every initial state that has a
    //                 successor (initial, universal and step clauses of A
    //                 with the counter definitions),
    //   (consecution) is preserved by every step (I, the universal clauses
    //                 now and next, the step clauses and the counter), and
    //   (exclusion)   excludes c_R in every state with a successor,
    // then conclude the empty clause.
    //
    // The rule can also be applied before augmentation, even before the
    // first saturation (which may not end on large inputs). It then defines
    // waiting literals of its own, as augmentation would: for each
    // eventuality clause D or sometime l, the clauses D or l or w_l and
    // not w_l or next(l or w_l). The canonical expansion satisfies these
    // too, so the argument above is unchanged; the certificate lists the
    // eventuality clauses, and the checker rebuilds the definitions.
    //
    // I is found by forward IC3 on the target c_R (reachability.h), for
    // R = 1, 2, 3, ... up to a maximum. Initiation and consecution are
    // checked again by InductionRule::check, which names the premises;
    // exclusion by a separate solver call, which names its own. Like
    // initiation, exclusion only concerns states with a successor: a model
    // never visits another state. (When no state has a successor, I is
    // empty and exclusion alone refutes the clause set.)
    //
    // Loops. Next to IC3 for the counter, a walk from the initial states
    // looks for loops of the goals (loopwalk.h). Each gives a clause that is
    // true in every state of every model, over names for conjunctions of
    // literals. A gets these exclusions, and with them a smaller R can be
    // enough. If they leave no initial state, the clause set is refuted
    // without a counter. The walk also finds models. The two take turns, for
    // the same number of calls of the solver.
    //
    // A certificate in this form translates into a temporal resolution
    // refutation with R loops for the derived eventuality q: cut I by the
    // value of the counter into layers I_0..I_R; no state of I_R has a
    // successor, so step resolution excludes it, and each I_j and not q is
    // a loop once I_{j+1} is excluded (doc/hybrid_ideas/E_counting_and_loops.md,
    // Theorem 1). tools/check_counting.py checks a written certificate,
    // and these layer conditions, independently.
    template<typename ClauseSet>
    class CountingRule
    {
    public:
        typedef InductionRule<ClauseSet> Rule;
        typedef typename Rule::Waiting Waiting;

        // true: the empty clause may be concluded (getInfo says why).
        // The arguments are those of prepare and run.
        bool
        apply(const ClauseSet& clauseSet, const std::vector<Waiting>& waiting,
                double budget, unsigned long maxRounds,
                const std::string& certificateFile, bool own = false)
        {
            prepare(clauseSet, waiting, own);
            return run(budget, maxRounds, certificateFile);
        }

        // Copies what the rule needs. own: before augmentation, with
        // waiting literals of the rule's own, defined from the eventuality
        // clauses (waiting is ignored)
        void
        prepare(const ClauseSet& clauseSet, const std::vector<Waiting>& waiting,
                bool own);

        // The walk is only there with own waiting literals. only: no
        // counter, for testing
        void
        setWalk(bool on, bool only) { myWalkAllowed = on; myWalkOnly = only; }

        // after run has returned false: whether the walk has found a model
        // (over the propositions of the clause set)
        bool
        hasModel() const { return myStats.model; }

        const Proofs::Model&
        getModel() const { return myModel; }

        // Searches for the proof, on the copy only: nothing of the prover
        // is read, so this may run in another thread (stop then says when
        // to give up; without it, a signal does; and it only returns true
        // after taking SignalHandling::answered()). budget: seconds for the
        // search, noTimeLimit for no limit (the final check may take as long
        // again); maxRounds: the largest bound R tried; certificateFile:
        // where to write the certificate ("" for nowhere)
        bool
        run(double budget, unsigned long maxRounds,
                const std::string& certificateFile, StopCondition* stop = nullptr);

        const std::string&
        getInfo() const { return myInfo; }

        // after a success: the certificate, for the proof
        const Proofs::Counting&
        getProof() const { return myProof; }

        const CountingStatistics&
        getStatistics() const { return myStats; }

        void
        outputStatistics(std::ostream& os) const
        {
            os << (myStats.thread ? "Counting (thread): eventualities "
                    : myStats.own ? "Counting (before saturation): eventualities "
                                  : "Counting (after augmentation): eventualities ")
               << myStats.eventualities
               << ", propositions " << myStats.propositions
               << ", Houdini invariants " << myStats.seeded
               << ", bounds tried";
            if (myStats.lastBound == 0)
                os << " none";
            else
                os << " 1.." << myStats.lastBound << (myStats.lastResult == 0 ? " (proved)"
                        : myStats.lastResult == 1 ? " (reachable)" : " (stopped)");
            os << ", rounds proved " << myStats.rounds
               << ", certificate clauses " << myStats.invariant
               << " from " << myStats.premises << " premises"
               << (myStats.rejected ? " (REJECTED by the final check)" : "")
               << (myStats.checkStopped ? " (no time for the final check)" : "")
               << (myStats.certificateWritten ? ", certificate written" : "")
               << ", solver calls " << myStats.solverCalls
               << ", time " << myStats.seconds << "s" << std::endl;
            if (myStats.walk)
                os << "Loop walk: loops " << myStats.loops
                   << ", dead ends " << myStats.deadEnds
                   << ", moves " << myStats.moves
                   << (myStats.model ? ", model found" : "")
                   << ", exclusions used " << myStats.exclusions
                   << ", solver calls " << myStats.walkCalls << std::endl;
        }

    private:
        typedef typename Rule::PLit PLit;
        typedef typename Rule::Cube Cube;
        typedef typename Rule::InputClause InputClause;
        typedef typename ClauseSet::Proposition Proposition;

        // an eventuality clause D or sometime l, as literals
        struct Eventuality
        {
            std::vector<PLit> present;
            PLit goal;
        };

        Rule myRule;
        CountingStatistics myStats;
        bool myWalkAllowed = true, myWalkOnly = false;
        Proofs::Model myModel;
        std::string myInfo;
        Proofs::Counting myProof;

        // set by prepare: the goals (l_j, w_j), the eventuality clauses
        // (own waiting literals only), and for the certificate the names of
        // the propositions and a prefix for the counter symbols. The names
        // are copied, since the prover may add symbols meanwhile
        std::vector<std::pair<PLit, PLit>> myGoals;
        std::vector<Eventuality> myEventualities;
        std::vector<std::string> myNames;
        std::string myPrefix;

        // runs f with the induction rule's clauses and propositions
        // replaced by clauses over the propositions 1..size
        template<typename F>
        void
        withClauses(const std::vector<InputClause>& clauses, int size, F f)
        {
            std::vector<InputClause> saved;
            saved.swap(myRule.myClauses);
            myRule.myClauses = clauses;
            const size_t known = myRule.myPropositions.size();
            myRule.myPropositions.resize(static_cast<size_t>(size),
                    Proposition(PropositionalProver::GenericSymbol()));
            f();
            myRule.myPropositions.erase(myRule.myPropositions.begin()
                    + static_cast<long>(known), myRule.myPropositions.end());
            myRule.myClauses.swap(saved);
        }

        // the counter for R rounds over the propositions 1..n, with the
        // goals r_j = not w_j or l_j given by (l_j, w_j)
        // (with own waiting literals w(0)..w(m-1) right after them)
        struct Counter
        {
            int n, m;
            bool own;
            unsigned long R;
            int base() const { return n + (own ? m : 0); }
            int w(int j) const { return n + 1 + j; }
            int e(int j) const { return base() + 1 + j; }
            int d(int j) const { return base() + 1 + m + j; }
            int q() const { return base() + 1 + 2 * m; }
            int c(unsigned long i) const { return base() + 1 + 2 * m + static_cast<int>(i); }
            int size() const { return base() + 1 + 2 * m + static_cast<int>(R); }
        };

        // leaveOut: goals without their waiting literals (see run)
        static void
        counterClauses(const Counter& k, const std::vector<std::pair<PLit, PLit>>& goals,
                const std::vector<Eventuality>& eventualities,
                const std::vector<char>& leaveOut, std::vector<InputClause>& out);

        typedef LoopWalk<InputClause> Walk;

        // of the goals, those with an eventuality that holds
        // unconditionally
        std::vector<char>
        unconditional() const;

        // the definitions of the waiting literals n+1, n+2, ... of the
        // rule's own; not for those left out
        static void
        waitingClauses(int n, const std::vector<std::pair<PLit, PLit>>& goals,
                const std::vector<Eventuality>& eventualities,
                const std::vector<char>& leaveOut, std::vector<InputClause>& out);

        // Checks that the clauses (with the waiting literals) and earlier
        // exclusions imply each exclusion, with a solver of its own. Adds
        // the exclusions to the clauses, with names for the cubes: new
        // propositions after size. 1: right, 0: wrong, -1: stopped
        int
        checkExclusions(const std::vector<typename Walk::Exclusion>& exclusions,
                size_t count, std::vector<InputClause>& clauses, int& size,
                typename Rule::Terminator& terminator);

        // is there no initial state left? 1: none, 0: there is, -1: stopped
        int
        checkNoInitialState(const std::vector<InputClause>& clauses, int size,
                typename Rule::Terminator& terminator);

        // Checks (exclusion), (initiation) and (consecution) for the
        // clauses with the counter k, over the propositions 1..size. Adds
        // the premises. 1: right, 0: wrong, -1: stopped
        int
        checkCounter(const Counter& k, const std::vector<InputClause>& clauses, int size,
                const std::vector<Cube>& invariant, std::set<long>& premises,
                const typename Rule::Clock& clock, typename Rule::Terminator& terminator);

        // the walk's model as myModel; false if it does not satisfy the
        // clauses
        bool
        takeModel(const Walk& walk, const std::vector<InputClause>& database);

        // the clauses of latch c_i
        static void
        latchClauses(const Counter& k, unsigned long i, std::vector<InputClause>& out);

        static void
        add(std::vector<InputClause>& out, typename InputClause::Kind kind,
                const std::vector<PLit>& now, const std::vector<PLit>& next)
        {
            InputClause c;
            c.kind = kind;
            c.now = now;
            c.next = next;
            c.id = -1;  // not a clause of the database
            out.push_back(c);
        }

        void
        writeCertificate(const std::string& file, const Counter& k,
                const std::vector<std::pair<PLit, PLit>>& goals,
                const std::vector<Eventuality>& eventualities,
                const std::vector<InputClause>& clauses,
                const std::set<long>& premises, const std::vector<Cube>& invariant);

        std::string
        certificateText(const Counter& k,
                const std::vector<std::pair<PLit, PLit>>& goals,
                const std::vector<Eventuality>& eventualities,
                const std::vector<InputClause>& clauses,
                const std::set<long>& premises, const std::vector<Cube>& invariant) const;
    };

    template<typename ClauseSet>
    void
    CountingRule<ClauseSet>::counterClauses(const Counter& k,
            const std::vector<std::pair<PLit, PLit>>& goals,
            const std::vector<Eventuality>& eventualities,
            const std::vector<char>& leaveOut, std::vector<InputClause>& out)
    {
        const typename InputClause::Kind I = InputClause::initial,
              U = InputClause::universal, S = InputClause::step;
        if (k.own)
            waitingClauses(k.n, goals, eventualities, leaveOut, out);
        for (int j = 0; j < k.m; ++j)
        {
            const PLit l = goals[j].first, w = goals[j].second;
            const int e = k.e(j), d = k.d(j), q = k.q();
            // e_j <-> d_j or not w_j or l_j
            if (leaveOut[j]) add(out, U, {-e, d, l}, {});
            else add(out, U, {-e, d, -w, l}, {});
            add(out, U, {e, -d}, {});
            if (!leaveOut[j]) add(out, U, {e, w}, {});
            add(out, U, {e, -l}, {});
            // q -> e_j
            add(out, U, {-q, e}, {});
            // d_j false initially; next d_j <-> e_j and not q
            add(out, I, {-d}, {});
            add(out, S, {-e, q}, {d});
            add(out, S, {-q}, {-d});
            add(out, S, {e}, {-d});
        }
        {
            // e_1 and ... and e_m -> q
            std::vector<PLit> all(1, k.q());
            for (int j = 0; j < k.m; ++j) all.push_back(-k.e(j));
            add(out, U, all, {});
        }
        for (unsigned long i = 1; i <= k.R; ++i) latchClauses(k, i, out);
    }

    template<typename ClauseSet>
    void
    CountingRule<ClauseSet>::latchClauses(const Counter& k, unsigned long i,
            std::vector<InputClause>& out)
    {
        const typename InputClause::Kind I = InputClause::initial, S = InputClause::step;
        const int c = k.c(i), q = k.q();
        add(out, I, {-c}, {});
        // next c_i <-> c_i or (c_{i-1} and q)
        add(out, S, {-c}, {c});
        if (i == 1)
            add(out, S, {-q}, {c});
        else
            add(out, S, {-k.c(i - 1), -q}, {c});
        add(out, S, {c, q}, {-c});
        if (i > 1)
            add(out, S, {c, k.c(i - 1)}, {-c});
    }

    template<typename ClauseSet>
    std::vector<char>
    CountingRule<ClauseSet>::unconditional() const
    {
        std::vector<char> result(myGoals.size(), 0);
        if (myStats.own)
            for (const Eventuality& ev : myEventualities)
                for (size_t j = 0; j < myGoals.size(); ++j)
                    if (ev.present.empty() && myGoals[j].first == ev.goal) result[j] = 1;
        return result;
    }

    // as augmentation defines TRP++'s: D or l or w_l, and
    // not w_l or next(l or w_l)
    template<typename ClauseSet>
    void
    CountingRule<ClauseSet>::waitingClauses(int n,
            const std::vector<std::pair<PLit, PLit>>& goals,
            const std::vector<Eventuality>& eventualities,
            const std::vector<char>& leaveOut, std::vector<InputClause>& out)
    {
        for (size_t j = 0; j < goals.size(); ++j)
        {
            if (leaveOut[j]) continue;
            const PLit l = goals[j].first, w = n + 1 + static_cast<int>(j);
            for (const Eventuality& ev : eventualities)
            {
                if (l != ev.goal) continue;
                std::vector<PLit> now = ev.present;
                now.push_back(l);
                now.push_back(w);
                add(out, InputClause::universal, now, {});
            }
            add(out, InputClause::step, {-w}, {l, w});
        }
    }

    template<typename ClauseSet>
    int
    CountingRule<ClauseSet>::checkExclusions(
            const std::vector<typename Walk::Exclusion>& exclusions, size_t count,
            std::vector<InputClause>& clauses, int& size,
            typename Rule::Terminator& terminator)
    {
        CaDiCaL::Solver solver;
        solver.connect_terminator(&terminator);
        // a proposition p at the first and the second state of a step
        const auto at = [](PLit p, int side) { return p > 0 ? 2 * p - 1 + side : 2 * p + 1 - side; };
        const auto give = [&](const InputClause& c) {
            if (c.kind == InputClause::initial) return;
            for (PLit p : c.now) solver.add(at(p, 0));
            for (PLit p : c.next) solver.add(at(p, 1));
            solver.add(0);
            if (c.kind == InputClause::step) return;
            for (PLit p : c.now) solver.add(at(p, 1));
            solver.add(0);
        };
        const auto addUniversal = [&](const std::vector<PLit>& literals) {
            add(clauses, InputClause::universal, literals, {});
            give(clauses.back());
        };
        for (const InputClause& c : clauses) give(c);
        for (size_t i = 0; i < count; ++i)
        {
            const typename Walk::Exclusion& e = exclusions[i];
            std::vector<PLit> some;     // the exclusion
            for (const Cube& cube : e.cubes)
            {
                if (cube.size() == 1)
                {
                    some.push_back(cube[0]);
                    continue;
                }
                const PLit name = ++size;
                std::vector<PLit> all(1, name);
                for (PLit p : cube)
                {
                    all.push_back(-p);
                    addUniversal({-name, p});
                }
                addUniversal(all);
                some.push_back(name);
            }
            // From a state in none of the cubes: no step, if the goal holds
            // there (or in any case), and none into a cube
            std::vector<int> queries(1, e.goal ? at(e.goal, 0) : 0);
            if (e.goal) for (PLit p : some) queries.push_back(at(p, 1));
            for (int q : queries)
            {
                for (PLit p : some) solver.assume(-at(p, 0));
                if (q) solver.assume(q);
                if (terminator.terminate()) return -1;
                ++myStats.solverCalls;
                const int r = solveWith(solver);
                if (r != 20) return r == 0 ? -1 : 0;
            }
            addUniversal(some);
        }
        return 1;
    }

    template<typename ClauseSet>
    int
    CountingRule<ClauseSet>::checkNoInitialState(const std::vector<InputClause>& clauses,
            int size, typename Rule::Terminator& terminator)
    {
        CaDiCaL::Solver solver;
        solver.connect_terminator(&terminator);
        const auto later = [size](PLit p) { return p > 0 ? p + size : p - size; };
        for (const InputClause& c : clauses)
        {
            for (PLit p : c.now) solver.add(p);
            for (PLit p : c.next) solver.add(later(p));
            solver.add(0);
            if (c.kind != InputClause::universal) continue;
            for (PLit p : c.now) solver.add(later(p));
            solver.add(0);
        }
        if (terminator.terminate()) return -1;
        ++myStats.solverCalls;
        const int r = solveWith(solver);
        return r == 20 ? 1 : r == 10 ? 0 : -1;
    }

    template<typename ClauseSet>
    int
    CountingRule<ClauseSet>::checkCounter(const Counter& k,
            const std::vector<InputClause>& clauses, int size,
            const std::vector<Cube>& invariant, std::set<long>& premises,
            const typename Rule::Clock& clock, typename Rule::Terminator& terminator)
    {
        // (exclusion): no state with a successor satisfies I and c_R
        // (the universal clauses now and next, the step clauses, I and
        // c_R are unsatisfiable); the selectors in the conflict name
        // the premises. I may be empty when no state has a successor.
        CaDiCaL::Solver solver;
        solver.connect_terminator(&terminator);
        const auto later = [size](PLit p) { return p > 0 ? p + size : p - size; };
        int vars = 2 * size;
        std::vector<std::pair<int, long>> selectors;
        for (const InputClause& c : clauses)
        {
            if (c.kind == InputClause::initial) continue;
            const int sel = ++vars;
            selectors.push_back(std::make_pair(sel, c.id));
            solver.add(-sel);
            for (PLit p : c.now) solver.add(p);
            for (PLit p : c.next) solver.add(later(p));
            solver.add(0);
            if (c.kind == InputClause::universal)
            {
                solver.add(-sel);
                for (PLit p : c.now) solver.add(later(p));
                solver.add(0);
            }
        }
        for (const Cube& cube : invariant)
        {
            for (PLit p : cube) solver.add(-p);
            solver.add(0);
        }
        for (const std::pair<int, long>& sel : selectors) solver.assume(sel.first);
        solver.assume(k.c(k.R));
        ++myStats.solverCalls;
        const int excluded = solveWith(solver);
        if (excluded != 20) return excluded == 0 ? -1 : 0;
        for (const std::pair<int, long>& sel : selectors)
            if (solver.failed(sel.first)) premises.insert(sel.second);
        // (initiation) and (consecution), with the premises: the check of
        // the induction rule, on the database with the counter
        int checked = -1;
        withClauses(clauses, size, [&]() {
            const unsigned long callsBefore = myRule.myStats.solverCalls;
            checked = myRule.check(invariant, premises, clock, terminator.deadline);
            myStats.solverCalls += myRule.myStats.solverCalls - callsBefore;
        });
        return checked;
    }

    template<typename ClauseSet>
    bool
    CountingRule<ClauseSet>::takeModel(const Walk& walk, const std::vector<InputClause>& database)
    {
        const size_t length = walk.states.size();
        const auto holds = [&walk](size_t i, PLit p) {
            return walk.states[i][static_cast<size_t>(std::abs(p))] == (p > 0); };
        const auto some = [&holds](size_t i, const std::vector<PLit>& literals) {
            for (PLit p : literals) if (holds(i, p)) return true;
            return false;
        };
        for (const InputClause& c : database)
            for (size_t i = 0; i < (c.kind == InputClause::initial ? 1 : length); ++i)
                if (!some(i, c.now) && !some(i + 1 < length ? i + 1 : walk.loop, c.next)) return false;
        for (const Eventuality& ev : myEventualities)
        {
            // when the goal holds in the loop, it always comes
            bool comes = false;
            for (size_t i = walk.loop; i < length; ++i) comes = comes || holds(i, ev.goal);
            for (size_t i = length; i-- > 0; )
            {
                comes = comes || holds(i, ev.goal);
                if (!comes && !some(i, ev.present)) return false;
            }
        }
        myModel.names = myNames;
        myModel.loop = walk.loop;
        for (size_t i = 0; i < length; ++i)
        {
            const std::vector<bool>& state = walk.states[i];    // (from 1 on)
            myModel.states.push_back(std::vector<bool>(state.begin() + 1,
                        state.begin() + 1 + static_cast<long>(myNames.size())));
        }
        return true;
    }

    template<typename ClauseSet>
    void
    CountingRule<ClauseSet>::prepare(const ClauseSet& clauseSet,
            const std::vector<Waiting>& waiting, bool own)
    {
        myStats.applied = true;
        myStats.own = own;
        myRule.read(clauseSet);
        std::vector<std::pair<PLit, PLit>>& goals = myGoals;
        std::vector<Eventuality>& eventualities = myEventualities;
        if (own)
        {
            // one goal for each eventuality literal, in the order met; its
            // waiting literal is numbered once n is known
            for (typename ClauseSet::const_e_iterator i = clauseSet.eventuality_begin();
                    i != clauseSet.eventuality_end(); ++i)
            {
                Eventuality ev;
                for (typename ClauseSet::EClause::const_present_iterator j = i->present_begin();
                        j != i->present_end(); ++j)
                    ev.present.push_back(myRule.toPLit(*j));
                ev.goal = myRule.toPLit(i->getEventuality());
                eventualities.push_back(ev);
                bool known = false;
                for (const std::pair<PLit, PLit>& g : goals)
                    known = known || g.first == ev.goal;
                if (!known)
                    goals.push_back(std::make_pair(ev.goal, 0));
            }
        }
        else
        {
            for (const Waiting& lw : waiting)
                goals.push_back(std::make_pair(myRule.toPLit(lw.first), myRule.toPLit(lw.second)));
        }
        const int n = static_cast<int>(myRule.myPropositions.size());
        if (own)
            for (size_t j = 0; j < goals.size(); ++j)
                goals[j].second = n + 1 + static_cast<int>(j);
        myStats.eventualities = goals.size();
        myStats.propositions = static_cast<unsigned long>(n);
        for (const Proposition& p : myRule.myPropositions)
        {
            myNames.push_back(p.getName());
            myProof.propositions.push_back(static_cast<Proofs::Lit>(p.getId()));
        }
        // cnt_w<j>, cnt_e<j>, cnt_d<j>, cnt_q and cnt_c<i> must all be new, so
        // no name of the certificate may begin as they do
        myPrefix = "cnt";
        for (size_t i = 0; i < myNames.size(); ++i)
        {
            if (myNames[i].compare(0, myPrefix.size() + 1, myPrefix + "_") == 0)
            {
                myPrefix += "_";
                i = static_cast<size_t>(-1); // look at all of them again
            }
        }
    }

    template<typename ClauseSet>
    bool
    CountingRule<ClauseSet>::run(double budget, unsigned long maxRounds,
            const std::string& certificateFile, StopCondition* stop)
    {
        typename Rule::Clock clock;
        myStats.thread = stop != nullptr;
        const bool own = myStats.own;
        const std::vector<std::pair<PLit, PLit>>& goals = myGoals;
        const std::vector<Eventuality>& eventualities = myEventualities;
        const int n = static_cast<int>(myRule.myPropositions.size());
        if (goals.empty() || n == 0)
        {
            myRule.release();
            return false;
        }
        const std::vector<InputClause> database = myRule.myClauses;
        typename Rule::Terminator terminator;
        terminator.clock = &clock;
        terminator.deadline = budget;
        terminator.stop = stop;
        myRule.myStop = stop;
        // The search works on fewer clauses. For an eventuality that holds
        // unconditionally, l or w is a clause, so r = not w or l is
        // equivalent to l: the waiting literal is left out. What is
        // inductive without it is so with it, as the clauses with it imply
        // those without. The final check uses the former.
        //
        // The cheap pass of the induction rule comes first, as in its own
        // application: the literal candidates that Houdini finds
        // inductive over the database with the counter are given to
        // the search as invariants. They become part of the certificate,
        // and the final check covers them. Skipped for a very large clause
        // set, as there.
        const double houdiniBudget = budget >= noTimeLimit ? 30 : budget / 4;
        const std::vector<char> leaveOut = unconditional(), all(goals.size(), 0);
        maxRounds = std::max(1UL, maxRounds);
        // the certificate file has no place for exclusions
        const bool walking = own && myWalkAllowed && certificateFile.empty();
        myStats.walk = walking;
        Walk walk(&terminator);
        if (walking)
        {
            // the goals: l_j, or not w_j, which holds infinitely often too
            std::vector<InputClause> clauses = database;
            waitingClauses(n, goals, eventualities, leaveOut, clauses);
            std::vector<PLit> targets;
            for (size_t j = 0; j < goals.size(); ++j)
                targets.push_back(leaveOut[j] ? goals[j].first : -goals[j].second);
            walk.load(n + static_cast<int>(goals.size()), clauses, targets);
        }
        size_t exclusions = 0;          // given to the engine
        // calls of the solver
        const unsigned long unlimited = std::numeric_limits<unsigned long>::max() / 4;
        unsigned long slice = myWalkOnly ? unlimited : 2000;
        bool concluded = false;
        Reachability<InputClause> engine(&terminator);
        if (walking) engine.limit = myWalkOnly ? 0 : slice;
        for (unsigned long R = 1; R <= maxRounds && !concluded; ++R)
        {
            if (terminator.terminate())
                break;
            Counter k;
            k.n = n;
            k.m = static_cast<int>(goals.size());
            k.own = own;
            k.R = R;
            // the frames for the bound R-1 stay: another latch only watches
            if (R > 1)
            {
                std::vector<InputClause> latch;
                latchClauses(k, R, latch);
                engine.addLatch(k.c(R), latch);
            }
            else
            {
                std::vector<InputClause> reduced = database, clauses = database;
                counterClauses(k, goals, eventualities, leaveOut, reduced);
                counterClauses(k, goals, eventualities, all, clauses);
                engine.load(k.size(), reduced, std::vector<int>(1, k.q()),
                        static_cast<int>(maxRounds));
                unsigned long literals = 0;
                for (const InputClause& c : clauses)
                    literals += c.now.size() + c.next.size();
                if (literals <= 5000000)
                {
                    terminator.deadline = std::min(budget, clock.seconds() + houdiniBudget);
                    withClauses(clauses, k.size(), [&]() {
                        const std::vector<Cube> candidates =
                            myRule.pendingCandidates(std::vector<Waiting>(), k.size());
                        std::vector<typename Rule::CandidateStatus> status;
                        if (myRule.houdini(candidates, std::vector<Cube>(), status, terminator))
                            for (size_t i = 0; i < candidates.size(); ++i)
                                if (status[i] == Rule::inductive)
                                {
                                    engine.addInvariant(candidates[i]);
                                    ++myStats.seeded;
                                }
                    });
                    terminator.deadline = budget;
                }
            }
            int result, walked = -1;
            while (true)
            {
                result = engine.prove(k.c(R));
                if (result >= 0 || !walking || terminator.terminate()) break;
                slice += slice / 2;
                walked = walk.run(slice);
                if (walked >= 0) break;
                for (; exclusions < walk.exclusions().size(); ++exclusions)
                    engine.addExclusion(walk.exclusions()[exclusions].cubes);
                engine.limit = engine.calls + slice;
            }
            myStats.loops = walk.loops;
            myStats.deadEnds = walk.deadEnds;
            myStats.moves = walk.moves;
            myStats.walkCalls = walk.calls();
            if (walked == 1)
            {
                if (takeModel(walk, database))
                    myStats.model = true;
                else
                {
                    myStats.rejected = true;
                    std::cerr << "Warning: the loop walk's model does not satisfy the "
                              << "clauses; nothing is concluded" << std::endl;
                }
                break;
            }
            if (walked == 0) exclusions = walk.exclusions().size();
            else
            {
                myStats.lastBound = R;
                myStats.lastResult = result;
            }
            if (walked != 0 && result != 0)
            {
                if (result < 0) break;  // out of time
                continue;               // R rounds are possible: try more
            }
            // the database with the counter and the exclusions
            typename Rule::Terminator checkTerminator = terminator;
            checkTerminator.deadline = std::max(2 * budget, clock.seconds() + budget);
            std::vector<InputClause> clauses = database;
            int size = k.size();
            if (exclusions || walked == 0)
            {
                // the exclusions do not rest on the counter
                waitingClauses(n, goals, eventualities, all, clauses);
                int right = checkExclusions(walk.exclusions(), exclusions, clauses, size, checkTerminator);
                if (right > 0 && walked == 0)
                    right = checkNoInitialState(clauses, size, checkTerminator);
                if (right <= 0)
                {
                    (right < 0 ? myStats.checkStopped : myStats.rejected) = true;
                    if (right == 0)
                        std::cerr << "Warning: the final check of the loop walk failed; "
                                  << "nothing is concluded" << std::endl;
                    break;
                }
            }
            counterClauses(k, goals, eventualities, all, clauses);
            std::vector<Cube> invariant;
            std::set<long> premises;
            if (walked != 0)
            {
                invariant = engine.invariant();
                const int right = checkCounter(k, clauses, size, invariant, premises,
                        clock, checkTerminator);
                if (right <= 0)
                {
                    (right < 0 ? myStats.checkStopped : myStats.rejected) = true;
                    if (right == 0)
                        std::cerr << "Warning: the counting rule's final check failed; "
                                  << "nothing is concluded" << std::endl;
                    break;
                }
            }
            // any clause may be behind an exclusion; the proof writer finds
            // out which are
            if (exclusions || walked == 0)
                for (const InputClause& c : database) premises.insert(c.id);
            premises.erase(-1);
            // Next to the prover, the first to finish answers. This comes
            // before the certificate is written: the winner ends the
            // program, and must not cut the file off
            if (stop && SignalHandling::answered().test_and_set())
                break;
            concluded = true;
            myStats.concluded = true;
            myStats.rounds = walked == 0 ? 0 : R;
            myStats.exclusions = exclusions;
            myStats.invariant = invariant.size();
            myStats.premises = premises.size();
            std::ostringstream info;
            info << "counting(rounds " << myStats.rounds << ", eventualities " << goals.size()
                 << ", exclusions " << exclusions
                 << ", certificate " << invariant.size() << " clauses; premises ";
            bool first = true;
            for (long id : premises)
            {
                info << (first ? "" : ",") << id;
                first = false;
            }
            info << ")";
            myInfo = info.str();
            myProof.own = own;
            myProof.rounds = myStats.rounds;
            for (size_t i = 0; i < exclusions; ++i)
                myProof.exclusions.push_back(Proofs::Counting::Exclusion{
                        walk.exclusions()[i].goal, walk.exclusions()[i].cubes});
            myProof.goals.assign(goals.begin(), goals.end());
            myProof.premises.assign(premises.begin(), premises.end());
            for (const Cube& cube : invariant)
            {
                std::vector<int> clause;
                for (PLit p : cube) clause.push_back(-p);
                myProof.invariant.push_back(clause);
            }
            if (!certificateFile.empty())
                writeCertificate(certificateFile, k, goals, eventualities, clauses, premises, invariant);
        }
        myStats.solverCalls += engine.calls;
        myRule.release();
        myStats.seconds = clock.seconds();
        return concluded;
    }

    // The certificate, one item per line; literals are names, with "-" for
    // negation. The counter symbols get the names cnt_w<j>, cnt_e<j>, cnt_d<j>,
    // cnt_q and cnt_c<i> (with more "_" if a name of the input begins with cnt_).
    //   rounds R
    //   goal <l_j> <w_j>                       one per eventuality literal
    //   eventuality <D literals> | <l>         the eventuality clauses that
    //                                          define the rule's own waiting
    //                                          literals cnt_w<j> (before
    //                                          saturation only)
    //   premise <id> <kind> <now literals> | <next literals>
    //   counter <kind> <now literals> | <next literals>
    //   invariant <literals>
    //   target cnt_c<R>
    // kind is initial, universal or step.
    template<typename ClauseSet>
    void
    CountingRule<ClauseSet>::writeCertificate(const std::string& file,
            const Counter& k, const std::vector<std::pair<PLit, PLit>>& goals,
            const std::vector<Eventuality>& eventualities,
            const std::vector<InputClause>& clauses,
            const std::set<long>& premises, const std::vector<Cube>& invariant)
    {
        myStats.certificateLost = true; // until it is there
        try
        {
            Proofs::writeText(certificateText(k, goals, eventualities, clauses, premises, invariant), file);
            myStats.certificateWritten = true;
            myStats.certificateLost = false;
        }
        catch (const Proofs::Failure& e)
        {
            std::cerr << "NO CERTIFICATE WRITTEN: " << e.what() << std::endl;
        }
        catch (const std::bad_alloc&)
        {
            std::cerr << "NO CERTIFICATE WRITTEN: not enough memory" << std::endl;
        }
    }

    template<typename ClauseSet>
    std::string
    CountingRule<ClauseSet>::certificateText(
            const Counter& k, const std::vector<std::pair<PLit, PLit>>& goals,
            const std::vector<Eventuality>& eventualities,
            const std::vector<InputClause>& clauses,
            const std::set<long>& premises, const std::vector<Cube>& invariant) const
    {
        std::ostringstream os;
        const std::string& prefix = myPrefix;
        auto name = [&](PLit p) {
            const int a = std::abs(p);
            std::string s;
            if (a <= k.n)
                s = myNames[a - 1];
            else if (k.own && a <= k.base())
                s = prefix + "_w" + std::to_string(a - k.n - 1);
            else if (a == k.q())
                s = prefix + "_q";
            else if (a > k.q())
                s = prefix + "_c" + std::to_string(a - k.q());
            else if (a >= k.d(0))
                s = prefix + "_d" + std::to_string(a - k.d(0));
            else
                s = prefix + "_e" + std::to_string(a - k.e(0));
            return (p < 0 ? "-" : "") + s;
        };
        auto kind = [](const InputClause& c) {
            return c.kind == InputClause::initial ? "initial"
                : c.kind == InputClause::universal ? "universal" : "step";
        };
        auto literals = [&](const InputClause& c) {
            std::string s;
            for (PLit p : c.now) s += " " + name(p);
            s += " |";
            for (PLit p : c.next) s += " " + name(p);
            return s;
        };
        os << "c TRP++ counting certificate: no path of the database from an initial\n"
           << "c state completes " << k.R << " rounds of the eventualities\n"
           << "rounds " << k.R << "\n";
        for (const std::pair<PLit, PLit>& g : goals)
            os << "goal " << name(g.first) << " " << name(g.second) << "\n";
        if (k.own)
        {
            for (const Eventuality& ev : eventualities)
            {
                os << "eventuality";
                for (PLit p : ev.present) os << " " << name(p);
                os << " | " << name(ev.goal) << "\n";
            }
        }
        for (const InputClause& c : clauses)
        {
            if (c.id < 0)
                os << "counter " << kind(c) << literals(c) << "\n";
            else if (premises.count(c.id))
                os << "premise " << c.id << " " << kind(c) << literals(c) << "\n";
        }
        for (const Cube& cube : invariant)
        {
            os << "invariant";
            for (PLit p : cube) os << " " << name(-p);
            os << "\n";
        }
        os << "target " << name(k.c(k.R)) << "\n";
        return os.str();
    }

    // The counting rule next to the prover, in a thread of its own
    // (--counting=thread). It works on a copy of the clause set made before
    // the thread starts and shares nothing with the prover. On an input
    // with a model the rule cannot succeed, so it must not hold the prover
    // up; in a thread it needs no time limit either. It gives up after
    // maxRounds rounds, or when the process uses more than maxMemory bytes
    // (see MemoryGuard).
    template<typename ClauseSet>
    class CountingThread
    {
    public:
        typedef CountingRule<ClauseSet> Rule;

        CountingThread(const ClauseSet& clauseSet, bool walk, bool walkOnly,
                unsigned long maxMemory = 1ul << 30)
        : myStop(maxMemory)
        {
            myRule.setWalk(walk, walkOnly);
            myRule.prepare(clauseSet, std::vector<typename Rule::Waiting>(), true);
        }

        ~CountingThread()
        {
            stop();
        }

        // refuted is called (in the thread) with the rule when it may
        // conclude the empty clause and nobody else has answered; it has to
        // report and end the program. The prover does not depend on this:
        // without a thread or memory for it, nothing is concluded.
        // satisfied: the same, when the rule has a model; it has to find out
        // whether somebody else has answered.
        template<typename Refuted, typename Satisfied>
        void
        start(double budget, unsigned long maxRounds, const std::string& certificateFile,
                Refuted refuted, Satisfied satisfied)
        {
            try
            {
                myThread = std::thread([this, budget, maxRounds, certificateFile, refuted, satisfied]() {
                        try
                        {
                            if (myRule.run(budget, maxRounds, certificateFile, &myStop))
                                refuted(myRule);
                            else if (myRule.hasModel())
                                satisfied(myRule);
                        }
                        catch (const std::bad_alloc&)
                        {
                            myNoMemory = true;
                            // the prover already waits for this answer (it
                            // was only the certificate that did not fit)
                            if (myRule.getStatistics().concluded)
                                refuted(myRule);
                        }
                        myFinished = true;
                    });
            }
            catch (const std::system_error&)
            {
                myFinished = true;
            }
        }

        void
        stop()
        {
            myStop.request();
            if (myThread.joinable())
                myThread.join();
        }

        // may be called while the thread runs
        void
        outputStatistics(std::ostream& os) const
        {
            if (!myFinished)
            {
                os << "Counting (thread): still running" << std::endl;
                return;
            }
            myRule.outputStatistics(os);
            if (myNoMemory || myStop.isFull())
                os << "Counting (thread): stopped at its memory limit" << std::endl;
        }

    private:
        Rule myRule;
        StopCondition myStop;
        std::thread myThread;
        std::atomic<bool> myNoMemory{false};
        std::atomic<bool> myFinished{false};
    };
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __COUNTINGRULE_H__
