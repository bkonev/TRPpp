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
#ifndef __RESOLUTIONINDEX_H__
#define __RESOLUTIONINDEX_H__

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <vector>
#include "config.h"
#include "modules.h"
#include "misc/tracer.h"
#include "misc/assert.h"
#include "literal.h"
#include "pclause.h"

namespace PropositionalProver
{
    // The clauses of Active by leading literal. A list is found by the
    // number of the literal (Literal::getKey) in an array, and iteration
    // is in the order of these numbers.
    //
    // Loop search removes and restores clauses in lists of thousands all
    // the time. So a clause is found by its position, which the
    // subsumption index of Active keeps with the clause, and a removed
    // clause leaves a gap (0) in the list, into which it is restored. The
    // lists hold plain pointers: the subsumption index keeps the same
    // clauses alive.
    typedef std::vector<Clause*> IndexCarier;

    class ResolutionIndex
    {
    private:
        struct List
        {
            IndexCarier clauses;
            std::size_t gaps = 0;
        };
        typedef std::vector<List> index_t;
    public:
        class const_iterator
        {
        public:
            typedef std::forward_iterator_tag iterator_category;
            typedef std::ptrdiff_t difference_type;
            typedef PClause value_type;
            typedef PClause reference;
            typedef void pointer;

            const_iterator(index_t::const_iterator list, index_t::const_iterator end)
            : myList(list), myEnd(end), myPosition(0)
            {
                skipGaps();
            }

            bool
            operator==(const const_iterator& other) const
            {
                return (myList == other.myList) && (myPosition == other.myPosition);
            }

            bool
            operator!=(const const_iterator& other) const
            {
                return !operator==(other);
            }

            PClause
            operator* () const
            {
                return PClause(myList->clauses[myPosition]);
            }

            const_iterator&
            operator++()
            {
                ++myPosition;
                skipGaps();
                return *this;
            }

        private:
            // to the next clause, from the current position on
            void
            skipGaps()
            {
                for ( ; myList != myEnd; ++myList, myPosition = 0)
                {
                    for ( ; myPosition < myList->clauses.size(); ++myPosition)
                    {
                        if(myList->clauses[myPosition])
                        {
                            return;
                        }
                    }
                }
            }

            index_t::const_iterator myList, myEnd;
            std::size_t myPosition;
        };

        typedef std::size_t size_type;

        const_iterator 
        begin() const { return const_iterator(index.begin(), index.end()); }

        const_iterator 
        end() const { return const_iterator(index.end(), index.end()); }

        // the number of clauses
        size_type
        size() const { return mySize; }

        // Suppose that clause is not empty. Returns the position of the
        // clause in the list of its leading literal
        size_type
        insert(const PClause& __x);

        void
        remove(const PClause& __x, size_type position);

        // Puts a removed clause back to its position
        void
        restore(const PClause& __x, size_type position);

        // Takes the last clause of a list away without leaving a gap; the
        // opposite of insert().
        void
        removeLast(const PClause& __x);

        // Closes the gaps in the list for the literal if they are more
        // than the clauses, and calls moved(clause, position) for each
        // clause of the list then.
        template<typename Moved>
            void
            closeGaps(const Literal& l, const Moved& moved)
            {
                List& list = index[l.getKey()];
                if ((list.gaps < 16) || (2 * list.gaps < list.clauses.size()))
                {
                    return;
                }
                list.clauses.erase(std::remove(list.clauses.begin(),
                            list.clauses.end(), nullptr), list.clauses.end());
                list.gaps = 0;
                for (size_type i = 0; i < list.clauses.size(); ++i)
                {
                    moved(PClause(list.clauses[i]), i);
                }
            }

        // the clauses with the leading literal not l (whatever attribute),
        // and gaps
        const IndexCarier&
        getComplementary(Literal l) const;

        // are there any?
        bool
        hasComplementary(Literal l) const;

        std::ostream& 
        dump(std::ostream& os) const;
    private:
        index_t index;
        size_type mySize = 0;
    };
} // namespace PropositionalProver

#endif // __RESOLUTIONINDEX_H__
