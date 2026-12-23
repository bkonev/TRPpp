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
#ifndef __CLASSICALRULE_H__
#define __CLASSICALRULE_H__

#include "temporalrule.h"
#include "proof/log.h"

namespace TemporalProver
{
    template<typename ClauseSet>
    class ClassicalRule : public TemporalRule<ClauseSet>
    {
    public:
        typedef typename ClauseSet::Literal Literal;
        typedef typename ClauseSet::EClause EClause;
        typedef typename ClauseSet::Provenance Provenance;
        // the augmentation literal w_l of the eventuality literal l
        static Literal
        waitingLiteral(const Literal& l)
        {
            return TemporalRule<ClauseSet>::makeLiteral(l);
        }
        // changes the given ClauseSet as needed before temporal resolution
        // steps start: augmentation, and for LoopConclusion::dfk the
        // replacement of the eventuality clauses by sometime(not w_l)
        static void 
        preprocess(ClauseSet&, LoopConclusion);

        // Given a loop (as a range of clauses C, i.e. the loop is the
        // disjunction of the cubes not C) for the eventuality clause
        // D or sometime l, puts the temporal resolvents into ClauseSet.
        // LoopConclusion::single (the default) adds, for each C, the
        // universal clause not w_l or l or C ("tres 1"), which gives the
        // pair below back by resolution with the augmentation clauses
        // (doc/pdr/TRP_PDR_hybrid_proofs.tex, Section 6).
        // LoopConclusion::pair adds instead the universal clause
        // C or l or D ("tres U") and the step clause
        // not w_l or next(C or l) ("tres S"), the original rule.
        // LoopConclusion::both adds all three. LoopConclusion::dfk (after
        // the dfk preprocessing, so the eventuality is not w_l and the
        // loop is one in which w_l stays true) adds the universal clause
        // C ("tres D").
        template<typename IN>
            static void 
            generateResolvents(IN, IN, const EClause&, ClauseSet&,
                    LoopConclusion);
    private:
        // this name is kept for easier reference to the original paper
        // of M.Fisher
        static void
        augment(ClauseSet&);
    };

    // IMPLEMENTATION
    template<typename ClauseSet>
    inline void
    ClassicalRule<ClauseSet>::augment(ClauseSet& clauseSet)
    {
        // making a list of eventuality literals
        std::vector<Literal> eventualities;
        for (typename ClauseSet::const_e_iterator i = clauseSet.eventuality_begin();
                i != clauseSet.eventuality_end();
                ++i)
            eventualities.push_back(i->getEventuality());
        std::sort(eventualities.begin(), eventualities.end(), Literal::byKey);
        typename std::vector<Literal>::iterator newEventualitiesEnd =
            std::unique(eventualities.begin(), eventualities.end());

        // for each eventuality LITERAL we generate a step clause and
        // put it into the clauseSet
        for (typename std::vector<Literal>::const_iterator i = eventualities.begin();
                i != newEventualitiesEnd; ++i)
        {
            Literal wl = TemporalRule<ClauseSet>::makeLiteral(*i);
            typename ClauseSet::LiteralList nowList, nextList; // making empty 
                                                               // lists

            if (Proofs::Log::current)
            {
                Proofs::Log::current->waiting(Proofs::toLit(wl), Proofs::toLit(*i));
            }

            Literal notwl = wl; // negation of wl
            notwl.negate();

            nowList.push_back(notwl);
            nextList.push_back(*i);
            nextList.push_back(wl);
            // creating a step clause
            typename ClauseSet::SClause stepClause = ClauseSet::make_sclause(nowList, nextList, Provenance::augmentStep);
            // putting it into the clause set
            clauseSet.push_back(stepClause);
        }

        // for each eventuality CLAUSE we generate a universal clause
        // and put it into teh clauseSet
        for (typename ClauseSet::const_e_iterator i = clauseSet.eventuality_begin();
                i != clauseSet.eventuality_end();
                ++i)
        {
            // getting the eventuality literal
            Literal eventualityLiteral = i->getEventuality();
            // creating a new literal  (note that makeLiteral returns
            // the same literal for the same name --> the same as when
            // we process eventuality literals above)
            Literal wl = TemporalRule<ClauseSet>::makeLiteral(eventualityLiteral);
            typename ClauseSet::LiteralList list(i->present_begin(), i->present_end());
            // creating a universal clause
            list.push_back(eventualityLiteral);
            list.push_back(wl);
            typename ClauseSet::UClause universalClause = ClauseSet::make_uclause(list,
                    Provenance(Provenance::augmentUniversal, i->getId()));
            // putting it into the clause set
            clauseSet.push_back(universalClause);
        }
    }

    // returns true if anything was generated
    template<typename ClauseSet>
        template<typename IN>
            void
            ClassicalRule<ClauseSet>::generateResolvents(IN loopBegin, IN
                    loopEnd, const EClause& eventualityClause,
                    ClauseSet& clauseSet, LoopConclusion conclusion)
            {
                // for the proof (--proof): the number of the loop
                clauseid_t loop = 0;
                if (Proofs::Log::current)
                {
                    loop = Proofs::Log::current->lastLoop();
                    Proofs::Log::current->useLastLoop(eventualityClause.getId());
                }
                clauseid_t member = 0;
                if(conclusion == LoopConclusion::dfk)
                {
                    // C for every loop clause; a loop in true gives the
                    // empty clause
                    if(loopBegin == loopEnd)
                    {
                        clauseSet.push_back(ClauseSet::make_uclause(typename ClauseSet::LiteralList(),
                                    Provenance(Provenance::loopDfk, loop, member)));
                    }
                    for(IN i = loopBegin; i != loopEnd; ++i, ++member)
                    {
                        typename ClauseSet::LiteralList loopLiterals(i->begin(), i->end());
                        clauseSet.push_back(ClauseSet::make_uclause(loopLiterals,
                                    Provenance(Provenance::loopDfk, loop, member)));
                    }
                    return;
                }
                const bool pair = (conclusion == LoopConclusion::pair
                        || conclusion == LoopConclusion::both);
                const bool single = (conclusion == LoopConclusion::single
                        || conclusion == LoopConclusion::both);
                // definitions:
                typedef typename ClauseSet::LiteralList LiteralList;
    
                Literal eventualityLiteral = eventualityClause.getEventuality();
    
                LiteralList
                    eventualityClauseList(eventualityClause.present_begin(),
                            eventualityClause.present_end());
                // here we have two options:
                // ether the loop consists of an empty list (loop in true)
                // or there are some clauses
                Literal notWLiteral = TemporalRule<ClauseSet>::makeLiteral(eventualityLiteral);
                notWLiteral.negate();

                LiteralList tmpList; // empty list
                tmpList.push_back(notWLiteral);
                // First alternative:
                if(loopBegin == loopEnd)
                {
                    if(single)
                    {
                        // not w_l or l
                        LiteralList singleList(tmpList);
                        singleList.push_back(eventualityLiteral);
                        clauseSet.push_back(ClauseSet::make_uclause(singleList,
                                    Provenance(Provenance::loopSingle, loop, member)));
                    }
                    if(!pair)
                    {
                        return;
                    }
                    // generate two clauses
                    // a step clause
                    LiteralList tmpList2;
                    tmpList2.push_back(eventualityLiteral);
                    typename ClauseSet::SClause stepClause = ClauseSet::make_sclause(tmpList, tmpList2,
                            Provenance(Provenance::loopStep, loop, member));
                    // putting into the clause set
                    clauseSet.push_back(stepClause);
                    // a universal clause
                    eventualityClauseList.push_back(eventualityLiteral);
                    typename ClauseSet::UClause universalClause = ClauseSet::make_uclause(eventualityClauseList,
                            Provenance(Provenance::loopUniversalConclusion, loop, member));
                    // putting into the clause set
                    clauseSet.push_back(universalClause);
                }
                else
                {
                    for(IN i = loopBegin;
                            i != loopEnd;
                            ++i, ++member)
                    {
                        LiteralList loopLiterals(i->begin(), i->end());
                        if(single)
                        {
                            // not w_l or l or C
                            LiteralList singleList(loopLiterals);
                            singleList.push_back(eventualityLiteral);
                            singleList.push_back(notWLiteral);
                            clauseSet.push_back(ClauseSet::make_uclause(singleList,
                                    Provenance(Provenance::loopSingle, loop, member)));
                        }
                        if(!pair)
                        {
                            continue;
                        }
                        // generating a step clause
                        loopLiterals.push_back(eventualityLiteral);
                        typename ClauseSet::SClause stepClause =
                            ClauseSet::make_sclause(tmpList, loopLiterals,
                                    Provenance(Provenance::loopStep, loop, member));
                        // putting into the clause set
                        clauseSet.push_back(stepClause);
                        // generating a universal clause
                        std::copy(eventualityClauseList.begin(), 
                                eventualityClauseList.end(),
                                  back_inserter(loopLiterals));
                        typename ClauseSet::UClause universalClause =
                            ClauseSet::make_uclause(loopLiterals,
                                    Provenance(Provenance::loopUniversalConclusion, loop, member));
                        // putting into the clause set
                        clauseSet.push_back(universalClause);
                    }
                }
            }
    template<typename ClauseSet>
    inline void
    ClassicalRule<ClauseSet>::preprocess(ClauseSet& clauseSet,
            LoopConclusion conclusion)
    {
        augment(clauseSet);
        if(conclusion != LoopConclusion::dfk)
        {
            return;
        }
        // Degtyarev, Fisher and Konev (TABLEAUX 2002), Theorem 1: with
        // the augmentation clauses, every eventuality clause D or
        // sometime(l) can be replaced by the unconditional sometime(not w_l).
        // Eventuality clauses with the same literal share w_l, so one
        // clause per literal is enough.
        std::vector<Literal> literals;
        for (typename ClauseSet::const_e_iterator i = clauseSet.eventuality_begin();
                i != clauseSet.eventuality_end(); ++i)
        {
            literals.push_back(i->getEventuality());
        }
        std::sort(literals.begin(), literals.end(), Literal::byKey);
        literals.erase(std::unique(literals.begin(), literals.end()), literals.end());
        while (clauseSet.eventuality_begin() != clauseSet.eventuality_end())
        {
            clauseSet.erase(clauseSet.eventuality_begin());
        }
        for (typename std::vector<Literal>::const_iterator i = literals.begin();
                i != literals.end(); ++i)
        {
            Literal notwl = TemporalRule<ClauseSet>::makeLiteral(*i);
            notwl.negate();
            clauseSet.push_back(ClauseSet::make_eclause(
                        typename ClauseSet::LiteralList(), notwl, Provenance::augmentEventuality));
        }
    }

} // namespace TemporalProver
#endif // __CLASSICALRULE_H__  
