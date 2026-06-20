# Mini Project 2 - MiniChess AI Report Draft

## Overview
This AI follows the project requirement: read a MiniChess board, evaluate board states, then choose moves by tree search. The default engine algorithm is set to PVS because it is usually faster than plain Minimax while keeping the same minimax result when the search window succeeds.

## State Value Function
The evaluation is from the current player's perspective:

`score = my_score - opponent_score + mobility_bonus`

The score includes:
- Material value: Pawn, Rook, Knight, Bishop, Queen, King.
- Piece-square table bonus: pieces get extra value for useful board locations.
- King tropism: attacking pieces near the enemy king get bonus points.
- Mobility bonus: positions with more legal moves than the opponent get extra score.

This matches the idea from the slides that the state value function should measure how good the board is.

## Minimax
The Minimax implementation uses negamax form. For each legal move, the AI generates the next state and recursively searches the opponent's reply. Since the opponent also tries to choose its best move, the returned score is negated when the side to move changes.

Terminal states are handled first:
- Win: `P_MAX - ply`, so faster wins are preferred.
- Draw/repetition: `0`.

## Alpha-Beta Pruning
Alpha-Beta was added to reduce unnecessary branches. Alpha represents the best score already guaranteed for the current player. Beta represents the score bound where the opponent already has a better choice. If `alpha >= beta`, the remaining branch is pruned.

Move ordering is used before searching:
- Capturing valuable pieces is searched first.
- Promotion moves get a bonus.
- Central moves get a small bonus.

Better move ordering helps Alpha-Beta prune earlier.

## PVS
Principal Variation Search was implemented on top of Alpha-Beta. The first move is searched with the full alpha-beta window. Later moves are first searched with a narrow null window. If a move looks better than expected, it is re-searched with the full window.

This is why PVS is selected as the default algorithm.

## Quiescence Search
Quiescence search was added at leaf nodes. Instead of stopping immediately at depth 0, the AI continues searching capture moves for a few extra plies. This reduces bad evaluations where the search stops in the middle of a capture sequence.

The default quiescence depth is 4 and can be changed with the UBGI option `QDepth`.

## Files Modified
- `src/games/minichess/state.cpp`: evaluation and knight move generation were completed and cleaned up.
- `src/policy/minimax.hpp`: added AlphaBeta and PVS declarations.
- `src/policy/minimax.cpp`: implemented Minimax, Alpha-Beta, PVS, Quiescence, and move ordering.
- `src/policy/registry.hpp`: registered `minimax`, `alphabeta`, `pvs`, and `random`; default algorithm is `pvs`.
- `Makefile`: changed optimization to `-O1` to compile reliably in the sandbox while still optimizing.

## How to Run
```bash
make all
./unittest/build/state_test
./build/minichess-ubgi
```

In the engine:
```text
uci
setoption name Algorithm value pvs
position startpos
go depth 4
```
