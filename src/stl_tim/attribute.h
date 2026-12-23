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
#ifndef __ATTRIBUTE_H__
#define __ATTRIBUTE_H__
#include <iostream>
#include "misc/assert.h"

namespace PropositionalProver
{
    // Attribute models First-Order terms, namely the correspondence is:
    // initial       0
    // universal     X
    // step_now      X
    // step_next     s(X)
    //
    // Everything here is in the header, and all answers come from small
    // constant tables: attributes are compared in the inner loops of
    // subsumption and resolution.
    class Attribute
    {
    public:
        enum AttributeType {initial, universal, step_now, step_next};
        static const int attributeTypeSize = 4;

        // Which attributes are equal and which are compatible (unify)
        // depends on the operation mode.
        struct Relations
        {
            bool equal[attributeTypeSize][attributeTypeSize];
            bool compatible[attributeTypeSize][attributeTypeSize];
        };

    private:
        AttributeType myType;

        // the relations of the present mode, one bit for each pair
        static inline unsigned int ourEqual = 0;
        static inline unsigned int ourCompatible = 0;

        static constexpr unsigned int
        pair(AttributeType type1, AttributeType type2)
        {
            return static_cast<unsigned int>(type1) * attributeTypeSize
                + static_cast<unsigned int>(type2);
        }

        static constexpr unsigned int
        pack(const bool (&table)[attributeTypeSize][attributeTypeSize])
        {
            unsigned int bits = 0;
            for (int i = 0; i < attributeTypeSize; ++i)
            {
                for (int j = 0; j < attributeTypeSize; ++j)
                {
                    bits |= static_cast<unsigned int>(table[i][j])
                        << (i * attributeTypeSize + j);
                }
            }
            return bits;
        }

    public:
        constexpr Attribute(AttributeType type)
        : myType(type)
        { }

        static void
        setRelations(const Relations& relations)
        {
            ourEqual = pack(relations.equal);
            ourCompatible = pack(relations.compatible);
        }

        bool
        operator== (const Attribute& attribute) const
        {
            return (ourEqual >> pair(myType, attribute.myType)) & 1u;
        }

        bool
        operator!= (const Attribute& attribute) const
        {
            return !operator==(attribute);
        }

        constexpr AttributeType
        getType() const
        {
            return myType;
        }

        friend bool
        areCompatible(const Attribute& attribute1, const Attribute& attribute2)
        {
            return (ourCompatible >> pair(attribute1.myType, attribute2.myType)) & 1u;
        }
    };

    //input/output:
    extern std::ostream&
    operator<< (std::ostream&, const Attribute&);

    // constants declarations
    inline constexpr Attribute initial_attr(Attribute::initial);
    inline constexpr Attribute universal_attr(Attribute::universal);
    inline constexpr Attribute step_now_attr(Attribute::step_now);
    inline constexpr Attribute step_next_attr(Attribute::step_next);
    inline constexpr Attribute default_attr = initial_attr;

    // normal operation
    // In normal operation universal and step_now are not distinguishable
    //
    inline constexpr Attribute::Relations normalRelations =
    {
        {
        //   initial universal step_now  step_next
            {true   , false   , false   , false   }, // initial
            {false  , true    , true    , false   }, // universal
            {false  , true    , true    , false   }, // step_now
            {false  , false   , false   , true    }  // step_next
        },
        {
            {true   , true    , true    , false   }, // initial
            {true   , true    , true    , true    }, // universal
            {true   , true    , true    , true    }, // step_now
            {false  , true    , true    , true    }  // step_next
        }
    };

    // loop-search operation
    // in loop-search mode, there IS destinction between universal and
    // step_now
    inline constexpr Attribute::Relations loopSearchRelations =
    {
        {
        //   initial universal step_now  step_next
            {true   , false   , false   , false   }, // initial
            {false  , true    , false   , false   }, // universal
            {false  , false   , true    , false   }, // step_now
            {false  , false   , false   , true    }  // step_next
        },
        {
            {false  , false   , false   , false   }, // initial
            {false  , true    , false   , true    }, // universal
            {false  , false   , false   , false   }, // step_now
            {false  , true    , false   , true    }  // step_next
        }
    };

    // when we resolve clauses, we recompute attributes of the result..
    // AttributeTransformer models unification
    class AttributeTransformer
    {
    private:
        // the new type for each type of a literal
        Attribute::AttributeType myTypes[Attribute::attributeTypeSize];

    public:
        // Constructor.
        // The first argument is the Attribute of (the literal resolved
        // upon of) a clause to be transformed, the second is the
        // Attribute that determines how to transform. Thus, it may be
        // not commutative! The two must be compatible in normal mode.
        AttributeTransformer(const Attribute& own, const Attribute& other)
        {
            const bool next = (own.getType() == Attribute::step_next)
                || (other.getType() == Attribute::step_next);
            const bool initial = (own.getType() == Attribute::initial)
                || (other.getType() == Attribute::initial);
            Assert(!(next && initial), "AttributeTransformer: 0 and s(X)");
            if (next)
            {
                // X -> s(X) for a universal clause (all its literals are
                // step_now if own is); nothing changes in a step clause
                myTypes[Attribute::initial] = Attribute::initial; // not used
                myTypes[Attribute::universal] = Attribute::step_next;
                myTypes[Attribute::step_now] =
                    (own.getType() == Attribute::step_now)
                    ? Attribute::step_next : Attribute::step_now;
                myTypes[Attribute::step_next] = Attribute::step_next;
            }
            else
            {
                // X -> 0 if one of the clauses is initial, otherwise both
                // are universal
                for (Attribute::AttributeType& type : myTypes)
                {
                    type = initial ? Attribute::initial : Attribute::universal;
                }
            }
        }

        Attribute
        operator() (const Attribute& attribute) const
        {
            return Attribute(myTypes[attribute.getType()]);
        }
    };
} // namespace PropositionalProver
#endif // __ATTRIBUTE_H__
