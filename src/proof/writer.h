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
#ifndef __PROOF_WRITER_H__
#define __PROOF_WRITER_H__

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include "proof/log.h"
#include "proof/model.h"

namespace Proofs
{
    // The proof could not be made or written: never expected, except for
    // the lack of memory or disk space, and never to be passed over in
    // silence. Nothing is left in the file then.
    struct Failure : public std::runtime_error
    {
        explicit Failure(const std::string& what) : std::runtime_error(what) { }
    };

    // another file of the run: what it is, and its name (empty if none)
    struct OtherFile
    {
        const char* what;
        std::string name;
    };

    // a file that an option asks to write
    struct Output
    {
        const char* option;     // for messages
        std::string name;       // empty if not given
    };

    // At the start of a run: throws Failure if one of the outputs cannot be
    // written, or is one of the others or another output, before time is spent on
    // the search. Nothing is changed then. Otherwise removes old files of these
    // names, which must not be taken for the results of this run
    void
    prepareFiles(const std::vector<Output>& outputs, const std::vector<OtherFile>& others);

    // Each writes the file under another name and renames it when it is
    // complete, and returns the number of facts or states in it. Every step of a
    // proof is checked on the way, by the rule the checker uses.

    // Calls write, which returns what the functions below return, and tells
    // the user how it went: a line on the standard output, unless quiet; a
    // failure always, on the standard error. Returns the exit status: 0, or
    // 4 when there is an answer but no proof
    template<typename Write>
    int
    report(const char* what, const char* unit, const std::string& file, bool quiet, Write write)
    {
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        try
        {
            const unsigned long size = write();
            if (!quiet)
                std::cout << what << " written to " << file << " (" << size << " " << unit << ", "
                    << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()
                    << "s)" << std::endl;
            return 0;
        }
        catch (const std::exception& e)
        {
            std::cout.flush();
            std::cerr << "NO " << (std::string(what) == "Model" ? "MODEL" : "PROOF") << " WRITTEN: " << e.what() << std::endl;
            return 4;
        }
    }

    // writes any other text in this way
    void
    writeText(const std::string& text, const std::string& file);

    // the refutation that ends with log.getContradiction()
    unsigned long
    writeRefutation(const Log& log, const std::string& file);

    // the refutation of an input with an empty initial clause
    unsigned long
    writeEmptyInput(const std::string& file);

    // The refutation by the counting rule from the input clauses only. May
    // run next to the prover: reads only what Log::start has set
    unsigned long
    writeCounting(const Log& log, const Counting& counting, const std::string& file);

    // checks the model against the input clauses in log, and writes it
    unsigned long
    writeModel(const Log& log, const Model& model, const std::string& file);
} // namespace Proofs
#endif // __PROOF_WRITER_H__
