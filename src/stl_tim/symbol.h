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
#ifndef __SYMBOL_H__
#define __SYMBOL_H__ 1

#include "misc/scalar.h"
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace PropositionalProver
{
    // A name with its number. The numbers are given in the order in which
    // the names occur, from 1 on, and are never given back. The table is
    // only for the main thread.
    class GenericSymbol 
    {
    private:
        typedef std::unordered_map< name_t, symid_t > name2id_t;
        typedef std::vector<name_t> id2name_t;
        static name2id_t name2id; //Map name to id
        static id2name_t id2name;  // the name of each id (none for id_none)
        static const symid_t id_none = 0;    // Non-existing symbol  

        symid_t       myId;    // Symbol id  
    public:
        // over all names, in the order of the ids
        typedef id2name_t::const_iterator const_iterator;

        //symbol from name
        GenericSymbol (const name_t& name)
        : myId(name2id.emplace(name, static_cast<symid_t>(id2name.size())).first->second)
        {
            if (myId == id2name.size())
            {
                id2name.push_back(name);
            }
        }
        // is there a symbol with this name already?
        static bool
        isKnown(const name_t& name)
        {
            return name2id.count(name) != 0;
        }
        // symbol with the specified id
        explicit GenericSymbol (const symid_t id = id_none) 
        : myId (id)
        { }
        const name_t& getName() const
        {
            return id2name[myId];
        }

        symid_t getId() const 
        {
            return myId;
        }
        static const_iterator 
        begin() 
        {
            return id2name.begin() + 1;
        }
        static const_iterator 
        end()
        {
            return id2name.end();
        }
    }; //class GenericSymbol
    extern std::ostream& operator<< (std::ostream& os, GenericSymbol s);
} //namespace PropositionalProver

#endif //__SYMBOL_H__
