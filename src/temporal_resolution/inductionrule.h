/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  The induction rule: invariants of the initial states  * */
/* *  found by forward IC3 with a SAT solver                * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __INDUCTIONRULE_H__
#define __INDUCTIONRULE_H__

#ifdef TRP_HAVE_CADICAL

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <cadical.hpp>
#include "misc/memoryguard.h"
#include "interrupthandler.h"
#include "stl_tim/attribute.h"
#include "proof/log.h"

namespace TemporalProver
{
    // Counters printed with the statistics when --induction is given
    struct InductionStatistics
    {
        unsigned long propositions = 0;
        unsigned long literals = 0;     // literal occurrences in the clause set
        unsigned long candidates = 0;   // literals not seen on a bounded path
        unsigned long proved = 0;       // candidates shown never to hold
        unsigned long reachable = 0;    // candidates found on a longer path
        unsigned long unknown = 0;      // candidates left when time ran out
        unsigned long clauses = 0;      // clauses concluded
        unsigned long premises = 0;     // clauses the conclusions rest on
        unsigned long solverCalls = 0;
        double seconds = 0;
        bool rejected = false;          // the final check failed: nothing concluded
        bool checkStopped = false;      // no time for the final check: nothing concluded
        // the "pending or done" candidates w_l or m (--induction-aug)
        bool augmented = false;         // applied after augmentation
        bool candidatesOnly = false;    // candidate clauses only, before augmentation
        unsigned long pendingCandidates = 0;
        unsigned long pendingImplied = 0;     // follow from the universal clauses alone
        unsigned long pendingNotInitial = 0;  // false in an initial state
        unsigned long pendingInductive = 0;   // in the largest inductive subset
        unsigned long pendingConcluded = 0;   // of these, not implied by the others
        unsigned long literalCandidates = 0;  // literals as candidates of the same pass
        unsigned long literalImplied = 0;
        unsigned long literalInductive = 0;
        unsigned long literalConcluded = 0;
        unsigned long unitClauses = 0;        // clauses concluded for the literal targets (IC3)
        bool pendingStopped = false;          // no time to decide the candidates
        bool pendingSkipped = false;          // clause set too large for the candidate pass
        double pendingSeconds = 0;
    };

    // Tells a rule that runs in a thread of its own to stop: on request,
    // or when the process uses too much memory (looked at every 10 ms).
    // Only that thread calls stopped.
    class StopCondition
    {
    public:
        explicit StopCondition(unsigned long maxMemory) : myMemory(maxMemory) { }

        void
        request() { myRequested = true; }

        // whether it was the memory
        bool
        isFull() const { return myFull; }

        bool
        stopped()
        {
            if (myRequested || myFull)
                return true;
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            if (now < myNext)
                return false;
            myNext = now + std::chrono::milliseconds(10);
            if (!myMemory.exceeded())
                return false;
            myFull = true;
            return true;
        }

    private:
        MemoryGuard myMemory;
        std::atomic<bool> myRequested{false};
        std::atomic<bool> myFull{false};
        std::chrono::steady_clock::time_point myNext;
    };

    // 10 (satisfiable), 20 (unsatisfiable) or 0 (stopped). CaDiCaL 3 gives
    // -1, not 0, when it is stopped early in a call (in its "lucky" phases)
    inline int
    solveWith(CaDiCaL::Solver& solver)
    {
        const int r = solver.solve();
        return (r == 10 || r == 20) ? r : 0;
    }

    // The induction rule. Let I be a set of clauses over the propositions of
    // the clause set such that
    //   (initiation)  the initial and universal clauses imply every clause
    //                 of I (at an initial state that has a successor: the
    //                 check may also use the step clauses and the universal
    //                 clauses at the next moment, since no model starts in
    //                 a state without one), and
    //   (consecution) I, the universal clauses and the step clauses, with
    //                 the universal clauses also at the next moment, imply
    //                 every clause of I at the next moment.
    // Then I holds at every moment of every model, and every clause of I may
    // be added as a universal clause. This is the induction axiom of LTL,
    // I and always(I implies next I) imply always I; eventualities play no
    // part. Step resolution works backwards from contradictions and never
    // uses the initial clauses to restrict the states it reasons about; the
    // rule supplies that forward information.
    //
    // I is found by forward IC3 (property-directed reachability) on the
    // two-slice relation of the clause set: each candidate literal l that
    // no bounded path from an initial state makes true is a target, and a
    // proof that no state with l is reachable yields an inductive set of
    // clauses. The frames of one target are discarded after it, but the
    // invariants found so far stay as constraints for later targets.
    //
    // Both side conditions are propositional unsatisfiability checks. A
    // separate solver, with one selector per clause of the clause set,
    // checks them again for every concluded clause; the selectors in the
    // final conflicts name the premises. Every concluded clause carries the
    // information "induction(<premise ids>)": all clauses concluded by one
    // application together form I.
    template<typename ClauseSet>
    class InductionRule
    {
    public:
        typedef typename ClauseSet::Literal Literal;
        typedef typename ClauseSet::Proposition Proposition;
        typedef typename ClauseSet::Provenance Provenance;

        // An eventuality literal l with its waiting literal w_l
        typedef std::pair<Literal, Literal> Waiting;

        // Returns the concluded universal clauses. budget: seconds for the
        // search for candidates (the final reduction and check may take
        // about as long again); perTarget: seconds for each target literal.
        // units: the literal targets are tried by forward IC3.
        // augmented: the clause set is the augmented one (for the
        // statistics only). candidateClauses: candidate clauses are
        // decided first, by the Houdini scheme (see houdini): the unit
        // consequences of the initial clauses and, for the eventuality literals with their waiting
        // literals in waiting, the "pending or done" clauses w_l or m
        // (see pendingCandidates).
        std::vector<typename ClauseSet::UClause>
        apply(const ClauseSet& clauseSet, double budget, double perTarget,
                bool units = true, bool augmented = false,
                bool candidateClauses = false,
                const std::vector<Waiting>& waiting = std::vector<Waiting>());

        const InductionStatistics&
        getStatistics() const { return myStats; }

        // frees the copy of the clause set; the statistics stay
        void
        release()
        {
            std::vector<InputClause>().swap(myClauses);
            std::vector<Proposition>().swap(myPropositions);
            std::unordered_map<long, int>().swap(myPropositionIndex);
        }

        void
        outputStatistics(std::ostream& os) const
        {
            os << (myStats.augmented ? "Induction (augmented): propositions "
                    : myStats.candidatesOnly ? "Induction (candidates): propositions "
                    : "Induction: propositions ")
               << myStats.propositions
               << ", candidates " << myStats.candidates
               << " (never true " << myStats.proved
               << ", reachable " << myStats.reachable
               << ", unknown " << myStats.unknown << ")"
               << ", clauses concluded " << myStats.clauses
               << " from " << myStats.premises << " premises"
               << (myStats.rejected ? " (REJECTED by the final check)" : "")
               << (myStats.checkStopped ? " (no time for the final check)" : "")
               << ", solver calls " << myStats.solverCalls
               << ", time " << myStats.seconds << "s" << std::endl;
            if (myStats.augmented || myStats.candidatesOnly)
            {
                os << (myStats.augmented ? "Induction (augmented) classes: pending-or-done candidates "
                                         : "Induction (candidates) classes: pending-or-done candidates ")
                   << myStats.pendingCandidates
                   << " (implied " << myStats.pendingImplied
                   << ", not initial " << myStats.pendingNotInitial
                   << ", inductive " << myStats.pendingInductive << ")"
                   << (myStats.pendingStopped ? " (STOPPED: out of time)" : "")
                   << (myStats.pendingSkipped ? " (SKIPPED: clause set too large)" : "")
                   << ", pending-or-done concluded " << myStats.pendingConcluded
                   << ", literal candidates " << myStats.literalCandidates
                   << " (implied " << myStats.literalImplied
                   << ", inductive " << myStats.literalInductive << ")"
                   << ", literals concluded " << myStats.literalConcluded
                   << ", unit-target concluded " << myStats.unitClauses
                   << ", pending-or-done time " << myStats.pendingSeconds << "s"
                   << std::endl;
            }
        }

    private:
        // the counting rule (countingrule.h) uses the engine and the check
        template<typename> friend class CountingRule;

        typedef int PLit;               // +(k+1) or -(k+1) for proposition k
        typedef std::vector<PLit> Cube; // sorted literals

        struct InputClause
        {
            enum Kind { initial, universal, step } kind;
            std::vector<PLit> now;      // the literals at x (all of them for
                                        // initial and universal clauses)
            std::vector<PLit> next;     // the literals at y (step clauses)
            long id;
        };

        struct Clock
        {
            std::chrono::steady_clock::time_point start =
                std::chrono::steady_clock::now();
            double
            seconds() const
            {
                return std::chrono::duration<double>(
                        std::chrono::steady_clock::now() - start).count();
            }
        };

        // stops the solver at a deadline or on a signal. In a thread of
        // its own (stop is given) the rule leaves signals to the prover's
        // thread and stops when told to
        struct Terminator : public CaDiCaL::Terminator
        {
            const Clock* clock = nullptr;
            double deadline = 0;
            StopCondition* stop = nullptr;
            bool
            terminate() override
            {
                if (stop ? stop->stopped() : SignalHandling::pendingSignal() != 0)
                    return true;
                return clock && clock->seconds() > deadline;
            }
        };

        // the stop condition for the rule's own solvers (0: signals)
        StopCondition* myStop = nullptr;

        InductionStatistics myStats;
        std::unordered_map<long, int> myPropositionIndex;
        std::vector<Proposition> myPropositions;
        std::vector<InputClause> myClauses;

        PLit
        toPLit(const Literal& literal)
        {
            const long id = static_cast<long>(literal.getProposition().getId());
            typename std::unordered_map<long, int>::const_iterator i =
                myPropositionIndex.find(id);
            int k;
            if (i == myPropositionIndex.end())
            {
                k = static_cast<int>(myPropositions.size());
                myPropositionIndex[id] = k;
                myPropositions.push_back(literal.getProposition());
            }
            else
            {
                k = i->second;
            }
            return literal.isPositive() ? (k + 1) : -(k + 1);
        }

        Literal
        toLiteral(PLit p) const
        {
            return Literal(myPropositions[std::abs(p) - 1], p > 0);
        }

        static size_t
        index(PLit p)
        {
            return p > 0 ? 2 * static_cast<size_t>(p)
                         : 2 * static_cast<size_t>(-p) + 1;
        }

        void
        read(const ClauseSet& clauseSet);

        // Forward IC3 on one solver; see apply
        class Engine;

        // the "pending or done" candidates, as cubes (the negated clauses)
        std::vector<Cube>
        pendingCandidates(const std::vector<Waiting>& waiting, int known);

        // decides candidate clauses by the Houdini scheme; see below
        enum CandidateStatus { inductive, implied, notInitial, notInductive };
        bool
        houdini(const std::vector<Cube>& candidates,
                const std::vector<Cube>& invariant,
                std::vector<CandidateStatus>& status,
                Terminator& terminator);

        // drops clauses of the given kind that the universal clauses and
        // the other kept clauses imply
        void
        reduce(std::vector<Cube>& blocked, const std::set<Cube>& droppable,
                Terminator& terminator);

        // the final check of both side conditions; collects the premises.
        // 1: passed, 0: failed, -1: stopped (the deadline or a signal)
        int
        check(const std::vector<Cube>& blocked, std::set<long>& premises,
                const Clock& clock, double deadline);
    };

    template<typename ClauseSet>
    void
    InductionRule<ClauseSet>::read(const ClauseSet& clauseSet)
    {
        for (typename ClauseSet::const_internal_rep_iterator i = clauseSet.begin();
                i != clauseSet.end(); ++i)
        {
            const typename ClauseSet::internal_clause_rep& clause = *i;
            InputClause c;
            c.kind = InputClause::universal;
            c.id = static_cast<long>(clause->getId());
            bool initial = false;
            for (typename ClauseSet::clause_const_iterator j = clause->begin();
                    j != clause->end(); ++j)
            {
                // Attribute::operator== depends on the inference mode, so
                // compare the types
                const PropositionalProver::Attribute::AttributeType a =
                    j->getAttribute().getType();
                if (a == PropositionalProver::Attribute::step_next)
                    c.next.push_back(toPLit(*j));
                else
                {
                    if (a == PropositionalProver::Attribute::initial)
                        initial = true;
                    c.now.push_back(toPLit(*j));
                }
            }
            if (initial)
                c.kind = InputClause::initial;
            else if (!c.next.empty())
                c.kind = InputClause::step;
            // a step clause with an empty next part is universal, and so is
            // the empty clause (which ends the search before this rule)
            myClauses.push_back(std::move(c));
        }
    }

    // One CaDiCaL instance holds the universal clauses at x and at y, the
    // step clauses from x to y, and the initial clauses at x under the
    // activation literal actInit. A lemma (a blocked cube) of level i is the
    // clause not cube(x) under act[i]; frame i assumes act[j] for all j >= i
    // (frame 0 is actInit). Proved invariants are added without activation.
    template<typename ClauseSet>
    class InductionRule<ClauseSet>::Engine
    {
    public:
        Engine(const std::vector<InputClause>& clauses, int n, Terminator* terminator)
        : myN(n), myTerminator(terminator)
        {
            mySolver.connect_terminator(terminator);
            for (int p = 0; p < n; ++p) myX.push_back(fresh());
            for (int p = 0; p < n; ++p) myY.push_back(fresh());
            myActInit = fresh();
            for (const InputClause& c : clauses)
            {
                if (c.kind == InputClause::initial)
                {
                    mySolver.add(-myActInit);
                    for (PLit p : c.now) mySolver.add(X(p));
                    mySolver.add(0);
                }
                else if (c.kind == InputClause::universal)
                {
                    for (PLit p : c.now) mySolver.add(X(p));
                    mySolver.add(0);
                    for (PLit p : c.now) mySolver.add(Y(p));
                    mySolver.add(0);
                }
                else
                {
                    for (PLit p : c.now) mySolver.add(X(p));
                    for (PLit p : c.next) mySolver.add(Y(p));
                    mySolver.add(0);
                }
            }
        }

        unsigned long calls = 0;

        // the cubes of the invariants proved so far
        const std::vector<Cube>&
        invariant() const { return myInvariant; }

        // adds a clause known to be an invariant (the negation of the
        // cube): as the engine's own invariants, it then holds in every
        // frame
        void
        addInvariant(const Cube& cube)
        {
            for (PLit p : cube) mySolver.add(-X(p));
            mySolver.add(0);
            myInvariant.push_back(cube);
        }

        // 0: no state with l is reachable (the invariant was extended if
        // needed); 1: reachable, with the states of the path in path;
        // -1: stopped
        int
        prove(PLit l, std::vector<std::vector<PLit>>& path)
        {
            // already excluded by the invariant?
            mySolver.assume(X(l));
            int r = solve();
            if (r == 20) return 0;
            if (r == 0) return -1;
            r = meetsInit({l});
            if (r == 0) return -1;
            if (r == 10) return 1;
            myAct.assign(1, 0);
            myLemmas.assign(1, std::vector<Cube>());
            addLevel();
            for (size_t k = 1; ; ++k)
            {
                std::vector<std::pair<Cube, size_t>> obligations;
                obligations.push_back(std::make_pair(Cube(1, l), k));
                while (!obligations.empty())
                {
                    const Cube cube = obligations.back().first;
                    const size_t i = obligations.back().second;
                    if (i == 0)
                    {
                        // a path from an initial state: every obligation
                        // below the target is a full state on it
                        for (size_t j = 0; j + 1 < obligations.size(); ++j)
                            path.push_back(obligations[j].first);
                        return 1;
                    }
                    Cube predecessor, core;
                    r = relative(cube, i, &predecessor, &core);
                    if (r == 0) return -1;
                    if (r == 10)
                    {
                        obligations.push_back(std::make_pair(predecessor, i - 1));
                        // an initial predecessor ends a path at once (and
                        // must never be blocked as a lemma)
                        const int s = meetsInit(predecessor);
                        if (s == 0) return -1;
                        if (s == 10) obligations.push_back(std::make_pair(Cube(), 0));
                        continue;
                    }
                    Cube g;
                    if (!generalize(cube, core, i, g)) return -1;
                    addLemma(g, i);
                    obligations.pop_back();
                }
                // push lemmas up; a level that empties is a fixed point
                addLevel();
                for (size_t i = 1; i <= k; ++i)
                {
                    std::vector<Cube> keep;
                    for (const Cube& cube : myLemmas[i])
                    {
                        r = relative(cube, i + 1, nullptr, nullptr);
                        if (r == 0) return -1;
                        if (r == 20) addLemma(cube, i + 1);
                        else keep.push_back(cube);
                    }
                    myLemmas[i] = keep;
                    if (myLemmas[i].empty())
                    {
                        // the lemmas above level i form an inductive set
                        // that excludes l
                        std::set<Cube> seen(myInvariant.begin(), myInvariant.end());
                        for (size_t j = i + 1; j < myLemmas.size(); ++j)
                        {
                            for (const Cube& c : myLemmas[j])
                            {
                                if (!seen.insert(c).second) continue;
                                for (PLit p : c) mySolver.add(-X(p));
                                mySolver.add(0);
                                myInvariant.push_back(c);
                            }
                        }
                        return 0;
                    }
                }
            }
        }

    private:
        CaDiCaL::Solver mySolver;
        int myN;
        Terminator* myTerminator;
        int myVars = 0;
        std::vector<int> myX, myY;
        int myActInit = 0;
        std::vector<int> myAct;                     // [0] unused
        std::vector<std::vector<Cube>> myLemmas;    // cubes blocked up to level i
        std::vector<Cube> myInvariant;

        int fresh() { return ++myVars; }
        int X(PLit p) const { return p > 0 ? myX[p - 1] : -myX[-p - 1]; }
        int Y(PLit p) const { return p > 0 ? myY[p - 1] : -myY[-p - 1]; }

        // 10, 20, or 0 when the time is up: checked before every call too,
        // since a run of short calls never reaches the solver's own check
        int
        solve()
        {
            if (myTerminator->terminate())
            {
                mySolver.reset_assumptions();   // and the constraint
                return 0;
            }
            ++calls;
            return solveWith(mySolver);
        }

        void
        addLevel()
        {
            myAct.push_back(fresh());
            myLemmas.push_back(std::vector<Cube>());
        }

        void
        assumeFrame(size_t i)
        {
            if (i == 0)
                mySolver.assume(myActInit);
            else
                for (size_t j = i; j < myAct.size(); ++j) mySolver.assume(myAct[j]);
        }

        // 10 if an initial state satisfies the cube, 20 if none, 0 if stopped
        int
        meetsInit(const Cube& cube)
        {
            mySolver.assume(myActInit);
            for (PLit p : cube) mySolver.assume(X(p));
            return solve();
        }

        void
        addLemma(const Cube& cube, size_t i)
        {
            mySolver.add(-myAct[i]);
            for (PLit p : cube) mySolver.add(-X(p));
            mySolver.add(0);
            myLemmas[i].push_back(cube);
        }

        // Is the cube inductive relative to frame i-1, that is, is
        //   F(i-1)(x) and not cube(x) and T(x,y) and cube(y)
        // unsatisfiable? 20: yes, with the literals of the cube the proof
        // used in core; 10: no, with a full predecessor state; 0: stopped
        int
        relative(const Cube& cube, size_t i, Cube* predecessor, Cube* core)
        {
            // not cube(x) holds for this call only
            for (PLit p : cube) mySolver.constrain(-X(p));
            mySolver.constrain(0);
            assumeFrame(i - 1);
            for (PLit p : cube) mySolver.assume(Y(p));
            const int r = solve();
            if (r == 10 && predecessor)
            {
                for (int p = 1; p <= myN; ++p)
                    predecessor->push_back(mySolver.val(X(p)) > 0 ? p : -p);
            }
            if (r == 20 && core)
            {
                for (PLit p : cube)
                    if (mySolver.failed(Y(p))) core->push_back(p);
            }
            return r;
        }

        static const size_t maxDropAttempts = 64;

        // a sub-cube of cube that is still inductive relative to frame i-1
        // and disjoint from the initial states; false if stopped
        bool
        generalize(const Cube& cube, const Cube& core, size_t i, Cube& result)
        {
            result = cube;
            if (!core.empty() && core.size() < cube.size())
            {
                const int r = meetsInit(core);
                if (r == 0) return false;
                if (r == 20)
                {
                    const int s = relative(core, i, nullptr, nullptr);
                    if (s == 0) return false;
                    if (s == 20) result = core;
                }
            }
            // try to drop each literal, but not too often: the cubes of
            // full states have a literal for every proposition
            size_t attempts = 0;
            for (size_t k = 0; k < result.size() && result.size() > 1 && attempts < maxDropAttempts; ++attempts)
            {
                Cube smaller = result;
                smaller.erase(smaller.begin() + static_cast<long>(k));
                int r = meetsInit(smaller);
                if (r == 0) return false;
                if (r == 10) { ++k; continue; }
                r = relative(smaller, i, nullptr, nullptr);
                if (r == 0) return false;
                if (r == 20) result = smaller;
                else ++k;
            }
            return true;
        }
    };

    template<typename ClauseSet>
    int
    InductionRule<ClauseSet>::check(const std::vector<Cube>& blocked,
            std::set<long>& premises, const Clock& clock, double deadline)
    {
        Terminator terminator;
        terminator.clock = &clock;
        terminator.deadline = deadline;
        terminator.stop = myStop;
        CaDiCaL::Solver solver;
        solver.connect_terminator(&terminator);
        const int n = static_cast<int>(myPropositions.size());
        int vars = 2 * n;
        auto X = [](PLit p) { return p; };
        auto Y = [n](PLit p) { return p > 0 ? p + n : p - n; };
        const int actInit = ++vars;
        const int actInvariant = ++vars;
        std::vector<int> selector;
        std::unordered_map<int, long> selectorClause;
        for (const InputClause& c : myClauses)
        {
            const int s = ++vars;
            selector.push_back(s);
            selectorClause[s] = c.id;
            if (c.kind == InputClause::initial)
            {
                solver.add(-s); solver.add(-actInit);
                for (PLit p : c.now) solver.add(X(p));
                solver.add(0);
            }
            else if (c.kind == InputClause::universal)
            {
                solver.add(-s);
                for (PLit p : c.now) solver.add(X(p));
                solver.add(0);
                solver.add(-s);
                for (PLit p : c.now) solver.add(Y(p));
                solver.add(0);
            }
            else
            {
                solver.add(-s);
                for (PLit p : c.now) solver.add(X(p));
                for (PLit p : c.next) solver.add(Y(p));
                solver.add(0);
            }
        }
        for (const Cube& cube : blocked)
        {
            solver.add(-actInvariant);
            for (PLit p : cube) solver.add(-X(p));
            solver.add(0);
        }
        auto collect = [&]() {
            for (int s : selector)
                if (solver.failed(s)) premises.insert(selectorClause[s]);
        };
        for (const Cube& cube : blocked)
        {
            // initiation: no initial state lies in the cube
            if (terminator.terminate()) return -1;
            for (int s : selector) solver.assume(s);
            solver.assume(actInit);
            for (PLit p : cube) solver.assume(X(p));
            ++myStats.solverCalls;
            int r = solveWith(solver);
            if (r == 0) return -1;
            if (r != 20) return 0;
            collect();
            // consecution: no step from a state of I enters the cube
            if (terminator.terminate()) return -1;
            for (int s : selector) solver.assume(s);
            solver.assume(actInvariant);
            for (PLit p : cube) solver.assume(Y(p));
            ++myStats.solverCalls;
            r = solveWith(solver);
            if (r == 0) return -1;
            if (r != 20) return 0;
            collect();
        }
        return 1;
    }

    // The "pending or done" candidates. For an eventuality literal l with
    // waiting literal w_l and a literal m that unit propagation over the
    // universal clauses derives from l (l itself included), the candidate
    // is the clause  w_l or m:  "l is still awaited, or what l brings is
    // in place". Typically m is a latch that l sets: the augmentation
    // clause D or l or w_l makes the candidate true initially, the step
    // clause not m or next(m) keeps m, and the augmentation step clause
    // not w_l or next(l or w_l) says that waiting ends only with l, which
    // gives m. Such a clause cannot be stated before augmentation, and
    // backward reasoning (step resolution, loop search) cannot find it,
    // since it depends on the initial states.
    //
    // With these come literal candidates (see below).
    //
    // The candidates are only guesses: whether one is concluded is
    // decided by houdini() and by the final check, so nothing here bears
    // on soundness. known: the number of propositions of the clause set;
    // a waiting literal that does not occur in it is left out.
    template<typename ClauseSet>
    std::vector<typename InductionRule<ClauseSet>::Cube>
    InductionRule<ClauseSet>::pendingCandidates(
            const std::vector<Waiting>& waiting, int known)
    {
        static const size_t maxCandidates = 200000;
        std::vector<Cube> result;
        // unit propagation by counting false literals
        std::vector<const std::vector<PLit>*> universal;
        for (const InputClause& c : myClauses)
            if (c.kind == InputClause::universal) universal.push_back(&c.now);
        std::vector<std::vector<int>> occurrences(2 * static_cast<size_t>(known) + 2);
        for (size_t ci = 0; ci < universal.size(); ++ci)
            for (PLit p : *universal[ci])
                occurrences[index(p)].push_back(static_cast<int>(ci));
        std::vector<signed char> value(static_cast<size_t>(known) + 1, 0);
        std::vector<int> falseCount(universal.size(), 0);
        std::vector<PLit> trail;
        std::vector<int> touched;
        auto valueOf = [&value](PLit p) {
            const signed char v = value[static_cast<size_t>(std::abs(p))];
            return p > 0 ? v : static_cast<signed char>(-v);
        };
        // makes the literals from position start of the trail true and
        // propagates; false on a conflict
        auto propagate = [&](size_t start) {
            for (size_t k = start; k < trail.size(); ++k)
            {
                const PLit p = trail[k];
                for (int ci : occurrences[index(-p)])
                {
                    const std::vector<PLit>& clause = *universal[static_cast<size_t>(ci)];
                    ++falseCount[static_cast<size_t>(ci)];
                    touched.push_back(ci);
                    if (static_cast<size_t>(falseCount[static_cast<size_t>(ci)]) + 1 < clause.size())
                        continue;
                    PLit unit = 0;
                    bool satisfied = false;
                    size_t open = 0;
                    for (PLit q : clause)
                    {
                        const signed char v = valueOf(q);
                        if (v > 0) { satisfied = true; break; }
                        if (v == 0 && q != unit) { unit = q; ++open; }
                    }
                    if (satisfied) continue;
                    if (open == 0) return false;
                    if (open == 1)
                    {
                        value[static_cast<size_t>(std::abs(unit))] = unit > 0 ? 1 : -1;
                        trail.push_back(unit);
                    }
                }
            }
            return true;
        };
        // the unit consequences of the universal clauses alone
        for (const std::vector<PLit>* clause : universal)
        {
            if (clause->empty()) return result;
            if (clause->size() == 1)
            {
                const PLit p = (*clause)[0];
                if (valueOf(p) < 0) return result;
                if (valueOf(p) == 0)
                {
                    value[static_cast<size_t>(std::abs(p))] = p > 0 ? 1 : -1;
                    trail.push_back(p);
                }
            }
        }
        if (!propagate(0)) return result;
        const size_t base = trail.size();
        touched.clear();    // the counts of the base stay
        auto undo = [&]() {
            for (size_t k = base; k < trail.size(); ++k)
                value[static_cast<size_t>(std::abs(trail[k]))] = 0;
            trail.resize(base);
            for (int ci : touched) --falseCount[static_cast<size_t>(ci)];
            touched.clear();
        };
        // Literal candidates: the literals that unit propagation derives
        // from the initial clauses with the universal ones, and not from
        // the universal ones alone. (Other literals may be invariants
        // too; the literal targets of forward IC3 cover those. Taking
        // every literal as a candidate costs a solver call for almost
        // every one.) They go first: reduce() then prefers them to the
        // clauses they imply.
        {
            bool consistent = true;
            bool changed = true;
            while (consistent && changed)
            {
                changed = false;
                for (const InputClause& c : myClauses)
                {
                    if (c.kind != InputClause::initial) continue;
                    PLit unit = 0;
                    bool satisfied = false;
                    size_t open = 0;
                    for (PLit q : c.now)
                    {
                        const signed char v = valueOf(q);
                        if (v > 0) { satisfied = true; break; }
                        if (v == 0 && q != unit) { unit = q; ++open; }
                    }
                    if (satisfied) continue;
                    if (open == 0) { consistent = false; break; }
                    if (open == 1)
                    {
                        const size_t from = trail.size();
                        value[static_cast<size_t>(std::abs(unit))] = unit > 0 ? 1 : -1;
                        trail.push_back(unit);
                        changed = true;
                        if (!propagate(from)) { consistent = false; break; }
                    }
                }
            }
            if (consistent)
                for (size_t k = base; k < trail.size(); ++k)
                    result.push_back(Cube(1, -trail[k]));
            undo();
        }
        std::set<Cube> seen;
        for (const Waiting& lw : waiting)
        {
            const PLit l = toPLit(lw.first);
            const PLit w = toPLit(lw.second);
            if (std::abs(l) > known || std::abs(w) > known) continue;
            if (valueOf(l) != 0) continue;  // l is always true or never
            value[static_cast<size_t>(std::abs(l))] = l > 0 ? 1 : -1;
            trail.push_back(l);
            const bool consistent = propagate(base);
            if (consistent)
            {
                for (size_t k = base; k < trail.size() && result.size() < maxCandidates; ++k)
                {
                    const PLit m = trail[k];
                    if (std::abs(m) == std::abs(w)) continue;
                    Cube cube;
                    cube.push_back(-w);
                    cube.push_back(-m);
                    std::sort(cube.begin(), cube.end());
                    if (seen.insert(cube).second) result.push_back(cube);
                }
            }
            undo();
        }
        return result;
    }

    // The Houdini scheme (Flanagan and Leino): the largest subset K of
    // the candidate clauses such that, with J the clauses given as
    // invariant (an inductive set, or empty),
    //   (initiation)  the initial and universal clauses imply every
    //                 clause of K (the final check may use more: see the
    //                 induction rule above), and
    //   (consecution) J, K, the universal clauses and the step clauses,
    //                 with the universal clauses at the next moment,
    //                 imply every clause of K at the next moment.
    // Candidates false in some initial state are removed first. Then,
    // while there is a step from a state satisfying J, K and the universal
    // clauses to a state falsifying a clause of K, every clause false in
    // that state is removed. The clauses removed are in no inductive
    // subset, so the result is the largest one; J and K together are
    // inductive, which is the side condition of the induction rule. (The
    // final check establishes it again for what is concluded.)
    //
    // Candidates that the universal clauses and J imply propositionally
    // get the status "implied" and are left out: they need no induction,
    // and resolution has them or does not want them.
    // Returns false if stopped; nothing may be concluded then.
    template<typename ClauseSet>
    bool
    InductionRule<ClauseSet>::houdini(const std::vector<Cube>& candidates,
            const std::vector<Cube>& invariant,
            std::vector<CandidateStatus>& status, Terminator& terminator)
    {
        status.assign(candidates.size(), inductive);
        if (candidates.empty()) return true;
        CaDiCaL::Solver solver;
        solver.connect_terminator(&terminator);
        const int n = static_cast<int>(myPropositions.size());
        int vars = 2 * n;
        auto X = [](PLit p) { return p; };
        auto Y = [n](PLit p) { return p > 0 ? p + n : p - n; };
        const int actInit = ++vars;
        for (const InputClause& c : myClauses)
        {
            if (c.kind == InputClause::initial)
            {
                solver.add(-actInit);
                for (PLit p : c.now) solver.add(X(p));
                solver.add(0);
            }
            else if (c.kind == InputClause::universal)
            {
                for (PLit p : c.now) solver.add(X(p));
                solver.add(0);
                for (PLit p : c.now) solver.add(Y(p));
                solver.add(0);
            }
            else
            {
                for (PLit p : c.now) solver.add(X(p));
                for (PLit p : c.next) solver.add(Y(p));
                solver.add(0);
            }
        }
        for (const Cube& cube : invariant)
        {
            for (PLit p : cube) solver.add(-X(p));
            solver.add(0);
        }
        auto solve = [&]() {
            // (the solver is not used again after a stop)
            if (terminator.terminate()) return 0;
            ++myStats.solverCalls;
            return solveWith(solver);
        };
        // is the cube true at x in the model?
        auto holdsAt = [&solver](const Cube& cube, int shift) {
            for (PLit p : cube)
            {
                const int v = p > 0 ? p + shift : p - shift;
                if (solver.val(v) != v) return false;
            }
            return true;
        };
        // For candidate i: the clause holds at x under activation[i];
        // falseNow[i] implies that it is false at x, falseNext[i] that it
        // is false at y. A query "some candidate is false" is a
        // constraint (a disjunction for one call) over these literals;
        // the preferred values make the solver falsify as many
        // candidates as it can, so that one answer removes many.
        std::vector<int> activation(candidates.size()), falseNow(candidates.size()),
            falseNext(candidates.size());
        for (size_t i = 0; i < candidates.size(); ++i)
        {
            activation[i] = ++vars;
            falseNow[i] = ++vars;
            falseNext[i] = ++vars;
            solver.add(-activation[i]);
            for (PLit p : candidates[i]) solver.add(-X(p));
            solver.add(0);
            for (PLit p : candidates[i])
            {
                solver.add(-falseNow[i]);
                solver.add(X(p));
                solver.add(0);
                solver.add(-falseNext[i]);
                solver.add(Y(p));
                solver.add(0);
            }
        }
        // the solver decides the literals of the remaining candidates so
        // as to make them false (at x, or at y)
        auto prefer = [&](bool next) {
            for (size_t i = 0; i < candidates.size(); ++i)
            {
                if (status[i] != inductive) continue;
                for (PLit p : candidates[i]) solver.phase(next ? Y(p) : X(p));
            }
        };
        // initiation: while an initial state falsifies a candidate, every
        // candidate false in that state goes
        while (true)
        {
            bool any = false;
            for (size_t i = 0; i < candidates.size(); ++i)
            {
                if (status[i] != inductive) continue;
                any = true;
                solver.constrain(falseNow[i]);
            }
            if (!any) return true;
            solver.constrain(0);
            solver.assume(actInit);
            prefer(false);
            const int r = solve();
            if (r == 0) return false;
            if (r == 20) break;
            bool removed = false;
            for (size_t i = 0; i < candidates.size(); ++i)
            {
                if (status[i] == inductive && holdsAt(candidates[i], 0))
                {
                    status[i] = notInitial;
                    removed = true;
                }
            }
            if (!removed) return false;     // cannot happen
        }
        // consecution: while there is a step from a state satisfying the
        // remaining candidates to a state falsifying one of them, every
        // candidate false in the second state goes
        while (true)
        {
            bool any = false;
            for (size_t i = 0; i < candidates.size(); ++i)
            {
                if (status[i] != inductive) continue;
                any = true;
                solver.constrain(falseNext[i]);
            }
            if (!any) return true;
            solver.constrain(0);
            for (size_t i = 0; i < candidates.size(); ++i)
                if (status[i] == inductive) solver.assume(activation[i]);
            prefer(true);
            const int r = solve();
            if (r == 0) return false;
            if (r == 20) break;
            bool removed = false;
            for (size_t i = 0; i < candidates.size(); ++i)
            {
                if (status[i] == inductive && holdsAt(candidates[i], n))
                {
                    status[i] = notInductive;
                    removed = true;
                }
            }
            if (!removed) return false;     // cannot happen
        }
        // propositional consequences of the universal clauses and J
        for (size_t i = 0; i < candidates.size(); ++i)
        {
            if (status[i] != inductive) continue;
            for (PLit p : candidates[i]) solver.assume(X(p));
            const int r = solve();
            if (r == 0) return false;
            if (r == 20) status[i] = implied;
        }
        return true;
    }

    // Removes from blocked the droppable cubes whose clauses follow
    // propositionally from the universal clauses and the clauses kept.
    // The rest is still inductive: what it implies together with the
    // universal clauses is what the whole set implied. Later candidates
    // go first, so that of w_l or m and its consequence w_l or m' the
    // first is kept. Stops silently when the time is up.
    template<typename ClauseSet>
    void
    InductionRule<ClauseSet>::reduce(std::vector<Cube>& blocked,
            const std::set<Cube>& droppable, Terminator& terminator)
    {
        if (droppable.empty()) return;
        CaDiCaL::Solver solver;
        solver.connect_terminator(&terminator);
        int vars = static_cast<int>(myPropositions.size());
        for (const InputClause& c : myClauses)
        {
            if (c.kind != InputClause::universal) continue;
            for (PLit p : c.now) solver.add(p);
            solver.add(0);
        }
        std::vector<int> selector(blocked.size(), 0);
        std::vector<char> kept(blocked.size(), 1);
        for (size_t i = 0; i < blocked.size(); ++i)
        {
            selector[i] = ++vars;
            solver.add(-selector[i]);
            for (PLit p : blocked[i]) solver.add(-p);
            solver.add(0);
        }
        for (size_t i = blocked.size(); i-- > 0; )
        {
            if (!droppable.count(blocked[i])) continue;
            if (terminator.terminate()) break;
            for (size_t j = 0; j < blocked.size(); ++j)
                if (j != i && kept[j]) solver.assume(selector[j]);
            for (PLit p : blocked[i]) solver.assume(p);
            ++myStats.solverCalls;
            const int r = solveWith(solver);
            if (r == 0) break;
            if (r == 20) kept[i] = 0;
        }
        std::vector<Cube> result;
        for (size_t i = 0; i < blocked.size(); ++i)
            if (kept[i]) result.push_back(blocked[i]);
        blocked.swap(result);
    }

    template<typename ClauseSet>
    std::vector<typename ClauseSet::UClause>
    InductionRule<ClauseSet>::apply(const ClauseSet& clauseSet, double budget,
            double perTarget, bool units, bool augmented, bool candidateClauses,
            const std::vector<Waiting>& waiting)
    {
        Clock clock;
        std::vector<typename ClauseSet::UClause> result;
        read(clauseSet);
        const int known = static_cast<int>(myPropositions.size());
        for (const InputClause& c : myClauses)
            myStats.literals += c.now.size() + c.next.size();
        myStats.augmented = augmented;
        myStats.candidatesOnly = candidateClauses && !units && !augmented;
        // the candidates of the augmented clause set (before n is fixed:
        // toPLit may meet a waiting literal that is in no clause)
        std::vector<Cube> pending;
        // The candidate pass is meant to be cheap, and its solver holds
        // the clause set twice: it is skipped for a very large clause
        // set (38 million literal occurrences after the first saturation
        // of anzu/genbuf_c/spec_c_13.negated, where just loading them
        // took 5 to 10 seconds).
        static const unsigned long maxLiteralsForCandidates = 5000000;
        if (candidateClauses && myStats.literals > maxLiteralsForCandidates)
            myStats.pendingSkipped = true;
        else if (candidateClauses && known > 0)
        {
            pending = pendingCandidates(waiting, known);
        }
        const int n = static_cast<int>(myPropositions.size());
        myStats.propositions = static_cast<unsigned long>(n);
        if (n == 0)
            return result;
        Terminator terminator;
        terminator.clock = &clock;
        // the engine is only made when literal targets are tried: it
        // holds the clause set twice, which takes time for a large one
        std::unique_ptr<Engine> engine;
        // without it, the invariant found so far
        std::vector<Cube> candidateInvariant;

        // 0. the pending-or-done candidates: the largest inductive subset
        //    becomes part of the invariant; the literal targets below may
        //    use it, and the final check covers all of it
        std::vector<CandidateStatus> pendingStatus;
        std::set<Cube> pendingProved;
        for (const Cube& cube : pending)
        {
            if (cube.size() == 1) ++myStats.literalCandidates;
            else ++myStats.pendingCandidates;
        }
        if (!pending.empty())
        {
            terminator.deadline = budget / 4;
            if (houdini(pending, candidateInvariant, pendingStatus, terminator))
            {
                for (size_t i = 0; i < pending.size(); ++i)
                {
                    const bool literal = pending[i].size() == 1;
                    if (pendingStatus[i] == implied)
                        ++(literal ? myStats.literalImplied : myStats.pendingImplied);
                    else if (pendingStatus[i] == notInitial)
                    {
                        if (!literal) ++myStats.pendingNotInitial;
                    }
                    else if (pendingStatus[i] == inductive)
                    {
                        candidateInvariant.push_back(pending[i]);
                        pendingProved.insert(pending[i]);
                    }
                }
            }
            else
            {
                myStats.pendingStopped = true;
                pendingStatus.clear();
            }
            myStats.pendingSeconds = clock.seconds();
        }
        const size_t invariantsBeforeUnits = candidateInvariant.size();
        const double unitsStart = clock.seconds();
        // the literal targets may use what is left of the budget
        const double unitsBudget = budget - unitsStart;

        // 1. literals that hold somewhere on a bounded path from an initial
        //    state are no candidates
        std::vector<char> seen(2 * static_cast<size_t>(n) + 2, 0);
        bool initialState = false;
        if (units && unitsBudget > 0)
        {
            terminator.deadline = unitsStart + unitsBudget / 2;
            CaDiCaL::Solver bmc;
            bmc.connect_terminator(&terminator);
            std::vector<std::vector<int>> state;
            int vars = 0;
            auto at = [&state](size_t d, PLit p) { return p > 0 ? state[d][p - 1] : -state[d][-p - 1]; };
            auto extend = [&]() {
                const size_t d = state.size();
                state.push_back(std::vector<int>());
                for (int p = 0; p < n; ++p) state[d].push_back(++vars);
                for (const InputClause& c : myClauses)
                {
                    if (c.kind == InputClause::initial && d != 0) continue;
                    if (c.kind == InputClause::step)
                    {
                        if (d == 0) continue;
                        for (PLit p : c.now) bmc.add(at(d - 1, p));
                        for (PLit p : c.next) bmc.add(at(d, p));
                    }
                    else
                        for (PLit p : c.now) bmc.add(at(d, p));
                    bmc.add(0);
                }
            };
            auto harvest = [&](size_t depth) {
                for (size_t d = 0; d <= depth; ++d)
                    for (int p = 1; p <= n; ++p)
                        seen[index(bmc.val(at(d, p)) > 0 ? p : -p)] = 1;
            };
            const size_t maxDepth = 20;
            int depth = -1;
            for (size_t d = 0; d <= maxDepth; ++d)
            {
                while (state.size() <= d) extend();
                ++myStats.solverCalls;
                if (solveWith(bmc) != 10) break;
                depth = static_cast<int>(d);
                harvest(d);
            }
            // depth < 0: no initial state, or stopped: no literal targets
            initialState = depth >= 0;
            for (int p = 1; initialState && p <= n && clock.seconds() < unitsStart + unitsBudget / 2; ++p)
            {
                for (int sign = 1; sign >= -1; sign -= 2)
                {
                    const PLit l = sign * p;
                    if (seen[index(l)]) continue;
                    for (int d = 0; d <= depth; ++d)
                    {
                        bmc.assume(at(static_cast<size_t>(d), l));
                        ++myStats.solverCalls;
                        const int r = solveWith(bmc);
                        if (r == 10) { harvest(static_cast<size_t>(d)); break; }
                        if (r == 0) break;
                    }
                }
            }
        }

        // 2. forward IC3 on each remaining literal
        std::vector<PLit> candidates;
        for (int p = 1; initialState && p <= n; ++p)
        {
            if (!seen[index(p)]) candidates.push_back(p);
            if (!seen[index(-p)]) candidates.push_back(-p);
        }
        myStats.candidates = candidates.size();
        for (PLit l : candidates)
        {
            if (seen[index(l)])
            {
                // found on the path of an earlier target
                ++myStats.reachable;
                continue;
            }
            const double left = budget - clock.seconds();
            // nothing proved in a quarter of the budget: the rule is not
            // likely to pay for itself on this problem
            const bool hopeless = myStats.proved == 0
                && clock.seconds() - unitsStart > unitsBudget / 4;
            if (left <= 0 || hopeless || SignalHandling::pendingSignal() != 0)
            {
                ++myStats.unknown;
                continue;
            }
            terminator.deadline = clock.seconds() + std::min(perTarget, left);
            std::vector<std::vector<PLit>> path;
            if (!engine)
            {
                engine.reset(new Engine(myClauses, n, &terminator));
                for (const Cube& cube : candidateInvariant) engine->addInvariant(cube);
            }
            const int r = engine->prove(l, path);
            if (r == 0)
                ++myStats.proved;
            else if (r == 1)
            {
                ++myStats.reachable;
                for (const std::vector<PLit>& s : path)
                    for (PLit p : s) seen[index(p)] = 1;
            }
            else
                ++myStats.unknown;
        }
        if (engine)
        {
            myStats.solverCalls += engine->calls;
            candidateInvariant = engine->invariant();
        }
        const size_t unitInvariants = candidateInvariant.size() - invariantsBeforeUnits;

        // 2a. the literal targets added to the invariant: candidates that
        //     were not inductive may be so relative to it
        if (unitInvariants > 0 && !pendingStatus.empty() && clock.seconds() < budget)
        {
            const Clock again;
            std::vector<Cube> retry;
            for (size_t i = 0; i < pending.size(); ++i)
                if (pendingStatus[i] == notInductive) retry.push_back(pending[i]);
            std::vector<CandidateStatus> retryStatus;
            terminator.deadline = budget;
            if (houdini(retry, candidateInvariant, retryStatus, terminator))
            {
                for (size_t i = 0; i < retry.size(); ++i)
                {
                    if (retryStatus[i] == implied)
                        ++(retry[i].size() == 1 ? myStats.literalImplied : myStats.pendingImplied);
                    else if (retryStatus[i] == inductive)
                    {
                        candidateInvariant.push_back(retry[i]);
                        pendingProved.insert(retry[i]);
                    }
                }
            }
            myStats.pendingSeconds += again.seconds();
        }
        for (const Cube& cube : pendingProved)
        {
            if (cube.size() == 1) ++myStats.literalInductive;
            else ++myStats.pendingInductive;
        }

        // 3. check both side conditions again and conclude
        std::vector<Cube> blocked = candidateInvariant;
        std::set<long> premises;
        if (!blocked.empty())
        {
            // pending-or-done clauses that the others imply are not worth
            // concluding
            {
                const Clock reducing;
                terminator.deadline = std::max(budget, clock.seconds() + budget / 10);
                reduce(blocked, pendingProved, terminator);
                myStats.pendingSeconds += reducing.seconds();
            }
            // the check gets the rest of the budget and as much again
            const int checked = blocked.empty() ? 1 :
                check(blocked, premises, clock, std::max(2 * budget, clock.seconds() + budget));
            if (checked == 0)
            {
                myStats.rejected = true;
                std::cerr << "Warning: the induction rule's final check failed; "
                          << "nothing is concluded" << std::endl;
            }
            else if (checked < 0)
                myStats.checkStopped = true;
            else
            {
                std::ostringstream info;
                info << "induction(";
                bool first = true;
                for (long id : premises)
                {
                    info << (first ? "" : ",") << id;
                    first = false;
                }
                info << ")";
                const clauseid_t note = Provenance::addNote(info.str());
                if (Proofs::Log::current)
                {
                    Proofs::Induction record;
                    for (const Cube& cube : blocked)
                    {
                        std::vector<Proofs::Lit> member;
                        for (PLit p : cube) member.push_back(Proofs::toLit(toLiteral(-p)));
                        record.members.push_back(member);
                    }
                    record.premises.assign(premises.begin(), premises.end());
                    Proofs::Log::current->induction(note, record);
                }
                for (const Cube& cube : blocked)
                {
                    typename ClauseSet::LiteralList clause;
                    for (PLit p : cube) clause.push_back(toLiteral(-p));
                    result.push_back(ClauseSet::make_uclause(clause,
                                Provenance(Provenance::note, note, result.size())));
                    if (!pendingProved.count(cube)) ++myStats.unitClauses;
                    else if (cube.size() == 1) ++myStats.literalConcluded;
                    else ++myStats.pendingConcluded;
                }
                myStats.clauses = result.size();
                myStats.premises = premises.size();
            }
        }
        myStats.seconds = clock.seconds();
        return result;
    }
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __INDUCTIONRULE_H__
