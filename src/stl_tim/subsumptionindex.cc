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
#include <algorithm>
#include <bit>
#include "subsumptionindex.h"
#include "config.h"
#include "modules.h"
#include "misc/tracer.h"

namespace PropositionalProver
{
    SubsumptionIndex::SubsumptionIndex(const SubsumptionIndex& subsumptionIndex)
    : myEmptyClauses(subsumptionIndex.myEmptyClauses),
      myRoot(subsumptionIndex.myRoot), myRootBlocks(subsumptionIndex.myRootBlocks)
    {
        for (Child& child : myRoot)
        {
            if(child.node)
            {
                child.node = new Node(*child.node);
            }
        }
    }

    void
    SubsumptionIndex::clear()
    {
        for (const Child& child : myRoot)
        {
            delete child.node;
        }
        myRoot.clear();
        myRootBlocks.clear();
        myEmptyClauses.clear();
    }

    SubsumptionIndex::Node::Node(const Node& node)
    : children(node.children), data(node.data), runSize(node.runSize),
      storedRun(node.storedRun)
    {
        for (Child& child : children)
        {
            child.node = new Node(*child.node);
        }
    }

    SubsumptionIndex::Node::~Node()
    {
        for (const Child& child : children)
        {
            delete child.node;
        }
    }

    std::vector<SubsumptionIndex::Child>::iterator
    SubsumptionIndex::Node::find(std::uint32_t key)
    {
        return std::lower_bound(children.begin(), children.end(), key,
                [](const Child& child, std::uint32_t k) { return child.key < k; });
    }

    void
    SubsumptionIndex::Node::split(std::size_t size)
    {
        const LiteralRange oldRun = run();
        const LiteralRange rest(oldRun.begin() + size, oldRun.end());
        Child child{new Node, signatureOf(rest), 0,
            rest.getLeadingLiteral().getKey(), 0};
        for (const Entry& entry : data)
        {
            child.next |= entry.next;
            child.types |= typeBit(entry.type);
        }
        for (const Child& below : children)
        {
            child.paths |= below.paths;
            child.next |= below.next;
            child.types |= below.types;
        }
        std::vector<Literal> newRun(oldRun.begin(), oldRun.begin() + size);
        child.node->runSize = rest.size() - 1;
        if(!children.empty())
        {
            child.node->storedRun.assign(rest.begin() + 1, rest.end());
        }
        child.node->data.swap(data);
        child.node->children.swap(children);
        runSize = size;
        storedRun.swap(newRun);
        children.push_back(child);
    }

    Clause::const_iterator
    SubsumptionIndex::nextEnd(const LiteralRange& clause)
    {
        Clause::const_iterator i = clause.begin();
        const Clause::const_iterator iend = clause.end();
        while ((i != iend) && (i->getAttribute().getType() != Attribute::step_now))
        {
            ++i;
        }
        return i;
    }

    Clause::const_iterator
    SubsumptionIndex::indexedBegin(const PClause& pclause)
    {
        // the empty clause has no leading literal
        if((pclause->size() == 0) || (pclause->getLeadingLiteral().getAttribute().getType() != Attribute::step_next))
        {
            return pclause->begin();
        }
        // This is not good for backwards subsumption, but else step clauses
        // may be checked for subsumption twice.
        const Clause::const_iterator i = nextEnd(*pclause);
        // if the step_now part is empty and I do not put the clause into
        // the index by its step_next part, I will not put it elsewhere..
        return (i != pclause->end()) ? i : pclause->begin();
    }

    std::uint32_t
    SubsumptionIndex::typesEqualTo(Attribute attribute)
    {
        std::uint32_t types = 0;
        for (const Attribute::AttributeType type : { Attribute::initial,
                Attribute::universal, Attribute::step_now, Attribute::step_next })
        {
            if(Attribute(type) == attribute)
            {
                types |= typeBit(type);
            }
        }
        return types;
    }

    void
    SubsumptionIndex::insert(const PClause& pclause, std::size_t position)
    {
        const Clause::const_iterator end = pclause->end();
        const Clause::const_iterator begin = indexedBegin(pclause);
        const Attribute::AttributeType type = pclause->size()
            ? pclause->getLeadingLiteral().getAttribute().getType()
            : Attribute::universal;
        const Signature next = (type == Attribute::step_next)
            ? signatureOf(LiteralRange(pclause->begin(), nextEnd(*pclause))) : 0;
        const Entry entry{pclause, next, type, static_cast<std::uint32_t>(position)};
        if(begin == end)
        {
            myEmptyClauses.push_back(entry);
            return;
        }
        // the signatures of the path from every literal on
        mySuffixes.resize(end - begin);
        Signature suffix = 0;
        for (std::size_t i = end - begin; i-- > 0; )
        {
            suffix |= signatureOf(begin[i]);
            mySuffixes[i] = suffix;
        }

        const std::uint32_t rootKey = begin->getKey();
        while (myRoot.size() <= rootKey)
        {
            myRoot.push_back(Child{0, 0, 0, static_cast<std::uint32_t>(myRoot.size()), 0});
        }
        myRootBlocks.resize((myRoot.size() + 63) / 64);
        Child& rootChild = myRoot[rootKey];
        if(!rootChild.node)
        {
            rootChild.node = new Node;
        }
        RootBlock& block = myRootBlocks[rootKey / 64];
        for (Signature rest = suffix & ~rootChild.paths; rest; rest &= rest - 1)
        {
            block.having[std::countr_zero(rest)] |= std::uint64_t(1) << (rootKey % 64);
        }
        rootChild.paths |= suffix;
        rootChild.next |= next;
        rootChild.types |= typeBit(type);

        Node* node = rootChild.node;
        for (Clause::const_iterator i = begin + 1; ; ++i)
        {
            if(node->empty())
            {
                node->runSize = end - i;
                break;
            }
            const LiteralRange run = node->run();
            LiteralRange::const_iterator j = run.begin();
            while ((i != end) && (j != run.end()) && (i->getKey() == j->getKey()))
            {
                ++i;
                ++j;
            }
            if(j != run.end())
            {
                node->split(j - run.begin());
            }
            if(i == end)
            {
                break;
            }
            if(node->children.empty())
            {
                node->storedRun.assign(run.begin(), run.end());
            }
            const Signature path = mySuffixes[i - begin];
            const std::uint32_t key = i->getKey();
            std::vector<Child>::iterator child = node->find(key);
            if((child == node->children.end()) || (child->key != key))
            {
                child = node->children.insert(child, Child{new Node, path,
                        next, key, typeBit(type)});
            }
            else
            {
                child->paths |= path;
                child->next |= next;
                child->types |= typeBit(type);
            }
            node = child->node;
        }
        node->data.push_back(entry);
    }

    std::vector<SubsumptionIndex::Child>::iterator
    SubsumptionIndex::removeIfEmpty(Node& node, std::vector<Child>::iterator child)
    {
        if(!child->node->empty())
        {
            return child + 1;
        }
        delete child->node;
        return node.children.erase(child);
    }

    void
    SubsumptionIndex::checkRootChild(Child& child)
    {
        if(child.node->empty())
        {
            child.paths = 0;
            child.next = 0;
            child.types = 0;
            for (std::uint64_t& having : myRootBlocks[child.key / 64].having)
            {
                having &= ~(std::uint64_t(1) << (child.key % 64));
            }
        }
    }

    std::vector<SubsumptionIndex::Entry>::iterator
    SubsumptionIndex::find(std::vector<Entry>& data, const PClause& pclause)
    {
        // from the end: recently added clauses are removed most often
        std::vector<Entry>::iterator entry = data.end();
        do
        {
            Assert(entry != data.begin(),
                    "SubsumptionIndex: the clause is not there");
            --entry;
        }
        while (entry->clause != pclause);
        return entry;
    }

    std::size_t
    SubsumptionIndex::erase(std::vector<Entry>& data, const PClause& pclause)
    {
        const std::vector<Entry>::iterator entry = find(data, pclause);
        const std::size_t position = entry->position;
        data.erase(entry);
        return position;
    }

    std::size_t
    SubsumptionIndex::remove(const PClause& pclause)
    {
        const Clause::const_iterator begin = indexedBegin(pclause);
        if(begin == pclause->end())
        {
            return erase(myEmptyClauses, pclause);
        }
        Child& child = myRoot[begin->getKey()];
        const std::size_t position = remove(begin + 1, pclause->end(), *child.node, pclause);
        checkRootChild(child);
        return position;
    }

    std::size_t
    SubsumptionIndex::remove(Clause::const_iterator startPosition, 
            const Clause::const_iterator endPosition, Node& node, 
            const PClause& pclause)
    {
        startPosition += node.runSize;
        if(startPosition == endPosition)
        {
            return erase(node.data, pclause);
        }
        const std::vector<Child>::iterator child = node.find(startPosition->getKey());
        Assert((child != node.children.end()) && (child->key == startPosition->getKey()),
                "SubsumptionIndex: the clause is not there");
        const std::size_t position =
            remove(startPosition + 1, endPosition, *child->node, pclause);
        removeIfEmpty(node, child);
        return position;
    }

    void
    SubsumptionIndex::setPosition(const PClause& pclause, std::size_t position)
    {
        // (only used for clauses with a leading literal, see Active)
        Clause::const_iterator i = indexedBegin(pclause);
        Node* node = myRoot[i->getKey()].node;
        for (++i; (i += node->runSize) != pclause->end(); ++i)
        {
            node = node->find(i->getKey())->node;
        }
        find(node->data, pclause)->position = static_cast<std::uint32_t>(position);
    }

    // Returns true if looking up each of the remaining literals among
    // `children` sorted children is cheaper than scanning the children.
    static inline bool
    lookupIsCheaper(size_t literals, size_t children)
    {
        size_t lookupCost = 1;
        for (size_t n = children; n; n >>= 1)
            ++lookupCost;
        return literals * lookupCost < children;
    }

    template<typename Test>
    clauseid_t
    SubsumptionIndex::forwardWalk(Clause::const_iterator startPosition,
            const Clause::const_iterator endPosition,
            const Node& node, const Test& test)
    {
        if(node.runSize)
        {
            // all literals of the run must be in the clause
            for (const Literal& literal : node.run())
            {
                const std::uint32_t key = literal.getKey();
                while ((startPosition != endPosition) && (startPosition->getKey() > key))
                {
                    ++startPosition;
                }
                if((startPosition == endPosition) || (startPosition->getKey() != key))
                {
                    return 0;
                }
                ++startPosition;
            }
        }
        if(!node.data.empty())
        {
            const clauseid_t tmpResult = test(node.data);
            if(tmpResult)
            {
                return tmpResult;
            }
        }
        if((startPosition == endPosition) || node.children.empty())
            return 0;

        const Child* const first = node.children.data();
        const Child* child = first + node.children.size();
        // Both ways below visit the same children in the same order: from
        // the greatest literal of the clause to the least one.
        if(lookupIsCheaper(endPosition - startPosition, node.children.size()))
        {
            for( ; startPosition != endPosition; ++startPosition)
            {
                const std::uint32_t key = startPosition->getKey();
                // everything from child on is greater than key
                child = std::lower_bound(first, child, key,
                        [](const Child& c, std::uint32_t k) { return c.key < k; });
                if((child != node.children.data() + node.children.size())
                        && (child->key == key))
                {
                    const clauseid_t tmpResult = forwardWalk(
                            startPosition+1, endPosition, *child->node, test);
                    if(tmpResult)
                    {
                        return tmpResult;
                    }
                }
            }
            return 0;
        }

        std::uint32_t key = startPosition->getKey();
        while (child != first)
        {
            --child;
            while (child->key < key)
            {
                if(++startPosition == endPosition)
                {
                    return 0;
                }
                key = startPosition->getKey();
            }
            if(child->key == key)
            {
                const clauseid_t tmpResult = forwardWalk(
                        startPosition+1, endPosition, *child->node, test);
                if(tmpResult)
                {
                    return tmpResult;
                }
            }
        }
        return 0;
    }

    template<typename Test>
    clauseid_t
    SubsumptionIndex::forwardWalk(Clause::const_iterator startPosition,
            const Clause::const_iterator endPosition, const Test& test) const
    {
        clauseid_t result = myEmptyClauses.empty() ? 0 : test(myEmptyClauses);
        for ( ; !result && (startPosition != endPosition); ++startPosition)
        {
            const std::uint32_t key = startPosition->getKey();
            if((key < myRoot.size()) && myRoot[key].types)
            {
                result = forwardWalk(startPosition + 1, endPosition,
                        *myRoot[key].node, test);
            }
        }
        return result;
    }

    clauseid_t
    SubsumptionIndex::forwardSubsumes(const LiteralRange& clause) const
    {
                       TRACE(forwardsubsumptionModule, {
                       std::cerr << "Forward subsumption\n Index:" ;
                       this->dump(std::cerr);
                       std::cerr << std::endl;
                       std::cerr << "Clause:" ;
                       clause.dump(std::cerr);
                       std::cerr << std::endl;
                       });
        const Clause::const_iterator begin = clause.begin();
        const Clause::const_iterator end = clause.end();

        const Attribute attribute = clause.getLeadingLiteral().getAttribute();
        if(attribute.getType() != Attribute::step_next)
        {
            // initial clause can be subsumed either by universal or by
            // initial clause; universal clause by universal clause
            // only; step_now clause by step_now clause only
            const ForwardQuery query = { clause, 0, typesEqualTo(attribute)
                | ((attribute.getType() == Attribute::initial)
                        ? typesEqualTo(universal_attr) : 0), 0 };
            return forwardWalk(begin, end,
                    [&query](const std::vector<Entry>& data)
                    { return forwardTestData(data, query); });
        }
        // step_next clause can be subsumed by universal clauses (one
        // of its parts is) or step_next clauses, and, in loop
        // search mode, by step_now clauses (step clauses with an
        // empty step_next part) whose literals occur in the
        // step_now part. backwardTestData deletes step_next
        // clauses in this case, so forward subsumption must detect
        // it too: otherwise a deleted clause can be generated and
        // admitted again. (In normal mode step_now_attr equals
        // universal_attr.)
        const Clause::const_iterator i = nextEnd(clause);
        const std::uint32_t universal = typesEqualTo(universal_attr);
        const ForwardQuery query = { clause,
            signatureOf(LiteralRange(begin, i)), universal,
            (typeBit(Attribute::step_next) | typeBit(Attribute::step_now)) & ~universal };
        const auto test = [&query](const std::vector<Entry>& data)
        {
            return forwardTestData(data, query);
        };
        const clauseid_t tmpRes = forwardWalk(begin, i, test);
        return tmpRes ? tmpRes : forwardWalk(i, end, test);
    }

    clauseid_t
    SubsumptionIndex::universalSubsumesStepNow(const LiteralRange& clause) const
    {
        return universalSubsumes(nextEnd(clause), clause.end());
    }

    clauseid_t
    SubsumptionIndex::universalSubsumesStepNext(const LiteralRange& clause) const
    {
        return universalSubsumes(clause.begin(), nextEnd(clause));
    }

    clauseid_t
    SubsumptionIndex::universalSubsumes(Clause::const_iterator startPosition,
            const Clause::const_iterator endPosition, PClause* found) const
    {
        if(startPosition == endPosition)
            return 0; // this part is empty

        // All literals of a universal or step_now clause are on its path,
        // so reaching its node is enough. A step_next clause is indexed by
        // one of its parts only and does not count here.
        // Types are compared directly: equality of attributes depends on
        // the operation mode.
        const auto test = [found](const std::vector<Entry>& data) -> clauseid_t
        {
            for (const Entry& entry : data)
            {
                if((entry.type == Attribute::universal) ||
                        (entry.type == Attribute::step_now))
                {
                    if (found)
                    {
                        *found = entry.clause;
                    }
                    return entry.clause->getId();
                }
            }
            return 0;
        };
        return forwardWalk(startPosition, endPosition, test);
    }

    const SubsumptionIndex::BackwardSubsumptionList&
    SubsumptionIndex::backwardSubsumes(const PClause& pclause) 
    {
                       TRACE(backwardsubsumptionModule, {
                       std::cerr << "Backward subsumption\n Index:" ;
                       this->dump(std::cerr);
                       std::cerr << std::endl;
                       std::cerr << "PClause:" ;
                       pclause->dump(std::cerr);
                       std::cerr << std::endl;
                       });
        myBackwardSubsumptionList.clear();
        const Clause::const_iterator begin = indexedBegin(pclause);
        const std::uint32_t key = begin->getKey();
        if(key >= myRoot.size())
        {
            return myBackwardSubsumptionList;
        }
        const Attribute attribute = pclause->getLeadingLiteral().getAttribute();
        const Attribute::AttributeType type = attribute.getType();
        // An initial clause can subsume initial clauses only, a
        // universal one any kind of clause: but step clauses are
        // left alone (one of their parts is not in the index). A
        // step_now clause can subsume step_now and step_next
        // clauses, a step_next clause step_next clauses.
        std::uint32_t types = typesEqualTo(attribute);
        if((attribute == step_now_attr) && (attribute != universal_attr))
        {
            types |= typeBit(Attribute::step_next);
        }
        const BackwardQuery query = { pclause, pclause->end(),
            (type == Attribute::step_next)
                ? signatureOf(LiteralRange(pclause->begin(), nextEnd(*pclause))) : 0,
            types };
        const Signature needed = signatureOf(LiteralRange(begin, query.end));

        // As below for the other nodes, but with the help of myRootBlocks:
        // the children from key on such that their paths may have all of
        // the needed literals
        std::uint64_t mask = ~std::uint64_t(0) << (key % 64);
        for (std::size_t b = key / 64; b < myRootBlocks.size(); ++b)
        {
            for (Signature rest = needed; rest && mask; rest &= rest - 1)
            {
                mask &= myRootBlocks[b].having[std::countr_zero(rest)];
            }
            for ( ; mask; mask &= mask - 1)
            {
                Child& child = myRoot[64 * b + std::countr_zero(mask)];
                if(query.mayHaveSubsumed(child, needed))
                {
                    if(child.key == key)
                    {
                        backwardSubsumes(begin + 1,
                                signatureOf(LiteralRange(begin + 1, query.end)),
                                *child.node, query);
                    }
                    else
                    {
                        backwardSubsumes(begin, needed, *child.node, query);
                    }
                    checkRootChild(child);
                }
            }
            mask = ~std::uint64_t(0);
        }
        return myBackwardSubsumptionList;
    }

    void
    SubsumptionIndex::backwardSubsumes(Clause::const_iterator startPosition,
            Signature needed, Node& node, const BackwardQuery& query) 
    {
        if((startPosition != query.end) && node.runSize)
        {
            const Clause::const_iterator oldPosition = startPosition;
            for (const Literal& literal : node.run())
            {
                const std::uint32_t key = literal.getKey();
                if(key < startPosition->getKey())
                {
                    return; // *startPosition cannot come any more
                }
                if((key == startPosition->getKey()) && (++startPosition == query.end))
                {
                    break;
                }
            }
            if(startPosition != oldPosition)
            {
                needed = signatureOf(LiteralRange(startPosition, query.end));
            }
        }

        if(startPosition == query.end)
        // A-ha: end of pclause riched: it might subsume any/all of the
        // clauses under this node (including those in data)
        {
            if(!node.data.empty())
            {
                backwardTestData(node.data, query);
            }
            for(std::vector<Child>::iterator i = node.children.begin();
                    i != node.children.end(); )
            {
                if(!query.mayHaveSubsumed(*i, 0))
                {
                    ++i;
                    continue;
                }
                backwardSubsumes(startPosition, 0, *i->node, query);
                // all clauses under the node may be deleted now. Then, there
                // is no reason to keep this link (in some rare cases it
                // causes a major time consuming problem)
                i = removeIfEmpty(node, i);
            }
            return;
        }

        // pclause is not read untill end, there are nodes under this,
        // we have to check only those clause whose literal under 
        // observation is greater than or equal to the literal in
        // *startPosition
        const std::uint32_t key = startPosition->getKey();
        std::vector<Child>::iterator i = node.find(key);
        if((i != node.children.end()) && (i->key == key))
        {
            if(!query.mayHaveSubsumed(*i, needed))
            {
                ++i;
            }
            else
            {
                backwardSubsumes(startPosition + 1,
                        signatureOf(LiteralRange(startPosition + 1, query.end)), *i->node, query);
                i = removeIfEmpty(node, i);
            }
        }
        // (no clause with the negation of *startPosition, which may come
        // next, can be subsumed; its paths do not have *startPosition.)

        // check all the rest: subtrees but with the same value of 
        // startPosition.
        while (i != node.children.end())
        {
            if(!query.mayHaveSubsumed(*i, needed))
            {
                ++i;
                continue;
            }
            backwardSubsumes(startPosition, needed, *i->node, query);
            i = removeIfEmpty(node, i);
        }
    }

    clauseid_t
    SubsumptionIndex::forwardTestData(const std::vector<Entry>& data,
            const ForwardQuery& query)
    {
        for (const Entry& entry : data)
        {
            if(entry.next & ~query.next)
            {
                continue; // a step_next literal that the clause does not have
            }
            const std::uint32_t type = typeBit(entry.type);
            if((query.types & type) || ((query.typesToTest & type)
                        && isSubset(*entry.clause, query.clause)))
            {
                return entry.clause->getId();
            }
        }
        return 0;
    }

    void
    SubsumptionIndex::backwardTestData(std::vector<Entry>& data,
            const BackwardQuery& query) 
    {
        std::size_t kept = 0;
        for (std::size_t i = 0; i < data.size(); ++i)
        {
            // the literals of a clause without step_next ones are all on
            // its path, those of a step_next clause are not
            const bool subsumed = !(query.next & ~data[i].next)
                && (query.types & typeBit(data[i].type))
                && ((data[i].type != Attribute::step_next)
                    || isSubset(*query.clause, *data[i].clause));
            if(subsumed)
            {
                        TRACE(backwardsubsumptionModule, { 
                            std::cerr  << std::endl << "collecting ";
                            data[i].clause->dump(std::cerr);
                            std::cerr << std::endl;
                            });
                myBackwardSubsumptionList.push_back(
                        Subsumed{std::move(data[i].clause), data[i].position});
            }
            else
            {
                if(kept != i)
                {
                    data[kept] = std::move(data[i]);
                }
                ++kept;
            }
        }
        data.resize(kept);
    }

    std::ostream&
    SubsumptionIndex::dump(std::ostream& os) const
    {
        for (const Child& child : myRoot)
        {
            if(child.types)
            {
                os << "( " << ((child.key & 1) ? "-" : "+");
                Proposition(symid_t(child.key >> 1)).dump(os);
                os << " )";
                child.node->dump(os, 1);
            }
        }
        return os;
    }

    std::ostream& // I do not want to have extra files...
    SubsumptionIndex::Node::dump(std::ostream& os, 
            const int alignment) const
    {
        for (const Literal& literal : run())
        {
            literal.dump(os);
        }
        if (!data.empty())
        {
            os << "--->";
            for (const Entry& entry : data)
            {
                entry.clause->dump(os);
                os << " ";
            }
        }
        os << std::endl;

        for (const Child& child : children)
        {
            os << std::string(alignment, ' ') << "( " << ((child.key & 1) ? "-" : "+");
            Proposition(symid_t(child.key >> 1)).dump(os);
            os << " )";
            child.node->dump(os, alignment+1);
        }
        return os;
    }
} // namespace PropositionalProver
