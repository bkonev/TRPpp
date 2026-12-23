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
#include "attribute.h"
#include "config.h"
#include "modules.h"
#include "misc/tracer.h"
#include "misc/assert.h"

namespace PropositionalProver
{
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
