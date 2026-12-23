/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Asks the SAT solver for reasons, not only for answers * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __SATPROOF_H__
#define __SATPROOF_H__

#ifdef TRP_HAVE_CADICAL

#include <cstdio>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include <cadical.hpp>

namespace Proofs
{
    // A solver that keeps, for every clause it learns, the clauses that
    // give it by unit propagation (CaDiCaL's LIDRUP trace). Queries are of the
    // form "are the premises and these literals contradictory?"; the answer to a
    // contradictory one is a clause made of negated literals of the query.
    // Learned clauses follow from the premises alone, never from the
    // literals of a query, so one derivation can serve many queries.
    class SatProof
    {
    public:
        SatProof();
        ~SatProof();

        // Adds a premise, a set of literals over any positive numbers without
        // repetitions or complementary pairs. Premises are numbered 0, 1, ...
        void
        premise(const std::vector<int>& literals);

        // true: contradictory. If core is given, it gets the literals of
        // the query that are needed
        bool
        query(const std::vector<int>& literals, std::vector<int>* core = 0);

        // after a query that is not contradictory: is the literal true?
        bool
        value(int literal);

        // no more queries; reads the trace
        void
        finish();

        // a derived clause; from: a premise p or a clause k derived before,
        // written -1-k, in the order in which propagation uses them
        struct Lemma
        {
            std::vector<int> literals;
            std::vector<int> from;
            bool answer = false;        // to a query
        };
        const std::vector<Lemma>& lemmas() const { return myLemmas; }

        // the lemma that answers the k-th contradictory query
        int answer(size_t k) const { return myAnswers.at(k); }

        bool isAnswer(int lemma) const { return myLemmas.at(static_cast<size_t>(lemma)).answer; }

        // marks everything the lemma rests on; returns the premises that
        // were not marked before
        std::vector<size_t>
        mark(int lemma, std::vector<char>& usedLemmas, std::vector<char>& usedPremises) const;

    private:
        std::unique_ptr<CaDiCaL::Solver> mySolver;
        FILE* myTrace;
        size_t myPremises = 0;
        std::vector<int> myNumbers;     // of the solver's variables
        std::unordered_map<int, int> myVariables;
        std::vector<Lemma> myLemmas;
        std::vector<int> myAnswers;

        int
        toSolver(int literal);
        int
        fromSolver(long literal) const;
    };
} // namespace Proofs

#endif // TRP_HAVE_CADICAL
#endif // __SATPROOF_H__
