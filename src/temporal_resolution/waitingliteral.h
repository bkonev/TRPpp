/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  The waiting literal w_l of an eventuality literal l   * */
/* *                                                        * */
/* *  One place for its name: the temporal resolution rule  * */
/* *  makes it (augmentation), and loop search needs it for * */
/* *  --relevant-loops.                                     * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __WAITINGLITERAL_H__
#define __WAITINGLITERAL_H__

#include <map>
#include <string>
#include <utility>
#include "stl_tim/symbol.h"

namespace TemporalProver
{
    // The same literal for the same l, whenever it is called: the first
    // call chooses the name (w_p or w_not_p, with a number added if the
    // input already uses that name) and later calls return that choice.
    template<typename ClauseSet>
    inline typename ClauseSet::Literal
    waitingLiteralOf(const typename ClauseSet::Literal& literal)
    {
        typedef std::pair<symid_t, bool> Key;
        static std::map<Key, typename ClauseSet::Proposition> chosen;
        const Key key(literal.getProposition().getId(), literal.isPositive());
        typename std::map<Key, typename ClauseSet::Proposition>::const_iterator
            known = chosen.find(key);
        if (known != chosen.end())
        {
            return typename ClauseSet::Literal(known->second);
        }
        const std::string base = (literal.isPositive()? std::string("w_") :
                std::string("w_not_")) + literal.getProposition().getName();
        std::string newName = base;
        for (unsigned long k = 1;
                PropositionalProver::GenericSymbol::isKnown(newName); ++k)
        {
            newName = base + "_" + std::to_string(k);
        }
        const typename ClauseSet::Proposition proposition(newName);
        chosen.insert(std::make_pair(key, proposition));
        return typename ClauseSet::Literal(proposition);
    }
} // namespace TemporalProver
#endif // __WAITINGLITERAL_H__
