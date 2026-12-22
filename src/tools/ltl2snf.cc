/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  ltl2snf: the LTL to SNF translator on its own, with   * */
/* *  the options of the OCaml clausifier                   * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>
#include "ltl/translate.h"

namespace
{
    // The output file, opened when the first text is written to it. The
    // translation reports an error before it writes anything, so a wrong
    // formula leaves an existing file as it was.
    class LateFile : public std::streambuf
    {
    public:
        explicit LateFile(const std::string& name) : myName(name) { }

        // false: the file could not be opened
        bool isOpen() const { return myFile.is_open(); }

    protected:
        int_type
        overflow(int_type c) override
        {
            if (traits_type::eq_int_type(c, traits_type::eof()))
                return traits_type::not_eof(c);
            return open() ? myFile.sputc(traits_type::to_char_type(c)) : traits_type::eof();
        }

        std::streamsize
        xsputn(const char* s, std::streamsize n) override
        {
            return open() ? myFile.sputn(s, n) : 0;
        }

        int
        sync() override
        {
            return open() ? myFile.pubsync() : -1;
        }

    private:
        std::string myName;
        std::filebuf myFile;
        bool myTried = false;

        bool
        open()
        {
            if (!myTried)
            {
                myTried = true;
                myFile.open(myName, std::ios::out | std::ios::binary);
            }
            return myFile.is_open();
        }
    };

    void
    usage(std::ostream& os)
    {
        os << "Usage: ltl2snf [-r] [-s | -sfast] [--legacy | --improve=LIST] [--syntax=trp|spot|nusmv]\n"
              "               [-i infile] [-o outfile]\n"
              "  -r       transform to CNF by renaming (use -r -s for TRP++)\n"
              "  -s       simplify the formula first (-sref is the same)\n"
              "  -sfast   simplify chains in one step (equivalent, may differ from -s)\n"
              "  --legacy translate exactly as the OCaml clausifier, without the\n"
              "           improvements that make the SNF smaller (a repeated subformula\n"
              "           at each occurrence: the SNF can be exponentially larger)\n"
              "  --improve=LIST  only these departures from the OCaml translation\n"
              "           (default: all): share, until, cnf, top, alias, inline, order,\n"
              "           or none (as --legacy); see doc/ltl_input.md\n"
              "  --syntax input dialect: trp (the clausifier's, the default), spot or\n"
              "           nusmv (the LTL of NuSMV's LTLSPEC); see doc/ltl_input.md\n"
              "  -i, -o   input and output files (default: standard input and output)\n"
              "A proposition named like a word of the SNF syntax (and, or, not, always,\n"
              "sometime, next, order) is renamed by adding _, except with --legacy.\n";
    }

    // --improve=share,top,...: false for an unknown name
    bool
    improvements(const std::string& list, Ltl::Improvements& result)
    {
        result = Ltl::Improvements();
        if (list == "none") return true;
        if (list == "all") { result = Ltl::Improvements::all(); return true; }
        std::istringstream in(list);
        std::string name;
        while (std::getline(in, name, ','))
        {
            if (name == "share") result.share = true;
            else if (name == "until") result.until = true;
            else if (name == "cnf") result.cnf = true;
            else if (name == "top") result.top = true;
            else if (name == "alias") result.alias = true;
            else if (name == "inline") result.inline_ = true;
            else if (name == "order") result.order = true;
            else return false;
        }
        return true;
    }
}

int
main(int argc, char** argv)
{
    Ltl::Options options;
    options.simplify = false;   // as the OCaml clausifier: off unless asked
    options.renaming = false;
    std::string in, out;
    for (int k = 1; k < argc; ++k)
    {
        const std::string a = argv[k];
        if (a == "-r") options.renaming = true;
        else if (a == "--legacy") options.improvements = Ltl::Improvements();
        else if (a.compare(0, 10, "--improve=") == 0)
        {
            if (!improvements(a.substr(10), options.improvements)) { usage(std::cerr); return 2; }
        }
        else if (a == "-s" || a == "-sref") options.simplify = true;
        else if (a == "-sfast") { options.simplify = true; options.fast = true; }
        else if (a == "-i" && k + 1 < argc) in = argv[++k];
        else if (a == "-o" && k + 1 < argc) out = argv[++k];
        else if (a.compare(0, 9, "--syntax=") == 0)
        {
            if (!Ltl::syntaxByName(a.substr(9), options.syntax)) { usage(std::cerr); return 2; }
        }
        else if (a == "-h" || a == "--help") { usage(std::cout); return 0; }
        else { usage(std::cerr); return 2; }
    }
    // with none of the improvements the output is the OCaml clausifier's,
    // names included
    options.safeNames = options.improvements.any();
    std::string text;
    if (in.empty())
        text.assign(std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>());
    else
    {
        std::ifstream f(in, std::ios::binary);
        if (!f) { std::cerr << "Cannot open " << in << std::endl; return 1; }
        text.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    // the SNF is written as it is printed: it can be much larger than
    // the formula
    LateFile file(out);
    std::ostream written(out.empty() ? std::cout.rdbuf() : &file);
    try
    {
        Ltl::translate(text, options, written);
    }
    catch (const Ltl::Error& e)
    {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    written.flush();
    if (!out.empty() && !file.isOpen()) { std::cerr << "Cannot open " << out << std::endl; return 1; }
    if (!written) { std::cerr << "Cannot write the output" << std::endl; return 1; }
    return 0;
}
