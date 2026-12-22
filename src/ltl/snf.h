/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  LTL to SNF translation: separated normal form         * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __LTL_SNF_H__
#define __LTL_SNF_H__

#include <ostream>
#include <string>
#include <unordered_map>
#include <vector>
#include "ltl/formula.h"

namespace Ltl
{
    // A list of formulas in reverse order: back() is the head of the list.
    // The OCaml code builds its lists by prepending (x :: l), which is
    // push_back here.
    typedef std::vector<const Node*> RList;

    // A clause: a list of literals, next(literal)s or a sometime(literal).
    typedef std::vector<const Node*> Clause;

    // A list of clauses stored flat: clause k is
    // literals[start[k]] ... literals[start[k + 1] - 1].
    struct ClauseSet
    {
        std::vector<const Node*> literals;
        std::vector<size_t> start = std::vector<size_t>(1, 0);

        size_t size() const { return start.size() - 1; }
        const Node* const* begin(size_t k) const { return literals.data() + start[k]; }
        const Node* const* end(size_t k) const { return literals.data() + start[k + 1]; }
    };

    // The clauses of the SNF, ready to print
    struct Clauses
    {
        ClauseSet initial, universal, step, eventuality;
    };

    // Departures from the translation of the OCaml clausifier. With none,
    // the SNF is the OCaml one, byte for byte; each makes it smaller.
    struct Improvements
    {
        // give a subformula renamed more than once one name and one
        // translation (the OCaml code renames each occurrence apart, which
        // can make the SNF exponentially larger)
        bool share = false;
        // f until g on literals with one name p rather than two:
        // p -> f | g, p -> g | next p, p -> sometime g (unless: no
        // eventuality)
        bool until = false;
        // rename a disjunct only where multiplying out would give more
        // clauses (not where the rest of the disjunction is one clause)
        // In a formula without temporal operators, which is otherwise not
        // renamed at all, rename the conjunctions in a disjunction that
        // would give more than SnfTranslator::maxClauses clauses
        bool cnf = false;
        // drop the names that are true at all times (a top-level always)
        bool top = false;
        // replace a name defined only as another literal (not x | y) by it
        bool alias = false;
        // eliminate a name by resolving its uses with its definitions,
        // where that makes no more clauses or literals (G (a -> F b) is
        // the eventuality clause not a | sometime b)
        bool inline_ = false;
        // present literals before next ones in a clause, as TRP++ reads
        // them (the OCaml code keeps the order of the formula)
        bool order = false;

        bool any() const { return share || until || cnf || top || alias || inline_ || order; }

        static Improvements
        all()
        {
            Improvements i;
            i.share = i.until = i.cnf = i.top = i.alias = i.inline_ = i.order = true;
            return i;
        }
    };

    // The translation of a formula in NNF into SNF (Fofunctions.dsnfWrap
    // and dsnf, then cnf and clausify). Without improvements, the results
    // are those of the OCaml code, including the names and the order of
    // the new propositions.
    //   renaming: transform disjunctions of non-literals by renaming
    //             (option -r) rather than by distribution.
    class SnfTranslator
    {
    public:
        SnfTranslator(Store& store, bool renaming, const Improvements& improvements = Improvements())
        : myStore(store), myRenaming(renaming), myShare(improvements.share),
          myImprovements(improvements), myFirstName(store.atoms()) { }

        Clauses translate(const Node* f);

    private:
        struct Result
        {
            const Node* i;     // the formula that holds at the start
            RList u, s, e;     // universal, step and eventuality formulas
        };

        Store& myStore;
        bool myRenaming;
        bool myShare;
        Improvements myImprovements;
        unsigned myFirstName;   // the propositions from here on are new
        unsigned myCount = 0;
        // renamed formulas and their names (Fofunctions.seenTable)
        std::unordered_map<const Node*, const Node*> mySeen;
        std::unordered_map<const Node*, const Node*> myCnf, myCnfAux;
        std::unordered_map<const Node*, bool> myOneClause;

        const Node* newLiteral();
        const Node* rename(const Node* p, const Node* f);
        bool isSeen(const Node* f) const { return mySeen.count(f) != 0; }

        Result wrap(const Node* f);
        Result wrapAnd(const Node* x, const Node* y);
        Result dsnf(const Node* f);
        Result dsnfUnseen(const Node* f);
        // with sharing: the name f was given by an earlier renaming, or
        // nullptr; and the record of a name for f
        const Node* sharedName(const Node* f) const;
        void share(const Node* f, const Node* p) { if (myShare) mySeen[f] = p; }
        Result dsnfAnd(const Node* x, const Node* y);
        Result dsnfOr(const Node* f, const Node* g);
        Result combine(std::vector<Result>& parts, Kind conn);
        bool translatesToOneClause(const Node* f);

        // formulas without temporal operators (improvement cnf)
        static constexpr double maxClauses = 64;
        double clauseCount(const Node* f);
        const Node* renameLarge(const Node* f, RList& definitions);
        bool renamesLarge() const { return myRenaming && myImprovements.cnf; }
        std::unordered_map<const Node*, double> myClauseCount;
        std::unordered_map<const Node*, const Node*> myRenamedLarge;

        // a list of clauses without repetitions, each in the place of its
        // last occurrence (Fofunctions.unionAll on lists of clauses)
        class ClauseList;
        // left operands of disjunctions still to be multiplied out
        struct Pending
        {
            const Node* f;
            const Pending* next;
        };

        const Node* cnf(const Node* f);
        const Node* cnfAux(const Node* f);
        void clausifyCnf(const Node* f, ClauseList& clauses);
        void multiply(const Node* f, const Pending* pending, std::vector<const Node*>& leaves,
                      ClauseList& clauses);
        void clausifyParts(const Node* f, ClauseList& clauses);
        void addLiterals(const Node* f, Clause& literals);
        void keepLast(Clause& literals);
        void finish(Clause& literals);
    };

    // The reductions of the SNF (improvements top, alias and inline): the
    // propositions from firstName on are the new ones, which may go.
    void reduce(Clauses& clauses, Store& store, unsigned firstName, const Improvements& improvements);

    // Writes the text of the SNF as the OCaml clausifier prints it. With
    // safeNames, propositions named like a keyword of TRP++'s SNF syntax
    // (and, or, not, always, sometime, next, order) are renamed.
    void printSnf(const Clauses& clauses, const Store& store, bool safeNames, std::ostream& out);

    // a formula as the OCaml string_of_formula prints it
    std::string toString(const Node* f, const Store& store);
} // namespace Ltl

#endif // __LTL_SNF_H__
