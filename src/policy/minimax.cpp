#include <utility>
#include <vector>
#include <algorithm>
#include <cstdlib>

#include "state.hpp"
#include "minimax.hpp"

namespace {

/* MiniChess value from the PPT's 50-step rule. This is also useful for
 * ordering captures: winning material first usually improves pruning. */
static const int order_value[7] = {0, 2, 6, 7, 8, 20, 1000};

static void ensure_moves(State* state){
    if(state->legal_actions.empty() && state->game_state == UNKNOWN){
        state->get_legal_actions();
    }
}

static bool is_capture(const State* state, const Move& move){
    int opp = 1 - state->player;
    int r = static_cast<int>(move.second.first);
    int c = static_cast<int>(move.second.second);
    if(r < 0 || r >= state->board_h() || c < 0 || c >= state->board_w()){
        return false;
    }
    return state->piece_at(opp, r, c) != 0;
}

static int move_score(const State* state, const Move& move){
    int score = 0;
    int self = state->player;
    int opp = 1 - self;
    int fr = static_cast<int>(move.first.first);
    int fc = static_cast<int>(move.first.second);
    int tr = static_cast<int>(move.second.first);
    int tc = static_cast<int>(move.second.second);

    if(tr >= 0 && tr < state->board_h() && tc >= 0 && tc < state->board_w()){
        int captured = state->piece_at(opp, tr, tc);
        int mover = (fr >= 0 && fr < state->board_h() && fc >= 0 && fc < state->board_w())
            ? state->piece_at(self, fr, fc)
            : 0;
        if(captured){
            score += 1000 * order_value[captured] - 10 * order_value[mover];
        }
        if(mover == 1 && (tr == 0 || tr == state->board_h() - 1)){
            score += 500; // pawn promotion to queen
        }
        int center_r2 = 2 * tr - (state->board_h() - 1);
        int center_c2 = 2 * tc - (state->board_w() - 1);
        score -= std::abs(center_r2) + std::abs(center_c2);
    }
    return score;
}

static std::vector<Move> ordered_moves(State* state){
    ensure_moves(state);
    std::vector<Move> moves = state->legal_actions;
    std::stable_sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b){
        return move_score(state, a) > move_score(state, b);
    });
    return moves;
}

static int child_search_ab(
    State* child,
    int depth,
    int alpha,
    int beta,
    GameHistory& history,
    int ply,
    SearchContext& ctx,
    const MMParams& p
);

static int quiescence(
    State* state,
    int alpha,
    int beta,
    int qdepth,
    GameHistory& history,
    int ply,
    SearchContext& ctx,
    const MMParams& p
){
    ctx.nodes++;
    if(ply > ctx.seldepth){
        ctx.seldepth = ply;
    }
    if(ctx.stop){
        return 0;
    }

    ensure_moves(state);

    if(state->game_state == WIN){
        return P_MAX - ply;
    }
    if(state->game_state == DRAW){
        return 0;
    }

    int rep_score = 0;
    if(state->check_repetition(history, rep_score)){
        return rep_score;
    }

    int stand_pat = state->evaluate(p.use_kp_eval, p.use_eval_mobility, &history);
    if(stand_pat >= beta){
        return beta;
    }
    if(stand_pat > alpha){
        alpha = stand_pat;
    }
    if(qdepth <= 0){
        return alpha;
    }

    history.push(state->hash());
    auto moves = ordered_moves(state);
    for(const Move& action : moves){
        if(!is_capture(state, action)){
            continue;
        }
        State* child = state->next_state(action);
        bool same = child->same_player_as_parent();
        int raw;
        if(same){
            raw = quiescence(child, alpha, beta, qdepth - 1, history, ply + 1, ctx, p);
        }else{
            raw = quiescence(child, -beta, -alpha, qdepth - 1, history, ply + 1, ctx, p);
        }
        int score = same ? raw : -raw;
        delete child;

        if(score >= beta){
            history.pop(state->hash());
            return beta;
        }
        if(score > alpha){
            alpha = score;
        }
        if(ctx.stop){
            break;
        }
    }
    history.pop(state->hash());
    return alpha;
}

static int alphabeta_eval(
    State* state,
    int depth,
    int alpha,
    int beta,
    GameHistory& history,
    int ply,
    SearchContext& ctx,
    const MMParams& p
){
    ctx.nodes++;
    if(ply > ctx.seldepth){
        ctx.seldepth = ply;
    }
    if(ctx.stop){
        return 0;
    }

    ensure_moves(state);

    if(state->game_state == WIN){
        return P_MAX - ply;
    }
    if(state->game_state == DRAW){
        return 0;
    }

    int rep_score = 0;
    if(state->check_repetition(history, rep_score)){
        return rep_score;
    }

    if(depth <= 0){
        if(p.use_quiescence){
            return quiescence(state, alpha, beta, p.qdepth, history, ply, ctx, p);
        }
        return state->evaluate(p.use_kp_eval, p.use_eval_mobility, &history);
    }

    history.push(state->hash());
    int best = M_MAX;
    auto moves = ordered_moves(state);

    for(const Move& action : moves){
        State* child = state->next_state(action);
        int score = child_search_ab(child, depth - 1, alpha, beta, history, ply + 1, ctx, p);
        delete child;

        if(score > best){
            best = score;
        }
        if(score > alpha){
            alpha = score;
        }
        if(alpha >= beta || ctx.stop){
            break;
        }
    }

    history.pop(state->hash());
    return best;
}

static int child_search_ab(
    State* child,
    int depth,
    int alpha,
    int beta,
    GameHistory& history,
    int ply,
    SearchContext& ctx,
    const MMParams& p
){
    bool same = child->same_player_as_parent();
    if(same){
        return alphabeta_eval(child, depth, alpha, beta, history, ply, ctx, p);
    }
    return -alphabeta_eval(child, depth, -beta, -alpha, history, ply, ctx, p);
}

static int child_search_pvs(
    State* child,
    int depth,
    int alpha,
    int beta,
    GameHistory& history,
    int ply,
    SearchContext& ctx,
    const MMParams& p
);

static int pvs_eval(
    State* state,
    int depth,
    int alpha,
    int beta,
    GameHistory& history,
    int ply,
    SearchContext& ctx,
    const MMParams& p
){
    ctx.nodes++;
    if(ply > ctx.seldepth){
        ctx.seldepth = ply;
    }
    if(ctx.stop){
        return 0;
    }

    ensure_moves(state);

    if(state->game_state == WIN){
        return P_MAX - ply;
    }
    if(state->game_state == DRAW){
        return 0;
    }

    int rep_score = 0;
    if(state->check_repetition(history, rep_score)){
        return rep_score;
    }

    if(depth <= 0){
        if(p.use_quiescence){
            return quiescence(state, alpha, beta, p.qdepth, history, ply, ctx, p);
        }
        return state->evaluate(p.use_kp_eval, p.use_eval_mobility, &history);
    }

    history.push(state->hash());
    bool first_child = true;
    int best = M_MAX;
    auto moves = ordered_moves(state);

    for(const Move& action : moves){
        State* child = state->next_state(action);
        int score;
        if(first_child){
            score = child_search_pvs(child, depth - 1, alpha, beta, history, ply + 1, ctx, p);
            first_child = false;
        }else{
            score = child_search_pvs(child, depth - 1, alpha, alpha + 1, history, ply + 1, ctx, p);
            if(score > alpha && score < beta){
                score = child_search_pvs(child, depth - 1, alpha, beta, history, ply + 1, ctx, p);
            }
        }
        delete child;

        if(score > best){
            best = score;
        }
        if(score > alpha){
            alpha = score;
        }
        if(alpha >= beta || ctx.stop){
            break;
        }
    }

    history.pop(state->hash());
    return best;
}

static int child_search_pvs(
    State* child,
    int depth,
    int alpha,
    int beta,
    GameHistory& history,
    int ply,
    SearchContext& ctx,
    const MMParams& p
){
    bool same = child->same_player_as_parent();
    if(same){
        return pvs_eval(child, depth, alpha, beta, history, ply, ctx, p);
    }
    return -pvs_eval(child, depth, -beta, -alpha, history, ply, ctx, p);
}

static SearchResult root_search(
    State* state,
    int depth,
    GameHistory& history,
    SearchContext& ctx,
    bool use_pvs
){
    ctx.reset();
    MMParams p = MMParams::from_map(ctx.params);
    SearchResult result;
    result.depth = depth;

    ensure_moves(state);
    if(state->legal_actions.empty()){
        return result;
    }

    int alpha = M_MAX;
    const int beta = P_MAX;
    int best_score = M_MAX;
    int move_index = 0;
    int total_moves = static_cast<int>(state->legal_actions.size());
    auto moves = ordered_moves(state);

    for(const Move& action : moves){
        State* child = state->next_state(action);
        int score;
        if(use_pvs){
            score = child_search_pvs(child, depth - 1, alpha, beta, history, 1, ctx, p);
        }else{
            score = child_search_ab(child, depth - 1, alpha, beta, history, 1, ctx, p);
        }
        delete child;

        if(score > best_score || move_index == 0){
            best_score = score;
            result.best_move = action;
            result.pv.clear();
            result.pv.push_back(action);
            if(p.report_partial && ctx.on_root_update){
                ctx.on_root_update({result.best_move, best_score, depth, move_index + 1, total_moves});
            }
        }
        if(score > alpha){
            alpha = score;
        }
        move_index++;
        if(ctx.stop){
            break;
        }
    }

    result.score = best_score;
    result.nodes = ctx.nodes;
    result.seldepth = ctx.seldepth;
    return result;
}

static ParamMap strong_default_params(){
    return {
        {"UseKPEval", "true"},
        {"UseEvalMobility", "true"},
        {"UseQuiescence", "true"},
        {"QDepth", "4"},
        {"ReportPartial", "true"},
    };
}

static std::vector<ParamDef> strong_param_defs(){
    return {
        {"UseKPEval", ParamDef::CHECK, "true"},
        {"UseEvalMobility", ParamDef::CHECK, "true"},
        {"UseQuiescence", ParamDef::CHECK, "true"},
        {"QDepth", ParamDef::SPIN, "4", 0, 8},
        {"ReportPartial", ParamDef::CHECK, "true"},
    };
}

} // namespace

/*============================================================
 * MiniMax — eval_ctx
 *
 * Negamax without pruning. Caller manages memory.
 *============================================================*/
int MiniMax::eval_ctx(
    State *state,
    int depth,
    GameHistory& history,
    int ply,
    SearchContext& ctx,
    const MMParams& p
){
    ctx.nodes++;
    if(ply > ctx.seldepth){
        ctx.seldepth = ply;
    }
    if(ctx.stop){
        return 0;
    }

    ensure_moves(state);

    if(state->game_state == WIN){
        return P_MAX - ply;
    }
    if(state->game_state == DRAW){
        return 0;
    }

    int rep_score = 0;
    if(state->check_repetition(history, rep_score)){
        return rep_score;
    }

    if(depth <= 0){
        return state->evaluate(p.use_kp_eval, p.use_eval_mobility, &history);
    }

    history.push(state->hash());
    int best_score = M_MAX;
    auto moves = ordered_moves(state);

    for(const Move& action : moves){
        State *next = state->next_state(action);
        bool same = next->same_player_as_parent();
        int raw = eval_ctx(next, depth - 1, history, ply + 1, ctx, p);
        int score = same ? raw : -raw;
        delete next;

        if(score > best_score){
            best_score = score;
        }
        if(ctx.stop){
            break;
        }
    }

    history.pop(state->hash());
    return best_score;
}

SearchResult MiniMax::search(
    State *state,
    int depth,
    GameHistory& history,
    SearchContext& ctx
){
    ctx.reset();
    MMParams p = MMParams::from_map(ctx.params);
    SearchResult result;
    result.depth = depth;

    ensure_moves(state);
    if(state->legal_actions.empty()){
        return result;
    }

    int best_score = M_MAX;
    int move_index = 0;
    int total_moves = static_cast<int>(state->legal_actions.size());
    auto moves = ordered_moves(state);

    for(const Move& action : moves){
        State *next = state->next_state(action);
        bool same = next->same_player_as_parent();
        int raw = eval_ctx(next, depth - 1, history, 1, ctx, p);
        int score = same ? raw : -raw;
        delete next;

        if(score > best_score || move_index == 0){
            best_score = score;
            result.best_move = action;
            result.pv.clear();
            result.pv.push_back(action);
            if(p.report_partial && ctx.on_root_update){
                ctx.on_root_update({result.best_move, best_score, depth, move_index + 1, total_moves});
            }
        }
        move_index++;
        if(ctx.stop){
            break;
        }
    }

    result.score = best_score;
    result.nodes = ctx.nodes;
    result.seldepth = ctx.seldepth;
    return result;
}

ParamMap MiniMax::default_params(){
    return {
        {"UseKPEval", "true"},
        {"UseEvalMobility", "true"},
        {"ReportPartial", "true"},
    };
}

std::vector<ParamDef> MiniMax::param_defs(){
    return {
        {"UseKPEval", ParamDef::CHECK, "true"},
        {"UseEvalMobility", ParamDef::CHECK, "true"},
        {"ReportPartial", ParamDef::CHECK, "true"},
    };
}

SearchResult AlphaBeta::search(
    State *state,
    int depth,
    GameHistory& history,
    SearchContext& ctx
){
    return root_search(state, depth, history, ctx, false);
}

ParamMap AlphaBeta::default_params(){
    return strong_default_params();
}

std::vector<ParamDef> AlphaBeta::param_defs(){
    return strong_param_defs();
}

SearchResult PVS::search(
    State *state,
    int depth,
    GameHistory& history,
    SearchContext& ctx
){
    return root_search(state, depth, history, ctx, true);
}

ParamMap PVS::default_params(){
    return strong_default_params();
}

std::vector<ParamDef> PVS::param_defs(){
    return strong_param_defs();
}
