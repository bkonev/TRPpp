/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Where a clause comes from: the rule and its premises, * */
/* *  as numbers                                            * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __PROVENANCE_H__
#define __PROVENANCE_H__

#include <string>
#include <vector>
#include "misc/scalar.h"

namespace PropositionalProver
{
    // Every clause carries the rule that made it and up to two numbers,
    // usually the ids of its premises. The text shown with a clause (dump) and the
    // proof (prover/proof.h) are made from this record. It used to be a
    // text itself, made for every resolvent, although almost none is ever
    // printed.
    struct Provenance
    {
        enum Rule : unsigned char
        {
            unknown,
            // clauses of the input
            inputInitial, inputUniversal, inputStep, inputEventuality,
            resolvent,          // of clauses first and second
            // loop search
            loopEmpty,          // "false", the first candidate
            loopUniversal,      // the universal clause first, at the next moment
            loopCandidate,      // next(C or l) for the candidate first
            // augmentation
            augmentStep, augmentUniversal, augmentEventuality,
            // Conclusions from loop number first (see Proofs::Log; 0 if there
            // is no proof) for its member number second
            loopSingle, loopStep, loopUniversalConclusion, loopDfk,
            frame,              // a certificate of the frame search
            relevance,          // made for a test only
            // a conclusion of the induction or the counting rule: the note
            // number first says from what, second is the number of the
            // clause among the rule's conclusions
            note
        };
        Rule rule = unknown;
        clauseid_t first = 0;
        clauseid_t second = 0;

        Provenance(Rule r = unknown, clauseid_t f = 0, clauseid_t s = 0)
        : rule(r), first(f), second(s)
        { }

        // Keeps a text for clauses with the rule "note"; returns its number
        static clauseid_t
        addNote(const std::string& text);

        // the text shown with the clause
        std::string
        text() const;

    private:
        static std::vector<std::string> ourNotes;
    };
} // namespace PropositionalProver
#endif // __PROVENANCE_H__
