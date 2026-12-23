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

        // Adds the resolvent of c and d, if there is one (see
        // resolveMaximals)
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
                    c.getId(), d.getId(), false});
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

    // Does resolving d with c on their maximal literals give d without its
    // maximal literal (every other literal of c occurs in d)? See
    // Active::resolve.
    bool
    resolventIsRestOf(const LiteralRange& c, const LiteralRange& d);

} //namespace PropositionalProver
#endif // __INFER_H__
