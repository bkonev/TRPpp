/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Copyright (C) 2001-2011                               * */
/* *  Boris Konev                                           * */
/* *  The University of Liverpool                           * */
/* *                                                        * */
/* *  Copyright (C) 2012                                    * */
/* *  Viktor Schuppan                                       * */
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
#ifndef __LITERALLIST_H__
#define __LITERALLIST_H__

#include <vector>
#include <iostream>
#include <algorithm>
#include "literal.h"
#include "config.h"
#include "misc/assert.h"
namespace PropositionalProver
{
    // The literals of a clause, or of one that has not been made (yet), in
    // order. Most resolvents are redundant, so the tests that decide this
    // work on ranges, and only those that are kept become clauses.
    struct LiteralRange
    {
        typedef const Literal* const_iterator;

        const_iterator first;
        const_iterator last;

        LiteralRange(const_iterator b, const_iterator e)
        : first(b), last(e)
        { }

        const_iterator
        begin() const { return first; }

        const_iterator
        end() const { return last; }

        std::size_t
        size() const { return last - first; }

        const Literal&
        getLeadingLiteral() const { return *first; }

        // the type of the leading literal's attribute
        Attribute::AttributeType
        getType() const { return first->getAttribute().getType(); }

        std::ostream&
        dump(std::ostream& os) const
        {
            os << " {";
            for (const Literal& literal : *this)
            {
                literal.dump(os);
            }
            return os << "} ";
        }
    };

    // types used to construct clauses
    // if unsure, use LiteraList, then, by conversion,
    // SortedLiteralList will be created
    typedef std::vector<Literal> LiteralList;

    // in the order of a clause, without duplicates
    class SortedLiteralList
    {
    public:
        typedef LiteralList::const_iterator const_iterator;

        SortedLiteralList(const LiteralList& l)
        : myLiterals(l)
        {
            // The literals of most lists come from clauses and are in order
            if (std::adjacent_find(myLiterals.begin(), myLiterals.end(),
                        [](const Literal& l, const Literal& m) { return !(m < l); })
                    == myLiterals.end())
            {
                return;
            }
            std::sort(myLiterals.begin(), myLiterals.end(), Literal::greater_literal());
            myLiterals.erase(std::unique(myLiterals.begin(), myLiterals.end()),
                    myLiterals.end());
        }

        const_iterator
        begin() const { return myLiterals.begin(); }

        const_iterator
        end() const { return myLiterals.end(); }
    private:
        LiteralList myLiterals;
    };
} //namespace PropositionalProver
#endif // __LITERALLIST_H__
