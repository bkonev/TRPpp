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
#include <algorithm>
#include "ltl/simplify.h"

namespace Ltl
{
    // ------------------------------------------------------------------
    // Negation normal form
    // ------------------------------------------------------------------

    const Node*
    Normaliser::nnf(const Node* f)
    {
        std::unordered_map<const Node*, const Node*>::const_iterator i = myNnf.find(f);
        if (i != myNnf.end())
            return i->second;
        Store& s = myStore;
        const Node* r = f;
        switch (f->kind)
        {
        case Kind::True: case Kind::False: case Kind::Lit:
            break;
        case Kind::And:       r = s.mkAnd(nnf(f->a), nnf(f->b)); break;
        case Kind::Or:        r = s.mkOr(nnf(f->a), nnf(f->b)); break;
        case Kind::Implies:   r = s.mkOr(negate(f->a), nnf(f->b)); break;
        case Kind::Not:       r = negate(f->a); break;
        case Kind::Always:    r = s.mkAlways(nnf(f->a)); break;
        case Kind::Sometime:  r = s.mkSometime(nnf(f->a)); break;
        case Kind::AlwaysP:   r = s.make(Kind::AlwaysP, nnf(f->a)); break;
        case Kind::SometimeP: r = s.make(Kind::SometimeP, nnf(f->a)); break;
        case Kind::Next:      r = s.mkNext(nnf(f->a)); break;
        case Kind::Until:     r = s.mkUntil(nnf(f->a), nnf(f->b)); break;
        case Kind::Unless:    r = s.mkUnless(nnf(f->a), nnf(f->b)); break;
        }
        myNnf.emplace(f, r);
        return r;
    }

    const Node*
    Normaliser::negate(const Node* f)
    {
        std::unordered_map<const Node*, const Node*>::const_iterator i = myNegation.find(f);
        if (i != myNegation.end())
            return i->second;
        Store& s = myStore;
        const Node* r = nullptr;
        switch (f->kind)
        {
        case Kind::True:      r = s.bottom(); break;
        case Kind::False:     r = s.top(); break;
        case Kind::Lit:       r = s.complement(f); break;
        case Kind::And:       r = s.mkOr(negate(f->a), negate(f->b)); break;
        case Kind::Or:        r = s.mkAnd(negate(f->a), negate(f->b)); break;
        case Kind::Implies:   r = s.mkAnd(nnf(f->a), negate(f->b)); break;
        case Kind::Not:       r = nnf(f->a); break;
        case Kind::Always:    r = s.mkSometime(negate(f->a)); break;
        case Kind::Sometime:  r = s.mkAlways(negate(f->a)); break;
        case Kind::AlwaysP:   r = s.make(Kind::SometimeP, negate(f->a)); break;
        case Kind::SometimeP: r = s.make(Kind::AlwaysP, negate(f->a)); break;
        case Kind::Next:      r = s.mkNext(negate(f->a)); break;
        case Kind::Until:     // not (f until g) = (not g) unless (not f and not g)
            r = s.mkUnless(negate(f->b), s.mkAnd(negate(f->a), negate(f->b)));
            break;
        case Kind::Unless:    // not (f unless g) = (not g) until (not f and not g)
            r = s.mkUntil(negate(f->b), s.mkAnd(negate(f->a), negate(f->b)));
            break;
        }
        myNegation.emplace(f, r);
        return r;
    }

    // ------------------------------------------------------------------
    // Orders
    // ------------------------------------------------------------------

    // OCaml compares values of a variant type by constructor first: the
    // constant constructors (True < False) before all others, which come in
    // declaration order (as Kind does); then argument by argument. Two
    // literals of different signs: Atom < NotAtom; of the same sign: by name.
    int
    Simplifier::compare(const Node* a, const Node* b) const
    {
        if (a == b) return 0;
        if (a->kind == Kind::True) return -1;     // b is not True
        if (b->kind == Kind::True) return 1;
        if (a->kind == Kind::False) return -1;
        if (b->kind == Kind::False) return 1;
        if (a->kind != b->kind)
            return a->kind < b->kind ? -1 : 1;
        switch (a->kind)
        {
        case Kind::Lit:
            if (a->positive != b->positive)
                return a->positive ? -1 : 1;
            return myStore.name(a->atom).compare(myStore.name(b->atom)) < 0 ? -1
                : (myStore.name(a->atom) == myStore.name(b->atom) ? 0 : 1);
        case Kind::And: case Kind::Or: case Kind::Implies:
        case Kind::Until: case Kind::Unless:
        {
            const int c = compare(a->a, b->a);
            return c != 0 ? c : compare(a->b, b->b);
        }
        default:  // the unary connectives
            return compare(a->a, b->a);
        }
    }

    bool
    Simplifier::less(const Node* f, const Node* g) const
    {
        if (f->kind == Kind::Lit && g->kind == Kind::Lit)
            return myStore.name(f->atom) < myStore.name(g->atom);
        return compare(f, g) < 0;
    }

    // a total order compatible with less (literals by name, ignoring the
    // sign; a literal and its complement are never kept in one chain)
    int
    Simplifier::chainCompare(const Node* a, const Node* b) const
    {
        if (a == b) return 0;
        if (less(a, b)) return -1;
        if (less(b, a)) return 1;
        return a->id < b->id ? -1 : 1;
    }

    // ------------------------------------------------------------------
    // Negation tests
    // ------------------------------------------------------------------

    namespace
    {
        // the kind of the negation in NNF of a formula of this kind
        Kind
        dual(Kind k)
        {
            switch (k)
            {
            case Kind::And:       return Kind::Or;
            case Kind::Or:        return Kind::And;
            case Kind::Implies:   return Kind::And;
            case Kind::Always:    return Kind::Sometime;
            case Kind::Sometime:  return Kind::Always;
            case Kind::AlwaysP:   return Kind::SometimeP;
            case Kind::SometimeP: return Kind::AlwaysP;
            case Kind::Until:     return Kind::Unless;
            case Kind::Unless:    return Kind::Until;
            default:              return k;   // Next
            }
        }
    } // namespace

    // p and q share subformulas, so walking down both of them as trees can
    // take exponential time: a pair found to match is remembered. (A pair
    // that does not match ends the whole test at once.)
    bool
    Simplifier::isNegationOf(const Node* p, const Node* q)
    {
        switch (q->kind)
        {
        case Kind::True:  return p == myStore.bottom();
        case Kind::False: return p == myStore.top();
        case Kind::Lit:
            return p->kind == Kind::Lit && p->atom == q->atom && p->positive != q->positive;
        case Kind::Not:
            return p == myNormaliser.nnf(q->a);
        default:
            break;
        }
        if (p->kind != dual(q->kind))
            return false;
        const std::unordered_map<const Node*, const Node*>::const_iterator i = myNegation.find(q);
        if (i != myNegation.end())
            return p == i->second;   // nodes are unique, and so is the negation
        if (!isNegationOfArguments(p, q))
            return false;
        myNegation.emplace(q, p);
        return true;
    }

    // the same for a connective q with p of the dual kind
    bool
    Simplifier::isNegationOfArguments(const Node* p, const Node* q)
    {
        switch (q->kind)
        {
        case Kind::And: case Kind::Or:
            return isNegationOf(p->a, q->a) && isNegationOf(p->b, q->b);
        case Kind::Implies:
            return p->a == myNormaliser.nnf(q->a) && isNegationOf(p->b, q->b);
        case Kind::Until:     // p = (not g) unless (not f and not g)
        case Kind::Unless:    // p = (not g) until (not f and not g)
            return p->b->kind == Kind::And && isNegationOf(p->a, q->b)
                && isNegationOf(p->b->a, q->a) && isNegationOf(p->b->b, q->b);
        default:              // the unary operators
            return isNegationOf(p->a, q->a);
        }
    }

    // the negation in NNF, built (fast mode)
    const Node*
    Simplifier::negation(const Node* n)
    {
        std::unordered_map<const Node*, const Node*>::const_iterator i = myNegation.find(n);
        if (i != myNegation.end())
            return i->second;
        const Node* r = myNormaliser.negate(n);
        myNegation.emplace(n, r);
        return r;
    }

    // ------------------------------------------------------------------
    // The rules
    // ------------------------------------------------------------------

    const Node*
    Simplifier::rewrite(const Node* n)
    {
        Store& s = myStore;
        const Node* T = s.top();
        const Node* F = s.bottom();
        auto es = [this](const Node* x) { return step(x); };
        auto is = [](const Node* x, Kind k) { return x->kind == k; };
        const Node* a = n->a;
        const Node* b = n->b;

        switch (n->kind)
        {
        case Kind::True: case Kind::False: case Kind::Lit:
        case Kind::AlwaysP: case Kind::SometimeP:
            return n;

        case Kind::Not:
            if (is(a, Kind::False)) return T;
            if (is(a, Kind::True)) return F;
            return s.mkNot(es(a));

        case Kind::Implies:
            return s.mkImplies(es(a), es(b));

        case Kind::Next:
            if (is(a, Kind::False)) return F;
            if (is(a, Kind::True)) return T;
            return s.mkNext(es(a));

        case Kind::Sometime:
            if (is(a, Kind::False)) return F;
            if (is(a, Kind::True)) return T;
            // sometime sometime f = sometime f
            if (is(a, Kind::Sometime)) return s.mkSometime(es(a->a));
            // sometime always sometime f = always sometime f
            if (is(a, Kind::Always) && is(a->a, Kind::Sometime))
                return s.mkAlways(s.mkSometime(es(a->a->a)));
            // sometime (f until g) = sometime g
            if (is(a, Kind::Until)) return s.mkSometime(es(a->b));
            return s.mkSometime(es(a));

        case Kind::Always:
            if (is(a, Kind::False)) return F;
            if (is(a, Kind::True)) return T;
            // always always f = always f
            if (is(a, Kind::Always)) return s.mkAlways(es(a->a));
            // always sometime always f = sometime always f
            if (is(a, Kind::Sometime) && is(a->a, Kind::Always))
                return s.mkSometime(s.mkAlways(es(a->a->a)));
            // always (f unless g) = always (f or g)
            if (is(a, Kind::Unless)) return s.mkAlways(s.mkOr(es(a->a), es(a->b)));
            return s.mkAlways(es(a));

        case Kind::Until:
            if (is(a, Kind::False)) return es(b);
            if (is(b, Kind::False)) return F;
            if (is(a, Kind::True)) return s.mkSometime(es(b));
            if (is(b, Kind::True)) return T;
            if (is(a, Kind::Next) && is(b, Kind::Next))
                return s.mkNext(s.mkUntil(es(a->a), es(b->a)));
            if (is(b, Kind::Sometime)) return s.mkSometime(es(b->a));
            if (a->isTemporalLiteral() && b->isTemporalLiteral() && isNegationOf(a, b))
                return s.mkSometime(es(b));
            if (a == b) return es(a);
            return s.mkUntil(es(a), es(b));

        case Kind::Unless:
            if (is(a, Kind::False)) return es(b);
            if (is(b, Kind::False)) return s.mkAlways(es(a));
            if (is(a, Kind::True)) return T;
            if (is(b, Kind::True)) return T;
            if (is(a, Kind::Next) && is(b, Kind::Next))
                return s.mkNext(s.mkUnless(es(a->a), es(b->a)));
            if (is(a, Kind::Always)) return s.mkOr(s.mkAlways(es(a->a)), es(b));
            if (a->isTemporalLiteral() && b->isTemporalLiteral() && isNegationOf(a, b))
                return T;
            if (a == b) return es(a);
            return s.mkUnless(es(a), es(b));

        case Kind::And:
            if (myFast) return chainStep(n);
            if (is(a, Kind::False)) return F;
            if (is(a, Kind::True)) return es(b);
            if (is(b, Kind::False)) return F;
            if (is(b, Kind::True)) return es(a);
            if (is(a, Kind::Next) && is(b, Kind::Next))
                return s.mkNext(s.mkAnd(es(a->a), es(b->a)));
            if (is(a, Kind::Always) && is(b, Kind::Always))
                return s.mkAlways(s.mkAnd(es(a->a), es(b->a)));
            if (a == b) return es(a);
            if (isNegationOf(a, b) || isNegationOf(b, a)) return F;
            // normalisation: sort the chain one swap at a time
            if (!is(b, Kind::And) && less(b, a)) return s.mkAnd(es(b), es(a));
            if (is(a, Kind::And)) return s.mkAnd(es(a->a), s.mkAnd(es(a->b), es(b)));
            if (is(b, Kind::And) && less(b->a, a))
                return s.mkAnd(es(b->a), s.mkAnd(es(a), es(b->b)));
            if (is(b, Kind::And))
            {
                if (a == b->a) return s.mkAnd(es(a), es(b->b));
                if (isNegationOf(a, b->a) || isNegationOf(b->a, a)) return F;
            }
            return s.mkAnd(es(a), es(b));

        case Kind::Or:
            if (myFast) return chainStep(n);
            if (is(a, Kind::False)) return es(b);
            if (is(a, Kind::True)) return T;
            if (is(b, Kind::False)) return es(a);
            if (is(b, Kind::True)) return T;
            if (is(a, Kind::Next) && is(b, Kind::Next))
                return s.mkNext(s.mkOr(es(a->a), es(b->a)));
            if (is(a, Kind::Sometime) && is(b, Kind::Sometime))
                return s.mkSometime(s.mkOr(es(a->a), es(b->a)));
            if (a == b) return es(a);
            if (isNegationOf(a, b) || isNegationOf(b, a)) return T;
            if (!is(b, Kind::Or) && less(b, a)) return s.mkOr(es(b), es(a));
            if (is(a, Kind::Or)) return s.mkOr(es(a->a), s.mkOr(es(a->b), es(b)));
            if (is(b, Kind::Or) && less(b->a, a))
                return s.mkOr(es(b->a), s.mkOr(es(a), es(b->b)));
            if (is(b, Kind::Or))
            {
                if (a == b->a) return s.mkOr(es(a), es(b->b));
                if (isNegationOf(a, b->a) || isNegationOf(b->a, a)) return T;
            }
            return s.mkOr(es(a), es(b));
        }
        return n;
    }

    // One fast-mode step on an And or Or chain (option -sfast):
    //  - flatten the chain, simplifying each element by one step;
    //  - drop units (True in And, False in Or) and duplicates; an absorbing
    //    element or a complementary pair makes the whole chain absorbing;
    //  - merge all Always elements of an And chain (Sometime elements of an
    //    Or chain) into one, and the Next elements at the end of the sorted
    //    chain;
    //  - sort and rebuild as a right-nested chain.
    const Node*
    Simplifier::chainStep(const Node* n)
    {
        Store& s = myStore;
        const bool isAnd = n->kind == Kind::And;
        const Kind conn = n->kind;
        const Node* unit = isAnd ? s.top() : s.bottom();
        const Node* absorbing = isAnd ? s.bottom() : s.top();

        std::vector<const Node*> elems;
        // the leaves of a chain, simplified by one step and flattened again
        // (left to right, as the OCaml flatS and flat)
        std::vector<const Node*> stack(1, n);
        while (!stack.empty())
        {
            const Node* x = stack.back();
            stack.pop_back();
            if (x->kind == conn) { stack.push_back(x->b); stack.push_back(x->a); continue; }
            std::vector<const Node*> inner(1, step(x));
            while (!inner.empty())
            {
                const Node* y = inner.back();
                inner.pop_back();
                if (y->kind == conn) { inner.push_back(y->b); inner.push_back(y->a); }
                else elems.push_back(y);
            }
        }

        const unsigned seen = s.newStamp();
        std::vector<const Node*> kept;
        for (const Node* x : elems)
        {
            if (x == absorbing) return absorbing;
            if (x == unit || x->stamp == seen) continue;
            x->stamp = seen;
            kept.push_back(x);
        }
        for (const Node* x : kept)
            if (negation(x)->stamp == seen) return absorbing;

        auto rebuild = [&](const std::vector<const Node*>& xs) {
            if (xs.empty()) return unit;
            const Node* r = xs.back();
            for (size_t i = xs.size() - 1; i-- > 0; )
                r = s.make(conn, xs[i], r);
            return r;
        };
        auto byOrder = [this](const Node* x, const Node* y) { return chainCompare(x, y) < 0; };

        const Kind merged = isAnd ? Kind::Always : Kind::Sometime;
        std::vector<const Node*> temps, others;
        for (const Node* x : kept)
            (x->kind == merged ? temps : others).push_back(x);
        if (temps.size() >= 2)
        {
            std::stable_sort(temps.begin(), temps.end(), byOrder);
            std::vector<const Node*> bodies;
            for (const Node* x : temps) bodies.push_back(x->a);
            kept.clear();
            kept.push_back(s.make(merged, rebuild(bodies)));
            kept.insert(kept.end(), others.begin(), others.end());
        }

        std::stable_sort(kept.begin(), kept.end(), byOrder);
        const size_t m = kept.size();
        if (m >= 2 && kept[m - 1]->kind == Kind::Next && kept[m - 2]->kind == Kind::Next)
        {
            size_t first = m;
            while (first > 0 && kept[first - 1]->kind == Kind::Next) --first;
            std::vector<const Node*> bodies;
            for (size_t i = first; i < m; ++i) bodies.push_back(kept[i]->a);
            std::vector<const Node*> rest(kept.begin(), kept.begin() + static_cast<long>(first));
            rest.push_back(s.mkNext(rebuild(bodies)));
            std::stable_sort(rest.begin(), rest.end(), byOrder);
            return rebuild(rest);
        }
        return rebuild(kept);
    }

    const Node*
    Simplifier::simplify(const Node* f)
    {
        // Every pass makes new nodes, and most nodes of the previous formula
        // become garbage: keep only those of the current formula when the
        // store has grown well beyond them (as the OCaml hCompact).
        const Node* current = f;
        const Node* next = step(current);
        unsigned long live = myStore.nodes();
        while (current != next)
        {
            current = next;
            if (myStore.nodes() > 4 * live + 100000)
            {
                myNegation.clear();
                myNormaliser.clear();
                myStore.collect(std::vector<const Node*>(1, current));
                live = myStore.nodes();
            }
            next = step(current);
        }
        return current;
    }
} // namespace Ltl
