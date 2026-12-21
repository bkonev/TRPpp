/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  LTL to SNF translation: hash-consed formulas          * */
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
#include "ltl/formula.h"

namespace Ltl
{
    Store::Store()
    : mySlots(1 << 12, nullptr)
    {
        myTrue = make(Kind::True, nullptr, nullptr, 0, true);
        myFalse = make(Kind::False, nullptr, nullptr, 0, true);
    }

    unsigned
    Store::atom(const std::string& name)
    {
        std::unordered_map<std::string, unsigned>::const_iterator i = myAtoms.find(name);
        if (i != myAtoms.end())
            return i->second;
        const unsigned k = static_cast<unsigned>(myNames.size());
        myNames.push_back(name);
        myAtoms.emplace(name, k);
        return k;
    }

    unsigned
    Store::newAtom(const std::string& name)
    {
        myNames.push_back(name);
        return static_cast<unsigned>(myNames.size() - 1);
    }

    Node*
    Store::allocate()
    {
        if (!myFree.empty())
        {
            Node* n = myFree.back();
            myFree.pop_back();
            return n;
        }
        if (myLastBlockUsed == blockSize)
        {
            myBlocks.emplace_back(new Node[blockSize]);
            myLastBlockUsed = 0;
        }
        return &myBlocks.back()[myLastBlockUsed++];
    }

    namespace
    {
        // the finaliser of SplitMix64: every input bit affects every
        // output bit, so consecutive ids do not cluster in the table
        inline unsigned long long
        mix(unsigned long long x)
        {
            x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ull;
            x ^= x >> 27; x *= 0x94D049BB133111EBull;
            x ^= x >> 31;
            return x;
        }
    }

    size_t
    Store::hash(Kind kind, const Node* a, const Node* b, unsigned atom, bool positive)
    {
        unsigned long long h = mix((static_cast<unsigned long long>(atom) << 9)
                | (static_cast<unsigned long long>(positive) << 8) | static_cast<unsigned long long>(kind));
        h = mix(h ^ (a ? a->id : 0));
        h = mix(h ^ ((b ? b->id : 0) * 0x9E3779B97F4A7C15ull));
        return static_cast<size_t>(h);
    }

    void
    Store::grow()
    {
        std::vector<const Node*> old(mySlots.size() * 2, nullptr);
        old.swap(mySlots);
        const size_t mask = mySlots.size() - 1;
        for (const Node* n : old)
        {
            if (!n) continue;
            size_t i = hash(n->kind, n->a, n->b, n->atom, n->positive) & mask;
            while (mySlots[i]) i = (i + 1) & mask;
            mySlots[i] = n;
        }
    }

    const Node*
    Store::make(Kind kind, const Node* a, const Node* b, unsigned atom, bool positive)
    {
        if (kind != Kind::Lit) { atom = 0; positive = true; }
        const size_t mask = mySlots.size() - 1;
        size_t i = hash(kind, a, b, atom, positive) & mask;
        while (const Node* n = mySlots[i])
        {
            if (n->kind == kind && n->a == a && n->b == b && n->atom == atom && n->positive == positive)
                return n;
            i = (i + 1) & mask;
        }
        Node node;
        node.mark = false;
        node.stamp = 0;
        node.dead = false;
        node.kind = kind;
        node.positive = positive;
        node.atom = atom;
        node.a = a;
        node.b = b;
        node.id = ++myIds;
        node.simp = nullptr;
        switch (kind)
        {
        case Kind::True: case Kind::False: case Kind::Lit:
            node.temporalFree = true;
            node.disjunctive = true;
            break;
        case Kind::Or:
            node.temporalFree = a->temporalFree && b->temporalFree;
            node.disjunctive = a->disjunctive && b->disjunctive;
            break;
        case Kind::And: case Kind::Implies:
            node.temporalFree = a->temporalFree && b->temporalFree;
            node.disjunctive = false;
            break;
        case Kind::Not:
            node.temporalFree = a->temporalFree;
            node.disjunctive = false;
            break;
        default:   // the temporal operators
            node.temporalFree = false;
            node.disjunctive = false;
            break;
        }
        Node* n = allocate();
        *n = node;
        mySlots[i] = n;
        if (++myUsed * 2 > mySlots.size())
            grow();
        return n;
    }

    void
    Store::collect(const std::vector<const Node*>& roots)
    {
        // mark what is reachable
        std::vector<const Node*> stack(roots.begin(), roots.end());
        stack.push_back(myTrue);
        stack.push_back(myFalse);
        while (!stack.empty())
        {
            const Node* n = stack.back();
            stack.pop_back();
            if (n->mark) continue;
            n->mark = true;
            if (n->a) stack.push_back(n->a);
            if (n->b) stack.push_back(n->b);
        }
        // sweep, and rebuild the table from the live nodes
        std::fill(mySlots.begin(), mySlots.end(), nullptr);
        myUsed = 0;
        const size_t mask = mySlots.size() - 1;
        forEachNode([&](Node& n) {
            if (n.dead) return;
            if (!n.mark)
            {
                n.dead = true;
                myFree.push_back(&n);
                return;
            }
            size_t i = hash(n.kind, n.a, n.b, n.atom, n.positive) & mask;
            while (mySlots[i]) i = (i + 1) & mask;
            mySlots[i] = &n;
            ++myUsed;
        });
        forEachNode([](Node& n) {
            if (n.dead) return;
            n.mark = false;
            if (n.simp && n.simp->dead)
                n.simp = nullptr;
        });
    }
} // namespace Ltl
