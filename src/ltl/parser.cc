/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  LTL to SNF translation: reading LTL formulas          * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
//
// Each dialect follows the grammar of its tool: Trp the OCaml
// clausifier's (Clausifier/mine/folex.mll, foyacc.mly), Spot that of
// Spot 2.17 (as ltlfilt reads it), NuSMV that of NuSMV 2.7.1
// (core/parser/input.l, grammar.y). doc/ltl_input.md describes them.

#include <cctype>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "ltl/parser.h"

namespace Ltl
{
    bool
    syntaxByName(const std::string& name, Syntax& syntax)
    {
        if (name == "trp") { syntax = Syntax::Trp; return true; }
        if (name == "spot") { syntax = Syntax::Spot; return true; }
        if (name == "nusmv") { syntax = Syntax::NuSMV; return true; }
        return false;
    }

    namespace
    {
        // Tokens of all dialects. Words (identifiers) are classified only
        // once the dialect is known.
        enum class T
        {
            Word, Quoted, Number,
            LPar, RPar, LBracket, RBracket, Colon, Dollar,
            Not, And, Or, Implies, Equiv, Xor, Xnor,
            Always, Sometime, Next,          // also from [] <> () X[!]
            AlwaysP, SometimeP,
            Until, Unless, Release, StrongRelease,
            True, False,
            StrongNextMark,                  // [!] after X (Spot)
            LtlSpec,                         // LTLSPEC before the formula (NuSMV)
            End
        };

        struct Token
        {
            T type;
            std::string text;
            int line;
            int column;
        };

        std::string
        where(const Token& t)
        {
            std::ostringstream s;
            s << "line " << t.line << ", column " << t.column;
            return s.str();
        }

        bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }
        bool isLetter(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }

        // a name the SNF can carry as it is
        bool
        isSnfName(const std::string& s)
        {
            if (s.empty() || !(isLetter(s[0]) || s[0] == '_')) return false;
            for (char c : s)
                if (!(isLetter(c) || isDigit(c) || c == '_')) return false;
            return true;
        }

        // the characters of a word: Spot allows dots, NuSMV $ # and -
        bool
        isWordStart(char c, Syntax syntax)
        {
            return isLetter(c) || c == '_' || (syntax == Syntax::Spot && c == '.');
        }

        bool
        isWordChar(char c, Syntax syntax)
        {
            if (isLetter(c) || isDigit(c) || c == '_') return true;
            if (syntax == Syntax::Spot) return c == '.';
            if (syntax == Syntax::NuSMV) return c == '$' || c == '#' || c == '-';
            return false;
        }

        struct Symbol
        {
            const char* text;
            T type;
        };

        // the symbols of each dialect, the longest first
        const std::vector<Symbol>&
        symbols(Syntax syntax)
        {
            static const std::vector<Symbol> trp = {
                {"<-->", T::Equiv}, {"<->", T::Equiv}, {"<=>", T::Equiv},
                {"-->", T::Implies}, {"->", T::Implies}, {"=>", T::Implies},
                {"<>", T::Sometime}, {"[]", T::Always},
                {"&&", T::And}, {"/\\", T::And}, {"&", T::And},
                {"||", T::Or}, {"\\/", T::Or}, {"|", T::Or},
                {"~", T::Not}, {"!", T::Not}, {"^", T::Xor},
                {"(", T::LPar}, {")", T::RPar},
            };
            static const std::vector<Symbol> spot = {
                {"<-->", T::Equiv}, {"<->", T::Equiv}, {"<=>", T::Equiv},
                {"-->", T::Implies}, {"->", T::Implies}, {"=>", T::Implies},
                {"<>", T::Sometime}, {"[]", T::Always}, {"()", T::Next},
                {"[!]", T::StrongNextMark},
                {"&&", T::And}, {"/\\", T::And}, {"&", T::And}, {"*", T::And},
                {"||", T::Or}, {"\\/", T::Or}, {"|", T::Or}, {"+", T::Or},
                {"~", T::Not}, {"!", T::Not}, {"^", T::Xor},
                {"(", T::LPar}, {")", T::RPar},
                {"[", T::LBracket}, {"]", T::RBracket}, {":", T::Colon}, {"$", T::Dollar},
            };
            static const std::vector<Symbol> nusmv = {
                {"<->", T::Equiv}, {"->", T::Implies},
                {"&", T::And}, {"|", T::Or}, {"!", T::Not},
                {"(", T::LPar}, {")", T::RPar},
            };
            return syntax == Syntax::Trp ? trp : syntax == Syntax::Spot ? spot : nusmv;
        }

        // ---------------------------------------------------------------
        // Lexer
        // ---------------------------------------------------------------
        std::vector<Token>
        lex(const std::string& s, Syntax syntax)
        {
            std::vector<Token> out;
            size_t i = 0;
            int line = 1;
            size_t lineStart = 0;
            auto at = [&](size_t k) { return k < s.size() ? s[k] : '\0'; };
            auto starts = [&](const char* p) { return s.compare(i, std::char_traits<char>::length(p), p) == 0; };
            auto skipLine = [&]() { while (i < s.size() && s[i] != '\n') ++i; };
            auto skipTo = [&](const char* end) {
                const size_t e = s.find(end, i);
                const size_t stop = e == std::string::npos ? s.size() : e + std::char_traits<char>::length(end);
                for (; i < stop; ++i)
                    if (s[i] == '\n') { ++line; lineStart = i + 1; }
            };
            while (true)
            {
                // spaces and comments: NuSMV's own -- and /-- --/; in the
                // others ; # // -- (not -->) to the end of the line and /* */
                while (i < s.size())
                {
                    const char c = s[i];
                    if (c == '\n') { ++i; ++line; lineStart = i; }
                    else if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') ++i;
                    else if (syntax == Syntax::NuSMV)
                    {
                        if (starts("/--")) { i += 3; skipTo("--/"); }
                        else if (starts("--")) skipLine();
                        else break;
                    }
                    else if (c == ';' || c == '#') skipLine();
                    else if (starts("//")) skipLine();
                    else if (starts("--") && at(i + 2) != '>') skipLine();
                    else if (starts("/*")) { i += 2; skipTo("*/"); }
                    else break;
                }
                Token t;
                t.line = line;
                t.column = static_cast<int>(i - lineStart) + 1;
                if (i >= s.size()) { t.type = T::End; out.push_back(t); return out; }
                bool matched = false;
                for (const Symbol& sym : symbols(syntax))
                {
                    if (starts(sym.text))
                    {
                        t.type = sym.type;
                        t.text = sym.text;
                        i += t.text.size();
                        matched = true;
                        break;
                    }
                }
                if (matched) { out.push_back(t); continue; }
                const char c = s[i];
                if (isWordStart(c, syntax))
                {
                    const size_t b = i;
                    while (i < s.size() && isWordChar(s[i], syntax)) ++i;
                    t.type = T::Word;
                    t.text = s.substr(b, i - b);
                    if (syntax == Syntax::NuSMV && t.text.back() == '-' && at(i) == '>')
                        throw Error("'" + t.text + ">' at " + where(t) + ": in NuSMV, - belongs to a name"
                                " (" + t.text + "), so write a space before ->");
                }
                else if (c == '"' && syntax != Syntax::NuSMV)
                {
                    const size_t e = s.find('"', i + 1);
                    if (e == std::string::npos)
                        throw Error("unterminated quoted name at " + where(t));
                    t.type = T::Quoted;
                    t.text = s.substr(i + 1, e - i - 1);
                    i = e + 1;
                }
                else if (isDigit(c))
                {
                    const size_t b = i;
                    while (i < s.size() && isWordChar(s[i], syntax)) ++i;
                    t.text = s.substr(b, i - b);
                    for (char d : t.text)
                        if (!isDigit(d))
                            throw Error("unexpected '" + t.text + "' at " + where(t));
                    t.type = T::Number;
                }
                else if (syntax == Syntax::Trp && (c == '[' || c == ']' || c == ',' || c == '?'))
                    throw Error(std::string("unexpected '") + c + "' at " + where(t)
                            + " (first-order formulas are not supported)");
                else if (syntax == Syntax::Spot && (c == '{' || c == '}' || c == ';'))
                    throw Error(std::string("unexpected '") + c + "' at " + where(t)
                            + " (PSL and SERE are not supported)");
                else if (syntax == Syntax::NuSMV && std::string("=<>.[]{}?:+-*/,").find(c) != std::string::npos)
                    throw Error(std::string("unexpected '") + c + "' at " + where(t)
                            + " (only propositional LTL is supported: no comparisons, arithmetic,"
                              " module instances or arrays)");
                else
                    throw Error(std::string("unexpected '") + c + "' at " + where(t));
                out.push_back(t);
            }
        }

        // ---------------------------------------------------------------
        // Classification of words
        // ---------------------------------------------------------------
        void
        classifyTrp(Token& t)
        {
            static const std::unordered_map<std::string, T> words = {
                {"not", T::Not}, {"always", T::Always}, {"alwaysp", T::AlwaysP},
                {"sometime", T::Sometime}, {"sometimep", T::SometimeP},
                {"next", T::Next}, {"until", T::Until}, {"unless", T::Unless},
                {"True", T::True}, {"False", T::False} };
            const auto i = words.find(t.text);
            if (i != words.end()) t.type = i->second;
        }

        // Spot's words. A word that starts with F, G or X stands for these
        // operators applied to the rest, a letter at a time, as long as
        // the letter is not followed by a digit: GFa is G F a, G1 and Fa1
        // are a proposition and F a1, FG1 is F G1.
        void
        classifySpot(const Token& t, std::vector<Token>& out)
        {
            static const std::unordered_map<std::string, T> words = {
                {"true", T::True}, {"True", T::True}, {"TRUE", T::True},
                {"false", T::False}, {"False", T::False}, {"FALSE", T::False},
                {"xor", T::Xor},
                {"G", T::Always}, {"F", T::Sometime}, {"X", T::Next},
                {"U", T::Until}, {"W", T::Unless}, {"R", T::Release}, {"V", T::Release},
                {"M", T::StrongRelease} };
            const std::string& w = t.text;
            size_t k = 0;
            if (!words.count(w))
                while (k < w.size() && (w[k] == 'F' || w[k] == 'G' || w[k] == 'X')
                        && !(k + 1 < w.size() && isDigit(w[k + 1])))
                {
                    Token u = t;
                    u.type = w[k] == 'F' ? T::Sometime : (w[k] == 'G' ? T::Always : T::Next);
                    u.text = w.substr(k, 1);
                    u.column = t.column + static_cast<int>(k);
                    out.push_back(u);
                    ++k;
                }
            if (k == w.size())
                return;
            Token rest = t;
            rest.text = w.substr(k);
            rest.column = t.column + static_cast<int>(k);
            const auto i = words.find(rest.text);
            if (i != words.end()) rest.type = i->second;
            out.push_back(rest);
        }

        void
        classifyNuSMV(Token& t)
        {
            static const std::unordered_map<std::string, T> words = {
                {"TRUE", T::True}, {"FALSE", T::False},
                {"xor", T::Xor}, {"xnor", T::Xnor},
                {"X", T::Next}, {"G", T::Always}, {"F", T::Sometime},
                {"U", T::Until}, {"V", T::Release},
                {"LTLSPEC", T::LtlSpec} };
            const auto i = words.find(t.text);
            if (i != words.end()) { t.type = i->second; return; }
            static const std::unordered_set<std::string> past = { "Y", "Z", "H", "O", "S", "T" };
            static const std::unordered_set<std::string> ctl = {
                "A", "E", "AX", "EX", "AF", "EF", "AG", "EG", "BU", "EBF", "ABF", "EBG", "ABG" };
            static const std::unordered_set<std::string> keywords = {
                "MODULE", "process", "DEFINE", "MDEFINE", "VAR", "FUN", "FROZENVAR", "IVAR",
                "INIT", "TRANS", "INVAR", "SPEC", "CTLSPEC", "PSLSPEC", "COMPUTE", "INVARSPEC",
                "NAME", "CONSTRAINT", "ITYPE", "CONSTANTS", "SIMPWFF", "NEXTWFF", "CTLWFF",
                "LTLWFF", "COMPWFF", "COMPID", "IN", "FAIRNESS", "JUSTICE", "COMPASSION", "ISA",
                "ASSIGN", "CONSTARRAY", "typeof", "array", "bool", "of", "boolean", "word1", "word",
                "Word", "signed", "unsigned", "extend", "uwconst", "swconst", "resize", "sizeof",
                "toint", "count", "READ", "WRITE", "MIN", "MAX", "case", "esac", "mod", "next",
                "init", "self", "union", "in", "abs", "min", "max" };
            if (past.count(t.text))
                throw Error("'" + t.text + "' at " + where(t) + ": past-time operators are not supported");
            if (ctl.count(t.text))
                throw Error("'" + t.text + "' at " + where(t) + ": CTL operators are not supported");
            if (keywords.count(t.text))
                throw Error("'" + t.text + "' at " + where(t) + ": a keyword of NuSMV, not a proposition"
                        " (only propositional LTL is supported)");
        }

        // ---------------------------------------------------------------
        // Parser: precedence climbing
        // ---------------------------------------------------------------
        struct Binary
        {
            int precedence;   // 0: not a binary operator
            bool right;       // right-associative
        };

        class Parser
        {
        public:
            Parser(std::vector<Token> tokens, Store& store, Syntax syntax)
            : myTokens(std::move(tokens)), myStore(store), mySyntax(syntax)
            {
                // the names that are kept as they are: a name made for
                // another one must differ from them
                for (const Token& t : myTokens)
                    if ((t.type == T::Word || t.type == T::Quoted) && isSnfName(t.text))
                        myKept.insert(t.text);
            }

            const Node*
            formula()
            {
                if (peek().type == T::LtlSpec) next();
                const Node* f = expression(1);
                if (peek().type != T::End)
                    throw Error("unexpected '" + peek().text + "' at " + where(peek()));
                return f;
            }

        private:
            std::vector<Token> myTokens;
            size_t myPos = 0;
            Store& myStore;
            Syntax mySyntax;
            std::unordered_set<std::string> myKept;
            std::unordered_map<std::string, std::string> myMade;   // name made for a name

            const Token& peek() const { return myTokens[myPos]; }
            const Token& next() { return myTokens[myPos++]; }

            const Token&
            expect(T type, const char* what)
            {
                if (peek().type != type)
                    throw Error(std::string("expected ") + what + " at " + where(peek()));
                return next();
            }

            Binary
            binary(T type) const
            {
                switch (mySyntax)
                {
                case Syntax::Trp:
                    // the OCaml grammar: %left until < unless < <-> < | < -> < &
                    switch (type)
                    {
                    case T::Until:   return {1, false};
                    case T::Unless:  return {2, false};
                    case T::Equiv: case T::Xor: return {3, false};
                    case T::Or:      return {4, false};
                    case T::Implies: return {5, false};
                    case T::And:     return {6, false};
                    default:         return {0, false};
                    }
                case Syntax::Spot:
                    // -> and <-> share the loosest level, right-associative;
                    // xor binds more tightly than | (a | b xor c is
                    // a | (b xor c)); U W R M are right-associative
                    switch (type)
                    {
                    case T::Equiv: case T::Implies: return {1, true};
                    case T::Or:      return {2, false};
                    case T::Xor:     return {3, false};
                    case T::And:     return {4, false};
                    case T::Until: case T::Unless: case T::Release: case T::StrongRelease:
                        return {5, true};
                    default:         return {0, false};
                    }
                case Syntax::NuSMV:
                    // -> (right-associative) < <-> < | xor xnor < & < U V,
                    // the others left-associative
                    switch (type)
                    {
                    case T::Implies: return {1, true};
                    case T::Equiv:   return {2, false};
                    case T::Or: case T::Xor: case T::Xnor: return {3, false};
                    case T::And:     return {4, false};
                    case T::Until: case T::Release: return {5, false};
                    default:         return {0, false};
                    }
                }
                return {0, false};
            }

            const Node*
            expression(int minPrecedence)
            {
                const Node* lhs = unary();
                while (true)
                {
                    const T type = peek().type;
                    const Binary op = binary(type);
                    if (op.precedence == 0 || op.precedence < minPrecedence)
                        return lhs;
                    next();
                    const Node* rhs = expression(op.right ? op.precedence : op.precedence + 1);
                    lhs = combine(type, lhs, rhs);
                }
            }

            const Node*
            equivalence(const Node* a, const Node* b)
            {
                return myStore.mkAnd(myStore.mkImplies(a, b), myStore.mkImplies(b, a));
            }

            const Node*
            combine(T type, const Node* a, const Node* b)
            {
                Store& s = myStore;
                switch (type)
                {
                case T::And:     return s.mkAnd(a, b);
                case T::Or:      return s.mkOr(a, b);
                case T::Implies: return s.mkImplies(a, b);
                case T::Equiv: case T::Xnor: return equivalence(a, b);
                case T::Xor:     return s.mkNot(equivalence(a, b));
                case T::Until:   return s.mkUntil(a, b);
                case T::Unless:  return s.mkUnless(a, b);
                case T::Release:        // a R b = b W (a & b)
                    return s.mkUnless(b, s.mkAnd(a, b));
                case T::StrongRelease:  // a M b = b U (a & b)
                    return s.mkUntil(b, s.mkAnd(a, b));
                default:
                    throw Error("internal error: not a binary operator");
                }
            }

            unsigned
            number()
            {
                const Token& t = expect(T::Number, "a number");
                if (t.text.size() > 6)
                    throw Error("'" + t.text + "' at " + where(t) + ": too large");
                return static_cast<unsigned>(std::stoul(t.text));
            }

            const Node*
            nextTimes(unsigned n, const Node* f)
            {
                for (unsigned k = 0; k < n; ++k)
                    f = myStore.mkNext(f);
                return f;
            }

            // Spot's F[n:m] and G[n:m] (m may be $ or missing: no bound;
            // n > m is read as m..n): within steps n to m
            const Node*
            bounded(const Token& op)
            {
                next();   // [
                const unsigned n = number();
                expect(T::Colon, "':'");
                bool unbounded = false;
                unsigned m = 0;
                if (peek().type == T::Dollar) { next(); unbounded = true; }
                else if (peek().type == T::RBracket) unbounded = true;
                else m = number();
                expect(T::RBracket, "']'");
                const Node* f = unary();
                const bool always = op.type == T::Always;
                if (unbounded)
                    return nextTimes(n, always ? myStore.mkAlways(f) : myStore.mkSometime(f));
                unsigned from = n, to = m;
                if (to < from) std::swap(from, to);
                const Node* g = f;
                for (unsigned k = from; k < to; ++k)
                    g = always ? myStore.mkAnd(f, myStore.mkNext(g)) : myStore.mkOr(f, myStore.mkNext(g));
                return nextTimes(from, g);
            }

            const Node*
            unary()
            {
                const Token& t = next();
                Store& s = myStore;
                switch (t.type)
                {
                case T::Not:       return s.mkNot(unary());
                case T::Always:
                case T::Sometime:
                    if (peek().type == T::LBracket) return bounded(t);
                    return t.type == T::Always ? s.mkAlways(unary()) : s.mkSometime(unary());
                // the clausifier's past operators: refused by the translation
                case T::AlwaysP:   return s.make(Kind::AlwaysP, unary());
                case T::SometimeP: return s.make(Kind::SometimeP, unary());
                case T::Next:
                    if (peek().type == T::StrongNextMark) next();
                    else if (peek().type == T::LBracket)
                    {
                        next();
                        const unsigned n = number();
                        expect(T::RBracket, "']'");
                        return nextTimes(n, unary());
                    }
                    return s.mkNext(unary());
                case T::True:      return s.top();
                case T::False:     return s.bottom();
                case T::Number:
                    if (mySyntax != Syntax::NuSMV && t.text == "1") return s.top();
                    if (mySyntax != Syntax::NuSMV && t.text == "0") return s.bottom();
                    throw Error("unexpected '" + t.text + "' at " + where(t)
                            + (mySyntax == Syntax::NuSMV ? " (in NuSMV the constants are TRUE and FALSE)" : ""));
                case T::Word: case T::Quoted:
                    if (mySyntax == Syntax::Trp && peek().type == T::LPar)
                        throw Error("'" + t.text + "(' at " + where(t)
                                + ": predicates with arguments (first-order formulas) are not supported");
                    return proposition(t);
                case T::LPar:
                {
                    const Node* f = expression(1);
                    expect(T::RPar, "')'");
                    return f;
                }
                case T::End:
                    throw Error("unexpected end of the formula");
                default:
                    throw Error("unexpected '" + t.text + "' at " + where(t));
                }
            }

            const Node*
            proposition(const Token& t)
            {
                const std::string name = isSnfName(t.text) ? t.text : madeName(t.text);
                // names of the form NVV... and NV_V... are reserved for the
                // propositions the translation introduces
                if (name.compare(0, 3, "NVV") == 0 || name.compare(0, 4, "NV_V") == 0)
                    throw Error("'" + t.text + "' at " + where(t)
                            + ": names starting with NVV or NV_V are reserved");
                return myStore.literal(myStore.atom(name), true);
            }

            // A name the SNF cannot carry (a.b in Spot, a-b in NuSMV, a
            // quoted "a b") is given one: its other characters become _,
            // and a number follows if that name is taken.
            std::string
            madeName(const std::string& text)
            {
                const auto i = myMade.find(text);
                if (i != myMade.end())
                    return i->second;
                std::string name;
                for (char c : text)
                    name += isLetter(c) || isDigit(c) || c == '_' ? c : '_';
                if (name.empty() || isDigit(name[0]))
                    name = "q" + name;
                std::string unique = name;
                for (int k = 1; myKept.count(unique) || myStore.hasAtom(unique); ++k)
                    unique = name + "_" + std::to_string(k);
                myKept.insert(unique);
                myMade.emplace(text, unique);
                return unique;
            }
        };
    } // namespace

    const Node*
    parse(const std::string& text, Store& store, Syntax syntax)
    {
        std::vector<Token> tokens;
        for (Token& t : lex(text, syntax))
        {
            if (t.type != T::Word)
            {
                if (t.type == T::StrongNextMark && (tokens.empty() || tokens.back().type != T::Next))
                    throw Error("unexpected '[!]' at " + where(t));
                tokens.push_back(t);
            }
            else if (syntax == Syntax::Trp)
            {
                classifyTrp(t);
                tokens.push_back(t);
            }
            else if (syntax == Syntax::Spot)
                classifySpot(t, tokens);
            else
            {
                classifyNuSMV(t);
                tokens.push_back(t);
            }
        }
        return Parser(std::move(tokens), store, syntax).formula();
    }
} // namespace Ltl
