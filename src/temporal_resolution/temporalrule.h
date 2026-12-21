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
#ifndef __TEMPORALRULE_H__
#define __TEMPORALRULE_H__

#include <map>
#include <string>
#include <utility>
#include "stl_tim/symbol.h"
#include "trim/trim.h"
#include "loop_search/loopsearch.h"
#include "getopt/options.h"
#include "waitingliteral.h"

  
// Note: functions of this class are deliberately not made virtual
// as for now I do not have any plans on having more than one rule 
// in one program.
// THIS IS NOT AN INTERFACE TO BE USED! (IT JUST SAYS WHICH FUNCTIONS
// A TEMPORAL RULE CLASS SHOULD IMPLEMENT (SEE E.G. ClassicalRule))
// and provides with a couple of useful functions
//
namespace TemporalProver
{
    template<typename ClauseSet>
    class TemporalRule
    {
    public:
        typedef typename ClauseSet::Literal Literal;
        typedef typename ClauseSet::EClause EClause;
        // changes the given ClauseSet as needed before temporal resolution
        // steps start (e.g., augmentation)
        //
        // To be defined in a derived class
        static void 
        preprocess(ClauseSet&, LoopConclusion);

        // given a loop (as a range and EClause, generates temporal 
        // resolvents and put them into ClauseSet; the last argument
        // says which ones (see ClassicalRule)
        //
        // To be defined in a derived class
        template<typename IN>
            static void 
            generateResolvents(IN, IN, const EClause&, ClauseSet&,
                    LoopConclusion);

    protected:
        // generates a new literal with the name generated from literal's name
        static typename ClauseSet::Literal
        makeLiteral(const Literal& literal);
    };

    // The waiting literal of an eventuality literal is a new proposition:
    // it must differ from every proposition of the input and from the
    // waiting literal of every other eventuality literal. Its name is
    // "w_<p>" or "w_not_<p>" when no symbol has that name yet, and that
    // name with a numeric suffix otherwise. (An input proposition may be
    // called w_p, and w_not_p is both the name for "not p" and for the
    // proposition not_p; reusing such a symbol identified two different
    // propositions and gave wrong "Unsatisfiable" answers.) Every symbol
    // of the input, including the names of an order file, exists before
    // the first call, and the choice is remembered, so later calls return
    // the same literal.
    template<typename ClauseSet>
    inline typename ClauseSet::Literal
    TemporalRule<ClauseSet>::makeLiteral(const Literal& literal)
    {
        return waitingLiteralOf<ClauseSet>(literal);
    }

} // namespace TemporalProver
#endif //  __TEMPORALRULE_H__
