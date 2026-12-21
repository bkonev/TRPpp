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
#ifndef __LTL_PARSER_H__
#define __LTL_PARSER_H__

#include <string>
#include "ltl/formula.h"

namespace Ltl
{
    // The input dialects (see doc/ltl_input.md), each the syntax of one
    // tool, never guessed:
    //  - Trp: the OCaml clausifier's (always, sometime, next, until,
    //    unless, True, False; & binds most tightly, then ->, |, <->,
    //    unless, until; all left-associative), with the symbols of other
    //    tools that it rejected (!, &&, ||, [], <> ...) as synonyms;
    //  - Spot: Spot's (G, F, X, U, W, R, M, V, true, false, X[n], F[n:m],
    //    G[n:m]; unary operators bind most tightly, then U W R M, &, xor,
    //    |, and -> and <-> together);
    //  - NuSMV: the LTL of NuSMV's LTLSPEC (X, G, F, U, V, TRUE, FALSE,
    //    xor, xnor; U and V bind more tightly than &, then | xor xnor,
    //    <->, ->), refusing its past and CTL operators.
    // Trp is the default: a formula written for the clausifier means what
    // it meant before.
    enum class Syntax { Trp, Spot, NuSMV };

    // the name of a dialect (trp, spot, nusmv); false if there is none
    bool syntaxByName(const std::string& name, Syntax& syntax);

    // Parses one formula. Throws Ltl::Error with the position on errors.
    const Node* parse(const std::string& text, Store& store, Syntax syntax = Syntax::Trp);
} // namespace Ltl

#endif // __LTL_PARSER_H__
