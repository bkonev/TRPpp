/*
   trp_check - an independent checker for the proofs and models of TRP++.
   It reads a problem in SNF and a file written by trp++ --proof=FILE, and
   says whether the file proves the answer.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
*/

/*
   How to read this file. The rules are those of doc/proof_format.md; text in
   quotation marks in the comments is quoted from there. The program shares no
   code with the prover, on purpose: do not include anything of the prover here.

     1. Reader        the proof file as a stream of words and numbers
     2. Problem       the reader of the SNF file
     3. Facts         where the facts of the proof are kept
     4. ProofChecker  the rules, one function for each
     5. ModelChecker  the evaluation of a model
     6. main

   To trust the answer "Unsatisfiable" one has to read section 2 (are these the
   clauses of the problem?) and section 4 (is every fact justified?); a mistake
   elsewhere could matter only by giving these two wrong data.

   A literal is a number, the number of its proposition with a minus sign if
   it is negated. Any violation throws Rejected; there is no recovery.
*/

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

struct Rejected {           // the file is not a proof or model
    std::uint64_t line;
    std::string reason;
};

struct Unusable {           // wrong call, unreadable file, or not a problem
    std::string reason;
};

struct CloseFile {
    void operator()(std::FILE* f) const { std::fclose(f); }
};
using File = std::unique_ptr<std::FILE, CloseFile>;

File openFile(const char* name)
{
    File f(std::fopen(name, "rb"));
    if (!f) throw Unusable{std::string("cannot open ") + name};
    return f;
}

bool isDigit(int c) { return c >= '0' && c <= '9'; }
bool isBlank(int c) { return c == ' ' || c == '\t'; }

// Ids and propositions have to fit in an int, also when negated.
const std::int64_t largestNumber = 2147483647;
// Twice the number of a proposition (both signs, or both states) fits, too.
const int largestProposition = 1000000000;

// ---------------------------------------------------------------------------
// 1. Reader
// ---------------------------------------------------------------------------

// "A file is a sequence of lines; a line is a sequence of words separated by
// blanks." The file is read in pieces and never held as a whole. Every line,
// the last one too, has to end with a newline, or a file that was cut in the
// middle of a number could be taken for a complete one.
class Reader {
public:
    explicit Reader(const char* name) : file_(openFile(name)), buffer_(1 << 20) {}

    std::uint64_t line() const { return line_; }

    [[noreturn]] void fail(const std::string& reason) const
    {
        throw Rejected{line_, reason};
    }

    bool atEndOfFile() { return peek() == endOfFile; }

    // Is there no further word on this line? Skips the blanks before the word.
    bool atEndOfLine()
    {
        const bool blank = isBlank(peek());
        while (isBlank(peek())) ++next_;
        const int c = peek();
        if (c == endOfFile) fail("the file ends in the middle of a line");
        if (c == '\n' && blank) fail("blank at the end of the line");
        return c == '\n';
    }

    void endLine()
    {
        if (!atEndOfLine()) fail("the line should end here, but there is more text");
        ++next_;
        ++line_;
    }

    // The first word of a line; empty if the line is empty.
    std::string firstWord()
    {
        if (isBlank(peek())) fail("blank at the start of the line");
        std::string word;
        for (int c = peek(); c != '\n' && !isBlank(c); c = peek()) {
            if (word.size() == 20) fail("unknown kind of line '" + word + "...'");
            word += textCharacter();
        }
        return word;
    }

    std::string word(const char* what)
    {
        if (atEndOfLine()) missing(what);
        return firstWord();
    }

    // "the name is the rest of the line"
    std::string restOfLine(const char* what)
    {
        if (atEndOfLine()) missing(what);
        std::string text;
        while (peek() != '\n') {
            if (peek() == '\t') fail("tab in a name");
            text += textCharacter();
        }
        if (text.back() == ' ') fail("blank at the end of the line");
        return text;
    }

    void skipComment()
    {
        while (peek() != '\n') textCharacter();
        ++next_;
        ++line_;
    }

    // A decimal number: no plus sign, no leading zeros, no "-0".
    int integer(const char* what)
    {
        if (atEndOfLine()) missing(what);
        const bool negative = peek() == '-';
        if (negative) ++next_;
        if (!isDigit(peek())) notANumber(what);
        const bool zero = peek() == '0';
        std::int64_t value = 0;
        std::size_t digits = 0;
        for (; isDigit(peek()); ++next_, ++digits) {
            value = 10 * value + (peek() - '0');
            if (value > largestNumber) fail("number too large");
        }
        if (zero && (negative || digits > 1)) fail("number with a leading zero or minus zero");
        if (!isBlank(peek()) && peek() != '\n') notANumber(what);
        return static_cast<int>(negative ? -value : value);
    }

    int positive(const char* what)
    {
        const int value = integer(what);
        if (value <= 0) fail(std::string(what) + " must be a positive number");
        return value;
    }

    void zero(const char* what)
    {
        if (integer(what) != 0) fail(std::string("0 is expected: ") + what);
    }

private:
    static const int endOfFile = -1;

    [[noreturn]] void missing(const char* what) const
    {
        fail(std::string("the line ends where ") + what + " is expected");
    }

    [[noreturn]] void notANumber(const char* what)
    {
        textCharacter(); // the end of the file and control characters have their own messages
        fail(std::string("not a number, where ") + what + " is expected");
    }

    // The next character, which stays the next one. Small, so that it is
    // compiled in line; the rare case is in another function.
    int peek() { return next_ < size_ ? buffer_[next_] : peekAfterRefill(); }

    int peekAfterRefill()
    {
        if (finished_) return endOfFile;
        next_ = 0;
        size_ = std::fread(buffer_.data(), 1, buffer_.size(), file_.get());
        if (size_ < buffer_.size()) {
            if (std::ferror(file_.get())) throw Unusable{"error while reading the proof"};
            finished_ = true;
        }
        return size_ == 0 ? endOfFile : buffer_[0];
    }

    // Control characters (NUL, the carriage return of a DOS line end, ...)
    // are not allowed, not even in comments; bytes above 127 are.
    char textCharacter()
    {
        const int c = peek();
        if (c == endOfFile) fail("the file ends in the middle of a line");
        if (c == '\r') fail("carriage return (are these DOS line ends?)");
        if ((c < 32 && c != '\t') || c == 127) fail("control character");
        ++next_;
        return static_cast<char>(c);
    }

    File file_;
    std::vector<unsigned char> buffer_;
    std::size_t next_ = 0;
    std::size_t size_ = 0;
    bool finished_ = false;
    std::uint64_t line_ = 1;
};

const int Reader::endOfFile;

// ---------------------------------------------------------------------------
// 2. Problem
// ---------------------------------------------------------------------------

using Literals = std::vector<int>;

// "The order of literals and repetitions do not matter", so every set of
// literals is kept sorted and without repetitions, and can be compared by ==.
void makeSet(Literals& literals)
{
    std::sort(literals.begin(), literals.end());
    literals.erase(std::unique(literals.begin(), literals.end()), literals.end());
}

//   kind   clause      meaning
//   I      now         holds in s_0
//   U      now         holds in every state
//   S      now / next  for every i: now holds in s_i or next in s_(i+1)
//   E      now / next  for every i: now holds in s_i or the one literal of
//                      next holds in some s_j, j >= i
struct Clause {
    char kind = 'U';
    Literals now;
    Literals next;

    void makeSets()
    {
        makeSet(now);
        makeSet(next);
    }
};

struct Problem {
    std::vector<Clause> clauses;                  // over the numbers below
    std::unordered_map<std::string, int> numbers; // of the propositions, from 1
};

// The grammar (a word in capitals stands for itself in small letters):
//
//   file    = [ ORDER ( list ) . ]  AND ( [ clauses ] ) .
//   clause  = OR ( [ list ] )                                 kind I
//           | ALWAYS ( OR ( [ list ] ) )                      kind U
//           | ALWAYS ( OR ( [ list NEXT(literal), ... ] ) )   kind S
//           | ALWAYS ( OR ( [ list SOMETIME(literal) ] ) )    kind E
//   literal = name | NOT name | NOT ( name )
//
// As in the grammar of trp++, a list of literals may end with a comma or
// without one, so that the comma before NEXT and SOMETIME belongs to the list.
// Comments run from one of ; % # to the end of the line.
class ProblemReader {
public:
    explicit ProblemReader(const char* name)
    {
        const File file = openFile(name);
        char piece[1 << 16];
        std::size_t n = 0;
        while ((n = std::fread(piece, 1, sizeof piece, file.get())) > 0) text_.append(piece, n);
        if (std::ferror(file.get())) throw Unusable{std::string("cannot read ") + name};
        advance();
    }

    Problem read()
    {
        if (accept("order")) {
            // The order says nothing about the models. The documentation has
            // brackets around the list, the grammar of trp++ has not.
            expect("(");
            const bool brackets = accept("[");
            literalList();
            if (brackets) expect("]");
            expect(")");
            expect(".");
        }
        expect("and");
        expect("(");
        expect("[");
        if (token_ != "]") {
            if (token_ != ",") clause(); // the grammar of trp++ allows "[, clause]"
            while (accept(",")) clause();
        }
        expect("]");
        expect(")");
        expect(".");
        if (!token_.empty()) syntaxError("the end of the file");
        return std::move(problem_);
    }

private:
    void clause()
    {
        Clause c;
        const bool always = accept("always");
        if (always) expect("(");
        expect("or");
        expect("(");
        expect("[");
        c.kind = always ? 'U' : 'I';
        c.now = literalList();
        if (always && token_ == "next") {
            c.kind = 'S';
            do {
                expect("next");
                c.next.push_back(literalInParentheses());
            } while (accept(","));
        } else if (always && accept("sometime")) {
            c.kind = 'E';
            c.next.push_back(literalInParentheses());
        }
        expect("]");
        expect(")");
        if (always) expect(")");
        c.makeSets();
        problem_.clauses.push_back(std::move(c));
    }

    Literals literalList()
    {
        Literals literals;
        while (isName_ || token_ == "not") {
            literals.push_back(literal());
            if (!accept(",")) break;
        }
        return literals;
    }

    int literalInParentheses()
    {
        expect("(");
        const int l = literal();
        expect(")");
        return l;
    }

    int literal()
    {
        if (!accept("not")) return proposition();
        const bool parenthesis = accept("(");
        const int p = proposition();
        if (parenthesis) expect(")");
        return -p;
    }

    int proposition()
    {
        if (!isName_) syntaxError("the name of a proposition");
        if (problem_.numbers.size() >= static_cast<std::size_t>(largestProposition))
            throw Unusable{"too many propositions in the problem"};
        const int fresh = static_cast<int>(problem_.numbers.size()) + 1;
        const int p = problem_.numbers.emplace(token_, fresh).first->second;
        advance();
        return p;
    }

    bool accept(const char* symbol)
    {
        if (token_ != symbol) return false;
        advance();
        return true;
    }

    void expect(const char* symbol)
    {
        if (!accept(symbol)) syntaxError(std::string("'") + symbol + "'");
    }

    [[noreturn]] void syntaxError(const std::string& expected) const
    {
        throw Unusable{"problem, line " + std::to_string(line_) + ": " + expected + " expected, but found "
                       + (token_.empty() ? std::string("the end of the file") : "'" + token_ + "'")};
    }

    static bool isSpace(char c)
    {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
    }

    static bool isLetter(char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    }

    // Reads the next word or symbol into token_; at the end of the file it is
    // empty. isName_ says whether it can be the name of a proposition.
    void advance()
    {
        isName_ = false;
        token_.clear();
        for (; at_ < text_.size(); ++at_) {
            const char c = text_[at_];
            if (c == ';' || c == '%' || c == '#')
                while (at_ + 1 < text_.size() && text_[at_ + 1] != '\n') ++at_;
            else if (c == '\n')
                ++line_;
            else if (!isSpace(c))
                break;
        }
        if (at_ == text_.size()) return;
        const char c = text_[at_];
        if (isLetter(c)) {
            while (at_ < text_.size() && (isLetter(text_[at_]) || isDigit(text_[at_]))) token_ += text_[at_++];
            isName_ = token_ != "and" && token_ != "or" && token_ != "not" && token_ != "always"
                      && token_ != "sometime" && token_ != "next" && token_ != "order";
        } else if (c == '(' || c == ')' || c == '[' || c == ']' || c == ',' || c == '.') {
            token_ = c;
            ++at_;
        } else {
            throw Unusable{"problem, line " + std::to_string(line_) + ": illegal character"};
        }
    }

    std::string text_;
    std::size_t at_ = 0;
    std::uint64_t line_ = 1;
    std::string token_;
    bool isName_ = false;
    Problem problem_;
};

// ---------------------------------------------------------------------------
// 3. Facts
// ---------------------------------------------------------------------------

// Besides I, U, S and E there are two kinds of local facts, for the h lines.
// For both, now is the member itself.
const char loopHypothesis = 'l';      // stands for the clause S (empty) / next
const char inductionHypothesis = 'n'; // stands for the clause now at x

struct Range {
    const int* first;
    const int* last;
    const int* begin() const { return first; }
    const int* end() const { return last; }
    bool empty() const { return first == last; }
    int size() const { return static_cast<int>(last - first); }
};

struct Fact { // a view; adding a fact or calling tidy() makes it invalid
    char kind;
    Range now;
    Range next;
};

bool contains(const Range& set, const Range& subset)
{
    return std::includes(set.begin(), set.end(), subset.begin(), subset.end());
}

bool contains(const Range& set, int literal)
{
    return std::binary_search(set.begin(), set.end(), literal);
}

Range range(const Literals& l) { return Range{l.data(), l.data() + l.size()}; }

// The clauses lie one after another in one array, each as
//     id, kind, size of now, size of next, now, next
// and a table gives the place of each id. Ids may be any positive numbers, so
// the table is divided into pages that are made when they are needed. An id
// stays in the table after its fact is gone, since it may not be used again.
class Facts {
public:
    enum Status { unused, present, gone };

    Status status(int id) const
    {
        const std::uint64_t e = entry(id);
        return e == neverUsed ? unused : e == noLongerThere ? gone : present;
    }

    Fact get(int id) const // the fact must be present
    {
        const int* p = data_.data() + (entry(id) - firstPlace);
        const int* now = p + header;
        const int* next = now + p[2];
        return Fact{static_cast<char>(p[1]), Range{now, next}, Range{next, next + p[3]}};
    }

    void add(int id, char kind, const Literals& now, const Literals& next)
    {
        makeEntry(id) = data_.size() + firstPlace;
        const int head[header] = {id, kind, range(now).size(), range(next).size()};
        data_.insert(data_.end(), head, head + header);
        data_.insert(data_.end(), now.begin(), now.end());
        data_.insert(data_.end(), next.begin(), next.end());
    }

    void remove(int id) // the fact must be present
    {
        int* p = data_.data() + (entry(id) - firstPlace);
        p[1] = 0;
        garbage_ += length(p);
        makeEntry(id) = noLongerThere;
    }

    // Closes the holes left by remove() when they are more than half of the
    // array; the work is then paid for by the removed facts.
    void tidy()
    {
        if (garbage_ < 1000000 || garbage_ < data_.size() / 2) return;
        std::size_t to = 0;
        for (std::size_t from = 0; from < data_.size();) {
            const std::size_t n = length(&data_[from]);
            if (data_[from + 1] != 0) {
                makeEntry(data_[from]) = to + firstPlace;
                std::copy(data_.begin() + static_cast<std::ptrdiff_t>(from),
                          data_.begin() + static_cast<std::ptrdiff_t>(from + n),
                          data_.begin() + static_cast<std::ptrdiff_t>(to));
                to += n;
            }
            from += n;
        }
        data_.resize(to);
        garbage_ = 0;
    }

private:
    static const std::size_t header = 4;
    static const std::size_t pageSize = 512;
    // Entries of the table: these two, or firstPlace + the place in data_.
    enum : std::uint64_t { neverUsed = 0, noLongerThere = 1, firstPlace = 2 };

    static std::size_t length(const int* p)
    {
        return header + static_cast<std::size_t>(p[2]) + static_cast<std::size_t>(p[3]);
    }

    std::uint64_t entry(int id) const
    {
        const std::size_t page = static_cast<std::size_t>(id) / pageSize;
        if (page >= pages_.size() || !pages_[page]) return neverUsed;
        return pages_[page][static_cast<std::size_t>(id) % pageSize];
    }

    std::uint64_t& makeEntry(int id)
    {
        const std::size_t page = static_cast<std::size_t>(id) / pageSize;
        if (page >= pages_.size()) pages_.resize(page + 1);
        if (!pages_[page]) pages_[page] = std::make_unique<std::uint64_t[]>(pageSize); // all neverUsed
        return pages_[page][static_cast<std::size_t>(id) % pageSize];
    }

    std::vector<int> data_;
    std::size_t garbage_ = 0;
    std::vector<std::unique_ptr<std::uint64_t[]>> pages_;
};

// The propositions declared by v lines, for proofs and models.
class Declarations {
public:
    explicit Declarations(const Problem& problem) : problem_(problem) {}

    int count() const { return static_cast<int>(names_.size()) - 1; }
    const std::string& name(int p) const { return names_[static_cast<std::size_t>(p)]; }

    // The number in the problem of a declared proposition, 0 if not there.
    int inProblem(int p) const { return inProblem_[static_cast<std::size_t>(p)]; }

    //     v <n> <name>          "n = 1, 2, 3, ..."
    // "Names and numbers are unique." So the n-th v line has the number n.
    void declare(Reader& in)
    {
        const int n = in.positive("the number of a proposition");
        if (n != count() + 1) in.fail("proposition " + std::to_string(n) + " declared, but the next number is "
                                      + std::to_string(count() + 1));
        if (n > largestProposition) in.fail("too many propositions");
        std::string name = in.restOfLine("the name of a proposition");
        if (!known_.insert(name).second) in.fail("the name '" + name + "' is declared twice");
        const auto found = problem_.numbers.find(name);
        inProblem_.push_back(found == problem_.numbers.end() ? 0 : found->second);
        names_.push_back(std::move(name));
        in.endLine();
    }

    int literal(Reader& in, int l) const
    {
        if (std::abs(l) > count()) in.fail("proposition " + std::to_string(std::abs(l)) + " is not declared");
        return l;
    }

    std::string text(int l) const { return (l < 0 ? "not " : "") + name(std::abs(l)); }

private:
    const Problem& problem_;
    std::vector<std::string> names_{std::string()}; // there is no proposition 0
    std::vector<int> inProblem_{0};
    std::unordered_set<std::string> known_;
};

// ---------------------------------------------------------------------------
// 4. ProofChecker
// ---------------------------------------------------------------------------

// The invariant: "the propositions introduced by w, k and d have a fixed meaning,
// each defined from the propositions of the problem and those introduced before
// it. So every model of the problem has exactly one expansion with these
// meanings, and every fact outside blocks is true in it."
class ProofChecker {
public:
    ProofChecker(const Problem& problem, Reader& in) : in_(in), declared_(problem)
    {
        for (const Clause& c : problem.clauses) problemClauses_.insert(key(c));
    }

    // Reads the file from its second line. Returns if it is a proof.
    void check()
    {
        for (;;) {
            if (in_.atEndOfFile()) in_.fail("the file ends without a line q");
            const std::string word = in_.firstWord();
            if (word.empty()) in_.endLine();
            else if (word == "c") in_.skipComment();
            else if (word == "v") declare();
            else if (word == "i") input();
            else if (word == "w") introduceWaiting();
            else if (word == "k") introduceCounter();
            else if (word == "d") introduceConjunction();
            else if (word == "a") definition();
            else if (word == "r") propositionalStep(false);
            else if (word == "l") loopRule();
            else if (word == "n") inductionRule();
            else if (word == "x") forget();
            else if (word == "q") {
                theEnd();
                return;
            } else in_.fail("unknown kind of line '" + word + "' outside a block");
        }
    }

private:
    // ----- Words of a line -------------------------------------------------

    // A literal, or 0. Everything that occurs in any line but a v line is
    // read by this function, so that isNew() knows about it.
    int literalOrZero()
    {
        const int l = declared_.literal(in_, in_.integer("a literal or 0"));
        properties(l).used = true;
        return l;
    }

    //     lits 0
    void literals(Literals& set)
    {
        set.clear();
        while (const int l = literalOrZero()) set.push_back(l);
        makeSet(set);
    }

    //     I lits 0        U lits 0        S lits 0 lits 0        E lits 0 lit 0
    void clause(Clause& c)
    {
        const std::string kind = in_.word("the kind of a clause");
        if (kind != "I" && kind != "U" && kind != "S" && kind != "E") in_.fail("unknown kind of clause '" + kind + "'");
        c.kind = kind[0];
        literals(c.now);
        c.next.clear();
        if (c.kind == 'S') literals(c.next);
        if (c.kind == 'E') {
            const int l = literalOrZero();
            if (l == 0) in_.fail("a clause of kind E needs a literal after the first 0");
            c.next.push_back(l);
            in_.zero("a clause of kind E has one literal after the first 0");
        }
    }

    // "Every fact has an id, a positive number that no other fact of the file
    // has." This includes local facts and those forgotten by x.
    int newId()
    {
        const int id = in_.positive("the id of a fact");
        if (facts_.status(id) != Facts::unused) in_.fail("the id " + std::to_string(id) + " is used for a second time");
        return id;
    }

    Fact fact(int id) const
    {
        const Facts::Status status = id > 0 ? facts_.status(id) : Facts::unused;
        if (status == Facts::unused) in_.fail("there is no fact " + std::to_string(id));
        if (status == Facts::gone)
            in_.fail("the fact " + std::to_string(id) + " is no longer available (forgotten by x, or local to an earlier block)");
        return facts_.get(id);
    }

    Fact factOfKind(int id, char kind, const char* what) const
    {
        const Fact f = fact(id);
        if (f.kind != kind) in_.fail(std::string(what) + ": the fact " + std::to_string(id) + " is of another kind (" + f.kind + ")");
        return f;
    }

    void addFact(int id, const Clause& c) { facts_.add(id, c.kind, c.now, c.next); }

    // ----- Propositions ----------------------------------------------------

    struct Properties {
        bool used = false;  // occurs in some line other than its v line
        int waitsFor = 0;   // the literal l if introduced by  w <w> <l>
        char role = 0;      // 'e', 'd', 'q' or 'c' if introduced by a line k,
        std::size_t counter = 0; // the number of that line,
        std::size_t index = 0;   // and j for e_j and d_j, i for c_i, from 0
        std::size_t conjunction = 0; // if introduced by a line d: its number, from 1
    };

    struct Round { int l, w, e, d; };

    struct Counter {
        std::vector<Round> rounds;
        int q = 0;
        std::vector<int> c;
    };

    Properties& properties(int literal) { return properties_[static_cast<std::size_t>(std::abs(literal))]; }

    void declare()
    {
        declared_.declare(in_);
        properties_.emplace_back();
        values_.resize(values_.size() + 2, 0);
    }

    // "The proposition must be new: no proposition of the problem has its name,
    // and it does not occur in l or in any earlier line other than its v line."
    int newProposition(int p)
    {
        if (p <= 0) in_.fail("the number of a new proposition is expected");
        declared_.literal(in_, p);
        if (declared_.inProblem(p) != 0) in_.fail("the proposition " + declared_.name(p) + " is not new: it occurs in the problem");
        if (properties(p).used) in_.fail("the proposition " + declared_.name(p) + " is not new: it has been used before");
        properties(p).used = true;
        return p;
    }

    // ----- Input -----------------------------------------------------------

    // One string for each clause, so that clauses can be looked up. 0 is not a
    // literal and separates the two sets.
    static std::u32string key(const Clause& c)
    {
        std::u32string k(1, static_cast<char32_t>(c.kind));
        for (int l : c.now) k += static_cast<char32_t>(l);
        k += static_cast<char32_t>(0);
        for (int l : c.next) k += static_cast<char32_t>(l);
        return k;
    }

    //     i <id> <clause>
    // "The clause is a clause of the problem (the same kind, the same sets of
    // literals, by name)."
    void input()
    {
        const int id = newId();
        clause(clause_);
        Clause renamed = clause_; // with the numbers of the problem
        for (Literals* set : {&renamed.now, &renamed.next})
            for (int& l : *set) {
                const int p = declared_.inProblem(std::abs(l));
                if (p == 0) in_.fail("not a clause of the problem: " + declared_.name(std::abs(l)) + " does not occur there");
                l = l < 0 ? -p : p;
            }
        renamed.makeSets();
        if (problemClauses_.count(key(renamed)) == 0) in_.fail("not a clause of the problem: " + text(clause_));
        addFact(id, clause_);
        in_.endLine();
    }

    // ----- Waiting literals ------------------------------------------------

    //     w <w> <l>
    // "Its meaning: w holds in s_i exactly when l is false in s_i and true in
    // some later state s_j, j > i."
    void introduceWaiting()
    {
        const int w = in_.positive("the number of a new proposition");
        const int l = literalOrZero(); // marks l as used, so w cannot be in l
        if (l == 0) in_.fail("a literal is expected, not 0");
        properties(newProposition(w)).waitsFor = l;
        in_.endLine();
    }

    //     a <id> U <D, l, w> 0 <e>      "where e is the id of a fact E  D / l"
    bool isWaitingStart(const Clause& c, const Fact& e)
    {
        const int l = *e.next.begin();
        if (c.kind != 'U' || c.now.size() > static_cast<std::size_t>(e.now.size()) + 2) return false;
        for (int w : c.now) {
            if (w < 0 || properties(w).waitsFor != l) continue;
            Literals expected(e.now.begin(), e.now.end());
            expected.push_back(l);
            expected.push_back(w);
            makeSet(expected);
            if (c.now == expected) return true;
        }
        return false;
    }

    static bool is(const Clause& c, char kind, Literals now, Literals next)
    {
        makeSet(now);
        makeSet(next);
        return c.kind == kind && c.now == now && c.next == next;
    }

    //     a <id> S <-w> 0 <l, w> 0
    //     a <id> E <-w> 0 l 0
    //     a <id> E 0 <-w> 0
    bool isWaitingFact(const Clause& c)
    {
        // All three have -w as the only literal of the first set that is not empty.
        const Literals& first = c.now.empty() ? c.next : c.now;
        if (first.size() != 1 || first[0] > 0) return false;
        const int w = -first[0];
        const int l = properties(w).waitsFor;
        if (l == 0) return false;
        return is(c, 'S', {-w}, {l, w})
            || is(c, 'E', {-w}, {l})
            || is(c, 'E', {}, {-w});
    }

    // ----- Conjunctions ----------------------------------------------------

    //     d <p> lits 0
    // "Its meaning: p holds in a state exactly when all the literals do."
    void introduceConjunction()
    {
        const int p = in_.positive("the number of a new proposition");
        Literals all;
        literals(all); // marks them as used, so p cannot be one of them
        conjunctions_.push_back(all);
        properties(newProposition(p)).conjunction = conjunctions_.size();
        in_.endLine();
    }

    //     a <id> U <-p, l_i> 0
    //     a <id> U <p, -l_1, ..., -l_k> 0
    bool isConjunctionFact(const Clause& c)
    {
        if (c.kind != 'U') return false;
        for (int l : c.now) {
            const std::size_t number = properties(l).conjunction;
            if (number == 0) continue;
            const Literals& all = conjunctions_[number - 1];
            if (l < 0) {
                for (int k : all)
                    if (c.now.size() == 2 && is(c, 'U', {l, k}, {})) return true;
            } else if (c.now.size() == all.size() + 1) {
                Literals now{l};
                for (int k : all) now.push_back(-k);
                if (is(c, 'U', now, {})) return true;
            }
        }
        return false;
    }

    // ----- Counter ---------------------------------------------------------

    //     k <R> <l_1> <w_1> <e_1> <d_1> ... <l_m> <w_m> <e_m> <d_m> 0 <q> <c_1> ... <c_R> 0
    // "with R >= 1 and m >= 0, where w_j was introduced by w for l_j, and e_j,
    // d_j, q, c_i are new propositions, all different"
    void introduceCounter()
    {
        const std::size_t number = counters_.size();
        Counter k;
        const int R = in_.positive("the number R of rounds");
        while (const int l = literalOrZero()) {
            const int w = literalOrZero();
            if (w <= 0 || properties(w).waitsFor != l)
                in_.fail("the proposition after the literal " + declared_.text(l) + " was not introduced by w for it");
            Round r{l, w, 0, 0};
            r.e = newCounterProposition('e', number, k.rounds.size());
            r.d = newCounterProposition('d', number, k.rounds.size());
            k.rounds.push_back(r);
        }
        k.q = newCounterProposition('q', number, 0);
        for (int i = 0; i < R; ++i) k.c.push_back(newCounterProposition('c', number, k.c.size()));
        in_.zero("the end of the line k, after R propositions c_i");
        counters_.push_back(std::move(k));
        in_.endLine();
    }

    int newCounterProposition(char role, std::size_t counter, std::size_t index)
    {
        // As it is marked as used at once, all of them are different.
        const int p = newProposition(in_.integer("the number of a new proposition"));
        properties(p).role = role;
        properties(p).counter = counter;
        properties(p).index = index;
        return p;
    }

    // Is the clause one of the facts allowed for the counter lines? Each of
    // them, but the long one for q, has e_j, d_j or c_i and at most four
    // literals; so look at each literal for the j or i in question.
    bool isCounterFact(const Clause& c)
    {
        for (int l : c.now)
            if (l > 0 && properties(l).role == 'q' && isRoundComplete(c, counters_[properties(l).counter])) return true;
        if (c.now.size() + c.next.size() > 4) return false;
        for (const Literals* set : {&c.now, &c.next})
            for (int l : *set) {
                const Properties& p = properties(l);
                if ((p.role == 'e' || p.role == 'd') && isRoundFact(c, counters_[p.counter], p.index)) return true;
                if (p.role == 'c' && isCountFact(c, counters_[p.counter], p.index)) return true;
            }
        return false;
    }

    //     U  -e_j d_j -w_j l_j        U  e_j -d_j       U  e_j w_j      U  e_j -l_j
    //     U  -q e_j                   I  -d_j
    //     S  -e_j q / d_j             S  -q / -d_j      S  e_j / -d_j
    static bool isRoundFact(const Clause& c, const Counter& k, std::size_t j)
    {
        const int l = k.rounds[j].l, w = k.rounds[j].w, e = k.rounds[j].e, d = k.rounds[j].d, q = k.q;
        return is(c, 'U', {-e, d, -w, l}, {})
            || is(c, 'U', {e, -d}, {})
            || is(c, 'U', {e, w}, {})
            || is(c, 'U', {e, -l}, {})
            || is(c, 'U', {-q, e}, {})
            || is(c, 'I', {-d}, {})
            || is(c, 'S', {-e, q}, {d})
            || is(c, 'S', {-q}, {-d})
            || is(c, 'S', {e}, {-d});
    }

    //     U  q -e_1 ... -e_m
    static bool isRoundComplete(const Clause& c, const Counter& k)
    {
        if (c.now.size() != k.rounds.size() + 1) return false;
        Literals now{k.q};
        for (const Round& r : k.rounds) now.push_back(-r.e);
        return is(c, 'U', now, {});
    }

    // "for each i, with c_(i-1) left out when i = 1,"
    //     I  -c_i                     S  -c_i / c_i     S  -c_(i-1) -q / c_i
    //     S  c_i q / -c_i             S  c_i c_(i-1) / -c_i   (only for i > 1)
    // "and finally"
    //     E  (empty) / c_R
    static bool isCountFact(const Clause& c, const Counter& k, std::size_t i) // i from 0 here
    {
        const int ci = k.c[i], q = k.q;
        const bool first = i == 0, last = i + 1 == k.c.size();
        const int before = first ? 0 : k.c[i - 1];
        return is(c, 'I', {-ci}, {})
            || is(c, 'S', {-ci}, {ci})
            || (first ? is(c, 'S', {-q}, {ci}) : is(c, 'S', {-before, -q}, {ci}))
            || is(c, 'S', {ci, q}, {-ci})
            || (!first && is(c, 'S', {ci, before}, {-ci}))
            || (last && is(c, 'E', {}, {ci}));
    }

    //     a <id> <clause> [<e>]
    void definition()
    {
        const int id = newId();
        clause(clause_);
        if (!in_.atEndOfLine()) {
            const int e = in_.positive("the id of a fact of kind E");
            if (!isWaitingStart(clause_, factOfKind(e, 'E', "the reference at the end")))
                in_.fail("not the clause D, l, w for the fact " + std::to_string(e) + " and a proposition w introduced for its l: "
                         + text(clause_));
        } else if (!isWaitingFact(clause_) && !isCounterFact(clause_) && !isConjunctionFact(clause_)) {
            in_.fail("not one of the facts allowed by a line w, k or d: " + text(clause_));
        }
        addFact(id, clause_);
        in_.endLine();
    }

    // ----- Propositional steps ---------------------------------------------

    // "Read the literals over two states x and y = the next one". The value of
    // a proposition in a state is 1 (true), -1 (false) or 0 (no value).
    enum State { x = 0, y = 1 };

    std::size_t place(int l, State s) const { return 2 * static_cast<std::size_t>(std::abs(l)) + s; }

    // 1: the literal is true, -1: it is false, 0: no value.
    int value(int l, State s) const { return l > 0 ? values_[place(l, s)] : -values_[place(l, s)]; }

    void makeTrue(int l, State s)
    {
        values_[place(l, s)] = l > 0 ? 1 : -1;
        assigned_.push_back(place(l, s));
    }

    //     r <id> <clause> <hint> ... 0
    // "The step is correct if unit propagation refutes its negation with the
    // hints in the order given". Returns the id of the new fact.
    int propositionalStep(bool inBlock)
    {
        const int id = newId();
        clause(clause_);
        if (clause_.kind == 'E') in_.fail("a clause of kind E cannot be derived by r");
        if (inBlock && clause_.kind != 'S') in_.fail("the r lines in a block all have kind S");

        // "start with every literal of the clause false (if the clause has
        // complementary literals in the same state, the step is correct at once)"
        bool derived = false;
        for (int l : clause_.now) derived = !makeFalse(l, x) || derived;
        for (int l : clause_.next) derived = !makeFalse(l, y) || derived;

        // After the refutation "later hints are ignored", but a hint that does
        // not name "a fact of kind I, U or S that may be used at this place"
        // makes the step wrong "also among the hints that are ignored".
        for (std::size_t n = 1; const int hint = in_.integer("a hint or 0"); ++n)
            derived = useHint(hint, n, derived);
        if (!derived) in_.fail("the hints end without a refutation; not derived: " + text(clause_));

        for (std::size_t p : assigned_) values_[p] = 0;
        assigned_.clear();
        addFact(id, clause_);
        in_.endLine();
        return id;
    }

    bool makeFalse(int l, State s) // false if the literal is true already
    {
        if (value(l, s) == 0) makeTrue(-l, s);
        return value(l, s) < 0;
    }

    // What a hint looks like under the current assignment.
    struct Look {
        int open = 0; // the number of literals without a value
        int l = 0;    // the last one of them
        State s = x;
        int trueLiteral = 0;
        State trueState = x;
    };

    void look(const Range& literals, State s, Look& result) const
    {
        for (int l : literals) {
            const int v = value(l, s);
            if (v == 0) {
                ++result.open;
                result.l = l;
                result.s = s;
            } else if (v > 0) {
                result.trueLiteral = l;
                result.trueState = s;
            }
        }
    }

    // Returns whether the clause is derived now. n is the number of the hint in
    // the line, for messages only.
    bool useHint(int hint, std::size_t n, bool derived)
    {
        const Fact f = fact(std::abs(hint));
        Look r;
        if (hint < 0) {
            // "hint n, fact of kind U: its literals at x; hint -n: at y"
            if (f.kind != 'U') wrongHint(hint, n, "only a fact of kind U may be used in the next state");
            if (!derived) look(f.now, y, r);
        } else if (f.kind == 'I') {
            // "fact of kind I (only if the clause to be derived has kind I)"
            if (clause_.kind != 'I') wrongHint(hint, n, "a fact of kind I may be used only to derive a clause of kind I");
            if (!derived) look(f.now, x, r);
        } else if (f.kind == 'U' || f.kind == inductionHypothesis) {
            // "Used as a hint, the line h with J_j stands for J_j at x"
            if (!derived) look(f.now, x, r);
        } else if (f.kind == 'S') {
            // "fact of kind S: the first set at x, the second at y"
            if (!derived) look(f.now, x, r);
            if (!derived) look(f.next, y, r);
        } else if (f.kind == loopHypothesis) {
            // "the line h with the member C_j stands for the clause S (empty) / C_j, g"
            if (!derived) look(f.next, y, r);
        } else {
            wrongHint(hint, n, "a fact of kind E cannot be a hint");
        }
        if (derived) return true;

        // "all literals are false: the clause is derived"
        // "all but one are false and that one has no value: make it true"
        // "otherwise the step is wrong"
        if (r.trueLiteral != 0) wrongHint(hint, n, "its literal " + text(r.trueLiteral, r.trueState) + " is true already");
        if (r.open > 1) wrongHint(hint, n, std::to_string(r.open) + " of its literals have no value, one of them "
                                           + text(r.l, r.s));
        if (r.open == 0) return true;
        makeTrue(r.l, r.s);
        return false;
    }

    [[noreturn]] void wrongHint(int hint, std::size_t n, const std::string& why) const
    {
        in_.fail("hint " + std::to_string(hint) + " (number " + std::to_string(n) + " of the step): " + why);
    }

    // ----- Blocks ----------------------------------------------------------

    // "A block starts with l or n, continues with its h lines, then r lines,
    // then p lines, then c lines, and ends with e." Below, word_ is the first
    // word of the current line, which has not been dealt with yet.

    void nextLineOfBlock()
    {
        if (in_.atEndOfFile()) in_.fail("the file ends inside a block");
        word_ = in_.firstWord();
        if (word_.empty()) in_.fail("empty line in a block");
    }

    //     h <id> lits 0
    //     r <id> S ... 0
    // The h and r lines of a block. For a loop, g is the literal of the fact E.
    void hypothesesAndSteps(char kind, int g)
    {
        locals_.clear();
        withoutP_.clear();
        for (nextLineOfBlock(); word_ == "h"; nextLineOfBlock()) {
            const int id = newId();
            Literals member, standsFor;
            literals(member);
            if (kind == loopHypothesis) {
                standsFor = member;
                standsFor.push_back(g);
                makeSet(standsFor);
            }
            facts_.add(id, kind, member, standsFor);
            locals_.push_back(id);
            withoutP_.insert(id);
            in_.endLine();
        }
        if (locals_.empty()) in_.fail("a block needs at least one line h, but here is '" + word_ + "'");
        for (; word_ == "r"; nextLineOfBlock()) {
            locals_.push_back(propositionalStep(true));
        }
    }

    // The first word after p, and the last of a line c. Hypotheses of earlier
    // blocks are gone, so one that is there belongs to this block.
    Fact hypothesis(int id, char kind) const { return factOfKind(id, kind, "the id of a line h of this block is expected"); }

    // "one line for each member"
    void memberHasP(int id)
    {
        if (withoutP_.erase(id) == 0) in_.fail("a second line p for the line h " + std::to_string(id));
    }

    void allMembersHaveP() const
    {
        if (!withoutP_.empty()) in_.fail("no line p for the line h " + std::to_string(*withoutP_.begin()));
    }

    // "The facts of the h and r lines are local: their ids may be used only in
    // the block (and no other fact may ever have them)."
    void endOfBlock()
    {
        if (word_ != "e") in_.fail("unexpected line '" + word_ + "' in a block (the order is h, r, p, c, e)");
        in_.endLine();
        for (int id : locals_) facts_.remove(id);
        facts_.tidy();
    }

    //     l <e>                        "e is the id of a fact  E  D / g"
    //     h <id> lits 0                "one line for each member C_1, ..., C_n (n >= 1)"
    //     r <id> S ... 0
    //     p <h id> <r id>              "one line for each member"
    //     c <id> lits 0 <h id> 0       "any number of conclusions"
    //     e
    void loopRule()
    {
        const Fact eventuality = factOfKind(in_.positive("the id of a fact of kind E"), 'E', "the eventuality of a loop");
        const Literals D(eventuality.now.begin(), eventuality.now.end());
        const int g = *eventuality.next.begin();
        in_.endLine();
        hypothesesAndSteps(loopHypothesis, g);

        // "A line p names a clause S P / N with N empty and P a subset of the
        // member. It may be local or a fact from before the block."
        for (; word_ == "p"; nextLineOfBlock()) {
            const int h = in_.positive("the id of a line h");
            const Fact member = hypothesis(h, loopHypothesis);
            memberHasP(h);
            const Fact step = factOfKind(in_.positive("the id of a step clause"), 'S', "the step clause of a line p");
            if (!step.next.empty()) in_.fail("the second set of the step clause is not empty");
            if (!contains(member.now, step.now)) in_.fail("the first set of the step clause is not a subset of the member");
            in_.endLine();
        }
        allMembersHaveP();

        // "A conclusion for the member C_j is a fact of kind U whose clause
        // contains D, g and C_j; if D is empty it only has to contain C_j."
        for (; word_ == "c"; nextLineOfBlock()) {
            const int id = newId();
            const Fact member = conclusion(loopHypothesis);
            const Range clause = range(clause_.now);
            if (!contains(clause, member.now)) in_.fail("the conclusion does not contain the member");
            if (!D.empty() && !contains(clause, range(D))) in_.fail("the conclusion does not contain the literals D of the eventuality");
            if (!D.empty() && !contains(clause, g)) in_.fail("the conclusion does not contain the literal g of the eventuality");
            addFact(id, clause_);
            in_.endLine();
        }
        endOfBlock();
    }

    //     n
    //     h <id> lits 0                "one line for each clause J_1, ..., J_n (n >= 1)"
    //     r <id> S ... 0
    //     p <h id> <i id> <r id>       "one line for each clause"
    //     c <id> lits 0 <h id> 0       "any number of conclusions"
    //     e
    void inductionRule()
    {
        in_.endLine();
        hypothesesAndSteps(inductionHypothesis, 0);

        // "the second number names a fact of kind I or U from before the block
        // whose clause is a subset of J_j; the third names a clause S P / N
        // with P empty and N a subset of J_j (local, or a fact from before the
        // block)." No local fact has kind I or U.
        for (; word_ == "p"; nextLineOfBlock()) {
            const int h = in_.positive("the id of a line h");
            const Fact member = hypothesis(h, inductionHypothesis);
            memberHasP(h);
            const Fact base = fact(in_.positive("the id of a fact of kind I or U"));
            if (base.kind != 'I' && base.kind != 'U') in_.fail("the base case is not a fact of kind I or U");
            if (!contains(member.now, base.now)) in_.fail("the base case is not a subset of the clause of the line h");
            const Fact step = factOfKind(in_.positive("the id of a step clause"), 'S', "the step clause of a line p");
            if (!step.now.empty()) in_.fail("the first set of the step clause is not empty");
            if (!contains(member.now, step.next)) in_.fail("the second set of the step clause is not a subset of the clause of the line h");
            in_.endLine();
        }
        allMembersHaveP();

        // "A conclusion for J_j is a fact of kind U whose clause contains J_j."
        for (; word_ == "c"; nextLineOfBlock()) {
            const int id = newId();
            const Fact member = conclusion(inductionHypothesis);
            if (!contains(range(clause_.now), member.now)) in_.fail("the conclusion does not contain the clause of the line h");
            addFact(id, clause_);
            in_.endLine();
        }
        endOfBlock();
    }

    // The part  lits 0 <h id> 0  of a line c: the literals go to clause_, the
    // result is the line h.
    Fact conclusion(char kind)
    {
        clause_.kind = 'U';
        literals(clause_.now);
        clause_.next.clear();
        const Fact member = hypothesis(in_.positive("the id of a line h"), kind);
        in_.zero("the end of a line c, after one line h");
        return member;
    }

    // ----- The end ---------------------------------------------------------

    //     x <id> ... 0
    // "outside a block, says that these facts are not used again"
    void forget()
    {
        int id = in_.positive("the id of a fact");
        do {
            fact(id); // it must be there
            facts_.remove(id);
            id = in_.integer("the id of a fact or 0");
        } while (id != 0);
        in_.endLine();
        facts_.tidy();
    }

    //     q <id>
    // "names a fact of kind I, U or S outside blocks whose sets are all empty.
    // It is the last line, and it must be there."
    void theEnd()
    {
        const int id = in_.positive("the id of a fact");
        const Fact f = fact(id);
        if (f.kind != 'I' && f.kind != 'U' && f.kind != 'S') in_.fail("the fact " + std::to_string(id) + " is not of kind I, U or S");
        if (!f.now.empty() || !f.next.empty()) in_.fail("the fact " + std::to_string(id) + " is not the empty clause");
        in_.endLine();
        if (!in_.atEndOfFile()) in_.fail("text after the line q");
    }

    // ----- Messages --------------------------------------------------------

    std::string text(int l, State s) const
    {
        return s == x ? declared_.text(l) : "next(" + declared_.text(l) + ")";
    }

    std::string text(const Clause& c) const
    {
        std::string result(1, c.kind);
        const char* separator = " ";
        for (const Literals* set : {&c.now, &c.next}) {
            for (int l : *set) {
                if (result.size() > 300) return result + " ...";
                result += separator + declared_.text(l);
                separator = ", ";
            }
            if (set == &c.now && (c.kind == 'S' || c.kind == 'E')) separator = " / ";
        }
        return result;
    }

    Reader& in_;
    Declarations declared_;
    std::unordered_set<std::u32string> problemClauses_;
    Facts facts_;
    std::vector<Properties> properties_{Properties()}; // by proposition; 0 is not used
    std::vector<Counter> counters_;
    std::vector<Literals> conjunctions_;

    std::vector<signed char> values_{0, 0};  // by place()
    std::vector<std::size_t> assigned_;      // the places that have a value
    Clause clause_;                          // the clause of the current line

    std::string word_;                       // these three are for blocks
    std::vector<int> locals_;
    std::unordered_set<int> withoutP_;
};

// ---------------------------------------------------------------------------
// 5. ModelChecker
// ---------------------------------------------------------------------------

//     trp-model 1
//     v <n> <name>
//     s lits 0            "one line for each state s_0, ..., s_(k-1), k >= 1"
//     b <j>               "0 <= j < k: after s_(k-1) comes s_j again"
class ModelChecker {
public:
    ModelChecker(const Problem& problem, Reader& in) : problem_(problem), in_(in), declared_(problem) {}

    void check()
    {
        readFile();
        // The number in the file for each proposition of the problem, or 0:
        // "one that is missing is taken as false".
        inFile_.assign(problem_.numbers.size() + 1, 0);
        for (int p = 1; p <= declared_.count(); ++p) inFile_[static_cast<std::size_t>(declared_.inProblem(p))] = p;
        inFile_[0] = 0;
        for (std::size_t n = 0; n < problem_.clauses.size(); ++n) evaluate(problem_.clauses[n], n + 1);
    }

private:
    void readFile()
    {
        for (;;) {
            if (in_.atEndOfFile()) in_.fail("the file ends without a line b");
            const std::string word = in_.firstWord();
            if (word.empty()) in_.endLine();
            else if (word == "c") in_.skipComment();
            else if (word == "v") {
                // A state gives a value to every declared proposition.
                if (!lines_.empty()) in_.fail("line v after a line s");
                declared_.declare(in_);
            } else if (word == "s") state();
            else if (word == "b") break;
            else in_.fail("unknown kind of line '" + word + "' in a model");
        }
        const int j = in_.integer("the number of a state");
        if (j < 0 || static_cast<std::size_t>(j) >= lines_.size()) in_.fail("there is no state " + std::to_string(j));
        back_ = static_cast<std::size_t>(j);
        in_.endLine();
        if (!in_.atEndOfFile()) in_.fail("text after the line b");
    }

    // "A state line lists, for every declared proposition, the literal that is
    // true."
    void state()
    {
        const std::size_t start = values_.size();
        values_.resize(start + static_cast<std::size_t>(declared_.count()) + 1, 0);
        int given = 0;
        while (const int l = declared_.literal(in_, in_.integer("a literal or 0"))) {
            signed char& v = values_[start + static_cast<std::size_t>(std::abs(l))];
            const signed char wanted = l > 0 ? 1 : -1;
            if (v == -wanted) in_.fail("both values for the proposition " + declared_.name(std::abs(l)));
            if (v == 0) ++given;
            v = wanted;
        }
        if (given != declared_.count()) in_.fail("the state has values for " + std::to_string(given) + " of the "
                                                 + std::to_string(declared_.count()) + " propositions");
        lines_.push_back(in_.line());
        in_.endLine();
    }

    bool holds(int literal, std::size_t state) const // a literal of the problem
    {
        const int p = inFile_[static_cast<std::size_t>(std::abs(literal))];
        const std::size_t width = static_cast<std::size_t>(declared_.count()) + 1;
        const bool value = p != 0 && values_[state * width + static_cast<std::size_t>(p)] > 0;
        return literal > 0 ? value : !value;
    }

    bool holds(const Literals& set, std::size_t state) const
    {
        for (int l : set)
            if (holds(l, state)) return true;
        return false;
    }

    // Every state of the infinite sequence is a copy of one of the k states,
    // and what comes after it is the same for each copy.
    void evaluate(const Clause& c, std::size_t number) const
    {
        const std::size_t k = lines_.size();
        if (c.kind == 'I') {
            if (!holds(c.now, 0)) isFalse(number, 0);
        } else if (c.kind == 'U') {
            for (std::size_t i = 0; i < k; ++i)
                if (!holds(c.now, i)) isFalse(number, i);
        } else if (c.kind == 'S') {
            for (std::size_t i = 0; i < k; ++i)
                if (!holds(c.now, i) && !holds(c.next, i + 1 < k ? i + 1 : back_)) isFalse(number, i);
        } else {
            // From every state one gets to each state of the loop.
            bool later = false;
            for (std::size_t i = back_; i < k; ++i) later = later || holds(c.next, i);
            for (std::size_t i = k; i-- > 0;) {
                later = later || holds(c.next, i);
                if (!later && !holds(c.now, i)) isFalse(number, i);
            }
        }
    }

    [[noreturn]] void isFalse(std::size_t clause, std::size_t state) const
    {
        throw Rejected{lines_[state], "clause number " + std::to_string(clause) + " of the problem (counted from 1) is false in the state "
                                      + std::to_string(state)};
    }

    const Problem& problem_;
    Reader& in_;
    Declarations declared_;
    std::vector<signed char> values_;  // one row for each state
    std::vector<std::uint64_t> lines_; // the line of each state, for messages
    std::size_t back_ = 0;
    std::vector<int> inFile_;
};

// ---------------------------------------------------------------------------
// 6. main
// ---------------------------------------------------------------------------

// Returns the answer that has been verified.
const char* checkFile(const char* problemName, const char* fileName)
{
    const Problem problem = ProblemReader(problemName).read();
    Reader in(fileName);
    // "The first line is trp-proof 1 or trp-model 1."
    const std::string format = in.atEndOfFile() ? std::string() : in.firstWord();
    if (format != "trp-proof" && format != "trp-model") in.fail("the first line is neither 'trp-proof 1' nor 'trp-model 1'");
    if (in.integer("the version of the format") != 1) in.fail("unknown version of the format");
    in.endLine();
    if (format == "trp-proof") {
        ProofChecker(problem, in).check();
        return "Unsatisfiable";
    }
    ModelChecker(problem, in).check();
    return "Satisfiable";
}

int report(const std::string& line, int status)
{
    // An answer that could not be written is no answer.
    if (std::printf("%s\n", line.c_str()) < 0 || std::fflush(stdout) != 0) return 2;
    return status;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 3) {
        std::fprintf(stderr, "usage: trp_check PROBLEM FILE\n");
        return 2;
    }
    try {
        const std::string answer = checkFile(argv[1], argv[2]);
        return report("VERIFIED " + answer, 0);
    } catch (const Rejected& r) {
        return report("REJECTED: line " + std::to_string(r.line) + ": " + r.reason, 1);
    } catch (const Unusable& u) {
        std::fprintf(stderr, "trp_check: %s\n", u.reason.c_str());
    } catch (const std::exception& e) { // out of memory
        std::fprintf(stderr, "trp_check: %s\n", e.what());
    }
    return 2;
}
