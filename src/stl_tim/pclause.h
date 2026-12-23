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
#ifndef __PCLAUSE_H__
#define __PCLAUSE_H__

#include "clause.h"
#include <utility>

namespace PropositionalProver
{
    // The pointer that keeps a clause: the last one to go deletes it.
    // Not std::shared_ptr, for three reasons: the count is in the clause,
    // so there is no second block of memory and a pointer is one word; the
    // count is an ordinary integer, while std::shared_ptr counts with atomic
    // instructions as soon as the program is linked with threads; and it can
    // be made again from a plain pointer.
    //
    // Clauses must therefore stay in one thread, the prover's. The other
    // threads (the lasso search, --counting=thread) work on copies of the
    // clause set as plain integers, made before they start.
    class PClause
    {
    private:
        Clause* myClause;

    public:
        PClause()
        : myClause(0)
        { }

        explicit PClause(Clause* clause)
        : myClause(clause)
        {
            if (myClause)
            {
                ++myClause->myReferences;
            }
        }

        PClause(const PClause& other)
        : PClause(other.myClause)
        { }

        PClause(PClause&& other) noexcept
        : myClause(std::exchange(other.myClause, nullptr))
        { }

        PClause&
        operator= (PClause other) noexcept
        {
            std::swap(myClause, other.myClause);
            return *this;
        }

        ~PClause()
        {
            if (myClause && (--myClause->myReferences == 0))
            {
                Clause::destroy(myClause);
            }
        }

        Clause*
        get() const { return myClause; }

        Clause*
        operator-> () const { return myClause; }

        Clause&
        operator* () const { return *myClause; }

        explicit operator bool() const { return myClause != 0; }

        bool
        operator== (const PClause& other) const { return myClause == other.myClause; }

        bool
        operator!= (const PClause& other) const { return myClause != other.myClause; }
    };
}

#endif // __PCLAUSE_H__
