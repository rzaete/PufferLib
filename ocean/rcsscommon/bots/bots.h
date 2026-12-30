#ifndef RCSS_BOTS_H
#define RCSS_BOTS_H

#include "basics/math_utils.c"
#include "core/gameplay.c"
#include "core/stadium.c"

typedef enum {
    BOT_STATIONARY = 0,
    BOT_CHASE_AND_SHOOT = 1,
} BotPolicy;

static inline float opponent_goal_x(Side side) {
    return side == LEFT ? PITCH_LENGTH * 0.5f : -PITCH_LENGTH * 0.5f;
}

static inline float own_goal_x(Side side) {
    return -opponent_goal_x(side);
}

static inline float heading_rad(float from_x, float from_y, float to_x, float to_y) {
    return th(to_x - from_x, to_y - from_y);
}

static inline float body_relative_deg(const StadiumTile *stadium_tile, int stadium_index, int player_index, float world_heading_rad) {
    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    return Rad2Deg(normalize_angle(world_heading_rad - stadium_tile->players_angle_body_committed[p]));
}

static float command_power(float difficulty, float max_power) {
    float base_power = max_power / 3.0f;
    return base_power + difficulty * (max_power - base_power);
}

static void kick_toward(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, int player_index, float target_x, float target_y, float power) {
    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    float dir = heading_rad(stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index], target_x, target_y);
    action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_KICK;
    action_tile->body_action_param1[p] = power;
    action_tile->body_action_param2[p] = body_relative_deg(stadium_tile, stadium_index, player_index, dir);
}

static void dash_toward(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, int player_index, float target_x, float target_y, float power) {
    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    float dir = heading_rad(
        stadium_tile->players_pos_x[p], stadium_tile->players_pos_y[p],
        target_x, target_y);
    action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_DASH;
    action_tile->body_action_param1[p] = power;
    action_tile->body_action_param2[p] = body_relative_deg(stadium_tile, stadium_index, player_index, dir);
}

static void chase_and_shoot(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, int player_index, float difficulty) {
    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    Side side = stadium_tile->players_side[p];
    if (ballKickable(stadium_tile, stadium_index, player_index))
        kick_toward(stadium_tile, stadium_index, action_tile, player_index, opponent_goal_x(side), 0.0f, command_power(difficulty, MAX_POWER));
    else
        dash_toward(stadium_tile, stadium_index, action_tile, player_index, stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index],
            command_power(difficulty, MAX_DASH_POWER));
}

static void goalie_guard_pos(Side side, float ball_y, float *target_x, float *target_y) {
    float goal_x = own_goal_x(side);
    *target_x = goal_x - copysignf(1.0f, goal_x);
    float mouth = GOAL_WIDTH * 0.5f - 0.5f;
    *target_y = clamp(ball_y, -mouth, mouth);
}

static void protect_goal(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, int player_index, float difficulty) {
    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    Side side = stadium_tile->players_side[p];
    if (stadium_tile->ball_catcher_index[stadium_index] == player_index) {
        kick_toward(stadium_tile, stadium_index, action_tile, player_index, opponent_goal_x(side), 0.0f, command_power(difficulty, MAX_POWER));
        return;
    }

    float rel = angleFromBody(stadium_tile, stadium_index, player_index, stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index]);
    float dist = distance(
        stadium_tile->players_pos_x[p], stadium_tile->players_pos_y[p],
        stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index]);
    // A miss still starts the catch ban, and catch cannot aim behind the body.
    bool catch_allowed = stadium_tile->playmode[stadium_index] == PM_PlayOn
        && stadium_tile->players_goalie_catch_ban[p] == 0
        && ref_inPenaltyArea(side, stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index])
        && dist <= CATCHABLE_AREA_L - 0.02f;
    if (catch_allowed) {
        if (fabsf(rel) <= Deg2Rad((float)MAX_CATCH_ANGLE - 1.0f)) {
            action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_GOALIE_CATCH;
            action_tile->body_action_param2[p] = Rad2Deg(rel);
        }
        else {
            action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_TURN;
            action_tile->body_action_param2[p] = Rad2Deg(rel);
        }
        return;
    }

    float target_x, target_y;
    goalie_guard_pos(side, stadium_tile->ball_pos_y[stadium_index], &target_x, &target_y);
    if (distance(stadium_tile->players_pos_x[p], stadium_tile->players_pos_y[p], target_x, target_y) > 0.5f) {
        dash_toward(stadium_tile, stadium_index, action_tile, player_index, target_x, target_y, command_power(difficulty, MAX_DASH_POWER));
        return;
    }
    if (fabsf(rel) > Deg2Rad(10.0f)) {
        action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_TURN;
        action_tile->body_action_param2[p] = Rad2Deg(rel);
    }
}

static bool teammate_goalie_has_ball(const StadiumTile *stadium_tile, int stadium_index, int player_index, int catcher_index) {
    if (catcher_index < 0)
        return false;
    int pc = STADIUM_PLAYER_INDEX(stadium_index, catcher_index);
    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    return stadium_tile->players_goalie[pc]
        && stadium_tile->players_side[pc] == stadium_tile->players_side[p];
}

static bool restart_for_side(const StadiumTile *stadium_tile, int stadium_index, Side side) {
    if (stadium_tile->playmode_side[stadium_index] != side)
        return false;
    PlayMode mode = stadium_tile->playmode[stadium_index];
    return mode == PM_KickOff
        || mode == PM_KickIn
        || mode == PM_FreeKick
        || mode == PM_CornerKick
        || mode == PM_IndFreeKick
        || mode == PM_GoalKick;
}

static void bot_step(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, int player_index, int bot_policy, float difficulty,
    int catcher_at_start, int first_agent, int one_past_last_agent) {
    if (bot_policy != BOT_CHASE_AND_SHOOT)
        return;
    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    if (stadium_tile->players_goalie[p]) {
        protect_goal(stadium_tile, stadium_index, action_tile, player_index, difficulty);
        return;
    }
    if (teammate_goalie_has_ball(stadium_tile, stadium_index, player_index, catcher_at_start)
        || teammate_goalie_has_ball(stadium_tile, stadium_index, player_index, stadium_tile->ball_catcher_index[stadium_index]))
        return;
    // Same player dashing into the ball again is a free-kick fault.
    if (stadium_tile->free_kick_ref_kick_taken[stadium_index]
        && stadium_tile->free_kick_ref_kick_taker_index[stadium_index] == player_index)
        return;

    Side side = stadium_tile->players_side[p];
    if (restart_for_side(stadium_tile, stadium_index, side)) {
        float ox = ((int)stadium_tile->playmode[stadium_index] & 2) ? 5.0f : -5.0f;
        float oy = ((int)stadium_tile->playmode[stadium_index] & 1) ? 5.0f : -5.0f;
        float spot_x = clamp(stadium_tile->ball_pos_x[stadium_index] + ox, -51.0f, 51.0f);
        float spot_y = clamp(stadium_tile->ball_pos_y[stadium_index] + oy, -32.0f, 32.0f);

        int closest = -1;
        float closest_dist = 1.0e30f;
        for (int i = 0; i < NUM_PLAYERS; i++) {
            int pi = STADIUM_PLAYER_INDEX(stadium_index, i);
            if (!stadium_tile->players_enable[pi] || stadium_tile->players_goalie[pi])
                continue;
            if (stadium_tile->players_side[pi] != side)
                continue;
            if (i >= first_agent && i < one_past_last_agent)
                continue;
            float dist = distance(stadium_tile->players_pos_x[pi], stadium_tile->players_pos_y[pi],
                stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index]);
            if (dist < closest_dist) {
                closest_dist = dist;
                closest = i;
            }
        }

        if (player_index == closest && !stadium_tile->free_kick_ref_kick_taken[stadium_index]) {
            if (ballKickable(stadium_tile, stadium_index, player_index))
                kick_toward(stadium_tile, stadium_index, action_tile, player_index, spot_x, spot_y, 60.0f);
            else
                dash_toward(stadium_tile, stadium_index, action_tile, player_index, stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index],
                    command_power(difficulty, MAX_DASH_POWER));
        }
        else if (distance(stadium_tile->players_pos_x[p],
            stadium_tile->players_pos_y[p], spot_x, spot_y) > 1.0f)
            dash_toward(stadium_tile, stadium_index, action_tile, player_index, spot_x, spot_y,
                command_power(difficulty, MAX_DASH_POWER));
        return;
    }

    chase_and_shoot(stadium_tile, stadium_index, action_tile, player_index, difficulty);
}

static bool is_controlled_by_agent(int player_index, int first_agent, int one_past_last_agent) {
    return player_index >= first_agent && player_index < one_past_last_agent;
}

static void apply_actions_for_bots(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, int bot_policy, int num_agents,
    int agent_to_player_index_offset, float difficulty) {
    if (bot_policy == BOT_STATIONARY)
        return;
    int first_agent = agent_to_player_index_offset;
    int one_past_last_agent = first_agent + num_agents;
    int catcher_at_start = stadium_tile->ball_catcher_index[stadium_index];

    // goalies try to catch first
    for (int player_index = 0; player_index < NUM_PLAYERS; player_index++) {
        if (is_controlled_by_agent(player_index, first_agent, one_past_last_agent))
            continue;
        int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
        if (!stadium_tile->players_goalie[p])
            continue;
        bot_step(stadium_tile, stadium_index, action_tile, player_index, bot_policy, difficulty, catcher_at_start,
            first_agent, one_past_last_agent);
    }

    // other bots try to chase and shoot if goalies did not catch the ball
    for (int player_index = 0; player_index < NUM_PLAYERS; player_index++) {
        if (is_controlled_by_agent(player_index, first_agent, one_past_last_agent))
            continue;
        int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
        if (stadium_tile->players_goalie[p])
            continue;
        bot_step(stadium_tile, stadium_index, action_tile, player_index, bot_policy, difficulty, catcher_at_start,
            first_agent, one_past_last_agent);
    }
}

#endif
