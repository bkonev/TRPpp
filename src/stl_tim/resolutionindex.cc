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
#include "resolutionindex.h"

namespace PropositionalProver
{
    ResolutionIndex::size_type
    ResolutionIndex::insert(const PClause& __x)
    {
        const std::size_t key = __x->getLeadingLiteral().getKey();
        if (key >= index.size())
        {
            index.resize(key + 1);
        }
        index[key].clauses.push_back(__x.get());
        ++mySize;
        return index[key].clauses.size() - 1;
    }

    void
    ResolutionIndex::remove(const PClause& __x, size_type position)
    {
        List& list = index[__x->getLeadingLiteral().getKey()];
        Assert((position < list.clauses.size())
                && (list.clauses[position] == __x.get()),
                "ResolutionIndex: wrong position");
        list.clauses[position] = 0;
        ++list.gaps;
        --mySize;
    }

    void
    ResolutionIndex::restore(const PClause& __x, size_type position)
    {
        List& list = index[__x->getLeadingLiteral().getKey()];
        Assert((position < list.clauses.size()) && !list.clauses[position],
                "ResolutionIndex: wrong position");
        list.clauses[position] = __x.get();
        --list.gaps;
        ++mySize;
    }

    void
    ResolutionIndex::removeLast(const PClause& __x)
    {
        List& list = index[__x->getLeadingLiteral().getKey()];
        Assert(!list.clauses.empty() && (list.clauses.back() == __x.get()),
                "ResolutionIndex: not the last clause");
        list.clauses.pop_back();
        --mySize;
    }

    const IndexCarier&
    ResolutionIndex::getComplementary(Literal l) const
    {
        static const IndexCarier none;
        l.negate();
        return (l.getKey() < index.size()) ? index[l.getKey()].clauses : none;
    }

    bool
    ResolutionIndex::hasComplementary(Literal l) const
    {
        l.negate();
        return (l.getKey() < index.size())
            && (index[l.getKey()].clauses.size() > index[l.getKey()].gaps);
    }

    std::ostream&
    ResolutionIndex::dump(std::ostream& os) const
    {
        for (const List& list : index)
        {
            for (const Clause* clause : list.clauses)
            {
                if (clause)
                {
                    os << "   ";
                    clause->getLeadingLiteral().dump(os);
                    os << " ----> ";
                    clause->dump(os);
                    os << std::endl;
                }
            }
        }
        return os;
    }
} // namespace PropositionalProver
