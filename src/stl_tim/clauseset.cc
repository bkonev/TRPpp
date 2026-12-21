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
#include "clauseset.h"

namespace PropositionalProver
{
    void
    Active::push_back(const PClause& pclause) 
    {
        myResolutionIndex.insert(pclause);
        mySubsumptionIndex.insert(pclause); 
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
                mySubsumptionIndex.remove(change.clause);
                myResolutionIndex.remove(change.clause);
            }
            else
            {
                mySubsumptionIndex.insert(change.clause);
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

    void
    Active::remove(const PClause& pclause)
    {
        mySubsumptionIndex.remove(pclause);
        const ResolutionIndex::size_type position =
            myResolutionIndex.remove(pclause);
        Assert(position != ResolutionIndex::noPosition,
                "Active: removing a clause that is not there");
        ++myVersion;
        if (myRecording)
        {
            myChanges.push_back(Change{pclause, false, position});
        }
    }

    bool
    Active::backwardSubsumption(const PClause& clause, Statistics& stat,
            std::vector<PClause>* removed)
    {
        std::pair<SubsumptionIndex::BackwardSubsumptionList::iterator,
                  SubsumptionIndex::BackwardSubsumptionList::iterator>
                      ipair = mySubsumptionIndex.backwardSubsumes(clause);

        if(ipair.first != ipair.second)                 
        {
                            TRACE(resolutionModule, {
                                std::cerr << "Active clause(s)" ;
                                std::cerr << std::endl;
                            });
            for(SubsumptionIndex::BackwardSubsumptionList::iterator ii = ipair.first; ii != ipair.second; ++ii)
            {
                            TRACE(resolutionModule, {
                                (*ii)->dump(std::cerr);
                                std::cerr << "." << std::endl;
                            });
                const ResolutionIndex::size_type position =
                    myResolutionIndex.remove(*ii);
                Assert(position != ResolutionIndex::noPosition,
                        "Active: the indexes differ");
                ++myVersion;
                if (myRecording)
                {
                    myChanges.push_back(Change{*ii, false, position});
                }
                if (removed)
                {
                    removed->push_back(*ii);
                }
#ifdef COLLECT_STAT
                stat.addBackwardSubsumptions(1);
#endif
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

    unsigned int
    Active::forwardSubsumption(const PClause& clause) const
    {
        if(!clause->size())
            return 0; // it would be pitty to subsume the empty clause :-)
        unsigned int result = mySubsumptionIndex.forwardSubsumes(clause);

                            TRACE(resolutionModule, {
                                if(result)
                                {
                                    std::cerr << "clause " ;
                                    clause->dump(std::cerr);
                                    std::cerr << " is subsumed by active clause "<< result <<std::endl;
                                }
                            });
        return result;
//std::cerr << "forwardSubsumption: clause = ";
//clause->dump(std::cerr);
//std::cerr << std::endl;
//std::cerr << "new test says..." << (mySubsumptionIndex.forwardSubsumes(clause)?
/*
std::cerr  << (mySubsumptionIndex.forwardSubsumes(clause)?
        "Subsumed":"Not") << std::endl;
        Clause::const_iterator ciend = clause->end();
        for(Clause::const_iterator ci = clause->begin(); 
                ci != ciend; ++ci)
        {
            std::pair<IndexCarier::const_iterator,
                      IndexCarier::const_iterator> 
                          candidates = this->getStartingWith(*ci);
            if(rangeSubsumes(candidates.first, 
                        candidates.second, clause))
            {
std::cout << "Subsumed" << std::endl;
                return true;
            }
        }
std::cout << "Not" << std::endl;
        return false;
        */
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
    Active::resolve(const PClause& c, std::list<PClause>& result) const
    {
        Clause* rc; //result clause
        Literal leading = c->getLeadingLiteral();
        std::pair< IndexCarier::const_iterator, 
                   IndexCarier::const_iterator >
            candidates = this->getComplementary(leading);
TRACE(resolutionModule, {
  std::cerr << "resolve called with" << std::endl;
  std::cerr << "Active (suppressed)";
  //this->dump(std::cerr);
  std::cerr << std::endl;
  c->dump(std::cerr);
  std::cerr << std::endl << "candidates are:";
  for (IndexCarier::const_iterator __p=candidates.first; 
          __p!=candidates.second; ++__p)
      (*__p)->dump(std::cerr);
  std::cerr << std::endl;
});
        // Shortcut. If some partner p = ~l v D has every literal of D in
        // c = C v l, the resolvent of c and p is C. If C subsumes c (by
        // clauseSubsumes, which in loop search does not let a clause of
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
            for (IndexCarier::const_iterator p = candidates.first;
                    p != candidates.second;
                    ++p)
            {
                if (((*p)->size() > c->size()) || !resolventIsRestOf(*p, c))
                {
                    continue;
                }
                rc = resolveMaximals(*p, c);
                if (!rc)
                {
                    continue;
                }
                PClause prc(rc);
                if (!clauseSubsumes(prc, c))
                {
                    // any other such partner gives the same clause C
                    break;
                }
#ifdef DEBUG
                for (IndexCarier::const_iterator q = candidates.first;
                        q != candidates.second;
                        ++q)
                {
                    Clause* other = resolveMaximals(*q, c);
                    if (other)
                    {
                        PClause pother(other);
                        Assert(clauseSubsumesOrEqual(prc, pother),
                                "Active::resolve: a resolvent is not subsumed by the shortcut resolvent");
                    }
                }
#endif // DEBUG
                result.push_back(prc);
                return;
            }
        }
        for (IndexCarier::const_iterator p = candidates.first;
                p != candidates.second;
                ++p)
        {
            rc = resolveMaximals(*p, c);
            if(rc)
            {
                PClause prc(rc);
TRACE(resolutionModule, {
  std::cerr << "binary resolveMaximals produced:";
  prc->dump(std::cerr);
  std::cerr << std::endl;
});
                result.push_back(prc);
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

    bool
    Passive::backwardSubsumption(const PClause& clause, Statistics& stat) 
    {
        std::pair<SubsumptionIndex::BackwardSubsumptionList::iterator,
                  SubsumptionIndex::BackwardSubsumptionList::iterator>
                      ipair = mySubsumptionIndex.backwardSubsumes(clause);

        if(ipair.first != ipair.second)                 
        {
                            TRACE(resolutionModule, {
                                std::cerr << "Passive clause(s)" ;
                                std::cerr << std::endl;
                            });
            for(SubsumptionIndex::BackwardSubsumptionList::iterator ii = ipair.first; ii != ipair.second; ++ii)
            {
                            TRACE(resolutionModule, {
                                (*ii)->dump(std::cerr);
                                std::cerr << "." << std::endl;
                            });

                PassiveBase::erase(*ii);
                
#ifdef COLLECT_STAT
                stat.addBackwardSubsumptions(1);
#endif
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

    unsigned int
    Passive::forwardSubsumption(const PClause& clause) const
    {
        if(!clause->size())
            return 0; // it would be pitty to subsume the empty clause :-)
        unsigned int result = mySubsumptionIndex.forwardSubsumes(clause);

                            TRACE(resolutionModule, {
                                if(result)
                                {
                                    std::cerr << "clause " ;
                                    clause->dump(std::cerr);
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
    
    index_key_comparator passiveClauseComparator::cmp;

} // namespace PropositionalProver
