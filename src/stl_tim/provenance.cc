/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Where a clause comes from, as text                    * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#include "provenance.h"

namespace PropositionalProver
{
    std::vector<std::string> Provenance::ourNotes;

    clauseid_t
    Provenance::addNote(const std::string& text)
    {
        ourNotes.push_back(text);
        return ourNotes.size() - 1;
    }

    std::string
    Provenance::text() const
    {
        switch (rule)
        {
            case unknown:                   return "";
            case inputInitial:              return "I";
            case inputUniversal:            return "U";
            case inputStep:                 return "S";
            case inputEventuality:          return "E";
            case resolvent:                 return std::to_string(first) + "." + std::to_string(second);
            case loopEmpty:                 return "loop U";
            case loopUniversal:             return "loop S" + std::to_string(first);
            case loopCandidate:             return "loop S " + std::to_string(first);
            case augmentStep:               return "aug S";
            case augmentUniversal:          return "aug U";
            case augmentEventuality:        return "aug E";
            case loopSingle:                return "tres 1";
            case loopStep:                  return "tres S";
            case loopUniversalConclusion:   return "tres U";
            case loopDfk:                   return "tres D";
            case frame:                     return "frame";
            case relevance:                 return "relevance";
            case note:                      return ourNotes[first];
        }
        return "";
    }
} // namespace PropositionalProver
