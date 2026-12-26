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
#ifndef __STL_TIM_ADAPTOR_H__
#define __STL_TIM_ADAPTOR_H__

#include <string>
#include <iostream>
#include <utility>
#include <iterator>
#include "proof/log.h"
#include <vector>
#include "stl_tim/stl_tim.h"
#include "interrupthandler.h"
#include "misc/exception.h"
#include "misc/assert.h"
#include "config.h"
#include "getopt/options.h"

namespace Adaptors
{
    // I am not happy with the way how all this is written. 
    // Needed: take parts out of the class
    // make Adaptor an Adaptor Generator with policies
    // this will be possibly done after I will have the current version 
    // working
    //
    // definition
    class Adaptor : public PropositionalProver::ClauseSet
    {
    public:
        // public types
        typedef PropositionalProver::PClause internal_clause_rep;
        typedef ClauseSet internal_clause_collection_rep;
        // all adaptors _must provide_ the following types:
        //
        typedef PropositionalProver::Proposition Proposition;
        typedef PropositionalProver::Literal Literal;
        typedef PropositionalProver::LiteralList LiteralList;
        typedef PropositionalProver::Provenance Provenance;
        // const_clause_iterator iterates over internal representation of
        // clauses (internal_clause_rep*)
        typedef PropositionalProver::Clause::const_iterator clause_const_iterator;
        typedef PropositionalProver::Statistics InternalStatistics;
    private:
        // some internal data structures and functions:
        // recall that we keep clauses in some internal representation
        // Thus, we need selecting function objects to distinguish them
        struct IsUniversal;
        struct IsStep;
    public:
        // all adaptors _must define_ the following types:
        // IClause: I:(literal, literal,...)
        // UClause: U:(literal, literal,...)
        // SClause: S(literal, literal,..., next(literal, literal, ...))
        class IClause;
        class UClause;
        class SClause;
        // entities generation public interface:
        // these functions take LiteralList, not const LiteralList& for
        // purpose
        static inline IClause make_iclause(LiteralList ll, const Provenance& from = Provenance());
        static inline UClause make_uclause(LiteralList ll, const Provenance& from = Provenance());
        static inline SClause make_sclause(LiteralList ll1, LiteralList ll2, const Provenance& from = Provenance());

        // The clauses that a loop search iteration has derived with an empty
        // next part (P => next false), as universal clauses not P: the
        // next loop candidate. To be called before rollback().
        std::vector<UClause>
        getLoopCandidate() const;

        // saturate the set of clauses by step resolution.
        // returns a pair of booleans (to be replaced with something
        // more verbal): the first is true, if a contradiction was
        // derived, the second one is true, if some new information
        // was obtained.
        // shortener: for --shorten, or 0; not used in the loopSearch mode
        std::pair<bool, bool>
        saturate(const TRPPPOptions& options, PropositionalProver::Shortener* shortener = 0)
        {
            ClauseSet::Flags f;
            f.useFSR = options.isUseFSR();
            f.shortener = shortener;
            if(getMode() == loopSearch)
            {
                TRACE(resolutionModule, {
                std::cerr << "LOOPSEARCH MODE\n";
                });
                f.loopSearch = true;
            }
            else
            {
                TRACE(resolutionModule, {
                std::cerr << "NORMAL MODE\n";
                })
            }
            return ClauseSet::saturate(f);
        }

        // adding new clauses into the clause set
        inline void push_back(const IClause&);
        inline void push_back(const UClause&);
        inline void push_back(const SClause&);

        // to/from internal representation
        // to be used e.g. to copy one clause set into another
        typedef internal_clause_collection_rep::const_iterator const_internal_rep_iterator;

        const_internal_rep_iterator 
        begin() const
        {
            return internal_clause_collection_rep::begin();
        }

        const_internal_rep_iterator 
        end() const
        {
            return internal_clause_collection_rep::end();
        }

        inline void push_back(const internal_clause_rep& p);

        // modes of operation
    public:
        enum OperationMode {normal, loopSearch};
    private:
        static OperationMode ourMode;
    public:
        static void 
        setMode(OperationMode);

        static OperationMode 
        getMode() { return ourMode; }

        // useful operations..
        //  subsumption
        // Takes two sets (as ranges) of clauses of THE SAME TYPE
        // if for each clause from the second set there exists a clause
        // from the first subset that subsumes the clause, return true,
        // else return false
    public:
        template<typename _Iterator>
            static inline bool 
            subsumesOrEqual(const _Iterator firstBegin,  const _Iterator firstEnd, 
                            const _Iterator secondBegin, const _Iterator secondEnd);

        void
        getForLoop(const Adaptor& adaptor);

        bool
        notMaximal(clause_const_iterator begin, clause_const_iterator end);

        const InternalStatistics&
        getInternalStatistics() const;

        std::ostream& 
        dump(std::ostream& os) const;

        // C++ requires the folloing classes to be defined INSIDE the
        // class Adaptor. I put them in the end of class Adaptor declaration
        // in order to improve readability. No entities not declared above
        // should occure till the end of class Adaptor declaration.
    private:
        struct IsUniversal
        {
            bool
            operator() (const internal_clause_rep& clauseRep) const
            {
                if (clauseRep->size() == 0) 
                    return false; // it is initial
                PropositionalProver::Attribute tmpAttribute = clauseRep->getLeadingLiteral().getAttribute();
                if(tmpAttribute == PropositionalProver::universal_attr)
                    return true;
                else
                // in the normal mode we consider clauses whose leading 
                // literal is step_now as universal clauses
                // in the loopSearch mode, they are step clauses
                    if((getMode() == normal) && (tmpAttribute == PropositionalProver::step_now_attr))
                        return true;
                    else
                        return false;
            }
        };
        struct IsStep
        {
            bool
            operator() (const internal_clause_rep& clauseRep) const
            {
                if (clauseRep->size() == 0) 
                    return false; // it is initial
                PropositionalProver::Attribute tmpAttribute = clauseRep->getLeadingLiteral().getAttribute();
                if(tmpAttribute == PropositionalProver::step_next_attr)
                    return true;
                else
                // in the normal mode we consider clauses whose leading 
                // literal is step_now as universal clauses
                // in the loopSearch mode, they are step clauses
                    if((getMode() == loopSearch) && (tmpAttribute == PropositionalProver::step_now_attr))
                        return true;
                    else
                        return false;
            }
        };
    public:
        class IClause
        {
        private:
            internal_clause_rep myClause;
        public:
            typedef clause_const_iterator const_iterator;
            IClause(internal_clause_rep clause)
            : myClause(clause)
            { }
            const_iterator 
            begin() const
            {
                return (myClause->begin());
            }
            const_iterator 
            end() const
            {
                return (myClause->end());
            }
            const internal_clause_rep& 
            getInternalRep() const
            {
                return myClause;
            }

            std::string
            getInfo() const
            {
                return myClause->getInfo();
            }

            clauseid_t
            getId() const
            {
                return myClause->getId();
            }
        }; // class IClause
        class UClause
        {
        private:
            internal_clause_rep myClause;
        public:
            typedef clause_const_iterator const_iterator;
            UClause(internal_clause_rep clause)
            : myClause(clause)
            { }
            const_iterator 
            begin() const
            {
                return (myClause->begin());
            }
            const_iterator 
            end() const
            {
                return (myClause->end());
            }
            const internal_clause_rep&
            getInternalRep() const
            {
                return myClause;
            }
            std::string
            getInfo() const
            {
                return myClause->getInfo();
            }
            clauseid_t
            getId() const
            {
                return myClause->getId();
            }
        }; // class UClause
        class SClause
        {
        private:
            internal_clause_rep myClause;
        public:
            typedef clause_const_iterator const_present_iterator;
            typedef clause_const_iterator const_future_iterator;
            SClause(internal_clause_rep clause)
            : myClause(clause)
            { }
            const_present_iterator 
            present_begin() const;
            const_present_iterator 
            present_end() const;
    
            const_future_iterator 
            future_begin() const;
            const_present_iterator 
            future_end() const;

            const internal_clause_rep&
            getInternalRep() const
            {
                return myClause;
            }

            std::string
            getInfo() const
            {
                return myClause->getInfo();
            }

            clauseid_t
            getId() const
            {
                return myClause->getId();
            }
        }; // class SClause
    }; // class Adaptor


    // IMPLEMENTATION
    // Since these functions form a time-critical part of the program,
    // they all are inlined.
    //
    inline std::vector<Adaptor::UClause>
    Adaptor::getLoopCandidate() const
    {
        // as step_next-literals are always greater than step_now-ones, a
        // clause with a leading step_now literal has no step_next-literals.
        // getForLoop makes no such clause, so all of them are new.
        const std::vector<internal_clause_rep> clauses = get_first().getAddedStepNow();
        return std::vector<UClause>(clauses.begin(), clauses.end());
    }

    template<typename _Iterator>
        inline bool 
        Adaptor::subsumesOrEqual(const _Iterator firstBegin,  const _Iterator firstEnd, 
                            const _Iterator secondBegin, const _Iterator secondEnd)
        {
            const auto subsumed = [&](const internal_clause_rep& clause)
            {
                for (_Iterator first = firstBegin; first != firstEnd; ++first)
                {
                    if (PropositionalProver::clauseSubsumesOrEqual(
                            *first->getInternalRep(), *clause))
                    {
                        return true;
                    }
                }
                return false;
            };
            // The sets can have many thousands of clauses: then not every
            // clause is compared with every other one
            const std::size_t fewClauses = 8;
            PropositionalProver::SubsumptionIndex index;
            const bool useIndex = std::size_t(std::distance(firstBegin, firstEnd)) > fewClauses;
            if (useIndex)
            {
                for (_Iterator first = firstBegin; first != firstEnd; ++first)
                {
                    if (first->getInternalRep()->size() == 0)
                    {
                        return true; // the empty clause subsumes everything
                    }
                    index.insert(first->getInternalRep());
                }
            }
            for (_Iterator second = secondBegin; second != secondEnd; ++second)
            {
                // the time limit must be able to end this
                SignalHandling::processPending();
                const internal_clause_rep clause = second->getInternalRep();
                const bool found = useIndex
                    ? ((clause->size() != 0) && (index.forwardSubsumes(*clause) != 0))
                    : subsumed(clause);
                Assert(!useIndex || (std::distance(firstBegin, firstEnd) > 1000)
                        || (found == subsumed(clause)),
                        "subsumesOrEqual: the index and the comparison differ");
                if (!found)
                {
                    return false;
                }
            }
            return true;
        }

    inline void
    Adaptor::getForLoop(const Adaptor& adaptor)
    {
        // taking clauses needed for loop search
        LiteralList emptyLiteralList;
        IsUniversal isUniversal;
        IsStep isStep;
        // The active clauses only: when a saturation was stopped (see
        // Prover::saturateWithin), the passive ones are left for later
        const PropositionalProver::Active& active = adaptor.get_first();

        // A universal clause C also holds in the current state. A step
        // clause P => next D whose left-hand side P contradicts C (that
        // is, C subsumes not P) is redundant. Resolution only adds
        // literals to a left-hand side, so every clause derived from it
        // is redundant for the same reason, and a conclusion
        // P => next false already follows from C: it adds nothing to the
        // loop. Below, C is rewritten into true => next C, which cannot
        // delete such clauses, so they are tested against the universal
        // clauses of the main clause set, which loop search never changes.
        this->setCurrentState(adaptor);
        if (Proofs::Log::current)
        {
            Proofs::Log::current->newLoopClauses();
        }

        for(PropositionalProver::Active::const_iterator i = active.begin();
                i != active.end(); ++i)
        {
            if(isUniversal(*i))
            {
                // in this case we have to rewrite those clauses 
                // into next-flase step clauses
                //
                // Do I really need to make an sclause all the time,
                // or UClauses will be also OK?
                LiteralList literalList((*i)->begin(), (*i)->end());
                SClause tmpSClause =
                make_sclause(emptyLiteralList,
                   literalList, Provenance(Provenance::loopUniversal, (*i)->getId()));
                this->toFirst(tmpSClause.getInternalRep());
                if (Proofs::Log::current)
                {
                    Proofs::Log::current->loopUniversal(tmpSClause.getId(), (*i)->getId());
                }
            }
            if(isStep(*i) && !active.universalSubsumes(**i))
            {
                this->toFirst(*i);
            }
        }
    }
    inline bool
    Adaptor::notMaximal(clause_const_iterator begin, clause_const_iterator end)
    {
        for(clause_const_iterator i = begin;
                i != end;
                ++i)
        {
            if(!get_first().hasComplementary(*i))
                return true;
        }
        return false;
    }
    inline const Adaptor::InternalStatistics&
    Adaptor::getInternalStatistics() const
    {
        return internal_clause_collection_rep::getStatistics();
    }

    inline void
    Adaptor::push_back(const Adaptor::IClause& c)
    {
        // get the internal representation
        internal_clause_rep cp(c.getInternalRep());
        // put it into the collection
        this->push_back(cp);
    }

    inline void
    Adaptor::push_back(const UClause& c)
    {
        // get the internal representation
        internal_clause_rep cp(c.getInternalRep());
        // put it into the collection
        this->push_back(cp);
    }

    inline void
    Adaptor::push_back(const SClause& c)
    {
        // get the internal representation
        internal_clause_rep cp(c.getInternalRep());
        // put it into the collection
        this->push_back(cp);
    }

    // This function is a public interface to the internal clause
    // representation. Therefore, it should check whether the data
    // to be inserted is correct befoure actual insert.
    inline void
    Adaptor::push_back(const internal_clause_rep& cp)
    {
        // check whether the inserting clause is correct
        // (not a tautology)
        if(cp->isCorrect())
        {
            if (Proofs::Log::current && getMode() == normal)
            {
                Proofs::Log::current->add(cp);
            }
            this->internal_clause_collection_rep::push_back(cp);
        }
        // else, nothing to add..
    }

    inline Adaptor::IClause
    Adaptor::make_iclause(Adaptor::LiteralList ll, const Provenance& from)
    {
        typedef Adaptor::LiteralList::iterator llcit;
        llcit pend = ll.end();
        for (llcit p = ll.begin(); p != pend; ++p)
        {
            // assign correct 'initial' attribute to literals..
            p->setAttribute(PropositionalProver::initial_attr);
        }
        return Adaptor::IClause(Adaptor::make_clause(ll,from));
    }

    inline Adaptor::UClause
    Adaptor::make_uclause(Adaptor::LiteralList ll, const Provenance& from)
    {
        typedef Adaptor::LiteralList::iterator llcit;
        llcit pend = ll.end();
        for (llcit p = ll.begin(); p != pend; ++p)
        {
            // assign correct 'universal' attribute to literals..
            p->setAttribute(PropositionalProver::universal_attr);
        }
        return Adaptor::UClause(Adaptor::make_clause(ll,from));
    }

    inline Adaptor::SClause
    Adaptor::make_sclause(Adaptor::LiteralList ll1,
            Adaptor::LiteralList ll2, const Provenance& from)
    {
        typedef Adaptor::LiteralList::iterator llcit; 
        llcit pend = ll1.end();
        for (llcit p = ll1.begin(); p != pend; ++p)
        {
            // assign correct 'present' attribute to literals
            p->setAttribute(PropositionalProver::step_now_attr);
        }
        pend = ll2.end();
        for (llcit p = ll2.begin(); p != pend; ++p)
        {
            // assign correct 'future' attribute to literals
            p->setAttribute(PropositionalProver::step_next_attr);
        }
        std::copy(ll2.begin(), ll2.end(), std::back_inserter(ll1));
        return Adaptor::SClause(Adaptor::make_clause(ll1,from));
    }

} // namespace Adaptors
#endif // __STL_TIM_ADAPTOR_H__
