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
#ifndef __CLAUSESET_H__
#define __CLAUSESET_H__

#include <cstdint>
#include <set>
#include <vector>
#include "misc/exception.h"
#include "config.h"
#include "modules.h"
#include "misc/tracer.h"
#include "pclause.h"
#include "infer.h"
#include "timstat.h"
#include "subsumptionindex.h"
#include "resolutionindex.h"

namespace PropositionalProver
{
    // since no clause is kept twice in the resolution index, I use
    // that class to iterate over Active
    class Active
    {
    public:
        typedef ResolutionIndex::const_iterator   const_iterator;
        typedef ResolutionIndex::size_type        size_type;
        const_iterator 
        begin() const { return myResolutionIndex.begin(); }

        const_iterator
        end() const { return myResolutionIndex.end(); }

        size_type
        size() const { return myResolutionIndex.size(); }

        void
        push_back(const PClause& pclause);

        // Removes a clause that is in Active. Recorded, like a deletion
        // by backward subsumption.
        void
        remove(const PClause& pclause);

        // Changes whenever a clause is added or removed
        unsigned long
        getVersion() const { return myVersion; }

        // Between startRecording() and rollback() all changes are
        // recorded. rollback() undoes them and stops recording. It also
        // restores the order of the clauses, so the next saturation makes
        // the same inferences as on a fresh copy.
        void
        startRecording();

        void
        rollback();

        // The step_now clauses (step clauses with an empty step_next
        // part) added since startRecording() and still there, in the order
        // of iteration. There must have been none before. Loop search asks
        // for them after every iteration, and the recorded changes are much
        // fewer than the clauses.
        std::vector<PClause>
        getAddedStepNow() const;

        // Returns true if some clauses from Active were subsumed
        // ought to clause. If deleted is given, the deleted clauses
        // are appended to it.
        bool
        backwardSubsumption(const PClause& clause, Statistics& stat,
                std::vector<PClause>* deleted = 0);

        // Returns the number of a clause from Active that subsumes the given 
        // clause or 0
        clauseid_t
        forwardSubsumption(const LiteralRange& clause) const;

        // Returns the number of a universal clause from Active that
        // contradicts the left-hand side of the given step clause or 0
        clauseid_t
        contradictsLeftHandSide(const LiteralRange& clause) const
        {
            return mySubsumptionIndex.universalSubsumesStepNow(clause);
        }

        // Returns the number of a universal clause from Active all of
        // whose literals are in the given range, or 0 (see
        // SubsumptionIndex::universalSubsumesLiterals for the order)
        clauseid_t
        universalSubsumesLiterals(Clause::const_iterator begin,
                Clause::const_iterator end, PClause* found = 0) const
        {
            return mySubsumptionIndex.universalSubsumesLiterals(begin, end,
                    found);
        }

        // Returns the number of a universal clause from Active that
        // subsumes the given step clause by one of its parts or 0
        clauseid_t
        universalSubsumes(const LiteralRange& clause) const
        {
            const clauseid_t result = contradictsLeftHandSide(clause);
            return result ? result
                : mySubsumptionIndex.universalSubsumesStepNext(clause);
        }

        // The clauses with the leading literal not l (whatever attribute);
        // there may be 0 pointers among them
        const IndexCarier&
        getComplementary(Literal l)  const { return myResolutionIndex.getComplementary(l); }

        bool
        hasComplementary(Literal l) const { return myResolutionIndex.hasComplementary(l); }

        // assume that the clause c is not empty
        // appends all resolvents of c and clauses in Active to result
        void
        resolve(const PClause& c, Resolvents& result) const;

        std::ostream& 
        dump(std::ostream& os) const;
    private:
        // Takes a clause that is no longer in the subsumption index out of
        // the resolution index
        void
        removed(const PClause& pclause, ResolutionIndex::size_type position);

        // after removed()
        void
        closeGaps(const PClause& pclause);

        // data fields
        ResolutionIndex myResolutionIndex;
        SubsumptionIndex mySubsumptionIndex; // keeps the clauses alive

        struct Change
        {
            PClause clause;
            bool added; // otherwise removed
            ResolutionIndex::size_type position; // of a removed clause
        };
        unsigned long myVersion = 0;
        bool myRecording = false;
        std::vector<Change> myChanges;
#ifdef DEBUG
        // the clauses when recording started, to check rollback()
        std::vector<PClause> myRecordedClauses;

        std::vector<PClause>
        listClauses() const
        {
            std::vector<PClause> result;
            for (const_iterator i = begin(); i != end(); ++i)
            {
                result.push_back(*i);
            }
            return result;
        }
#endif // DEBUG
    }; //class Active

    // The order in which passive clauses are selected: first the shortest;
    // of those, by the leading literal (the proposition and its sign
    // contribute, but not the attribute); of those, the oldest
    struct passiveClauseComparator
    {
        bool 
        operator() (const PClause& c1, const PClause& c2) const
        {
            if (c1->getWeight() != c2->getWeight())
            {
                return c1->getWeight() < c2->getWeight();
            }
            const bool empty = (c1->getWeight() == 0); // no leading literal
            const std::uint32_t key1 = empty ? 0 : c1->getLeadingLiteral().getKey();
            const std::uint32_t key2 = empty ? 0 : c2->getLeadingLiteral().getKey();
            return (key1 != key2) ? (key1 < key2) : (c1->getId() < c2->getId());
        }
    };

    typedef std::set<PClause, passiveClauseComparator> PassiveBase;

    class Passive: public PassiveBase
    {
    public:
        void 
        push_back(const PClause& pc);
    
        PClause
        select();

        void
        clear()
        {
            PassiveBase::clear();
            mySubsumptionIndex.clear();
        }

        // Returns the number of a clause from Passive that subsumes the given 
        // clause or 0
        clauseid_t
        forwardSubsumption(const LiteralRange& clause) const;

        std::ostream& 
        dump(std::ostream& os) const;

    private:
        SubsumptionIndex mySubsumptionIndex;
    }; //class Passive
} //namespace PropositionalProver
#endif // __CLAUSESET_H__
