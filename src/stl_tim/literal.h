/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Copyright (C) 2001-2011                               * */
/* *  Boris Konev                                           * */
/* *  The University of Liverpool                           * */
/* *                                                        * */
/* *  Copyright (C) 2012                                    * */
/* *  Viktor Schuppan                                       * */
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
#ifndef __LITERAL_H__
#define __LITERAL_H__

#include <cstdint>
#include <iostream>
#include "attribute.h"
#include "proposition.h"
#include "misc/assert.h"
namespace PropositionalProver
{
    // A literal is one 32-bit word. From the top:
    //   1 bit    is the attribute step_next?
    //   28 bits  the proposition
    //   1 bit    the sign, 0 for a positive literal
    //   2 bits   the attribute
    // Clauses are arrays of these, so three times as many fit into a cache
    // line as with a member for each part, and both orders of literals are
    // orders of integers: step_next is greater than any other attribute,
    // which is repeated in the top bit for this reason.
    class Literal
    {
    private:
        std::uint32_t myCode;

        static constexpr std::uint32_t nextBit = std::uint32_t(1) << 31;
        static constexpr std::uint32_t signBit = 4;
        static constexpr std::uint32_t attributeMask = 3;
        static constexpr int propositionShift = 3;

        static constexpr std::uint32_t
        encode(Attribute attribute)
        {
            return static_cast<std::uint32_t>(attribute.getType())
                | ((attribute.getType() == Attribute::step_next) ? nextBit : 0);
        }

    public:
        Literal (const Proposition& proposition = Proposition(symid_t(0)),
                 const bool sign = true, 
                 const Attribute& attribute = default_attr) 
        : myCode((proposition.getId() << propositionShift)
                | (sign ? 0 : signBit) | encode(attribute))
        {
            Assert(proposition.getId() < (nextBit >> propositionShift),
                    "Literal: too many propositions");
        }

        void negate()
        {
            myCode ^= signBit;
        }

        // requesting internals
        Proposition
        getProposition() const
        {
            return Proposition(symid_t((myCode & ~nextBit) >> propositionShift));
        }

        Attribute
        getAttribute() const
        {
            return Attribute(static_cast<Attribute::AttributeType>(myCode & attributeMask));
        }

        void 
        setAttribute(const Attribute& attribute)
        {
            myCode = (myCode & ~(nextBit | attributeMask)) | encode(attribute);
        }

        bool 
        getSign() const
        {
            return !(myCode & signBit);
        }

        bool 
        isPositive() const
        {
            return getSign();
        }

        // The proposition and the sign without the attribute, in the order
        // of the indexes (index_key_comparator): by proposition, a
        // positive literal before the negative one
        std::uint32_t
        getKey() const
        {
            return (myCode & ~nextBit) >> 2;
        }

        // The attribute, as far as it matters for the order (is it
        // step_next?), and then the proposition, without the sign: the
        // literals of a clause are sorted by this, from the greatest
        std::uint32_t
        getOrder() const
        {
            return myCode >> propositionShift;
        }
        
        bool 
        operator== (const Literal& literal) const
        {
            // equal words are equal literals in every mode
            return (myCode == literal.myCode)
                || ((getKey() == literal.getKey())
                    && (getAttribute() == literal.getAttribute()));
        }

        // note that sign does not participate in the order definition!
        bool
        operator< (const Literal& literal) const
        {
            return getOrder() < literal.getOrder();
        }

        // An order that tells a literal from its negation, for literals
        // with one attribute: equal ones are neighbours after sorting
        static bool
        byKey(const Literal& left, const Literal& right)
        {
            return left.getKey() < right.getKey();
        }

        // strict weak ordering to be used in std::sort of
        // SortedLiteralList
        struct greater_literal
        {
            bool
            operator()(Literal const & left, Literal const & right) const
            {
                return right < left;
            }
        };

        std::ostream& 
        dump(std::ostream& os) const
        {
            os << "( " << (getSign() ? "+" : "-") ;
            getProposition().dump(os);
            os << " : " << getAttribute() << " )";
            return os;
        }

        // Changes the attributes of literals as an AttributeTransformer does
        class Transformer
        {
        private:
            std::uint32_t myCodes[Attribute::attributeTypeSize];
        public:
            explicit Transformer(const AttributeTransformer& transformer)
            {
                for (int type = 0; type < Attribute::attributeTypeSize; ++type)
                {
                    myCodes[type] = encode(transformer(Attribute(
                                    static_cast<Attribute::AttributeType>(type))));
                }
            }

            Literal
            operator() (Literal literal) const
            {
                literal.myCode = (literal.myCode & ~(nextBit | attributeMask))
                    | myCodes[literal.myCode & attributeMask];
                return literal;
            }
        };
    }; //class Literal

    inline bool 
    areComplementary(const Literal& l, const Literal&m)
    {
        return ((l.getSign() != m.getSign()) 
             && areCompatible(l.getAttribute(), m.getAttribute()) 
             && (l.getProposition() == m.getProposition()));
    }
} // namespace PropositionalProver
#endif // __LITERAL_H__
