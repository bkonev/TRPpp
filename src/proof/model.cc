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
#include "model.h"
#include "writer.h"
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <map>
#include <set>
#include <unordered_map>
#ifdef TRP_HAVE_CADICAL
#include <cadical.hpp>
#endif

namespace Proofs
{
    bool
    satisfies(const Model& model, const Log& log)
    {
        std::unordered_map<std::string, size_t> index;
        for (size_t p = 0; p < model.names.size(); ++p) index[model.names[p]] = p;
        const size_t n = model.states.size();
        if (model.loop >= n) return false;
        // a proposition that the model does not have is false
        std::map<Lit, size_t> known;
        for (const auto& name : log.names())
        {
            const auto p = index.find(name.second);
            if (p != index.end()) known[name.first] = p->second;
        }
        const auto one = [&](Lit l, size_t i) {
            const auto p = known.find(std::abs(l));
            return (p != known.end() && model.states[i][p->second]) == (l > 0);
        };
        const auto some = [&](const std::vector<Lit>& c, size_t i) {
            for (Lit l : c)
                if (one(l, i)) return true;
            return false;
        };
        for (const RawClause& c : log.input())
        {
            const size_t end = c.kind == 'I' ? 1 : n;
            for (size_t i = 0; i < end; ++i)
                if (!some(c.now, i) && !(c.kind == 'S'
                            && some(c.next, i + 1 < n ? i + 1 : model.loop))) return false;
        }
        for (const RawClause& c : log.eventualities())
        {
            bool inLoop = false;
            for (size_t i = model.loop; i < n; ++i) inLoop = inLoop || one(c.next[0], i);
            if (inLoop) continue;
            bool later = false;
            for (size_t i = n; i-- > 0; )
            {
                later = later || one(c.next[0], i);
                if (!later && !some(c.now, i)) return false;
            }
        }
        return true;
    }

#ifdef TRP_HAVE_CADICAL
    namespace
    {
        typedef std::vector<bool> State;

        class Builder
        {
        public:
            Builder(const Log& log, const std::vector<RawClause>& saturated, bool (*stop)());

            Model
            build();

        private:
            // clauses over the literals +-(p + 1) of our own numbers
            struct Clause3
            {
                char kind;
                std::vector<int> now, next;
            };

            struct Terminator : public CaDiCaL::Terminator
            {
                bool (*stop)();
                bool terminate() override { return stop(); }
            };

            const Log& myLog;
            Terminator myTerminator;
            CaDiCaL::Solver mySolver;
            long myLiterals = 0;                    // given to the solver
            std::vector<Lit> mySymbols;
            std::unordered_map<Lit, int> myNumbers;
            std::vector<Clause3> myBase;            // input, augmentation and lemmas
            std::vector<Clause3> mySaturated;
            std::vector<char> myIsLemma;            // of mySaturated
            std::vector<std::pair<int, int>> myGoals;   // (w, l)
            std::vector<int> myKey;                 // propositions that identify a state

            std::vector<std::vector<int>> myX;      // of a step and proposition
            std::vector<std::vector<int>> myReached;    // of a goal and step

            std::vector<State> myPath;
            std::map<State, size_t> myTable;        // key -> position after it
            std::vector<long> myLast;               // position of a goal, -1: none
            bool myClosed = false;
            size_t myLoop = 0;

            void
            poll() const
            {
                if (myTerminator.stop()) throw Failure("no model: out of time");
            }
            int
            newVariable() { return mySolver.declare_one_more_variable(); }
            int
            number(Lit l);
            Clause3
            convert(char kind, const std::vector<Lit>& now, const std::vector<Lit>& next);
            int
            at(size_t d, int l) const
            { return l > 0 ? myX[d][static_cast<size_t>(l) - 1] : -myX[d][static_cast<size_t>(-l) - 1]; }
            static bool
            holds(int l, const State& s) { return s[static_cast<size_t>(std::abs(l)) - 1] == (l > 0); }
            static bool
            holds(const std::vector<int>& c, const State& s)
            {
                for (int l : c)
                    if (holds(l, s)) return true;
                return false;
            }
            bool
            fulfilled(size_t goal, const State& s) const
            { return !holds(myGoals[goal].first, s) || holds(myGoals[goal].second, s); }
            void
            add(const Clause3& c, size_t d);
            void
            extend(size_t steps);
            State
            stateAt(size_t d);
            State
            key(const State& s) const
            {
                State k;
                for (int p : myKey) k.push_back(s[static_cast<size_t>(p)]);
                return k;
            }
            // adds the clauses of A that the states violate (from: the first state
            // that has not been checked before); false if there are any
            bool
            check(const std::vector<State>& states, size_t from);
            template<typename Assume, typename Upto>
            bool
            solve(Assume assume, Upto upto, std::vector<State>& states);
            void
            append(const State& s);
            void
            reach(const std::vector<size_t>& missing, size_t first);
            void
            way(const std::vector<size_t>& anchors, size_t steps);
        };

        Builder::Builder(const Log& log, const std::vector<RawClause>& saturated, bool (*stop)())
        : myLog(log)
        {
            myTerminator.stop = stop;
            mySolver.set("factor", 0);
            mySolver.connect_terminator(&myTerminator);
            std::map<Lit, Lit> waitingOf;
            for (const std::pair<Lit, Lit>& w : log.waiting()) waitingOf[w.second] = w.first;
            for (const RawClause& c : log.input())
                myBase.push_back(convert(c.kind, c.now, c.next));
            std::set<int> keys;
            for (const Clause3& c : myBase)
                if (c.kind == 'S')
                    for (int l : c.now) keys.insert(std::abs(l) - 1);
            for (const RawClause& c : log.eventualities())
            {
                const Lit l = c.next[0], w = waitingOf.at(l);
                std::vector<Lit> clause(c.now);
                clause.push_back(l);
                clause.push_back(w);
                myBase.push_back(convert('U', clause, std::vector<Lit>()));
            }
            for (const std::pair<Lit, Lit>& w : log.waiting())
            {
                myBase.push_back(convert('S', {-w.first}, {w.second, w.first}));
                myGoals.push_back(std::make_pair(number(w.first), number(w.second)));
                keys.insert(number(w.first) - 1);
            }
            for (const RawClause& c : saturated)
                if (c.kind != 'I') mySaturated.push_back(convert(c.kind, c.now, c.next));
            myIsLemma.assign(mySaturated.size(), 0);
            myKey.assign(keys.begin(), keys.end());
            myReached.resize(myGoals.size());
            myLast.assign(myGoals.size(), -1);
        }

        int
        Builder::number(Lit l)
        {
            const Lit symbol = std::abs(l);
            const auto known = myNumbers.find(symbol);
            int p;
            if (known == myNumbers.end())
            {
                mySymbols.push_back(symbol);
                p = static_cast<int>(mySymbols.size());
                myNumbers[symbol] = p;
            }
            else
            {
                p = known->second;
            }
            return l > 0 ? p : -p;
        }

        Builder::Clause3
        Builder::convert(char kind, const std::vector<Lit>& now, const std::vector<Lit>& next)
        {
            Clause3 c;
            c.kind = kind;
            for (Lit l : now) c.now.push_back(number(l));
            for (Lit l : next) c.next.push_back(number(l));
            return c;
        }

        // the clause at step d (a step clause: from step d - 1)
        void
        Builder::add(const Clause3& c, size_t d)
        {
            if (c.kind == 'I' || (c.kind == 'S' && d == 0)) return;
            const size_t from = c.kind == 'S' ? d - 1 : d;
            for (int l : c.now) mySolver.add(at(from, l));
            for (int l : c.next) mySolver.add(at(d, l));
            mySolver.add(0);
            myLiterals += static_cast<long>(c.now.size() + c.next.size());
        }

        void
        Builder::extend(size_t steps)
        {
            if (myX.size() > steps) return;
            const size_t known = myX.size();
            const int more = static_cast<int>((steps + 1 - known) * (mySymbols.size() + myGoals.size()));
            int variable = mySolver.declare_more_variables(more) - more;
            while (myX.size() <= steps)
            {
                poll();
                if (myLiterals > 200000000)
                    throw Failure("no model: the way to an eventuality is too long");
                const size_t d = myX.size();
                myX.push_back(std::vector<int>());
                for (size_t p = 0; p < mySymbols.size(); ++p) myX[d].push_back(++variable);
                for (const Clause3& c : myBase) add(c, d);
                for (size_t g = 0; g < myGoals.size(); ++g)
                {
                    const int r = ++variable;
                    myReached[g].push_back(r);
                    mySolver.clause(-r, -at(d, myGoals[g].first), at(d, myGoals[g].second));
                }
            }
            // Not to wait without a reason. (After all clauses: the first
            // phase after a new variable makes the solver copy its tables)
            for (size_t d = known; d <= steps; ++d)
                for (const std::pair<int, int>& g : myGoals) mySolver.phase(-at(d, g.first));
        }

        State
        Builder::stateAt(size_t d)
        {
            State s;
            for (int v : myX[d]) s.push_back(mySolver.val(v) > 0);
            return s;
        }

        bool
        Builder::check(const std::vector<State>& states, size_t from)
        {
            bool good = true;
            for (size_t k = 0; k < mySaturated.size(); ++k)
            {
                if (myIsLemma[k]) continue;
                const Clause3& c = mySaturated[k];
                bool violated = false;
                for (size_t i = from; i < states.size() && !violated; ++i)
                    violated = c.kind == 'U' ? !holds(c.now, states[i])
                        : i > 0 && !holds(c.now, states[i - 1]) && !holds(c.next, states[i]);
                if (!violated) continue;
                good = false;
                myIsLemma[k] = 1;
                myBase.push_back(c);
                poll();
                for (size_t d = 0; d < myX.size(); ++d) add(c, d);
            }
            return good;
        }

        // Asks for a path from step 0; assume gives the assumptions and the
        // constraint, upto says how many steps of the path to keep. The
        // states kept, with that of step 0, satisfy A.
        template<typename Assume, typename Upto>
        bool
        Builder::solve(Assume assume, Upto upto, std::vector<State>& states)
        {
            while (true)
            {
                assume();
                const int result = mySolver.solve();
                if (result == 20) return false;
                if (result != 10) throw Failure("no model: out of time");
                states.assign(1, stateAt(0));
                upto(states);
                if (check(states, myPath.empty() ? 0 : 1)) return true;
            }
        }

        void
        Builder::append(const State& s)
        {
            if (myClosed) return;
            const size_t e = myPath.size();
            myPath.push_back(s);
            size_t fulfilledFrom = e;   // every goal holds at or after it
            for (size_t g = 0; g < myGoals.size(); ++g)
            {
                if (fulfilled(g, s)) myLast[g] = static_cast<long>(e);
                fulfilledFrom = myLast[g] < 0 ? 0
                    : std::min(fulfilledFrom, static_cast<size_t>(myLast[g]));
            }
            // The state before position i has the same key: then what may
            // follow it, p_i, may follow s too
            const auto known = myTable.insert(std::make_pair(key(s), e + 1));
            if (!known.second && known.first->second <= fulfilledFrom)
            {
                myClosed = true;
                myLoop = known.first->second;
            }
        }

        // adds a way to a state (at least first steps on) with one of the
        // goals, or just one more step if there are none
        void
        Builder::reach(const std::vector<size_t>& missing, size_t first)
        {
            const State from = myPath.back();
            std::vector<State> states;
            for (size_t steps = std::max(missing.empty() ? size_t(1) : size_t(4), myX.size() - 1); ; steps *= 2)
            {
                extend(steps);
                const auto assume = [&]() {
                    for (size_t p = 0; p < from.size(); ++p)
                        mySolver.assume(from[p] ? myX[0][p] : -myX[0][p]);
                    if (missing.empty()) return;
                    for (size_t g : missing)
                        for (size_t d = first; d <= steps; ++d) mySolver.constrain(myReached[g][d]);
                    mySolver.constrain(0);
                };
                const auto upto = [&](std::vector<State>& path) {
                    for (size_t d = 0; d <= steps; ++d)
                    {
                        if (d > 0) path.push_back(stateAt(d));
                        // A query costs as much as the solver has steps, and
                        // any path through W is as good as another: when
                        // there are many steps, use them all
                        if (d < first || steps >= 64) continue;
                        if (missing.empty()) return;
                        for (size_t g : missing)
                            if (fulfilled(g, path.back())) return;
                    }
                };
                if (solve(assume, upto, states)) break;
                if (missing.empty())
                    throw Failure("no model: the saturated clause set has a state without "
                            "a successor; THIS IS AN ERROR IN THE PROVER");
            }
            for (size_t i = 1; i < states.size(); ++i)
            {
                poll();
                append(states[i]);
            }
        }

        // tries to close the loop with a way to a state like one of the anchors
        void
        Builder::way(const std::vector<size_t>& anchors, size_t steps)
        {
            const State from = myPath.back();
            extend(steps);
            std::vector<int> targets;
            std::vector<State> keys;
            for (size_t a : anchors)
            {
                keys.push_back(key(myPath[a]));
                int variable = mySolver.declare_more_variables(static_cast<int>(steps))
                    - static_cast<int>(steps);
                for (size_t d = 1; d <= steps; ++d)
                {
                    const int t = ++variable;
                    targets.push_back(t);
                    for (size_t k = 0; k < myKey.size(); ++k)
                    {
                        const int x = myX[d][static_cast<size_t>(myKey[k])];
                        mySolver.clause(-t, keys.back()[k] ? x : -x);
                    }
                }
            }
            const State& last = myPath[anchors.back()];
            for (size_t d = 1; d <= steps; ++d)
                for (size_t p = 0; p < last.size(); ++p)
                    mySolver.phase(last[p] ? myX[d][p] : -myX[d][p]);
            std::vector<State> states;
            const bool found = solve([&]() {
                    for (size_t p = 0; p < from.size(); ++p)
                        mySolver.assume(from[p] ? myX[0][p] : -myX[0][p]);
                    for (int t : targets) mySolver.constrain(t);
                    mySolver.constrain(0);
                }, [&](std::vector<State>& path) {
                    for (size_t d = 1; d <= steps; ++d)
                    {
                        path.push_back(stateAt(d));
                        if (std::find(keys.begin(), keys.end(), key(path.back())) != keys.end())
                            return;
                    }
                }, states);
            for (size_t d = 1; d <= steps; ++d)
            {
                for (int v : myX[d]) mySolver.unphase(v);
                for (const std::pair<int, int>& g : myGoals) mySolver.phase(-at(d, g.first));
            }
            for (int t : targets) mySolver.clause(-t);
            if (found)
                for (size_t i = 1; i < states.size(); ++i) append(states[i]);
        }

        Model
        Builder::build()
        {
            extend(0);
            const int initial = newVariable();
            for (const RawClause& c : myLog.input())
            {
                if (c.kind != 'I') continue;
                mySolver.add(-initial);
                for (Lit l : c.now) mySolver.add(at(0, number(l)));
                mySolver.add(0);
            }
            std::vector<State> states;
            if (!solve([&]() { mySolver.assume(initial); }, [](std::vector<State>&) { }, states))
                throw Failure("no model: the saturated clause set has no initial state; "
                        "THIS IS AN ERROR IN THE PROVER");
            append(states[0]);
            std::vector<size_t> anchors;
            size_t lastWay = 0;     // the length of the path then
            while (!myClosed)
            {
                // a round: every goal once after the anchor
                const size_t anchor = myPath.size() - 1;
                size_t first = 1;
                while (!myClosed)
                {
                    std::vector<size_t> missing;
                    for (size_t g = 0; g < myGoals.size(); ++g)
                        if (myLast[g] <= static_cast<long>(anchor)) missing.push_back(g);
                    if (missing.empty() && first == 0) break;
                    reach(missing, first);
                    first = 0;
                }
                if (myClosed) break;
                anchors.push_back(anchor);
                if (anchors.size() > 8) anchors.erase(anchors.begin());
                // A search back costs as much as its steps, in time and in
                // memory. One of twice the path's length, whenever the path
                // is twice as long as at the last one, costs no more in all
                // than the path. When the path is long, the steps grow
                // like its square root: they grow without end, so that the
                // loop is closed at last, but the solver remains small
                if (myPath.size() < 2 * lastWay) continue;
                lastWay = myPath.size();
                const double many = 128;
                const double length = static_cast<double>(lastWay);
                way(anchors, 2 + 2 * static_cast<size_t>(
                            length <= many ? length : std::sqrt(many * length)));
            }
            // the propositions of the input only
            Model model;
            std::vector<size_t> kept;
            for (size_t p = 0; p < mySymbols.size(); ++p)
            {
                const auto name = myLog.names().find(mySymbols[p]);
                if (name == myLog.names().end()) continue;
                kept.push_back(p);
                model.names.push_back(name->second);
            }
            for (const State& s : myPath)
            {
                model.states.push_back(State());
                for (size_t p : kept) model.states.back().push_back(s[p]);
            }
            model.loop = myLoop;
            if (!satisfies(model, myLog))
                throw Failure("the model found is wrong; THIS IS AN ERROR IN THE PROVER");
            return model;
        }
    } // namespace

    Model
    modelFromSaturation(const Log& log, const std::vector<RawClause>& saturated,
            bool (*stop)())
    {
        try
        {
            return Builder(log, saturated, stop).build();
        }
        catch (const std::bad_alloc&)
        {
            throw Failure("no model: not enough memory");
        }
    }
#else
    Model
    modelFromSaturation(const Log&, const std::vector<RawClause>&, bool (*)())
    {
        throw Failure("a model after saturation needs a TRP++ built with CaDiCaL");
    }
#endif // TRP_HAVE_CADICAL
} // namespace Proofs
