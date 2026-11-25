#ifndef RCSS_BOTS_H
#define RCSS_BOTS_H

#include "basics/math_utils.h"
#include "rcss_engine/gameplay.h"
#include "rcss_engine/stadium.h"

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

static inline float body_relative_deg(const Stadium *stadium, int player_index, float world_heading_rad) {
    return Rad2Deg(normalize_angle(world_heading_rad - stadium->players.angle_body_committed[player_index]));
}

static float command_power(float difficulty, float max_power) {
    float base_power = max_power / 3.0f;
    return base_power + difficulty * (max_power - base_power);
}

static void kick_toward(Stadium *stadium, Rcss2dActions *actions, int player_index, float target_x, float target_y, float power) {
    float dir = heading_rad(stadium->ball_pos_x, stadium->ball_pos_y, target_x, target_y);
    actions->body_action_type[player_index] = RCSS2D_BODY_ACTION_KICK;
    actions->body_action_param1[player_index] = power;
    actions->body_action_param2[player_index] = body_relative_deg(stadium, player_index, dir);
}

static void dash_toward(Stadium *stadium, Rcss2dActions *actions, int player_index, float target_x, float target_y, float power) {
    float dir = heading_rad(
        stadium->players.pos_x[player_index], stadium->players.pos_y[player_index],
        target_x, target_y);
    actions->body_action_type[player_index] = RCSS2D_BODY_ACTION_DASH;
    actions->body_action_param1[player_index] = power;
    actions->body_action_param2[player_index] = body_relative_deg(stadium, player_index, dir);
}

static void chase_and_shoot(Stadium *stadium, Rcss2dActions *actions, int player_index, float difficulty) {
    Side side = stadium->players.side[player_index];
    if (ballKickable(stadium, player_index))
        kick_toward(stadium, actions, player_index, opponent_goal_x(side), 0.0f, command_power(difficulty, MAX_POWER));
    else
        dash_toward(stadium, actions, player_index, stadium->ball_pos_x, stadium->ball_pos_y,
            command_power(difficulty, MAX_DASH_POWER));
}

static void goalie_guard_pos(Side side, float ball_y, float *target_x, float *target_y) {
    float goal_x = own_goal_x(side);
    *target_x = goal_x - copysignf(1.0f, goal_x);
    float mouth = GOAL_WIDTH * 0.5f - 0.5f;
    *target_y = clamp(ball_y, -mouth, mouth);
}

static void protect_goal(Stadium *stadium, Rcss2dActions *actions, int player_index, float difficulty) {
    Side side = stadium->players.side[player_index];
    if (stadium->ball_catcher_index == player_index) {
        kick_toward(stadium, actions, player_index, opponent_goal_x(side), 0.0f, command_power(difficulty, MAX_POWER));
        return;
    }

    float rel = angleFromBody(stadium, player_index, stadium->ball_pos_x, stadium->ball_pos_y);
    float dist = distance(
        stadium->players.pos_x[player_index], stadium->players.pos_y[player_index],
        stadium->ball_pos_x, stadium->ball_pos_y);
    // A miss still starts the catch ban, and catch cannot aim behind the body.
    bool catch_allowed = stadium->playmode == PM_PlayOn
        && stadium->players.goalie_catch_ban[player_index] == 0
        && ref_inPenaltyArea(side, stadium->ball_pos_x, stadium->ball_pos_y)
        && dist <= CATCHABLE_AREA_L - 0.02f;
    if (catch_allowed) {
        if (fabsf(rel) <= Deg2Rad((float)MAX_CATCH_ANGLE - 1.0f)) {
            actions->body_action_type[player_index] = RCSS2D_BODY_ACTION_GOALIE_CATCH;
            actions->body_action_param2[player_index] = Rad2Deg(rel);
        }
        else {
            actions->body_action_type[player_index] = RCSS2D_BODY_ACTION_TURN;
            actions->body_action_param2[player_index] = Rad2Deg(rel);
        }
        return;
    }

    float target_x, target_y;
    goalie_guard_pos(side, stadium->ball_pos_y, &target_x, &target_y);
    if (distance(stadium->players.pos_x[player_index], stadium->players.pos_y[player_index], target_x, target_y) > 0.5f) {
        dash_toward(stadium, actions, player_index, target_x, target_y, command_power(difficulty, MAX_DASH_POWER));
        return;
    }
    if (fabsf(rel) > Deg2Rad(10.0f)) {
        actions->body_action_type[player_index] = RCSS2D_BODY_ACTION_TURN;
        actions->body_action_param2[player_index] = Rad2Deg(rel);
    }
}

static bool teammate_goalie_has_ball(const Stadium *stadium, int player_index, int catcher_index) {
    return catcher_index >= 0
        && stadium->players.goalie[catcher_index]
        && stadium->players.side[catcher_index] == stadium->players.side[player_index];
}

static bool restart_for_side(const Stadium *stadium, Side side) {
    if (stadium->playmode_side != side)
        return false;
    PlayMode mode = stadium->playmode;
    return mode == PM_KickOff
        || mode == PM_KickIn
        || mode == PM_FreeKick
        || mode == PM_CornerKick
        || mode == PM_IndFreeKick
        || mode == PM_GoalKick;
}

static void bot_step(Stadium *stadium, Rcss2dActions *actions, int player_index, int bot_policy, float difficulty,
    int catcher_at_start, int first_agent, int one_past_last_agent) {
    if (bot_policy != BOT_CHASE_AND_SHOOT)
        return;
    if (stadium->players.goalie[player_index]) {
        protect_goal(stadium, actions, player_index, difficulty);
        return;
    }
    if (teammate_goalie_has_ball(stadium, player_index, catcher_at_start)
        || teammate_goalie_has_ball(stadium, player_index, stadium->ball_catcher_index))
        return;
    // Same player dashing into the ball again is a free-kick fault.
    if (stadium->free_kick_ref_kick_taken
        && stadium->free_kick_ref_kick_taker_index == player_index)
        return;

    Side side = stadium->players.side[player_index];
    if (restart_for_side(stadium, side)) {
        float ox = ((int)stadium->playmode & 2) ? 5.0f : -5.0f;
        float oy = ((int)stadium->playmode & 1) ? 5.0f : -5.0f;
        float spot_x = clamp(stadium->ball_pos_x + ox, -51.0f, 51.0f);
        float spot_y = clamp(stadium->ball_pos_y + oy, -32.0f, 32.0f);

        int closest = -1;
        float closest_dist = 1.0e30f;
        for (int i = 0; i < NUM_PLAYERS; i++) {
            if (!stadium->players.enable[i] || stadium->players.goalie[i])
                continue;
            if (stadium->players.side[i] != side)
                continue;
            if (i >= first_agent && i < one_past_last_agent)
                continue;
            float dist = distance(stadium->players.pos_x[i], stadium->players.pos_y[i],
                stadium->ball_pos_x, stadium->ball_pos_y);
            if (dist < closest_dist) {
                closest_dist = dist;
                closest = i;
            }
        }

        if (player_index == closest && !stadium->free_kick_ref_kick_taken) {
            if (ballKickable(stadium, player_index))
                kick_toward(stadium, actions, player_index, spot_x, spot_y, 60.0f);
            else
                dash_toward(stadium, actions, player_index, stadium->ball_pos_x, stadium->ball_pos_y,
                    command_power(difficulty, MAX_DASH_POWER));
        }
        else if (distance(stadium->players.pos_x[player_index],
            stadium->players.pos_y[player_index], spot_x, spot_y) > 1.0f)
            dash_toward(stadium, actions, player_index, spot_x, spot_y,
                command_power(difficulty, MAX_DASH_POWER));
        return;
    }

    chase_and_shoot(stadium, actions, player_index, difficulty);
}

static bool is_controlled_by_agent(int player_index, int first_agent, int one_past_last_agent) {
    return player_index >= first_agent && player_index < one_past_last_agent;
}

static void apply_actions_for_bots(Stadium *stadium, Rcss2dActions *actions, int bot_policy, int num_agents,
    int agent_to_player_index_offset, float difficulty) {
    if (bot_policy == BOT_STATIONARY)
        return;
    int first_agent = agent_to_player_index_offset;
    int one_past_last_agent = first_agent + num_agents;
    int catcher_at_start = stadium->ball_catcher_index;

    // goalies try to catch first
    for (int player_index = 0; player_index < NUM_PLAYERS; player_index++) {
        if (is_controlled_by_agent(player_index, first_agent, one_past_last_agent))
            continue;
        if (!stadium->players.goalie[player_index])
            continue;
        bot_step(stadium, actions, player_index, bot_policy, difficulty, catcher_at_start,
            first_agent, one_past_last_agent);
    }

    // other bots try to chase and shoot if goalies did not catch the ball
    for (int player_index = 0; player_index < NUM_PLAYERS; player_index++) {
        if (is_controlled_by_agent(player_index, first_agent, one_past_last_agent))
            continue;
        if (stadium->players.goalie[player_index])
            continue;
        bot_step(stadium, actions, player_index, bot_policy, difficulty, catcher_at_start,
            first_agent, one_past_last_agent);
    }
}

#endif
