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
#ifndef __COMPOUND_CONTAINER_H__
#define __COMPOUND_CONTAINER_H__
#include <cstddef>
#include <iterator>

// Iterates over one range and then over another one. The iterators may be
// of different types; the values are those of the first (by value, since the
// first iterator may make its values on the fly).
template < typename _Iterator1, typename _Iterator2 >
    class compound_iterator 
    {
    public:
        typedef std::forward_iterator_tag            iterator_category;
        typedef std::ptrdiff_t                       difference_type;
        typedef typename _Iterator1::value_type      value_type;
        typedef value_type                           reference;
        typedef void                                 pointer;

        compound_iterator(_Iterator1 first, _Iterator1 firstEnd, _Iterator2 second)
        : myFirst(first), myFirstEnd(firstEnd), mySecond(second)
        { }

        bool 
        operator== (const compound_iterator& other) const
        {
            return (myFirst == other.myFirst) && (mySecond == other.mySecond);
        }

        bool 
        operator!= (const compound_iterator& other) const
        {
            return !operator==(other);
        }

        value_type 
        operator* () const
        {
            if (myFirst != myFirstEnd)
                return *myFirst;
            return *mySecond;
        }

        compound_iterator& 
        operator++()
        {
            if (myFirst != myFirstEnd)
                ++myFirst;
            else
                ++mySecond;
            return *this;
        }

    private: 
        _Iterator1 myFirst, myFirstEnd;
        _Iterator2 mySecond; // the beginning of the second range until the
                             // first one is finished
    };

// this is not a _real_ container, only some really needed members are
// implemented. If something will be needed, add. A am laizy, I know..
template < typename _First, typename _Second > 
   class compound_container
    {
    private:
        _First first;
        _Second second;
    public:
        typedef compound_iterator<typename _First::const_iterator, typename _Second::const_iterator> const_iterator;
        typedef typename const_iterator::value_type value_type;

        const_iterator
        begin() const
        {
            return const_iterator(first.begin(), first.end(), second.begin());
        }

        const_iterator
        end() const
        {
            return const_iterator(first.end(), first.end(), second.end());
        }

        void 
        toSecond(const value_type& __x) 
        {
            second.push_back(__x);
        }   

        void 
        toFirst(const value_type& __x)
        {
            first.push_back(__x);
        }

        void 
        push_back(const value_type& __x) 
        {
            // this is my choice
            toSecond(__x);
        }   

        // descendents of this type may wish to access to first and second
        // directly. 
    protected:
        _First&
        get_first()
        {
            return first;
        }

        const _First& 
        get_first() const
        {
            return first;
        }

        _Second& 
        get_second() 
        {
            return second;
        }

        const _Second& 
        get_second() const
        {
            return second;
        }
    }; // class compound_container
#endif // __COMPOUND_CONTAINER_H__
