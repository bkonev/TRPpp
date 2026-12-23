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
#ifndef __TIMSTAT_H__
#define __TIMSTAT_H__

#include <iostream>

namespace PropositionalProver
{
    class Statistics
    {
    private:
        // (a run of a few hours makes more than 2^32 resolvents)
        unsigned long myNumberOfResolvents;
        unsigned long myNumberOfUniversalResolvents;
        unsigned long myNumberOfForwardSubsumptions;
        unsigned long myNumberOfBackwardSubsumptions;
        unsigned long myNumberOfIndividualSubsumptions;
        unsigned long myNumberOfFSRs;
    public:

        Statistics()
        : myNumberOfResolvents(0), myNumberOfUniversalResolvents(0), myNumberOfForwardSubsumptions(0), myNumberOfBackwardSubsumptions(0), myNumberOfIndividualSubsumptions(0), myNumberOfFSRs(0)
        { }

        void
        addResolvents(unsigned long number)
        {
            myNumberOfResolvents += number;
        }

        void
        addUniversalResolvents(unsigned long number)
        {
            myNumberOfUniversalResolvents += number;
        }

        void
        addForwardSubsumptions(unsigned long number)
        {
            myNumberOfForwardSubsumptions += number;
        }

        void
        addBackwardSubsumptions(unsigned long number)
        {
            myNumberOfBackwardSubsumptions += number;
        }

        void
        addIndividualSubsumptions(unsigned long number)
        {
            myNumberOfIndividualSubsumptions += number;
        }

        void
        addFSR(unsigned long number)
        {
            myNumberOfFSRs += number;
        }

        unsigned long
        getNumberOfResolvents() const
        { 
            return myNumberOfResolvents;
        }

        unsigned long
        getNumberOfUniversalResolvents() const
        { 
            return myNumberOfUniversalResolvents;
        }

        unsigned long
        getNumberOfForwardSubsumptions() const
        { 
            return myNumberOfForwardSubsumptions;
        }

        unsigned long
        getNumberOfBackwardSubsumptions() const
        { 
            return myNumberOfBackwardSubsumptions;
        }

        unsigned long
        getNumberOfIndividualSubsumptions() const
        { 
            return myNumberOfIndividualSubsumptions;
        }

        unsigned long
        getTotalNumberOfSubsumptions() const
        { 
            return getNumberOfForwardSubsumptions() + 
                getNumberOfBackwardSubsumptions() +
                getNumberOfIndividualSubsumptions();
        }

        unsigned long
        getNumberOfFSRs() const
        {
            return myNumberOfFSRs;
        }

    };
} // namespace PropositionalProver
std::ostream&
operator<< (std::ostream& os, const PropositionalProver::Statistics& stat);
#endif // __TIMSTAT_H__
