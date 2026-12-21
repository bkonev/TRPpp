/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  LTL to SNF translation                                * */
/* *                                                        * */
/* *  A C++ port of the propositional part of the OCaml     * */
/* *  clausifier (Clausifier/mine): the same SNF, byte for  * */
/* *  byte, for every input the OCaml version accepts.      * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __LTL_TRANSLATE_H__
#define __LTL_TRANSLATE_H__

#include <ostream>
#include <string>
#include "ltl/formula.h"
#include "ltl/parser.h"
#include "ltl/snf.h"

namespace Ltl
{
    struct Options
    {
        // simplify the formula before translating it (OCaml -s)
        bool simplify = true;
        // simplify chains in one step (OCaml -sfast)
        bool fast = false;
        // translate disjunctions of non-literals by renaming (OCaml -r)
        bool renaming = true;
        // departures from the OCaml translation (snf.h), all by default;
        // with none (option --legacy) the SNF is the OCaml one, byte for
        // byte. (Without share, a subformula is renamed at each occurrence,
        // and for nested operators whose negation repeats an argument, as
        // not (f until g) is (not g) unless (not f and not g), the SNF
        // doubles at each level.)
        Improvements improvements = Improvements::all();
        Syntax syntax = Syntax::Trp;
        // rename propositions called like keywords of the SNF syntax
        bool safeNames = false;
    };

    // The SNF of an LTL formula, as text in the syntax of TRP++, written
    // to out. Throws Ltl::Error, before anything is written.
    void translate(const std::string& formula, const Options& options, std::ostream& out);

    // the same, as a string
    std::string translate(const std::string& formula, const Options& options);

    // Does the text look like SNF (it starts with "and(")?
    bool looksLikeSnf(const std::string& text);
} // namespace Ltl

#endif // __LTL_TRANSLATE_H__
