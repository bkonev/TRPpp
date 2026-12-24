/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  What the prover writes down for a proof (--proof)     * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#include "log.h"
#include <algorithm>
#include <cstdint>
#include <unordered_map>

namespace Proofs
{
    using PropositionalProver::Attribute;
    using PropositionalProver::Provenance;

    Log* Log::current = 0;

    RawClause
    toRaw(const Clause& clause)
    {
        RawClause result;
        result.id = clause.getId();
        for (Clause::const_iterator i = clause.begin(); i != clause.end(); ++i)
        {
            switch (i->getAttribute().getType())
            {
                case Attribute::initial:
                    result.kind = 'I';
                    result.now.push_back(toLit(*i));
                    break;
                case Attribute::universal:
                case Attribute::step_now:
                    result.now.push_back(toLit(*i));
                    break;
                case Attribute::step_next:
                    result.kind = 'S';
                    result.next.push_back(toLit(*i));
                    break;
            }
        }
        return result;
    }

    std::vector<Lit>
    literalsOf(const Clause& clause)
    {
        std::vector<Lit> result;
        for (Clause::const_iterator i = clause.begin(); i != clause.end(); ++i)
        {
            result.push_back(toLit(*i));
        }
        std::sort(result.begin(), result.end());
        result.erase(std::unique(result.begin(), result.end()), result.end());
        return result;
    }

    void
    Log::readNames(std::map<Lit, std::string>& names)
    {
        Lit number = 0; // the names are in the order of their numbers, from 1
        for (PropositionalProver::GenericSymbol::const_iterator i =
                    PropositionalProver::GenericSymbol::begin();
                i != PropositionalProver::GenericSymbol::end(); ++i)
        {
            names[++number] = *i;
        }
    }

    namespace
    {
        // Which member C' of a loop can stand for a hypothesis next(C or l)
        // of the iteration that found it: one with C' or l inside C or l.
        // There is one, since the members subsume the candidates before
        // them.
        class MemberFinder
        {
        public:
            MemberFinder(const std::vector<std::vector<Lit>>& members, Lit goal)
            : myGoal(goal)
            {
                for (const std::vector<Lit>& m : members)
                {
                    std::vector<Lit> c(m);
                    c.erase(std::remove(c.begin(), c.end(), goal), c.end());
                    mySignatures.push_back(signature(c));
                    myExact.insert(std::make_pair(mySignatures.back(), myMembers.size()));
                    myMembers.push_back(c);
                }
            }

            // the number of members if there is none
            size_t
            find(std::vector<Lit> hypothesis) const
            {
                hypothesis.erase(std::remove(hypothesis.begin(), hypothesis.end(), myGoal),
                        hypothesis.end());
                const std::uint64_t s = signature(hypothesis);
                const auto exact = myExact.find(s);
                if (exact != myExact.end() && myMembers[exact->second] == hypothesis)
                {
                    return exact->second;
                }
                for (size_t i = 0; i < myMembers.size(); ++i)
                {
                    if (!(mySignatures[i] & ~s) && std::includes(hypothesis.begin(),
                                hypothesis.end(), myMembers[i].begin(), myMembers[i].end()))
                    {
                        return i;
                    }
                }
                return myMembers.size();
            }

        private:
            static std::uint64_t
            signature(const std::vector<Lit>& c)
            {
                std::uint64_t s = 0;
                for (Lit l : c)
                {
                    s |= std::uint64_t(1) << ((2u * static_cast<unsigned>(l < 0 ? -l : l)
                                + (l < 0 ? 1u : 0u)) % 64u);
                }
                return s;
            }

            Lit myGoal;
            std::vector<std::vector<Lit>> myMembers;
            std::vector<std::uint64_t> mySignatures;
            std::unordered_map<std::uint64_t, size_t> myExact;
        };
    }

    void
    Log::loopFound(Lit goal, const std::vector<PClause>& members)
    {
        myLoops.push_back(Loop());
        Loop& loop = myLoops.back();
        loop.time = Clause::reserveId();
        loop.goal = goal;
        std::vector<clauseid_t> roots;
        for (const PClause& c : members)
        {
            loop.members.push_back(literalsOf(*c));
            roots.push_back(c->getId());
        }
        std::unordered_map<clauseid_t, const Clause*> made;
        for (const PClause& c : myIteration)
        {
            made[c->getId()] = c.get();
        }
        if (members.empty() && myLoopContradiction)
        {
            loop.members.push_back(std::vector<Lit>());
            roots.push_back(myLoopContradiction->getId());
            made[myLoopContradiction->getId()] = myLoopContradiction.get();
        }
        const MemberFinder finder(loop.members, goal);
        // From the members back to the premises: parents first (a stack,
        // since derivations can be deep)
        std::unordered_map<clauseid_t, int> done;
        std::vector<clauseid_t> stack;
        const auto premise = [&loop](Loop::Premise::Kind kind, clauseid_t id, bool next)
        {
            Loop::Premise p;
            p.kind = kind;
            p.id = id;
            p.next = next;
            loop.premises.push_back(p);
            return -static_cast<int>(loop.premises.size());
        };
        for (clauseid_t root : roots)
        {
            stack.push_back(root);
            while (!stack.empty())
            {
                const clauseid_t id = stack.back();
                if (done.count(id))
                {
                    stack.pop_back();
                    continue;
                }
                const auto found = made.find(id);
                if (found == made.end())
                {
                    // a clause that was there before the iteration
                    const auto u = std::lower_bound(myUniversals.begin(), myUniversals.end(),
                            std::make_pair(id, clauseid_t(0)));
                    if (u != myUniversals.end() && u->first == id)
                        done[id] = premise(Loop::Premise::clause, u->second, true);
                    else
                        done[id] = premise(Loop::Premise::clause, id, false);
                    stack.pop_back();
                    continue;
                }
                const Provenance& from = found->second->getProvenance();
                if (from.rule == Provenance::loopCandidate)
                {
                    done[id] = premise(Loop::Premise::hypothesis,
                            finder.find(literalsOf(*found->second)), true);
                    stack.pop_back();
                    continue;
                }
                const auto first = done.find(from.first), second = done.find(from.second);
                if (first == done.end() || second == done.end())
                {
                    if (first == done.end()) stack.push_back(from.first);
                    if (second == done.end()) stack.push_back(from.second);
                    continue;
                }
                // one of the parents was activated in this iteration
                Loop::Step step;
                step.first = first->second;
                step.second = second->second;
                const auto a = made.find(from.first);
                step.pivot = a != made.end() ? toLit(a->second->getLeadingLiteral())
                    : -toLit(made.find(from.second)->second->getLeadingLiteral());
                done[id] = static_cast<int>(loop.steps.size());
                loop.steps.push_back(step);
                stack.pop_back();
            }
            loop.derivations.push_back(done[root]);
        }
        loop.premises.shrink_to_fit();
        loop.steps.shrink_to_fit();
    }

    void
    Log::frameLoopFound(Lit goal, const std::vector<std::vector<Lit>>& members)
    {
        myLoops.push_back(Loop());
        Loop& loop = myLoops.back();
        loop.time = Clause::reserveId();
        loop.goal = goal;
        loop.sat = true;
        loop.members = members;
    }

    void
    Log::induction(clauseid_t note, Induction& induction)
    {
        induction.time = Clause::reserveId();
        myInductions[note] = induction;
    }

    void
    Log::counting(clauseid_t note, const Counting& counting)
    {
        myCountings[note] = counting;
        myCountings[note].time = Clause::reserveId();
    }

    void
    Log::consequences(clauseid_t note, const std::vector<std::vector<Lit>>& members)
    {
        Consequences& c = myConsequences[note];
        c.time = Clause::reserveId();
        c.members = members;
    }
} // namespace Proofs
