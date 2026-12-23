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
#ifndef __ORDERING_H__
#define __ORDERING_H__
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "generic_builder.h"

// The ordering of the propositions (--ordering). Resolution is on the
// greatest literal of a clause, so the prover removes the propositions one
// after another, from the greatest, like Davis and Putnam's procedure; and
// as there, it matters much that those come first that take part in few
// inferences. Any ordering is complete.
// input: in the order of the input, the first is the least
// product: the greatest is the one whose removal would add the fewest
//     clauses: p * n - p - n, if it occurs p times positively and n times
//     negatively in the input; of equals, the one with fewer neighbours
//     (propositions that share a clause with it)
// degree: the one with the fewest neighbours; of equals, by the product
// What is still equal remains in the order of the input.
enum class Ordering { input, product, degree };

namespace Builders
{
    // Reads the input as numbers only, to choose the ordering
    class OrderingBuilder : public GenericBuilder
    {
    public:
        // the names, from the least proposition to the greatest
        std::vector<std::string>
        getOrder(Ordering ordering) const;

        virtual pbuilding_obj create_clause_list() const;
        virtual pbuilding_obj add_clause_to_list(const pbuilding_obj, const pbuilding_obj) const;
        virtual pbuilding_obj build_initial(const pbuilding_obj) const;
        virtual pbuilding_obj build_universal(const pbuilding_obj) const;
        virtual pbuilding_obj build_step(const pbuilding_obj, const pbuilding_obj) const;
        virtual pbuilding_obj build_sometime(const pbuilding_obj, const pbuilding_obj) const;
        virtual pbuilding_obj create_literal_list() const;
        virtual pbuilding_obj add_literal_to_list(const pbuilding_obj, const pbuilding_obj) const;
        virtual pbuilding_obj build_literal(const pbuilding_obj) const;
        virtual pbuilding_obj negate(const pbuilding_obj) const;
        virtual pbuilding_obj build_atom(const char*) const;

    private:
        // propositions are numbered in the order of the input; a literal
        // is 2 * p, or 2 * p + 1 if it is negative
        typedef std::vector<std::size_t> Literals;
        struct Object : public building_obj
        {
            Literals literals;
            virtual void
            dummy_function() { }
        };
        // (the functions of a builder are const)
        mutable std::vector<std::unique_ptr<Object>> myObjects;
        mutable std::unordered_map<std::string, std::size_t> myNumbers;
        mutable std::vector<std::string> myNames;
        mutable std::vector<Literals> myClauses;

        static Literals&
        literals(const pbuilding_obj o) { return static_cast<Object*>(o)->literals; }
        pbuilding_obj
        make() const;
        pbuilding_obj
        clause(const Literals& first, const Literals& second = Literals()) const;

        // how many neighbours each proposition has
        std::vector<double>
        degrees() const;
    };
} // namespace Builders
#endif // __ORDERING_H__
