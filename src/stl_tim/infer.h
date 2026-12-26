/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Copyright (C) 2001-2011                               * */
/* *  Boris Konev                                           * */
/* *  The University of Liverpool                           * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* *  This program is distributed in the hope that it will  * */
/* *  be useful, but WITHOUT ANY WARRANTY; without even     * */
/* *  the implied warranty of MERCHANTABILITY or FITNESS    * */
/* *  FOR A PARTICULAR PURPOSE.  See the GNU General Public * */
/* *  License for more details.                             * */
/* *                                                        * */
/* *  You should have received a copy of the GNU General    * */
/* *  Public License along with this program; if not, write * */
/* *  to the Free Software Foundation, Inc., 59 Temple      * */
/* *  Place, Suite 330, Boston, MA  02111-1307  USA         * */
/* *                                                        * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __INFER_H__
#define __INFER_H__

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>
#include "literal.h"
#include "literallist.h"
#include "clause.h"
#include "provenance.h"

namespace PropositionalProver
{
    // Subsumption and resolution of single clauses. Clauses are given by
    // their literals, sorted from the greatest to the least.

    // returns true if clause C subsumes clause D
    bool
    subsumes(const LiteralRange& c, const LiteralRange& d);

    // the same if C is the clause D
    inline bool
    clauseSubsumesOrEqual(const Clause& c, const Clause& d)
    {
        // this is faster than checking subsumption
        return (c.getId() == d.getId()) || subsumes(c, d);
    }

    // Is every literal of C, with its attribute, a literal of D?
    bool
    isSubset(const LiteralRange& c, const LiteralRange& d);

    // A set of literals in 64 bits, one bit for each proposition and sign
    // modulo 64. If every literal of A is in B, with whatever attribute,
    // then every bit of A's signature is in B's.
    typedef std::uint64_t Signature;

    inline Signature
    signatureOf(const Literal& literal)
    {
        return Signature(1) << (literal.getKey() % 64);
    }

    inline Signature
    signatureOf(const LiteralRange& literals)
    {
        Signature signature = 0;
        for (const Literal& literal : literals)
        {
            signature |= signatureOf(literal);
        }
        return signature;
    }

    // Writes the literals of the resolvent of c and d on their maximal
    // literals to result, in order, and returns the end of them; or 0 if
    // the two cannot be resolved or the resolvent is a tautology. Neither
    // clause may be empty. There must be room for all literals of both.
    Literal*
    resolveMaximals(const LiteralRange& c, const LiteralRange& d,
            Literal* result);

    // Resolvents that are not clauses yet: all literals are in one array,
    // which is used again and again. Most resolvents are redundant.
    class Resolvents
    {
    private:
        struct Resolvent
        {
            std::size_t begin; // in myLiterals
            std::size_t end;
            clauseid_t first;  // the parents
            clauseid_t second;
            bool merged;       // a literal occurs in both parents
            unsigned char parts;    // of the first parent
            bool deleted;
        };
        std::vector<Literal> myLiterals; // used up to myEnd
        std::size_t myEnd = 0;
        std::vector<Resolvent> myResolvents;
    public:
        void
        clear()
        {
            myEnd = 0;
            myResolvents.clear();
        }

        // Adds the resolvent of c, an active clause, and d, the given one, if
        // there is one (see resolveMaximals)
        bool
        add(const Clause& c, const Clause& d)
        {
            if (myEnd + c.size() + d.size() > myLiterals.size())
            {
                myLiterals.resize(2 * (myEnd + c.size() + d.size()));
            }
            const Literal* const end = resolveMaximals(c, d, myLiterals.data() + myEnd);
            if (!end)
            {
                return false;
            }
            const std::size_t begin = myEnd;
            myEnd = end - myLiterals.data();
            myResolvents.push_back(Resolvent{begin, myEnd,
                    c.getId(), d.getId(), myEnd - begin + 2 < c.size() + d.size(),
                    partsOf(c), false});
            return true;
        }

        // Takes the last one away again
        void
        removeLast()
        {
            myEnd = myResolvents.back().begin;
            myResolvents.pop_back();
        }

        // The number of resolvents, with the deleted ones
        std::size_t
        size() const { return myResolvents.size(); }

        // The literals are valid until the next change of the list
        LiteralRange
        operator[] (std::size_t i) const
        {
            return LiteralRange(myLiterals.data() + myResolvents[i].begin,
                    myLiterals.data() + myResolvents[i].end);
        }

        bool
        isMerged(std::size_t i) const { return myResolvents[i].merged; }

        // 2 for a clause with step_next and step_now literals, 1 for one
        // with step_next literals only, 0 for one with none
        static unsigned char
        partsOf(const Clause& c)
        {
            return c.getLeadingLiteral().getAttribute().getType() != Attribute::step_next ? 0
                : (c.end() - 1)->getAttribute().getType() == Attribute::step_next ? 1 : 2;
        }

        // of the active parent of the resolvent
        unsigned char
        getParts(std::size_t i) const { return myResolvents[i].parts; }

        void
        markDeleted(std::size_t i) { myResolvents[i].deleted = true; }

        bool
        isDeleted(std::size_t i) const { return myResolvents[i].deleted; }

        Clause*
        makeClause(std::size_t i) const
        {
            const LiteralRange literals = (*this)[i];
            return Clause::make(literals.begin(), literals.end(),
                    Provenance(Provenance::resolvent, myResolvents[i].first,
                        myResolvents[i].second));
        }
    };

    // Which of the resolvents of one clause does another of them subsume?
    // There can be thousands, so they are not compared pair by pair.
    //
    // Let c' and c'' be the resolvents of c with d' and d''. If c' subsumes
    // c'', every literal of d' (but the one resolved upon) is in c or in d''.
    // Neither of d' and d'' subsumes the other, since they are active: so d'
    // has a literal that is in c. That is, only a resolvent in which two
    // literals have become one can subsume another one.
    //
    // An exception: backward subsumption leaves alone a step clause if the
    // new clause is universal, and one with step_now literals also if the
    // new clause has step_next literals only. So c' can subsume c'' also if
    // d'' has a greater number of parts (see partsOf) than d'.
    //
    // If there are many of these, they are put in a trie, the rarest literal
    // of each first.
    class InnerSubsumption
    {
    public:
        // The resolvents are now these, none of them deleted or empty
        void
        start(const Resolvents& resolvents);

        // Does another one that has not been removed subsume the i-th?
        bool
        isSubsumed(std::size_t i);

        void
        remove(std::size_t i) { myRemoved[i] = true; }
    private:
        // one that can subsume others
        struct Candidate
        {
            Signature signature;
            std::uint32_t size;
            std::uint32_t resolvent;
        };
        // The nodes are in the order of a depth-first walk. If a clause does
        // not have the literal, the walk goes on at skip
        struct Node
        {
            std::uint32_t literal;      // its rank
            std::uint32_t skip;
            std::uint32_t begin, end;   // of the candidates that end here
        };
        // up to so many are compared one by one
        static const std::size_t few = 256;

        void
        makeTrie();

        bool
        subsumes(const Candidate& c, std::size_t i, const LiteralRange& clause,
                Signature signature) const;

        const Resolvents* myResolvents = nullptr;
        std::vector<bool> myRemoved;
        std::vector<Candidate> myCandidates;
        std::vector<Node> myTrie;       // empty: no trie
        // for each key of a literal: the number of candidates with it, and
        // then its rank, from the rarest; 0 for keys not in use
        std::vector<std::uint32_t> myRanks;
        std::vector<std::uint32_t> myKeys;      // in use, by rank from 1
        std::vector<char> myMarks;              // by rank: in the clause?
        // for makeTrie
        std::vector<std::uint32_t> myPaths;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> myPathOf;
        std::vector<std::uint32_t> myOrder;
        std::vector<Candidate> mySorted;
        std::vector<std::uint32_t> myOpen;
    };

    // Does resolving d with c on their maximal literals give d without its
    // maximal literal (every other literal of c occurs in d)? See
    // Active::resolve.
    bool
    resolventIsRestOf(const LiteralRange& c, const LiteralRange& d);

} //namespace PropositionalProver
#endif // __INFER_H__
