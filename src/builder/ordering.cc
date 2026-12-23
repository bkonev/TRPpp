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
#include "ordering.h"
#include <algorithm>
#include <numeric>

namespace Builders
{
    pbuilding_obj
    OrderingBuilder::make() const
    {
        myObjects.push_back(std::make_unique<Object>());
        return myObjects.back().get();
    }

    pbuilding_obj
    OrderingBuilder::clause(const Literals& first, const Literals& second) const
    {
        myClauses.push_back(first);
        myClauses.back().insert(myClauses.back().end(), second.begin(), second.end());
        myObjects.clear(); // what the clause was made of
        return make();
    }

    pbuilding_obj
    OrderingBuilder::create_clause_list() const { return make(); }

    // (the list itself may be gone, see clause(): it is not used)
    pbuilding_obj
    OrderingBuilder::add_clause_to_list(const pbuilding_obj, const pbuilding_obj clause) const { return clause; }

    pbuilding_obj
    OrderingBuilder::build_initial(const pbuilding_obj l) const { return clause(literals(l)); }

    pbuilding_obj
    OrderingBuilder::build_universal(const pbuilding_obj l) const { return clause(literals(l)); }

    pbuilding_obj
    OrderingBuilder::build_step(const pbuilding_obj now, const pbuilding_obj next) const
    { return clause(literals(now), literals(next)); }

    pbuilding_obj
    OrderingBuilder::build_sometime(const pbuilding_obj l, const pbuilding_obj eventuality) const
    { return clause(literals(l), literals(eventuality)); }

    pbuilding_obj
    OrderingBuilder::create_literal_list() const { return make(); }

    pbuilding_obj
    OrderingBuilder::add_literal_to_list(const pbuilding_obj list, const pbuilding_obj literal) const
    {
        literals(list).push_back(literals(literal).front());
        return list;
    }

    pbuilding_obj
    OrderingBuilder::build_literal(const pbuilding_obj atom) const { return atom; }

    pbuilding_obj
    OrderingBuilder::negate(const pbuilding_obj literal) const
    {
        literals(literal).front() ^= 1;
        return literal;
    }

    pbuilding_obj
    OrderingBuilder::build_atom(const char* name) const
    {
        const auto known = myNumbers.emplace(name, myNames.size());
        if (known.second)
        {
            myNames.push_back(name);
        }
        const pbuilding_obj atom = make();
        literals(atom).push_back(2 * known.first->second);
        return atom;
    }

    std::vector<double>
    OrderingBuilder::degrees() const
    {
        // A longer clause would make nearly everything a neighbour of
        // everything, and take time quadratic in its length
        const std::size_t longClause = 60;
        const std::size_t n = myNames.size();
        std::vector<std::vector<std::size_t>> occurrences(n); // the clauses
        for (std::size_t c = 0; c < myClauses.size(); ++c)
        {
            if (myClauses[c].size() < longClause)
            {
                for (std::size_t l : myClauses[c])
                {
                    occurrences[l / 2].push_back(c);
                }
            }
        }
        std::vector<double> result(n, 0.0);
        std::vector<std::size_t> seen(n, n); // for which p it was counted last
        for (std::size_t p = 0; p < n; ++p)
        {
            seen[p] = p;
            for (std::size_t c : occurrences[p])
            {
                for (std::size_t l : myClauses[c])
                {
                    if (seen[l / 2] != p)
                    {
                        seen[l / 2] = p;
                        ++result[p];
                    }
                }
            }
        }
        return result;
    }

    std::vector<std::string>
    OrderingBuilder::getOrder(Ordering ordering) const
    {
        const std::size_t n = myNames.size();
        std::vector<std::size_t> order(n);
        std::iota(order.begin(), order.end(), std::size_t(0));
        if (ordering != Ordering::input)
        {
            std::vector<double> count(2 * n, 0.0);
            for (const Literals& c : myClauses)
            {
                for (std::size_t l : c)
                {
                    ++count[l];
                }
            }
            std::vector<double> product(n);
            for (std::size_t p = 0; p < n; ++p)
            {
                product[p] = count[2 * p] * count[2 * p + 1] - count[2 * p] - count[2 * p + 1];
            }
            const std::vector<double> degree(degrees());
            // the greater the weight, the less the proposition
            const std::vector<double>& weight = ordering == Ordering::product ? product : degree;
            const std::vector<double>& tie = ordering == Ordering::product ? degree : product;
            std::stable_sort(order.begin(), order.end(), [&](std::size_t p, std::size_t q)
                    { return weight[p] != weight[q] ? weight[p] > weight[q] : tie[p] > tie[q]; });
        }
        std::vector<std::string> result;
        result.reserve(n);
        for (std::size_t p : order)
        {
            result.push_back(myNames[p]);
        }
        return result;
    }
} // namespace Builders
