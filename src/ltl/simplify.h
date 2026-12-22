/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  LTL to SNF translation: negation normal form and      * */
/* *  simplification                                        * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __LTL_SIMPLIFY_H__
#define __LTL_SIMPLIFY_H__

#include <unordered_map>
#include <vector>
#include "ltl/formula.h"

namespace Ltl
{
    // Negation normal form: negations only in front of propositions, no
    // implications (Fofunctions.nnf and negate).
    class Normaliser
    {
    public:
        explicit Normaliser(Store& store) : myStore(store) { }
        const Node* nnf(const Node* f);
        const Node* negate(const Node* f);
        // forget the memoised results (before Store::collect)
        void clear() { myNnf.clear(); myNegation.clear(); }
    private:
        Store& myStore;
        std::unordered_map<const Node*, const Node*> myNnf, myNegation;
    };

    // The simplifier of the OCaml clausifier (Fofunctions.simplify): a set
    // of local rewrite rules applied to the whole formula, pass after pass,
    // until nothing changes. One pass is one call of step on the root; step
    // is a pure function of the node, so its result is memoised in the node
    // and each pass only visits what the previous pass changed.
    //
    // The rules, their order and their guards are exactly those of the
    // OCaml code, so the result is the same formula. Some rules "normalise"
    // conjunctions and disjunctions: they sort a chain by swapping
    // neighbours, using the order of OCaml's polymorphic compare on the
    // formula type (compare and less below).
    //
    // In fast mode (option -sfast) a conjunction or disjunction chain is
    // normalised in one step instead (chainStep): the result is equivalent
    // and a fixed point of the ordinary rules, but may differ from it.
    class Simplifier
    {
    public:
        Simplifier(Store& store, Normaliser& normaliser, bool fast)
        : myStore(store), myNormaliser(normaliser), myFast(fast) { }

        // the fixed point of the rules, starting from f (in NNF)
        const Node* simplify(const Node* f);

        // one pass of the rules (memoised)
        const Node* step(const Node* n)
        {
            if (!n->simp)
                n->simp = rewrite(n);
            return n->simp;
        }

    private:
        Store& myStore;
        Normaliser& myNormaliser;
        bool myFast;
        // the negations in NNF met so far: built (fast mode) or found by
        // isNegationOf
        std::unordered_map<const Node*, const Node*> myNegation;

        const Node* rewrite(const Node* n);
        const Node* chainStep(const Node* n);
        const Node* negation(const Node* n);
        // p is the negation of q (without building the negation of q)
        bool isNegationOf(const Node* p, const Node* q);
        bool isNegationOfArguments(const Node* p, const Node* q);
        // OCaml's polymorphic compare on formulas
        int compare(const Node* a, const Node* b) const;
        // myLess: literals by proposition only, everything else by compare
        bool less(const Node* f, const Node* g) const;
        int chainCompare(const Node* a, const Node* b) const;
    };
} // namespace Ltl

#endif // __LTL_SIMPLIFY_H__
