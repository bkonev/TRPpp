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
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <cadical.hpp>
#include "temporal_resolution/inductionrule.h"

namespace TemporalProver
{
    // Counters printed with the statistics when --counting is given
    struct CountingStatistics
    {
        bool applied = false;
        bool own = false;               // before saturation, with its own waiting literals
        unsigned long eventualities = 0;
        unsigned long propositions = 0;
        // (R, result) for each bound tried: 0 proved, 1 reachable, -1 stopped
        std::vector<std::pair<unsigned long, int>> attempts;
        unsigned long seeded = 0;       // Houdini invariants given to IC3 (last bound tried)
        unsigned long rounds = 0;       // the bound that was proved (0: none)
        unsigned long invariant = 0;    // clauses of the certificate
        unsigned long premises = 0;     // clauses of the database it rests on
        unsigned long solverCalls = 0;
        bool rejected = false;          // the final check failed: nothing concluded
        bool checkStopped = false;      // no time for the final check
        bool certificateWritten = false;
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
    // I is found by forward IC3 on the target c_R (the engine of the
    // induction rule), for R = 1, 2, 4, ... up to a maximum. Initiation and
    // consecution are checked again by InductionRule::check, which names
    // the premises; exclusion by a separate solver call, which names its
    // own. Like initiation, exclusion only concerns states with a
    // successor: a model never visits another state. (When no state has a
    // successor, I is empty and exclusion alone refutes the clause set.)
    //
    // A certificate in this form translates into a temporal resolution
    // refutation with R loops for the derived eventuality q: cut I by the
    // value of the counter into layers I_0..I_{R-1}; each I_j and not q is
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
        // budget: seconds for the search (the final check may take as long
        // again); maxRounds: the largest bound R tried; certificateFile:
        // where to write the certificate ("" for nowhere).
        // own: before augmentation, with waiting literals of the rule's
        // own, defined from the eventuality clauses (waiting is ignored)
        bool
        apply(const ClauseSet& clauseSet, const std::vector<Waiting>& waiting,
                double budget, unsigned long maxRounds,
                const std::string& certificateFile, bool own = false);

        const std::string&
        getInfo() const { return myInfo; }

        const CountingStatistics&
        getStatistics() const { return myStats; }

        void
        outputStatistics(std::ostream& os) const
        {
            os << (myStats.own ? "Counting (before saturation): eventualities "
                               : "Counting (after augmentation): eventualities ")
               << myStats.eventualities
               << ", propositions " << myStats.propositions
               << ", Houdini invariants " << myStats.seeded
               << ", bounds tried";
            if (myStats.attempts.empty())
                os << " none";
            for (const std::pair<unsigned long, int>& a : myStats.attempts)
                os << " " << a.first << (a.second == 0 ? " (proved)"
                        : a.second == 1 ? " (reachable)" : " (stopped)");
            os << ", rounds proved " << myStats.rounds
               << ", certificate clauses " << myStats.invariant
               << " from " << myStats.premises << " premises"
               << (myStats.rejected ? " (REJECTED by the final check)" : "")
               << (myStats.checkStopped ? " (no time for the final check)" : "")
               << (myStats.certificateWritten ? ", certificate written" : "")
               << ", solver calls " << myStats.solverCalls
               << ", time " << myStats.seconds << "s" << std::endl;
        }

    private:
        typedef typename Rule::PLit PLit;
        typedef typename Rule::Cube Cube;
        typedef typename Rule::InputClause InputClause;
        typedef typename ClauseSet::Proposition Proposition;

        Rule myRule;
        CountingStatistics myStats;
        std::string myInfo;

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

        // an eventuality clause D or sometime l, as literals
        struct Eventuality
        {
            std::vector<PLit> present;
            PLit goal;
        };

        static void
        counterClauses(const Counter& k, const std::vector<std::pair<PLit, PLit>>& goals,
                const std::vector<Eventuality>& eventualities,
                std::vector<InputClause>& out);

        void
        writeCertificate(const std::string& file, const Counter& k,
                const std::vector<std::pair<PLit, PLit>>& goals,
                const std::vector<Eventuality>& eventualities,
                const std::vector<InputClause>& clauses,
                const std::set<long>& premises, const std::vector<Cube>& invariant);
    };

    template<typename ClauseSet>
    void
    CountingRule<ClauseSet>::counterClauses(const Counter& k,
            const std::vector<std::pair<PLit, PLit>>& goals,
            const std::vector<Eventuality>& eventualities,
            std::vector<InputClause>& out)
    {
        auto add = [&out](typename InputClause::Kind kind,
                std::vector<PLit> now, std::vector<PLit> next) {
            InputClause c;
            c.kind = kind;
            c.now = now;
            c.next = next;
            c.id = -1;  // not a clause of the database
            out.push_back(c);
        };
        const typename InputClause::Kind I = InputClause::initial,
              U = InputClause::universal, S = InputClause::step;
        if (k.own)
        {
            // the rule's own waiting literals, defined as augmentation
            // defines TRP++'s: D or l or w_l, and not w_l or next(l or w_l)
            for (const Eventuality& ev : eventualities)
            {
                for (int j = 0; j < k.m; ++j)
                {
                    if (goals[j].first != ev.goal) continue;
                    std::vector<PLit> now = ev.present;
                    now.push_back(ev.goal);
                    now.push_back(k.w(j));
                    add(U, now, {});
                }
            }
            for (int j = 0; j < k.m; ++j)
                add(S, {-k.w(j)}, {goals[j].first, k.w(j)});
        }
        for (int j = 0; j < k.m; ++j)
        {
            const PLit l = goals[j].first, w = goals[j].second;
            const int e = k.e(j), d = k.d(j), q = k.q();
            // e_j <-> d_j or not w_j or l_j
            add(U, {-e, d, -w, l}, {});
            add(U, {e, -d}, {});
            add(U, {e, w}, {});
            add(U, {e, -l}, {});
            // q -> e_j
            add(U, {-q, e}, {});
            // d_j false initially; next d_j <-> e_j and not q
            add(I, {-d}, {});
            add(S, {-e, q}, {d});
            add(S, {-q}, {-d});
            add(S, {e}, {-d});
        }
        {
            // e_1 and ... and e_m -> q
            std::vector<PLit> all(1, k.q());
            for (int j = 0; j < k.m; ++j) all.push_back(-k.e(j));
            add(U, all, {});
        }
        for (unsigned long i = 1; i <= k.R; ++i)
        {
            const int c = k.c(i), q = k.q();
            add(I, {-c}, {});
            // next c_i <-> c_i or (c_{i-1} and q)
            add(S, {-c}, {c});
            if (i == 1)
                add(S, {-q}, {c});
            else
                add(S, {-k.c(i - 1), -q}, {c});
            add(S, {c, q}, {-c});
            if (i > 1)
                add(S, {c, k.c(i - 1)}, {-c});
        }
    }

    template<typename ClauseSet>
    bool
    CountingRule<ClauseSet>::apply(const ClauseSet& clauseSet,
            const std::vector<Waiting>& waiting, double budget,
            unsigned long maxRounds, const std::string& certificateFile, bool own)
    {
        typename Rule::Clock clock;
        myStats.applied = true;
        myStats.own = own;
        myRule.read(clauseSet);
        std::vector<std::pair<PLit, PLit>> goals;
        std::vector<Eventuality> eventualities;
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
        if (goals.empty() || n == 0)
        {
            myStats.seconds = clock.seconds();
            return false;
        }
        const std::vector<InputClause> database = myRule.myClauses;
        typename Rule::Terminator terminator;
        terminator.clock = &clock;
        terminator.deadline = budget;
        bool concluded = false;
        for (unsigned long R = 1; R <= std::max(1UL, maxRounds) && !concluded; R *= 2)
        {
            if (clock.seconds() >= budget || SignalHandling::pendingSignal() != 0)
                break;
            Counter k;
            k.n = n;
            k.m = static_cast<int>(goals.size());
            k.own = own;
            k.R = R;
            std::vector<InputClause> clauses = database;
            counterClauses(k, goals, eventualities, clauses);
            // The cheap pass of the induction rule first, as its own
            // application does: the literal candidates that Houdini finds
            // inductive over the database with the counter are given to
            // IC3 as invariants. They become part of the certificate, and
            // the final check covers them. (Without them, IC3 has to find
            // them again: on alaska/lift it did not get past one round in
            // 60 seconds.) Skipped for a very large clause set, as there.
            std::vector<Cube> seeds;
            unsigned long literals = 0;
            for (const InputClause& c : clauses)
                literals += c.now.size() + c.next.size();
            if (literals <= 5000000)
            {
                terminator.deadline = std::min(budget, clock.seconds() + budget / 4);
                withClauses(clauses, k.size(), [&]() {
                    const std::vector<Cube> candidates =
                        myRule.pendingCandidates(std::vector<Waiting>(), k.size());
                    std::vector<typename Rule::CandidateStatus> status;
                    if (myRule.houdini(candidates, std::vector<Cube>(), status, terminator))
                        for (size_t i = 0; i < candidates.size(); ++i)
                            if (status[i] == Rule::inductive)
                                seeds.push_back(candidates[i]);
                });
                terminator.deadline = budget;
            }
            myStats.seeded = seeds.size();
            std::vector<Cube> invariant;
            int result;
            {
                typename Rule::Engine engine(clauses, k.size(), &terminator);
                for (const Cube& cube : seeds) engine.addInvariant(cube);
                std::vector<std::vector<PLit>> path;
                result = engine.prove(k.c(R), path);
                myStats.solverCalls += engine.calls;
                if (result == 0)
                    invariant = engine.invariant();
            }
            myStats.attempts.push_back(std::make_pair(R, result == 0 ? 0 : result == 1 ? 1 : -1));
            if (result != 0)
            {
                if (result < 0) break;  // out of time
                continue;               // R rounds are possible: try more
            }
            // (exclusion): no state with a successor satisfies I and c_R
            // (the universal clauses now and next, the step clauses, I and
            // c_R are unsatisfiable); the selectors in the conflict name
            // the premises. I may be empty when no state has a successor.
            std::set<long> premises;
            {
                CaDiCaL::Solver solver;
                const int N = k.size();
                auto X = [](PLit p) { return p; };
                auto Y = [N](PLit p) { return p > 0 ? p + N : p - N; };
                int vars = 2 * N;
                std::vector<std::pair<int, long>> selectors;
                for (const InputClause& c : clauses)
                {
                    if (c.kind == InputClause::initial) continue;
                    const int sel = ++vars;
                    selectors.push_back(std::make_pair(sel, c.id));
                    solver.add(-sel);
                    for (PLit p : c.now) solver.add(X(p));
                    if (c.kind == InputClause::step)
                        for (PLit p : c.next) solver.add(Y(p));
                    solver.add(0);
                    if (c.kind == InputClause::universal)
                    {
                        solver.add(-sel);
                        for (PLit p : c.now) solver.add(Y(p));
                        solver.add(0);
                    }
                }
                for (const Cube& cube : invariant)
                {
                    for (PLit p : cube) solver.add(-X(p));
                    solver.add(0);
                }
                for (const std::pair<int, long>& sel : selectors) solver.assume(sel.first);
                solver.assume(X(k.c(R)));
                ++myStats.solverCalls;
                if (solver.solve() != 20)
                {
                    myStats.rejected = true;
                    std::cerr << "Warning: the counting rule's certificate does not "
                              << "exclude the last latch; nothing is concluded" << std::endl;
                    break;
                }
                for (const std::pair<int, long>& sel : selectors)
                    if (solver.failed(sel.first)) premises.insert(sel.second);
            }
            // (initiation) and (consecution), with the premises: the check of
            // the induction rule, on the database with the counter
            int checked;
            withClauses(clauses, k.size(), [&]() {
                const unsigned long callsBefore = myRule.myStats.solverCalls;
                checked = myRule.check(invariant, premises, clock,
                        std::max(2 * budget, clock.seconds() + budget));
                myStats.solverCalls += myRule.myStats.solverCalls - callsBefore;
            });
            premises.erase(-1);
            if (checked == 0)
            {
                myStats.rejected = true;
                std::cerr << "Warning: the counting rule's final check failed; "
                          << "nothing is concluded" << std::endl;
                break;
            }
            if (checked < 0)
            {
                myStats.checkStopped = true;
                break;
            }
            concluded = true;
            myStats.rounds = R;
            myStats.invariant = invariant.size();
            myStats.premises = premises.size();
            std::ostringstream info;
            info << "counting(rounds " << R << ", eventualities " << goals.size()
                 << ", certificate " << invariant.size() << " clauses; premises ";
            bool first = true;
            for (long id : premises)
            {
                info << (first ? "" : ",") << id;
                first = false;
            }
            info << ")";
            myInfo = info.str();
            if (!certificateFile.empty())
                writeCertificate(certificateFile, k, goals, eventualities, clauses, premises, invariant);
        }
        myRule.release();
        myStats.seconds = clock.seconds();
        return concluded;
    }

    // The certificate, one item per line; literals are names, with "-" for
    // negation. The counter symbols get the names cnt_w<j>, cnt_e<j>, cnt_d<j>,
    // cnt_q and cnt_c<i> (with "_" added if the input uses such names).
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
        std::ofstream os(file.c_str());
        if (!os)
        {
            std::cerr << "Cannot write the counting certificate to " << file << std::endl;
            return;
        }
        std::string prefix = "cnt";
        while (PropositionalProver::GenericSymbol::isKnown(prefix + "_q"))
            prefix += "_";
        auto name = [&](PLit p) {
            const int a = std::abs(p);
            std::string s;
            if (a <= k.n)
                s = myRule.myPropositions[a - 1].getName();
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
        myStats.certificateWritten = static_cast<bool>(os);
    }
} // namespace TemporalProver

#endif // TRP_HAVE_CADICAL
#endif // __COUNTINGRULE_H__
