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
#include <algorithm>
#include <functional>
#include "clauseset.h"

namespace PropositionalProver
{
    void
    Active::push_back(const PClause& pclause) 
    {
        mySubsumptionIndex.insert(pclause, myResolutionIndex.insert(pclause)); 
        ++myVersion;
        if (myRecording)
        {
            myChanges.push_back(Change{pclause, true, 0});
        }
    }

    void
    Active::startRecording()
    {
        Assert(!myRecording, "Active: already recording");
        myRecording = true;
#ifdef DEBUG
        myRecordedClauses = listClauses();
#endif // DEBUG
    }

    void
    Active::rollback()
    {
        Assert(myRecording, "Active: nothing was recorded");
        while (!myChanges.empty())
        {
            const Change& change = myChanges.back();
            if (change.added)
            {
                // what was added later has been removed already
                mySubsumptionIndex.remove(change.clause);
                myResolutionIndex.removeLast(change.clause);
            }
            else
            {
                mySubsumptionIndex.insert(change.clause, change.position);
                myResolutionIndex.restore(change.clause, change.position);
            }
            myChanges.pop_back();
        }
        myRecording = false;
        ++myVersion;
#ifdef DEBUG
        Assert(listClauses() == myRecordedClauses,
                "Active: rollback did not restore the clauses");
#endif // DEBUG
    }

    std::vector<PClause>
    Active::getAddedStepNow() const
    {
        Assert(myRecording, "Active: nothing was recorded");
        const auto isStepNow = [](const PClause& clause)
        {
            return clause->getLeadingLiteral().getAttribute().getType()
                == Attribute::step_now;
        };
        std::vector<PClause> result;
        std::vector<const Clause*> removed;
        for (const Change& change : myChanges)
        {
            if (!isStepNow(change.clause))
            {
                continue;
            }
            if (change.added)
            {
                result.push_back(change.clause);
            }
            else
            {
                removed.push_back(change.clause.get());
            }
        }
        // a clause never enters the active set twice (see stl_tim.h)
        std::sort(removed.begin(), removed.end(), std::less<const Clause*>());
        result.erase(std::remove_if(result.begin(), result.end(),
                    [&removed](const PClause& clause)
                    {
                        return std::binary_search(removed.begin(), removed.end(),
                                clause.get(), std::less<const Clause*>());
                    }), result.end());
        // the lists of the resolution index grow at their ends
        std::stable_sort(result.begin(), result.end(),
                [](const PClause& c1, const PClause& c2)
                {
                    return c1->getLeadingLiteral().getKey()
                        < c2->getLeadingLiteral().getKey();
                });
#ifdef DEBUG
        std::vector<PClause> all = listClauses();
        all.erase(std::remove_if(all.begin(), all.end(), std::not_fn(isStepNow)),
                all.end());
        Assert(all == result, "Active: the step_now clauses differ from the recorded ones");
#endif // DEBUG
        return result;
    }

    void
    Active::remove(const PClause& pclause)
    {
        removed(pclause, mySubsumptionIndex.remove(pclause));
        closeGaps(pclause);
    }

    void
    Active::removed(const PClause& pclause, ResolutionIndex::size_type position)
    {
        myResolutionIndex.remove(pclause, position);
        ++myVersion;
        if (myRecording)
        {
            myChanges.push_back(Change{pclause, false, position});
        }
    }

    void
    Active::closeGaps(const PClause& pclause)
    {
        if (!myRecording) // else the recorded positions must stay valid
        {
            myResolutionIndex.closeGaps(pclause->getLeadingLiteral(),
                    [this](const PClause& moved, ResolutionIndex::size_type position)
                    {
                        mySubsumptionIndex.setPosition(moved, position);
                    });
        }
    }

    bool
    Active::backwardSubsumption(const PClause& clause, Statistics& stat,
            std::vector<PClause>* deleted)
    {
        const SubsumptionIndex::BackwardSubsumptionList& subsumed =
            mySubsumptionIndex.backwardSubsumes(clause);

        if(!subsumed.empty())
        {
                            TRACE(resolutionModule, {
                                std::cerr << "Active clause(s)" ;
                                std::cerr << std::endl;
                            });
            for(SubsumptionIndex::BackwardSubsumptionList::const_iterator ii = subsumed.begin(); ii != subsumed.end(); ++ii)
            {
                            TRACE(resolutionModule, {
                                ii->clause->dump(std::cerr);
                                std::cerr << "." << std::endl;
                            });
                removed(ii->clause, ii->position);
                if (deleted)
                {
                    deleted->push_back(ii->clause);
                }
#ifdef COLLECT_STAT
                stat.addBackwardSubsumptions(1);
#endif
            }
            for(SubsumptionIndex::BackwardSubsumptionList::const_iterator ii = subsumed.begin(); ii != subsumed.end(); ++ii)
            {
                closeGaps(ii->clause);
            }
                            TRACE(resolutionModule, {
                                std::cerr << "are backward subsumed because of";
                                clause->dump(std::cerr);
                                std::cerr << std::endl;
                            });
            return true;
        }
        else 
            return false;
    }

    clauseid_t
    Active::forwardSubsumption(const LiteralRange& clause) const
    {
        if(!clause.size())
            return 0; // it would be pitty to subsume the empty clause :-)
        clauseid_t result = mySubsumptionIndex.forwardSubsumes(clause);

                            TRACE(resolutionModule, {
                                if(result)
                                {
                                    std::cerr << "clause " ;
                                    clause.dump(std::cerr);
                                    std::cerr << " is subsumed by active clause "<< result <<std::endl;
                                }
                            });
        return result;
    }

    std::ostream& 
    Active::dump(std::ostream& os) const
    {
        //
        os << "Active:  " << std::endl;
        for (const_iterator p = this->begin();
                p != this -> end(); 
                ++p)
        {
            os << "   ";
            (*p)->dump(os);
            os << std::endl;
        }
TRACE(indexModule, {
        os << "Index:  " << std::endl;
        myResolutionIndex.dump(os);
        os << "Subsumption Index:  " << std::endl;
        mySubsumptionIndex.dump(os);
});
        return os;
    }

    // assume that the clause c is not empty
    void
    Active::resolve(const PClause& c, Resolvents& result) const
    {
        const Literal leading = c->getLeadingLiteral();
        const IndexCarier& candidates = this->getComplementary(leading);
TRACE(resolutionModule, {
  std::cerr << "resolve called with" << std::endl;
  std::cerr << "Active (suppressed)";
  std::cerr << std::endl;
  c->dump(std::cerr);
  std::cerr << std::endl << "candidates are:";
  for (const Clause* p : candidates)
      if (p) p->dump(std::cerr);
  std::cerr << std::endl;
});
        // Shortcut. If some partner p = ~l v D has every literal of D in
        // c = C v l, the resolvent of c and p is C. If C subsumes c (by
        // subsumes, which in loop search does not let a clause of
        // now literals subsume one with next literals), every other
        // resolvent of c, C v D', is subsumed by C too: resolution leaves
        // the attributes of c's literals as they are when c is an initial
        // clause or its maximal literal is a next literal. Those resolvents
        // would be deleted at once by the inner simplification in
        // ClauseSet::saturate, so only C is made. The clauses that survive
        // are the same, in the same order, and so is the rest of the search.
        const Attribute::AttributeType leadingType = leading.getAttribute().getType();
        if (leadingType == Attribute::initial || leadingType == Attribute::step_next)
        {
            for (const Clause* p : candidates)
            {
                if (!p || (p->size() > c->size()) || !resolventIsRestOf(*p, *c))
                {
                    continue;
                }
                if (!result.add(*p, *c))
                {
                    continue;
                }
                if (!subsumes(result[result.size() - 1], *c))
                {
                    // any other such partner gives the same clause C
                    result.removeLast();
                    break;
                }
#ifdef DEBUG
                for (const Clause* q : candidates)
                {
                    std::vector<Literal> other(c->size() + (q ? q->size() : 0));
                    const Literal* const end =
                        q ? resolveMaximals(*q, *c, other.data()) : 0;
                    if (end)
                    {
                        Assert(subsumes(result[result.size() - 1],
                                    LiteralRange(other.data(), end)),
                                "Active::resolve: a resolvent is not subsumed by the shortcut resolvent");
                    }
                }
#endif // DEBUG
                return;
            }
        }
        for (const Clause* p : candidates)
        {
            if(p && result.add(*p, *c))
            {
TRACE(resolutionModule, {
  std::cerr << "binary resolveMaximals produced:";
  result[result.size() - 1].dump(std::cerr);
  std::cerr << std::endl;
});
            }
        }
    } //resolve

    // IMPLEMENTATION: Passive
    void 
    Passive::push_back(const PClause& pc)
    {
        PassiveBase::insert(pc);
        mySubsumptionIndex.insert(pc); 
    }

    PClause
    Passive::select()
    {
        PClause c = *begin();
        erase(PassiveBase::begin());
        mySubsumptionIndex.remove(c);
        return c;
    }

    clauseid_t
    Passive::forwardSubsumption(const LiteralRange& clause) const
    {
        if(!clause.size())
            return 0; // it would be pitty to subsume the empty clause :-)
        clauseid_t result = mySubsumptionIndex.forwardSubsumes(clause);

                            TRACE(resolutionModule, {
                                if(result)
                                {
                                    std::cerr << "clause " ;
                                    clause.dump(std::cerr);
                                    std::cerr << " is subsumed by passive clause "  << result << std::endl;
                                }
                            });
        return result;
    }

    std::ostream& 
    Passive::dump(std::ostream& os) const
    {
        os << "Passive:" << std::endl;
        for (const_iterator p = this->begin();
                p != this->end();
                ++p)
        {
            os << "   ";
            (*p)->dump(os);
            os << std::endl;
        }
TRACE(indexModule, {
        os << "Subsumption Index:  " << std::endl;
        mySubsumptionIndex.dump(os);
});
        return os;
    }
    
} // namespace PropositionalProver
