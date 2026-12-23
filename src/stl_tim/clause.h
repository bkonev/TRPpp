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
#ifndef __CLAUSE_H
#define __CLAUSE_H
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <vector>
#include "literal.h"
#include "literallist.h"
#include "provenance.h"
#include "config.h"
#include "misc/assert.h"


namespace PropositionalProver
{
    class PClause; // the pointer to a clause, see pclause.h

    // A clause is one block of memory: the members below and, right after
    // them, its literals. Clauses are only made by make() and only held
    // through PClause, which counts the references in the clause itself.
    class Clause
    {
    private:
        std::uint32_t myReferences = 0; // see PClause
        std::uint32_t mySize;
        clauseid_t myId;
        Provenance myProvenance;
        // the clauses used for forward subsumption resolution, in order
        // (only with --FSR, and only if there are any)
        std::unique_ptr<std::vector<clauseid_t>> myReductions;

        static inline clauseid_t id_unused = 1; // First currently not used id
                                                // (0: no clause)

        template<typename Iterator>
        Clause(Iterator first, std::size_t size, const Provenance& provenance)
        : mySize(static_cast<std::uint32_t>(size)), myId(id_unused++),
          myProvenance(provenance)
        {
            std::uninitialized_copy_n(first, size, begin());
        }

        ~Clause() = default;

        friend class PClause;

        static void
        destroy(Clause* clause)
        {
            clause->~Clause();
            ::operator delete(clause);
        }
    public:
        typedef Literal* iterator;
        typedef const Literal* const_iterator;

        Clause(const Clause&) = delete;
        Clause& operator= (const Clause&) = delete;

        // The literals must be in order (see SortedLiteralList)
        template<typename Iterator>
        static Clause*
        make(Iterator first, Iterator last, const Provenance& provenance = Provenance())
        {
            const std::size_t size = last - first;
            void* memory = ::operator new(sizeof(Clause) + size * sizeof(Literal));
            return new (memory) Clause(first, size, provenance);
        }

        static Clause*
        make(const SortedLiteralList& literals, const Provenance& provenance = Provenance())
        {
            return make(literals.begin(), literals.end(), provenance);
        }

        iterator
        begin() { return reinterpret_cast<Literal*>(this + 1); }

        const_iterator
        begin() const { return reinterpret_cast<const Literal*>(this + 1); }

        iterator
        end() { return begin() + mySize; }

        const_iterator
        end() const { return begin() + mySize; }

        std::size_t
        size() const { return mySize; }

        operator LiteralRange() const { return LiteralRange(begin(), end()); }

        // Removes one literal; returns the iterator to the one after it
        iterator
        erase(iterator position)
        {
            std::copy(position + 1, end(), position);
            --mySize;
            return position;
        }

        //needed for effective select
        std::size_t
        getWeight() const
        {
            return size();
        }

        //accessing information via iterators + the following
        const Literal&
        getLeadingLiteral() const
        {
            return *begin();
        }

        // an id that no clause has: those made before have smaller ones
        static clauseid_t
        reserveId()
        {
            return id_unused++;
        }

        clauseid_t
        getId() const
        {
            return this->myId;
        }

        const Provenance&
        getProvenance() const
        {
            return myProvenance;
        }

        // The clause has been shortened by forward subsumption resolution
        // with the clause of this id
        void
        addReduction(clauseid_t id)
        {
            if (!myReductions)
            {
                myReductions.reset(new std::vector<clauseid_t>());
            }
            myReductions->push_back(id);
        }

        // 0 if there were none
        const std::vector<clauseid_t>*
        getReductions() const
        {
            return myReductions.get();
        }

        // where the clause comes from, as text
        std::string
        getInfo() const
        {
            std::string info = myProvenance.text();
            if (myReductions)
            {
                for (const clauseid_t id : *myReductions)
                {
                    info += "+FSR(" + std::to_string(id) + ")";
                }
            }
            return info;
        }
        // Returns true if the clause is correct (does not have any
        // contrary literals)
        // This function must be called befoure inserting a clause
        // into a clause collection unless the correctness is guaranteed
        // by other means
        //
        // Presumes that the literals are sorted within the clause
        bool
        isCorrect() const
        {
            const_iterator j = this->begin();
            const_iterator clauseEnd = this->end();
            if (j==clauseEnd) { return true; }

            const_iterator i = j++; // get value and move
            for(; j != clauseEnd; ++i, ++j)
            {
                // as literal are ordered, contrary pair might occure only
                // in raw 
                // I cannot use areContrary() as that function 
                // checks whether attributes are compatible, 
                // while this needs them to be exactly the same
                if((i->getSign() != j->getSign())&&
                   (i->getProposition() == j->getProposition())&&
                   (i->getAttribute() == j->getAttribute()))
                {
                    // not correct
                    return false;
                }
            }
            // else
            return true;
        }

        //raw printing
        std::ostream& dump(std::ostream& os) const
        {
            typedef const_iterator CI;
            os << " {" << myId << ": " << getInfo();
            for (CI p = this->begin(); p != this->end(); ++p)
            {
                p->dump(os);
            }
            os << "} ";
            return os;
        }
    };
    static_assert(alignof(Clause) >= alignof(Literal),
            "the literals of a clause follow it");
} //namespace PropositionalProver

#endif // __CLAUSE_H
