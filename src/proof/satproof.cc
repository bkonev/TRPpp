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
#include "satproof.h"

#ifdef TRP_HAVE_CADICAL

#include <cstdlib>

namespace Proofs
{
    SatProof::SatProof()
    : mySolver(new CaDiCaL::Solver()), myTrace(std::tmpfile()), myNumbers(1, 0)
    {
        if (!myTrace)
        {
            throw std::runtime_error("cannot make a temporary file for the SAT solver's trace");
        }
        // factor: the solver must not introduce variables of its own
        mySolver->set("factor", 0);
        mySolver->set("binary", 0);
        mySolver->set("lidrup", 1);
        mySolver->trace_proof(myTrace, "trace");
    }

    SatProof::~SatProof()
    {
        if (mySolver)
        {
            // An exception in the middle of a call (out of memory) can leave
            // the solver in a state in which closing the trace is a fatal
            // error; then the solver is only deleted. Either way it goes
            // before the file, which it may still write to.
            if (mySolver->state() & CaDiCaL::VALID)
            {
                mySolver->close_proof_trace();
            }
            mySolver.reset();
        }
        std::fclose(myTrace);
    }

    int
    SatProof::toSolver(int literal)
    {
        int& v = myVariables[std::abs(literal)];
        if (v == 0)
        {
            v = static_cast<int>(myNumbers.size());
            myNumbers.push_back(std::abs(literal));
        }
        return literal > 0 ? v : -v;
    }

    int
    SatProof::fromSolver(long literal) const
    {
        const int n = myNumbers.at(static_cast<size_t>(std::labs(literal)));
        return literal > 0 ? n : -n;
    }

    void
    SatProof::premise(const std::vector<int>& literals)
    {
        for (int l : literals) mySolver->add(toSolver(l));
        mySolver->add(0);
        ++myPremises;
    }

    bool
    SatProof::query(const std::vector<int>& literals, std::vector<int>* core)
    {
        for (int l : literals) mySolver->assume(toSolver(l));
        const int result = mySolver->solve();
        if (result == 20)
        {
            mySolver->conclude();
            if (core)
            {
                for (int l : literals)
                    if (mySolver->failed(toSolver(l))) core->push_back(l);
            }
            return true;
        }
        if (result != 10)
        {
            throw std::runtime_error("the SAT solver gave no answer");
        }
        return false;
    }

    bool
    SatProof::value(int literal)
    {
        return mySolver->val(toSolver(literal)) > 0;
    }

    void
    SatProof::finish()
    {
        mySolver->flush_proof_trace();
        mySolver->close_proof_trace();
        mySolver.reset();
        if (std::ferror(myTrace) || std::fseek(myTrace, 0, SEEK_SET) != 0)
        {
            throw std::runtime_error("cannot write the SAT solver's trace");
        }
        // Lines: i <id> <lits> 0 (a premise), l <id> <lits> 0 <ids> 0 (a
        // derived clause), u <lits> 0 <ids> 0 (the answer to a query: the
        // literals needed); all others do not matter here
        std::unordered_map<long, int> clause;   // a premise p, a lemma -1-k
        int premises = 0;
        // (read in blocks: there is one trace for every note that a proof
        // needs, each with all premises, and fscanf took most of the time)
        std::vector<char> block(1 << 16);
        size_t at = 0, end = 0;
        const auto get = [&]() -> int {
            if (at == end)
            {
                end = std::fread(block.data(), 1, block.size(), myTrace);
                at = 0;
                if (end == 0) return EOF;
            }
            return static_cast<unsigned char>(block[at++]);
        };
        int c = 0;      // the last character read
        const auto number = [&]() {
            do c = get(); while (c == ' ');
            const bool negative = c == '-';
            if (negative) c = get();
            if (c < '0' || c > '9')
                throw std::runtime_error("cannot read the SAT solver's trace");
            long n = 0;
            for (; c >= '0' && c <= '9'; c = get()) n = 10 * n + (c - '0');
            return negative ? -n : n;
        };
        while ((c = get()) != EOF)
        {
            if (c == '\n') continue;
            const int kind = c;
            if (kind == 'i')
            {
                clause[number()] = premises++;
            }
            else if (kind == 'l' || kind == 'u')
            {
                const long id = kind == 'l' ? number() : 0;
                Lemma lemma;
                lemma.answer = kind == 'u';
                while (const long l = number())
                    lemma.literals.push_back(kind == 'l' ? fromSolver(l) : -fromSolver(l));
                while (const long from = number())
                {
                    const auto known = clause.find(from);
                    if (known == clause.end())
                        throw std::runtime_error("unknown clause in the SAT solver's trace");
                    lemma.from.push_back(known->second);
                }
                const int k = static_cast<int>(myLemmas.size());
                myLemmas.push_back(lemma);
                if (kind == 'l')
                    clause[id] = -1 - k;
                else
                    myAnswers.push_back(k);
            }
            while (c != EOF && c != '\n') c = get();
        }
        if (std::ferror(myTrace))
        {
            throw std::runtime_error("cannot read the SAT solver's trace");
        }
        if (static_cast<size_t>(premises) != myPremises)
        {
            throw std::runtime_error("the SAT solver's trace does not have all premises");
        }
    }

    std::vector<size_t>
    SatProof::mark(int lemma, std::vector<char>& usedLemmas, std::vector<char>& usedPremises) const
    {
        usedLemmas.resize(myLemmas.size(), 0);
        usedPremises.resize(myPremises, 0);
        std::vector<size_t> premises;
        std::vector<int> open(1, lemma);
        while (!open.empty())
        {
            const int k = open.back();
            open.pop_back();
            if (usedLemmas[static_cast<size_t>(k)]) continue;
            usedLemmas[static_cast<size_t>(k)] = 1;
            for (int from : myLemmas[static_cast<size_t>(k)].from)
            {
                if (from < 0)
                {
                    open.push_back(-1 - from);
                }
                else if (!usedPremises[static_cast<size_t>(from)])
                {
                    usedPremises[static_cast<size_t>(from)] = 1;
                    premises.push_back(static_cast<size_t>(from));
                }
            }
        }
        return premises;
    }
} // namespace Proofs

#endif // TRP_HAVE_CADICAL
