/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  LTL to SNF translation: hash-consed formulas          * */
/* *                                                        * */
/* *  A C++ port of the propositional part of the OCaml     * */
/* *  clausifier (Clausifier/mine), which derives from GPL  * */
/* *  code: this program is free software; you can          * */
/* *  redistribute it and/or modify it under the terms of   * */
/* *  the GNU General Public License as published by the    * */
/* *  Free Software Foundation; either version 2 of the     * */
/* *  License, or (at your option) any later version.       * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __LTL_FORMULA_H__
#define __LTL_FORMULA_H__

#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace Ltl
{
    // The connectives of the OCaml type Fotypes.formula without the
    // quantifiers, in the same order (the order matters: the simplifier
    // sorts formulas the way OCaml's polymorphic compare does).
    enum class Kind : unsigned char
    {
        True, False,              // constants
        Lit,                      // a literal: a proposition or its negation
        And, Or, Implies, Not,    // Boolean connectives
        Always, AlwaysP,          // temporal operators (the past ones are
        Sometime, SometimeP,      // parsed but cannot be translated)
        Next, Until, Unless
    };

    // A formula node. Nodes are hash-consed by Store: two nodes are
    // structurally equal iff they are the same object, so formulas are
    // compared with ==. Nodes never change, except for the memoised result
    // of one simplification step.
    // (The fields are ordered so that a node takes 48 bytes: translations
    // of large formulas make millions of nodes.)
    struct Node
    {
        Kind kind;
        bool positive;              // Lit: the sign
        bool temporalFree;          // no temporal operator occurs
        bool disjunctive;           // True, False, a literal, or an Or of such
        mutable bool mark;          // Store::collect: reachable
        bool dead;                  // collected; the memory is reused
        unsigned atom;              // Lit: the proposition (Store::name)
        mutable unsigned stamp;     // membership marks (Store::newStamp)
        const Node* a;              // first argument, or nullptr
        const Node* b;              // second argument, or nullptr
        unsigned long id;           // creation number
        mutable const Node* simp;   // Simplifier: result of one step, or nullptr

        bool isLiteral() const { return kind == Kind::Lit; }
        // a literal or next(literal)
        bool
        isTemporalLiteral() const
        {
            return kind == Kind::Lit || (kind == Kind::Next && a->kind == Kind::Lit);
        }
    };

    // Raised for input the translator cannot handle
    class Error : public std::runtime_error
    {
    public:
        explicit Error(const std::string& what) : std::runtime_error(what) { }
    };

    // Creates and owns the nodes of one translation.
    class Store
    {
    public:
        Store();
        Store(const Store&) = delete;
        Store& operator=(const Store&) = delete;

        const Node* top() const { return myTrue; }
        const Node* bottom() const { return myFalse; }

        // the proposition with this name (created if new)
        unsigned atom(const std::string& name);
        // a new proposition with a name no other one has or can be given
        // (the names the translation introduces, which the parser
        // refuses): it is not entered in the table of names
        unsigned newAtom(const std::string& name);
        const std::string& name(unsigned atom) const { return myNames[atom]; }
        // (names made by newAtom are not looked up)
        bool hasAtom(const std::string& name) const { return myAtoms.count(name) != 0; }
        unsigned atoms() const { return static_cast<unsigned>(myNames.size()); }

        const Node* literal(unsigned atom, bool positive) { return make(Kind::Lit, nullptr, nullptr, atom, positive); }
        const Node* make(Kind kind, const Node* a, const Node* b = nullptr) { return make(kind, a, b, 0, true); }

        const Node* mkAnd(const Node* a, const Node* b) { return make(Kind::And, a, b); }
        const Node* mkOr(const Node* a, const Node* b) { return make(Kind::Or, a, b); }
        const Node* mkNot(const Node* a) { return make(Kind::Not, a); }
        const Node* mkImplies(const Node* a, const Node* b) { return make(Kind::Implies, a, b); }
        const Node* mkAlways(const Node* a) { return make(Kind::Always, a); }
        const Node* mkSometime(const Node* a) { return make(Kind::Sometime, a); }
        const Node* mkNext(const Node* a) { return make(Kind::Next, a); }
        const Node* mkUntil(const Node* a, const Node* b) { return make(Kind::Until, a, b); }
        const Node* mkUnless(const Node* a, const Node* b) { return make(Kind::Unless, a, b); }

        // the complement of a literal
        const Node* complement(const Node* l) { return literal(l->atom, !l->positive); }

        // the number of nodes in use
        unsigned long nodes() const { return myUsed; }

        // A value no node's stamp has: marking nodes with it makes a set
        // with constant-time membership and no allocation. A stamp is
        // valid until the next call.
        unsigned
        newStamp()
        {
            if (++myStamp == 0)   // used up: clear all stamps, start again
            {
                forEachNode([](Node& n) { n.stamp = 0; });
                myStamp = 1;
            }
            return myStamp;
        }

        // Keeps only the nodes reachable from the roots (and True, False);
        // the memory of the others is reused. Pointers to collected nodes
        // must not be used afterwards: memoised simplification steps that
        // lead to them are forgotten here, other tables must be cleared by
        // their owners.
        void collect(const std::vector<const Node*>& roots);

    private:
        const Node* make(Kind kind, const Node* a, const Node* b, unsigned atom, bool positive);
        static size_t hash(Kind kind, const Node* a, const Node* b, unsigned atom, bool positive);
        void grow();
        Node* allocate();

        // every node allocated so far, collected ones included
        template <typename F>
        void
        forEachNode(F f)
        {
            for (size_t k = 0; k < myBlocks.size(); ++k)
            {
                const size_t n = k + 1 < myBlocks.size() ? blockSize : myLastBlockUsed;
                for (size_t i = 0; i < n; ++i)
                    f(myBlocks[k][i]);
            }
        }

        // the nodes, in blocks (stable addresses, no per-node overhead)
        static const size_t blockSize = 4096;
        std::vector<std::unique_ptr<Node[]>> myBlocks;
        size_t myLastBlockUsed = blockSize;     // nodes used in the last block
        std::vector<Node*> myFree;              // collected nodes
        std::vector<const Node*> mySlots;       // open addressing, linear probing
        size_t myUsed = 0;
        unsigned long myIds = 0;
        unsigned myStamp = 0;
        std::vector<std::string> myNames;
        std::unordered_map<std::string, unsigned> myAtoms;
        const Node* myTrue;
        const Node* myFalse;
    };
} // namespace Ltl

#endif // __LTL_FORMULA_H__
