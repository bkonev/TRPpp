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
#include <cctype>
#include <sstream>
#include <unordered_map>
#include <vector>
#include "ltl/parser.h"

namespace Ltl
{
    namespace
    {
        // Tokens of both dialects. Words (identifiers) are classified only
        // once the dialect is known.
        enum class T
        {
            Word, Quoted, Zero, One,
            LPar, RPar,
            Not, And, Or, Implies, Equiv, Xor,
            Always, Sometime, Next,          // also from [] <> X[!]
            AlwaysP, SometimeP,
            Until, Unless, Release, StrongRelease,
            True, False,
            StrongNextMark,                  // [!] after X (Spot)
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

        bool isWordStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
        bool isWordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

        // ---------------------------------------------------------------
        // Lexer
        // ---------------------------------------------------------------
        std::vector<Token>
        lex(const std::string& s)
        {
            std::vector<Token> out;
            size_t i = 0;
            int line = 1;
            size_t lineStart = 0;
            auto at = [&](size_t k) { return k < s.size() ? s[k] : '\0'; };
            auto starts = [&](const char* p) { return s.compare(i, std::char_traits<char>::length(p), p) == 0; };
            auto skipLine = [&]() { while (i < s.size() && s[i] != '\n') ++i; };
            while (true)
            {
                // spaces and comments: ; # // -- to the end of the line, /* */
                while (i < s.size())
                {
                    const char c = s[i];
                    if (c == '\n') { ++i; ++line; lineStart = i; }
                    else if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') ++i;
                    else if (c == ';' || c == '#') skipLine();
                    else if (starts("//")) skipLine();
                    else if (starts("--") && at(i + 2) != '>') skipLine();
                    else if (starts("/*"))
                    {
                        const size_t e = s.find("*/", i + 2);
                        const size_t stop = e == std::string::npos ? s.size() : e + 2;
                        for (; i < stop; ++i)
                            if (s[i] == '\n') { ++line; lineStart = i + 1; }
                    }
                    else break;
                }
                Token t;
                t.line = line;
                t.column = static_cast<int>(i - lineStart) + 1;
                if (i >= s.size()) { t.type = T::End; out.push_back(t); return out; }
                // the longest symbol first
                static const struct { const char* text; T type; } symbols[] = {
                    {"<-->", T::Equiv}, {"<->", T::Equiv}, {"<=>", T::Equiv},
                    {"-->", T::Implies}, {"->", T::Implies}, {"=>", T::Implies},
                    {"<>", T::Sometime}, {"[]", T::Always}, {"[!]", T::StrongNextMark},
                    {"&&", T::And}, {"/\\", T::And}, {"&", T::And},
                    {"||", T::Or}, {"\\/", T::Or}, {"|", T::Or},
                    {"~", T::Not}, {"!", T::Not}, {"^", T::Xor},
                    {"(", T::LPar}, {")", T::RPar},
                };
                bool matched = false;
                for (const auto& sym : symbols)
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
                if (isWordStart(c))
                {
                    const size_t b = i;
                    while (i < s.size() && isWordChar(s[i])) ++i;
                    t.type = T::Word;
                    t.text = s.substr(b, i - b);
                }
                else if (c == '"')
                {
                    const size_t e = s.find('"', i + 1);
                    if (e == std::string::npos)
                        throw Error("unterminated quoted name at " + where(t));
                    t.type = T::Quoted;
                    t.text = s.substr(i + 1, e - i - 1);
                    i = e + 1;
                }
                else if (std::isdigit(static_cast<unsigned char>(c)))
                {
                    const size_t b = i;
                    while (i < s.size() && isWordChar(s[i])) ++i;
                    t.text = s.substr(b, i - b);
                    if (t.text == "0") t.type = T::Zero;
                    else if (t.text == "1") t.type = T::One;
                    else throw Error("unexpected '" + t.text + "' at " + where(t));
                }
                else if (c == '[' || c == ']' || c == ',' || c == '?')
                    throw Error(std::string("unexpected '") + c + "' at " + where(t)
                            + " (first-order and bounded operators are not supported)");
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
            std::unordered_map<std::string, T>::const_iterator i = words.find(t.text);
            if (i != words.end()) t.type = i->second;
        }

        // Spot: a word that starts with an uppercase F, G or X stands for
        // these operators applied to the rest ("GFa" is G F a).
        void
        classifyStandard(const Token& t, std::vector<Token>& out)
        {
            static const std::unordered_map<std::string, T> words = {
                {"not", T::Not}, {"NOT", T::Not},
                {"and", T::And}, {"AND", T::And}, {"or", T::Or}, {"OR", T::Or},
                {"xor", T::Xor}, {"XOR", T::Xor}, {"xnor", T::Equiv}, {"XNOR", T::Equiv},
                {"implies", T::Implies}, {"IMPLIES", T::Implies},
                {"iff", T::Equiv}, {"IFF", T::Equiv}, {"equiv", T::Equiv},
                {"true", T::True}, {"TRUE", T::True}, {"True", T::True}, {"tt", T::True},
                {"false", T::False}, {"FALSE", T::False}, {"False", T::False}, {"ff", T::False},
                {"G", T::Always}, {"F", T::Sometime}, {"X", T::Next},
                {"U", T::Until}, {"W", T::Unless}, {"R", T::Release}, {"V", T::Release},
                {"M", T::StrongRelease},
                {"globally", T::Always}, {"always", T::Always},
                {"eventually", T::Sometime}, {"finally", T::Sometime}, {"sometime", T::Sometime},
                {"next", T::Next}, {"until", T::Until}, {"unless", T::Unless},
                {"release", T::Release} };
            std::unordered_map<std::string, T>::const_iterator i = words.find(t.text);
            if (i != words.end())
            {
                Token u = t;
                u.type = i->second;
                out.push_back(u);
                return;
            }
            size_t k = 0;
            while (k < t.text.size() && (t.text[k] == 'F' || t.text[k] == 'G' || t.text[k] == 'X'))
            {
                Token u = t;
                u.type = t.text[k] == 'F' ? T::Sometime : (t.text[k] == 'G' ? T::Always : T::Next);
                u.text = t.text.substr(k, 1);
                u.column = t.column + static_cast<int>(k);
                out.push_back(u);
                ++k;
            }
            if (k == t.text.size())
                return;
            Token rest = t;
            rest.text = t.text.substr(k);
            rest.column = t.column + static_cast<int>(k);
            if (rest.text == "0") rest.type = T::Zero;
            else if (rest.text == "1") rest.type = T::One;
            else if (!isWordStart(rest.text[0]))
                throw Error("unexpected '" + t.text + "' at " + where(t));
            out.push_back(rest);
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
            Parser(std::vector<Token> tokens, Store& store, bool trp)
            : myTokens(std::move(tokens)), myStore(store), myTrp(trp) { }

            const Node*
            formula()
            {
                const Node* f = expression(1);
                if (peek().type != T::End)
                    throw Error("unexpected '" + peek().text + "' at " + where(peek()));
                return f;
            }

        private:
            std::vector<Token> myTokens;
            size_t myPos = 0;
            Store& myStore;
            bool myTrp;
            std::unordered_map<std::string, std::string> myQuoted;

            const Token& peek() const { return myTokens[myPos]; }
            const Token& next() { return myTokens[myPos++]; }

            Binary
            binary(T type) const
            {
                if (myTrp)
                {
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
                }
                // Spot's: -> and <-> share the loosest level, right-
                // associative; ^ binds more tightly than | (a | b ^ c is
                // a | (b ^ c))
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
                case T::Equiv:   return equivalence(a, b);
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

            const Node*
            unary()
            {
                const Token& t = next();
                Store& s = myStore;
                switch (t.type)
                {
                case T::Not:       return s.mkNot(unary());
                case T::Always:    return s.mkAlways(unary());
                case T::Sometime:  return s.mkSometime(unary());
                case T::AlwaysP:   return s.make(Kind::AlwaysP, unary());
                case T::SometimeP: return s.make(Kind::SometimeP, unary());
                case T::Next:
                    if (peek().type == T::StrongNextMark) next();
                    return s.mkNext(unary());
                case T::True: case T::One:   return s.top();
                case T::False: case T::Zero: return s.bottom();
                case T::Word:      return proposition(t, t.text);
                case T::Quoted:    return proposition(t, quotedName(t));
                case T::LPar:
                {
                    const Node* f = expression(1);
                    if (peek().type != T::RPar)
                        throw Error("expected ')' at " + where(peek()));
                    next();
                    return f;
                }
                case T::End:
                    throw Error("unexpected end of the formula");
                default:
                    throw Error("unexpected '" + t.text + "' at " + where(t));
                }
            }

            const Node*
            proposition(const Token& t, const std::string& name)
            {
                // names of the form NVV... and NV_V... are reserved for the
                // propositions the translation introduces
                if (name.compare(0, 3, "NVV") == 0 || name.compare(0, 4, "NV_V") == 0)
                    throw Error("'" + name + "' at " + where(t)
                            + ": names starting with NVV or NV_V are reserved");
                return myStore.literal(myStore.atom(name), true);
            }

            // a quoted name (Spot): kept if it is a word, otherwise made one
            std::string
            quotedName(const Token& t)
            {
                std::unordered_map<std::string, std::string>::const_iterator i = myQuoted.find(t.text);
                if (i != myQuoted.end())
                    return i->second;
                std::string name;
                for (char c : t.text)
                    name += isWordChar(c) ? c : '_';
                if (name.empty() || !isWordStart(name[0]))
                    name = "q" + name;
                if (name != t.text)
                {
                    // keep it apart from every other name
                    std::string unique = name;
                    for (int k = 1; myStore.hasAtom(unique); ++k)
                        unique = name + "_" + std::to_string(k);
                    name = unique;
                }
                myQuoted.emplace(t.text, name);
                return name;
            }
        };
    } // namespace

    namespace
    {
        const Node*
        parseAs(const std::vector<Token>& raw, Store& store, bool trp)
        {
            std::vector<Token> tokens;
            for (const Token& t : raw)
            {
                if (t.type != T::Word)
                {
                    if (t.type == T::StrongNextMark
                            && (trp || tokens.empty() || tokens.back().type != T::Next))
                        throw Error("unexpected '[!]' at " + where(t));
                    tokens.push_back(t);
                }
                else if (trp)
                {
                    Token u = t;
                    classifyTrp(u);
                    tokens.push_back(u);
                }
                else
                    classifyStandard(t, tokens);
            }
            return Parser(std::move(tokens), store, trp).formula();
        }
    } // namespace

    const Node*
    parse(const std::string& text, Store& store, Syntax syntax)
    {
        return parseAs(lex(text), store, syntax == Syntax::Trp);
    }
} // namespace Ltl
