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

#include <cstdint>
#include <iostream>
#include <vector>
#include "attribute.h"
#include "clause.h"
#include "pclause.h"
#include "infer.h"

namespace PropositionalProver
{
    
    // this class implements trie-based imperfect indexing augmented with
    // a 'real' subsumption test for candidates. 
    // Indexed clauses are kept in a trie; retrieval conditions are tuned
    // to subsumption (in fact).
    //
    // A clause is kept at the end of the path labelled with its literals,
    // from the greatest to the least, without attributes; a step clause
    // with a step_now part is indexed by that part only. Most of the run
    // time of the prover is spent walking here, so what matters is to
    // decide without touching another node or a clause:
    // - a node stands for all literals that every path through it has next,
    //   and its children are a sorted array;
    // - with each child goes a summary of the clauses below: the types and
    //   the signatures (see infer.h) of the paths and of the step_next
    //   parts. If A is a subset of B, then every bit of A's signature is in
    //   B's. So backward subsumption skips a child if the clauses below it
    //   have a wrong type or lack a literal that is still needed, and
    //   forward subsumption if all of them have a literal that the clause
    //   does not have;
    // - the root can have hundreds of children, all other nodes have few.
    //   It has a place for each literal, and the children whose paths have
    //   some literals are found 64 at a time (see RootBlock);
    // - a clause at a node is looked at only if the signatures of the
    //   step_next parts allow the subsumption;
    // - where many step clauses have the same step_now part, their step_next
    //   parts make another trie, of the same kind.
    class SubsumptionIndex 
    {
    private:
        struct Node; // forward declaration
        typedef Node* PNode;
    public:
        SubsumptionIndex() = default;
        SubsumptionIndex(const SubsumptionIndex& subsumptionIndex);
        SubsumptionIndex(SubsumptionIndex&& subsumptionIndex) = default;
        SubsumptionIndex& operator= (const SubsumptionIndex&) = delete;

        ~SubsumptionIndex() { this->clear(); } 

        void
        clear();

        // The position is kept with the clause and given back by remove()
        // and backwardSubsumes(), see Active
        void
        insert(const PClause& pclause, std::size_t position = 0);

        // The clause must be there
        std::size_t
        remove(const PClause& pclause);

        void
        setPosition(const PClause& pclause, std::size_t position);

        // returns the number of an indexed clause that subsumes the given
        // clause, or 0. The clause must not be empty.
        clauseid_t
        forwardSubsumes(const LiteralRange& clause) const;

        // Return the number of an indexed universal clause (or of a step
        // clause with an empty step_next part) that subsumes the step_now
        // or the step_next part of the given step clause, or 0. In the
        // first case, the clause has an impossible left-hand side.
        clauseid_t
        universalSubsumesStepNow(const LiteralRange& clause) const;
        clauseid_t
        universalSubsumesStepNext(const LiteralRange& clause) const;

        // The same test for a set of literals that is not a clause part:
        // the number of an indexed universal clause (or step clause with
        // an empty step_next part) all of whose literals are in the
        // range, or 0. Only propositions and signs count. The range must
        // be in the order of the index, from the greatest literal to the
        // least (index_key_comparator), as the parts of a clause are.
        // If found is given and the result is not 0, *found is that clause.
        clauseid_t
        universalSubsumesLiterals(Clause::const_iterator startPosition,
                const Clause::const_iterator endPosition,
                PClause* found = 0) const
        {
            return universalSubsumes(startPosition, endPosition, found);
        }

        // finds clauses subsumed by pclause, DELETES them from the 
        // index, creates internal list containing them and 
        // returns it (valid until the next call).
        struct Subsumed
        {
            PClause clause;
            std::size_t position;
        };
        typedef std::vector<Subsumed> BackwardSubsumptionList;

        const BackwardSubsumptionList&
        backwardSubsumes(const PClause& pclause);

        std::ostream&
        dump(std::ostream& os) const;
    private:
        // a clause at the end of its path
        struct Entry
        {
            PClause clause;
            Signature next; // of its step_next literals
            Attribute::AttributeType type; // of the leading literal
            std::uint32_t position; // see insert()
        };

        struct Child
        {
            PNode node;
            // Summaries of the clauses below; perhaps too large after a
            // removal
            Signature paths; // the paths from this child on, itself included
            Signature next;  // the step_next literals
            // The literals that all these paths have, and all the step_next
            // parts; perhaps too small after a removal
            Signature common;
            Signature commonNext;
            std::uint32_t key; // the literal, see Literal::getKey
            std::uint32_t types; // of the leading literals, see typeBit
        };

        // For 64 children of the root, that is, literals next to each other:
        // bit i of having[b] is set if bit b is set in the signature of the
        // paths from child i on
        struct RootBlock
        {
            std::uint64_t having[64] = {};
        };

        struct Node
        {
            // All paths through this node go on with the same literals, the
            // run (often none); nodes are made only where paths part. After
            // the run, some paths end (those of the clauses in data) and
            // others go on to the children.
            std::vector<Child> children; // by key, from the least
            std::vector<Entry> data;
            // If more step clauses with a step_next part end here than
            // maxSteps, these clauses are not in data but in a trie of
            // their step_next parts, of which this is the root
            Node* steps = 0;
            std::size_t runSize = 0;
            // Always set if there are children or steps, and in the tries of
            // step_next parts. Elsewhere the clauses in data have the run
            // anyway: many are long.
            std::vector<Literal> storedRun;

            Node() = default;
            Node(const Node& node);
            Node& operator= (const Node&) = delete;
            ~Node();

            bool
            empty() const { return children.empty() && data.empty() && !steps; }

            LiteralRange
            run() const
            {
                if(storedRun.size() == runSize)
                {
                    return LiteralRange(storedRun.data(), storedRun.data() + runSize);
                }
                // these paths end with the run, and so do the clauses
                const Clause::const_iterator end = data.front().clause->end();
                return LiteralRange(end - runSize, end);
            }

            // Makes a new child of everything after the first literals of
            // the run (size of them, fewer than there are)
            void
            split(std::size_t size);

            // To be called before children or steps are added
            void
            storeRun();

            // adds the summaries of all clauses at and below this node to
            // those of the child
            void
            summarize(Child& child) const;

            // the child with this key, or the place for it
            std::vector<Child>::iterator
            find(std::uint32_t key);

            std::ostream&
            dump(std::ostream& os, const int alignment = 0) const;
        };

        // (scanning so many signatures takes about as long as a walk)
        static constexpr std::size_t maxSteps = 32;

        static std::uint32_t
        typeBit(Attribute::AttributeType type) { return std::uint32_t(1) << type; }

        // the types whose attributes are equal to this one (in normal mode,
        // step_now is universal)
        static std::uint32_t
        typesEqualTo(Attribute attribute);

        // the first step_now literal of a clause, or its end
        static Clause::const_iterator
        nextEnd(const LiteralRange& clause);

        // the first literal of the part that a clause is indexed by (which
        // goes to the end of the clause)
        static Clause::const_iterator
        indexedBegin(const PClause& pclause);

        // the place of the clause in the data of a node
        static std::vector<Entry>::iterator
        find(std::vector<Entry>& data, const PClause& pclause);

        // takes a clause out of the data of a node; returns its position
        static std::size_t
        erase(std::vector<Entry>& data, const PClause& pclause);

        // puts a clause into the trie below a node (or at the node itself);
        // its path goes on with the literals between the positions.
        // storeRuns: this is a trie of step_next parts
        void
        insert(Node* node, Clause::const_iterator startPosition,
                const Clause::const_iterator endPosition, const Entry& entry,
                bool storeRuns);

        // mySuffixes[i] is then the signature of the literals from i on
        void
        setSuffixes(Clause::const_iterator startPosition,
                const Clause::const_iterator endPosition);

        // The node where the path of the clause ends, which must be there
        static Node*
        findNode(Clause::const_iterator startPosition,
                const Clause::const_iterator endPosition, Node* node);

        static bool
        isStep(const PClause& pclause)
        {
            return pclause->size() && pclause->getLeadingLiteral().getAttribute().getType()
                == Attribute::step_next;
        }

        static std::size_t
        remove(Clause::const_iterator startPosition, 
                const Clause::const_iterator endPosition, Node& node, 
                const PClause& pclause);

        // removes the child if there is nothing below it; returns the
        // next one
        static std::vector<Child>::iterator
        removeIfEmpty(Node& node, std::vector<Child>::iterator child);

        // To be called for a child of the root when something below was
        // removed. If there is nothing left, corrects the summaries (but
        // the node stays: it is likely to be used again)
        void
        checkRootChild(Child& child);

        clauseid_t
        universalSubsumes(Clause::const_iterator startPosition,
                const Clause::const_iterator endPosition,
                PClause* found = 0) const;

        // What forward subsumption looks for
        struct Available
        {
            Signature path; // of literals that may be on the path
            Signature next; // of literals that a step_next part may have
            std::uint32_t types; // of the clauses

            // May such a clause be below the child?
            bool
            allows(const Child& child) const
            {
                return !((child.common & ~path) | (child.commonNext & ~next))
                    && (types & child.types);
            }
        };

        // visits the nodes whose path is a subset of the literals between
        // startPosition and endPosition, until test(node) returns a
        // clause number. available.path has the signature of these literals
        template<typename Test>
            static clauseid_t
            forwardWalk(Clause::const_iterator startPosition,
                    const Clause::const_iterator endPosition,
                    const Node& node, const Available& available, const Test& test);

        // the same from the root
        template<typename Test>
            clauseid_t
            forwardWalk(Clause::const_iterator startPosition,
                    const Clause::const_iterator endPosition,
                    Signature next, std::uint32_t types, const Test& test) const;

        // pclause and what backwardSubsumes needs to know about it
        struct BackwardQuery
        {
            const PClause& clause;
            Clause::const_iterator end; // of its path
            Clause::const_iterator nextEnd; // of its step_next literals
            Signature next; // of its step_next literals
            std::uint32_t types; // of the clauses that it may subsume

            // May there be a subsumed clause below the child? needed: the
            // signature of the literals that must still be on the path
            bool
            mayHaveSubsumed(const Child& child, Signature needed) const
            {
                return !((needed & ~child.paths) | (next & ~child.next))
                    && (types & child.types);
            }
        };

        // needed: the signature of the literals from startPosition on
        void
        backwardSubsumes(Clause::const_iterator startPosition, 
                Signature needed, Node& node, const BackwardQuery& query);

        // the clause that forwardSubsumes is about
        struct ForwardQuery
        {
            const LiteralRange& clause;
            Clause::const_iterator nextEnd; // of its step_next literals
            Signature next; // of its step_next literals
            // types of leading literals, one bit for each: a clause of
            // these types subsumes the query if its path is included..
            std::uint32_t types;
            // ..and one of these if in addition all its literals are
            std::uint32_t typesToTest;
        };

        // returns the Id of a clause of the node that subsumes the query
        // or 0
        static clauseid_t
        forwardTestData(const std::vector<Entry>& data,
                const ForwardQuery& query);
        static clauseid_t
        forwardTestNode(const Node& node, const ForwardQuery& query);
        // for all the clauses from the list, checks whether the 
        // clause is subsumed by the query. If yes, moves this clause 
        // into myBackwardSubsumptionList
        void
        backwardTestData(std::vector<Entry>& data, const BackwardQuery& query);
    private:
        std::vector<Entry> myEmptyClauses; // the data of the root
        // The child for the literal with key k is myRoot[k]; its node is 0
        // if it has never been used.
        std::vector<Child> myRoot;
        std::vector<RootBlock> myRootBlocks;
        BackwardSubsumptionList myBackwardSubsumptionList;
        std::vector<Signature> mySuffixes; // used by insert()
    };
} // namespace PropositionalProver


#endif // __SUBSUMPTIONINDEX_H__
