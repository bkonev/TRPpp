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
#ifndef __SUBSUMPTIONINDEX_H__
#define __SUBSUMPTIONINDEX_H__

#include <map>
#include <list>
#include "attribute.h"
#include "clause.h"
#include "pclause.h"
#include "infer.h"
#include "keycomparator.h"

namespace PropositionalProver
{
    
    // this class implements trie-based imperfect indexing augmented with
    // a 'real' subsumption test for candidates. 
    // Indexed clauses are kept in a trie; retrieval conditions are tuned
    // to subsumption (in fact).
    class SubsumptionIndex 
    {
    private:
        struct Node; // forward declaration
        typedef Node* PNode;
    public:
        SubsumptionIndex()
        : myRoot(0)
        { }

        SubsumptionIndex(const SubsumptionIndex& subsumptionIndex);

        void
        clear() { if(myRoot) delete myRoot; myRoot = 0; }

        ~SubsumptionIndex() { this->clear(); } 

        void
        insert(const PClause& pclause);

        void
        remove(const PClause& pclause);

        // returns true if the clause pclause is subsumed by some
        // indexed clause
        unsigned int 
        forwardSubsumes(const PClause& pclause) const;

        // Return the number of an indexed universal clause (or of a step
        // clause with an empty step_next part) that subsumes the step_now
        // or the step_next part of the step clause pclause, or 0. In the
        // first case, pclause has an impossible left-hand side.
        unsigned int
        universalSubsumesStepNow(const PClause& pclause) const;
        unsigned int
        universalSubsumesStepNext(const PClause& pclause) const;

        // The same test for a set of literals that is not a clause part:
        // the number of an indexed universal clause (or step clause with
        // an empty step_next part) all of whose literals are in the
        // range, or 0. Only propositions and signs count. The range must
        // be in the order of the index, from the greatest literal to the
        // least (index_key_comparator), as the parts of a clause are.
        // If found is given and the result is not 0, *found is that clause.
        unsigned int
        universalSubsumesLiterals(Clause::const_iterator startPosition,
                const Clause::const_iterator endPosition,
                PClause* found = 0) const
        {
            return universalSubsumes(startPosition, endPosition, found);
        }

        // finds clauses subsumed by pclause, DELETES them from the 
        // index, creates internal list containing them and 
        // returns the sequence of removed clauses.
        typedef std::vector<PClause> BackwardSubsumptionList;

        std::pair<BackwardSubsumptionList::iterator,
                  BackwardSubsumptionList::iterator>
        backwardSubsumes(const PClause& pclause);

        std::ostream&
        dump(std::ostream& os) const { if(myRoot) return myRoot->dump(os); return os;}
    private:
        void
        insert(Clause::const_iterator startPosition, 
                const Clause::const_iterator endPosition, PNode& root, 
                const PClause& pclause);
        void
        remove(Clause::const_iterator startPosition, 
                const Clause::const_iterator endPosition, const PNode root, 
                const PClause& pclause);
        unsigned int
        universalSubsumes(Clause::const_iterator startPosition,
                const Clause::const_iterator endPosition,
                PClause* found = 0) const;

        // visits the nodes whose path is a subset of the literals between
        // startPosition and endPosition, until test(node data) returns a
        // clause number
        template<typename Test>
            static unsigned int
            forwardWalk(Clause::const_iterator startPosition,
                    const Clause::const_iterator endPosition,
                    const PNode root, const Test& test);

        void
        backwardSubsumes(Clause::const_iterator startPosition, 
                const Clause::const_iterator endPosition, const PNode root,
                const PClause& pclause);

        Clause::const_iterator
        nextEnd(const PClause& pclause) const;

        // returns the Id of a clause from the sequence subsumes pclause
        unsigned int 
        forwardTestData(std::list<PClause>::const_iterator startClause, 
                const std::list<PClause>::const_iterator endPosition,
                const PClause& pclause) const;
        // for all the clauses from the list, checks whether the 
        // clause is subsumed by pclause. If yes, adds this clause 
        // into myBackwardSubsumptionList and deletes it from the 
        // index
        void
        backwardTestData(std::list<PClause>& data,
                const PClause& pclause);
    private:
        struct Node
        {
            // a map of pointers to nodes
            typedef std::map<Literal, PNode, index_key_comparator> Next;
            std::list<PClause> data;
            Next next;

            // contains the number of subbranches originating at
            // this node.  if 0, the node should be deleted..
            int myNumberOfSubBranches; 

            // constructrors:
            //   default
            Node()
            : data(), next(), myNumberOfSubBranches(0)
            { }

            //   copy
            Node(const Node& node)
            : data(node.data), next(), myNumberOfSubBranches(node.myNumberOfSubBranches)
            {
                for (Next::const_iterator i = node.next.begin();
                        i != node.next.end(); ++i)
                {
                    if(i->second)
                    {
                        next[i->first] = new Node(*(i->second));
                    }
                }
            }

            ~Node();
            std::ostream&
            dump(std::ostream& os, const int alignment = 0) const;
        };
    private:
        PNode myRoot;
        BackwardSubsumptionList myBackwardSubsumptionList;
    };
} // namespace PropositionalProver


#endif // __SUBSUMPTIONINDEX_H__
