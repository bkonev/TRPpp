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
    // The two input dialects (see doc/ltl_input.md):
    //  - trp: the syntax of the OCaml clausifier (always, sometime, next,
    //    until, unless, True, False; & binds tightest, then ->, |, <->,
    //    unless, until; all left-associative), extended with the symbols
    //    of other tools that used to be errors (!, &&, ||, [], <> ...);
    //  - standard: the syntax shared by Spot, NuSMV, Aalta, BLACK and
    //    others (G, F, X, U, W, R, M, V, true/false ...; unary operators
    //    bind tightest, then U W R M, &, |, xor, ->, <->).
    // trp is the default: a formula written for the clausifier means what
    // it meant before. The two differ, for instance, in a | b -> c, which
    // is a | (b -> c) in the trp syntax and (a | b) -> c in the standard one.
    enum class Syntax { Trp, Standard };

    // Parses one formula. Throws Ltl::Error with the position on errors.
    const Node* parse(const std::string& text, Store& store, Syntax syntax = Syntax::Trp);
} // namespace Ltl

#endif // __LTL_PARSER_H__
