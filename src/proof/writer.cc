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
#include "writer.h"
#include "satproof.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Proofs
{
    using PropositionalProver::Provenance;

    namespace
    {
        // a device or a pipe: to be written directly
        bool
        isSpecial(const std::string& name)
        {
            struct stat s;
            return stat(name.c_str(), &s) == 0 && !S_ISREG(s.st_mode);
        }

        // A file that appears under its name only when it is complete
        class File
        {
        public:
            explicit File(const std::string& name)
            : myName(name), myPart(name),
              myFile(isSpecial(name) ? std::fopen(name.c_str(), "w") : openPart())
            {
                if (!myFile)
                    throw Failure("cannot write " + myPart + ": " + std::strerror(errno));
                std::setvbuf(myFile, 0, _IOFBF, 1 << 20);
            }

            ~File()
            {
                if (myFile)
                {
                    std::fclose(myFile);
                    if (myPart != myName) std::remove(myPart.c_str());
                }
            }

            // Would a file with this other name be the same file, though
            // neither has to be there yet? Only the file system knows: it
            // may ignore upper and lower case, for example. So this looks
            // for the unfinished file next to the other name.
            bool
            isAlso(const std::string& other) const
            {
                struct stat s, t;
                return myPart != myName && fstat(fileno(myFile), &s) == 0
                    && stat((other + myPart.substr(myName.size())).c_str(), &t) == 0
                    && s.st_dev == t.st_dev && s.st_ino == t.st_ino;
            }

            void
            text(const std::string& text)
            {
                std::fwrite(text.data(), 1, text.size(), myFile);
            }

            void
            line(const std::string& line)
            {
                text(line);
                std::putc('\n', myFile);
            }

            void
            finish()
            {
                const bool bad = std::ferror(myFile) != 0;
                const bool closed = std::fclose(myFile) == 0;
                myFile = 0;
                if (bad || !closed || (myPart != myName
                            && std::rename(myPart.c_str(), myName.c_str()) != 0))
                {
                    const std::string why = std::strerror(errno);
                    if (myPart != myName) std::remove(myPart.c_str());
                    throw Failure("cannot write " + myName + ": " + why);
                }
            }

        private:
            std::string myName, myPart;
            FILE* myFile;

            // Makes a new file next to the one wanted, never one that is
            // there: it may be the user's, or that of another run. (Not by
            // mkstemp, which ignores the umask.)
            FILE*
            openPart()
            {
                const std::string base = myName + ".part-" + std::to_string(getpid());
                int file = -1;
                for (int i = 0; i < 1000; ++i)
                {
                    myPart = i ? base + "-" + std::to_string(i) : base;
                    file = open(myPart.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
                    if (file >= 0 || errno != EEXIST) break;
                }
                return file < 0 ? 0 : fdopen(file, "w");
            }
        };

        // the folder of a file, and its name there
        std::pair<std::string, std::string>
        splitName(const std::string& name)
        {
            const size_t slash = name.rfind('/');
            if (slash == std::string::npos) return std::make_pair(".", name);
            return std::make_pair(name.substr(0, slash + 1), name.substr(slash + 1));
        }

        // Are these two names of one file, also by a link or another
        // spelling? Devices and pipes do not count: a terminal may well be
        // both the input and the output.
        bool
        isSameFile(const std::string& a, const std::string& b)
        {
            const auto same = [](const struct stat& s, const struct stat& t)
            { return s.st_dev == t.st_dev && s.st_ino == t.st_ino; };
            struct stat s, t;
            const bool isA = stat(a.c_str(), &s) == 0, isB = stat(b.c_str(), &t) == 0;
            if (isA && isB) return S_ISREG(s.st_mode) && same(s, t);
            if (isA || isB) return false;
            // neither is there yet
            const auto partsA = splitName(a), partsB = splitName(b);
            return partsA.second == partsB.second
                && stat(partsA.first.c_str(), &s) == 0
                && stat(partsB.first.c_str(), &t) == 0 && same(s, t);
        }

        typedef std::vector<int> Ints;
        typedef std::vector<long> Hints;

        // Inside the writer a proposition is a number p > 0 of the writer's own, and
        // a literal at the current or next moment is a literal over the
        // variables 2p and 2p + 1.
        inline int
        now(int l) { return 2 * l; }

        inline int
        next(int l) { return l > 0 ? 2 * l + 1 : 2 * l - 1; }

        // a literal over variables, one moment later
        inline int
        later(int v) { return v > 0 ? v + 1 : v - 1; }

        void
        sortUnique(Ints& c)
        {
            std::sort(c.begin(), c.end());
            c.erase(std::unique(c.begin(), c.end()), c.end());
        }

        // a clause to be used by the SAT solver
        struct Premise
        {
            char kind = 'U';
            Ints now, next;
            clauseid_t clause = 0;  // of the main clause set, or
            size_t definition = 0;  // the number of a definition, or
            size_t exclusion = 0;   // of an exclusion of the loop walk
        };

        // a premise or member as the SAT solver sees it
        struct Reference
        {
            bool member;
            size_t index;
            bool next;
        };

#ifdef TRP_HAVE_CADICAL
        // a SAT solver with the meaning of its premises
        struct Derivation
        {
            SatProof solver;
            std::vector<Reference> references;
            std::vector<char> usedLemmas, usedPremises;

            void
            add(const Ints& literals, const Reference& reference)
            {
                Ints c(literals);
                sortUnique(c);
                for (int l : c)
                    if (std::binary_search(c.begin(), c.end(), -l)) return;     // a tautology
                solver.premise(c);
                references.push_back(reference);
            }

            void
            addMember(const Ints& member, size_t index, bool atNext)
            {
                Ints c;
                for (int l : member) c.push_back(atNext ? next(l) : now(l));
                add(c, Reference{true, index, atNext});
            }

            // universal clauses at both moments and step clauses, from the
            // given one on
            void
            addStepPremises(const std::vector<Premise>& premises, size_t from = 0)
            {
                for (size_t i = from; i < premises.size(); ++i)
                {
                    const Premise& p = premises[i];
                    if (p.kind == 'I') continue;
                    Ints c;
                    for (int l : p.now) c.push_back(now(l));
                    for (int l : p.next) c.push_back(next(l));
                    add(c, Reference{false, i, false});
                    if (p.kind == 'U')
                    {
                        c.clear();
                        for (int l : p.now) c.push_back(next(l));
                        add(c, Reference{false, i, true});
                    }
                }
            }

            // marks what the answer to a query rests on; returns the
            // premises that were not marked before
            std::vector<size_t>
            mark(size_t query)
            {
                return solver.mark(solver.answer(query), usedLemmas, usedPremises);
            }
        };

        // the proof that a set of clauses is an invariant, and possibly
        // that it excludes a literal
        struct Invariant
        {
            std::vector<Premise> premises;
            std::vector<Ints> members;
            std::vector<char> usedMembers;
            Derivation consecution, initiation, deadEnds, exclusion;
            size_t ends = 0;    // sets of states without a successor (queries of deadEnds)

            // Asks the solvers about all members (and about the literal
            // excluded, unless 0)
            void solve(int excluded);
            // the part of solve for the initial states: each of the clauses
            // holds in all of them
            void start(const std::vector<Ints>& clauses);
            // marks the member and what it rests on
            void use(size_t member);
            // the same for one of the clauses of start
            void useStart(size_t clause);

        private:
            [[noreturn]] static void
            fail(const char* what)
            {
                throw Failure(std::string("the SAT solver does not confirm the ") + what);
            }
        };

        void
        Invariant::solve(int excluded)
        {
            usedMembers.assign(members.size(), 0);
            if (excluded)
            {
                for (size_t j = 0; j < members.size(); ++j)
                    exclusion.addMember(members[j], j, false);
                exclusion.addStepPremises(premises);
                if (!exclusion.solver.query(Ints(1, now(excluded))))
                    fail("exclusion of the last counter value");
                exclusion.solver.finish();
            }
            for (size_t j = 0; j < members.size(); ++j)
                consecution.addMember(members[j], j, false);
            consecution.addStepPremises(premises);
            for (size_t j = 0; j < members.size(); ++j)
            {
                Ints cube;
                for (int l : members[j]) cube.push_back(-next(l));
                if (!consecution.solver.query(cube)) fail("preservation of an invariant");
            }
            consecution.solver.finish();
            start(members);
            if (excluded)
                for (size_t i : exclusion.mark(0))
                    if (exclusion.references[i].member) use(exclusion.references[i].index);
        }

        void
        Invariant::start(const std::vector<Ints>& clauses)
        {
            // Initiation speaks of one state. That the state has a
            // successor may matter: then the states without one
            // are excluded one after another, by universal clauses
            std::set<int> propositions;
            for (size_t i = 0; i < premises.size(); ++i)
            {
                const Premise& p = premises[i];
                for (int l : p.now) propositions.insert(std::abs(l));
                if (p.kind == 'S') continue;
                Ints c;
                for (int l : p.now) c.push_back(now(l));
                initiation.add(c, Reference{false, i, false});
            }
            deadEnds.addStepPremises(premises);
            for (const Ints& clause : clauses)
            {
                Ints cube;
                for (int l : clause) cube.push_back(-now(l));
                while (!initiation.solver.query(cube))
                {
                    Ints state, core, end;
                    for (int p : propositions)
                        state.push_back(initiation.solver.value(now(p)) ? now(p) : -now(p));
                    if (!deadEnds.solver.query(state, &core)) fail("initiation of an invariant");
                    for (int l : core) end.push_back(-l);
                    initiation.add(end, Reference{true, ends++, false});
                }
            }
            initiation.solver.finish();
            deadEnds.solver.finish();
        }

        void
        Invariant::useStart(size_t clause)
        {
            for (size_t i : initiation.mark(clause))
                if (initiation.references[i].member)
                    deadEnds.mark(initiation.references[i].index);
        }

        void
        Invariant::use(size_t member)
        {
            std::vector<size_t> open(1, member);
            while (!open.empty())
            {
                const size_t j = open.back();
                open.pop_back();
                if (usedMembers.at(j)) continue;
                usedMembers[j] = 1;
                for (size_t i : consecution.mark(j))
                    if (consecution.references[i].member)
                        open.push_back(consecution.references[i].index);
                useStart(j);
            }
        }
#endif // TRP_HAVE_CADICAL

        class Writer
        {
        public:
            // alone: next to the prover; only the input may be read
            Writer(const Log& log, const std::string& file, bool alone);

            unsigned long
            refutation();

            unsigned long
            counting(const Counting& c);

        private:
            const Log& myLog;
            File myFile;

            // PROPOSITIONS
            std::map<Lit, std::string> mySymbols;
            std::unordered_map<Lit, int> myNumbers;     // of symbols
            std::vector<std::string> myNames;           // of our numbers
            std::vector<int> myFileNumbers;             // 0: not declared yet
            int myDeclared = 0;
            std::set<std::string> myUsedNames;

            int
            newProposition(const std::string& name);
            [[maybe_unused]] int
            newProposition(const std::string& prefix, unsigned long i);
            int
            literal(Lit l);
            Ints
            literals(const std::vector<Lit>& c);
            int
            declare(int l);
            void
            declareAll(const Ints& c)
            {
                for (int l : c) declare(l);
            }

            // FACTS, numbered from 1 in the order of the file
            struct FactInfo
            {
                char kind;
                size_t begin, end;      // of its literals (over variables)
            };
            std::vector<FactInfo> myFacts;
            Ints myPool;

            long
            newFact(char kind, const Ints& now, const Ints& next);
            std::string
            text(char kind, const Ints& now, const Ints& next);
            // a line "<rule> <id> <clause><rest>"
            long
            fact(char rule, char kind, const Ints& now, const Ints& next,
                    const std::string& rest = "");

            // UNIT PROPAGATION
            std::vector<signed char> myValues;
            std::vector<int> myReasons;
            // the hints that refute the negated clause, in order
            Hints
            refute(char kind, const Ints& clause, const Hints& candidates);
            long
            step(char kind, const Ints& now, const Ints& next, const Hints& candidates);
            // the fact as a hint: a universal one at both moments
            void
            candidate(Hints& hints, long id, bool initialGoal);

            // THE PART OF THE SEARCH THAT IS NEEDED
            std::unordered_map<clauseid_t, const Clause*> myClauses;
            std::unordered_map<clauseid_t, const RawClause*> myInput;
            std::unordered_map<clauseid_t, const RawClause*> myEventualities;
            std::unordered_map<clauseid_t, long> myClauseFacts;     // 0: needed
            struct Node
            {
                clauseid_t time;
                enum Type { loop, induction, counting, consequences, clause } type;
                clauseid_t id;
                bool operator<(const Node& n) const
                { return time != n.time ? time < n.time : type < n.type; }
            };
            std::vector<Node> myNodes;
            std::vector<clauseid_t> myOpen;

            struct LoopState
            {
                std::vector<char> usedMembers, usedSteps, usedPremises;
                std::vector<long> conclusions;
#ifdef TRP_HAVE_CADICAL
                std::unique_ptr<Derivation> derivation;
#endif
                std::vector<Premise> premises;      // for it
            };
            std::map<clauseid_t, LoopState> myLoops;

#ifdef TRP_HAVE_CADICAL
            struct InvariantState
            {
                Invariant invariant;
                std::vector<long> conclusions;
            };
            std::map<clauseid_t, std::unique_ptr<InvariantState>> myInvariants;

            struct ConsequenceState
            {
                Derivation derivation;
                std::vector<Premise> premises;
                std::vector<char> usedMembers;
                std::vector<long> conclusions;
            };
            std::map<clauseid_t, std::unique_ptr<ConsequenceState>> myConsequences;

            // everything the main clause set had before this time
            std::vector<Premise>
            premisesBefore(clauseid_t time);
#endif

            void
            need(clauseid_t clause);
            void
            needMember(clauseid_t loop, size_t member);
            void
            needSatMember(LoopState& state, const Loop& loop, size_t member);
            void
            needInduction(clauseid_t note, size_t member);
            void
            needCounting(clauseid_t note);
            void
            needConsequence(clauseid_t note, size_t member);
            void
            follow(clauseid_t clause);
            RawClause
            raw(clauseid_t clause) const;
            [[maybe_unused]] Premise
            premise(clauseid_t clause);

            // DEFINITIONS
            std::map<int, int> myWaiting;       // of l: w
            std::map<int, int> myGoals;         // of w: l
            std::set<int> myIntroduced;
            std::map<int, long> myStepOf, mySometimeOf, myNeverOf;     // of w
            std::map<std::pair<clauseid_t, int>, long> myUniversalOf;
            std::map<clauseid_t, long> myEventualityFacts;

            struct Definition
            {
                char kind;
                Ints now, next;
                clauseid_t eventuality;
                long fact;
            };
            std::vector<Definition> myDefinitions;
            std::map<int, Ints> myConjunctions; // names for conjunctions of literals

            void
            introduceWaiting(int w);
            void
            introduceConjunction(int p);
            long
            eventualityFact(clauseid_t id);
            long
            waitingStep(int w);
            long
            waitingUniversal(clauseid_t eventuality, int w);
            long
            waitingSometime(int w);
            long
            waitingNever(int w);
            long
            definition(size_t k);

            // OUTPUT
            void
            writeClause(clauseid_t id);
            void
            writeLoop(clauseid_t number);
            long
            premiseFact(const Premise& p)
            {
                return p.clause ? myClauseFacts.at(p.clause)
                    : p.definition ? definition(p.definition - 1)
                    : myExclusions.at(p.exclusion - 1).fact;
            }

            // What the loop walk has excluded (temporal_resolution/loopwalk.h):
            // the clause holds in every state. The first query to
            // myWalk says that the clause holds in every state with goal
            // (without a goal: every state) that has a successor, the
            // others that states without it have no successor with
            // one of its literals
            struct Exclusion
            {
                int goal;
                Ints clause;
                size_t firstQuery, queries;
                bool used;
                long fact;
            };
            std::vector<Exclusion> myExclusions;
#ifdef TRP_HAVE_CADICAL
            std::unique_ptr<Derivation> myWalk;

            const std::vector<Premise>* myWalkPremises = 0;

            void
            solveExclusions(const Counting& c, std::vector<Premise>& premises);
            void
            needExclusion(size_t exclusion);
            void
            writeExclusions();
            int
            counterLiteral(int l) const;
            void
            define(char kind, const Ints& now, const Ints& next, std::vector<Premise>& premises,
                    clauseid_t eventuality = 0);

            std::vector<long>
            writeLemmas(const Derivation& d, const std::vector<Premise>& premises,
                    const std::vector<long>& members, char kind, char answerKind);
            void
            writeLemmas(const Derivation& d, const std::vector<Premise>& premises,
                    const std::vector<long>& members, char kind, char answerKind,
                    size_t from, size_t to, std::vector<long>& facts);
            void
            prepareFacts(const Derivation& d, const std::vector<Premise>& premises);
            void
            declareLemmas(const Derivation& d);
            void
            needPremises(const Derivation& d, const std::vector<Premise>& premises);
            void
            needPremises(const Invariant& invariant);
            std::vector<long>
            writeStart(const Invariant& v);
            void
            writeInvariant(InvariantState& state);
            void
            writeConsequences(const Consequences& c, ConsequenceState& state);
            void
            solveCounting(const Counting& c, InvariantState& state);
            long
            writeCounting(const Counting& c, InvariantState& state);
            std::vector<int> myCounter;     // the numbers of the counting rule's
#endif
            void
            finish(long contradiction);
        };

        Writer::Writer(const Log& log, const std::string& file, bool alone)
        : myLog(log), myFile(file), myNames(1), myFileNumbers(1, 0),
          myFacts(1), myValues(4, 0), myReasons(4, 0)
        {
            if (alone)
                mySymbols = log.names();
            else
                Log::readNames(mySymbols);
            for (const auto& s : mySymbols) myUsedNames.insert(s.second);
            for (const RawClause& c : log.input()) myInput[c.id] = &c;
            for (const RawClause& c : log.eventualities()) myEventualities[c.id] = &c;
            myFile.line("trp-proof 1");
        }

        int
        Writer::newProposition(const std::string& name)
        {
            myNames.push_back(name);
            myFileNumbers.push_back(0);
            myValues.resize(2 * myNames.size() + 2, 0);
            myReasons.resize(2 * myNames.size() + 2, 0);
            return static_cast<int>(myNames.size()) - 1;
        }

        // a proposition that nothing else has the name of
        int
        Writer::newProposition(const std::string& prefix, unsigned long i)
        {
            std::string name = prefix + std::to_string(i);
            while (!myUsedNames.insert(name).second) name += "_";
            return newProposition(name);
        }

        int
        Writer::literal(Lit l)
        {
            const Lit symbol = std::abs(l);
            const auto known = myNumbers.find(symbol);
            const int p = known != myNumbers.end() ? known->second
                : (myNumbers[symbol] = newProposition(mySymbols.at(symbol)));
            return l > 0 ? p : -p;
        }

        Ints
        Writer::literals(const std::vector<Lit>& c)
        {
            Ints result;
            for (Lit l : c) result.push_back(literal(l));
            return result;
        }

        // the literal as the file has it
        int
        Writer::declare(int l)
        {
            // A waiting literal must have its line w before it occurs
            // anywhere, and may occur first in an invariant: so it is
            // introduced as soon as it has a number. The same for the name
            // of a conjunction
            if (myFileNumbers[static_cast<size_t>(std::abs(l))] == 0)
            {
                if (myGoals.count(std::abs(l))) introduceWaiting(std::abs(l));
                if (myConjunctions.count(std::abs(l))) introduceConjunction(std::abs(l));
            }
            int& n = myFileNumbers[static_cast<size_t>(std::abs(l))];
            if (n == 0)
            {
                n = ++myDeclared;
                myFile.line("v " + std::to_string(n) + " " + myNames[static_cast<size_t>(std::abs(l))]);
            }
            return l > 0 ? n : -n;
        }

        std::string
        Writer::text(char kind, const Ints& current, const Ints& following)
        {
            std::string s(1, kind);
            for (int l : current) s += " " + std::to_string(declare(l));
            s += " 0";
            if (kind == 'S' || kind == 'E')
            {
                for (int l : following) s += " " + std::to_string(declare(l));
                s += " 0";
            }
            return s;
        }

        long
        Writer::newFact(char kind, const Ints& current, const Ints& following)
        {
            FactInfo f;
            f.kind = kind;
            f.begin = myPool.size();
            Ints c;
            for (int l : current) c.push_back(now(l));
            for (int l : following) c.push_back(next(l));
            sortUnique(c);
            myPool.insert(myPool.end(), c.begin(), c.end());
            f.end = myPool.size();
            myFacts.push_back(f);
            return static_cast<long>(myFacts.size()) - 1;
        }

        long
        Writer::fact(char rule, char kind, const Ints& current, const Ints& following,
                const std::string& rest)
        {
            const std::string clause = text(kind, current, following);
            const long id = newFact(kind, current, following);
            myFile.line(std::string(1, rule) + " " + std::to_string(id) + " " + clause + rest);
            return id;
        }

        Hints
        Writer::refute(char kind, const Ints& clause, const Hints& candidates)
        {
            // myValues: 1 true, -1 false. myReasons: the position of the
            // hint that gave a value, -1 for the negated clause
            std::vector<int> trail;
            const auto value = [this](int l) {
                const int v = myValues[static_cast<size_t>(std::abs(l))];
                return l > 0 ? v : -v;
            };
            const auto assign = [this, &trail](int l, int reason) {
                myValues[static_cast<size_t>(std::abs(l))] = l > 0 ? 1 : -1;
                myReasons[static_cast<size_t>(std::abs(l))] = reason;
                trail.push_back(l);
            };
            bool tautology = false;     // needs no hints
            for (int l : clause)
                if (value(l) == 0) assign(-l, -1);
                else if (value(l) > 0) tautology = true;
            std::vector<char> done(candidates.size(), 0);
            std::vector<size_t> order;
            bool refuted = false;
            for (bool progress = !tautology; progress && !refuted; )
            {
                progress = false;
                for (size_t h = 0; h < candidates.size() && !refuted; ++h)
                {
                    if (done[h]) continue;
                    const FactInfo& f = myFacts[static_cast<size_t>(std::labs(candidates[h]))];
                    if (f.kind == 'I' && kind != 'I') continue;
                    int open = 0, unit = 0;
                    bool satisfied = false;
                    for (size_t i = f.begin; i < f.end && open < 2 && !satisfied; ++i)
                    {
                        const int l = candidates[h] > 0 ? myPool[i] : later(myPool[i]);
                        const int v = value(l);
                        if (v > 0) satisfied = true;
                        if (v == 0)
                        {
                            ++open;
                            unit = l;
                        }
                    }
                    if (satisfied) done[h] = 1;
                    if (satisfied || open > 1) continue;
                    done[h] = 1;
                    order.push_back(h);
                    if (open == 0)
                    {
                        refuted = true;
                    }
                    else
                    {
                        assign(unit, static_cast<int>(order.size()) - 1);
                        progress = true;
                    }
                }
            }
            // only the hints that the contradiction rests on
            Hints result;
            if (refuted)
            {
                std::vector<char> needed(order.size(), 0);
                needed.back() = 1;
                for (size_t k = order.size(); k-- > 0; )
                {
                    if (!needed[k]) continue;
                    const long h = candidates[order[k]];
                    const FactInfo& f = myFacts[static_cast<size_t>(std::labs(h))];
                    for (size_t i = f.begin; i < f.end; ++i)
                    {
                        const int l = h > 0 ? myPool[i] : later(myPool[i]);
                        const int reason = myReasons[static_cast<size_t>(std::abs(l))];
                        if (reason >= 0 && reason < static_cast<int>(k))
                            needed[static_cast<size_t>(reason)] = 1;
                    }
                    result.push_back(h);
                }
                std::reverse(result.begin(), result.end());
            }
            for (int l : trail) myValues[static_cast<size_t>(std::abs(l))] = 0;
            if (tautology) return Hints();
            if (!refuted)
                throw Failure("a step of the proof does not follow by unit propagation "
                        "(fact " + std::to_string(myFacts.size()) + ")");
            return result;
        }

        long
        Writer::step(char kind, const Ints& current, const Ints& following, const Hints& candidates)
        {
            Ints clause;
            for (int l : current) clause.push_back(now(l));
            for (int l : following) clause.push_back(next(l));
            std::string rest;
            for (long h : refute(kind, clause, candidates)) rest += " " + std::to_string(h);
            return fact('r', kind, current, following, rest + " 0");
        }

        void
        Writer::candidate(Hints& hints, long id, bool initialGoal)
        {
            const char kind = myFacts[static_cast<size_t>(id)].kind;
            if (kind == 'I' && !initialGoal) return;
            hints.push_back(id);
            if (kind == 'U') hints.push_back(-id);
        }

        // WHAT IS NEEDED
        void
        Writer::need(clauseid_t clause)
        {
            if (myClauseFacts.insert(std::make_pair(clause, 0L)).second)
            {
                myNodes.push_back(Node{clause, Node::clause, clause});
                myOpen.push_back(clause);
            }
        }

        RawClause
        Writer::raw(clauseid_t clause) const
        {
            const auto input = myInput.find(clause);
            if (input != myInput.end()) return *input->second;
            const auto known = myClauses.find(clause);
            if (known == myClauses.end())
                throw Failure("clause " + std::to_string(clause) + " is not in the log");
            return toRaw(*known->second);
        }

        Premise
        Writer::premise(clauseid_t clause)
        {
            const RawClause c = raw(clause);
            Premise p;
            p.kind = c.kind;
            p.now = literals(c.now);
            p.next = literals(c.next);
            p.clause = clause;
            return p;
        }

        void
        Writer::follow(clauseid_t id)
        {
            if (myInput.count(id)) return;
            const auto known = myClauses.find(id);
            if (known == myClauses.end())
                throw Failure("clause " + std::to_string(id) + " is not in the log");
            const Clause& clause = *known->second;
            const Provenance& from = clause.getProvenance();
            switch (from.rule)
            {
                case Provenance::resolvent:
                    need(from.first);
                    need(from.second);
                    break;
                case Provenance::loopSingle:
                case Provenance::loopStep:
                case Provenance::loopUniversalConclusion:
                case Provenance::loopDfk:
                    needMember(from.first, from.second);
                    break;
                case Provenance::note:
                    if (myLog.inductions().count(from.first))
                        needInduction(from.first, from.second);
                    else if (myLog.consequences().count(from.first))
                        needConsequence(from.first, from.second);
                    else
                        needCounting(from.first);
                    break;
                default:
                    break;
            }
            if (const std::vector<clauseid_t>* reductions = clause.getReductions())
                for (clauseid_t r : *reductions) need(r);
        }

        void
        Writer::needMember(clauseid_t number, size_t member)
        {
            const Loop& loop = myLog.loops().at(number);
            const auto inserted = myLoops.insert(std::make_pair(number, LoopState()));
            LoopState& state = inserted.first->second;
            if (inserted.second)
            {
                myNodes.push_back(Node{loop.time, Node::loop, number});
                state.usedMembers.assign(loop.members.size(), 0);
                state.usedSteps.assign(loop.steps.size(), 0);
                state.usedPremises.assign(loop.premises.size(), 0);
                state.conclusions.assign(loop.members.size(), 0);
            }
            if (loop.sat)
            {
                needSatMember(state, loop, member);
                return;
            }
            std::vector<size_t> members(1, member);
            Ints open;
            while (!members.empty())
            {
                const size_t m = members.back();
                members.pop_back();
                if (state.usedMembers.at(m)) continue;
                state.usedMembers[m] = 1;
                open.push_back(loop.derivations.at(m));
                while (!open.empty())
                {
                    const int k = open.back();
                    open.pop_back();
                    if (k >= 0)
                    {
                        if (state.usedSteps.at(static_cast<size_t>(k))) continue;
                        state.usedSteps[static_cast<size_t>(k)] = 1;
                        open.push_back(loop.steps[static_cast<size_t>(k)].first);
                        open.push_back(loop.steps[static_cast<size_t>(k)].second);
                        continue;
                    }
                    const size_t p = static_cast<size_t>(-1 - k);
                    if (state.usedPremises.at(p)) continue;
                    state.usedPremises[p] = 1;
                    if (loop.premises[p].kind == Loop::Premise::hypothesis)
                        members.push_back(loop.premises[p].id);
                    else
                        need(loop.premises[p].id);
                }
            }
        }

#ifdef TRP_HAVE_CADICAL
        std::vector<Premise>
        Writer::premisesBefore(clauseid_t time)
        {
            std::vector<Premise> result;
            for (const auto& c : myClauses)
                if (c.first < time) result.push_back(premise(c.first));
            // (in the same order every time)
            std::sort(result.begin(), result.end(),
                    [](const Premise& a, const Premise& b) { return a.clause < b.clause; });
            return result;
        }

        void
        Writer::needSatMember(LoopState& state, const Loop& loop, size_t member)
        {
            const int goal = literal(loop.goal);
            if (!state.derivation)
            {
                // A loop found by a SAT solver: a solver is asked again,
                // with all clauses that were there
                state.derivation.reset(new Derivation());
                state.premises = premisesBefore(loop.time);
                for (size_t m = 0; m < loop.members.size(); ++m)
                {
                    Ints hypothesis = literals(loop.members[m]);
                    hypothesis.push_back(goal);
                    state.derivation->addMember(hypothesis, m, true);
                }
                state.derivation->addStepPremises(state.premises);
                for (const std::vector<Lit>& m : loop.members)
                {
                    Ints cube;
                    for (int l : literals(m)) cube.push_back(-now(l));
                    if (!state.derivation->solver.query(cube))
                        throw Failure("the SAT solver does not confirm a loop");
                }
                state.derivation->solver.finish();
            }
            std::vector<size_t> open(1, member);
            Derivation& d = *state.derivation;
            while (!open.empty())
            {
                const size_t m = open.back();
                open.pop_back();
                if (state.usedMembers.at(m)) continue;
                state.usedMembers[m] = 1;
                for (size_t i : d.mark(m))
                    if (d.references[i].member)
                        open.push_back(d.references[i].index);
            }
            needPremises(d, state.premises);
        }

        void
        Writer::needPremises(const Derivation& d, const std::vector<Premise>& premises)
        {
            for (size_t i = 0; i < d.usedPremises.size(); ++i)
            {
                if (!d.usedPremises[i] || d.references[i].member) continue;
                const Premise& p = premises[d.references[i].index];
                if (p.clause) need(p.clause);
                if (p.exclusion) needExclusion(p.exclusion - 1);
            }
        }

        void
        Writer::needInduction(clauseid_t note, size_t member)
        {
            const Induction& induction = myLog.inductions().at(note);
            std::unique_ptr<InvariantState>& state = myInvariants[note];
            if (!state)
            {
                state.reset(new InvariantState());
                myNodes.push_back(Node{induction.time, Node::induction, note});
                Invariant& invariant = state->invariant;
                for (clauseid_t p : induction.premises) invariant.premises.push_back(premise(p));
                for (const std::vector<Lit>& m : induction.members)
                    invariant.members.push_back(literals(m));
                invariant.solve(0);
            }
            state->invariant.use(member);
            needPremises(state->invariant);
        }

        void
        Writer::needPremises(const Invariant& invariant)
        {
            needPremises(invariant.consecution, invariant.premises);
            needPremises(invariant.initiation, invariant.premises);
            needPremises(invariant.deadEnds, invariant.premises);
            needPremises(invariant.exclusion, invariant.premises);
            // (last, as the others need exclusions)
            if (myWalk) needPremises(*myWalk, *myWalkPremises);
        }

        // a literal over the numbers of the counting rule
        int
        Writer::counterLiteral(int l) const
        {
            const int p = myCounter.at(static_cast<size_t>(std::abs(l)));
            return l > 0 ? p : -p;
        }

        void
        Writer::define(char kind, const Ints& current, const Ints& following,
                std::vector<Premise>& premises, clauseid_t eventuality)
        {
            myDefinitions.push_back(Definition{kind, current, following, eventuality, 0});
            Premise p;
            p.kind = kind;
            p.now = current;
            p.next = following;
            p.definition = myDefinitions.size();
            premises.push_back(p);
        }

        // Asks a solver about the exclusions of the loop walk, one after
        // another. They become premises, with names for their cubes
        void
        Writer::solveExclusions(const Counting& c, std::vector<Premise>& premises)
        {
            if (c.exclusions.empty()) return;
            myWalk.reset(new Derivation());
            myWalkPremises = &premises;
            size_t given = 0, queries = 0;
            for (const Counting::Exclusion& x : c.exclusions)
            {
                Exclusion e;
                e.goal = x.goal ? counterLiteral(x.goal) : 0;
                e.used = false;
                e.fact = 0;
                for (const std::vector<int>& cube : x.cubes)
                {
                    Ints all;
                    for (int l : cube) all.push_back(counterLiteral(l));
                    if (all.size() == 1)
                    {
                        e.clause.push_back(all[0]);
                        continue;
                    }
                    const int p = newProposition("cnt_p", myConjunctions.size());
                    myConjunctions[p] = all;
                    Ints last(1, p);
                    for (int l : all)
                    {
                        define('U', {-p, l}, {}, premises);
                        last.push_back(-l);
                    }
                    define('U', last, {}, premises);
                    e.clause.push_back(p);
                }
                myWalk->addStepPremises(premises, given);
                given = premises.size();
                e.firstQuery = queries;
                const auto ask = [&](int l) {
                    Ints query;
                    for (int k : e.clause) query.push_back(-now(k));
                    if (l) query.push_back(l);
                    if (!myWalk->solver.query(query))
                        throw Failure("the SAT solver does not confirm a loop of the walk");
                    ++queries;
                };
                ask(e.goal ? now(e.goal) : 0);
                if (e.goal)
                    for (int k : e.clause) ask(next(k));
                e.queries = queries - e.firstQuery;
                myExclusions.push_back(e);
                Premise p;
                p.now = e.clause;
                p.exclusion = myExclusions.size();
                premises.push_back(p);
                if (e.clause.empty()) break;    // a contradiction
            }
            myWalk->solver.finish();
        }

        void
        Writer::needExclusion(size_t exclusion)
        {
            std::vector<size_t> open(1, exclusion);
            while (!open.empty())
            {
                Exclusion& e = myExclusions.at(open.back());
                open.pop_back();
                if (e.used) continue;
                e.used = true;
                for (size_t q = 0; q < e.queries; ++q)
                    for (size_t i : myWalk->mark(e.firstQuery + q))
                    {
                        const Premise& p = myWalkPremises->at(myWalk->references[i].index);
                        if (p.exclusion) open.push_back(p.exclusion - 1);
                    }
            }
        }

        // The definitions of the counter and what follows from them. The
        // numbers of the rule become propositions here
        void
        Writer::solveCounting(const Counting& c, InvariantState& state)
        {
            Invariant& invariant = state.invariant;
            for (clauseid_t p : c.premises) invariant.premises.push_back(premise(p));
            myCounter.assign(1, 0);
            for (Lit p : c.propositions) myCounter.push_back(literal(p));
            const auto number = [this](int l) { return counterLiteral(l); };
            const size_t m = c.goals.size();
            if (c.own)
                for (size_t j = 0; j < m; ++j)
                {
                    const int w = newProposition("cnt_w", j), l = number(c.goals[j].first);
                    myCounter.push_back(w);
                    myGoals[w] = l;
                    for (const RawClause& v : myLog.eventualities())
                    {
                        if (literal(v.next[0]) != l) continue;
                        Ints u = literals(v.now);
                        u.push_back(l);
                        u.push_back(w);
                        define('U', u, Ints(), invariant.premises, v.id);
                    }
                    define('S', {-w}, {l, w}, invariant.premises);
                }
            solveExclusions(c, invariant.premises);
            if (c.rounds == 0)
            {
                // no counter: no initial state is left
                if (!myExclusions.empty() && myExclusions.back().clause.empty())
                {
                    needExclusion(myExclusions.size() - 1);
                }
                else
                {
                    invariant.start(std::vector<Ints>(1));
                    invariant.useStart(0);
                }
                needPremises(invariant);
                return;
            }
            const size_t e = myCounter.size();
            for (size_t j = 0; j < m; ++j) myCounter.push_back(newProposition("cnt_e", j));
            const size_t d = myCounter.size();
            for (size_t j = 0; j < m; ++j) myCounter.push_back(newProposition("cnt_d", j));
            const int q = newProposition("cnt_q", 0);
            myCounter.push_back(q);
            for (size_t i = 1; i <= c.rounds; ++i) myCounter.push_back(newProposition("cnt_c", i));
            const auto define = [this, &invariant](char kind, const Ints& current, const Ints& following) {
                this->define(kind, current, following, invariant.premises);
            };
            for (size_t j = 0; j < m; ++j)
            {
                const int l = number(c.goals[j].first), w = number(c.goals[j].second);
                const int ej = myCounter[e + j], dj = myCounter[d + j];
                define('U', {-ej, dj, -w, l}, {});
                define('U', {ej, -dj}, {});
                define('U', {ej, w}, {});
                define('U', {ej, -l}, {});
                define('U', {-q, ej}, {});
                define('I', {-dj}, {});
                define('S', {-ej, q}, {dj});
                define('S', {-q}, {-dj});
                define('S', {ej}, {-dj});
            }
            Ints all(1, q);
            for (size_t j = 0; j < m; ++j) all.push_back(-myCounter[e + j]);
            define('U', all, {});
            for (size_t i = 1; i <= c.rounds; ++i)
            {
                const int ci = myCounter[d + m + i], before = i > 1 ? myCounter[d + m + i - 1] : 0;
                define('I', {-ci}, {});
                define('S', {-ci}, {ci});
                define('S', i > 1 ? Ints{-before, -q} : Ints{-q}, {ci});
                define('S', {ci, q}, {-ci});
                if (i > 1) define('S', {ci, before}, {-ci});
            }
            for (const std::vector<int>& clause : c.invariant)
            {
                Ints member;
                for (int l : clause) member.push_back(number(l));
                invariant.members.push_back(member);
            }
            invariant.solve(myCounter.back());
            needPremises(invariant);
        }

        void
        Writer::needCounting(clauseid_t note)
        {
            const Counting& c = myLog.countings().at(note);
            std::unique_ptr<InvariantState>& state = myInvariants[note];
            if (state) return;
            state.reset(new InvariantState());
            myNodes.push_back(Node{c.time, Node::counting, note});
            solveCounting(c, *state);
        }

        void
        Writer::needConsequence(clauseid_t note, size_t member)
        {
            const Consequences& c = myLog.consequences().at(note);
            std::unique_ptr<ConsequenceState>& state = myConsequences[note];
            if (!state)
            {
                state.reset(new ConsequenceState());
                myNodes.push_back(Node{c.time, Node::consequences, note});
                state->premises = premisesBefore(c.time);
                state->usedMembers.assign(c.members.size(), 0);
                state->derivation.addStepPremises(state->premises);
                for (const RawClause& m : c.members)
                {
                    Ints cube;
                    for (int l : literals(m.now)) cube.push_back(-now(l));
                    for (int l : literals(m.next)) cube.push_back(-next(l));
                    if (!state->derivation.solver.query(cube))
                        throw Failure("the SAT solver does not confirm a clause");
                }
                state->derivation.solver.finish();
            }
            if (state->usedMembers.at(member)) return;
            state->usedMembers[member] = 1;
            state->derivation.mark(member);
            needPremises(state->derivation, state->premises);
        }
#else
        void
        Writer::needSatMember(LoopState&, const Loop&, size_t)
        {
            throw Failure("this needs a TRP++ built with CaDiCaL");
        }
        void
        Writer::needInduction(clauseid_t, size_t)
        {
            throw Failure("this needs a TRP++ built with CaDiCaL");
        }
        void
        Writer::needCounting(clauseid_t)
        {
            throw Failure("this needs a TRP++ built with CaDiCaL");
        }
        void
        Writer::needConsequence(clauseid_t, size_t)
        {
            throw Failure("this needs a TRP++ built with CaDiCaL");
        }
#endif // TRP_HAVE_CADICAL

        // DEFINITIONS
        void
        Writer::introduceWaiting(int w)
        {
            if (!myIntroduced.insert(w).second) return;
            const int l = declare(myGoals.at(w));
            const int n = declare(w);
            myFile.line("w " + std::to_string(n) + " " + std::to_string(l));
        }

        void
        Writer::introduceConjunction(int p)
        {
            if (!myIntroduced.insert(p).second) return;
            std::string line;
            for (int l : myConjunctions.at(p)) line += " " + std::to_string(declare(l));
            myFile.line("d " + std::to_string(declare(p)) + line + " 0");
        }

        long
        Writer::eventualityFact(clauseid_t id)
        {
            long& f = myEventualityFacts[id];
            if (f == 0)
            {
                const RawClause& c = *myEventualities.at(id);
                f = fact('i', 'E', literals(c.now), literals(c.next));
            }
            return f;
        }

        long
        Writer::waitingStep(int w)
        {
            long& f = myStepOf[w];
            if (f == 0)
            {
                introduceWaiting(w);
                f = fact('a', 'S', Ints(1, -w), Ints{myGoals.at(w), w});
            }
            return f;
        }

        long
        Writer::waitingUniversal(clauseid_t eventuality, int w)
        {
            long& f = myUniversalOf[std::make_pair(eventuality, w)];
            if (f == 0)
            {
                introduceWaiting(w);
                const long e = eventualityFact(eventuality);
                Ints c = literals(myEventualities.at(eventuality)->now);
                c.push_back(myGoals.at(w));
                c.push_back(w);
                f = fact('a', 'U', c, Ints(), " " + std::to_string(e));
            }
            return f;
        }

        long
        Writer::waitingSometime(int w)
        {
            long& f = mySometimeOf[w];
            if (f == 0)
            {
                introduceWaiting(w);
                f = fact('a', 'E', Ints(1, -w), Ints(1, myGoals.at(w)));
            }
            return f;
        }

        long
        Writer::waitingNever(int w)
        {
            long& f = myNeverOf[w];
            if (f == 0)
            {
                introduceWaiting(w);
                f = fact('a', 'E', Ints(), Ints(1, -w));
            }
            return f;
        }

        long
        Writer::definition(size_t k)
        {
            Definition& d = myDefinitions.at(k);
            if (d.fact == 0)
            {
                if (d.eventuality)
                    d.fact = waitingUniversal(d.eventuality, d.now.back());
                else if (d.kind == 'S' && myGoals.count(-d.now[0]) && d.next.size() == 2)
                    d.fact = waitingStep(-d.now[0]);
                else
                    d.fact = fact('a', d.kind, d.now, d.next);
            }
            return d.fact;
        }

        // OUTPUT
        void
        Writer::writeClause(clauseid_t id)
        {
            long& result = myClauseFacts.at(id);
            const RawClause c = raw(id);
            const Ints current = literals(c.now), following = literals(c.next);
            if (myInput.count(id))
            {
                result = fact('i', c.kind, current, following);
                return;
            }
            const Clause& clause = *myClauses.at(id);
            const Provenance& from = clause.getProvenance();
            Hints hints;
            char kind = c.kind;
            switch (from.rule)
            {
                case Provenance::resolvent:
                {
                    std::vector<long> facts;
                    if (const std::vector<clauseid_t>* reductions = clause.getReductions())
                        for (size_t i = reductions->size(); i-- > 0; )
                            facts.push_back(myClauseFacts.at((*reductions)[i]));
                    facts.push_back(myClauseFacts.at(from.first));
                    facts.push_back(myClauseFacts.at(from.second));
                    // the empty clause does not say whether it is an
                    // initial one
                    for (long f : facts)
                        if (current.empty() && following.empty()
                                && myFacts[static_cast<size_t>(f)].kind == 'I') kind = 'I';
                    for (long f : facts) candidate(hints, f, kind == 'I');
                    break;
                }
                case Provenance::augmentStep:
                    result = waitingStep(-current.at(0));
                    return;
                case Provenance::augmentUniversal:
                {
                    const RawClause& e = *myEventualities.at(from.first);
                    result = waitingUniversal(from.first, myWaiting.at(literal(e.next[0])));
                    return;
                }
                case Provenance::loopSingle:
                case Provenance::loopDfk:
                    result = myLoops.at(from.first).conclusions.at(from.second);
                    return;
                case Provenance::loopStep:
                {
                    const Loop& loop = myLog.loops().at(from.first);
                    candidate(hints, waitingStep(myWaiting.at(literal(loop.goal))), false);
                    candidate(hints, myLoops.at(from.first).conclusions.at(from.second), false);
                    break;
                }
                case Provenance::loopUniversalConclusion:
                {
                    const Loop& loop = myLog.loops().at(from.first);
                    candidate(hints, waitingUniversal(loop.eventuality,
                                myWaiting.at(literal(loop.goal))), false);
                    candidate(hints, myLoops.at(from.first).conclusions.at(from.second), false);
                    break;
                }
#ifdef TRP_HAVE_CADICAL
                case Provenance::note:
                    result = myLog.consequences().count(from.first)
                        ? myConsequences.at(from.first)->conclusions.at(from.second)
                        : myInvariants.at(from.first)->conclusions.at(from.second);
                    return;
#endif
                default:
                    throw Failure("clause " + std::to_string(id) + " (" + clause.getInfo()
                            + ") has no known origin");
            }
            result = step(kind, current, following, hints);
        }

        void
        Writer::writeLoop(clauseid_t number)
        {
            const Loop& loop = myLog.loops().at(number);
            LoopState& state = myLoops.at(number);
            const int goal = literal(loop.goal);
            const bool never = goal < 0 && myGoals.count(-goal);    // sometime(not w)
            const int w = never ? -goal : myWaiting.at(goal);
            const long e = never ? waitingNever(w) : waitingSometime(w);
            // Declarations are not allowed inside a block
            std::vector<Ints> members;
            for (const std::vector<Lit>& m : loop.members) members.push_back(literals(m));
            for (size_t m = 0; m < members.size(); ++m)
                if (state.usedMembers[m]) declareAll(members[m]);
#ifdef TRP_HAVE_CADICAL
            if (loop.sat)
            {
                declareLemmas(*state.derivation);
                prepareFacts(*state.derivation, state.premises);
            }
#endif
            myFile.line("l " + std::to_string(e));
            const long before = static_cast<long>(myFacts.size());
            std::vector<long> hypotheses(members.size(), 0), derived(members.size(), 0);
            for (size_t m = 0; m < members.size(); ++m)
            {
                if (!state.usedMembers[m]) continue;
                const std::string clause = text('S', Ints(), members[m]).substr(4);
                Ints hypothesis(members[m]);
                hypothesis.push_back(goal);
                hypotheses[m] = newFact('S', Ints(), hypothesis);
                myFile.line("h " + std::to_string(hypotheses[m]) + " " + clause);
            }
            if (loop.sat)
            {
#ifdef TRP_HAVE_CADICAL
                const std::vector<long> lemmas =
                    writeLemmas(*state.derivation, state.premises, hypotheses, 'S', 'S');
                for (size_t m = 0; m < members.size(); ++m)
                    if (state.usedMembers[m])
                        derived[m] = lemmas[static_cast<size_t>(state.derivation->solver.answer(m))];
#endif
            }
            else
            {
                // The steps again, from the members instead of the
                // candidates before them. A member can be smaller than the
                // candidate it stands for: then a pivot may be missing, and the
                // clause without it is the resolvent.
                std::vector<long> facts(loop.steps.size(), 0);
                const auto hint = [&](int k) {
                    if (k >= 0) return facts[static_cast<size_t>(k)];
                    const Loop::Premise& p = loop.premises[static_cast<size_t>(-1 - k)];
                    if (p.kind == Loop::Premise::hypothesis) return hypotheses.at(p.id);
                    return p.next ? -myClauseFacts.at(p.id) : myClauseFacts.at(p.id);
                };
                const auto clauseOf = [&](long h) {
                    const FactInfo& f = myFacts[static_cast<size_t>(std::labs(h))];
                    Ints c(myPool.begin() + static_cast<long>(f.begin), myPool.begin() + static_cast<long>(f.end));
                    if (h < 0)
                        for (int& l : c) l = later(l);
                    return c;
                };
                const auto write = [&](const Ints& clause, const Hints& hints) {
                    Ints current, following;
                    for (int l : clause) (l % 2 ? following : current).push_back(l / 2);
                    return step('S', current, following, hints);
                };
                for (size_t k = 0; k < loop.steps.size(); ++k)
                {
                    if (!state.usedSteps[k]) continue;
                    const long first = hint(loop.steps[k].first), second = hint(loop.steps[k].second);
                    const int pivot = next(literal(loop.steps[k].pivot));
                    const Ints a = clauseOf(first), b = clauseOf(second);
                    // (a missing pivot: only below a hypothesis, so never a
                    // universal clause)
                    if (std::find(a.begin(), a.end(), pivot) == a.end()) { facts[k] = first; continue; }
                    if (std::find(b.begin(), b.end(), -pivot) == b.end()) { facts[k] = second; continue; }
                    Ints c;
                    for (int l : a) if (l != pivot) c.push_back(l);
                    for (int l : b) if (l != -pivot) c.push_back(l);
                    sortUnique(c);
                    facts[k] = write(c, Hints{first, second});
                }
                for (size_t m = 0; m < members.size(); ++m)
                {
                    if (!state.usedMembers[m]) continue;
                    derived[m] = hint(loop.derivations[m]);
                    // a clause from outside may be of another kind
                    if (derived[m] < before)
                    {
                        const Ints c = clauseOf(derived[m]);
                        derived[m] = write(c, Hints(1, derived[m]));
                    }
                }
            }
            for (size_t m = 0; m < members.size(); ++m)
                if (state.usedMembers[m])
                    myFile.line("p " + std::to_string(hypotheses[m]) + " " + std::to_string(derived[m]));
            for (size_t m = 0; m < members.size(); ++m)
            {
                if (!state.usedMembers[m]) continue;
                Ints clause(members[m]);
                if (!never)
                {
                    // (a literal loop has both already)
                    for (int l : {goal, -w})
                        if (std::find(clause.begin(), clause.end(), l) == clause.end())
                            clause.push_back(l);
                }
                state.conclusions[m] = newFact('U', clause, Ints());
                myFile.line("c " + std::to_string(state.conclusions[m])
                        + " " + text('U', clause, Ints()).substr(2)
                        + " " + std::to_string(hypotheses[m]) + " 0");
            }
            myFile.line("e");
        }

#ifdef TRP_HAVE_CADICAL
        // makes the facts of the definitions used (not allowed in a block)
        void
        Writer::prepareFacts(const Derivation& d, const std::vector<Premise>& premises)
        {
            for (size_t i = 0; i < d.usedPremises.size(); ++i)
                if (d.usedPremises[i] && !d.references[i].member)
                    premiseFact(premises[d.references[i].index]);
        }

        void
        Writer::declareLemmas(const Derivation& d)
        {
            for (size_t k = 0; k < d.usedLemmas.size(); ++k)
                if (d.usedLemmas[k])
                    for (int l : d.solver.lemmas()[k].literals) declare(l / 2);
        }

        // The lemmas used, as facts of the given kind, answers to queries of another
        // one (if they have no literals at the next moment); members: the facts of the members (or of the dead ends)
        std::vector<long>
        Writer::writeLemmas(const Derivation& d, const std::vector<Premise>& premises,
                const std::vector<long>& members, char kind, char answerKind)
        {
            std::vector<long> facts(d.solver.lemmas().size(), 0);
            writeLemmas(d, premises, members, kind, answerKind, 0, facts.size(), facts);
            return facts;
        }

        // the same for some of the lemmas
        void
        Writer::writeLemmas(const Derivation& d, const std::vector<Premise>& premises,
                const std::vector<long>& members, char kind, char answerKind,
                size_t begin, size_t end, std::vector<long>& facts)
        {
            const std::vector<SatProof::Lemma>& lemmas = d.solver.lemmas();
            for (size_t k = begin; k < std::min(end, d.usedLemmas.size()); ++k)
            {
                if (!d.usedLemmas[k]) continue;
                const SatProof::Lemma& lemma = lemmas[k];
                Hints hints;
                for (int from : lemma.from)
                {
                    if (from < 0)
                    {
                        hints.push_back(facts[static_cast<size_t>(-1 - from)]);
                        continue;
                    }
                    const Reference& r = d.references[static_cast<size_t>(from)];
                    if (r.member)
                        hints.push_back(members.at(r.index));
                    else
                    {
                        const long f = premiseFact(premises[r.index]);
                        hints.push_back(r.next ? -f : f);
                    }
                }
                Ints current, following;
                for (int l : lemma.literals) (l % 2 ? following : current).push_back(l / 2);
                const bool answer = d.solver.isAnswer(static_cast<int>(k)) && following.empty();
                facts[k] = step(answer ? answerKind : kind, current, following, hints);
            }
        }

        // The exclusions used, in their order: a lemma may rest on those
        // before it
        void
        Writer::writeExclusions()
        {
            if (!myWalk) return;
            const Derivation& d = *myWalk;
            const std::vector<long> none;
            std::vector<long> facts(d.solver.lemmas().size(), 0);
            size_t written = 0;
            for (Exclusion& e : myExclusions)
            {
                if (!e.used) continue;
                std::vector<long> answers;
                size_t end = written;
                for (size_t q = 0; q < e.queries; ++q)
                    end = std::max(end, static_cast<size_t>(d.solver.answer(e.firstQuery + q)) + 1);
                writeLemmas(d, *myWalkPremises, none, 'S', 'U', written, end, facts);
                written = end;
                for (size_t q = 0; q < e.queries; ++q)
                    answers.push_back(facts[static_cast<size_t>(d.solver.answer(e.firstQuery + q))]);
                if (e.goal == 0)
                {
                    e.fact = answers[0];
                    continue;
                }
                // The goal comes again and again: a loop for it, with the
                // clause as its only member
                long comes = 0;
                if (e.goal < 0 && myGoals.count(-e.goal))
                    comes = waitingNever(-e.goal);
                else
                    for (const RawClause& v : myLog.eventualities())
                        if (comes == 0 && v.now.empty() && literal(v.next[0]) == e.goal)
                            comes = eventualityFact(v.id);
                if (comes == 0) throw Failure("a loop of the walk for a literal that need not come");
                declareAll(e.clause);
                myFile.line("l " + std::to_string(comes));
                Ints hypothesis(e.clause);
                hypothesis.push_back(e.goal);
                const std::string clause = text('U', e.clause, Ints()).substr(2);
                const long h = newFact('S', Ints(), hypothesis);
                myFile.line("h " + std::to_string(h) + " " + clause);
                Hints hints{h, -answers[0]};
                hints.insert(hints.end(), answers.begin() + 1, answers.end());
                const long derived = step('S', e.clause, Ints(), hints);
                myFile.line("p " + std::to_string(h) + " " + std::to_string(derived));
                e.fact = newFact('U', e.clause, Ints());
                myFile.line("c " + std::to_string(e.fact) + " " + clause + " " + std::to_string(h) + " 0");
                myFile.line("e");
            }
        }

        // The facts for the queries of Invariant::start
        std::vector<long>
        Writer::writeStart(const Invariant& v)
        {
            // initial states: those without a successor first
            prepareFacts(v.deadEnds, v.premises);
            prepareFacts(v.initiation, v.premises);
            const std::vector<long> none;
            const std::vector<long> excluded = writeLemmas(v.deadEnds, v.premises, none, 'S', 'U');
            std::vector<long> ends;
            for (size_t k = 0; k < v.ends; ++k)
                ends.push_back(excluded.empty() ? 0
                        : excluded[static_cast<size_t>(v.deadEnds.solver.answer(k))]);
            return writeLemmas(v.initiation, v.premises, ends, 'I', 'I');
        }

        void
        Writer::writeInvariant(InvariantState& state)
        {
            Invariant& v = state.invariant;
            state.conclusions.assign(v.members.size(), 0);
            const std::vector<long> initial = writeStart(v);
            if (std::find(v.usedMembers.begin(), v.usedMembers.end(), 1) == v.usedMembers.end())
                return;
            prepareFacts(v.consecution, v.premises);
            declareLemmas(v.consecution);
            std::vector<long> hypotheses(v.members.size(), 0);
            for (size_t j = 0; j < v.members.size(); ++j)
                if (v.usedMembers[j]) declareAll(v.members[j]);
            myFile.line("n");
            for (size_t j = 0; j < v.members.size(); ++j)
            {
                if (!v.usedMembers[j]) continue;
                hypotheses[j] = newFact('S', v.members[j], Ints());
                myFile.line("h " + std::to_string(hypotheses[j]) + " "
                        + text('U', v.members[j], Ints()).substr(2));
            }
            const std::vector<long> preserved =
                writeLemmas(v.consecution, v.premises, hypotheses, 'S', 'S');
            for (size_t j = 0; j < v.members.size(); ++j)
                if (v.usedMembers[j])
                    myFile.line("p " + std::to_string(hypotheses[j]) + " "
                            + std::to_string(initial[static_cast<size_t>(
                                    v.initiation.solver.answer(j))]) + " "
                            + std::to_string(preserved[static_cast<size_t>(
                                    v.consecution.solver.answer(j))]));
            for (size_t j = 0; j < v.members.size(); ++j)
            {
                if (!v.usedMembers[j]) continue;
                state.conclusions[j] = newFact('U', v.members[j], Ints());
                myFile.line("c " + std::to_string(state.conclusions[j]) + " "
                        + text('U', v.members[j], Ints()).substr(2) + " "
                        + std::to_string(hypotheses[j]) + " 0");
            }
            myFile.line("e");
        }

        void
        Writer::writeConsequences(const Consequences& c, ConsequenceState& state)
        {
            prepareFacts(state.derivation, state.premises);
            const std::vector<long> lemmas = writeLemmas(state.derivation, state.premises,
                    std::vector<long>(), 'S', 'U');
            state.conclusions.assign(c.members.size(), 0);
            for (size_t m = 0; m < c.members.size(); ++m)
            {
                if (!state.usedMembers[m]) continue;
                // the solver's answer can be a smaller clause
                const long answer = lemmas[static_cast<size_t>(state.derivation.solver.answer(m))];
                const FactInfo& f = myFacts[static_cast<size_t>(answer)];
                const RawClause& member = c.members[m];
                state.conclusions[m] = f.end - f.begin == member.now.size() + member.next.size() ? answer
                    : step(member.kind, literals(member.now), literals(member.next), Hints(1, answer));
            }
        }

        // returns the empty clause
        long
        Writer::writeCounting(const Counting& c, InvariantState& state)
        {
            writeExclusions();
            if (c.rounds == 0)
            {
                if (!myExclusions.empty() && myExclusions.back().clause.empty())
                    return myExclusions.back().fact;
                const Invariant& start = state.invariant;
                return writeStart(start).at(static_cast<size_t>(start.initiation.solver.answer(0)));
            }
            const size_t m = c.goals.size();
            const size_t e = 1 + c.propositions.size() + (c.own ? m : 0);
            std::string line = "k " + std::to_string(c.rounds);
            for (size_t j = 0; j < m; ++j)
            {
                const int l = c.goals[j].first;
                const int w = myCounter.at(static_cast<size_t>(c.goals[j].second));
                introduceWaiting(w);
                const int p = myCounter.at(static_cast<size_t>(std::abs(l)));
                line += " " + std::to_string(declare(l > 0 ? p : -p)) + " " + std::to_string(declare(w))
                    + " " + std::to_string(declare(myCounter[e + j]))
                    + " " + std::to_string(declare(myCounter[e + m + j]));
            }
            line += " 0";
            for (size_t i = e + 2 * m; i < myCounter.size(); ++i)
                line += " " + std::to_string(declare(myCounter[i]));
            myFile.line(line + " 0");

            writeInvariant(state);
            const Invariant& v = state.invariant;
            const int last = myCounter.back();
            const std::vector<long> lemmas =
                writeLemmas(v.exclusion, v.premises, state.conclusions, 'S', 'U');
            const long excluded = lemmas[static_cast<size_t>(v.exclusion.solver.answer(0))];
            // the last counter value comes and never comes: a loop in true
            const long comes = fact('a', 'E', Ints(), Ints(1, last));
            myFile.line("l " + std::to_string(comes));
            const long hypothesis = newFact('S', Ints(), Ints(1, last));
            myFile.line("h " + std::to_string(hypothesis) + " 0");
            const long derived = step('S', Ints(), Ints(), Hints{hypothesis, -excluded});
            myFile.line("p " + std::to_string(hypothesis) + " " + std::to_string(derived));
            const long empty = newFact('U', Ints(), Ints());
            myFile.line("c " + std::to_string(empty) + " 0 " + std::to_string(hypothesis) + " 0");
            myFile.line("e");
            return empty;
        }
#endif // TRP_HAVE_CADICAL

        void
        Writer::finish(long contradiction)
        {
            myFile.line("q " + std::to_string(contradiction));
            myFile.finish();
        }

        unsigned long
        Writer::refutation()
        {
            const PClause empty = myLog.getContradiction();
            if (!empty || empty->size() != 0)
                throw Failure("the log has no empty clause");
            for (const PClause& c : myLog.clauses()) myClauses[c->getId()] = c.get();
            myClauses[empty->getId()] = empty.get();
            for (const std::pair<Lit, Lit>& w : myLog.waiting())
            {
                const int l = literal(w.second), n = literal(w.first);
                myWaiting[l] = n;
                myGoals[n] = l;
            }
            need(empty->getId());
            while (!myOpen.empty())
            {
                const clauseid_t id = myOpen.back();
                myOpen.pop_back();
                follow(id);
            }
            std::sort(myNodes.begin(), myNodes.end());
            for (const Node& n : myNodes)
            {
                switch (n.type)
                {
                    case Node::clause:
                        writeClause(n.id);
                        break;
                    case Node::loop:
                        writeLoop(n.id);
                        break;
#ifdef TRP_HAVE_CADICAL
                    case Node::induction:
                        writeInvariant(*myInvariants.at(n.id));
                        break;
                    case Node::counting:
                    {
                        const long f = writeCounting(myLog.countings().at(n.id), *myInvariants.at(n.id));
                        myInvariants.at(n.id)->conclusions.assign(1, f);
                        break;
                    }
                    case Node::consequences:
                        writeConsequences(myLog.consequences().at(n.id), *myConsequences.at(n.id));
                        break;
#else
                    default:
                        break;
#endif
                }
            }
            finish(myClauseFacts.at(empty->getId()));
            return myFacts.size() - 1;
        }

        unsigned long
        Writer::counting(const Counting& c)
        {
#ifdef TRP_HAVE_CADICAL
            InvariantState state;
            solveCounting(c, state);
            for (const Node& n : myNodes) writeClause(n.id);
            finish(writeCounting(c, state));
            return myFacts.size() - 1;
#else
            (void)c;
            throw Failure("this needs a TRP++ built with CaDiCaL");
#endif
        }
    } // namespace

    // One kind of exception for everything that can go wrong
    template<typename F>
    static unsigned long
    guarded(F f)
    {
        try
        {
            return f();
        }
        catch (const std::bad_alloc&)
        {
            throw Failure("not enough memory");
        }
        catch (const std::out_of_range&)
        {
            throw Failure("the log of the search is incomplete");
        }
    }

    void
    prepareFiles(const std::vector<Output>& outputs, const std::vector<OtherFile>& others)
    {
        const auto refuse = [](const Output& output, const std::string& why)
        { throw Failure(std::string(output.option) + ": " + why); };
        // first look at all of them, then change something
        for (size_t i = 0; i < outputs.size(); ++i)
        {
            const Output& output = outputs[i];
            if (output.name.empty()) continue;
            for (const OtherFile& other : others)
                if (!other.name.empty() && isSameFile(output.name, other.name))
                    refuse(output, output.name + " is the " + other.what);
            for (size_t j = i + 1; j < outputs.size(); ++j)
                if (!outputs[j].name.empty() && isSameFile(output.name, outputs[j].name))
                    refuse(output, output.name + " is the file for " + outputs[j].option);
            if (isSpecial(output.name))
            {
                struct stat s;
                if (stat(output.name.c_str(), &s) == 0 && S_ISDIR(s.st_mode))
                    refuse(output, output.name + " is a directory");
                // (a pipe is not opened: that would wait for its reader)
                if (access(output.name.c_str(), W_OK) != 0)
                    refuse(output, "cannot write " + output.name + ": " + std::strerror(errno));
                continue;
            }
            const Output* same = 0;
            try
            {
                const File test(output.name);
                for (size_t j = i + 1; j < outputs.size(); ++j)
                    if (!outputs[j].name.empty() && test.isAlso(outputs[j].name))
                        same = &outputs[j];
            }
            catch (const Failure& e)
            {
                refuse(output, e.what());
            }
            if (same)
                refuse(output, output.name + " and " + same->name + ", the file for "
                        + same->option + ", are names of the same file here");
        }
        for (const Output& output : outputs)
            if (!output.name.empty() && !isSpecial(output.name))
                std::remove(output.name.c_str());
    }

    void
    writeText(const std::string& text, const std::string& file)
    {
        File out(file);
        out.text(text);
        out.finish();
    }

    unsigned long
    writeRefutation(const Log& log, const std::string& file)
    {
        return guarded([&]() { return Writer(log, file, false).refutation(); });
    }

    unsigned long
    writeEmptyInput(const std::string& file)
    {
        File out(file);
        out.line("trp-proof 1");
        out.line("i 1 I 0");
        out.line("q 1");
        out.finish();
        return 1;
    }

    unsigned long
    writeCounting(const Log& log, const Counting& counting, const std::string& file)
    {
        return guarded([&]() { return Writer(log, file, true).counting(counting); });
    }

    unsigned long
    writeModel(const Log& log, const Model& model, const std::string& file)
    {
        if (!satisfies(model, log))
            throw Failure("the model found is wrong; THIS IS AN ERROR IN THE PROVER");
        File out(file);
        out.line("trp-model 1");
        for (size_t p = 0; p < model.names.size(); ++p)
            out.line("v " + std::to_string(p + 1) + " " + model.names[p]);
        for (const std::vector<bool>& s : model.states)
        {
            std::string line = "s";
            for (size_t p = 0; p < s.size(); ++p)
                line += (s[p] ? " " : " -") + std::to_string(p + 1);
            out.line(line + " 0");
        }
        out.line("b " + std::to_string(model.loop));
        out.finish();
        return model.states.size();
    }
} // namespace Proofs
