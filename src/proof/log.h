/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  What the prover writes down for a proof (--proof)     * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __PROOF_LOG_H__
#define __PROOF_LOG_H__

#include <map>
#include <string>
#include <utility>
#include <unordered_set>
#include <vector>
#include "misc/scalar.h"
#include "stl_tim/clause.h"
#include "stl_tim/pclause.h"

// PROOFS, in short (doc/proof_format.md defines the file)
//
// While the prover searches, it only keeps what cannot be found again
// later, in a Log; without --proof there is none, and the only cost is a
// test of Log::current. Everything else is done at the end, for the part of
// the search that the answer rests on (writer.h).
//
//  - A clause names its parents (stl_tim/provenance.h). Only a clause that
//    has been activated can be a parent, so the log keeps these clauses,
//    and no other resolvent.
//  - A loop search repeats a saturation for each list of candidates. Only the
//    last one, which ends with the loop, proves something, and only the
//    part of it that leads to the loop: loopFound picks that part out, 12
//    bytes for each resolution step. Without a loop nothing is kept.
//  - The rules that work with a SAT solver leave the invariant they have
//    found. The solver is asked again, for a proof, at the end
//    (satproof.h).
namespace Proofs
{
    using PropositionalProver::Clause;
    using PropositionalProver::PClause;

    // the number of a proposition (its symbol id), negative if negated
    typedef int Lit;

    inline Lit
    toLit(const PropositionalProver::Literal& l)
    {
        const Lit p = static_cast<Lit>(l.getProposition().getId());
        return l.isPositive() ? p : -p;
    }

    // A clause as two lists of literals. kind: I, U, S as in
    // doc/proof_format.md; E, an eventuality clause, with its literal
    // in next
    struct RawClause
    {
        char kind = 'U';
        std::vector<Lit> now, next;
        clauseid_t id = 0;
    };

    // a clause of the main clause set; P -> next(false) as the
    // universal clause not P; the empty clause as a universal one
    RawClause
    toRaw(const Clause& clause);

    // the literals of the clause, whatever their moment
    std::vector<Lit>
    literalsOf(const Clause& clause);

    struct Loop
    {
        // a premise: next(C or l) for the member of this number, or a
        // clause of the main clause set
        struct Premise
        {
            enum Kind { hypothesis, clause } kind;
            clauseid_t id;      // the number of the member, or the clause
            bool next;          // a universal clause, at the next moment
        };
        // the resolvent of first and second, on pivot (as in first) at
        // the next moment. A step k is written k, a premise p is
        // written -1-p
        struct Step
        {
            int first, second;
            Lit pivot;
        };
        clauseid_t time = 0;    // clauses made before have smaller ids
        Lit goal = 0;
        bool sat = false;       // found by a SAT solver: no steps
        clauseid_t eventuality = 0; // the clause it has been used for
        std::vector<std::vector<Lit>> members;
        std::vector<int> derivations;   // of the members, as in Step
        std::vector<Premise> premises;
        std::vector<Step> steps;
    };

    // clauses that hold initially and are preserved by every step
    struct Induction
    {
        clauseid_t time = 0;
        std::vector<std::vector<Lit>> members;
        std::vector<clauseid_t> premises;
    };

    // universal and step clauses that follow from the clauses made before:
    // the universal ones hold in every state with a successor
    struct Consequences
    {
        clauseid_t time = 0;
        std::vector<RawClause> members;
    };

    // The counting rule's certificate (temporal_resolution/countingrule.h),
    // over the rule's own numbers: 1..propositions.size() stand for
    // propositions, then (own) one waiting literal for each goal, e_j,
    // d_j, q, c_1..c_rounds
    struct Counting
    {
        clauseid_t time = 0;
        bool own = false;       // with waiting literals of its own
        unsigned long rounds = 0;
        std::vector<Lit> propositions;
        std::vector<std::pair<int, int>> goals;
        std::vector<std::vector<int>> invariant;
        std::vector<clauseid_t> premises;

        // What the walk has excluded before (loopwalk.h), in this order:
        // every state of a model is in one of the cubes. goal: that of the
        // loop, l_j or not w_j, or 0 for states without a successor. When
        // rounds is 0, no initial state is left
        struct Exclusion
        {
            int goal;
            std::vector<std::vector<int>> cubes;
        };
        std::vector<Exclusion> exclusions;
    };

    class Log
    {
    public:
        // the log of this run, 0 without --proof
        static Log* current;

        // the clauses of the input. They and the names are never changed
        // after this, so the counting thread can read them
        template<typename ClauseSet>
        void
        start(const ClauseSet& clauseSet)
        {
            for (typename ClauseSet::const_iterator i = clauseSet.begin();
                    i != clauseSet.end(); ++i)
            {
                myInput.push_back(toRaw(**i));
                myClauses.push_back(*i);
            }
            for (typename ClauseSet::const_e_iterator i = clauseSet.eventuality_begin();
                    i != clauseSet.eventuality_end(); ++i)
            {
                RawClause c;
                c.kind = 'E';
                for (typename ClauseSet::EClause::const_present_iterator j = i->present_begin();
                        j != i->present_end(); ++j)
                    c.now.push_back(toLit(*j));
                c.next.push_back(toLit(i->getEventuality()));
                c.id = i->getId();
                myEventualities.push_back(c);
            }
            readNames(myNames);
        }

        static void
        readNames(std::map<Lit, std::string>& names);

        // MAIN CLAUSE SET
        // a clause that has been added or activated
        void
        add(const PClause& clause)
        {
            if (!myPassive.empty() && myPassive.erase(clause->getId()))
                return;
            myClauses.push_back(clause);
        }

        // a clause that is not active yet, but that a solver may use. It can
        // be added again
        void
        addPassive(const PClause& clause)
        {
            if (myPassive.insert(clause->getId()).second)
                myClauses.push_back(clause);
        }

        // the empty clause
        void
        contradiction(const PClause& clause)
        {
            myContradiction = clause;
        }

        // w is the waiting literal of l
        void
        waiting(Lit w, Lit l)
        {
            myWaiting.push_back(std::make_pair(w, l));
        }

        // LOOP SEARCH
        // the clauses for loop search are made again: forget the old ones
        void
        newLoopClauses()
        {
            myUniversals.clear();
        }

        // the clause of this id is a universal clause at the next moment
        void
        loopUniversal(clauseid_t id, clauseid_t universal)
        {
            myUniversals.push_back(std::make_pair(id, universal));
        }

        void
        startIteration()
        {
            myIteration.clear();
            myLoopContradiction = PClause();
        }

        void
        activatedInLoop(const PClause& clause)
        {
            myIteration.push_back(clause);
        }

        void
        contradictionInLoop(const PClause& clause)
        {
            myLoopContradiction = clause;
        }

        // The last iteration has given a loop for goal (no members: a loop
        // in true).
        void
        loopFound(Lit goal, const std::vector<PClause>& members);

        // a loop found by a SAT solver
        void
        frameLoopFound(Lit goal, const std::vector<std::vector<Lit>>& members);

        // the number of the last loop, for the clauses concluded from it
        clauseid_t
        lastLoop() const
        {
            return myLoops.size() - 1;
        }

        // the last loop is used for the eventuality clause of this id
        void
        useLastLoop(clauseid_t eventuality)
        {
            myLoops.back().eventuality = eventuality;
        }

        // RULES WITH A SAT SOLVER; note: the number of the note that the
        // clauses concluded carry (Provenance::note)
        void
        induction(clauseid_t note, Induction& induction);

        void
        counting(clauseid_t note, const Counting& counting);

        void
        consequences(clauseid_t note, const std::vector<RawClause>& members);

        // for the writer
        const std::vector<RawClause>& input() const { return myInput; }
        const std::vector<RawClause>& eventualities() const { return myEventualities; }
        const std::map<Lit, std::string>& names() const { return myNames; }
        const std::vector<PClause>& clauses() const { return myClauses; }
        const PClause& getContradiction() const { return myContradiction; }
        const std::vector<Loop>& loops() const { return myLoops; }
        const std::vector<std::pair<Lit, Lit>>& waiting() const { return myWaiting; }
        const std::map<clauseid_t, Induction>& inductions() const { return myInductions; }
        const std::map<clauseid_t, Counting>& countings() const { return myCountings; }
        const std::map<clauseid_t, Consequences>& consequences() const { return myConsequences; }

    private:
        std::vector<RawClause> myInput;
        std::vector<RawClause> myEventualities;
        std::map<Lit, std::string> myNames;

        std::vector<PClause> myClauses;
        // those that addPassive has added, and add has not
        std::unordered_set<clauseid_t> myPassive;
        PClause myContradiction;
        std::vector<std::pair<Lit, Lit>> myWaiting;
        std::vector<Loop> myLoops;
        std::map<clauseid_t, Induction> myInductions;
        std::map<clauseid_t, Counting> myCountings;
        std::map<clauseid_t, Consequences> myConsequences;

        // the universal clauses for loop search: their ids there, which
        // increase, and in the main clause set
        std::vector<std::pair<clauseid_t, clauseid_t>> myUniversals;
        // the clauses activated in the current iteration
        std::vector<PClause> myIteration;
        PClause myLoopContradiction;
    };
} // namespace Proofs
#endif // __PROOF_LOG_H__
