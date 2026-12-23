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
#ifndef __PROOF_MODEL_H__
#define __PROOF_MODEL_H__

#include <string>
#include <vector>
#include "proof/log.h"

namespace Proofs
{
    // The states of a model, over the propositions called names; after the last
    // state comes states[loop]
    struct Model
    {
        std::vector<std::string> names;
        std::vector<std::vector<bool>> states;
        size_t loop = 0;
    };

    // "Satisfiable" because nothing new can be derived is an answer, but not
    // a proof. This finds a model, with what the saturated clause set A is
    // good for (W: the states that satisfy its universal clauses):
    //  - every state of W has a successor in W;
    //  - from every state of W with w_l, a state with l can be reached
    //    (the last round of loop searches has found no loop).
    // So a path can be built from the initial state on without ever going
    // back: from its last state, look for the shortest way to one of
    // the eventualities still awaited, add it to the path, and so on. A loop
    // is closed when a state comes back, as far as the step clauses of
    // the input and the waiting literals can tell, and every eventuality
    // has been fulfilled in between. Whenever the path has doubled, the solver
    // is also asked for a way back to the end of an earlier round, longer
    // each time, so the search ends: a path can only move down
    // in the graph of the strongly connected components, and inside one there
    // is a way back.
    //
    // The solver works with the clauses of the input and of augmentation. The
    // clauses of A are checked on every path found, and given to the solver
    // when they are violated: usually few of them are.
    //
    // Throws Failure when it finds no model: stop became true, or (a
    // contradiction to the above, so an error in the prover) there is no initial state or
    // no successor. The model has been checked against the input.
    Model
    modelFromSaturation(const Log& log, const std::vector<RawClause>& saturated,
            bool (*stop)());

    // whether the model satisfies the clauses of the input
    bool
    satisfies(const Model& model, const Log& log);
} // namespace Proofs
#endif // __PROOF_MODEL_H__
