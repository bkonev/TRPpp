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
#include <algorithm>
#include <set>
#include <unordered_set>
#include "ltl/snf.h"

namespace Ltl
{
    namespace
    {
        // ---------------------------------------------------------------
        // Lists (reverse order; see RList)
        // ---------------------------------------------------------------

        // x :: l
        RList
        cons(const Node* x, RList l)
        {
            l.push_back(x);
            return l;
        }

        // l1 @ l2
        RList
        append(RList l1, RList l2)
        {
            l2.insert(l2.end(), l1.begin(), l1.end());
            return l2;
        }

        // Fofunctions.union l1 l2: the elements of l1 that are not in l2
        // (in order), then l2
        RList
        unite(Store& store, const RList& l1, RList l2)
        {
            if (l1.empty())
                return l2;
            const unsigned inL2 = store.newStamp();
            for (const Node* x : l2) x->stamp = inL2;
            for (const Node* x : l1)
                if (x->stamp != inL2) l2.push_back(x);
            return l2;
        }

        // Fofunctions.unionAll [l1; ...; ln] = union l1 (union l2 (... ln)):
        // an element of li is kept iff it does not occur in a later list
        RList
        uniteAll(Store& store, const std::vector<const RList*>& parts)
        {
            const RList* only = nullptr;
            size_t nonEmpty = 0;
            for (const RList* p : parts)
                if (!p->empty()) { only = p; ++nonEmpty; }
            if (nonEmpty == 0) return RList();
            if (nonEmpty == 1) return *only;
            RList result;
            const unsigned later = store.newStamp();
            for (size_t i = parts.size(); i-- > 0; )
            {
                for (const Node* x : *parts[i])
                    if (x->stamp != later) result.push_back(x);
                for (const Node* x : *parts[i]) x->stamp = later;
            }
            return result;
        }

        std::vector<const Node*>
        forward(const RList& l)
        {
            return std::vector<const Node*>(l.rbegin(), l.rend());
        }


    } // namespace

    // ------------------------------------------------------------------
    // New propositions and renaming
    // ------------------------------------------------------------------

    const Node*
    SnfTranslator::newLiteral()
    {
        return myStore.literal(myStore.newAtom("NVV" + std::to_string(++myCount)), true);
    }

    // always (not p or f)
    const Node*
    SnfTranslator::rename(const Node* p, const Node* f)
    {
        return myStore.mkAlways(myStore.mkOr(myStore.complement(p), f));
    }

    // ------------------------------------------------------------------
    // DSNF (Fofunctions.dsnfWrap and dsnf). The order in which new
    // propositions are made and subformulas are translated is that of the
    // OCaml code (whose let ... and ... bindings are evaluated left to right).
    // ------------------------------------------------------------------

    SnfTranslator::Result
    SnfTranslator::wrap(const Node* f)
    {
        if (f->temporalFree)
        {
            RList definitions;
            const Node* i = renamesLarge() ? renameLarge(f, definitions) : f;
            return {i, std::move(definitions), {}, {}};
        }
        if (f->kind == Kind::And)
            return wrapAnd(f->a, f->b);
        if (f->kind == Kind::Always && f->a->temporalFree)
        {
            RList definitions;
            const Node* u = renamesLarge() ? renameLarge(f->a, definitions) : f->a;
            return {myStore.top(), cons(u, std::move(definitions)), {}, {}};
        }
        // a step clause in the input
        if (f->kind == Kind::Always && f->a->kind == Kind::Or
                && f->a->a->isTemporalLiteral() && f->a->b->isTemporalLiteral())
            return {myStore.top(), {}, {f}, {}};
        return dsnf(f);
    }

    // wrap (x and y), processing the right spine of the conjunction at once:
    // the conjuncts are wrapped one by one up to the first suffix of the
    // spine that is temporal-free, which is wrapped as a whole
    SnfTranslator::Result
    SnfTranslator::wrapAnd(const Node* x, const Node* y)
    {
        std::vector<const Node*> elems(1, x);
        const Node* last = y;
        while (last->kind == Kind::And)
        {
            elems.push_back(last->a);
            last = last->b;
        }
        const size_t n = elems.size();
        std::vector<bool> suffixFree(n + 1);
        suffixFree[n] = last->temporalFree;
        for (size_t i = n; i-- > 0; )
            suffixFree[i] = elems[i]->temporalFree && suffixFree[i + 1];
        size_t k = 1;
        while (k < n && !suffixFree[k]) ++k;
        std::vector<Result> parts;
        for (size_t i = 0; i < k; ++i)
            parts.push_back(wrap(elems[i]));
        const Node* rest = last;
        if (k < n)
            for (size_t j = n; j-- > k; )
                rest = myStore.mkAnd(elems[j], rest);
        parts.push_back(wrap(rest));
        return combine(parts, Kind::And);
    }

    // (i1 conn (i2 conn ... in), union of the u, s and e lists)
    SnfTranslator::Result
    SnfTranslator::combine(std::vector<Result>& parts, Kind conn)
    {
        Result r;
        r.i = parts.back().i;
        for (size_t j = parts.size() - 1; j-- > 0; )
            r.i = myStore.make(conn, parts[j].i, r.i);
        std::vector<const RList*> u, s, e;
        for (const Result& p : parts)
        {
            u.push_back(&p.u);
            s.push_back(&p.s);
            e.push_back(&p.e);
        }
        r.u = uniteAll(myStore, u);
        r.s = uniteAll(myStore, s);
        r.e = uniteAll(myStore, e);
        return r;
    }

    SnfTranslator::Result
    SnfTranslator::dsnfAnd(const Node* x, const Node* y)
    {
        std::vector<Result> parts;
        while (true)
        {
            parts.push_back(dsnf(x));
            if (y->kind == Kind::And && !isSeen(y))
            {
                x = y->a;
                y = y->b;
                continue;
            }
            parts.push_back(dsnf(y));
            return combine(parts, Kind::And);
        }
    }

    SnfTranslator::Result
    SnfTranslator::dsnfOr(const Node* f, const Node* g)
    {
        std::vector<Result> parts;
        while (true)
        {
            parts.push_back(dsnf(f));
            if (g->kind == Kind::Or && !isSeen(g) && !g->disjunctive
                    && (!myRenaming || g->a->isLiteral() || g->b->isLiteral()))
            {
                f = g->a;
                g = g->b;
                continue;
            }
            parts.push_back(dsnf(g));
            return combine(parts, Kind::Or);
        }
    }

    // Sharing (option share): where a subformula is renamed, the OCaml code
    // gives it a new name each time and translates it again, so that a
    // subformula occurring twice in each of n nested ones is translated
    // 2^n times. With sharing, the name is recorded for the subformula
    // before its translation, and an occurrence found later (also inside
    // the rest of the formula being translated) takes the name instead.
    // This is sound because in NNF every subformula occurs positively and
    // a definition, always (not p or f), holds at all times. Where no
    // subformula is translated twice, the SNF is that of the OCaml code.

    const Node*
    SnfTranslator::sharedName(const Node* f) const
    {
        if (!myShare)
            return nullptr;
        std::unordered_map<const Node*, const Node*>::const_iterator seen = mySeen.find(f);
        return seen == mySeen.end() ? nullptr : seen->second;
    }

    SnfTranslator::Result
    SnfTranslator::dsnf(const Node* form)
    {
        std::unordered_map<const Node*, const Node*>::const_iterator seen = mySeen.find(form);
        if (seen != mySeen.end())
            return {seen->second, {}, {}, {}};
        return dsnfUnseen(form);
    }

    // dsnf without looking the formula itself up
    SnfTranslator::Result
    SnfTranslator::dsnfUnseen(const Node* form)
    {
        if (form->disjunctive)
            return {form, {}, {}, {}};
        Store& st = myStore;
        const Node* f = form->a;
        const Node* g = form->b;
        switch (form->kind)
        {
        case Kind::Not:
        {
            Result r = dsnf(f);
            r.i = st.mkNot(r.i);
            return r;
        }
        case Kind::And:
            return dsnfAnd(f, g);
        case Kind::Or:
        {
            if (!myRenaming || f->isLiteral() || g->isLiteral()
                    || (myImprovements.cnf && (translatesToOneClause(f) || translatesToOneClause(g))))
                return dsnfOr(f, g);
            // both are non-literals: rename the first one
            if (const Node* name = sharedName(f))
            {
                Result r2 = dsnf(g);
                r2.i = st.mkOr(name, r2.i);
                return r2;
            }
            const Node* p = newLiteral();
            share(f, p);
            Result r1 = myShare ? dsnfUnseen(f) : dsnf(f);
            mySeen[r1.i] = p;
            Result r2 = dsnf(g);
            return {st.mkOr(p, r2.i), cons(rename(p, r1.i), unite(myStore, r1.u, r2.u)),
                    unite(myStore, r1.s, r2.s), unite(myStore, r1.e, r2.e)};
        }
        case Kind::Always:
        {
            const Node* p = newLiteral();
            Result r = dsnf(f);
            mySeen[form] = p;
            return {p, cons(rename(p, r.i), std::move(r.u)),
                    cons(rename(p, st.mkNext(p)), std::move(r.s)), std::move(r.e)};
        }
        case Kind::Next:
        {
            const Node* p = newLiteral();
            const Node* name = f->isLiteral() ? nullptr : sharedName(f);
            const Node* q = f->isLiteral() ? f : name ? name : newLiteral();
            if (!f->isLiteral() && !name)
                share(f, q);
            Result r = name ? Result{name, {}, {}, {}} : myShare ? dsnfUnseen(f) : dsnf(f);
            mySeen[form] = p;
            RList u = f->isLiteral() || name ? std::move(r.u) : cons(rename(q, r.i), std::move(r.u));
            return {p, std::move(u), cons(rename(p, st.mkNext(q)), std::move(r.s)), std::move(r.e)};
        }
        case Kind::Sometime:
        {
            const Node* p = newLiteral();
            const Node* name = f->isLiteral() ? nullptr : sharedName(f);
            if (name)
            {
                mySeen[form] = p;
                return {p, {}, {}, RList(1, rename(p, st.mkSometime(name)))};
            }
            const Node* q = newLiteral();
            if (!f->isLiteral())
                share(f, q);
            Result r = myShare ? dsnfUnseen(f) : dsnf(f);
            mySeen[form] = p;
            return {p, cons(rename(q, r.i), std::move(r.u)), std::move(r.s),
                    cons(rename(p, st.mkSometime(q)), std::move(r.e))};
        }
        case Kind::Until: case Kind::Unless:
        {
            const bool until = form->kind == Kind::Until;
            if (!f->isLiteral() || !g->isLiteral())
            {
                // rename the first argument that is not a literal
                const bool first = !f->isLiteral();
                const Node* x = first ? f : g;
                if (const Node* name = sharedName(x))
                    return dsnf(first ? st.make(form->kind, name, g) : st.make(form->kind, f, name));
                const Node* p = newLiteral();
                share(x, p);
                Result r = dsnf(first ? st.make(form->kind, p, g) : st.make(form->kind, f, p));
                Result r2 = myShare ? dsnfUnseen(x) : dsnf(x);
                return {r.i, cons(rename(p, r2.i), append(std::move(r.u), std::move(r2.u))),
                        append(std::move(r.s), std::move(r2.s)),
                        append(std::move(r.e), std::move(r2.e))};
            }
            // both are literals
            if (myImprovements.until)
            {
                // p -> f | g, p -> g | next p, p -> sometime g
                const Node* p = newLiteral();
                Result r1 = dsnf(f);
                Result r2 = dsnf(g);
                mySeen[form] = p;
                RList u = unite(myStore, r1.u, std::move(r2.u));
                u.push_back(rename(p, st.mkOr(f, g)));
                RList s = unite(myStore, r1.s, std::move(r2.s));
                s.push_back(rename(p, st.mkOr(g, st.mkNext(p))));
                RList e = unite(myStore, r1.e, std::move(r2.e));
                if (until)
                    e.push_back(rename(p, st.mkSometime(g)));
                return {p, std::move(u), std::move(s), std::move(e)};
            }
            const Node* p = newLiteral();
            const Node* q = newLiteral();
            Result r1 = dsnf(f);
            Result r2 = dsnf(g);
            mySeen[form] = p;
            RList u = unite(myStore, r1.u, std::move(r2.u));
            u.push_back(rename(p, st.mkOr(g, q)));
            u.push_back(rename(p, st.mkOr(f, g)));
            RList s = unite(myStore, r1.s, std::move(r2.s));
            s.push_back(rename(q, st.mkNext(st.mkOr(q, g))));
            s.push_back(rename(q, st.mkNext(st.mkOr(f, g))));
            RList e = unite(myStore, r1.e, std::move(r2.e));
            if (until)
                e.push_back(rename(p, st.mkSometime(g)));
            return {p, std::move(u), std::move(s), std::move(e)};
        }
        case Kind::Implies:
            throw Error("internal error: implication after the negation normal form");
        case Kind::AlwaysP: case Kind::SometimeP:
            throw Error("past-time operators (alwaysp, sometimep) are not supported");
        default:
            throw Error("internal error: cannot translate " + toString(form, myStore));
        }
    }

    // Is the translation of f (a formula in NNF) one clause? Then a
    // disjunction with f in it is not renamed (improvement cnf): its
    // other disjunct, multiplied out, gives no more clauses than renamed.
    bool
    SnfTranslator::translatesToOneClause(const Node* f)
    {
        switch (f->kind)
        {
        case Kind::Always: case Kind::Sometime: case Kind::Next:
        case Kind::Until: case Kind::Unless:
            return true;   // the translation is a name
        case Kind::Or:
        {
            if (f->disjunctive)
                return true;
            std::unordered_map<const Node*, bool>::const_iterator i = myOneClause.find(f);
            if (i != myOneClause.end())
                return i->second;
            const bool one = translatesToOneClause(f->a) && translatesToOneClause(f->b);
            myOneClause.emplace(f, one);
            return one;
        }
        default:
            return f->disjunctive;
        }
    }

    // The number of clauses of cnf(f), for f in NNF and without temporal
    // operators, repetitions included (a double, as it can be huge)
    double
    SnfTranslator::clauseCount(const Node* f)
    {
        if (f->kind != Kind::And && f->kind != Kind::Or)
            return 1;
        if (f->disjunctive)
            return 1;
        const std::unordered_map<const Node*, double>::const_iterator i = myClauseCount.find(f);
        if (i != myClauseCount.end())
            return i->second;
        const double a = clauseCount(f->a), b = clauseCount(f->b);
        // (capped: the build uses -ffast-math, so no infinity)
        const double count = std::min(1e100, f->kind == Kind::And ? a + b : a * b);
        myClauseCount.emplace(f, count);
        return count;
    }

    // A formula without temporal operators is not renamed by the OCaml
    // code: it is multiplied out, and a disjunction of n conjunctions of two
    // literals gives 2^n clauses. Here the conjunctions in a disjunction
    // that would give more than maxClauses clauses get names, whose
    // definitions, always (not p or c), are added to definitions. As for
    // sharing (above), f is in NNF, so this is sound. A single conjunction
    // of clauses stays: with literals only besides, multiplying it out gives
    // no more clauses than renaming it. Everything else is left as it is.
    const Node*
    SnfTranslator::renameLarge(const Node* f, RList& definitions)
    {
        if (clauseCount(f) <= maxClauses)
            return f;
        const std::unordered_map<const Node*, const Node*>::const_iterator known = myRenamedLarge.find(f);
        if (known != myRenamedLarge.end())
            return known->second;
        Store& st = myStore;
        const Node* result = nullptr;
        if (f->kind == Kind::And)
        {
            const Node* a = renameLarge(f->a, definitions);
            const Node* b = renameLarge(f->b, definitions);
            result = st.mkAnd(a, b);
        }
        else
        {
            // the disjuncts, left to right
            std::vector<const Node*> disjuncts, stack(1, f);
            size_t conjunctions = 0;
            while (!stack.empty())
            {
                const Node* x = stack.back();
                stack.pop_back();
                if (x->kind == Kind::Or) { stack.push_back(x->b); stack.push_back(x->a); continue; }
                disjuncts.push_back(x);
                conjunctions += x->kind == Kind::And;
            }
            for (const Node*& x : disjuncts)
            {
                if (x->kind != Kind::And) continue;
                if (conjunctions == 1)
                {
                    std::vector<const Node*> parts(1, x);
                    bool clauses = true;
                    while (clauses && !parts.empty())
                    {
                        const Node* y = parts.back();
                        parts.pop_back();
                        if (y->kind == Kind::And) { parts.push_back(y->b); parts.push_back(y->a); }
                        else clauses = y->disjunctive;
                    }
                    if (clauses) continue;
                }
                const Node* p = sharedName(x);
                if (!p)
                {
                    p = newLiteral();
                    share(x, p);
                    definitions.push_back(rename(p, renameLarge(x, definitions)));
                }
                x = p;
            }
            result = disjuncts.back();
            for (size_t i = disjuncts.size() - 1; i-- > 0; )
                result = st.mkOr(disjuncts[i], result);
        }
        myRenamedLarge.emplace(f, result);
        return result;
    }

    // ------------------------------------------------------------------
    // Lists of clauses
    // ------------------------------------------------------------------

    class SnfTranslator::ClauseList
    {
    public:
        ClauseList() : myIndex(16, Hash{&myClauses}, Equal{&myClauses}) { }
        ClauseList(const ClauseList&) = delete;
        ClauseList& operator=(const ClauseList&) = delete;

        void
        add(const Clause& c)
        {
            // store the clause, then look for an earlier copy of it
            const size_t k = myClauses.size();
            myClauses.literals.insert(myClauses.literals.end(), c.begin(), c.end());
            myClauses.start.push_back(myClauses.literals.size());
            const std::pair<Index::iterator, bool> e = myIndex.insert(k);
            if (e.second)
            {
                myPlace.push_back(myOrder.size());
                myOrder.push_back(k);
                return;
            }
            // a repetition: the copy is dropped, the clause moves to its
            // new place
            myClauses.literals.resize(myClauses.start[k]);
            myClauses.start.pop_back();
            const size_t old = *e.first;
            myOrder[myPlace[old]] = none;
            myPlace[old] = myOrder.size();
            myOrder.push_back(old);
            ++myRepetitions;
        }

        // the clauses in order; the list is left empty
        ClauseSet
        take()
        {
            Index(0, Hash{&myClauses}, Equal{&myClauses}).swap(myIndex);
            std::vector<size_t>().swap(myPlace);
            if (myRepetitions == 0)   // in the order they were added
                return std::move(myClauses);
            ClauseSet result;
            result.literals.reserve(myClauses.literals.size());
            result.start.reserve(myClauses.start.size());
            for (size_t k : myOrder)
            {
                if (k == none) continue;
                result.literals.insert(result.literals.end(), myClauses.begin(k), myClauses.end(k));
                result.start.push_back(result.literals.size());
            }
            return result;
        }

    private:
        // clauses are known by their numbers in myClauses
        struct Hash
        {
            const ClauseSet* clauses;
            size_t
            operator()(size_t k) const
            {
                size_t h = clauses->start[k + 1] - clauses->start[k];
                for (const Node* const* x = clauses->begin(k); x != clauses->end(k); ++x)
                    h = h * 1000003u ^ std::hash<const Node*>()(*x);
                return h;
            }
        };
        struct Equal
        {
            const ClauseSet* clauses;
            bool
            operator()(size_t x, size_t y) const
            {
                return std::equal(clauses->begin(x), clauses->end(x), clauses->begin(y), clauses->end(y));
            }
        };
        typedef std::unordered_set<size_t, Hash, Equal> Index;
        static const size_t none = static_cast<size_t>(-1);

        ClauseSet myClauses;            // each clause once
        Index myIndex;
        std::vector<size_t> myOrder;    // clause numbers; none: moved further on
        std::vector<size_t> myPlace;    // the place of each clause in myOrder
        size_t myRepetitions = 0;
    };

    // ------------------------------------------------------------------
    // CNF and clauses (Fofunctions.cnf and clausify)
    // ------------------------------------------------------------------

    const Node*
    SnfTranslator::cnf(const Node* f)
    {
        std::unordered_map<const Node*, const Node*>::const_iterator i = myCnf.find(f);
        if (i != myCnf.end())
            return i->second;
        const Node* r = f;
        switch (f->kind)
        {
        case Kind::Or:     r = cnfAux(myStore.mkOr(cnf(f->a), cnf(f->b))); break;
        case Kind::And:    r = myStore.mkAnd(cnf(f->a), cnf(f->b)); break;
        case Kind::Always: r = myStore.mkAlways(cnf(f->a)); break;
        default: break;
        }
        myCnf.emplace(f, r);
        return r;
    }

    // distributes a disjunction over the conjunctions directly below it
    const Node*
    SnfTranslator::cnfAux(const Node* f)
    {
        std::unordered_map<const Node*, const Node*>::const_iterator i = myCnfAux.find(f);
        if (i != myCnfAux.end())
            return i->second;
        const Node* r = f;
        Store& st = myStore;
        if (f->kind == Kind::Or && f->b->kind == Kind::And)
            r = st.mkAnd(cnfAux(st.mkOr(f->a, f->b->a)), cnfAux(st.mkOr(f->a, f->b->b)));
        else if (f->kind == Kind::Or && f->a->kind == Kind::And)
            r = st.mkAnd(cnfAux(st.mkOr(f->a->a, f->b)), cnfAux(st.mkOr(f->a->b, f->b)));
        myCnfAux.emplace(f, r);
        return r;
    }

    // Adds the clauses of cnf(f), in the order of the OCaml clausifier,
    // without building cnf(f): a disjunction is multiplied out clause by
    // clause (the OCaml code builds the whole conjunction of disjunctions,
    // which takes a node for every step of the distribution).
    void
    SnfTranslator::clausifyCnf(const Node* f, ClauseList& clauses)
    {
        switch (f->kind)
        {
        case Kind::Always: clausifyCnf(f->a, clauses); return;
        case Kind::And:    clausifyCnf(f->a, clauses); clausifyCnf(f->b, clauses); return;
        case Kind::Or:
        {
            std::vector<const Node*> leaves;
            multiply(f, nullptr, leaves, clauses);
            return;
        }
        default:           clausifyParts(f, clauses); return;
        }
    }

    // The clauses of cnf(f) are those of cnf(g) ∨ cnf(h) for f = g ∨ h:
    // for each clause y of h, for each clause x of g, the clause x ∨ y
    // (the order of cnfAux). leaves holds the disjuncts chosen so far, the
    // rightmost first; pending, the left operands still to choose from.
    void
    SnfTranslator::multiply(const Node* f, const Pending* pending, std::vector<const Node*>& leaves,
                            ClauseList& clauses)
    {
        switch (f->kind)
        {
        case Kind::And:
            multiply(f->a, pending, leaves, clauses);
            multiply(f->b, pending, leaves, clauses);
            return;
        case Kind::Or:
        {
            const Pending left{f->a, pending};
            multiply(f->b, &left, leaves, clauses);
            return;
        }
        default:
            // anything else is a disjunct of its own; cnf only looks inside always
            leaves.push_back(f->kind == Kind::Always ? cnf(f) : f);
            if (pending)
                multiply(pending->f, pending->next, leaves, clauses);
            else
            {
                Clause literals;
                for (size_t i = leaves.size(); i-- > 0; )
                    addLiterals(leaves[i], literals);
                finish(literals);
                clauses.add(literals);
            }
            leaves.pop_back();
            return;
        }
    }

    void
    SnfTranslator::clausifyParts(const Node* f, ClauseList& clauses)
    {
        switch (f->kind)
        {
        case Kind::Always: clausifyParts(f->a, clauses); return;
        case Kind::And:    clausifyParts(f->a, clauses); clausifyParts(f->b, clauses); return;
        case Kind::Or:
        {
            Clause literals;
            addLiterals(f, literals);
            finish(literals);
            clauses.add(literals);
            return;
        }
        case Kind::True:   return;
        case Kind::False:  clauses.add(Clause()); return;
        case Kind::Lit:    clauses.add(Clause(1, f)); return;
        default:
            throw Error("internal error: not a clause: " + toString(f, myStore));
        }
    }

    // the literals of a disjunction; next distributes over a disjunction
    void
    SnfTranslator::addLiterals(const Node* f, Clause& literals)
    {
        std::vector<std::pair<const Node*, bool>> stack(1, std::make_pair(f, false));
        while (!stack.empty())
        {
            const Node* x = stack.back().first;
            const bool inNext = stack.back().second;
            stack.pop_back();
            if (x->kind == Kind::Or)
            {
                stack.push_back(std::make_pair(x->b, inNext));
                stack.push_back(std::make_pair(x->a, inNext));
            }
            else if (x->kind == Kind::Next && !inNext)
                stack.push_back(std::make_pair(x->a, true));
            else
                literals.push_back(inNext ? myStore.mkNext(x) : x);
        }
    }

    // of repeated literals the last occurrence is kept
    void
    SnfTranslator::keepLast(Clause& literals)
    {
        const unsigned later = myStore.newStamp();
        size_t kept = literals.size();   // literals[kept ...]: those kept
        for (size_t i = literals.size(); i-- > 0; )
        {
            if (literals[i]->stamp == later) continue;
            literals[i]->stamp = later;
            literals[--kept] = literals[i];
        }
        literals.erase(literals.begin(), literals.begin() + kept);
    }

    // the literals of a clause as printed: of repeated literals the last
    // one; with improvement order, the present ones first, then the next
    // ones, then the sometime one
    void
    SnfTranslator::finish(Clause& literals)
    {
        keepLast(literals);
        if (myImprovements.order)
            std::stable_sort(literals.begin(), literals.end(), [](const Node* x, const Node* y) {
                auto rank = [](const Node* l) { return l->kind == Kind::Lit ? 0 : l->kind == Kind::Next ? 1 : 2; };
                return rank(x) < rank(y);
            });
    }

    Clauses
    SnfTranslator::translate(const Node* f)
    {
        Result r = wrap(f);
        Clauses c;
        {
            ClauseList initial;
            clausifyCnf(r.i, initial);
            c.initial = initial.take();
        }
        {
            ClauseList universal;
            for (const Node* x : forward(r.u))
                clausifyCnf(x, universal);
            c.universal = universal.take();
        }
        {
            ClauseList step;
            for (const Node* x : forward(r.s))
                clausifyParts(x, step);
            c.step = step.take();
        }
        {
            ClauseList eventuality;
            for (const Node* x : forward(r.e))
                clausifyParts(x, eventuality);
            c.eventuality = eventuality.take();
        }
        if (myImprovements.top || myImprovements.alias || myImprovements.inline_)
            reduce(c, myStore, myFirstName, myImprovements);
        return c;
    }

    // ------------------------------------------------------------------
    // Printing (Fofunctions.string_of_formula and main.ml)
    // ------------------------------------------------------------------

    namespace
    {
        typedef std::vector<const std::string*> Names;   // by proposition

        void
        print(const Node* f, const Names& names, std::string& out)
        {
            switch (f->kind)
            {
            case Kind::True:  out += "True"; return;
            case Kind::False: out += "False"; return;
            case Kind::Lit:
                if (!f->positive) out += "not ";
                out += *names[f->atom];
                return;
            case Kind::And: case Kind::Or: case Kind::Implies:
            case Kind::Until: case Kind::Unless:
            {
                const char* op = f->kind == Kind::And ? " & " : f->kind == Kind::Or ? " | "
                    : f->kind == Kind::Implies ? " => " : f->kind == Kind::Until ? " until " : " unless ";
                out += "(";
                print(f->a, names, out);
                out += op;
                print(f->b, names, out);
                out += ")";
                return;
            }
            case Kind::Not:       out += "not ("; break;
            case Kind::Always:    out += "always("; break;
            case Kind::AlwaysP:   out += "alwaysp("; break;
            case Kind::Sometime:  out += "sometime("; break;
            case Kind::SometimeP: out += "sometimep("; break;
            case Kind::Next:      out += "next("; break;
            }
            print(f->a, names, out);
            out += ")";
        }

        // the clauses, separated by commas; the text is written to out in
        // pieces of about bufferSize
        const size_t bufferSize = 1 << 16;

        void
        printClauses(const ClauseSet& clauses, const char* prefix, const char* suffix,
                const Names& names, std::string& buffer, std::ostream& out)
        {
            for (size_t k = 0; k < clauses.size(); ++k)
            {
                if (k > 0) buffer += ", \n";
                buffer += prefix;
                for (const Node* const* x = clauses.begin(k); x != clauses.end(k); ++x)
                {
                    if (x != clauses.begin(k)) buffer += ", ";
                    print(*x, names, buffer);
                }
                buffer += suffix;
                if (buffer.size() >= bufferSize)
                {
                    out.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
                    buffer.clear();
                }
            }
        }
    } // namespace

    std::string
    toString(const Node* f, const Store& store)
    {
        Names names;
        for (unsigned k = 0; k < store.atoms(); ++k)
            names.push_back(&store.name(k));
        std::string out;
        print(f, names, out);
        return out;
    }

    void
    printSnf(const Clauses& clauses, const Store& store, bool safeNames, std::ostream& out)
    {
        // the names to print
        Names names;
        for (unsigned k = 0; k < store.atoms(); ++k)
            names.push_back(&store.name(k));
        std::set<std::string> renamed;   // the new names
        if (safeNames)
        {
            static const std::set<std::string> keywords = {
                "and", "or", "not", "always", "sometime", "next", "order" };
            for (const std::string*& n : names)
            {
                if (!keywords.count(*n)) continue;
                std::string fresh = *n + "_";
                while (renamed.count(fresh) || store.hasAtom(fresh)) fresh += "_";
                n = &*renamed.insert(fresh).first;
            }
        }
        const bool i = clauses.initial.size() > 0, u = clauses.universal.size() > 0;
        const bool s = clauses.step.size() > 0, e = clauses.eventuality.size() > 0;
        std::string buffer = "and([\n";
        printClauses(clauses.initial, "or([", "])", names, buffer, out);
        // commas between the sets exactly as main.ml puts them
        if (u && i) buffer += ",\n";
        printClauses(clauses.universal, "always(or([", "]))", names, buffer, out);
        if (s && (u || i)) buffer += ",\n";
        printClauses(clauses.step, "always(or([", "]))", names, buffer, out);
        if (e) buffer += ",\n";
        printClauses(clauses.eventuality, "always(or([", "]))", names, buffer, out);
        buffer += "]).\n\n";
        out.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    }
} // namespace Ltl
