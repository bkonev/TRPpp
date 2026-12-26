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
#include "infer.h"
#include <algorithm>
#include "attribute.h"
#include "config.h"
#include "modules.h"
#include "misc/tracer.h"
#include "misc/assert.h"

namespace PropositionalProver
{
    ////////////////////////////////////////////////////////////////////
    //
    //                      INNER SUBSUMPTION                         //
    //
    // /////////////////////////////////////////////////////////////////
    void
    InnerSubsumption::start(const Resolvents& resolvents)
    {
        myResolvents = &resolvents;
        myRemoved.assign(resolvents.size(), false);
        myCandidates.clear();
        myTrie.clear();
        unsigned char most = 0;
        for (std::size_t i = 0; i < resolvents.size() && most < 2; ++i)
            most = std::max(most, resolvents.getParts(i));
        for (std::size_t i = 0; i < resolvents.size(); ++i)
        {
            if (resolvents.isMerged(i) || resolvents.getParts(i) < most)
            {
                const LiteralRange clause = resolvents[i];
                myCandidates.push_back(Candidate{signatureOf(clause),
                        static_cast<std::uint32_t>(clause.size()),
                        static_cast<std::uint32_t>(i)});
            }
        }
        if (myCandidates.size() > few)
            makeTrie();
    }

    void
    InnerSubsumption::makeTrie()
    {
        // the ranks
        for (const std::uint32_t key : myKeys)
            myRanks[key] = 0;
        myKeys.clear();
        for (const Candidate& c : myCandidates)
        {
            for (const Literal& literal : (*myResolvents)[c.resolvent])
            {
                const std::uint32_t key = literal.getKey();
                if (key >= myRanks.size())
                    myRanks.resize(2 * key + 1, 0);
                if (myRanks[key]++ == 0)
                    myKeys.push_back(key);
            }
        }
        std::sort(myKeys.begin(), myKeys.end(), [this](std::uint32_t a, std::uint32_t b)
                { return std::make_pair(myRanks[a], a) < std::make_pair(myRanks[b], b); });
        for (std::size_t r = 0; r < myKeys.size(); ++r)
            myRanks[myKeys[r]] = static_cast<std::uint32_t>(r + 1);
        myMarks.assign(myKeys.size() + 1, 0);

        // the paths, in lexicographic order
        myPaths.clear();
        myPathOf.clear();
        myOrder.clear();
        for (const Candidate& c : myCandidates)
        {
            const std::size_t begin = myPaths.size();
            for (const Literal& literal : (*myResolvents)[c.resolvent])
                myPaths.push_back(myRanks[literal.getKey()]);
            std::sort(myPaths.begin() + begin, myPaths.end());
            // (now and at the next moment)
            myPaths.erase(std::unique(myPaths.begin() + begin, myPaths.end()), myPaths.end());
            myOrder.push_back(static_cast<std::uint32_t>(myPathOf.size()));
            myPathOf.push_back(std::make_pair(static_cast<std::uint32_t>(begin),
                        static_cast<std::uint32_t>(myPaths.size())));
        }
        const std::uint32_t* const paths = myPaths.data();
        std::sort(myOrder.begin(), myOrder.end(), [this, paths](std::uint32_t a, std::uint32_t b)
                {
                    return std::lexicographical_compare(
                            paths + myPathOf[a].first, paths + myPathOf[a].second,
                            paths + myPathOf[b].first, paths + myPathOf[b].second);
                });

        // the nodes
        mySorted.clear();
        myOpen.clear();     // the nodes of the last path
        for (const std::uint32_t o : myOrder)
        {
            const std::uint32_t* p = paths + myPathOf[o].first;
            const std::uint32_t* const end = paths + myPathOf[o].second;
            std::size_t depth = 0;
            while (depth < myOpen.size() && p != end && myTrie[myOpen[depth]].literal == *p)
            {
                ++depth;
                ++p;
            }
            while (myOpen.size() > depth)
            {
                myTrie[myOpen.back()].skip = static_cast<std::uint32_t>(myTrie.size());
                myOpen.pop_back();
            }
            const std::uint32_t place = static_cast<std::uint32_t>(mySorted.size());
            for ( ; p != end; ++p)
            {
                myOpen.push_back(static_cast<std::uint32_t>(myTrie.size()));
                myTrie.push_back(Node{*p, 0, place, place});
            }
            mySorted.push_back(myCandidates[o]);
            myTrie[myOpen.back()].end = place + 1;
        }
        for (const std::uint32_t node : myOpen)
            myTrie[node].skip = static_cast<std::uint32_t>(myTrie.size());
        myCandidates.swap(mySorted);
    }

    inline bool
    InnerSubsumption::subsumes(const Candidate& c, std::size_t i, const LiteralRange& clause,
            Signature signature) const
    {
        return !(c.signature & ~signature)
            && c.size <= clause.size()
            && c.resolvent != i
            && !myRemoved[c.resolvent]
            && PropositionalProver::subsumes((*myResolvents)[c.resolvent], clause);
    }

    bool
    InnerSubsumption::isSubsumed(std::size_t i)
    {
        const LiteralRange clause = (*myResolvents)[i];
        const Signature signature = signatureOf(clause);
        if (myTrie.empty())
        {
            for (const Candidate& c : myCandidates)
            {
                if (subsumes(c, i, clause, signature))
                    return true;
            }
            return false;
        }
        const auto mark = [this, &clause](char value)
        {
            for (const Literal& literal : clause)
            {
                const std::uint32_t key = literal.getKey();
                if (key < myRanks.size())
                    myMarks[myRanks[key]] = value;
            }
            myMarks[0] = 0;
        };
        mark(1);
        bool result = false;
        for (std::size_t n = 0; n < myTrie.size() && !result; )
        {
            const Node& node = myTrie[n];
            if (!myMarks[node.literal])
            {
                n = node.skip;
                continue;
            }
            for (std::uint32_t c = node.begin; c != node.end && !result; ++c)
                result = subsumes(myCandidates[c], i, clause, signature);
            ++n;
        }
        mark(0);
        return result;
    }

    ////////////////////////////////////////////////////////////////////
    //
    //                         SUBSUMPTION                            //
    //
    // /////////////////////////////////////////////////////////////////
    //
    // The problem: attributes encode terms.
    // initial             <-->   0
    // universal, step_now <-->   X
    // step_next           <--> S(X)
    // Hence, universal(step_now) clause can subsume a clause of any
    // type. Even more, there are clauses consisting of step_now and
    // step_next literals, thus, there could be two cases: Universal
    // clause subsumes a step clause by X->S(X), or by X->X substitutions.
    //
    // Thus, if the attribute of the leading literal 
    // is universal, we should consider cases.
    //
    // RECALL: all attributes but step_now, step_next are incompatible,
    // step_now is always less than step_next.

    typedef LiteralRange::const_iterator CI;

    bool
    isSubset(const LiteralRange& c, const LiteralRange& d)
    {
        CI p = c.begin();
        const CI pend = c.end();
        CI q = d.begin(); 
        const CI qend = d.end(); 
        while (p != pend)
        {
            while ((q != qend) && (p->getOrder() < q->getOrder()))
            {
                ++q;
            }
            if ((q == qend) || !(*p == *q))
            {
                return false;
            }
            ++p;
            ++q;
        }
        return true;
    }

    // The same without attributes, for parts of clauses: every literal of a
    // range with one attribute has it in the range [q, qend), which has one
    // attribute too
    static bool
    isSubsetWithoutAttributes(const LiteralRange& c, CI q, const CI qend)
    {
        for (const Literal& p : c)
        {
            while ((q != qend) && (p.getProposition() < q->getProposition()))
            {
                ++q;
            }
            if ((q == qend) || (p.getKey() != q->getKey()))
            {
                return false;
            }
            ++q;
        }
        return true;
    }

    bool
    subsumes(const LiteralRange& c, const LiteralRange& d)
    {
        if (c.size() == 0)
        {
            return true; // the empty clause subsumes everything
        }
        if (c.size() > d.size()) 
        {
            return false; // c must be a subset, but it greater in size..
        }
        bool result;
        // functionality depends on the attribute types of C and D
        if (c.getLeadingLiteral().getAttribute() != universal_attr)
        {
            // simple cases: initial and step_next (and step_now in loop
            // search). comment: I do not understand, why I am comparing 
            // attribute types and not attributes. Seems that 
            // Universal does not subsume StepNow.... Check!
            result = (c.getType() == d.getType()) && isSubset(c, d);
        }
        // else Attribute of c is universal_attr (ie either of universal
        // and step_now in normal mode, universal in loopsearch)
        else if (d.getType() != Attribute::step_next)
        {
            result = isSubset(c, d); 
        }
        else
        {
            // C is universal(step_now), D is step_next: considering C once
            // as step_next, then as step_now
            CI now = d.begin();
            while ((now != d.end()) && (now->getAttribute().getType() == Attribute::step_next))
            {
                ++now;
            }
            result = isSubsetWithoutAttributes(c, d.begin(), now)
                || isSubsetWithoutAttributes(c, now, d.end());
        }
TRACE(subsumptionModule, {
std::cerr << "subsumption test for C= " ;
c.dump(std::cerr);
std::cerr << " D= ";
d.dump(std::cerr);
std::cerr << (result ? "returning true" : "returning false") << std::endl;
});
        return result;
    }

    ///////////////////////////////////////////////////////////////////////
    //
    //                        (Binary) RESOLUTION                        //
    //
    ///////////////////////////////////////////////////////////////////////

    Literal*
    resolveMaximals(const LiteralRange& c, const LiteralRange& d,
            Literal* result)
    {
TRACE(resolutionModule, {
   std::cerr << "(binary) resolve called with " << std::endl;
   std::cerr << "C = ";
   c.dump(std::cerr);
   std::cerr << std::endl;
   std::cerr << "D = ";
   d.dump(std::cerr);
   std::cerr << std::endl;
});
        const Attribute cLeading = c.getLeadingLiteral().getAttribute();
        const Attribute dLeading = d.getLeadingLiteral().getAttribute();
        if (!areCompatible(cLeading, dLeading))
        {
TRACE(resolutionModule, {
  std::cerr << "clauses cannot be resolved" << std::endl;
});
            return 0;
        }

        Assert(areComplementary(c.getLeadingLiteral(), d.getLeadingLiteral()),
                "resolveMaximals Called with wrong arguments");

        // AttributeTransformer models unification
        const Literal::Transformer cTransformer(AttributeTransformer(cLeading, dLeading));
        const Literal::Transformer dTransformer(AttributeTransformer(dLeading, cLeading));
        Literal* out = result;

        // the following code asumes that literals are ordered within
        // clauses. Resulting clause is ordered as well
        CI citer = c.begin() + 1; // first literals are maximal; we resolve on it
        CI diter = d.begin() + 1;
        const CI cend  = c.end();
        const CI dend  = d.end();
        while ((citer != cend) && (diter != dend))
        {
            const Literal cLiteral = cTransformer(*citer);
            const Literal dLiteral = dTransformer(*diter);
            if (cLiteral.getOrder() > dLiteral.getOrder())
            {
                *out++ = cLiteral;
                ++citer;
            }
            else if (cLiteral.getOrder() < dLiteral.getOrder())
            {
                *out++ = dLiteral;
                ++diter;
            }
            else
            {
                Assert(cLiteral.getAttribute() == dLiteral.getAttribute(),
                        "resolveMaximals: attributes of the resolvent");
                if (cLiteral.getSign() != dLiteral.getSign())
                {
                    return 0; // complementary: a tautology
                }
                *out++ = cLiteral; // (implicit) factor
                ++citer;
                ++diter;
            }
        }
        for ( ; citer != cend; ++citer)
        {
            *out++ = cTransformer(*citer);
        }
        for ( ; diter != dend; ++diter)
        {
            *out++ = dTransformer(*diter);
        }
        return out;
    }

    bool
    resolventIsRestOf(const LiteralRange& c, const LiteralRange& d)
    {
        const Attribute cLeading = c.getLeadingLiteral().getAttribute();
        const Attribute dLeading = d.getLeadingLiteral().getAttribute();
        if (!areCompatible(cLeading, dLeading))
        {
            return false;
        }
        // as in resolveMaximals: the attributes of the resolvent's literals
        const Literal::Transformer cTransformer(AttributeTransformer(cLeading, dLeading));
        const Literal::Transformer dTransformer(AttributeTransformer(dLeading, cLeading));
        CI diter = d.begin() + 1;
        for (CI citer = c.begin() + 1; citer != c.end(); ++citer)
        {
            const Literal cLiteral = cTransformer(*citer);
            while (true)
            {
                if (diter == d.end())
                {
                    return false;
                }
                const Literal dLiteral = dTransformer(*diter++);
                if (dLiteral.getOrder() > cLiteral.getOrder())
                {
                    continue;
                }
                if (!(dLiteral == cLiteral))
                {
                    return false;
                }
                break;
            }
        }
        return true;
    }

} //namespace PropositionalProver
